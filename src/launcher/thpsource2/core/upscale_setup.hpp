// THPSource2 launcher: what the "Upscale textures" button needs besides the pipeline (texture-upscaling plan T5; docs/LAUNCHER.md, "Upscaled textures"). Portable:
// the shipped data (the census recipe, the class table and the download pins, compiled in from re/config by scripts/make_upscale_tables.py), the downloads' plan
// and check, one census run's environment, the merge of the runs' dumps, and what is on disk. The app runs the processes (curl.exe, tar.exe, the game, the tool).
#pragma once

#include "upscale.hpp"
#include "runtime/deck_pictures.hpp"
#include "runtime/imported_assets.hpp"
#include "runtime/level_set.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace thpsource2::upscale_setup {

struct FilePin {
    const char* url;
    std::uint64_t size;
    const char* sha256;
};
struct Download {   // the tool: a zip whose `member` is the program
    const char* name;
    const char* url;
    std::uint64_t size;
    const char* sha256;
    const char* member;
    const char* licence;
    const char* source;
};
struct ModelPin {
    const char* save_as;   // the name the pipeline runs it by: models\<save_as>.param + .bin
    const char* licence;
    const char* author;
    FilePin param;
    FilePin bin;
};
// One run of the census recipe (re/config/texture_census.yml): a level run (the scenario bootstrap launches the level) or a keyed session from the boot
struct CensusRun {
    const char* name;
    bool psx;
    int level;             // -1: a session
    int skater;            // -1: the scenario's
    int look;
    int frames;
    const char* actions;   // the scenario's action lines, one a line
    const char* keys;      // a session's OPENTONY_SESSION_KEYS
    int deliveries;        // a session's
    const char* unlock;    // the run's own OT_UNLOCK; nullptr: the recipe's
    bool undrawn_2d;
    int level_set;         // OT_LEVEL_SET: 0 THPS2's levels, 1 THPS1's (rows 0..8, docs/THPS1_LEVELS.md), 2 THPS3's, 3 THPS4's (an imported disc's)
};

const Download& tool();
std::span<const ModelPin> models();
const ModelPin* model(const std::string& name);
std::span<const CensusRun> census();
std::string census_unlock();
std::uint64_t census_hash();   // of the recipe: a finished census is not run again while it is the same
// The hash of the recipe's first `runs` runs (census_hash() is all of them). New runs are appended to the recipe, so an older finished census's hash is one of
// these: census_runs_done finds how many runs it covered (0: none, or a census.done of another recipe), and only the rest run (THPS1's levels, 2026-12-13).
std::uint64_t census_hash(std::size_t runs);
std::size_t census_runs_done(const std::filesystem::path& dump);   // from Data\TextureDump\census.done's first line
// The recipe's first census_base() runs are every player's (THPS2's and THPS1's levels; census_hash() is theirs); after them come the runs of an imported
// THPS3 / THPS4 disc's levels (level_set 2, 3), run only when that disc is in Data\Imported (the caller's `sets`). census.done's later lines name each set whose runs finished:
// "set<N> <census_set_hash(N)>", so importing a disc after a census makes Update run that disc's runs alone.
std::size_t census_base();
std::uint64_t census_set_hash(int set);
unsigned census_sets_done(const std::filesystem::path& dump);
std::vector<std::size_t> census_todo(const std::filesystem::path& dump, unsigned sets);   // the recipe's indices still to run
std::string census_done_text(unsigned sets);   // census.done after a census that covered every player's runs and these sets
upscale::Options chosen_options();   // the person's pick (re/config/upscaler.yml `chosen`)

// The class table, written back as re/config/texture_classes.tsv byte for byte (the pipeline reads a file, and the set's stamp holds its hash)
std::string class_table_text();
bool write_class_table(const std::filesystem::path& file, std::string& error);

// ---- the downloads ----
struct Fetch {
    std::string what;              // for the progress line
    std::string url;
    std::filesystem::path to;      // the file the download writes
    std::uint64_t size = 0;
    std::string sha256;
    bool zip = false;              // the tool's zip: unpacked, its member moved to `program`
    std::string member;
    std::filesystem::path program;
};
// What is missing in `folder` (Data\Upscaler) for `options`: the tool unless `program` exists, each model a class uses unless both its files are there and the right
// size. A model the pins do not name is not fetched (the pipeline then reports it missing).
std::vector<Fetch> download_plan(const std::filesystem::path& folder, const upscale::Options& options);
std::uint64_t download_bytes(const std::vector<Fetch>& plan);
// A downloaded file's size and SHA-256; a wrong one is deleted and the error says which
bool check_download(const Fetch& fetch, std::string& error);

