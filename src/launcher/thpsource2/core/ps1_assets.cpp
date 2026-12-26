#include "ps1_assets.hpp"

#include "game_files.hpp"
#include "iso9660.hpp"
#include "neversoft_wad.hpp"
#include "png.hpp"
#include "psx6_convert.hpp"
#include "pvr.hpp"
#include "runtime/adx_audio.hpp"
#include "runtime/deck_pictures.hpp"
#include "runtime/style_models.hpp"
#include "runtime/ps1_text.hpp"
#include "sfd_audio.hpp"
#include "sfd_film.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <system_error>
#include <thread>

namespace thpsource2 {

namespace fs = std::filesystem;
namespace ls = opentony::runtime::level_set;
namespace im = opentony::runtime::imported;

namespace {

// The address of the program file's offset 0: a PSX exe's behind its 0x800 bytes of head, THPS1's 1ST_READ.BIN (Dreamcast) without one
constexpr std::uint32_t exe_base(int set) { return set == ls::kThps1 ? 0x8c010000 : 0x80010000 - 0x800; }

std::string lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// a name from the disc that may become a file's: no path, nothing Windows refuses
bool plain_name(const std::string& name) {
    return !name.empty() && name.size() <= 32 && name.front() != '.' && name.back() != '.' && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
    });
}
bool letters(std::string_view s) { return std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; }); }
bool digits(std::string_view s) { return std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }

// a deck picture's name: THPS1 "b1hawk01.bmp" (b1lock01 is the locked deck's), THPS3 / THPS4 "s2dbi01a.bmp"
bool deck_name(const std::string& n, int set) {
    if (n.size() != 12 || n.compare(8, 4, ".bmp") != 0) {
        return false;
    }
    const std::string_view v = n;
    return set == ls::kThps1 ? v.substr(0, 2) == "b1" && letters(v.substr(2, 4)) && digits(v.substr(6, 2)) && v.substr(2, 4) != "lock"
                             : v.substr(0, 3) == "s2d" && letters(v.substr(3, 2)) && digits(v.substr(5, 2)) && letters(v.substr(7, 1));
}

// The exe's words and strings by address
struct Exe {
    const std::vector<std::uint8_t>& bytes;
    std::uint32_t base;   // exe_base
    std::uint32_t word(std::size_t at) const {
        return at + 4 > bytes.size() ? 0u
                                     : static_cast<std::uint32_t>(bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16) | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
    }
    // the printable string the word at `at` points to; nullopt when it points to none. "" is a string
    std::optional<std::string> text(std::size_t at) const {
        const std::uint32_t address = word(at);
        if (address < base || address - base >= bytes.size()) {
            return std::nullopt;
        }
        std::string out;
        for (std::size_t k = address - base; k + 1 < bytes.size() && out.size() <= 60; ++k) {
            if (bytes[k] == 0) {
                return out;
            }
            if (bytes[k] >= 32 && bytes[k] < 127) {
                out.push_back(static_cast<char>(bytes[k]));
            } else if (!opentony::runtime::append_plain_letter(out, bytes[k], bytes[k + 1])) {
                break;
            }
        }
        return std::nullopt;
    }
    std::string deck(std::size_t at, int set) const {
        const auto name = text(at);
        const std::string n = name && name->size() == 12 ? lower(*name) : std::string();
        return deck_name(n, set) ? n : std::string();
    }
};

// A kind's files on their way into its folder. A write that fails stays failed (the kind is given up)
class Writer {
public:
    Writer(fs::path folder, const std::function<bool(std::uint64_t)>& progress) : folder_(std::move(folder)), progress_(progress) {}
    bool put(const std::string& name, const void* data, std::size_t size) {
        std::ofstream out(folder_ / name, std::ios::binary | std::ios::trunc);
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        out.close();
        failed_ = failed_ || !out;
        list(name, size, sha256_bytes(data, size));
        return !failed_;
    }
    bool put(const std::string& name, const std::vector<std::uint8_t>& bytes) { return put(name, bytes.data(), bytes.size()); }
    bool put(const std::string& name, const std::string& text) { return put(name, text.data(), text.size()); }
    // a file written by the caller, sector by sector
    std::ofstream open(const std::string& name) { return std::ofstream(folder_ / name, std::ios::binary | std::ios::trunc); }
    void close(const std::string& name, std::ofstream& out, std::uint64_t size) {
        out.close();
        failed_ = failed_ || !out;
        list(name, size, "");
    }
    void drop(const std::string& name) {
        std::error_code ec;
        fs::remove(folder_ / name, ec);
    }
    bool step(std::uint64_t bytes) {   // false: stopped
        done_ += bytes;
        stopped_ = stopped_ || (progress_ && !progress_(done_));
        return !stopped_;
    }
    bool failed() const { return failed_; }
    bool stopped() const { return stopped_; }
    std::uint64_t done() const { return done_; }
    std::uint64_t bytes() const { return bytes_; }
    const std::string& lines() const { return lines_; }
    const std::set<std::string>& names() const { return names_; }

private:
    void list(const std::string& name, std::uint64_t size, const std::string& hash) {
        lines_ += name + " = " + std::to_string(size) + (hash.empty() ? "" : " " + hash) + "\n";
        bytes_ += size;
        names_.insert(name);
    }
    fs::path folder_;
    const std::function<bool(std::uint64_t)>& progress_;
    std::string lines_;
    std::set<std::string> names_;
    std::uint64_t bytes_ = 0, done_ = 0;
    bool failed_ = false, stopped_ = false;
};

