// Part of opentony_launcher_core_test: THPS1's Dreamcast disc in every form a player may have it in (core/dreamcast_disc.hpp), built from made-up files, and the player's own
// discs when OPENTONY_DC_DISCS names them: "IMAGE=LIST" pairs parted by '|', the list from scripts/play/dc/list_disc.py
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "chd.hpp"
#include "dreamcast_disc.hpp"
#include "flac_frames.hpp"
#include "game_files.hpp"
#include "film_library.hpp"
#include "launcher/disc_music.hpp"
#include "neversoft_wad.hpp"
#include "ps1_assets.hpp"
#include "pvr.hpp"
#include "runtime/adx_audio.hpp"
#include "runtime/imported_assets.hpp"
#include "sfd_audio.hpp"
#include "sfd_film.hpp"
#include "skater_model.hpp"
#include "song_library.hpp"

using namespace thpsource2;
namespace fs = std::filesystem;

std::vector<std::uint8_t> made_psx6(std::uint32_t seed);   // psx6_convert_test.cpp
std::vector<std::uint8_t> made_skater6(bool boombox);

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                \
        }                                                                                \
    } while (0)

using Bytes = std::vector<std::uint8_t>;

void le(Bytes& out, std::uint64_t v, int bytes) {
    for (int k = 0; k < bytes; ++k) out.push_back(k < 8 ? static_cast<std::uint8_t>(v >> (8 * k)) : std::uint8_t{0});
}
void be(Bytes& out, std::uint64_t v, int bytes) {
    for (int k = bytes - 1; k >= 0; --k) out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
}
void put(Bytes& at, std::size_t from, const std::string& text) { std::memcpy(at.data() + from, text.data(), text.size()); }
void both(Bytes& s, std::size_t at, std::uint32_t v) {   // ISO 9660's little- and big-endian pair
    for (int k = 0; k < 4; ++k) {
        s[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
        s[at + 7 - static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
    }
}
void write(const fs::path& path, const Bytes& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
void write(const fs::path& path, const std::string& text) { write(path, Bytes(text.begin(), text.end())); }
std::string name_of(const char* start, int k) { return start + std::to_string(k) + ".BMP"; }

using Sectors = std::vector<Bytes>;   // of 2048 bytes

// The program: a skater with eight decks (two rows' worth of a table 0x16c apart), its addresses from 0x8c010000
Bytes program() {
    Bytes b(5000, 0);
    std::size_t strings = 3000;
    const auto text = [&](std::size_t at, const std::string& s) {
        const std::uint32_t v = 0x8c010000u + static_cast<std::uint32_t>(strings);
        for (int k = 0; k < 4; ++k) b[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
        put(b, strings, s);
        strings += s.size() / 4 * 4 + 4;
    };
    text(400, "hawk");
    text(404, "hawk_2p");
    text(400 + 0x30, "Some One");
    for (std::size_t k = 0; k < 8; ++k) {
        text(400 + 0x6c + k * 0x20, "b1hawk0" + std::to_string(k + 1) + ".bmp");
        text(400 + 0x70 + k * 0x20, "Deck " + std::to_string(k));
    }
    return b;
}
Bytes art() {
    opentony::runtime::decks::Picture p{64, 256, std::vector<std::uint32_t>(64 * 256, 0x203040)};
    return opentony::runtime::decks::encode(p);
}
// A board of 64x256 in 565, every row of its own green, red left and blue right
Bytes board() {
    Bytes b;
    for (const char c : std::string("GBIX")) b.push_back(static_cast<std::uint8_t>(c));
    le(b, 8, 4);
    le(b, 0, 8);
    for (const char c : std::string("PVRT")) b.push_back(static_cast<std::uint8_t>(c));
    le(b, 64 * 256 * 2 + 8, 4);
    le(b, 0x0901, 4);
    le(b, 64, 2);
    le(b, 256, 2);
    for (unsigned y = 0; y < 256; ++y) {
        for (unsigned x = 0; x < 64; ++x) le(b, (x < 32 ? 31u << 11 : 31u) | (y / 4) << 5, 2);
    }
    return b;
}
// An .adx of `blocks` blocks a channel, its last sample but three left out
Bytes song(int channels, int blocks) {
    Bytes b;
    be(b, 0x8000, 2);
    be(b, 0x1c, 2);
    b.insert(b.end(), {3, 18, 4, static_cast<std::uint8_t>(channels)});
    be(b, 44100, 4);
    be(b, static_cast<std::uint64_t>(blocks) * 32 - 3, 4);
    be(b, 500, 2);
    b.resize(26, 0);
    for (const char c : std::string("(c)CRI")) b.push_back(static_cast<std::uint8_t>(c));
    for (int k = 0; k < blocks * channels; ++k) {
        be(b, static_cast<std::uint64_t>(100 + 13 * k), 2);
        for (int n = 0; n < 16; ++n) b.push_back(static_cast<std::uint8_t>(k * 31 + n * 57));
    }
    be(b, 0x8001, 2);   // the end mark
    b.resize(b.size() + 34, 0);
    return b;
}
// A film's pictures alone: 96x64, 30 a second, three of them with a run of zeros behind each
Bytes video(std::size_t zeros) {
    Bytes b{0, 0, 1, 0xb3, 0x06, 0x00, 0x40, 0x15, 0, 0, 7, 9, 9, 9};
    for (std::uint8_t k = 0; k < 3; ++k) {
        b.insert(b.end(), {0, 0, 1, 0, 5, k, 0, 0, 1, 1, 9, 0, 0, 3, k, 0x80});
        b.insert(b.end(), k == 2 ? 0 : zeros, 0);
    }
    b.insert(b.end(), {0, 0, 1, 0xb7});
    return b;
}
// It in a film: a system head, padding, picture packets with start codes in them, the sound in uneven pieces behind each kind of packet head
Bytes film(const Bytes& sound) {
    Bytes b;
    const auto packet = [&b](std::uint8_t id, const Bytes& head, const Bytes& body) {
        b.insert(b.end(), {0, 0, 1, 0xba, 0x21, 0, 1, 0, 1, 0x80, 0, 1});
        b.insert(b.end(), {0, 0, 1, id});
        be(b, head.size() + body.size(), 2);
        b.insert(b.end(), head.begin(), head.end());
        b.insert(b.end(), body.begin(), body.end());
    };
    packet(0xbb, {}, Bytes(12, 0x80));
    packet(0xbe, {}, Bytes(2000, 0xff));
    const Bytes heads[] = {{0xff, 0xff, 0x40, 0x20, 0x21, 0, 1, 0, 1}, {0x0f}, {0x31, 0, 1, 0, 1, 0x11, 0, 1, 0, 1}, {0xff, 0x0f}};
    const Bytes pictures = video(5000);
    for (std::size_t at = 0; at < pictures.size(); at += 700) {
        packet(0xe0, at == 0 ? Bytes{0xff, 0x60, 0x2e, 0x31, 0, 1, 0, 1, 0x11, 0, 1, 0, 1} : Bytes{0xff, 0x0f},
               Bytes(pictures.begin() + static_cast<std::ptrdiff_t>(at), pictures.begin() + static_cast<std::ptrdiff_t>(std::min(at + 700, pictures.size()))));
    }
    std::size_t k = 0;
    for (std::size_t at = 0; at < sound.size(); ++k) {
        packet(0xe0, {0x0f}, {0, 0, 1, 0xc0, 0, 9, 1, 2, 3, 4, 5, 6, 7, 8, 9});
        const std::size_t size = std::min<std::size_t>(200 + 77 * k, sound.size() - at);
        packet(0xc0, heads[k % 4], Bytes(sound.begin() + static_cast<std::ptrdiff_t>(at), sound.begin() + static_cast<std::ptrdiff_t>(at + size)));
        at += size;
    }
    b.insert(b.end(), {0, 0, 1, 0xb9});
    b.resize(b.size() + 3000, 0);
    return b;
}

// The files' area: track 3 with the volume and some files, track 5 with the others. `base`: what its addresses count from
struct Disc {
    std::map<std::string, Bytes> files;
    Sectors three, five;
    std::uint32_t lba5 = 0;
};
Disc make_disc(std::uint32_t lba5, std::uint32_t base = 45000, int version = 6, const std::string& product = "T40204D 50") {
    Disc d;
    d.lba5 = lba5;
    const auto body = [](const std::string& name, std::size_t size, const std::string& start) {
        Bytes b(size);
        std::uint32_t r = static_cast<std::uint32_t>(size) * 77u + static_cast<std::uint8_t>(name[1]);
        for (std::uint8_t& v : b) {
            r = r * 1103515245u + 12345u;
            v = static_cast<std::uint8_t>(r >> 16);
        }
        std::memcpy(b.data(), start.data(), start.size());
        return b;
    };
    d.files["1ST_READ.BIN"] = program();
    d.files["HAWK.PSX"] = body("HAWK.PSX", 9001, std::string(1, static_cast<char>(version)) + std::string("\0\2\0", 3));
    d.files["TEST.BIN"] = {};   // (the real disc has two empty files)
    std::uint32_t seed = 0;
    namespace im = opentony::runtime::imported;
    for (const auto& level : im::dreamcast::kLevelFiles) {   // the levels, but one whose third file does not hold together; one car of the three
        for (const char* file : level) {
            std::string name = file != nullptr ? file : "";
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            if (!name.empty()) {
                d.files[name] = name == "SKJAMO2.PSX" ? body(name, 900, std::string("\6\0\2\0", 4)) : made_psx6(++seed);
            }
        }
    }
    d.files["C_VAN.PSX"] = made_psx6(99);
    d.files["BURNQ.PSX"] = made_skater6(false);   // (HAWK.PSX above does not convert, and LASEK.PSX is no skater)
    d.files["MUSKA.PSX"] = made_skater6(true);
    d.files["LASEK.PSX"] = made_psx6(98);
    d.files["ITEMS.PSX"] = made_psx6(97);
    d.files["SKMEDALS.PSX"] = body("SKMEDALS.PSX", 900, std::string("\6\0\2\0", 4));   // (does not hold together: the game's own medals stay)
    d.files["B1HAWK01.BMP"] = art();
    d.files["B1ACTI01.BMP"] = art();   // (not in the program, no board)
    d.files["B1LOCK01.BMP"] = art();
    d.files["B_HAWK01.PVR"] = board();
    d.files["DK.SFD"] = film(song(2, 40));
    d.files["AIM.SFD"] = film(song(1, 33));
    d.files["ATVILOGO.SFD"] = video(300);   // (bare, as on the disc: not taken)
    d.files["NEVER.SFD"] = body("NEVER.SFD", 5000, "no film");
    d.files["MUSIC.TXT"] = {'"', 'A', '"'};
    for (int k = 0; k < 50; ++k) {   // (a list of two sectors)
        d.files[name_of("LOAD_", k)] = body(name_of("LOAD_", k), 100 + static_cast<std::size_t>(k) * 97, "BM");
    }
    d.three.assign(24, Bytes(2048, 0));
    put(d.three[0], 0, "SEGA SEGAKATANA SEGA ENTERPRISES17A4 GD-ROM1/1    E     0799A10 " + product + "V1.001");
    Bytes& volume = d.three[16];
    put(volume, 0, "\1CD001\1");
    put(d.three[17], 0, "\xff" "CD001\1");
    std::vector<Bytes> records;
    const auto record = [&](const std::string& name, std::uint32_t at, std::uint32_t size, bool folder) {
        Bytes r(33 + name.size() + (name.size() % 2 == 0 ? 1 : 0), 0);
        r[0] = static_cast<std::uint8_t>(r.size());
        both(r, 2, at);
        both(r, 10, size);
        r[25] = folder ? 2 : 0;
        r[32] = static_cast<std::uint8_t>(name.size());
        put(r, 33, name);
        return r;
    };
    records.push_back(record(std::string(1, '\0'), base + 20, 6144, true));
    records.push_back(record("\1", base + 20, 6144, true));
    std::memcpy(volume.data() + 156, records[0].data(), 34);
    int k = 0;
    for (const auto& [name, bytes] : d.files) {
        const bool last = k++ % 2 == 1 || name == "HAWK.PSX";
        Sectors& to = last ? d.five : d.three;
        records.push_back(record(name + ";1", (last ? lba5 : base) + static_cast<std::uint32_t>(to.size()), static_cast<std::uint32_t>(bytes.size()), false));
        for (std::size_t at = 0; at < bytes.size(); at += 2048) {
            Bytes s(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(std::min(at + 2048, bytes.size())));
            s.resize(2048, 0);
            to.push_back(std::move(s));
        }
    }
    std::size_t sector = 20, at = 0;
    for (const Bytes& r : records) {
        if (at + r.size() > 2048) {
            ++sector;
            at = 0;
        }
        std::memcpy(d.three[sector].data() + at, r.data(), r.size());
        at += r.size();
    }
    return d;
}

Bytes cooked(const Sectors& sectors) {
    Bytes out;
    for (const Bytes& s : sectors) out.insert(out.end(), s.begin(), s.end());
    return out;
}
Bytes raw(const Sectors& sectors, std::uint32_t lba) {   // 2352-byte sectors with their address
    Bytes out;
    for (const Bytes& s : sectors) {
        const std::uint32_t a = lba++ + 150;
        const auto bcd = [](std::uint32_t v) { return static_cast<std::uint8_t>(v / 10 * 16 + v % 10); };
        out.push_back(0);
        out.insert(out.end(), 10, 0xff);
        out.insert(out.end(), {0, bcd(a / 4500), bcd(a / 75 % 60), bcd(a % 75), 1});
        out.insert(out.end(), s.begin(), s.end());
        out.insert(out.end(), 288, 0x5a);
    }
    return out;
}
Bytes sound(std::size_t sectors) { return Bytes(sectors * 2352, 0x21); }

bool same(DreamcastDisc& disc, const Disc& made) {
    if (!disc.image || disc.image->list(disc.image->root()).size() != made.files.size()) {
        return false;
    }
    for (const auto& [name, bytes] : made.files) {
        const auto entry = disc.image->find(name);
        Bytes got;
        if (!entry || !disc.image->holds(*entry) || !disc.image->read(*entry, got, 1u << 20) || got != bytes) {
            std::fprintf(stderr, "%s differs\n", name.c_str());
            return false;
        }
    }
    return disc.missing.empty();
}
bool opens(const fs::path& path, const Disc& made) {
    DreamcastDisc disc;
    std::string error;
    const int result = open_dreamcast(path, disc, error);
    if (result != 1) {
        std::fprintf(stderr, "%s: %d %s\n", path.filename().string().c_str(), result, error.c_str());
    }
    return result == 1 && disc.region == "Europe" && (disc.product == "T40204D" || fs::is_directory(path)) && same(disc, made);
}
std::string refusal(const fs::path& path) {   // "" when it is taken, "-" when it is no Dreamcast disc
    DreamcastDisc disc;
    std::string error;
    const int result = open_dreamcast(path, disc, error);
    return result == 1 ? "" : result < 0 ? "-" : error;
}

void write_stored_zip(const fs::path& path, const std::vector<std::pair<std::string, Bytes>>& files) {
    Bytes out, list;
    for (const auto& [name, data] : files) {
        const auto crc = static_cast<std::uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size())));
        Bytes common;
        le(common, 20, 2), le(common, 0, 8), le(common, crc, 4), le(common, data.size(), 4), le(common, data.size(), 4), le(common, name.size(), 2), le(common, 0, 2);
        le(list, 0x02014b50, 4), le(list, 20, 2);
        list.insert(list.end(), common.begin(), common.end());
        le(list, 0, 10), le(list, out.size(), 4);
        list.insert(list.end(), name.begin(), name.end());
        le(out, 0x04034b50, 4);
        out.insert(out.end(), common.begin(), common.end());
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), data.begin(), data.end());
    }
    const std::size_t start = out.size();
    out.insert(out.end(), list.begin(), list.end());
    le(out, 0x06054b50, 4), le(out, 0, 4), le(out, files.size(), 2), le(out, files.size(), 2), le(out, list.size(), 4), le(out, start, 4), le(out, 0, 2);
    write(path, out);
}
bool zip_opens(const fs::path& zip, const Disc& made, std::string* why = nullptr) {
    const fs::path folder = zip.parent_path() / "unpacked";
    DreamcastDisc disc;
    std::string error;
    const DreamcastZip plan = dreamcast_in_zip(zip);
    const bool ok = open_dreamcast_zip(zip, plan, folder, disc, {}, error) && same(disc, made);
    if (why != nullptr) {
        *why = error;
    } else if (!ok) {
        std::fprintf(stderr, "%s: %s\n", zip.filename().string().c_str(), error.c_str());
    }
    disc.image.reset();
    fs::remove_all(folder);
    return ok;
}

