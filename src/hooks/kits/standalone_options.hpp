// The player's options of the standalone (docs/LAUNCHER.md, "What the game reads"): what THPSource2.exe passes in the environment, applied to the game's own
// memory at the places the game itself would set it. Nothing is set and nothing changes when the variables are absent, which is how every scenario and gate runs.
#pragma once

#include "../../runtime/call_args.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/thps4_goals.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll {

// The display the game is told it has. The program's video (standalone_video.cpp) decides it from the window and OT_ASPECT and hands it over before the boot
// (ot_standalone_set_display); the default is retail's 640 x 480.
struct Display {
    std::int32_t width = 640;       // the game's screen words (0x029da394 / 0x029da398): wider than 4:3, the game widens its own view (M3dInit_SetResolution, 0x00464690)
    std::int32_t height = 480;
    std::int32_t hud_width = 640;   // the width the 2D layer (HUD, menus, text) keeps its shape for, centred; equal to `width` when it is stretched with the screen
    bool stretch = false;           // the picture fills the window whatever its shape (only the pointer's mapping needs to know)
};
const Display& display();

// The quick start's modes (OT_QUICK_MODE): unset a free skate; single, speedrun (a Goals Speed Run, standalone_challenge.cpp), competition (a Competition Session)
enum class QuickMode { FreeSkate, Single, SpeedRun, Competition, Career, GapAttack };   // (Career: Arcade's CAREER only, ArcadeMode.md A11; as runtime arcade::Mode)

struct GameOptions {
    float fog_scale = 0.0f;        // OT_FOG_DISTANCE: > 0 replaces VideoFogYonScale (the file's FOGSCALE percentage / 100 stops at 5; "off" is far beyond every level)
    bool fog_off = false;
    int detail_distance = 100;     // OT_DETAIL_DISTANCE: percent (200, 400 ...) or "max" of the distance at which objects take a rougher model or are dropped (runtime/host_options.hpp); 100 the game's
    bool fov_fixed = false;        // OT_FOV=fixed: no widening of the view on a wide picture (the 4:3 view's horizontal angle for every shape); unset or "adjust": Hor+
    bool psx_textures = false;     // OT_PSX_TEXTURES=1: the PlayStation textures of the level files, not the PC port's replacement bitmaps
    bool psx_colour = false;       // OT_PSX_COLOR=1: a texture that is the PlayStation's own is drawn the PlayStation's way, texel x colour x 2 (drawkit::Presentation)
    int autokick = -1;             // OT_AUTOKICK 0 off, 1 on, 2 on until a brake stops the skater (then off until an ollie or trick); -1 leaves the game's (on)
    int vibration = -1;            // OT_VIBRATION 0 | 1
    bool unlock_levels = false;    // OT_UNLOCK: a comma list of levels, skaters, cheats
    bool unlock_skaters = false;
    bool unlock_cheats = false;
    bool unlock_decks = false;     // OT_UNLOCK has decks: every character owns every deck of its Skate Shop set (the texture census reaches every deck picture)
    bool unlock_movies = false;    // OT_UNLOCK has movies: the Options > Movies list plays every movie (runtime/host_options.hpp)
    int camera = 0;                // OT_CAMERA=1..6: the camera each level starts on (OT_REMEMBER_CAMERA: until the player picks another), 2 the game's second, 3..6 High, Low, Wide, First person (OT_CAMERA_VIEWS only)
    int music_level = -1;          // OT_MUSIC_LEVEL / OT_SFX_LEVEL: the Options > Sound levels (0..10 as the menu shows them) the game starts with, whatever a save holds; -1 (unset) the game's
    int sfx_level = -1;
    int trick_tips = -1;           // OT_TRICK_TIPS 0 | 1: Options > Display Options > Trick Tips at the start of every launch, whatever a save holds; -1 (unset) the game's (on)
    int quick_level = -1;          // OT_QUICK_START=<level>[,<skater>]: straight into a free skate (OT_QUICK_MODE: another mode) of that level
    int quick_skater = -1;
    QuickMode quick_mode = QuickMode::FreeSkate;   // OT_QUICK_MODE=single | speedrun | competition | gaps
    bool quick_wait = false;       // OT_QUICK_WAIT=1 (the launcher, a single session or competition): the rules screen waits for the player's PLAY; unset, the quick start presses it
    int quick_look = -1;           // OT_QUICK_LOOK=0..3: the skater's style A to D; -1 the game's
    int frame_rate = 30;           // OT_FRAME_RATE: 30 (the game's, unset), 60 (F1: levels; the limiter waits one tick, the clock is exact in realtime), or 120, 144, 165, 240 (F2: a scene of 60 / rate ticks on the sub-tick clock; framepacing::pacing_for)
    bool max_stats = false;       // OT_MAX_STATS=1: every skater's ten stats at 10 when the quick start launches its level
    bool has_quick_tricks = false;   // OT_QUICK_TRICKS=<106 hex digits>: the launcher's trick set, the 0x35-byte binding block every skater gets when the quick start
    std::uint8_t quick_tricks[0x35] = {};   // launches its level (src/launcher/thpsource2/core/trick_sets.hpp); only with OT_QUICK_START
    bool has_initials = false;    // OT_INITIALS=XYZ: the score entry starts from these three letters (A to Z or a space) instead of the game's remembered ones
    char initials[4] = {'A', 'A', 'A', 0};
};
const GameOptions& game_options();
// The player accepted three letters at a score entry (the game's table or Arcade's results): they become the initials every later entry starts from, in this run
// (write_initials keeps them) and in the launcher's You > Initials ([Game] Initials of OPENTONY_SETTINGS, taken back after the run): the last used letters win
void initials_entered(const std::string& letters);