// CD.WAD's file under its own lower-case name; false when the disc has none (or it was written already: true)
bool copy(const Ps1Disc& disc, Writer& out, const std::string& name) {
    if (out.names().count(name) != 0) {
        return true;
    }
    const auto entry = disc.wad.find(name);
    std::vector<std::uint8_t> bytes;
    return entry && entry->size != 0 && disc.wad.read(*entry, bytes) && out.put(name, bytes);
}

// ---- the kinds: each gives its count, 0 with `why` when the disc has none ----

// A Dreamcast file converted, its textures' pictures as PNG files
struct Made {
    std::vector<std::uint8_t> file;
    std::vector<std::pair<std::uint64_t, std::vector<std::uint8_t>>> pictures;   // (key, file)
};

// Files of a Dreamcast disc converted on every core while the caller writes them. The disc is read by the caller's thread only, all of them first (some 30 MB)
class Conversions {
public:
    Conversions(const Ps1Disc& disc, const std::vector<std::string>& names) : jobs_(names.size()) {
        for (std::size_t k = 0; k < names.size(); ++k) {
            const auto entry = disc.wad.find(names[k]);
            jobs_[k].name = names[k];
            jobs_[k].read = entry && disc.wad.read(*entry, jobs_[k].bytes);
        }
        const std::size_t cores = std::min<std::size_t>(std::min(std::thread::hardware_concurrency(), 16u), jobs_.size());
        for (std::size_t t = 1; t < cores; ++t) {
            try {
                threads_.emplace_back([this] {
                    while (one()) {
                    }
                });
            } catch (const std::system_error&) {   // (no more threads to have)
                break;
            }
        }
    }
    ~Conversions() {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            next_ = jobs_.size();   // (stopped, or a level left out: the others are not begun)
        }
        for (std::thread& t : threads_) {
            t.join();
        }
    }
    Conversions(const Conversions&) = delete;
    Conversions& operator=(const Conversions&) = delete;

    // Names[k], waited for; once each. False with the reason added to `why`
    bool take(std::size_t k, Made& made, std::string& why) {
        while (true) {
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                if (jobs_[k].done) {
                    break;
                }
            }
            if (!one()) {   // none left to help with
                std::unique_lock<std::mutex> lock(mutex_);
                done_.wait(lock, [&] { return jobs_[k].done; });
            }
        }
        Job& job = jobs_[k];
        if (!job.ok) {
            why += (why.empty() ? "" : ", ") + job.name + ": " + job.error;
            return false;
        }
        made = std::move(job.made);
        return true;
    }

private:
    struct Job {
        std::string name;
        std::vector<std::uint8_t> bytes;
        bool read = false, ok = false, done = false;
        std::string error = "cannot read it";
        Made made;
    };
    bool one() {   // converts the next; false when there is none
        std::size_t k = 0;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (next_ >= jobs_.size()) {
                return false;
            }
            k = next_++;
        }
        Job& job = jobs_[k];
        try {
            psx6::Converted converted;
            if (job.read && psx6::convert(job.bytes, converted, job.error)) {
                job.made.file = std::move(converted.file);
                for (const psx6::TexturePicture& p : converted.pictures) {
                    job.made.pictures.emplace_back(p.key, png::encode(p.picture, p.alpha));
                }
                job.ok = true;
            }
        } catch (const std::exception& problem) {   // (no memory left)
            job.error = problem.what();
        }
        job.bytes = {};
        const std::lock_guard<std::mutex> lock(mutex_);
        job.done = true;
        done_.notify_all();
        return true;
    }
    std::vector<Job> jobs_;
    std::mutex mutex_;
    std::condition_variable done_;
    std::size_t next_ = 0;
    std::vector<std::thread> threads_;
};

// Each texture's full-colour picture, <key>.png, once
void put_pictures(Writer& out, const Made& made, std::set<std::uint64_t>& written) {
    for (const auto& [id, file] : made.pictures) {
        if (written.insert(id).second) {
            char key[24];
            std::snprintf(key, sizeof key, "%016llx.png", static_cast<unsigned long long>(id));
            out.put(key, file);
        }
    }
}

// THPS1's twelve from its Dreamcast disc, converted, each with a .psh of its own and its textures' pictures beside it (a texture pack, as levels\ is). One that does not
// convert is left out: the PC game's is worn
int read_dreamcast_skaters(const Ps1Disc& disc, Writer& out, std::string& why) {
    namespace styles = opentony::runtime::styles;
    std::set<std::uint64_t> written;
    int count = 0;
    std::vector<std::string> names;
    for (const styles::Entry& e : styles::kStyles) {
        if (e.game == 1) {
            names.push_back(std::string(e.model) + ".psx");
        }
    }
    Conversions conversions(disc, names);
    for (std::size_t k = 0; k < names.size(); ++k) {
        const std::string model = names[k].substr(0, names[k].size() - 4);
        Made made;
        std::vector<std::string> parts;
        if (!conversions.take(k, made, why)) {
            continue;
        }
        if (!styles::fit_dreamcast(made.file, parts)) {
            why += (why.empty() ? "" : ", ") + model + ".psx: not a skater's parts";
            continue;
        }
        put_pictures(out, made, written);
        const std::string part_names = styles::write_parts(model, parts);
        out.put(model + ".psx", made.file);
        out.put(model + ".psh", part_names);
        if (!out.step(0) || out.failed()) {
            return 0;
        }
        ++count;
    }
    if (count != 0) {
        why.clear();   // (those left out show in the count)
    }
    return count;
}