// ---- FLAC: a frame of 16-bit stereo, written each way the decoder reads ----
struct BitWriter {
    Bytes bytes;
    int used = 0;
    void put(std::uint64_t v, int count) {
        while (count-- > 0) {
            if (used == 0) bytes.push_back(0);
            bytes.back() = static_cast<std::uint8_t>(bytes.back() | (((v >> count) & 1) << (7 - used)));
            used = (used + 1) % 8;
        }
    }
};
enum class Coding { Verbatim, Fixed, Lpc, Escape };
Bytes flac_frame(const std::vector<std::int32_t>& left, const std::vector<std::int32_t>& right, Coding coding, int channels) {
    const std::size_t n = left.size();
    BitWriter w;
    w.put(0xfff8, 16);
    w.put(7, 4), w.put(9, 4), w.put(static_cast<std::uint64_t>(channels), 4), w.put(4, 3), w.put(0, 1), w.put(0, 8), w.put(n - 1, 16);
    w.put(flac::detail::crc(w.bytes.data(), w.bytes.size(), 8, 0x07), 8);
    std::vector<std::int32_t> a = left, b = right;
    for (std::size_t k = 0; k < n && channels >= 8; ++k) {
        const std::int32_t side = left[k] - right[k], mid = (left[k] + right[k]) >> 1;
        a[k] = channels == 9 ? side : channels == 10 ? mid : left[k];
        b[k] = channels == 9 ? right[k] : side;
    }
    for (int c = 0; c < 2; ++c) {
        const std::vector<std::int32_t>& s = c == 0 ? a : b;
        const int width = (c == 0 && channels == 9) || (c == 1 && (channels == 8 || channels == 10)) ? 17 : 16;
        const auto plain = [&](std::int64_t v, int bits) { w.put(static_cast<std::uint64_t>(v) & ((std::uint64_t{1} << bits) - 1), bits); };
        if (coding == Coding::Verbatim) {
            w.put(1 << 1, 8);
            for (const std::int32_t v : s) plain(v, width);
            continue;
        }
        w.put(static_cast<std::uint64_t>(coding == Coding::Lpc ? 33 : 10) << 1, 8);   // order 2
        plain(s[0], width), plain(s[1], width);
        if (coding == Coding::Lpc) {
            w.put(3, 4), w.put(1, 5), plain(4, 4), plain(-2, 4);   // 4 bits each, a shift of 1: 2 x the last, less the one before
        }
        w.put(1, 2), w.put(1, 4);   // 5-bit parameters, two partitions
        for (std::size_t part = 0; part < 2; ++part) {
            w.put(coding == Coding::Escape ? 31 : 11, 5);
            if (coding == Coding::Escape) w.put(20, 5);
            for (std::size_t k = part == 0 ? 2 : n / 2; k < n / 2 * (part + 1); ++k) {
                const std::int64_t r = std::int64_t{s[k]} - 2 * std::int64_t{s[k - 1]} + s[k - 2];
                if (coding == Coding::Escape) {
                    plain(r, 20);
                    continue;
                }
                const std::uint64_t v = static_cast<std::uint64_t>(r < 0 ? -r * 2 - 1 : r * 2);
                for (std::uint64_t q = v >> 11; q > 0; --q) w.put(0, 1);
                w.put(1, 1), w.put(v & 0x7ff, 11);
            }
        }
    }
    w.used = 0;
    be(w.bytes, flac::detail::crc(w.bytes.data(), w.bytes.size(), 16, 0x8005), 2);
    return w.bytes;
}