// A movie's sound follows the game's music level (Options > Sound), as an attenuation in millibels added to its HAL volume (audio.h: gain = 10 ^ (mb / 2000))
std::int32_t movie_volume_offset_mb();                    // (standalone_movie.cpp)

void read_freelook_options();   // the free look's switches (standalone_freelook.cpp), read once with the options
void freelook_each_poll(int player, bool connected, const std::int16_t axes[4]);   // every input poll, after the scripted input: a player's look stick (axes: lx ly rx ry)

void options_after_load();      // the boot, after WINMAIN_LoadOptions has read the options file

// The level set (OT_LEVEL_SET=thps1|thps3|thps4, standalone_level_set.cpp; runtime/level_set.hpp): 0 THPS2, 1 THPS1's nine levels as rows 0..8, 2 THPS3's nine, 3 THPS4's
// eight (imported from the player's PSX disc). apply writes the set's data (or puts THPS2's back) and sets host_options().level_set; false when it cannot (the 32-bit
// build; an imported set with any of its levels' files missing)
bool level_set_apply(int set);
// every file of the THPS3 (2) or THPS4 (3) set's levels is in the import folder (64-bit only): Arcade's page of that set is offered
bool level_set_imported(int set);
int level_set_from_environment();
// the THPS1 data window (runtime/level_set.hpp kWindow) is committed: the set was applied once this run (its gap names live there)
bool level_set_window_committed();
// the folder a THPS3 or THPS4 set's files are read from: OT_IMPORT_DIR (the folder holding THPS3\ and THPS4\), else Data\Imported beside OPENTONY_DATA_DIR's
// Data\Unpacked, then the set's own folder
std::string level_set_import_dir(int set);
void level_set_gap_names();   // THPS3's and THPS4's gap names, both, whatever set is in play (PROGRESS counts them); read once
// A file of what the import of a game (1, 3, 4) has besides levels: Data\Imported\THPS<game>\<folder>\<file>. Empty when it is not there; of THPS1 only from the Dreamcast disc
std::vector<std::uint8_t> import_asset(int game, const std::string& folder, const std::string& file);