int read_skaters(const Ps1Disc& disc, Writer& out, std::string& why) {
    if (disc.set == ls::kThps1) {
        return read_dreamcast_skaters(disc, out, why);
    }
    std::vector<im::Skater> roster = ps1_exe_roster(disc.exe, disc.set);
    // the hidden models, "secret1" to "secret4" and their further outfits, some of which no row names (THPS4's chef)
    for (const char* n : {"1", "2", "3", "4"}) {
        im::Skater hidden;
        for (const char* outfit : {"", "b", "c", "d"}) {
            const std::string tail = std::string(n) + outfit;
            const bool listed = std::any_of(roster.begin(), roster.end(), [&](const im::Skater& s) {
                return std::any_of(s.styles.begin(), s.styles.end(), [&](const auto& style) { return style.model == "secret" + tail; });
            });
            if (!listed) {
                hidden.styles.push_back({"secret" + tail, *outfit ? "secre" + tail + "l" : "secre" + tail + "_l"});
            }
        }
        roster.push_back(std::move(hidden));
    }
    int count = 0;
    std::set<std::string> counted;
    for (im::Skater& s : roster) {
        std::vector<im::Skater::Style> kept;
        for (im::Skater::Style style : s.styles) {
            // a model needs its .psh, which names its parts
            if (!disc.wad.find(style.model + ".psh") || !copy(disc, out, style.model + ".psx") || !copy(disc, out, style.model + ".psh")) {
                continue;
            }
            if (!disc.wad.find(style.low + ".psh") || !copy(disc, out, style.low + ".psx") || !copy(disc, out, style.low + ".psh")) {
                style.low.clear();
            }
            count += counted.insert(style.model).second ? 1 : 0;
            kept.push_back(style);
        }
        s.styles = kept;
        if (!s.face.empty() && !copy(disc, out, s.face)) {
            s.face.clear();
        }
    }
    roster.erase(std::remove_if(roster.begin(), roster.end(), [](const im::Skater& s) { return s.styles.empty() && s.name.empty(); }), roster.end());
    if (count == 0) {
        why = "the disc's program has no skater list like THPS3's or THPS4's";
        return 0;
    }
    out.put(im::kRosterFile, im::write_roster(roster));
    return count;
}

int read_decks(const Ps1Disc& disc, Writer& out, std::string& why) {
    std::vector<im::Deck> decks = ps1_exe_decks(disc.exe, disc.set);
    std::set<std::string> known;
    for (const im::Deck& d : decks) {
        known.insert(d.file);
    }
    // the pictures the exe does not list: by name on THPS1's disc, by trying every name of the pattern against THPS3's and THPS4's hashes
    std::vector<std::string> more;
    if (disc.wad.named()) {
        for (const NeversoftWad::Entry& e : disc.wad.entries()) {
            if (deck_name(e.name, disc.set)) {
                more.push_back(e.name);
            }
        }
    } else {
        std::vector<std::uint32_t> hashes;
        for (const NeversoftWad::Entry& e : disc.wad.entries()) {
            if (e.size > 16000 && e.size < 18000) {   // 64x256 at 8 bits, with its palette
                hashes.push_back(e.hash);
            }
        }
        std::sort(hashes.begin(), hashes.end());
        const std::uint32_t start = neversoft_name_hash("s2d");
        for (int k = 0; !hashes.empty() && k < 26 * 26 * 100 * 26; ++k) {
            const char tail[] = {static_cast<char>('a' + k / (26 * 100 * 26)), static_cast<char>('a' + k / (100 * 26) % 26), static_cast<char>('0' + k / 260 % 10),
                                 static_cast<char>('0' + k / 26 % 10), static_cast<char>('a' + k % 26), '.', 'b', 'm', 'p'};
            if (std::binary_search(hashes.begin(), hashes.end(), neversoft_name_hash({tail, sizeof tail}, start))) {
                more.push_back("s2d" + std::string(tail, sizeof tail));
            }
        }
    }
    for (const std::string& name : more) {
        if (known.insert(name).second) {
            decks.push_back({name, "", "", -1});
        }
    }
    std::vector<im::Deck> kept;
    std::vector<std::uint8_t> bytes;
    for (const im::Deck& d : decks) {
        const auto entry = disc.wad.find(d.file);
        const auto le = [&](std::size_t at) { return bytes[at] | bytes[at + 1] << 8 | bytes[at + 2] << 16 | bytes[at + 3] << 24; };
        if (entry && disc.wad.read(*entry, bytes) && bytes.size() > 54 && bytes[0] == 'B' && bytes[1] == 'M' && le(18) == 64 && std::abs(le(22)) == 256 && out.put(d.file, bytes)) {
            kept.push_back(d);
            // the board in play, the trucks painted on (runtime/deck_pictures.hpp). THPS1's is a picture of 64x256 in 16-bit colour: kept as it is too, in 24 bits
            const std::string board = opentony::runtime::decks::board_file(opentony::runtime::decks::Ref{disc.set, d.file.substr(0, 8)});
            if (disc.set == ls::kThps1) {
                const std::string large = "b_" + d.file.substr(2, 6);
                const auto painted = disc.wad.find(large + ".pvr");
                pvr::Picture picture;
                if (painted && disc.wad.read(*painted, bytes) && pvr::decode(bytes, picture) && picture.width == 64 && picture.height == 256) {
                    out.put(large + ".bmp", pvr::bmp24(picture));
                    pvr::Picture small = pvr::shrink(picture, 2, 4);
                    pvr::reduce_colours(small);
                    out.put(board, opentony::runtime::decks::encode(small));
                }
                continue;
            }
            const auto in_play = board.empty() ? std::nullopt : disc.wad.find(board);
            if (in_play && disc.wad.read(*in_play, bytes)) {
                out.put(board, bytes);
            }
        }
    }
    if (kept.empty()) {
        why = "the disc has no deck pictures";
        return 0;
    }
    out.put(im::kDecksFile, im::write_decks(kept));
    return static_cast<int>(kept.size());
}

