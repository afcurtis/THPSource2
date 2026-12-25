#include "neversoft_wad.hpp"

#include "dreamcast_disc.hpp"
#include "game_files.hpp"
#include "iso9660.hpp"
#include "ps1_assets.hpp"
#include "ps1_sound.hpp"
#include "zip_archive.hpp"
#include "runtime/level_set.hpp"
#include "runtime/ps1_text.hpp"
#include "runtime/thps4_goals.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <system_error>
#include <thread>

namespace thpsource2 {

namespace fs = std::filesystem;
namespace ls = opentony::runtime::level_set;
namespace thps4 = opentony::runtime::thps4;
namespace im = opentony::runtime::imported;

namespace {

std::uint32_t le32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24));
}

std::string upper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

// SYSTEM.CNF: "BOOT = cdrom:\SLUS_014.19;1" -> "SLUS_014.19"
std::string boot_name(const std::vector<std::uint8_t>& cnf) {
    const std::string text(cnf.begin(), cnf.end());
    const std::size_t boot = upper(text).find("BOOT");
    if (boot == std::string::npos) {
        return {};
    }
    std::size_t at = text.find_first_of(":\\", boot);
    std::size_t end = text.find_first_of(";\r\n", boot);
    if (at == std::string::npos || (end != std::string::npos && at > end)) {
        return {};
    }
    while (at < text.size() && (text[at] == ':' || text[at] == '\\')) {
        ++at;
    }
    end = text.find_first_of(";\r\n \t", at);
    return upper(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
}

}  // namespace

std::uint32_t neversoft_name_hash(std::string_view name, std::uint32_t start) {
    std::uint32_t r = start;
    for (const char ch : name) {
        std::uint32_t m = r ^ static_cast<std::uint8_t>(std::tolower(static_cast<unsigned char>(ch)));
        for (int k = 0; k < 8; ++k) {
            r = (r << 1) | (r >> 31);
            if (m & 1u) {
                r ^= 0xedb88320u;
            }
            m >>= 1;
        }
    }
    return r;
}

namespace {
// THPS1's CD.HED on its PlayStation disc, read to say which disc it is: names, not hashes. Empty when the bytes are not that
std::vector<NeversoftWad::Entry> named_entries(const std::vector<std::uint8_t>& bytes) {
    std::vector<NeversoftWad::Entry> entries;
    for (std::size_t at = 0; at < bytes.size() && bytes[at] != 0xff;) {
        std::string name;
        while (at < bytes.size() && bytes[at] > 32 && bytes[at] < 127) {
            name.push_back(static_cast<char>(std::tolower(bytes[at++])));
        }
        const std::size_t data = at / 4 * 4 + 4;   // the NUL, and up to 4 bytes
        if (name.empty() || data + 8 > bytes.size() || bytes[at] != 0) {
            return {};
        }
        entries.push_back({neversoft_name_hash(name), le32(bytes.data() + data), le32(bytes.data() + data + 4), name});
        at = data + 8;
    }
    return entries;
}
}  // namespace

std::unique_ptr<NeversoftWad> NeversoftWad::open(DiscImage& image, std::string& error) {
    const auto hed = image.find("CD.HED");
    const auto wad = image.find("CD.WAD");
    if (!hed || !wad || hed->directory || wad->directory) {
        error = "the disc has no CD.HED / CD.WAD";
        return nullptr;
    }
    std::vector<std::uint8_t> bytes;
    if (!image.read(*hed, bytes, 1u << 20)) {
        error = "CD.HED cannot be read";
        return nullptr;
    }
    auto archive = std::unique_ptr<NeversoftWad>(new NeversoftWad(image));
    archive->wad_extent_ = wad->extent;
    archive->wad_size_ = wad->size;
    archive->entries_ = named_entries(bytes);
    const bool named = !archive->entries_.empty();
    if (std::any_of(archive->entries_.begin(), archive->entries_.end(), [&](const Entry& e) { return static_cast<std::uint64_t>(e.offset) + e.size > wad->size; })) {
        error = "CD.HED names data past the end of CD.WAD (a damaged image)";
        return nullptr;
    }
    for (std::size_t at = 0; !named && at + 12 <= bytes.size(); at += 12) {
        Entry e{le32(bytes.data() + at), le32(bytes.data() + at + 4), le32(bytes.data() + at + 8)};
        if (e.hash == 0 && e.offset == 0 && e.size == 0) {
            break;
        }
        if (static_cast<std::uint64_t>(e.offset) + e.size > wad->size) {
            error = "CD.HED names data past the end of CD.WAD (a damaged image)";
            return nullptr;
        }
        archive->entries_.push_back(e);
    }
    if (archive->entries_.empty()) {
        error = "CD.HED is empty";
        return nullptr;
    }
    return archive;
}

std::unique_ptr<NeversoftWad> NeversoftWad::of_files(DiscImage& image) {
    auto archive = std::unique_ptr<NeversoftWad>(new NeversoftWad(image));   // (a disc is under 4 GB: a file's place fits the 32 bits of an offset)
    for (const DiscImage::Entry& e : image.list(image.root())) {
        if (e.directory || e.extent >= (1u << 21)) {
            continue;
        }
        std::string name = e.name;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::uint32_t hash = neversoft_name_hash(name);
        archive->entries_.push_back({hash, e.extent * 2048u, e.size, std::move(name)});
    }
    return archive;
}

std::optional<NeversoftWad::Entry> NeversoftWad::find(std::string_view name) const {
    const std::uint32_t hash = neversoft_name_hash(name);
    for (const Entry& e : entries_) {
        if (e.hash == hash) {
            return e;
        }
    }
    return std::nullopt;
}

bool NeversoftWad::read(const Entry& entry, std::vector<std::uint8_t>& out) {
    // CD.WAD is one file on the disc: its byte offsets run on over its sectors. Read the sectors the entry spans as a file of their own.
    const std::uint32_t skip = entry.offset % 2048;
    DiscImage::Entry span;
    span.extent = wad_extent_ + entry.offset / 2048;
    span.size = skip + entry.size;
    std::vector<std::uint8_t> sectors;
    if (!image_.read(span, sectors, 64u << 20)) {
        return false;
    }
    out.assign(sectors.begin() + skip, sectors.end());
    return true;
}