void test_flac() {
    std::vector<std::int32_t> left(600), right(600);
    std::uint32_t r = 5;
    for (std::size_t k = 0; k < left.size(); ++k) {
        r = r * 1103515245u + 12345u;
        left[k] = static_cast<std::int16_t>(r >> 16);
        right[k] = k % 7 == 0 ? -32768 : static_cast<std::int32_t>(k) * 50;
    }
    for (const Coding coding : {Coding::Verbatim, Coding::Fixed, Coding::Lpc, Coding::Escape}) {
        for (const int channels : {1, 8, 9, 10}) {
            Bytes in = flac_frame(left, right, coding, channels);
            const std::size_t size = in.size();
            in.push_back(0x99);
            Bytes out(2400);
            std::size_t used = 0;
            CHECK(flac::decode(in.data(), in.size(), out.data(), 600, used) && used == size);
            bool good = true;
            for (std::size_t k = 0; k < 600; ++k) {
                good = good && static_cast<std::int16_t>(out[4 * k] << 8 | out[4 * k + 1]) == left[k] && static_cast<std::int16_t>(out[4 * k + 2] << 8 | out[4 * k + 3]) == right[k];
            }
            CHECK(good);
            for (std::size_t k = 0; k < size; k += 37) {   // any damage is seen, and nothing worse comes of it
                Bytes bad = in;
                bad[k] ^= 0x10;
                CHECK(!flac::decode(bad.data(), bad.size(), out.data(), 600, used));
            }
            CHECK(!flac::decode(in.data(), size / 2, out.data(), 600, used));
        }
    }
}

// ---- a GD-ROM's CHD: cdzl, and cdfl for the hunks that hold `flac_sector` of the disc and all sound ----
Bytes deflated(const Bytes& in) {
    z_stream z{};
    deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    Bytes out(deflateBound(&z, static_cast<uLong>(in.size())));
    z.next_in = const_cast<Bytef*>(in.data());
    z.avail_in = static_cast<uInt>(in.size());
    z.next_out = out.data();
    z.avail_out = static_cast<uInt>(out.size());
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
}
struct ChdTrack {
    bool data;
    Bytes sectors;          // raw
    std::uint32_t frames;   // with the gap to the next
};
void write_gd_chd(const fs::path& path, const std::vector<ChdTrack>& tracks, std::uint32_t flac_sector, bool damage) {
    constexpr std::size_t kHunk = 8 * 2448;
    Bytes frames, meta;
    std::uint32_t lba = 0;
    std::size_t flac_hunk = 0;
    std::vector<std::string> texts;
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        if (flac_sector >= lba && flac_sector < lba + tracks[t].frames) {
            flac_hunk = (frames.size() / 2448 + flac_sector - lba) / 8;
        }
        for (std::size_t at = 0; at < tracks[t].sectors.size(); at += 2352) {
            frames.insert(frames.end(), tracks[t].sectors.begin() + static_cast<std::ptrdiff_t>(at), tracks[t].sectors.begin() + static_cast<std::ptrdiff_t>(at + 2352));
            frames.insert(frames.end(), 96, 0);
        }
        const std::size_t whole = (tracks[t].frames + 3) / 4 * 4;
        frames.resize(frames.size() + (whole - tracks[t].sectors.size() / 2352) * 2448, 0);
        texts.push_back("TRACK:" + std::to_string(t + 1) + " TYPE:" + (tracks[t].data ? "MODE1_RAW" : "AUDIO") + " SUBTYPE:NONE FRAMES:" + std::to_string(tracks[t].frames) +
                        " PAD:0 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0");
        lba += tracks[t].frames;
    }
    frames.resize((frames.size() + kHunk - 1) / kHunk * kHunk, 0);
    Bytes data, raw_map;
    BitWriter map;
    for (int k = 0; k < 16; ++k) map.put(4, 4);
    struct Hunk {
        int type;
        std::size_t length;
        std::uint64_t at;
        std::uint16_t crc;
    };
    std::vector<Hunk> hunks;
    std::size_t meta_bytes = 0;
    for (const std::string& t : texts) meta_bytes += 16 + t.size() + 1;
    const std::uint64_t first = 124 + meta_bytes;
    std::int64_t zero_hunk = -1;
    for (std::size_t h = 0; h * kHunk < frames.size(); ++h) {
        const std::uint8_t* p = frames.data() + h * kHunk;
        const bool zero = std::all_of(p, p + kHunk, [](std::uint8_t v) { return v == 0; });
        if (zero && zero_hunk >= 0) {
            hunks.push_back({5, 0, static_cast<std::uint64_t>(zero_hunk), 0});
            continue;
        }
        zero_hunk = zero ? static_cast<std::int64_t>(h) : zero_hunk;
        Bytes sectors, packed;
        for (int f = 0; f < 8; ++f) sectors.insert(sectors.end(), p + f * 2448, p + f * 2448 + 2352);
        const bool flac = h == flac_hunk;
        if (flac) {
            for (std::size_t block = 0; block < 2; ++block) {
                std::vector<std::int32_t> left, right;
                for (std::size_t k = block * 2352; k < (block + 1) * 2352; ++k) {
                    left.push_back(static_cast<std::int16_t>(sectors[4 * k] << 8 | sectors[4 * k + 1]));
                    right.push_back(static_cast<std::int16_t>(sectors[4 * k + 2] << 8 | sectors[4 * k + 3]));
                }
                const Bytes frame = flac_frame(left, right, block == 0 ? Coding::Verbatim : Coding::Lpc, block == 0 ? 1 : 10);
                packed.insert(packed.end(), frame.begin(), frame.end());
            }
            if (damage) packed[packed.size() / 2] ^= 1;
        } else {
            const Bytes base = deflated(sectors);
            packed.push_back(0);
            be(packed, base.size(), 2);
            packed.insert(packed.end(), base.begin(), base.end());
        }
        const Bytes subcode = deflated(Bytes(8 * 96, 0));
        packed.insert(packed.end(), subcode.begin(), subcode.end());
        hunks.push_back({flac ? 1 : 0, packed.size(), first + data.size(), ChdFile::crc16(p, kHunk)});
        data.insert(data.end(), packed.begin(), packed.end());
    }
    for (const Hunk& h : hunks) map.put(static_cast<std::uint64_t>(h.type), 4);
    for (const Hunk& h : hunks) {
        if (h.type == 5) {
            map.put(h.at, 24);
        } else {
            map.put(h.length, 24);
            map.put(h.crc, 16);
        }
        be(raw_map, static_cast<std::uint64_t>(h.type), 1), be(raw_map, h.length, 3), be(raw_map, h.at, 6), be(raw_map, h.crc, 2);
    }
    Bytes file;
    const std::string magic = "MComprHD";
    file.assign(magic.begin(), magic.end());
    be(file, 124, 4), be(file, 5, 4), be(file, 0x63647a6c, 4), be(file, 0x6364666c, 4), be(file, 0, 8), be(file, frames.size(), 8), be(file, first + data.size(), 8);
    be(file, 124, 8), be(file, kHunk, 4), be(file, 2448, 4);
    file.resize(124, 0);
    for (std::size_t t = 0; t < texts.size(); ++t) {
        const std::string text = texts[t] + std::string(1, '\0');
        be(file, 0x43484744, 4), be(file, 1, 1), be(file, text.size(), 3), be(file, t + 1 == texts.size() ? 0 : file.size() + 8 + text.size(), 8);
        file.insert(file.end(), text.begin(), text.end());
    }
    file.insert(file.end(), data.begin(), data.end());
    be(file, map.bytes.size(), 4), be(file, first, 6), be(file, ChdFile::crc16(raw_map.data(), raw_map.size()), 2);
    file.insert(file.end(), {24, 24, 0, 0});
    file.insert(file.end(), map.bytes.begin(), map.bytes.end());
    write(path, file);
}