// The films that hold THPS1's songs (its music has no file of its own), by their bands: the American disc has all but AIM, AQUASKY and GRAND, the European one all but EVENRUDE,
// SPEED and VANDALS
constexpr const char* kSongFilms[] = {"AIM", "AQUASKY", "DK", "ERNIES", "EVENRUDE", "GOLDFING", "GRAND", "PRIMUS", "SPEED", "ST", "SUICIDE", "UNSANE", "VANDALS"};
constexpr char kSongFile[] = "COMPILED.XA";
constexpr char kNoRaw[] = "this image holds no sound sectors (an .iso): use a .chd or .bin/.cue";

std::uint32_t sectors_of(const DiscImage::Entry& file) { return (file.size + 2047) / 2048; }

// a song's file as its sectors come by
struct SongFile {
    im::Song song;
    std::ofstream out;
    bool sound = false;   // some sector holds more than silence
    void add(const std::uint8_t* sector) {
        out.write(reinterpret_cast<const char*>(sector), im::kSectorBytes);
        if (song.sectors++ == 0) {
            song.channels = sector[3] & 3 ? 2 : 1;
            song.rate = sector[3] & 0xc ? 18900 : 37800;
        }
        if (!sound) {
            int loud = 0;
            for (std::size_t group = 0; group < 18; ++group) {
                const std::uint8_t* p = sector + 8 + group * 128;
                loud += static_cast<int>(std::count_if(p + 16, p + 128, [](std::uint8_t b) { return b != 0; }));
            }
            sound = loud > 100;
        }
    }
};
bool audio_sector(const std::uint8_t* sector) { return (sector[2] & 0x04) != 0; }

// A file of the disc in parts, `part(bytes)` for each. False: stopped, or it cannot be read (`why`)
template <typename Part>
bool read_parts(const Ps1Disc& disc, const DiscImage::Entry& entry, Writer& out, std::string& why, Part&& part) {
    constexpr std::uint32_t kPart = 256;   // sectors read at a time
    std::vector<std::uint8_t> bytes;
    for (std::uint32_t k = 0; k < sectors_of(entry); k += kPart) {
        DiscImage::Entry piece = entry;
        piece.extent += k;
        piece.size = std::min(kPart * 2048, entry.size - k * 2048);
        if (!disc.image.read(piece, bytes, kPart * 2048)) {
            why = "cannot read " + entry.name + " from the image" + disc.image.read_error();
            return false;
        }
        part(bytes);
        if (!out.step(piece.size)) {
            return false;
        }
    }
    return true;
}

// THPS1's: the .adx in each song film (sfd_audio.hpp), a tenth of it
int read_film_songs(const Ps1Disc& disc, Writer& out, std::string& why) {
    namespace adx = opentony::runtime::adx;
    std::vector<im::Song> songs;
    int index = 0;
    for (const char* film : kSongFilms) {
        im::Song song;
        song.index = index++;
        song.file = lower(film) + ".adx";
        const auto entry = disc.image.find(std::string(film) + ".SFD");
        if (!entry || entry->directory) {
            continue;
        }
        std::ofstream file = out.open(song.file);
        SfdAudio sound;
        std::vector<std::uint8_t> head;
        std::uint64_t written = 0;
        const bool whole = read_parts(disc, *entry, out, why, [&](const std::vector<std::uint8_t>& bytes) {
            std::vector<std::uint8_t> got;
            sound.feed(bytes.data(), bytes.size(), got);
            head.insert(head.end(), got.begin(), got.begin() + static_cast<std::ptrdiff_t>(std::min(got.size(), adx::kHeadBytes - std::min(head.size(), adx::kHeadBytes))));
            file.write(reinterpret_cast<const char*>(got.data()), static_cast<std::streamsize>(got.size()));
            written += got.size();
        });
        if (!whole) {
            return 0;
        }
        adx::Format format;
        if (head.size() < adx::kHeadBytes || !adx::parse(head.data(), format) || written < format.data + format.frame_bytes()) {
            why = std::string(film) + ".SFD has no sound this launcher can read";
            return 0;
        }
        out.close(song.file, file, written);
        song.sectors = static_cast<int>(std::min<std::uint32_t>(format.samples, 0x7fffffff));
        song.rate = format.rate;
        song.channels = format.channels;
        songs.push_back(song);
    }
    if (songs.empty()) {
        why = "the disc has no music";
        return 0;
    }
    out.put(im::kSongsFile, im::write_songs(songs));
    copy(disc, out, "music.txt");     // the songs' credits
    copy(disc, out, "credits.txt");
    return static_cast<int>(songs.size());
}