// Arcade's deck from elsewhere for this character (standalone_deck.cpp), "" for none or outside Arcade
std::string options_deck_ref(std::uint32_t character);
// Arcade's style of another game for this character (standalone_style.cpp), "" for none or outside Arcade
std::string options_style_ref(std::uint32_t character);
// THPS4's goals (plans THPS4career.md F2; goals4.bin, read once), empty without them or without the item models: an import from before F2, or a disc that lacks them
const runtime::thps4::Goals& level_set_thps4_goals();
// THPS4's own career in play (standalone_thps4.cpp, THPS4career.md F3): the switch (OT_THPS4_CAREER=1 and an import with goals), a run set up before its level loads
// (any other run clears it), its objects about to be made, whether one is on, whether a briefing holds the skater, and whether player one has a pad (the prompt's name)
bool thps4_career_switch();
void thps4_prepare(int level, bool career);
void thps4_run_begins();
bool thps4_active();
bool thps4_in_run();   // and none of Arcade's menus outside a run is up
// the stats' (standalone_stats.cpp): a bit a goal got since the run began, and a goal's name
std::uint32_t thps4_goals_of_run();
std::string thps4_goal_name(int row);
bool thps4_holds_skater();
void thps4_pad(bool in_use);   // player one's pad is plugged in and was used last, not the keyboard: what the prompts name
// CAREER's THPS4 page and PROGRESS (F6; kits/arcade_career4.hpp), for the loaded skater, `row` 0..7: 0 locked, 1 open, 2 complete; the two lines under the list; a
// purchase (host_options.hpp arcade_career_buy, an Arcade level id); a skater's totals, and a level's "6 OF 28" (empty: no goals there or no import)
int thps4_career_state(int row);
bool thps4_career_kept(bool again);   // its file is read and written; `again`: tried once more when it was not
std::string thps4_career_text(int row, bool second);
int thps4_career_buy(int id, bool confirmed);
struct Thps4Totals {
    bool in = false;   // the import has the goals
    int goals = 0, goals_of = 0, gold = 0, contests = 0;
};
Thps4Totals thps4_totals(int skater);
std::vector<std::uint8_t> level_set_import_file(int set, const std::string& name);   // a file of the set's import folder, empty when missing
// The calls that put the options to retail's defaults (Options_Init: the music at half, trick tips on) or to a save's (Career_ApplyLoadedSave): the launcher's go back after them
constexpr bool is_options_reset(std::uint32_t address) { return address == 0x00413f70 || address == 0x004165d0; }
void options_after_options_reset();
void options_after_input();     // the boot, after PCInput_Initialize has reset the controller options
void options_each_poll();       // every input poll: the values a save file or a menu may have put back

// The quick start (OT_QUICK_START): until the level it asks for has been launched, the resolver shows every call here first, as it shows them to a scenario
// (standalone_scenario.cpp). `before` may answer the call itself (true, the answer in `result`); `live` maps a Kit address to where the memory really is.
// After the launch only the calls a Goals Speed Run or a Competition Session follows are shown (options_watch_call).
bool options_watch_calls();
bool options_watch_call(std::uint32_t address);
bool options_before_call(std::uint32_t address, runtime::CallArgs& args, const char* caller, std::uint32_t (*live)(std::uint32_t), std::uint32_t& result);
void options_before_bindings();   // the poll's bindings are about to read the keys: the rules screen's PLAY is pressed here
void options_after_call(std::uint32_t address, const runtime::CallArgs& args, std::uint32_t (*live)(std::uint32_t));
// The player's skater (0..19, the select screen's row; -1 keeps the slot's) and look (0..3; a look the row has no model for, or one still locked, is left alone),
// as the select screen would set them: the quick start and a scenario's `skater` / `look` lines call it at the level select. Returns the look the slot holds after it.
int options_choose_skater(int skater, int look);