// DiscJuggler 3.5: a sound track in the first session, the data track in the second
Bytes make_cdi(const Bytes& first, const Bytes& data, std::uint32_t kind, std::uint32_t size, std::uint32_t lba) {
    Bytes out = Bytes(150 * 2352, 0), h;
    out.insert(out.end(), first.begin(), first.end());
    out.insert(out.end(), 150ull * size, 0);
    out.insert(out.end(), data.begin(), data.end());
    const auto track = [&](std::uint32_t mode, std::uint32_t start, std::uint32_t length, std::uint32_t sector_kind) {
        le(h, 0, 4);
        for (int k = 0; k < 2; ++k) h.insert(h.end(), {0, 0, 1, 0, 0, 0, 255, 255, 255, 255});
        le(h, 0, 4), le(h, 5, 1);
        h.insert(h.end(), {'a', '.', 'c', 'd', 'i'});
        h.insert(h.end(), 19, 0);
        le(h, 0, 4), le(h, 0, 2), le(h, 150, 4), le(h, length, 4), h.insert(h.end(), 6, 0), le(h, mode, 4), h.insert(h.end(), 12, 0);
        le(h, start, 4), le(h, length + 150, 4), h.insert(h.end(), 16, 0), le(h, sector_kind, 4), h.insert(h.end(), 29 + 5 + 4, 0);
    };
    le(h, 2, 2);
    le(h, 1, 2), track(0, 0, static_cast<std::uint32_t>(first.size() / 2352), 2), h.insert(h.end(), 13, 0);
    le(h, 1, 2), track(2, lba, static_cast<std::uint32_t>(data.size() / size), kind), h.insert(h.end(), 13, 0);
    out.insert(out.end(), h.begin(), h.end());
    le(out, 0x80000006u, 4), le(out, h.size() + 8, 4);
    return out;
}