int read_music(const Ps1Disc& disc, Writer& out, std::string& why) {
    if (disc.set == ls::kThps1) {
        return read_film_songs(disc, out, why);
    }
    if (!disc.image.has_raw()) {
        why = kNoRaw;
        return 0;
    }
    std::array<std::uint8_t, im::kSectorBytes> sector{};
    std::vector<im::Song> songs;
    const auto finish = [&](SongFile& file) {
        if (file.sound) {
            out.close(file.song.file, file.out, static_cast<std::uint64_t>(file.song.sectors) * im::kSectorBytes);
            songs.push_back(file.song);
        } else {   // (THPS3's list has a minute of silence)
            file.out.close();
            out.drop(file.song.file);
        }
    };
    const auto bad = [&](const std::string& name) {
        why = "cannot read " + name + " from the image" + disc.image.read_error();
        return 0;
    };
    if (const auto entry = disc.image.find(kSongFile); entry && !entry->directory) {
        const std::uint32_t all = sectors_of(*entry);
        const std::vector<std::int32_t> lengths = ps1_exe_songs(disc.exe, all / 8);
        if (lengths.empty()) {
            why = "the disc's program has no song list that fits its music";
            return 0;
        }
        std::vector<SongFile> files(lengths.size());
        std::vector<std::uint32_t> starts;
        std::uint32_t start = 0;
        for (std::size_t row = 0; row < lengths.size(); row += 8) {
            starts.push_back(start);
            start += static_cast<std::uint32_t>(*std::max_element(lengths.begin() + static_cast<std::ptrdiff_t>(row), lengths.begin() + static_cast<std::ptrdiff_t>(row + 8)));
        }
        for (std::size_t k = 0; k < files.size(); ++k) {
            const std::string number = std::to_string(k);
            files[k].song.index = static_cast<int>(k);
            files[k].song.file = "song" + (number.size() < 2 ? "0" + number : number) + ".xa";
            if (lengths[k] > 0) {
                files[k].out = out.open(files[k].song.file);
            }
        }
        for (std::uint32_t k = 0; k < all; ++k) {
            if (!disc.image.read_raw(entry->extent + k, sector.data())) {
                return bad(kSongFile);
            }
            const std::uint32_t at = k / 8, channel = k % 8;
            const std::size_t row = static_cast<std::size_t>(std::upper_bound(starts.begin(), starts.end(), at) - starts.begin()) - 1;
            const std::size_t song = row * 8 + channel;
            if (lengths[song] > 0 && at - starts[row] < static_cast<std::uint32_t>(lengths[song])) {
                if (!audio_sector(sector.data()) || sector[1] != channel) {
                    why = std::string(kSongFile) + " is not laid out as THPS3's and THPS4's are";
                    return 0;
                }
                files[song].add(sector.data());
            }
            if ((k % 256 == 255 || k + 1 == all) && !out.step(static_cast<std::uint64_t>(k % 256 + 1) * im::kSectorBytes)) {
                return 0;
            }
        }
        for (SongFile& file : files) {
            if (file.song.sectors != 0) {
                finish(file);
            }
        }
    }
    if (songs.empty()) {
        why = why.empty() ? "the disc has no music" : why;
        return 0;
    }
    out.put(im::kSongsFile, im::write_songs(songs));
    copy(disc, out, "music.txt");     // the songs' credits
    copy(disc, out, "credits.txt");
    return static_cast<int>(std::count_if(songs.begin(), songs.end(), [&](const im::Song& song) { return im::is_song(disc.set, song.index); }));
}

int read_tricks(const Ps1Disc& disc, Writer& out, std::string& why) {
    if (disc.exe.empty()) {
        why = "the disc's program cannot be read";
        return 0;
    }
    for (const char* name : {"tricks.bin", "sk2anim.psx", "sk2anim.psh"}) {
        if (!copy(disc, out, name)) {
            why = std::string("the disc lacks ") + name;
            return 0;
        }
    }
    copy(disc, out, "anims_fe.psx");
    copy(disc, out, "anims_fe.psh");
    out.put("exe.bin", disc.exe);   // the boot file, for the tables the kinds after this one look for
    return static_cast<int>(out.names().size());
}

int read_pictures(const Ps1Disc& disc, Writer& out, std::string& why) {
    std::vector<std::string> names;
    if (disc.set == ls::kThps1) {
        for (const NeversoftWad::Entry& e : disc.wad.entries()) {   // load_war.bmp, loadcp1.bmp, levsel1.bmp ...
            if (e.name.size() > 4 && e.name.compare(e.name.size() - 4, 4, ".bmp") == 0 && (e.name.rfind("load", 0) == 0 || e.name.rfind("levsel", 0) == 0 || e.name.rfind("back_", 0) == 0)) {
                names.push_back(e.name);
            }
        }
    } else {
        for (const char* level : {"foun", "la", "rio", "burb", "air", "skil", "cana", "toky", "down", "dwn2", "park"}) {
            names.push_back(std::string("lev2") + level + ".bmp");
        }
        for (const char* level : {"a1", "a2", "a3", "a5", "a6", "a7", "a8", "a9", "aa"}) {
            names.push_back(std::string(level) + "ls1car.bmp");
        }
        for (const char* level : {"pari", "la", "rio", "burb", "air", "skil", "cana", "jap"}) {
            names.push_back(std::string("s3lv") + level + ".bmp");
            names.push_back(std::string("s3mv") + level + ".bmp");
        }
        for (int k = 0; k < 12; ++k) {
            names.push_back(std::string("s2levl") + (k < 10 ? "0" : "") + std::to_string(k) + ".bmp");
        }
        for (const char* meter : {"ballance.bmp", "balanceh.bmp", "balancev.bmp", "manl_bar.bmp", "arrow.bmp"}) {
            names.push_back(meter);
        }
    }
    int count = 0;
    std::set<std::string> seen;
    for (const std::string& name : names) {
        count += plain_name(name) && seen.insert(name).second && copy(disc, out, name) ? 1 : 0;
    }
    why = count == 0 ? "the disc has none of the pictures" : "";
    return count;
}