// ---- the census ----
struct CensusPaths {
    std::filesystem::path game;       // the game folder (the run's working directory)
    std::filesystem::path data;       // Data\Unpacked\data (OPENTONY_DATA_DIR)
    std::filesystem::path pkr;        // ALL.PKR
    std::filesystem::path run_dir;    // Data\TextureDump\runs\<name>: the dump, the log, the scenario file, an empty saves and config folder
    std::filesystem::path imported = {};   // Data\Imported (OT_IMPORT_DIR for a THPS3 / THPS4 run)
};
// The run's environment (every OT_ and OPENTONY_ variable the game reads that the run needs; the app starts from its own environment without any of them)
std::vector<std::pair<std::string, std::string>> census_environment(const CensusRun& run, const CensusPaths& paths);
std::string scenario_text(const CensusRun& run);   // a level run's OT_SCENARIO file
int census_deliveries(const CensusRun& run);

// Folds the runs' dumps (each <run>\index.tsv and its PNGs) into `out` (Data\TextureDump), which may hold a dump already (the player's own, Debug mode): a key
// new to `out` gets its PNG moved and its row; a known one has its use, wrap and mod2x widened (the union over runs, as scripts/texture_census.py merges).
// Returns the number of keys in `out` after it, -1 with `error`.
int merge_dumps(const std::vector<std::filesystem::path>& runs, const std::filesystem::path& out, std::string& error);

// ---- THPS1's Dreamcast disc ----
// Its textures need no census run: the import holds each one's picture under the key the game's upload gets (levels\, skaters\, items\: core/psx6_convert.hpp), and a deck's board in
// play is a bitmap whose key can be worked out. Those the class table knows (evidence "disc:wrap" or "disc:clamp") go straight into the dump, in full colour.
struct DiscFolders {
    std::vector<std::filesystem::path> pictures;   // folders of <key>.png
    std::filesystem::path boards;                  // the folder of the boards in play (g1*.bmp), or empty
};
DiscFolders disc_folders(const std::filesystem::path& imported, const opentony::runtime::imported::States& kinds);   // `kinds`: ps1_assets(imported, 1)
// What dreamcast.done in the dump holds once these folders' textures are in it (a hash of their file names); empty: nothing imported
std::string disc_mark(const DiscFolders& folders);
bool disc_todo(const std::filesystem::path& dump, const DiscFolders& folders);
// The key of the surface the game makes of an 8-bit board (RenderKit::palette_create, as psx6_convert's upload_key)
std::uint64_t board_key(const opentony::runtime::decks::Picture& board);
// Copies them into the dump with their index rows; a picture a run dumped in fewer colours is replaced. How many, -1 with `error`
int add_disc_textures(const std::filesystem::path& dump, const DiscFolders& folders, std::string& error);

// ---- what is on disk ----
struct State {
    bool tool = false;            // Data\Upscaler\upscayl-bin.exe
    bool models = false;          // every model the pick needs
    bool census = false;          // Data\TextureDump\census.done with this recipe's hash
    int census_new = 0;           // a census was finished before: the runs to add (an older recipe's new runs, a disc imported since; they run alone at the next Start), and 1 for disc_todo
    int dumped = 0;               // PNGs in Data\TextureDump
    int upscaled = 0;             // PNGs in Data\Upscaled
    std::uintmax_t upscaled_bytes = 0;
    unsigned sets = 0;            // the imported discs, as given: estimate_bytes
    bool disc = false;            // THPS1's Dreamcast textures are imported
    bool stamp = false;           // Data\Upscaled\stamp.txt is there: a set the pipeline made (and finished, or was stopped)
};
State state(const std::filesystem::path& upscaler, const std::filesystem::path& dump, const std::filesystem::path& upscaled, const upscale::Options& options,
            unsigned sets = 0, const DiscFolders& disc = {});   // sets: bit 1 << set of each imported PSX disc (ps1_levels_imported), whose runs the census takes; disc: THPS1's
// A set exists that the game can use: at least one upscaled PNG and a stamp
inline bool set_exists(const State& s) { return s.upscaled > 0 && s.stamp; }
// The disk a full set takes with the discs of `state` (measured 2026-12-24: every player's textures 800 MB at 4x and 210 at 2x, THPS1's Dreamcast ones 385 and 102)
std::uint64_t estimate_bytes(int scale, const State& state = {});

}  // namespace thpsource2::upscale_setup