// What the import made of the .gdi: decks and their boards, songs; a PlayStation import of before counts for nothing
void test_assets(const fs::path& top) {
    namespace im = opentony::runtime::imported;
    namespace adx = opentony::runtime::adx;
    namespace music = opentony::music;
    namespace decks = opentony::runtime::decks;
    const fs::path root = top / "Assets", one = root / "THPS1";
    const auto text = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string old = "[disc]\ngame = THPS1\nboot = SLUS_008.60\n\n[asset.music]\nversion = 1\ncount = 1\n\n[asset.films]\nversion = 1\ncount = 1\n\n[asset.decks]\nversion = 2\ncount = 1\n";
    write(one / "manifest.ini", old);
    write(one / "music" / "songs.tsv", std::string("index\tfile\tsectors\trate\tchannels\n0\tdk.xa\t3\t37800\t1\n"));
    write(one / "music" / "dk.xa", std::string("x"));
    write(one / "films" / "hawk.str", std::string("x"));
    CHECK(im::retired(old) && !ps1_levels_imported(root, 1) && !im::has(ps1_assets(root, 1), im::kMusic) && music::scan_disc(root, 1).tracks.empty() && list_films({}, root).empty());
    LevelImport result;
    std::string error;
    std::uint64_t seen = 0, all = 0;
    CHECK(import_ps1_levels(top / "gdi", root, result, [&](std::uint64_t a, std::uint64_t b) { seen = a, all = b; return true; }, error, im::kAllKinds & ~im::bit(im::kDecks)));
    CHECK(seen == all && all == 2 * (film(song(2, 40)).size() + film(song(1, 33)).size()) + video(300).size() + 5000);   // (songs, then movies)
    CHECK(!fs::exists(one / "films" / "hawk.str") && !fs::exists(one / "decks") && !fs::exists(one / "music" / "dk.xa"));   // (nothing taken over)
    CHECK(import_ps1_levels(top / "gdi", root, result, {}, error, im::bit(im::kDecks)));
    const im::States states = ps1_assets(root, 1);
    for (int k = 0; k < im::kKindCount; ++k) {
        const auto kind = static_cast<im::Kind>(k);
        CHECK(im::has(states, kind) == im::offers(1, kind) && states[static_cast<std::size_t>(k)].error.empty());
    }

    // the levels: converted, whole or not at all, each picture once
    CHECK(states[im::kLevels].count == 8 && fs::exists(one / "levels" / "c_van.psx") && !fs::exists(one / "levels" / "c_taxi.psx"));
    std::size_t converted = 0, pictures = 0;
    for (const auto& e : fs::directory_iterator(one / "levels")) {
        const std::string name = e.path().filename().string(), bytes = text(e.path());
        CHECK(im::dreamcast::level_of(name) != 5);
        converted += e.path().extension() == ".psx" && bytes.rfind(std::string("\4\0\2\0", 4), 0) == 0 ? 1 : 0;
        pictures += e.path().extension() == ".png" && name.size() == 20 ? 1 : 0;
    }
    CHECK(converted == 18 && pictures == 19);   // 17 files and a car, a texture of its own each, and the glass they share

    // the skaters: those that convert, each with its parts' names, the texture they share once
    CHECK(states[im::kSkaters].count == 2 && fs::exists(one / "skaters" / "burnq.psx") && !fs::exists(one / "skaters" / "hawk.psx") && !fs::exists(one / "skaters" / "lasek.psx"));
    CHECK(text(one / "skaters" / "muska.psh").find("#define MUSKAPART_X_head\t") != std::string::npos);
    CHECK(std::distance(fs::directory_iterator(one / "skaters"), fs::directory_iterator{}) == 5);
    const auto file_of = [&](int skater, const char* ref, bool dreamcast) { return skater_model_file(top / "no data", root, skater, 0, ref, dreamcast); };
    CHECK(file_of(1, "thps1:burnq", true).empty());   // (a style is offered by the PC game's own file)
    write(top / "pc" / "BURNQ.PSX", std::string("x"));
    write(top / "pc" / "BURNQ.PSH", std::string("x"));
    write(top / "pc" / "HAWK.PSX", std::string("x"));
    write(top / "pc" / "HAWK.PSH", std::string("x"));
    CHECK(skater_model_file(top / "pc", root, 1, 0, "thps1:burnq", true) == one / "skaters" / "burnq.psx" && skater_model_file(top / "pc", root, 1, 0, "thps1:burnq") == top / "pc" / "BURNQ.PSX");
    CHECK(skater_model_file(top / "pc", root, 0, 0, "thps1:hawk", true) == top / "pc" / "HAWK.PSX");

    // the pick-ups: converted, each file on its own, with their textures' pictures
    CHECK(states[im::kItems].count == 1 && text(one / "items" / "items.psx").rfind(std::string("\4\0\2\0", 4), 0) == 0 && !fs::exists(one / "items" / "skmedals.psx"));
    CHECK(std::distance(fs::directory_iterator(one / "items"), fs::directory_iterator{}) == 3);   // (its own texture and the glass)

    // the decks: names, owner; the board in two sizes
    const auto rows = im::parse_decks(text(one / "decks" / im::kDecksFile));
    CHECK(rows.size() == 2 && rows[0].file == "b1hawk01.bmp" && rows[0].name == "Deck 0" && rows[0].owner == "Some One" && rows[0].slot == 0 && rows[1].file == "b1acti01.bmp" && rows[1].name.empty());
    const auto picture = [&](const std::string& name) {
        const std::string s = text(one / "decks" / name);
        return Bytes(s.begin(), s.end());
    };
    decks::Picture small, large;
    CHECK(decks::board_file({1, "b1hawk01"}) == "g1hawk01.bmp" && decks::decode(picture("g1hawk01.bmp"), small) && small.width == 32 && small.height == 64);
    CHECK(small.pixels.size() == 2048 && small.at(0, 0) == 0xff0000 && small.at(31, 0) == 0x0000ff && small.at(0, 63) == 0xffff00 && !fs::exists(one / "decks" / "g1acti01.bmp"));
    CHECK(pvr::decode(board(), large) && picture("b_hawk01.bmp") == pvr::bmp24(large) && large.at(63, 255) == 0x00ffff);
    Bytes cut = board();
    cut.pop_back();
    CHECK(!pvr::decode(cut, large) && !pvr::decode(Bytes(20, 0), large) && !pvr::decode({}, large));
    decks::Picture many{64, 64, {}};
    for (std::uint32_t k = 0; k < 4096; ++k) many.pixels.push_back(k * 4099 & 0xffffff);
    pvr::reduce_colours(many);
    std::sort(many.pixels.begin(), many.pixels.end());
    const auto kinds = std::unique(many.pixels.begin(), many.pixels.end()) - many.pixels.begin();
    CHECK(kinds > 200 && kinds <= 256);

    // the movies: whole but for the stuffing, pictures counted, the one that is none left out
    CHECK(states[im::kFilms].count == 2 && !fs::exists(one / "films" / "never.sfd") && !fs::exists(one / "films" / "atvilogo.sfd"));
    for (const auto& [name, sound] : {std::pair<const char*, Bytes>{"dk.sfd", song(2, 40)}, {"aim.sfd", song(1, 33)}}) {
        const std::string s = text(one / "films" / name);
        const Bytes bytes(s.begin(), s.end());
        SfdInfo info;
        CHECK(sfd_info(one / "films" / name, info) && info.width == 96 && info.height == 64 && info.rate_num == 30 && info.rate_den == 1 && info.pictures == 3);
        Bytes heard, seen_video;
        SfdAudio().feed(bytes.data(), bytes.size(), heard);
        SfdPackets().feed(bytes.data(), bytes.size(), [&](int code, const std::uint8_t* p, std::size_t length) {
            if (code == 0xe0) seen_video.insert(seen_video.end(), p + sfd_payload(p, length), p + length);
        });
        const Bytes tight = video(1);   // (with the two of the next start code: three)
        CHECK(heard == sound && seen_video.size() >= tight.size() && std::equal(tight.begin(), tight.end(), seen_video.begin()) && bytes.size() < 8000);
    }
    const std::vector<FilmEntry> films = list_films({}, root);
    CHECK(films.size() == 2 && films[0].name == "AIM - Ain't Got Time to Waste" && films[1].kind == FilmKind::Music && !films[0].psx());
    {   // damaged ones: never past the end, whatever the parts' size
        std::uint32_t r = 5;
        for (int round = 0; round < 300; ++round) {
            Bytes b = film(song(2, 40)), out;
            for (int n = 0; n < 40; ++n) {
                r = r * 1103515245u + 12345u;
                b[(r >> 8) % b.size()] = static_cast<std::uint8_t>(r >> 24);
            }
            b.resize(b.size() - (r >> 16) % 4000);
            SfdStrip strip;
            const std::size_t each = 1 + (r >> 12) % 3000;
            for (std::size_t at = 0; at < b.size(); at += each) strip.feed(b.data() + at, std::min(each, b.size() - at), out);
            strip.finish(out);
            write(top / "damaged.sfd", out);
            SfdInfo info;
            (void)sfd_info(top / "damaged.sfd", info);
            CHECK(out.size() < b.size() + 5000 && info.pictures < 3000);
        }
    }

    // the songs: known by the names they had on the PSX disc, their length, and a jump that lands on the same sound
    const auto songs = im::parse_songs(text(one / "music" / im::kSongsFile));
    CHECK(songs.size() == 2 && songs[0].file == "aim.adx" && songs[1].file == "dk.adx" && songs[1].sectors == 40 * 32 - 3 && songs[1].rate == 44100 && songs[1].channels == 2);
    const music::Folder disc = music::scan_disc(root, 1);
    CHECK(disc.tracks.size() == 2 && disc.tracks[0].band == "AIM" && disc.tracks[1].title == "Police Truck" && music::disc_song_name(1, disc.tracks[1]) == "disc:THPS1/dk.xa");
    CHECK(!music::disc_song_on(music::split_list("disc:THPS1/dk.xa"), 1, disc.tracks[1]) && music::disc_song_on(music::split_list("disc:THPS1/dk.xa"), 1, disc.tracks[0]));
    for (const im::Song& song : songs) {
        adx::Song player;
        const auto each = static_cast<std::size_t>(song.channels), length = static_cast<std::size_t>(song.sectors);
        std::vector<std::int16_t> whole, part;
        CHECK(player.open(one / "music" / song.file, error) && player.channels() == song.channels && std::abs(player.seconds() * 44100.0 - static_cast<double>(length)) < 1e-6);
        CHECK(std::abs(song_seconds(one / "music" / song.file, true) - player.seconds()) < 1e-9);
        while (player.next(whole)) {}
        CHECK(whole.size() == length * each);
        player.jump(500.0 / 44100.0);
        while (player.next(part)) {}
        CHECK(part.size() == (length - 500) * each && std::equal(part.begin(), part.end(), whole.begin() + static_cast<std::ptrdiff_t>(500 * each)));
        player.jump(player.seconds());
        CHECK(!player.next(part));
    }
    {   // a damaged one: never past its end
        Bytes b = song(2, 40);
        b.resize(500);
        write(top / "cut.adx", b);
        adx::Song player;
        std::vector<std::int16_t> out;
        CHECK(player.open(top / "cut.adx", error) && player.seconds() < 0.01);
        while (player.next(out)) {}
        CHECK(out.size() == 13 * 32 * 2);
        for (const std::size_t at : {std::size_t{0}, std::size_t{3}, std::size_t{4}, std::size_t{5}, std::size_t{7}, std::size_t{8}}) {
            Bytes bad = song(2, 40);
            bad[at] = at == 3 ? 0 : 77;
            write(top / "bad.adx", bad);
            CHECK(!adx::Song().open(top / "bad.adx", error));
        }
        Bytes broken = film(song(2, 40));
        for (std::uint32_t r = 5, n = 0; n < 200; ++n) {
            r = r * 1103515245u + 12345u;
            broken[(r >> 8) % broken.size()] = static_cast<std::uint8_t>(r);
            SfdAudio reader;
            Bytes got;
            for (std::size_t at = 0; at < broken.size(); at += 700) reader.feed(broken.data() + at, std::min<std::size_t>(700, broken.size() - at), got);
            CHECK(got.size() <= broken.size());
        }
    }
}