// THPS1's from its Dreamcast disc: converted, each texture's picture beside them (a texture pack, as levels\ is)
int read_dreamcast_items(const Ps1Disc& disc, Writer& out, std::string& why) {
    std::set<std::uint64_t> written;
    int count = 0;
    const std::vector<std::string> names{"items.psx", "skmedals.psx"};
    Conversions conversions(disc, names);
    for (std::size_t k = 0; k < names.size(); ++k) {
        if (Made made; conversions.take(k, made, why)) {
            put_pictures(out, made, written);
            count += out.put(names[k], made.file) ? 1 : 0;
        }
    }
    if (count != 0) {
        why.clear();   // (the game's own is played for the other)
    }
    return count;
}
int read_items(const Ps1Disc& disc, Writer& out, std::string& why) {
    if (disc.set == ls::kThps1) {
        return read_dreamcast_items(disc, out, why);
    }
    int count = 0;
    for (const char* name : {"items.psx", "sk4items.psx", "skmedals.psx"}) {
        count += copy(disc, out, name) ? 1 : 0;
    }
    why = count == 0 ? "the disc has no pick-up models" : "";
    return count;
}

// THPS1's Dreamcast films, without their stuffing (sfd_film.hpp)
int read_sfd_films(const Ps1Disc& disc, Writer& out, std::string& why) {
    int count = 0;
    for (const std::string& path : ps1_asset_disc_files(disc.image, disc.set, im::bit(im::kFilms))) {
        const auto entry = disc.image.find(path);
        const std::string name = lower(path);
        if (!entry || !plain_name(name) || out.names().count(name) != 0) {
            continue;
        }
        std::ofstream file = out.open(name);
        SfdStrip strip;
        std::vector<std::uint8_t> got;
        std::uint64_t written = 0;
        const auto write = [&] {
            file.write(reinterpret_cast<const char*>(got.data()), static_cast<std::streamsize>(got.size()));
            written += got.size();
            got.clear();
        };
        if (!read_parts(disc, *entry, out, why, [&](const std::vector<std::uint8_t>& bytes) {
                strip.feed(bytes.data(), bytes.size(), got);
                write();
            })) {
            return 0;
        }
        strip.finish(got);
        write();
        if (!strip.pictures().good()) {   // not a film (ATVILOGO.SFD: a bare video stream, 23 pictures saying "Max Steel, skipping briefing movie"): the others are taken
            file.close();
            out.drop(name);
            continue;
        }
        out.close(name, file, written);
        ++count;
    }
    why = count == 0 ? "the disc has no movies" : "";
    return count;
}

int read_films(const Ps1Disc& disc, Writer& out, std::string& why) {
    if (disc.set == ls::kThps1) {
        return read_sfd_films(disc, out, why);
    }
    if (!disc.image.has_raw()) {
        why = kNoRaw;
        return 0;
    }
    int count = 0;
    std::array<std::uint8_t, im::kSectorBytes> sector{};
    for (const std::string& path : ps1_asset_disc_files(disc.image, disc.set, im::bit(im::kFilms))) {
        const auto entry = disc.image.find(path);
        const std::string name = lower(path.substr(path.rfind('/') + 1));   // (X/HAWK.STR; no name is in both folders)
        if (!entry || !plain_name(name) || out.names().count(name) != 0) {
            continue;
        }
        std::ofstream file = out.open(name);
        const std::uint32_t all = sectors_of(*entry);
        for (std::uint32_t k = 0; k < all; ++k) {
            if (!disc.image.read_raw(entry->extent + k, sector.data())) {
                why = "cannot read " + path + " from the image" + disc.image.read_error();
                return 0;
            }
            file.write(reinterpret_cast<const char*>(sector.data()), im::kSectorBytes);
            if (!file) {
                why = "cannot write the movies: is the disk full?";
                return 0;
            }
            if ((k % 256 == 255 || k + 1 == all) && !out.step(static_cast<std::uint64_t>(k % 256 + 1) * im::kSectorBytes)) {
                return 0;
            }
        }
        out.close(name, file, static_cast<std::uint64_t>(all) * im::kSectorBytes);
        ++count;
    }
    why = count == 0 ? "the disc has no movies" : "";
    return count;
}

