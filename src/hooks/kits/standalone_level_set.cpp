// The level set (plans thps1.md, THPS3+4.md; runtime/level_set.hpp): OT_LEVEL_SET=thps1 puts THPS1's nine career levels in rows 0..8 of the game's level table for the
// run; thps3 / thps4 the levels imported from the player's PSX disc (Data\Imported\THPS3|THPS4, or OT_IMPORT_DIR's THPS3|THPS4), served by standalone_files.cpp.
// The data (PARTYMOD's rows, gap list and sound banks) goes into guest memory here; the ported functions read host_options().level_set for the behaviours.
// level_set_apply can also go back to THPS2 (the game's own bytes, kept the first time the THPS1 data is written) for a later swap between levels.
#include "standalone_options.hpp"
#include "standalone_trick_list.hpp"
#include "../../launcher/stats.hpp"   // set_imported_gap_names

#include "../../runtime/host_options.hpp"
#include "../../runtime/imported_assets.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/thps4_goals.hpp"
#include "guest_arena.hpp"
#include "kit_bridge.hpp"
#include "standalone_userdata.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace ls = runtime::level_set;

std::map<std::uint32_t, std::vector<std::uint8_t>> g_thps2;   // the game's own bytes under every write outside the window any set made, by address
bool g_window = false;

void write(std::uint32_t address, const std::vector<std::uint8_t>& bytes) {
    std::memcpy(arena::host(address), bytes.data(), bytes.size());
}

const char* set_name(int set) {
    switch (set) {
    case ls::kThps1: return "THPS1";
    case ls::kThps3: return "THPS3";
    case ls::kThps4: return "THPS4";
    default: return "THPS2";
    }
}

bool file_present(const std::string& path) {
    std::FILE* file = host_fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    std::fclose(file);
    return true;
}

// the bytes the import wrote of each file: manifest.ini's [files] rows, "name = size sha256"
std::map<std::string, long> import_sizes(const std::string& folder) {
    std::map<std::string, long> sizes;
    std::FILE* file = host_fopen(folder + "/manifest.ini", "rb");
    if (file == nullptr) {
        return sizes;
    }
    char line[512], name[128];
    long size = 0;
    for (bool files = false; std::fgets(line, sizeof line, file) != nullptr;) {
        if (line[0] == '[') {
            files = std::strncmp(line, "[files]", 7) == 0;
        } else if (files && std::sscanf(line, "%127s = %ld", name, &size) == 2) {
            sizes[name] = size;
        }
    }
    std::fclose(file);
    return sizes;
}

bool file_whole(const std::string& path, long size) {
    std::FILE* file = host_fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    const bool whole = std::fseek(file, 0, SEEK_END) == 0 && std::ftell(file) == size;
    std::fclose(file);
    return whole;
}

// a THPS3 or THPS4 set is taken only with every file of every level: a level whose file is missing never finishes loading (L1: "PClseek failed" and a loop), one
// whose file was cut short stops the game (a full disk, a copy broken off)
bool imported_files_present(int set, bool quiet = false) {
    const std::string folder = level_set_import_dir(set);
    std::string missing;
    int missing_count = 0;
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(set, &count);
    const std::map<std::string, long> sizes = import_sizes(folder);
    for (int k = 0; k < count; ++k) {
        for (const std::string& name : ls::imported_files(set, levels[k])) {
            const auto size = sizes.find(name);
            if (size != sizes.end() ? !file_whole(folder + "/" + name, size->second) : !file_present(folder + "/" + name)) {
                if (++missing_count <= 6) {
                    missing += (missing.empty() ? "" : ", ") + name;
                }
            }
        }
    }
    if (missing_count == 0 || quiet) {
        return missing_count == 0;
    }
    std::printf("level set: %s refused: %s lacks %d of its levels' files, or their end (%s%s)\n", set_name(set), folder.c_str(), missing_count, missing.c_str(),
                missing_count > 6 ? ", ..." : "");
    std::fflush(stdout);
    return false;
}

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::vector<std::uint8_t> bytes;
    std::FILE* file = host_fopen(path, "rb");
    if (file == nullptr) {
        return bytes;
    }
    std::uint8_t chunk[1024];
    for (std::size_t n; (n = std::fread(chunk, 1, sizeof chunk, file)) > 0;) {
        bytes.insert(bytes.end(), chunk, chunk + n);
    }
    std::fclose(file);
    return bytes;
}