int ps1_disc_level_set(DiscImage& image, std::string& boot, std::string& error) {
    boot.clear();
    const auto cnf = image.find("SYSTEM.CNF");
    std::vector<std::uint8_t> bytes;
    if (!cnf || cnf->directory || !image.read(*cnf, bytes, 4096)) {
        error = image.find("THAWK2.EXE") || image.find("SETUP") ? "this is THPS2's PC disc, not a THPS3 or THPS4 PSX disc"
                                                                 : "not a PlayStation disc (it has no SYSTEM.CNF)";
        return 0;
    }
    boot = boot_name(bytes);
    // THPS2's PSX discs: USA SLUS-01066, Europe SLES-02908 (and its language releases), Japan SLPM-86751
    if (boot == "SLUS_010.66" || boot.rfind("SLES_029", 0) == 0 || boot == "SLPM_867.51") {
        error = "this is THPS2's PSX disc (" + boot + "): its levels are already in the game";
        return 0;
    }
    // any region: the disc is known by its first level's file (the USA, European, French and German discs hold the same level and sound files)
    std::string ignored;
    if (const auto wad = NeversoftWad::open(image, ignored); wad && wad->named() && wad->find("hawk.psx") && wad->find("b1hawk01.bmp")) {
        error = "this is the PlayStation disc of THPS1; add the Dreamcast one";   // (USA SLUS-00860, Europe SLES-02055, Japan SLPM-86429)
        return 0;
    } else if (wad && wad->find("aafoun.psx")) {
        return ls::kThps3;
    } else if (wad && wad->find("a1col_g.psx")) {
        return ls::kThps4;
    } else if (!wad && ignored.find("a damaged image") != std::string::npos) {
        error = "this disc image is damaged: its list of files doesn't read";
        return 0;
    } else {
        error = "not a THPS3 or THPS4 PSX disc (" + (boot.empty() ? std::string("no boot name") : boot) + ")";
    }
    return 0;
}

namespace {
std::string cannot_write(const fs::path& path) { return "cannot write " + path.string() + " (is the disk full?)"; }

// the image file itself: a .cue sheet's data track
bool image_track(const fs::path& image_path, fs::path& track, std::string& error) {
    track = image_path;
    std::string ext = image_path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".cue") {   // the sheet stands for its data track
        std::ifstream in(image_path, std::ios::binary);
        const std::string data = cue_data_file(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
        if (data.empty()) {
            error = image_path.filename().string() + " names no data track";
            return false;
        }
        track = image_path.parent_path() / data;
    }
    return true;
}

std::string lower_extension(const std::string& name) {
    std::string ext = fs::path(name).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

// The first volume descriptor (sector 16) in any sector layout names the PlayStation as its system
bool playstation_head(const std::vector<std::uint8_t>& head) {
    static constexpr char kDescriptor[] = "\1CD001\1";
    const auto at = std::search(head.begin(), head.end(), kDescriptor, kDescriptor + 7);
    return head.end() - at >= 8 + 11 && std::memcmp(&*at + 8, "PLAYSTATION", 11) == 0;
}

// The PSX disc images in a zip: the tracks whose descriptor says so, then the CHDs (known only once unpacked)
std::vector<ZipArchive::Entry> zipped_ps1_images(ZipArchive& zip) {
    constexpr std::size_t kHead = 17 * 2448;
    std::vector<ZipArchive::Entry> images, chds;
    for (const ZipArchive::Entry& e : zip.entries()) {
        const std::string ext = lower_extension(e.name);
        if (e.directory) {
            continue;
        }
        if (ext == ".chd") {
            chds.push_back(e);
        } else if (ext == ".bin" || ext == ".img" || ext == ".iso" || ext == ".mdf") {
            std::vector<std::uint8_t> head;
            std::string ignored;
            zip.stream(e, [&](const std::uint8_t* data, std::size_t n) {
                head.insert(head.end(), data, data + n);
                return head.size() < kHead;
            }, e.size, ignored);
            if (playstation_head(head)) {
                images.push_back(e);
            }
        }
    }
    images.insert(images.end(), chds.begin(), chds.end());
    return images;
}

// Unpacks a zipped image as far as the import reads it: the levels' files are in a disc's first 50 MB of 700, the songs and films further on (a CHD, whose map is
// at its end, whole)
bool unpack_image(ZipArchive& zip, const ZipArchive::Entry& entry, const fs::path& to, unsigned kinds, const std::function<bool(std::uint64_t, std::uint64_t)>& progress,
                  std::string& error) {
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = cannot_write(to);
        return false;
    }
    constexpr std::uint64_t kStep = 4u << 20;
    const bool whole = lower_extension(entry.name) == ".chd";
    std::uint64_t written = 0, next_look = kStep, needed = 0;
    bool stopped = false, enough = false;
    const bool all = zip.stream(entry, [&](const std::uint8_t* data, std::size_t n) {
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
        written += n;
        if (!out) {
            return false;
        }
        if (written < next_look) {
            return true;
        }
        next_look = written + kStep;
        if (progress && !progress(0, 0)) {
            stopped = true;
            return false;
        }
        if (!whole && written >= needed) {   // (looked at again once what the look before asked for is there: it could not see into a folder further on)
            needed = 0;
            out.flush();
            std::string ignored;
            if (auto image = DiscImage::open(to, ignored)) {
                for (const DiscImage::Entry& file : image->list(image->root())) {
                    const std::string name = upper(file.name);
                    if (!file.directory && (name == "SYSTEM.CNF" || name == "CD.HED" || name == "CD.WAD" || name.rfind("SL", 0) == 0)) {
                        needed = std::max(needed, image->end_of(file));
                    }
                }
                std::string boot;
                if (needed != 0 && written < needed) {   // the disc is known once CD.HED and CD.WAD are there
                    const std::uint64_t first = needed;
                    needed = 0;
                    next_look = std::max(written, first);
                } else if (const int set = needed != 0 ? ps1_disc_level_set(*image, boot, ignored) : 0; set != 0) {
                    if (const auto films = image->find("X"); films && films->directory) {   // the films' folder, before the films it lists
                        needed = std::max(needed, image->end_of(*films));
                    }
                    for (const std::string& name : ps1_asset_disc_files(*image, set, kinds)) {
                        if (const auto file = image->find(name); file && !file->directory) {
                            needed = std::max(needed, image->end_of(*file));
                        }
                    }
                }
            }
        }
        enough = needed != 0 && written >= needed;
        return !enough;
    }, entry.size, error);
    out.close();
    if (stopped) {
        error = "stopped";
        return false;
    }
    if (!out) {
        error = cannot_write(to);
        return false;
    }
    if (!all && !enough) {
        error = "cannot unpack " + entry.name + (error.empty() ? "" : ": " + error);
        return false;
    }
    error.clear();
    return true;
}

// A folder's zips: the first with a Dreamcast disc in it
fs::path dreamcast_zip_in(const fs::path& folder) {
    std::vector<fs::path> zips;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code skip;
        if (lower_extension(it->path().filename().string()) == ".zip" && it->is_regular_file(skip)) {
            zips.push_back(it->path());
        }
    }
    std::sort(zips.begin(), zips.end());
    const auto found = std::find_if(zips.begin(), zips.end(), [](const fs::path& zip) { return !dreamcast_in_zip(zip).items.empty(); });
    return found == zips.end() ? fs::path() : *found;
}