void test_forms(const fs::path& top) {
    const std::uint32_t end = 549150;
    const Disc any = make_disc(60000);
    const auto five = static_cast<std::uint32_t>(any.five.size());
    const Disc disc = make_disc(end - five);
    const Bytes warning = raw(Sectors(any.three.begin(), any.three.begin() + 20), 0);
    const auto raw_tracks = [&](const fs::path& folder, const char* a, const char* b, const char* c, const char* d, const char* e) {
        write(folder / a, warning), write(folder / b, sound(9)), write(folder / c, raw(disc.three, 45000)), write(folder / d, sound(31)), write(folder / e, raw(disc.five, disc.lba5));
    };

    // .gdi: names with and without quotes, another extension, sectors of 2352 and 2048 bytes
    const std::string place5 = std::to_string(disc.lba5);
    raw_tracks(top / "gdi", "track01.bin", "track02.raw", "track03.bin", "track04.raw", "track05.bin");
    write(top / "gdi" / "disc.gdi", "5\r\n1 0 4 2352 track01.bin 0\r\n2 6985 0 2352 track02.raw 0\r\n3 45000 4 2352 track03.bin 0\r\n4 45100 0 2352 track04.raw 0\r\n5 " + place5 + " 4 2352 track05.bin 0\r\n");
    CHECK(opens(top / "gdi" / "disc.gdi", disc));
    CHECK(opens(top / "gdi" / "track03.bin", disc) && opens(top / "gdi" / "track05.bin", disc) && opens(top / "gdi" / "track04.raw", disc) && opens(top / "gdi" / "track01.bin", disc));
    CHECK(opens(top / "gdi", disc) && opens(top, disc));   // its folder, and the one that is in
    write(top / "gdi2" / "My disc 3.iso", cooked(disc.three)), write(top / "gdi2" / "My disc 5.iso", cooked(disc.five));
    write(top / "gdi2" / "b.gdi", "5\n1 0 4 2352 \"no such.bin\" 0\n3 45000 4 2048 \"MY DISC 3.iso\" 0\n5  " + place5 + " 4 2048 My disc 5.iso 0\n");
    CHECK(opens(top / "gdi2" / "b.gdi", disc) && opens(top / "gdi2" / "My disc 5.iso", disc));
    write(top / "gdi3" / "c.gdi", "5\n3 45000 4 2048 My disc 3.iso 0\n5 " + place5 + " 4 2048 gone.iso 0\n");
    write(top / "gdi3" / "My disc 3.iso", cooked(disc.three));
    CHECK(refusal(top / "gdi3" / "c.gdi") == "c.gdi names gone.iso, which is not beside it");
    write(top / "gdi3" / "d.gdi", "5\n3 45000 4 7 My disc 3.iso 0\n");
    write(top / "gdi3" / "e.gdi", "5\n3 45000 4 2048 My disc 3.iso 99999999999\n");
    write(top / "gdi3" / "f.gdi", "nothing");
    CHECK(refusal(top / "gdi3" / "d.gdi").find("damaged") != std::string::npos && refusal(top / "gdi3" / "e.gdi").find("damaged") != std::string::npos);
    CHECK(refusal(top / "gdi3" / "f.gdi") == "f.gdi names no track with files");
    write(top / "gdi4" / "g.gdi", "3 45000 4 2048 a.iso 0\n");
    write(top / "gdi4" / "a.iso", cooked(disc.three));
    CHECK(refusal(top / "gdi4" / "g.gdi").find("a track is missing") != std::string::npos);

    // the tracks with no sheet
    raw_tracks(top / "loose", "Game (Track 1).bin", "Game (Track 2).bin", "Game (Track 3).bin", "Game (Track 4).bin", "Game (Track 5).bin");
    CHECK(opens(top / "loose" / "Game (Track 3).bin", disc) && opens(top / "loose" / "Game (Track 5).bin", disc) && opens(top / "loose", disc));
    write(top / "loose2" / "track03.iso", cooked(disc.three)), write(top / "loose2" / "track05.iso", cooked(disc.five));   // no sound, no addresses
    CHECK(opens(top / "loose2" / "track03.iso", disc) && opens(top / "loose2" / "track05.iso", disc));
    write(top / "loose3" / "track05.bin", raw(disc.five, disc.lba5));
    CHECK(refusal(top / "loose3" / "track05.bin") == "the disc's track 3 is not beside track05.bin");
    write(top / "loose4" / "track03.bin", raw(disc.three, 45000));
    CHECK(refusal(top / "loose4" / "track03.bin").find("a track is missing") != std::string::npos);
    write(top / "loose5" / "track01.bin", warning);
    CHECK(refusal(top / "loose5" / "track01.bin").find("track 3 and those after it") != std::string::npos);
    CHECK(same_track_set("a/track03.bin", "a/TRACK05.raw") && !same_track_set("a/track03.bin", "b/track05.bin") && same_track_set("G (Track 1).bin", "G (Track 2).bin") &&
          !same_track_set("G (Track 1).bin", "H (Track 2).bin") && !same_track_set("a.bin", "b.bin"));

    // .cue, the Redump way: the gaps in the files; raw, and 2048-byte tracks, which have no address of their own
    const std::string sheet = "FILE \"g (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\nFILE \"g (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n"
                              "    INDEX 01 00:02:00\nREM HIGH-DENSITY AREA\nFILE \"g (Track 3).bin\" BINARY\n  TRACK 03 MODE1/2352\n    INDEX 01 00:00:00\nFILE \"g (Track 4).bin\" BINARY\n"
                              "  TRACK 04 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\nFILE \"g (Track 5).bin\" BINARY\n  TRACK 05 MODE1/2352\n    INDEX 00 00:00:00\n    INDEX 01 00:03:00\n";
    raw_tracks(top / "cue", "g (Track 1).bin", "g (Track 2).bin", "g (Track 3).bin", "g (Track 4).bin", "g (Track 5).bin");
    Bytes with_gap = Bytes(225 * 2352, 0);
    const Bytes raw5 = raw(disc.five, disc.lba5);
    with_gap.insert(with_gap.end(), raw5.begin(), raw5.end());
    write(top / "cue" / "g (Track 5).bin", with_gap);
    write(top / "cue" / "g.cue", "REM SINGLE-DENSITY AREA\n" + sheet);
    CHECK(opens(top / "cue" / "g.cue", disc) && opens(top / "cue" / "g (Track 5).bin", disc) && opens(top / "cue" / "g (Track 3).bin", disc));
    const Disc near_disc = make_disc(45000 + static_cast<std::uint32_t>(disc.three.size()) + 40 + 225);
    write(top / "cue2" / "3.iso", cooked(near_disc.three)), write(top / "cue2" / "4.raw", sound(40)), write(top / "cue2" / "5.iso", cooked(Sectors(225, Bytes(2048, 0))));
    std::ofstream(top / "cue2" / "5.iso", std::ios::binary | std::ios::app) << std::string(reinterpret_cast<const char*>(cooked(near_disc.five).data()), cooked(near_disc.five).size());
    write(top / "cue2" / "x.cue", std::string("FILE 3.iso BINARY\n TRACK 03 MODE1/2048\n INDEX 01 00:00:00\nFILE 4.raw BINARY\n TRACK 04 AUDIO\n INDEX 01 00:00:00\n"
                                              "FILE 5.iso BINARY\n TRACK 05 MODE1/2048\n INDEX 01 00:03:00\n"));
    CHECK(opens(top / "cue2" / "x.cue", near_disc));
    fs::remove(top / "cue" / "g (Track 5).bin");
    CHECK(refusal(top / "cue" / "g.cue") == "g.cue names g (Track 5).bin, which is not beside it");

    // .iso: the files' area in one piece, its addresses from 45000 or from 0; and the whole disc
    const auto one_piece = [](std::uint32_t base) {
        Disc d = make_disc(base + static_cast<std::uint32_t>(make_disc(60000).three.size()), base);
        d.three.insert(d.three.end(), d.five.begin(), d.five.end());
        return d;
    };
    const Disc iso = one_piece(45000), iso0 = one_piece(0), iso_other = one_piece(11702);
    write(top / "iso" / "a.iso", cooked(iso.three)), write(top / "iso" / "b.iso", cooked(iso0.three)), write(top / "iso" / "c.img", raw(iso_other.three, 11702));
    CHECK(opens(top / "iso" / "a.iso", iso) && opens(top / "iso" / "b.iso", iso0) && opens(top / "iso" / "c.img", iso_other));
    Bytes whole(45000ull * 2048, 0);
    const Bytes area = cooked(iso.three);
    whole.insert(whole.end(), area.begin(), area.end());
    write(top / "iso" / "whole.iso", whole);
    CHECK(opens(top / "iso" / "whole.iso", iso));
    fs::remove(top / "iso" / "whole.iso");

    // cut down: what is there is there, the rest is named
    Bytes cut = cooked(iso.three);
    cut.resize(cut.size() - 2048 * 3);
    write(top / "cut" / "cut.iso", cut);
    DreamcastDisc got;
    std::string error;
    CHECK(open_dreamcast(top / "cut" / "cut.iso", got, error) == 1 && !got.missing.empty() && got.missing.size() <= 3 && got.image->find(got.missing[0]) && !got.image->holds(*got.image->find(got.missing[0])));
    got = {};

    // .cdi: sectors of 2048, 2336 (Mode 2) and 2352 bytes
    const Disc burned = one_piece(11702);
    write(top / "cdi" / "a.cdi", make_cdi(sound(302), cooked(burned.three), 0, 2048, 11702));
    Bytes mode2;
    for (const Bytes& s : burned.three) {
        mode2.insert(mode2.end(), 8, 0);
        mode2.insert(mode2.end(), s.begin(), s.end());
        mode2.insert(mode2.end(), 280, 0);
    }
    write(top / "cdi" / "b.cdi", make_cdi(sound(302), mode2, 1, 2336, 0));
    write(top / "cdi" / "c.cdi", make_cdi(sound(302), raw(burned.three, 11702), 2, 2352, 11552));
    CHECK(opens(top / "cdi" / "a.cdi", burned) && opens(top / "cdi" / "b.cdi", burned) && opens(top / "cdi" / "c.cdi", burned));
    Bytes bad = make_cdi(sound(302), cooked(burned.three), 0, 2048, 11702);
    for (std::size_t k = bad.size() - 300; k < bad.size(); ++k) {   // any damage to its list: refused or read, never worse
        Bytes b = bad;
        b[k] ^= 0xff;
        if (k % 5 == 0) {
            write(top / "bad" / "d.cdi", b);
            (void)refusal(top / "bad" / "d.cdi");
        }
    }
    fs::remove_all(top / "bad");

    // the disc's files in a folder, and in one folder down
    for (const auto& [name, bytes] : disc.files) write(top / "files" / "in" / name, bytes);
    write(top / "files" / "in" / "INTROPAL.SFD", "x");
    DreamcastDisc loose;
    for (const fs::path& folder : {top / "files" / "in", top / "files"}) {
        CHECK(open_dreamcast(folder, loose, error) == 1 && loose.region == "Europe" && loose.product.empty() && loose.image->list(loose.image->root()).size() == disc.files.size() + 1);
        Bytes bytes;
        CHECK(loose.image && loose.image->find("hawk.psx") && loose.image->read(*loose.image->find("hawk.psx"), bytes, 1u << 20) && bytes == disc.files.at("HAWK.PSX"));
    }
    loose = {};

    // .chd: the places from the track table, a file in a FLAC hunk
    const auto three = static_cast<std::uint32_t>(disc.three.size());
    const Disc chd_disc = make_disc(45000 + three + 150 + 181);
    const std::vector<ChdTrack> tracks{{true, warning, 170}, {false, sound(9), 45000 - 170}, {true, raw(chd_disc.three, 45000), three + 150}, {false, sound(31), 181}, {true, raw(chd_disc.five, chd_disc.lba5), five}};
    write_gd_chd(top / "chd" / "d.chd", tracks, chd_disc.lba5 + 9, false);
    CHECK(opens(top / "chd" / "d.chd", chd_disc) && opens(top / "chd", chd_disc));
    write_gd_chd(top / "chd2" / "d.chd", tracks, chd_disc.lba5 + 9, true);
    CHECK(open_dreamcast(top / "chd2" / "d.chd", got, error) == 1);
    int bad_files = 0, good_files = 0;
    for (const auto& [name, bytes] : chd_disc.files) {
        Bytes read;
        const auto entry = got.image ? got.image->find(name) : std::nullopt;
        const bool ok = entry && got.image->read(*entry, read, 1u << 20);
        CHECK(!ok || (read == bytes && got.image->read_error().empty()));
        ++(ok ? good_files : bad_files);
    }
    CHECK(bad_files >= 1 && bad_files <= 9 && good_files >= 40);   // only what is in the damaged hunk's eight sectors
    got = {};

    // other games' discs, and what is no Dreamcast disc
    write(top / "other" / "a.iso", cooked(make_disc(45000, 45000, 4, "T13008N   ").three));
    CHECK(refusal(top / "other" / "a.iso").find("another game's Dreamcast disc (T13008N)") != std::string::npos);
    write(top / "none" / "a.iso", std::string(100000, 'x')), write(top / "none" / "b.cdi", "short"), write(top / "none" / "c.txt", "text");
    CHECK(refusal(top / "none" / "a.iso") == "-" && refusal(top / "none" / "b.cdi") == "-" && refusal(top / "none" / "c.txt") == "-" && refusal(top / "none") == "-" && refusal(top / "gone") == "-");

    // a zip of each
    const Bytes three_raw = raw(disc.three, 45000), five_raw = raw(disc.five, disc.lba5);
    const std::string gdi = "5\n1 0 4 2352 track01.bin 0\n2 6985 0 2352 track02.raw 0\n3 45000 4 2352 track03.bin 0\n4 45100 0 2352 track04.raw 0\n5 " + place5 + " 4 2352 track05.bin 0\n";
    const auto text = [](const std::string& s) { return Bytes(s.begin(), s.end()); };
    const fs::path zips = top / "zips";
    write_stored_zip(zips / "gdi.zip", {{"d/track01.bin", warning}, {"d/track03.bin", three_raw}, {"d/track05.bin", five_raw}, {"d/a.gdi", text(gdi)}});
    CHECK(zip_opens(zips / "gdi.zip", disc) && dreamcast_in_zip(zips / "gdi.zip").bytes == three_raw.size() + five_raw.size());
    write_stored_zip(zips / "cue.zip", {{"g (Track 1).bin", warning}, {"g (Track 2).bin", sound(9)}, {"g (Track 3).bin", three_raw}, {"g (Track 4).bin", sound(9)}, {"g (Track 5).bin", with_gap}, {"g.cue", text(sheet)}});
    CHECK(zip_opens(zips / "cue.zip", disc));
    write_stored_zip(zips / "loose.zip", {{"track03.iso", cooked(disc.three)}, {"track05.iso", cooked(disc.five)}});
    CHECK(zip_opens(zips / "loose.zip", disc));
    write_stored_zip(zips / "iso.zip", {{"readme.txt", text("hi")}, {"x/a.iso", cooked(iso.three)}});
    CHECK(zip_opens(zips / "iso.zip", iso));
    write_stored_zip(zips / "cdi.zip", {{"a.cdi", make_cdi(sound(302), cooked(burned.three), 0, 2048, 11702)}});
    CHECK(zip_opens(zips / "cdi.zip", burned));
    std::vector<std::pair<std::string, Bytes>> all;
    for (const auto& [name, bytes] : disc.files) all.emplace_back("THPS/" + name, bytes);
    write_stored_zip(zips / "files.zip", all);
    CHECK(zip_opens(zips / "files.zip", disc));
    std::string why;
    write_stored_zip(zips / "bad.zip", {{"track03.bin", three_raw}, {"a.gdi", text(gdi)}});
    CHECK(!zip_opens(zips / "bad.zip", disc, &why) && why == "a.gdi names track05.bin, which is not beside it");
    write_stored_zip(zips / "other.zip", {{"track03.bin", raw(make_disc(end - five, 45000, 4, "T13008N   ").three, 45000)}, {"track05.bin", raw(make_disc(end - five, 45000, 4).five, disc.lba5)}, {"a.gdi", text(gdi)}});
    CHECK(!zip_opens(zips / "other.zip", disc, &why) && why.find("another game's") != std::string::npos);
    write_stored_zip(zips / "none.zip", {{"a.bin", Bytes(50000, 1)}});
    CHECK(dreamcast_in_zip(zips / "none.zip").empty());

    // the import: from each kind of pick, the region in the manifest, and what an import had before stays
    namespace im = opentony::runtime::imported;
    std::ifstream chd_in(top / "chd" / "d.chd", std::ios::binary);
    write_stored_zip(top / "chdzip" / "d.zip", {{"d.chd", Bytes(std::istreambuf_iterator<char>(chd_in), {})}});
    const struct {
        fs::path path;
        int set;
    } picks[] = {{top / "gdi" / "disc.gdi", 1}, {top / "gdi", 1}, {top / "gdi" / "track05.bin", 1}, {top / "chd" / "d.chd", 1}, {zips / "gdi.zip", kPs1Zipped}, {zips, kPs1Zipped}, {top / "chdzip" / "d.zip", kPs1Zipped}};
    for (const auto& pick : picks) {
        const fs::path root = top / "Imported";
        CHECK(ps1_image_level_set(pick.path, error) == pick.set && ps1_import_room(pick.path, pick.set) >= (60ull << 20));
        LevelImport result;
        const bool ok = import_ps1_levels(pick.path, root, result, {}, error);
        CHECK(ok && result.set == 1 && result.region == "Europe" && result.assets[im::kPictures].count == 50);
        std::ifstream in(root / "THPS1" / "manifest.ini");
        const std::string manifest{std::istreambuf_iterator<char>(in), {}};
        CHECK(manifest.find("\ndisc = dreamcast\nregion = Europe\nproduct = T40204D\n") != std::string::npos);
        CHECK(!fs::exists(root / "disc.part") && !fs::exists(root / "disc.part.chd"));
        CHECK(result.assets[im::kMusic].count == 2 && result.assets[im::kDecks].count == 2 && ps1_levels_imported(root, 1));
        const auto bytes = [&](const char* name) {
            std::ifstream file(root / "THPS1" / name, std::ios::binary);
            return Bytes(std::istreambuf_iterator<char>(file), {});
        };
        CHECK(bytes("music/dk.adx") == song(2, 40) && bytes("music/aim.adx") == song(1, 33) && bytes("music/music.txt").size() == 3);
        CHECK(bytes("decks/b1hawk01.bmp") == art() && !bytes("decks/b1acti01.bmp").empty() && bytes("decks/b1lock01.bmp").empty());
        fs::remove_all(root);
    }
    test_assets(top);
    CHECK(ps1_image_level_set(top / "none" / "a.iso", error) == -1 && ps1_image_level_set(top / "none", error) == -1 && ps1_image_level_set(top / "other" / "a.iso", error) == 0);
}