// THPS1's Dreamcast levels and cars, converted (imported::dreamcast). A level with a file that is missing or does not convert is left out whole: the PC game's is played
int read_levels(const Ps1Disc& disc, Writer& out, std::string& why) {
    std::set<std::uint64_t> written;
    std::vector<std::string> names;
    std::vector<std::size_t> ends;   // of each level's files in `names`, then of each car's one
    for (const auto& level : im::dreamcast::kLevelFiles) {
        std::copy_if(level.begin(), level.end(), std::back_inserter(names), [](const char* name) { return name != nullptr; });
        ends.push_back(names.size());
    }
    const std::size_t levels = ends.size();
    for (const char* car : im::dreamcast::kCarFiles) {
        names.push_back(car);
        ends.push_back(names.size());
    }
    Conversions conversions(disc, names);
    const auto take = [&](std::size_t group) {   // every one of its files, or nothing
        const std::size_t first = group == 0 ? 0 : ends[group - 1];
        std::vector<Made> made;
        for (std::size_t k = first; k < ends[group]; ++k) {
            made.emplace_back();
            if (!conversions.take(k, made.back(), why) || !out.step(0)) {
                return false;
            }
        }
        for (std::size_t k = 0; k < made.size(); ++k) {
            put_pictures(out, made[k], written);
            out.put(names[first + k], made[k].file);
            if (!out.step(0)) {
                return false;
            }
        }
        return !out.failed();
    };
    int count = 0;
    for (std::size_t level = 0; level < levels; ++level) {
        count += take(level) ? 1 : 0;
        if (out.stopped() || out.failed()) {
            return 0;
        }
    }
    for (std::size_t car = levels; car < ends.size(); ++car) {
        take(car);
    }
    if (count != 0) {
        why.clear();   // (the levels left out show in the count)
    }
    return count;
}

using Reader = int (*)(const Ps1Disc&, Writer&, std::string&);
constexpr std::array<Reader, im::kKindCount> kReaders{read_skaters, read_decks, read_music, read_tricks, read_pictures, read_items, read_films, read_levels};

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The kind's folder of the import before, as links where the disk has them (the old folder is deleted once the new one is in its place)
bool take_over(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::remove_all(to, ec);
    fs::create_directories(to, ec);
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code link;
        fs::create_hard_link(it->path(), to / it->path().filename(), link);
        if (link) {
            fs::copy_file(it->path(), to / it->path().filename(), fs::copy_options::overwrite_existing, ec);
            if (ec) {
                break;
            }
        }
    }
    if (ec) {
        std::error_code ignored;
        fs::remove_all(to, ignored);
    }
    return !ec;
}

}  // namespace

std::vector<std::string> ps1_asset_disc_files(DiscImage& image, int set, unsigned kinds) {
    std::vector<std::string> files;
    if (kinds & im::bit(im::kMusic) && im::offers(set, im::kMusic)) {
        if (set == ls::kThps1) {
            for (const char* film : kSongFilms) {
                files.push_back(std::string(film) + ".SFD");
            }
        } else {
            files.push_back(kSongFile);
        }
    }
    if (kinds & im::bit(im::kFilms) && im::offers(set, im::kFilms)) {
        const char* const extension = set == ls::kThps1 ? ".sfd" : ".str";
        const auto films = [&](const DiscImage::Entry& folder, const std::string& prefix) {
            for (const DiscImage::Entry& e : image.list(folder)) {
                if (!e.directory && e.name.size() > 4 && lower(e.name.substr(e.name.size() - 4)) == extension) {
                    files.push_back(prefix + e.name);
                }
            }
        };
        films(image.root(), "");
        if (const auto x = image.find("X"); x && x->directory) {
            films(*x, "X/");
        }
    }
    return files;
}

std::uint64_t ps1_asset_disc_bytes(DiscImage& image, int set, unsigned kinds) {
    std::uint64_t bytes = 0;
    if (image.has_raw() || set == ls::kThps1) {
        for (const std::string& name : ps1_asset_disc_files(image, set, kinds)) {
            if (const auto entry = image.find(name); entry && !entry->directory) {
                bytes += set == ls::kThps1 ? entry->size : static_cast<std::uint64_t>(sectors_of(*entry)) * im::kSectorBytes;
            }
        }
    }
    return bytes;
}

bool import_ps1_assets(const Ps1Disc& disc, unsigned kinds, const fs::path& work, const fs::path& old, const std::function<bool(std::uint64_t)>& progress, std::string& manifest) {
    std::string before = old.empty() ? std::string() : read_text(old / "manifest.ini");
    if (im::retired(before)) {
        before.clear();
    }
    std::uint64_t base = 0;
    for (int k = 0; k < im::kKindCount; ++k) {
        const auto kind = static_cast<im::Kind>(k);
        if (!im::offers(disc.set, kind)) {
            continue;
        }
        const im::KindInfo& info = im::kKinds[static_cast<std::size_t>(k)];
        const fs::path folder = work / info.folder;
        std::string why;
        std::error_code ec;
        if (kinds & im::bit(kind)) {
            fs::create_directories(folder, ec);
            const std::function<bool(std::uint64_t)> step = [&](std::uint64_t done) { return !progress || progress(base + done); };
            Writer out(folder, step);
            const int count = kReaders[static_cast<std::size_t>(k)](disc, out, why);
            if (out.stopped()) {
                return false;
            }
            base += ps1_asset_disc_bytes(disc.image, disc.set, im::bit(kind));   // (a kind that gave up is counted whole)
            if (count > 0 && !out.failed()) {
                manifest += "\n" + im::section_name(kind) + "\nversion = " + std::to_string(info.version) + "\ncount = " + std::to_string(count) +
                            "\nbytes = " + std::to_string(out.bytes()) + "\n" + out.lines();
                continue;
            }
            if (out.failed()) {
                why = "cannot write them: is the disk full?";
            }
            fs::remove_all(folder, ec);
        }
        const std::string section = im::manifest_section(before, im::section_name(kind));
        if (im::parse_section(section).version > 0 && take_over(old / info.folder, folder)) {
            manifest += "\n" + section;
        } else if (!why.empty()) {
            manifest += "\n" + im::section_name(kind) + "\nversion = 0\nerror = " + why + "\n";
        } else if ((im::kMediaKinds & ~kinds & im::bit(kind)) != 0) {
            manifest += "\n" + im::section_name(kind) + "\nversion = 0\nleft_out = 1\n";
        }
    }
    return true;
}