// The set's own sound (plans THPS3+4.md L6): every bank's .sfx beside the level files (an import made before L6 has none: the THPS2 banks then)
std::vector<std::vector<std::uint8_t>> imported_sfx(int set) {
    std::vector<std::vector<std::uint8_t>> tables;
    for (const std::string& bank : ls::imported_banks(set)) {
        std::FILE* file = host_fopen(level_set_import_dir(set) + "/" + bank + ".sfx", "rb");
        if (file == nullptr) {
            return {};
        }
        std::vector<std::uint8_t> bytes;
        std::uint8_t chunk[1024];
        for (std::size_t n; (n = std::fread(chunk, 1, sizeof chunk, file)) > 0;) {
            bytes.insert(bytes.end(), chunk, chunk + n);
        }
        std::fclose(file);
        if (ls::parse_ps1_sfx(bytes).empty()) {
            return {};
        }
        tables.push_back(std::move(bytes));
    }
    return tables;
}

}  // namespace

bool level_set_window_committed() { return g_window; }

bool level_set_imported(int set) { return ls::imported_set(set) && !arena::kFlat && imported_files_present(set, true); }

std::vector<std::uint8_t> import_asset(int game, const std::string& folder, const std::string& file) {
    std::string root = level_set_import_dir(ls::kThps3);   // ".../Imported/THPS3"
    root = root.substr(0, root.find_last_of('/') + 1) + "THPS" + std::to_string(game) + "/";
    if (game == 1) {
        static const bool retired = [&] {
            const std::vector<std::uint8_t> manifest = read_file(root + "manifest.ini");
            return runtime::imported::retired(std::string(manifest.begin(), manifest.end()));
        }();
        if (retired) {
            return {};
        }
    }
    return read_file(root + folder + "/" + file);
}

std::string level_set_import_dir(int set) {
    std::string root;
    if (const char* dir = std::getenv("OT_IMPORT_DIR"); dir != nullptr && *dir != '\0') {
        root = dir;
    } else if (const char* data = std::getenv("OPENTONY_DATA_DIR"); data != nullptr && *data != '\0') {
        root = std::string(data) + "/../../Imported";   // Data\Unpacked\data -> Data\Imported
    } else {
        root = "Data/Imported";
    }
    return root + "/" + ls::imported_folder(set);
}

std::vector<std::uint8_t> level_set_import_file(int set, const std::string& name) { return read_file(level_set_import_dir(set) + "/" + name); }

const runtime::thps4::Goals& level_set_thps4_goals() {
    static const runtime::thps4::Goals goals = [] {
        const std::string folder = level_set_import_dir(ls::kThps4) + "/";
        for (const ls::ImportedItemFile& item : ls::kThps4ItemFiles) {
            if (!file_present(folder + item.file)) {
                return runtime::thps4::Goals{};
            }
        }
        runtime::thps4::Goals read = runtime::thps4::parse_goals(read_file(folder + runtime::thps4::kFile));
        runtime::thps4::settle(read, !read.empty() && trick_list_has(runtime::thps4::kDiscTricks));   // the disc's own, or with an import from before its tricks the stand-ins
        return read;
    }();
    return goals;
}

void level_set_gap_names() {
    static bool read = false;
    if (std::exchange(read, true)) {
        return;
    }
    for (const int set : {ls::kThps3, ls::kThps4}) {
        if (imported_files_present(set)) {
            opentony::stats::set_imported_gap_names(set, ls::parse_imported_gaps(read_file(level_set_import_dir(set) + "/" + ls::kGapsFile)));
        }
    }
}