void test_real(const fs::path& scratch) {
    const char* discs = std::getenv("OPENTONY_DC_DISCS");
    if (discs == nullptr) {
        std::printf("launcher_core_test: OPENTONY_DC_DISCS not set, the Dreamcast disc is checked on built images only\n");
        return;
    }
    std::string rest = discs;
    while (!rest.empty()) {
        const std::string pair = rest.substr(0, rest.find('|'));
        rest = pair.size() == rest.size() ? "" : rest.substr(pair.size() + 1);
        const fs::path image = pair.substr(0, pair.rfind('=')), list = pair.substr(pair.rfind('=') + 1);
        DreamcastDisc disc;
        std::string error;
        const bool zip = image.extension() == ".zip";
        const int set = ps1_image_level_set(image, error);
        const bool ok = zip ? open_dreamcast_zip(image, dreamcast_in_zip(image), scratch / "dc_real", disc, {}, error) : open_dreamcast(image, disc, error) == 1;
        CHECK(ok && set == (zip ? kPs1Zipped : 1));
        int same = 0, lines = 0;
        std::ifstream in(list);
        std::string name, hash;
        for (std::uint64_t size = 0; ok && in >> name >> size >> hash; ++lines) {
            const auto entry = disc.image->find(name);
            Bytes bytes;
            const bool good = entry && entry->size == size && disc.image->read(*entry, bytes, 256u << 20) && sha256_bytes(bytes.data(), bytes.size()) == hash;
            if (!good) std::fprintf(stderr, "%s: %s differs%s\n", image.filename().string().c_str(), name.c_str(), disc.image->read_error().c_str());
            same += good ? 1 : 0;
        }
        CHECK(ok && lines > 800 && same == lines && static_cast<int>(disc.image->list(disc.image->root()).size()) == lines);
        std::printf("launcher_core_test: %s: %s %s, %d of %d files the same %s\n", image.filename().string().c_str(), disc.region.c_str(), disc.product.c_str(), same, lines, error.c_str());
        if (ok && ChdFile::is_chd(image)) {   // every hunk of sound, whose check covers all its bytes
            const auto chd = ChdFile::open(image, error);
            int good = 0, damaged = 0;
            for (std::uint32_t h = 45004 / 8; h < chd->hunk_count(); ++h) {
                if (Bytes hunk; chd->is_flac(h)) ++(chd->read_hunk(h, hunk) ? good : damaged);
            }
            CHECK(damaged == 0 && good > 0);
            std::printf("launcher_core_test: %d FLAC hunks in the files' area read, their checks right\n", good);
        }
        disc.image.reset();
        fs::remove_all(scratch / "dc_real");
        LevelImport result;
        const auto begun = std::chrono::steady_clock::now();
        CHECK(import_ps1_levels(image, scratch / "dc_import", result, {}, error));
        std::printf("launcher_core_test: imported in %.0f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
        namespace im = opentony::runtime::imported;
        std::printf("launcher_core_test: %d pictures, %d decks, %d songs imported, %llu MB of room asked for %s\n", result.assets[im::kPictures].count, result.assets[im::kDecks].count,
                    result.assets[im::kMusic].count, static_cast<unsigned long long>(ps1_import_room(image, set) >> 20), error.c_str());
        CHECK(result.assets[im::kDecks].count == 130 && result.assets[im::kMusic].count == 10);
        const fs::path one = scratch / "dc_import" / "THPS1";
        std::uint64_t all = 0;
        for (const auto& e : fs::recursive_directory_iterator(one)) all += e.is_regular_file() ? e.file_size() : 0;
        const std::uint64_t movies = result.assets[im::kFilms].bytes;
        std::printf("launcher_core_test: %d movies, %llu MB; the import %llu MB\n", result.assets[im::kFilms].count, static_cast<unsigned long long>(movies >> 20), static_cast<unsigned long long>(all >> 20));
        CHECK(result.assets[im::kFilms].count == 29 && all < ps1_import_room(image, set) - (10ull << 20));
        bool about = false;   // what the launcher says the movies and music take, against what they took
        const double said = static_cast<double>(ps1_media_bytes(image, set, about)), took = static_cast<double>(movies + result.assets[im::kMusic].bytes);
        CHECK(about && std::abs(said - took) < 0.08 * took);
        for (const FilmEntry& film : list_films({}, scratch / "dc_import")) {
            SfdInfo info;
            CHECK(film.name != film.path.stem().string() && sfd_info(film.path, info) && info.pictures > 20);
        }
        CHECK(all - movies < 150ull << 20 && ps1_assets(scratch / "dc_import", 1)[im::kLevels].count == 9 && ps1_assets(scratch / "dc_import", 1)[im::kSkaters].count == 12 && ps1_assets(scratch / "dc_import", 1)[im::kItems].count == 2);
        for (const char* car : im::dreamcast::kCarFiles) CHECK(fs::exists(one / "levels" / car));
        std::ifstream table(one / "music" / im::kSongsFile, std::ios::binary);
        for (const im::Song& song : im::parse_songs(std::string(std::istreambuf_iterator<char>(table), {}))) {
            opentony::runtime::adx::Song player;
            std::vector<std::int16_t> pcm;
            CHECK(opentony::music::disc_song(1, song.file) != nullptr && player.open(one / "music" / song.file, error));
            while (player.next(pcm)) {}
            CHECK(pcm.size() == static_cast<std::size_t>(song.sectors) * static_cast<std::size_t>(song.channels) && player.seconds() > 100.0);
            std::printf("  %s: %.2f s, %d channels\n", song.file.c_str(), player.seconds(), song.channels);
        }
        if (const char* keep = std::getenv("OPENTONY_DC_KEEP"); keep != nullptr && *keep != '\0') {   // an OT_IMPORT_DIR a region
            fs::create_directories(fs::path(keep) / disc.region);
            fs::copy(scratch / "dc_import", fs::path(keep) / disc.region, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        }
        fs::remove_all(scratch / "dc_import");
    }
}

}  // namespace

int test_dreamcast(const fs::path& scratch) {
    test_flac();
    test_forms(scratch / "dreamcast");
    fs::remove_all(scratch / "dreamcast");
    test_real(scratch);
    return g_failures;
}