int dreamcast_level_set(const fs::path& path, std::string& error) {
    DreamcastDisc disc;
    std::string why;
    const int result = open_dreamcast(path, disc, why);
    if (result >= 0) {
        error = why;
    }
    return result == 1 ? ls::kThps1 : result;
}
}  // namespace

int ps1_image_level_set(const fs::path& path, std::string& error) {
    fs::path track;
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        const int set = dreamcast_level_set(path, error);
        return set <= 0 && !dreamcast_zip_in(path).empty() ? kPs1Zipped : set;
    }
    if (!fs::is_regular_file(path, ec)) {
        return -1;
    }
    if (ZipArchive::is_zip(path)) {
        auto zip = ZipArchive::open(path, error);
        if (zip && !zipped_ps1_images(*zip).empty()) {
            return kPs1Zipped;
        }
        const DreamcastZip dreamcast = dreamcast_in_zip(path);
        if (dreamcast.items.empty() && !dreamcast.error.empty()) {
            error = dreamcast.error;
            return 0;
        }
        return dreamcast.items.empty() ? -1 : kPs1Zipped;
    }
    auto image = image_track(path, track, error) ? DiscImage::open(track, error) : nullptr;
    if (!image || !image->find("SYSTEM.CNF")) {
        image.reset();
        return dreamcast_level_set(path, error);
    }
    std::string boot;
    return ps1_disc_level_set(*image, boot, error);
}

namespace {
// a gap record at `at`: kind, id, points and a printable name at pointer - `base`; headers are kind 0x80 id 0xfffe points 0
bool gap_record(const std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t base, ls::GapRow& row) {
    if (at + 12 > d.size()) {
        return false;
    }
    const auto u32 = [&](std::size_t o) {
        return static_cast<std::uint32_t>(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | static_cast<std::uint32_t>(d[o + 3]) << 24);
    };
    row.kind = u32(at);
    row.id = static_cast<std::uint16_t>(u32(at + 4));
    row.points = static_cast<std::uint16_t>(u32(at + 4) >> 16);
    const std::uint32_t pointer = u32(at + 8) - base;
    if (row.kind == 0 || row.kind >= 0x100000 || pointer >= d.size()) {
        return false;
    }
    std::size_t end = pointer;
    while (end < d.size() && d[end] != 0 && d[end] >= 32 && d[end] < 127 && end - pointer < 60) {
        ++end;
    }
    if (end == pointer || end >= d.size() || d[end] != 0) {
        return false;
    }
    row.name.assign(d.begin() + pointer, d.begin() + static_cast<std::ptrdiff_t>(end));
    if (row.header()) {
        return row.kind == 0x80 && row.points == 0;
    }
    return row.name.front() == '[' && row.points <= 5000;
}

std::size_t gap_count(const std::vector<ls::GapRow>& rows) {
    return static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), [](const ls::GapRow& r) { return !r.header(); }));
}

