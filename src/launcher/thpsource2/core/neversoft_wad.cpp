#include "neversoft_wad.hpp"

#include "game_files.hpp"
#include "iso9660.hpp"
#include "ps1_sound.hpp"
#include "runtime/level_set.hpp"
#include "runtime/thps4_goals.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <system_error>
#include <thread>

namespace thpsource2 {

namespace fs = std::filesystem;
namespace ls = opentony::runtime::level_set;
namespace thps4 = opentony::runtime::thps4;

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

std::uint32_t neversoft_name_hash(std::string_view name) {
    std::uint32_t r = 0xffffffffu;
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
    for (std::size_t at = 0; at + 12 <= bytes.size(); at += 12) {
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
    if (boot == "SLUS_014.19") {
        return ls::kThps3;
    }
    if (boot == "SLUS_014.85") {
        return ls::kThps4;
    }
    // THPS2's PSX discs: USA SLUS-01066, Europe SLES-02908 (and its language releases), Japan SLPM-86751
    if (boot == "SLUS_010.66" || boot.rfind("SLES_029", 0) == 0 || boot == "SLPM_867.51") {
        error = "this is THPS2's PSX disc (" + boot + "): its levels are already in the game";
    } else if (image.find("CD.HED") && image.find("CD.WAD")) {
        error = "this PSX disc (" + (boot.empty() ? std::string("no boot name") : boot) +
                ") is not the USA THPS3 (SLUS-01419) or THPS4 (SLUS-01485): only the USA discs are read";
    } else {
        error = "not a THPS3 or THPS4 PSX disc (" + (boot.empty() ? std::string("no boot name") : boot) + ")";
    }
    return 0;
}

namespace {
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
}  // namespace

int ps1_image_level_set(const fs::path& path, std::string& error) {
    fs::path track;
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || !image_track(path, track, error)) {
        return -1;
    }
    auto image = DiscImage::open(track, error);
    if (!image || !image->find("SYSTEM.CNF")) {
        return -1;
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
    std::size_t at = kThps3GapTable - kLoad;
    ls::GapRow row;
    for (; at + 12 <= exe.size() && gap_record(exe, at, kLoad, row); at += 12) {
        rows.push_back(row);
    }
    const bool ended = at + 12 <= exe.size() && exe[at + 4] == 0xff && exe[at + 5] == 0xff &&
                       std::all_of(exe.begin() + static_cast<std::ptrdiff_t>(at), exe.begin() + static_cast<std::ptrdiff_t>(at + 4), [](std::uint8_t b) { return b == 0; });
    if (rows.empty() || !rows.front().header() || !ended || gap_count(rows) == 0) {
        why = "the exe has no gap table where THPS3's is";
        return {};
    }
    return rows;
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
        std::size_t end = at;
        while (a >= kLoad && end < exe.size() && exe[end] >= 32 && exe[end] < 127 && end - at < 80) {
            ++end;
        }
        if (a < kLoad || end >= exe.size() || exe[end] != 0) {
            ok = false;
            return std::string();
        }
        return std::string(exe.begin() + static_cast<std::ptrdiff_t>(at), exe.begin() + static_cast<std::ptrdiff_t>(end));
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

bool import_ps1_levels(const fs::path& image_path, const fs::path& imported_root, LevelImport& result,
                       const std::function<bool(std::uint64_t, std::uint64_t)>& progress, std::string& error) {
    result = {};
    fs::path track;
    if (!image_track(image_path, track, error)) {
        return false;
    }
    auto image = DiscImage::open(track, error);
    if (!image) {
        return false;
    }
    result.set = ps1_disc_level_set(*image, result.boot, error);
    if (result.set == 0) {
        return false;
    }
    auto wad = NeversoftWad::open(*image, error);
    if (!wad) {
        return false;
    }
    result.folder = ls::imported_folder(result.set);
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
    std::error_code ec;
    const fs::path final_dir = imported_root / result.folder;
    const fs::path work = imported_root / (result.folder + ".part");
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    if (ec) {
        error = "cannot make " + work.string() + ": " + ec.message();
        return false;
    }
    std::string manifest = "; THPSource2: the levels imported from the player's PSX disc (plans THPS3+4.md); the launcher writes this file\n[disc]\n";
    manifest += "game = " + result.folder + "\nboot = " + result.boot + "\nimage = " + image_path.filename().string() + "\n\n[files]\n";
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
            error = "cannot write " + (work / item.name).string();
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
            error = "cannot write " + (work / name).string();
            fs::remove_all(work, ec);
            return false;
        }
        manifest += name + " = " + std::to_string(bytes.size()) + "\n";
        result.sound_files += 1;
    }
    // the gaps (L8): a disc whose table cannot be read still gives its levels
    {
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
                error = "cannot write " + (work / ls::kGapsFile).string();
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
                error = "cannot write " + (work / ls::kGoalsFile).string();
                fs::remove_all(work, ec);
                return false;
            }
            result.goal_levels = static_cast<int>(levels.size());
            manifest += std::string("\n[goals]\n") + ls::kGoalsFile + " = " + std::to_string(file.size()) + " " + std::to_string(result.goal_levels) + "\n";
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
                error = "cannot write " + (work / name).string();
                fs::remove_all(work, ec);
                return false;
            }
            manifest += name + " = " + std::to_string(data.size()) + " " + sha256_bytes(data.data(), data.size()) + "\n";
        }
    }
    result.bytes = done;
    {
        std::ofstream out(work / "manifest.ini", std::ios::binary | std::ios::trunc);
        out << manifest;
        if (!out) {
            error = "cannot write the manifest";
            fs::remove_all(work, ec);
            return false;
        }
    }
    if (!put_in_place(work, final_dir, ec)) {
        error = "cannot put the levels in " + final_dir.string() + ": " + ec.message();
        fs::remove_all(work, ec);
        return false;
    }
    return true;
}

bool ps1_levels_imported(const fs::path& imported_root, int set, std::string* image) {
    const char* folder = ls::imported_folder(set);
    if (folder == nullptr || *folder == '\0') {
        return false;
    }
    std::ifstream in(imported_root / folder / "manifest.ini", std::ios::binary);
    if (!in) {
        return false;
    }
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

bool remove_ps1_levels(const fs::path& imported_root, int set, std::string& error) {
    const char* folder = ls::imported_folder(set);
    if (folder == nullptr || *folder == '\0') {
        error = "not an imported level set";
        return false;
    }
    std::error_code ec;
    fs::remove_all(imported_root / folder, ec);
    if (ec) {
        error = "cannot delete " + (imported_root / folder).string() + ": " + ec.message();
        return false;
    }
    return true;
}

}  // namespace thpsource2