// The Goals Speed Run and the Competition Session (standalone_challenge.cpp; docs/LAUNCHER.md, "Quick start"): the quick start's two career sessions.
//   challenge_prepare_level   at the quick start's level select, before the level loads: the session's mode and level are set up (the level made a contest for a
//                             competition, the judging and clock options of host_options.hpp)
//   challenge_watches         the resolver call a session follows: Game_PrepareVideoMasksWrapper (0x00469900), which every run's object set-up calls before it reads
//                             which goals and cash the career has
//   challenge_before_call     that call: the career record is made ready for the run (a speed run starts with no goals, a competition with every goal and the cash)
//   challenge_each_poll       every input poll: the speed run's clock and its end; the competition's heats and result (the quick start's,
//                             and the career's own contests, read only)
//   challenge_shutdown        the program ends (the quick start's Quit): a result not yet written is
void challenge_prepare_level();
bool challenge_watches(std::uint32_t address);
void challenge_before_call(std::uint32_t address);
void challenge_each_poll();
void challenge_shutdown();
// Career_ApplyLoadedSave: before it, whether it is Classic Mode loading a career; after it, Arcade's THPS2 progress added to the career in memory
constexpr bool is_career_loaded(std::uint32_t address) { return address == 0x004165d0; }
bool classic_career_loads();
void classic_career_join();
// Arcade's CAREER (ArcadeMode.md A11; kits/arcade_career.hpp): a level's state in its chain (0 locked, 1 open, 2 complete), the line under CAREER's list, and the
// run just ended (the level's goals now, of how many, how many the run added, the level it opened or -1): false when the last run was not a CAREER run
int career_state(int level);
const char* career_notice();     // the Arcade menu's line while a career file cannot be read or written (host_options.hpp arcade_notice)
const char* career_run_note();   // the goals screen's line after a run with a cheat on (arcade_run_note)
int career_import_start();   // Arcade starts with THPS3 imported: its goals' and pickups' cash, needs and purses read (goals.bin, the TRGs); 2 all, 1 no judges, 0 no goals
std::string career_text(int level);
std::string career_total_text(int level);   // CAREER's second line: this skater's totals in the level's game (arcade_career.hpp total_text)
bool career_result(int& got, int& total, int& fresh, int& opened);
// The CAREER contest just ended (ClassicCareer.md C3; standalone_challenge.cpp): its medal, the best kept, the purse it added, the level it opened or -1, `improved` a
// better medal kept, `hint` what opens the next level (empty when it is open). False when there is none to show, once per contest
bool competition_result(int& run_medal, int& best, int& cash, int& opened, bool& improved, std::string& hint);
// Arcade's PROGRESS (kits/arcade_progress.hpp): the skaters its page goes through and a skater's page (host_options.hpp arcade_progress_skaters, arcade_skater_lines)
void progress_skaters(std::vector<int>& skaters, int& start);
void progress_skater_lines(int skater, int index, int count, std::vector<runtime::HostOptions::ArcadeText>& out);
std::uint32_t quick_front_mode();   // the shell's game mode for the quick start's mode: 1 career, 2 free skate, 3 single session
bool speed_run_level(int level);    // the level has goals a speed run can finish: Hangar, School II, New York City, Venice Beach, Philadelphia
// the cash speed runs earned and gave back (never kept in the career record, so it adds to no career's cash) for that character since the game started: the
// stats add it to the record's all-cash-earned word, so the launcher's stats and progress still count it
std::uint32_t speed_run_cash_taken(std::int32_t character);

// PCInput_ActuatorOn(port, duration, motor, strength) / PCInput_ActuatorOff on the HAL's pad
void options_rumble(std::uint32_t port, std::uint32_t duration, std::uint32_t motor, std::uint32_t strength);
void options_rumble_stop();

}  // namespace opentony::kitdll