// A folder moved. Windows refuses while a file in it is open, and the System page reads the import that is there each frame: tried for about three seconds
bool move_folder(const fs::path& from, const fs::path& to, std::error_code& ec) {
    for (int k = 0; k < 150; ++k) {
        fs::rename(from, to, ec);
        if (!ec) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

// The new import in the old one's place. The old one steps aside first and comes back if the new one cannot be put there: it is never half deleted
bool put_in_place(const fs::path& work, const fs::path& final_dir, std::error_code& ec) {
    fs::path aside = final_dir;
    aside += ".old";
    std::error_code ignored;
    fs::remove_all(aside, ignored);
    const bool there = fs::exists(final_dir, ignored);
    if (there && !move_folder(final_dir, aside, ec)) {
        return false;
    }
    if (!move_folder(work, final_dir, ec)) {
        if (there) {
            fs::rename(aside, final_dir, ignored);
        }
        return false;
    }
    fs::remove_all(aside, ignored);
    return true;
}

}  // namespace

std::vector<ls::GapRow> ps1_exe_gaps(const std::vector<std::uint8_t>& exe, std::string& why) {
    constexpr std::uint32_t kLoad = 0x80010000 - 0x800;   // the address of file offset 0
    std::vector<ls::GapRow> rows;
    ls::GapRow row;
    // the table is the first header row whose rows run to the end row (each region's exe has it elsewhere)
    for (std::size_t first = 0; first + 12 <= exe.size(); first += 4) {
        if (exe[first] != 0x80 || !gap_record(exe, first, kLoad, row) || !row.header()) {
            continue;
        }
        rows.clear();
        std::size_t at = first;
        for (; at + 12 <= exe.size() && gap_record(exe, at, kLoad, row); at += 12) {
            rows.push_back(row);
        }
        const bool ended = at + 12 <= exe.size() && exe[at + 4] == 0xff && exe[at + 5] == 0xff &&
                       std::all_of(exe.begin() + static_cast<std::ptrdiff_t>(at), exe.begin() + static_cast<std::ptrdiff_t>(at + 4), [](std::uint8_t b) { return b == 0; });
        if (ended && gap_count(rows) != 0) {
            return rows;
        }
    }
    why = "the exe has no gap table like THPS3's";
    return {};
}

std::vector<ls::GoalLevel> ps1_exe_goals(const std::vector<std::uint8_t>& exe, std::string& why) {
    constexpr std::uint32_t kLoad = 0x80010000 - 0x800;   // the address of file offset 0
    constexpr std::size_t kRow = 0x174;
    const auto u32 = [&](std::size_t o) {
        return static_cast<std::uint32_t>(exe[o] | exe[o + 1] << 8 | exe[o + 2] << 16 | static_cast<std::uint32_t>(exe[o + 3]) << 24);
    };
    // the printable string at address `a` ("" when there is none; NULL is "")
    const auto text = [&](std::uint32_t a, bool& ok) {
        ok = true;
        if (a == 0) {
            return std::string();
        }
        const std::size_t at = a - kLoad;
        std::string out;
        for (std::size_t end = at; a >= kLoad && end + 1 < exe.size() && end - at <= 80; ++end) {
            if (exe[end] == 0) {
                return out;
            }
            if (exe[end] >= 32 && exe[end] < 127) {
                out.push_back(static_cast<char>(exe[end]));
            } else if (!opentony::runtime::append_plain_letter(out, exe[end], exe[end + 1])) {   // (the French and German discs' accents)
                break;
            }
        }
        ok = false;
        return std::string();
    };
    const auto world = [&](std::size_t row) {
        bool ok = false;
        std::string w = row + kRow <= exe.size() ? text(u32(row + 0x14), ok) : std::string();
        return ok && w.size() > 4 && w.compare(0, 2, "aa") == 0 && w.compare(w.size() - 2, 2, "_T") == 0 ? w : std::string();
    };
    const auto read = [&](std::size_t row, ls::GoalLevel& level) {
        level.world = world(row);
        level.contest = u32(row + 0xc);
        level.open_goals = u32(row + 0x44);
        level.open_medals = u32(row + 0x48);
        for (int k = 0; k < 3; ++k) {   // a contest's judges and purse steps (ClassicCareer.md C3; every row has purses, only contests use them)
            level.judges[k] = u32(row + 0x18 + 4 * static_cast<std::size_t>(k));
            level.purses[k] = u32(row + 0x24 + 4 * static_cast<std::size_t>(k));
        }
        for (int g = 0; g < 10; ++g) {
            const std::size_t at = row + 0x80 + static_cast<std::size_t>(g) * 0x18;
            ls::GoalRow& goal = level.goals[g];
            bool noun_ok = false;
            bool text_ok = false;
            goal.type = static_cast<std::int32_t>(u32(at));
            goal.count = u32(at + 4);
            goal.noun = text(u32(at + 8), noun_ok);
            goal.cash = u32(at + 0xc);
            goal.text = text(u32(at + 0x10), text_ok);
            if (!noun_ok || !text_ok || goal.type < -1 || goal.type > 15) {
                return false;
            }
        }
        return !level.world.empty();
    };
    std::vector<ls::GoalLevel> levels;
    static constexpr char kFirst[] = "aafoun_T";
    for (auto it = exe.begin(); levels.empty();) {
        it = std::search(it, exe.end(), kFirst, kFirst + sizeof kFirst);   // with its NUL
        if (it == exe.end()) {
            break;
        }
        const auto name = static_cast<std::uint32_t>(it - exe.begin()) + kLoad;
        for (std::size_t at = 0x14; at + kRow <= exe.size() + 0x14 && levels.empty(); at += 4) {
            if (u32(at) != name) {
                continue;
            }
            for (std::size_t row = at - 0x14; row + kRow <= exe.size() && !world(row).empty(); row += kRow) {
                ls::GoalLevel level;
                if (!read(row, level)) {
                    levels.clear();
                    break;
                }
                levels.push_back(std::move(level));
            }
        }
        ++it;
    }
    if (levels.empty()) {
        why = "the exe has no level table where THPS3's is";
    }
    return levels;
}

std::vector<ls::GapRow> ps1_overlay_gaps(const std::vector<std::uint8_t>& overlay, std::string& why) {
    std::vector<ls::GapRow> rows;
    ls::GapRow row;
    for (std::size_t at = 0; at + 12 <= overlay.size();) {
        if (gap_record(overlay, at, 0, row)) {
            rows.push_back(row);
            at += 12;
        } else {
            at += 4;
        }
    }
    if (rows.empty() || !rows.front().header() || gap_count(rows) == 0) {
        why = "the gap overlay holds no gap table";
        return {};
    }
    return rows;
}

namespace {
// import_ps1_levels of an image on the disk, or of `dreamcast`; `named` is the file the player picked (the image, its .cue or the zip it was in), for the manifest
bool import_image(const fs::path& track, DreamcastDisc* dreamcast, const fs::path& named, const fs::path& imported_root, LevelImport& result,
                  const std::function<bool(std::uint64_t, std::uint64_t)>& progress, std::string& error, unsigned kinds) {
    result = {};
    auto image = dreamcast != nullptr ? std::move(dreamcast->image) : DiscImage::open(track, error);
    if (!image) {
        return false;
    }
    if (dreamcast != nullptr) {
        result.set = ls::kThps1;
        result.boot = "1ST_READ.BIN";
        result.region = dreamcast->region;
    } else {
        result.set = ps1_disc_level_set(*image, result.boot, error);
    }
    if (result.set == 0) {
        return false;
    }
    auto wad = dreamcast != nullptr ? NeversoftWad::of_files(*image) : NeversoftWad::open(*image, error);
    if (!wad) {
        return false;
    }
    result.folder = im::set_folder(result.set);
    // every file first: a disc that lacks one is refused before anything is written
    struct Item {
        std::string name;
        NeversoftWad::Entry entry;
    };
    std::vector<Item> items;
    std::uint64_t total = 0;
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(result.set, &count);
    for (int k = 0; k < count; ++k) {
        for (const std::string& name : ls::imported_files(result.set, levels[k])) {
            const auto entry = wad->find(name);
            if (!entry) {
                error = "the disc lacks " + name + " (" + levels[k].name + "): a damaged or modified image";
                return false;
            }
            items.push_back({name, *entry});
            total += entry->size;
        }
    }
    // the levels' own sound (L6): each bank's .vab and .sfx; a disc without them still gives its levels (they play with THPS2's banks)
    struct Bank {
        std::string name;
        NeversoftWad::Entry vab, sfx;
    };
    std::vector<Bank> banks;
    for (const std::string& name : ls::imported_banks(result.set)) {
        const auto vab = wad->find(name + ".vab");
        const auto sfx = wad->find(name + ".sfx");
        if (!vab || !sfx) {
            banks.clear();
            break;
        }
        banks.push_back({name, *vab, *sfx});
        total += vab->size;
    }
    total += ps1_asset_disc_bytes(*image, result.set, kinds);
    std::error_code ec;
    const fs::path final_dir = imported_root / result.folder;
    const fs::path work = imported_root / (result.folder + ".part");
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    if (ec) {
        error = "cannot make " + work.string() + ": " + ec.message();
        return false;
    }
    std::string manifest = "; THPSource2: the levels and other assets imported from the player's disc (docs/PSX_ASSETS.md); the launcher writes this file\n[disc]\n";
    manifest += "game = " + result.folder + "\nboot = " + result.boot + "\nimage = " + named.filename().string() + "\n";
    if (dreamcast != nullptr) {
        manifest += "disc = dreamcast\nregion = " + dreamcast->region + "\nproduct = " + dreamcast->product + "\n";
    }
    manifest += "\n[files]\n";
    std::uint64_t done = 0;
    std::vector<std::uint8_t> bytes;
    for (const Item& item : items) {
        if (!wad->read(item.entry, bytes)) {
            error = "cannot read " + item.name + " from the image";
            fs::remove_all(work, ec);
            return false;
        }
        std::ofstream out(work / item.name, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) {
            error = cannot_write((work / item.name));
            fs::remove_all(work, ec);
            return false;
        }
        manifest += item.name + " = " + std::to_string(bytes.size()) + " " + sha256_bytes(bytes.data(), bytes.size()) + "\n";
        result.files.push_back(item.name);
        done += bytes.size();
        if (progress && !progress(done, total)) {
            error = "stopped";
            fs::remove_all(work, ec);
            return false;
        }
    }
    // a bank that does not convert leaves the set without its own sound, never without its levels
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> sound_files;   // (path under the set's folder, bytes)
    for (const Bank& bank : banks) {
        std::vector<std::uint8_t> vab, sfx, kept;
        std::vector<std::pair<std::string, std::vector<std::uint8_t>>> wavs;
        std::string why;
        if (!wad->read(bank.vab, vab) || !wad->read(bank.sfx, sfx) || !ps1_bank_wavs(bank.name, vab, sfx, wavs, kept, why)) {
            result.sound_error = why.empty() ? "cannot read " + bank.name + ".vab from the image" : why;
            sound_files.clear();
            break;
        }
        for (auto& [name, bytes] : wavs) {
            sound_files.emplace_back(std::string(ls::kSoundFolder) + "/" + name, std::move(bytes));
        }
        sound_files.emplace_back(bank.name + ".sfx", std::move(kept));   // only the entries with a WAV
        done += bank.vab.size;
        if (progress && !progress(done, total)) {
            error = "stopped";
            fs::remove_all(work, ec);
            return false;
        }
    }
    if (!sound_files.empty()) {
        fs::create_directories(work / ls::kSoundFolder, ec);
        manifest += "\n[sound]\n";
    }
    for (const auto& [name, bytes] : sound_files) {
        std::ofstream out(work / name, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) {
            error = cannot_write((work / name));
            fs::remove_all(work, ec);
            return false;
        }
        manifest += name + " = " + std::to_string(bytes.size()) + "\n";
        result.sound_files += 1;
    }
    // the gaps (L8): a disc whose table cannot be read still gives its levels
    if (result.set != ls::kThps1) {
        std::vector<std::uint8_t> bytes;
        std::vector<ls::GapRow> rows;
        if (result.set == ls::kThps3) {
            const auto exe = image->find(result.boot);
            if (exe && image->read(*exe, bytes, 8u << 20)) {
                rows = ps1_exe_gaps(bytes, result.gaps_error);
            } else {
                result.gaps_error = "cannot read " + result.boot + " from the image";
            }
        } else {
            const auto it = std::find_if(wad->entries().begin(), wad->entries().end(), [](const NeversoftWad::Entry& e) { return e.hash == kThps4GapOverlay; });
            if (it != wad->entries().end() && wad->read(*it, bytes)) {
                rows = ps1_overlay_gaps(bytes, result.gaps_error);
            } else {
                result.gaps_error = "the disc lacks its gap overlay";
            }
        }
        if (!rows.empty()) {
            const std::vector<std::uint8_t> file = ls::write_imported_gaps(rows);
            std::ofstream out(work / ls::kGapsFile, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
            out.close();
            if (!out) {
                error = cannot_write((work / ls::kGapsFile));
                fs::remove_all(work, ec);
                return false;
            }
            result.gaps = static_cast<int>(gap_count(rows));
            manifest += std::string("\n[gaps]\n") + ls::kGapsFile + " = " + std::to_string(file.size()) + " " + std::to_string(result.gaps) + "\n";
        }
    }
    // the goals (THPS3goals G2): THPS3's level table; a disc whose table cannot be read still gives its levels
    if (result.set == ls::kThps3) {
        std::vector<std::uint8_t> bytes;
        std::vector<ls::GoalLevel> levels;
        const auto exe = image->find(result.boot);
        if (exe && image->read(*exe, bytes, 8u << 20)) {
            levels = ps1_exe_goals(bytes, result.goals_error);
        } else {
            result.goals_error = "cannot read " + result.boot + " from the image";
        }
        if (!levels.empty()) {
            const std::vector<std::uint8_t> file = ls::write_imported_goals(levels);
            std::ofstream out(work / ls::kGoalsFile, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
            out.close();
            if (!out) {
                error = cannot_write((work / ls::kGoalsFile));
                fs::remove_all(work, ec);
                return false;
            }
            result.goal_levels = static_cast<int>(levels.size());
            manifest += std::string("\n[goals]\n") + ls::kGoalsFile + " = " + std::to_string(file.size()) + " " + std::to_string(result.goal_levels) + "\n";
        }
        // its stat points' and decks' models (plans FixBatchDec22.md B3); a disc without them still gives its levels
        std::vector<std::uint8_t> model;
        if (const auto entry = wad->find(ls::kThps3Items.disc); entry && wad->read(*entry, model) && !model.empty()) {
            std::ofstream out(work / ls::kThps3Items.file, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(model.data()), static_cast<std::streamsize>(model.size()));
            out.close();
            if (!out) {
                error = cannot_write((work / ls::kThps3Items.file));
                fs::remove_all(work, ec);
                return false;
            }
            manifest += std::string("\n[items]\n") + ls::kThps3Items.file + " = " + std::to_string(model.size()) + " " + sha256_bytes(model.data(), model.size()) + "\n";
        }
    }
    // THPS4's goals (THPS4career F2): the overlay's and the exe's tables, with the item models that show them. All of them or none: a disc whose tables or
    // models cannot be read still gives its levels
    if (result.set == ls::kThps4) {
        std::vector<std::uint8_t> overlay, exe;
        std::vector<std::pair<std::string, std::vector<std::uint8_t>>> goal_files;   // (name in the set's folder, bytes)
        const auto it = std::find_if(wad->entries().begin(), wad->entries().end(), [](const NeversoftWad::Entry& e) { return e.hash == kThps4GapOverlay; });
        const auto boot = image->find(result.boot);
        if (it == wad->entries().end() || !wad->read(*it, overlay)) {
            result.goals_error = "the disc lacks its goal overlay";
        } else if (!boot || !image->read(*boot, exe, 8u << 20)) {
            result.goals_error = "cannot read " + result.boot + " from the image";
        } else if (const thps4::Goals goals = thps4::read_disc(overlay, exe, result.goals_error); !goals.empty()) {
            goal_files.emplace_back(thps4::kFile, thps4::write_goals(goals));
            for (const ls::ImportedItemFile& item : ls::kThps4ItemFiles) {
                const auto entry = wad->find(item.disc);
                std::vector<std::uint8_t> model;
                if (!entry || !wad->read(*entry, model) || model.empty()) {
                    result.goals_error = std::string("the disc lacks ") + item.disc;
                    goal_files.clear();
                    break;
                }
                goal_files.emplace_back(item.file, std::move(model));
            }
        }
        if (!goal_files.empty()) {
            manifest += "\n[goals]\n";
            result.goal_levels = static_cast<int>(thps4::kLevels);
        }
        for (const auto& [name, data] : goal_files) {
            std::ofstream out(work / name, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            out.close();
            if (!out) {
                error = cannot_write((work / name));
                fs::remove_all(work, ec);
                return false;
            }
            manifest += name + " = " + std::to_string(data.size()) + " " + sha256_bytes(data.data(), data.size()) + "\n";
        }
    }
    result.bytes = done;
    // the other assets (PSXAssets A1), each kind on its own
    {
        std::vector<std::uint8_t> exe;
        if (const auto boot = image->find(result.boot); !boot || boot->directory || !image->read(*boot, exe, 8u << 20)) {
            exe.clear();
        }
        const auto step = [&](std::uint64_t bytes) { return !progress || progress(std::min(done + bytes, total), total); };
        std::string sections;
        if (!import_ps1_assets({*image, *wad, exe, result.set}, kinds, work, final_dir, step, sections)) {
            error = "stopped";
            fs::remove_all(work, ec);
            return false;
        }
        manifest += sections;
        result.assets = im::parse_manifest(sections);
        if (result.set == ls::kThps1 && std::none_of(result.assets.begin(), result.assets.end(), [](const im::KindState& s) { return s.version > 0; })) {
            const auto why = std::find_if(result.assets.begin(), result.assets.end(), [](const im::KindState& s) { return !s.error.empty(); });
            error = "nothing could be read from this THPS1 disc" + (why == result.assets.end() ? std::string() : ": " + why->error);
            fs::remove_all(work, ec);
            return false;
        }
    }
    {
        std::ofstream out(work / "manifest.ini", std::ios::binary | std::ios::trunc);
        out << manifest;
        out.flush();   // (a full disk shows here, not before)
        if (!out) {
            error = cannot_write(work / "manifest.ini");
            fs::remove_all(work, ec);
            return false;
        }
    }
    if (!put_in_place(work, final_dir, ec)) {
        error = "cannot put the files in " + final_dir.string() + ": " + ec.message();
        fs::remove_all(work, ec);
        return false;
    }
    return true;
}

}  // namespace

bool import_ps1_levels(const fs::path& image_path, const fs::path& imported_root, LevelImport& result,
                       const std::function<bool(std::uint64_t, std::uint64_t)>& progress, std::string& error, unsigned kinds) {
    result = {};
    std::error_code ec;
    DreamcastDisc dreamcast;
    const bool folder = fs::is_directory(image_path, ec);
    if (folder || !ZipArchive::is_zip(image_path)) {
        std::string why;
        const int found = open_dreamcast(image_path, dreamcast, why);
        if (found == 1) {
            return import_image({}, &dreamcast, image_path, imported_root, result, progress, error, kinds);
        }
        if (folder) {
            if (const fs::path zip = dreamcast_zip_in(image_path); !zip.empty()) {
                return import_ps1_levels(zip, imported_root, result, progress, error, kinds);
            }
            error = why.empty() ? "no disc of THPS1 in " + image_path.filename().string() : why;
            return false;
        }
        fs::path track;
        if (found == 0) {
            error = why;
        }
        return found != 0 && image_track(image_path, track, error) && import_image(track, nullptr, image_path, imported_root, result, progress, error, kinds);
    }
    auto zip = ZipArchive::open(image_path, error);
    if (!zip) {
        return false;
    }
    const std::vector<ZipArchive::Entry> images = zipped_ps1_images(*zip);
    fs::create_directories(imported_root, ec);
    if (images.empty()) {
        const DreamcastZip plan = dreamcast_in_zip(image_path);
        if (plan.empty()) {
            error = "no PlayStation or Dreamcast disc image in " + image_path.filename().string();
            return false;
        }
        const fs::path unpacked = imported_root / "disc.part";
        const bool added = open_dreamcast_zip(image_path, plan, unpacked, dreamcast, [&] { return !progress || progress(0, 0); }, error) &&
                           import_image({}, &dreamcast, image_path, imported_root, result, progress, error, kinds);
        dreamcast.image.reset();
        fs::remove_all(unpacked, ec);
        return added;
    }
    bool done = false;
    for (const ZipArchive::Entry& entry : images) {   // (a zip of several discs: the first that is THPS1's, THPS3's or THPS4's)
        const fs::path unpacked = imported_root / ("disc.part" + lower_extension(entry.name));
        done = unpack_image(*zip, entry, unpacked, kinds, progress, error);
        if (done) {
            const int found = open_dreamcast(unpacked, dreamcast, error);
            done = found != 0 && import_image(unpacked, found == 1 ? &dreamcast : nullptr, image_path, imported_root, result, progress, error, kinds);
        }
        dreamcast.image.reset();
        fs::remove(unpacked, ec);
        if (done || error == "stopped") {
            break;
        }
    }
    return done;
}

// The movies and songs of an open disc as the import writes them: THPS1's songs are a tenth of the films they come out of
static std::uint64_t media_bytes(DiscImage& image, int set, unsigned kinds) {
    return ps1_asset_disc_bytes(image, set, kinds & im::bit(im::kFilms)) + ps1_asset_disc_bytes(image, set, kinds & im::bit(im::kMusic)) / (set == ls::kThps1 ? 10 : 1);
}
// An image that is not in a zip, opened
static std::unique_ptr<DiscImage> open_disc(const fs::path& path, int set) {
    std::string ignored;
    if (set == ls::kThps1) {
        DreamcastDisc disc;
        return open_dreamcast(path, disc, ignored) == 1 ? std::move(disc.image) : nullptr;
    }
    fs::path track;
    return image_track(path, track, ignored) ? DiscImage::open(track, ignored) : nullptr;
}

std::uint64_t ps1_import_room(const fs::path& path, int set, unsigned kinds) {
    std::string ignored;
    if (set == kPs1Zipped) {   // which game it is shows once it is unpacked: THPS1's 625 MB of movies and songs are the most
        std::uint64_t largest = 0;
        if (auto zip = ZipArchive::open(path, ignored)) {
            for (const ZipArchive::Entry& entry : zipped_ps1_images(*zip)) {
                largest = std::max(largest, entry.size);
            }
        }
        std::error_code ec;
        const fs::path zip = fs::is_directory(path, ec) ? dreamcast_zip_in(path) : path;
        largest = largest != 0 || zip.empty() ? largest : dreamcast_in_zip(zip).bytes;
        return largest == 0 ? 0 : largest + ((kinds & im::kMediaKinds) != 0 ? 700ull << 20 : 60ull << 20);
    }
    const auto image = open_disc(path, set);
    return image ? media_bytes(*image, set, kinds) + (60ull << 20) : 0;   // the songs and movies, then the rest: THPS1's 56 MB is the most
}

std::uint64_t ps1_media_bytes(const fs::path& path, int set, bool& about) {
    about = set == kPs1Zipped;
    if (!about) {
        const auto image = open_disc(path, set);
        if (!image) {
            return 0;
        }
        const std::uint64_t bytes = media_bytes(*image, set, im::kMediaKinds);
        if (set == ls::kThps1) {   // the films are written without their stuffing (sfd_film.hpp), which only reading them whole would measure: 863 MB become 342
            constexpr std::uint64_t ten = 10ull << 20;
            const std::uint64_t films = ps1_asset_disc_bytes(*image, set, im::bit(im::kFilms));
            about = films != 0;
            return about ? std::max(ten, (bytes - films + films * 2 / 5 + ten / 2) / ten * ten) : bytes;
        }
        // THPS3's and THPS4's songs are shorter than the file they are interleaved in: by the lengths in the disc's program
        std::string boot, ignored;
        std::vector<std::uint8_t> exe;
        const std::uint64_t file = ps1_asset_disc_bytes(*image, set, im::bit(im::kMusic));
        if (file != 0 && ps1_disc_level_set(*image, boot, ignored) == set) {
            if (const auto entry = image->find(boot); entry && image->read(*entry, exe, 4u << 20)) {
                std::uint64_t sectors = 0;
                for (const std::int32_t length : ps1_exe_songs(exe, static_cast<std::uint32_t>(file / im::kSectorBytes / 8))) {
                    sectors += length > 0 ? static_cast<std::uint64_t>(length) : 0;
                }
                return sectors == 0 ? bytes : bytes - file + std::min(file, sectors * im::kSectorBytes);
            }
        }
        return bytes;
    }
    std::error_code ec;
    const fs::path zip = fs::is_directory(path, ec) ? dreamcast_zip_in(path) : path;
    if (!zip.empty() && !dreamcast_in_zip(zip).empty()) {
        return 400ull << 20;
    }
    std::string names, ignored;   // as they were measured, of the American discs
    const fs::path file = path.filename();
    for (const auto c : file.native()) {
        names += c > 0 && c < 0x7f ? static_cast<char>(std::tolower(static_cast<int>(c))) : '?';
    }
    if (auto opened = ZipArchive::open(path, ignored)) {
        for (const ZipArchive::Entry& entry : zipped_ps1_images(*opened)) {
            names += "\n" + entry.name;
        }
    }
    std::transform(names.begin(), names.end(), names.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto named = [&names](const char* number) {
        return names.find(std::string("skater ") + number) != std::string::npos || names.find(std::string("thps") + number) != std::string::npos;
    };
    return (named("3") ? 460ull : named("4") ? 550ull : 500ull) << 20;
}

bool ps1_levels_imported(const fs::path& imported_root, int set, std::string* image) {
    const char* folder = im::set_folder(set);
    if (folder == nullptr || *folder == '\0') {
        return false;
    }
    std::ifstream in(imported_root / folder / "manifest.ini", std::ios::binary);
    if (!in || (set == ls::kThps1 && im::retired(std::string(std::istreambuf_iterator<char>(in), {})))) {
        return false;
    }
    in.clear();
    in.seekg(0);
    std::string line;
    while (image != nullptr && std::getline(in, line)) {
        if (line.rfind("image = ", 0) == 0) {
            *image = line.substr(8);
            while (!image->empty() && (image->back() == '\r' || image->back() == '\n')) {
                image->pop_back();
            }
        }
    }
    return true;
}

bool ps1_levels_whole(const fs::path& imported_root, int set) {
    const fs::path folder = imported_root / im::set_folder(set);
    std::map<std::string, std::uint64_t> sizes;
    std::ifstream in(folder / "manifest.ini", std::ios::binary);
    std::string line;
    for (bool files = false; std::getline(in, line);) {
        if (!line.empty() && line[0] == '[') {
            files = line.rfind("[files]", 0) == 0;
        } else if (const std::size_t equals = line.find(" = "); files && equals != std::string::npos) {
            sizes[line.substr(0, equals)] = std::strtoull(line.c_str() + equals + 3, nullptr, 10);
        }
    }
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(set, &count);
    for (int k = 0; k < count; ++k) {
        for (const std::string& name : ls::imported_files(set, levels[k])) {
            std::error_code ec;
            const std::uintmax_t size = fs::file_size(folder / name, ec);
            const auto wrote = sizes.find(name);
            if (ec || (wrote != sizes.end() && wrote->second != size)) {
                return false;
            }
        }
    }
    return true;
}

bool ps1_levels_sound(const fs::path& imported_root, int set) {
    const std::vector<std::string> banks = ls::imported_banks(set);
    std::error_code ec;
    return !banks.empty() && std::all_of(banks.begin(), banks.end(), [&](const std::string& bank) {
        return fs::is_regular_file(imported_root / ls::imported_folder(set) / (bank + ".sfx"), ec);
    });
}

bool ps1_levels_gaps(const fs::path& imported_root, int set) {
    const char* folder = ls::imported_folder(set);
    std::error_code ec;
    return folder != nullptr && *folder != '\0' && fs::is_regular_file(imported_root / folder / ls::kGapsFile, ec);
}

bool ps1_levels_goals(const fs::path& imported_root, int set) {
    if (set == ls::kThps4) {
        const fs::path folder = imported_root / ls::imported_folder(set);
        std::ifstream in(folder / thps4::kFile, std::ios::binary);
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
        std::error_code ec;
        return !thps4::parse_goals(bytes).empty() && std::all_of(std::begin(ls::kThps4ItemFiles), std::end(ls::kThps4ItemFiles), [&](const ls::ImportedItemFile& f) {
            return fs::is_regular_file(folder / f.file, ec);
        });
    }
    if (set != ls::kThps3) {
        return false;
    }
    // an import from before ClassicCareer C3 ("OTGL") has no contests' judges: Settings asks for the disc again
    std::ifstream in(imported_root / ls::imported_folder(set) / ls::kGoalsFile, std::ios::binary);
    char magic[4] = {};
    return in.read(magic, 4) && std::string(magic, 4) == "OTG2";
}

bool ps1_levels_items(const fs::path& imported_root, int set) {
    std::error_code ec;
    return set != ls::kThps3 || fs::is_regular_file(imported_root / ls::imported_folder(set) / ls::kThps3Items.file, ec);
}

void tidy_imports(const fs::path& imported_root) {
    std::error_code ec;
    for (const int set : {ls::kThps1, ls::kThps3, ls::kThps4}) {
        const fs::path final_dir = imported_root / im::set_folder(set);
        fs::path aside = final_dir;
        aside += ".old";
        if (fs::is_directory(aside, ec)) {
            if (fs::exists(final_dir, ec)) {
                fs::remove_all(aside, ec);
            } else {
                fs::rename(aside, final_dir, ec);
            }
        }
    }
    std::vector<fs::path> left;
    for (fs::directory_iterator it(imported_root, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        std::error_code skip;
        const auto age = fs::file_time_type::clock::now() - it->last_write_time(skip);
        if (!skip && age > std::chrono::hours(1) && (name.rfind("disc.part", 0) == 0 || (name.size() > 5 && name.compare(name.size() - 5, 5, ".part") == 0))) {
            left.push_back(it->path());
        }
    }
    for (const fs::path& path : left) {
        fs::remove_all(path, ec);
    }
}

bool remove_ps1_levels(const fs::path& imported_root, int set, std::string& error) {
    const char* folder = im::set_folder(set);
    if (folder == nullptr || *folder == '\0') {
        error = "not an imported level set";
        return false;
    }
    std::error_code ec;
    fs::remove(imported_root / folder / "manifest.ini", ec);   // first: a removal that stops half-way (a file in use) is then no import, never one that lacks files
    if (!ec) {
        fs::remove_all(imported_root / folder, ec);
    }
    if (ec) {
        error = "cannot delete " + (imported_root / folder).string() + ": " + ec.message();
        return false;
    }
    return true;
}

}  // namespace thpsource2