bool level_set_apply(int set) {
    if (set == runtime::host_options().level_set) {
        return true;
    }
    if (set != ls::kThps2 && arena::kFlat) {
        std::printf("level set: %s needs the 64-bit build\n", set_name(set));
        std::fflush(stdout);
        return false;
    }
    if (ls::imported_set(set) && !imported_files_present(set)) {
        return false;
    }
    audio_keep_crowd();   // Skatestreet's crowd (bank 9), for Arcade CAREER's contests, before THPS1's banks go over it
    audio_free_banks(ls::kSetFirstBank, ls::kSetBankCount);   // the sounds the old set's banks loaded, before their entries are overwritten
    for (const auto& [address, bytes] : g_thps2) {
        write(address, bytes);   // THPS2's bytes back first: a set's writes are made over the game's own table, never over another set's
    }
    if (set != ls::kThps2) {
        if (!g_window) {
            if (!arena::commit(ls::kWindow, ls::kWindowSize)) {
                std::printf("level set: cannot commit the set's data window\n");
                std::fflush(stdout);
                return false;
            }
            g_window = true;
        }
        std::vector<ls::Write> writes;
        if (ls::imported_set(set)) {
            // the set's own banks over 4.. (THPS2's VABLookup is back in place: its ids are the ones an alias must not take)
            const std::vector<std::vector<std::uint8_t>> sfx = imported_sfx(set);
            ls::SoundBanks banks = sfx.empty() ? ls::SoundBanks{} : ls::imported_sound_banks(set, sfx, arena::host(ls::kVabLookup));
            // the career goals (plans THPS3goals.md G3): goals.bin's rows (an import made before G2 has none: every row keeps no goals)
            const std::vector<ls::GoalLevel> goals = ls::parse_imported_goals(read_file(level_set_import_dir(set) + "/" + ls::kGoalsFile));
            writes = ls::imported_writes(set, !banks.writes.empty(), goals, set == ls::kThps3 && file_present(level_set_import_dir(set) + "/" + ls::kThps3Items.file));
            std::printf("level set: %s goals: %zu levels\n", set_name(set), set == ls::kThps4 ? level_set_thps4_goals().levels.size() : goals.size());
            writes.insert(writes.end(), banks.writes.begin(), banks.writes.end());
            ls::set_sound_aliases(banks.aliases);
            // the levels' gaps (L8): gaps.bin's rows as one list a level (an import made before L8 has none: every row keeps the empty list)
            const std::vector<ls::GapRow> rows = ls::parse_imported_gaps(read_file(level_set_import_dir(set) + "/" + ls::kGapsFile));
            opentony::stats::set_imported_gap_names(set, rows);   // the levels' gap totals and names, for the NEW GAP! message (standalone_stats.cpp)
            const ls::ImportedGapLists gaps = ls::imported_gap_lists(set, rows);
            writes.insert(writes.end(), gaps.writes.begin(), gaps.writes.end());
            ls::set_imported_gap_lists(gaps.lists);
            std::printf("level set: %s gaps: %zu\n", set_name(set), gaps.gaps);
            std::printf("level set: %s sound: %s (%zu banks, %zu ids aliased)\n", set_name(set), banks.writes.empty() ? "THPS2's banks" : "the disc's own",
                        banks.writes.size(), banks.aliases.size());
        } else {
            writes = ls::set_writes(set);
        }
        for (const ls::Write& w : writes) {
            if ((w.address < ls::kWindow || w.address >= ls::kWindow + ls::kWindowSize) && g_thps2.find(w.address) == g_thps2.end()) {
                const std::uint8_t* at = arena::host(w.address);
                g_thps2.emplace(w.address, std::vector<std::uint8_t>(at, at + w.bytes.size()));
            }
        }
        for (const ls::Write& w : writes) {
            write(w.address, w.bytes);
        }
    }
    if (!ls::imported_set(set)) {
        ls::set_sound_aliases({});
        ls::set_imported_gap_lists({});
    }
    audio_mark_banks_unloaded(ls::kSetFirstBank, ls::kSetBankCount);
    runtime::host_options().level_set = set;
    switch (set) {
    case ls::kThps1: std::printf("level set: THPS1 (rows 0..8: PARTYMOD's rows, gaps, sound banks)\n"); break;
    case ls::kThps3:
    case ls::kThps4:
        std::printf("level set: %s (rows 0..%d from %s)\n", set_name(set), ls::set_levels(set) - 1, level_set_import_dir(set).c_str());
        break;
    default: std::printf("level set: THPS2\n"); break;
    }
    std::fflush(stdout);
    return true;
}

int level_set_from_environment() {
    const char* text = std::getenv("OT_LEVEL_SET");
    if (text == nullptr) {
        return ls::kThps2;
    }
    const std::string value = text;
    if (value == "thps1" || value == "THPS1" || value == "1") {
        return ls::kThps1;
    }
    if (value == "thps3" || value == "THPS3") {
        return ls::kThps3;
    }
    if (value == "thps4" || value == "THPS4") {
        return ls::kThps4;
    }
    return ls::kThps2;
}

}  // namespace opentony::kitdll