im::States ps1_assets(const fs::path& imported_root, int set) {
    const char* folder = im::set_folder(set);
    return folder == nullptr || *folder == '\0' ? im::States{} : im::parse_manifest(read_text(imported_root / folder / "manifest.ini"));
}

std::vector<im::Skater> ps1_exe_roster(const std::vector<std::uint8_t>& bytes, int set) {
    const Exe exe{bytes, exe_base(set)};
    // offsets from the first deck picture. THPS1: name -60, models (one-player, two-player, front end) -108. THPS3/4: name -8, short -4, model pairs -40.., face +268
    const bool first_game = set == ls::kThps1;
    const std::size_t head = first_game ? 108 : 40;
    std::vector<im::Skater> roster;
    for (std::size_t at = head; at + 0x100 <= bytes.size(); at += 4) {
        im::Skater s;
        for (std::size_t k = 0; k < 8; ++k) {
            const std::string deck = exe.deck(at + k * 0x20, set);
            if (deck.empty()) {
                break;
            }
            s.decks.push_back(deck);
        }
        const auto name = s.decks.size() == 8 ? exe.text(at - (first_game ? 60 : 8)) : std::nullopt;
        if (!name || name->empty() || name->find('.') != std::string::npos) {
            continue;
        }
        s.name = *name;
        const auto model = [&](std::size_t from) { return lower(exe.text(from).value_or("")); };
        if (first_game) {
            const std::string one = model(at - 108), two = model(at - 104);
            if (plain_name(one)) {
                s.styles.push_back({one, plain_name(two) ? two : ""});
            }
        } else {
            s.short_name = exe.text(at - 4).value_or("");
            s.face = model(at + 268);
            s.face = plain_name(s.face) ? s.face : "";
            for (std::size_t k = 0; k < 4; ++k) {
                const std::string one = model(at - 40 + k * 8), two = model(at - 36 + k * 8);
                const bool there = std::any_of(s.styles.begin(), s.styles.end(), [&](const auto& style) { return style.model == one; });
                if (plain_name(one) && one != "error" && !there) {
                    s.styles.push_back({one, plain_name(two) ? two : ""});
                }
            }
        }
        roster.push_back(std::move(s));
        at += 0x100 - 4;
    }
    return roster;
}

std::vector<im::Deck> ps1_exe_decks(const std::vector<std::uint8_t>& bytes, int set) {
    const Exe exe{bytes, exe_base(set)};
    std::vector<im::Deck> decks;
    std::map<std::string, std::string> names;
    std::vector<std::string> order;
    for (std::size_t at = 0; at + 8 <= bytes.size(); at += 4) {
        const std::string deck = exe.deck(at, set);
        const auto name = deck.empty() ? std::nullopt : exe.text(at + 4);
        if (name && lower(*name).find(".bmp") == std::string::npos && names.emplace(deck, *name).second) {
            order.push_back(deck);
        }
    }
    std::set<std::string> owned;
    for (const im::Skater& s : ps1_exe_roster(bytes, set)) {
        for (std::size_t k = 0; k < s.decks.size(); ++k) {
            if (owned.insert(s.decks[k]).second) {
                const auto name = names.find(s.decks[k]);
                decks.push_back({s.decks[k], name == names.end() ? "" : name->second, s.name, static_cast<int>(k)});
            }
        }
    }
    for (const std::string& deck : order) {
        if (owned.count(deck) == 0) {
            decks.push_back({deck, names[deck], "", -1});
        }
    }
    return decks;
}

std::vector<std::int32_t> ps1_exe_songs(const std::vector<std::uint8_t>& bytes, std::uint32_t channel_sectors) {
    const Exe exe{bytes, exe_base(ls::kThps3)};
    for (std::size_t first = 0; channel_sectors != 0 && first + 32 <= bytes.size(); first += 4) {
        std::vector<std::int32_t> lengths;
        std::uint32_t sum = 0;
        for (std::size_t row = first; row + 32 <= bytes.size() && sum < channel_sectors; row += 32) {
            std::int32_t longest = 0;
            bool fits = true;
            for (std::size_t k = 0; k < 8 && fits; ++k) {
                const auto length = static_cast<std::int32_t>(exe.word(row + 4 * k));
                fits = length == -1 || (length >= 300 && length <= 20000);   // 16 seconds to 18 minutes
                longest = std::max(longest, length);
                lengths.push_back(length);
            }
            if (!fits || longest <= 0) {
                break;
            }
            sum += static_cast<std::uint32_t>(longest);
            if (sum == channel_sectors) {
                return lengths;
            }
        }
    }
    return {};
}

}  // namespace thpsource2
