// The player's options of the standalone (standalone_options.hpp; docs/LAUNCHER.md, "What the game reads").
#include "dreamcast_files.hpp"
#include "standalone_options.hpp"
#include "standalone_scores.hpp"
#include "standalone_trick_list.hpp"
#include "standalone_stats.hpp"
#include "standalone_deck.hpp"
#include "standalone_new_skaters.hpp"
#include "standalone_style.hpp"
#include "standalone_moves.hpp"
#include "standalone_pictures.hpp"
#include "standalone_prompts.hpp"
#include "standalone_ride.hpp"
#include "standalone_gaps.hpp"
#include "standalone_split.hpp"
#include "arcade_settings.hpp"

#include "kit_bridge.hpp"

#include "../../hal/audio.h"
#include "../../hal/input.h"
#include "../../runtime/arcade_lists.hpp"
#include "../../runtime/atmosphere.hpp"
#include "../../runtime/camera_choice.hpp"
#include "../../runtime/draw_kit.hpp"
#include "../../runtime/frame_pacing.hpp"
#include "../../runtime/free_look.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/trick_database.hpp"
#include "guest_arena.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace opentony::kitdll {

const OtHalInputBackend* platform_input();   // standalone_platform.cpp: the HAL's input service, or null

namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kVideoFogYonScale = 0x005485a0;      // float: the far plane and the depth cue's reach, as a multiple of the level's own (the options file's FOGSCALE / 100)
constexpr std::uint32_t kConfiguredTextureRoot = 0x00549f24; // byte: the PC port's replacement bitmaps (NEWTEX\<level>\) are looked for (D3DTex_OpenImage, 0x004d8770)
constexpr std::uint32_t kAutoKickSetting = 0x0056a3d8;       // two words, one a player (re/evidence/functions/autokick-option.md)
constexpr std::uint32_t kVibrationSetting = 0x0056a3e0;
constexpr std::uint32_t kAutoKickState = 0x0055fc2c;         // the controller page's copies
constexpr std::uint32_t kVibrationState = 0x0055fc34;

// the Options > Sound levels, 0..12 (shown as 0..10), and the mixer words derived from them. The audio code's use settles which is which (audio_game.hpp: 0x0052be44 scales the
// sound effects, 0x0052be48 is the CD music's volume), though career_save.cpp names the two the other way round; Options_Init starts the music at 6 and the effects at 12
constexpr std::uint32_t kSfxLevel = 0x0055fb3c;
constexpr std::uint32_t kMusicLevel = 0x0055fb40;
constexpr std::uint32_t kSfxMixer = 0x0052be44;               // level x 0x555
constexpr std::uint32_t kMusicMixer = 0x0052be48;             // level x 0x15
// the save image's copies of the two levels (Career_SerializeLiveState writes them from the levels above, Career_ApplyLoadedSave reads them back). The pause menu's Sound
// screen starts its lines from them, shows its TRACK line as "--" with the music copy at 0, and sets the music mixer from that copy as it closes (front_update_late.cpp)
constexpr std::uint32_t kSfxImage = 0x0056a2e8;
constexpr std::uint32_t kMusicImage = 0x0056a2ec;
constexpr std::uint32_t kLevelMax = 12;
// Options > Display Options > Trick Tips: the live word (Options_Init sets it to 1) and the save image's copy (career_save.cpp kLiveOptionA / kImgOptionA)
constexpr std::uint32_t kTrickTipsOption = 0x0055fcc0;
constexpr std::uint32_t kTrickTipsImage = 0x0056a46c;

constexpr std::uint32_t kPixelAspectX = 0x00563a6c;          // 4.12: the view's vertical scale (M3dInit_SetResolution, 0x00464690, sets both from the screen's size)
constexpr std::uint32_t kPixelAspectY = 0x00563a70;          // 4.12: the view's horizontal scale, and a factor of the projection distance

// the unlocks (src/runtime/career.hpp, skater_manager.hpp)
constexpr std::uint32_t kAllLevelsOpen = 0x0056a8e4;         // the game's own "all levels" switch: every level select and the career's level test read it
constexpr std::uint32_t kCheats = 0x0056a374;                // 17 entries of 4 bytes: unlocked, the character that earned it, on / off
constexpr std::uint32_t kCheatCount = 17;
constexpr std::uint32_t kInitialsImage = 0x0056a408;         // the remembered score initials in the save image (three bytes; the score tables take their letters from here)
constexpr std::uint32_t kInitialsLive = 0x0055fc5c;          // the live copy, a C string ("AAA" at start-up)
constexpr std::uint32_t kSkaterRows = 0x0053a3b8;            // SkaterModelNameTable: 20 rows of 0x170 bytes
constexpr std::uint32_t kSkaterRowStride = 0x170;
constexpr std::uint32_t kSkaterRowUnlocked = 0x158;          // dword: the character can be chosen
constexpr std::uint32_t kSkaterRowFlags = 0x15c;             // 0x40 / 0x80 / 0x100 / 0x200: the four hidden characters (Career::unlock_character, 0x00416f80)
constexpr std::uint32_t kCareerRecordCount = 20;             // kCareerRecords (above): one per Select Player row
constexpr std::uint32_t kRecDecksOwned = 0x34;               // u32: a bit per deck of the character's sponsor set the character owns (EquipSelect::owns_deck, 0x004448c0)
constexpr std::uint32_t kAllDecks = 0x000fffffu;             // a set holds at most 20 decks
// the deck and trucks ridden (equip_select_window.cpp, front_shell.cpp sync_skater_slots; Career::options_init resets them: deck 0 of the own set, Medium)
constexpr std::uint32_t kCharacterDeck = 0x0055fafa;          // + character: the deck in the set
constexpr std::uint32_t kCharacterDeckSet = 0x0055fb0e;       // + character: the set (a character's own: its row)
constexpr std::uint32_t kCharacterTruck = 0x0055fb22;         // + character: 0 Tight, 1 Medium, 2 Loose
constexpr std::uint32_t kPlayerSavedDeck = 0x0055fb36;        // + player: the copies the shell keeps
constexpr std::uint32_t kPlayerSavedSet = 0x0055fb38;
constexpr std::uint32_t kPlayerSavedTruck = 0x0055fb3a;
constexpr std::uint32_t kPlayerDeck = 0x0056a2dc;             // + player: live, read by the level's load (CoreKit) and SkaterKit::init_stats (the trucks)
constexpr std::uint32_t kPlayerDeckSet = 0x0056a688;
constexpr std::uint32_t kPlayerTruck = 0x0056a2e0;

// the quick start: the shell's own words (src/runtime/front_main.cpp) and the calls the scenario bootstrap uses (standalone_scenario.cpp)
constexpr std::uint32_t kFrontStatus = 0x00561bfc;           // GStatus: the in-level front end's screen (0 play)
constexpr std::uint32_t kStatusArcade = 0x41;                 // runtime front.hpp kStatusArcade, kStatusArcadeLevels: Arcade Mode's menus
constexpr std::uint32_t kStatusArcadeLevels = 0x42;
constexpr std::uint32_t kStatusArcadeSettings = 0x43;         // front.hpp kStatusArcadeSettings (A4)
constexpr std::uint32_t kStatusArcadeProgress = 0x46;         // front.hpp kStatusArcadeProgress, from the home only
constexpr std::uint32_t kLoopExit = 0x0056a8d0;              // 0 while a level runs, 7 while one loads, else the shell (diag_frames.hpp SceneWords)
bool g_arcade_trip = false;                                   // an Arcade level list chose another level or mode: the shell's frames are not shown (ot_standalone_hold_present)
constexpr std::uint32_t kFrontMode = 0x00561c74;             // the game mode the shell's screens pass on: 2 is the free skate, 3 the single session (the HUD hides the session clock in 2 and 4, and 4 is the two-player free skate)
constexpr std::uint32_t kModeSingleSession = 3;
constexpr std::uint32_t kModeFreeSkate = 2;
constexpr std::uint32_t kModeCareer = 1;                     // the speed run and the competition session (standalone_challenge.cpp)
constexpr std::uint32_t kFrontTwoPlayers = 0x00561c70;
constexpr std::uint32_t kMainMenuScreen = 0x0046aee0;
constexpr std::uint32_t kKeyDown = 0x004e41b0;
constexpr std::uint32_t kPreLoad = 0x004a90f0;
constexpr std::uint32_t kPreUnload = 0x004a9330;
constexpr std::uint32_t kLevelSelectScreen = 0x004588f0;
constexpr std::uint32_t kLevelSelectPre = 0x0052cc64;        // the level select's .pre file name
constexpr std::uint32_t kSelectCharacter = 0x004b18d0;       // SkaterManager_SelectCharacterChecked(character, player)
constexpr std::uint32_t kKeyboardState = 0x006a43e4;
constexpr std::uint8_t kConfirmScanCode = 0x10;
constexpr std::uint32_t kPrintfLog = 0x004cf850;
constexpr std::uint32_t kSummaryLogFormat = 0x00535ad4;      // NETMENU_InitSummary's log line: the rules screen is up
constexpr std::uint8_t kSummaryScanCode = 0x1c;              // Enter
constexpr std::uint32_t kControlMode = 0x006a6964;
constexpr std::uint32_t kPlayResult = 0x26;                  // the main menu's answer that leads to the level select

// the music's place (src/runtime/audio_game.hpp): the CD tracks are 4 groups of 8; the next track is found from the current group and track, skipping empty ones and
// the first two groups (index < 0x10)
constexpr std::uint32_t kXaGroup = 0x0056b888;
constexpr std::uint32_t kXaTrack = 0x0056b88c;
constexpr std::uint32_t kTrackLengths = 0x0053770c;          // 32 dwords, -1: no such track
constexpr std::uint32_t kCareerRecords = 0x00568a6c;         // per-character career record, 0x104 bytes (skater_manager.hpp)
constexpr std::uint32_t kCareerRecordStride = 0x104;
constexpr std::uint32_t kRecordStatsOffset = 0x38;           // ten signed stat bytes of a record: what the game reads (career.hpp kRecStats)
constexpr std::uint32_t kRecordBindings = 0xcc;              // the record's 0x35-byte trick binding block (trick_database.hpp kConfigBindings)
constexpr std::uint32_t kAlternateBindings = 0x0056a690;     // the alternate block: Tony Hawk in his third style (createobj_misc.cpp kAlternateBlock)
constexpr std::uint32_t kTricksImage = 0x0056a894;           // the loaded TRICKS.BIN (createobj_misc.cpp)
constexpr std::uint32_t kTrickTableOne = 0x00568a50;         // PlayerOneTrickScriptTable: player one's table, built at the level's set-up (TrickTable_BuildForPlayer)
constexpr std::uint32_t kSkaterManager = 0x0056c580;
constexpr std::uint32_t kSkaterSlot = kSkaterManager + 4;    // the first player's slot entry: character, custom slot, costume
constexpr std::uint32_t kSlotCostume = 8;
constexpr std::uint32_t kRememberedCostume = 0x68;           // + character * 4

constexpr int kDetailMax = 100000;   // OT_DETAIL_DISTANCE=max: a thousand times the game's distances, beyond every level (the arena guard in render_objects is what limits it)
constexpr float kFogOff = 64.0f;   // "off": the far plane 64 times the level's own, beyond every level; the depth cue starts at the same multiple, so nothing in view fades

Display g_display;
GameOptions g_options;
bool g_options_read = false;

bool flag(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr && *value != '\0' && std::strcmp(value, "0") != 0;
}

// OT_QUICK_TRICKS: the binding block as 106 hex digits (trick_block_hex). Each ordinary slot and special trick a record index below 0x80 or 0xff (none; with OT_TRICK_LIST
// any, usable_tricks takes out what the list in play lacks), each special
// combination one of the 36 or 0xff, a special's trick and combination both set or both empty; anything else is refused whole (the game would index past its tables)
bool parse_trick_block(const char* text, std::uint8_t (&block)[0x35]) {
    if (std::strlen(text) != 2 * sizeof block) {
        return false;
    }
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (std::size_t k = 0; k < sizeof block; ++k) {
        const int high = digit(text[2 * k]);
        const int low = digit(text[2 * k + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        block[k] = static_cast<std::uint8_t>(high * 16 + low);
    }
    for (std::size_t k = 0; k < 0x30; ++k) {
        if (block[k] >= 0x80 && block[k] != 0xff && !trick_list_named()) {
            return false;
        }
    }
    for (std::size_t slot = 0; slot < 5; ++slot) {
        const std::uint8_t combo = block[0x30 + slot];
        if ((combo >= 36 && combo != 0xff) || ((combo == 0xff) != (block[0x2b + slot] == 0xff))) {
            return false;
        }
    }
    return true;
}

int tristate(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return -1;
    }
    return std::strcmp(value, "0") != 0 ? 1 : 0;
}

// Arcade's Settings (plans ArcadeMode.md, A4; arcade_settings.hpp): the rows as THPSource2.ini held them at the boot (OPENTONY_SETTINGS), changed in the in-level menu
// and written back when it closes. A level list's pick draws its RANDOM rows (arcade_pick) into g_arcade_next; the level loaded took g_arcade_loaded.
struct ArcadeSettingsState {
    arcade::Choice choice;
    arcade::Choice written;   // as the file has it
    arcade::Run loaded;
    arcade::Run next;
    int level = -1;           // the last level picked
    std::string ride_word;    // the choice's word for the loaded ride
    std::string path;
    thpsource2::Settings file;   // the boot's read of the file: Arcade's stats ([Arcade] Stats, VanillaStats, DeckPremium; the launcher's Edit Stats)
} g_arcade_settings;

void arcade_apply_sky(const arcade::Run& run);

// A step shows on the home at once (2026-12-11): the time and weather on the sky now; a new skater or style waits in `next` for the home's reload
// (arcade_settings_skater)
bool arcade_settings_skater();
bool skater_waits(const ArcadeSettingsState& a);

std::string arcade_setting(int row, int direction) {
    ArcadeSettingsState& a = g_arcade_settings;
    arcade::Choice& c = a.choice;
    const std::vector<arcade::Row> rows = arcade::rows(c);
    if (row == static_cast<int>(rows.size())) {
        return "APPLY";   // always the last row (the menu never changes shape); greyed unless a new skater or style waits: selecting it reloads the home (front_update_late.cpp)
    }
    if (row < 0 || row >= static_cast<int>(rows.size())) {
        return {};
    }
    const arcade::Row which = rows[static_cast<std::size_t>(row)];
    if (direction != 0 && !arcade::off(c, which)) {
        arcade::step(c, which, direction);
        static std::mt19937 random{std::random_device{}()};
        if (which == arcade::kSkater || which == arcade::kStyle || which == arcade::kRide || which == arcade::kPaint) {
            arcade::reroll(a.next, c, which, static_cast<std::uint32_t>(random()));   // (RIDE and PAINT wait for APPLY too: the home reloads)
        } else {
            arcade::reroll(a.loaded, c, which, static_cast<std::uint32_t>(random()));
            a.next.time_of_day = a.loaded.time_of_day;
            a.next.weather = a.loaded.weather;
            arcade_apply_sky(a.loaded);
        }
    }
    return arcade::text(c, which);
}

// The row is greyed (STYLE for a one-style skater; APPLY while nothing waits): the menu skips it
bool arcade_setting_off(int row) {
    const arcade::Choice& c = g_arcade_settings.choice;
    const std::vector<arcade::Row> rows = arcade::rows(c);
    if (row == static_cast<int>(rows.size())) {
        return !arcade_settings_skater();
    }
    return row >= 0 && row < static_cast<int>(rows.size()) && arcade::off(c, rows[static_cast<std::size_t>(row)]);
}

// The skater or style chosen differs from the one on screen: true, and the next trip (the home's reload) takes it
bool arcade_settings_skater() {
    const ArcadeSettingsState& a = g_arcade_settings;
    return a.next.ride != a.loaded.ride || a.next.paint != a.loaded.paint || skater_waits(a);
}

bool skater_waits(const ArcadeSettingsState& a) {
    return a.next.skater != a.loaded.skater || a.next.look != a.loaded.look || a.next.style_ref != a.loaded.style_ref || a.next.deck != a.loaded.deck || a.next.deck_ref != a.loaded.deck_ref;
}

// Back with a skater or style not applied: the one on screen chosen again
void arcade_settings_discard() {
    ArcadeSettingsState& a = g_arcade_settings;
    if (a.next.ride != a.loaded.ride || a.next.paint != a.loaded.paint) {
        if (a.next.ride != a.loaded.ride) {
            a.choice.ride = a.ride_word;
        }
        if (a.loaded.ride == runtime::ride::Ride::kKart) {
            a.choice.paint = a.loaded.paint;
        }
        arcade::mount(a.next, a.choice);
    }
    if (!skater_waits(a)) {
        return;   // (a Shuffle skater stays one)
    }
    a.choice.skater = a.loaded.skater;
    a.choice.look = a.loaded.look;
    a.choice.random_skater = false;
    if (!a.loaded.style_ref.empty() || arcade::style_worn(a.choice, a.loaded.skater) >= 0) {   // (a named style whose disc is gone stays named)
        a.choice.style_refs[arcade::row_of(a.loaded.skater)] = a.loaded.style_ref;
    }
    a.choice.random_style = a.written.random_style;
    if (a.choice.random_style) {   // the style on screen was drawn: the file's own choice stays
        a.choice.look = std::min(a.written.look, thpsource2::skater_style_count(a.loaded.skater) - 1);
        a.choice.style_refs = a.written.style_refs;
    }
    a.next.skater = a.loaded.skater;
    a.next.look = a.loaded.look;
    a.next.style_ref = a.loaded.style_ref;
    a.next.deck = a.loaded.deck;
    a.next.deck_ref = a.loaded.deck_ref;
    a.next.truck = a.loaded.truck;
}

void arcade_settings_close() {
    ArcadeSettingsState& a = g_arcade_settings;
    if (a.choice == a.written || a.path.empty()) {
        return;
    }
    thpsource2::IniFile ini = thpsource2::IniFile::load(a.path);   // read again: only Arcade's keys change, whatever else is in the file now
    arcade::to_ini(ini, a.choice);
    const bool saved = ini.save(a.path, true);
    if (saved) {
        a.written = a.choice;
    }
    std::printf("options: arcade: settings %s (skater %d%s, look %d, deck %d, trucks %d, time %d%s, weather %d%s)\n", saved ? "written" : "NOT written",
                a.choice.skater, a.choice.random_skater ? " random" : "", a.choice.look, a.next.deck, a.next.truck, a.choice.time_of_day,
                a.choice.random_time ? " random" : "", a.choice.weather, a.choice.random_weather ? " random" : "");
    std::fflush(stdout);
}

bool arcade_pick(int level) {
    ArcadeSettingsState& a = g_arcade_settings;
    static std::mt19937 random{std::random_device{}()};
    // the first pick plays who is on the home's screen, drawn at the boot; from then on another level than the last one played draws again
    const bool moved = a.level >= 0 && level != a.level;
    a.level = level;
    a.next = arcade::pick(a.choice, a.loaded, moved, static_cast<std::uint32_t>(random()));
    std::printf("options: arcade: pick: skater %d, look %d, deck %d, trucks %d, time %d, weather %d%s\n", a.next.skater, a.next.look, a.next.deck, a.next.truck,
                a.next.time_of_day, a.next.weather, a.next == a.loaded ? "" : " (load)");
    std::fflush(stdout);
    return !(a.next == a.loaded);
}

float clock_hour() {
    const std::time_t now = std::time(nullptr);
    const std::tm* local = std::localtime(&now);
    return local != nullptr ? static_cast<float>(local->tm_hour) + static_cast<float>(local->tm_min) / 60.0f : 12.0f;
}

// The sky from the Settings, the home's and a run's alike: an hour (Level default the level's own, Real Time the PC's clock: arcade_each_poll keeps it), the
// weather, and the Fast Cycle's passing hour (morning to night in two minutes, then round)
void arcade_apply_sky(const arcade::Run& run) {
    runtime::atmosphere::State& sky = runtime::atmosphere::state();
    sky.passing = run.time_of_day == arcade::kFastCycle;
    sky.day_seconds = arcade::kFastCycleSeconds;
    sky.hour_offset = 0.0f;
    runtime::atmosphere::set_hour(run.time_of_day == arcade::kRealTime ? clock_hour() : thpsource2::time_of_day_hour(run.time_of_day));
    runtime::atmosphere::set_weather(std::clamp(run.weather, 0, runtime::atmosphere::kWeatherCount - 1));
}

// At the boot (read_options): the file's rows, and the boot's values: OT_QUICK_START's skater and look when it names one, else a roll of the rows
void arcade_settings_boot(GameOptions& o) {
    ArcadeSettingsState& a = g_arcade_settings;
    const char* path = std::getenv("OPENTONY_SETTINGS");
    a.path = path != nullptr ? path : "";
    a.choice = a.path.empty() ? arcade::Choice{} : arcade::from_ini(thpsource2::IniFile::load(a.path));
    a.file = a.path.empty() ? thpsource2::Settings{} : thpsource2::read_settings(thpsource2::IniFile::load(a.path));
    for (std::size_t k = 0; k < a.choice.styles_here.size(); ++k) {
        a.choice.styles_here[k] = style_refs(static_cast<int>(k));
    }
    if (const char* drawn = std::getenv("OT_DECK"); drawn != nullptr && *drawn != '\0') {
        a.choice.drawn = drawn;
    }
    if (runtime::ride::state().chosen != runtime::ride::Ride::kSkater) {   // OT_RIDE, for tests
        a.choice.ride = runtime::ride::kRideNames[static_cast<std::size_t>(runtime::ride::state().chosen)];
        a.choice.paint = runtime::ride::state().paint;
    }
    a.written = a.choice;
    if (!a.path.empty()) {
        moves_choose(a.choice.moves, a.choice.moves_custom);
    }
    static std::mt19937 random{std::random_device{}()};
    a.loaded = arcade::roll(a.choice, static_cast<std::uint32_t>(random()));
    a.ride_word = a.choice.ride;
    choose_ride(a.loaded.ride, a.loaded.paint);
    if (o.quick_skater >= 0) {
        a.loaded.skater = o.quick_skater;
        if (o.quick_look < 0) {
            o.quick_look = std::min(a.loaded.look, thpsource2::skater_style_count(o.quick_skater) - 1);   // no OT_QUICK_LOOK: the file's
        }
        a.loaded.look = o.quick_look;
        arcade::equip(a.loaded, a.choice);
        if (a.choice.random_skater) {   // the launcher's Shuffle drew the skater: the deck drawn too
            a.loaded.deck = static_cast<int>(random() % static_cast<std::uint32_t>(thpsource2::skater_deck_count(o.quick_skater)));
        }
        if (const int styles = arcade::styles_of(a.choice, o.quick_skater); a.choice.random_style && styles > 0) {
            arcade::wear(a.loaded, a.choice, static_cast<int>(random() % static_cast<std::uint32_t>(styles)));
            o.quick_look = a.loaded.look;
        }
    } else {
        o.quick_skater = a.loaded.skater;
        o.quick_look = a.loaded.look;
    }
    a.next = a.loaded;
    runtime::host_options().arcade_setting = arcade_setting;
    runtime::host_options().arcade_setting_off = arcade_setting_off;
    runtime::host_options().arcade_settings_close = arcade_settings_close;
    runtime::host_options().arcade_pick = arcade_pick;
    runtime::host_options().arcade_settings_skater = arcade_settings_skater;
    runtime::host_options().arcade_settings_discard = arcade_settings_discard;
    runtime::host_options().arcade_career_state = career_state;   // CAREER (A11; standalone_challenge.cpp)
    runtime::host_options().arcade_career_buy = thps4_career_buy;   // its THPS4 page (THPS4career.md F6; standalone_thps4.cpp)
    runtime::host_options().arcade_progress_skaters = progress_skaters;     // PROGRESS (standalone_challenge.cpp)
    runtime::host_options().arcade_skater_lines = progress_skater_lines;
    runtime::host_options().arcade_notice = career_notice;
    runtime::host_options().arcade_run_note = career_run_note;
}

// Remember last used camera (docs/launcher/settings.md): with OT_REMEMBER_CAMERA=1 (single-screen launches with the launcher's box ticked), the camera the player
// chooses with the view button is written at once to the settings file (OPENTONY_SETTINGS, Config\THPSource2.ini) as [Game] LastCamera, its id (0..4,
// camera_choice.hpp); the launcher reads it for the next launch's OT_CAMERA. Unset: nothing is written and every level starts on OT_CAMERA's camera, the game's first without it
std::string g_camera_settings;

void camera_chosen(int camera) {
    thpsource2::IniFile ini = thpsource2::IniFile::load(g_camera_settings);   // read again: only this key changes, whatever else is in the file now
    ini.set_int("Game", "LastCamera", camera);
    if (!ini.save(g_camera_settings, true)) {
        std::printf("options: remember camera: could not write %s\n", g_camera_settings.c_str());
        std::fflush(stdout);
    }
}

void remember_camera_boot() {
    const char* path = std::getenv("OPENTONY_SETTINGS");
    if (!flag("OT_REMEMBER_CAMERA") || path == nullptr || *path == '\0') {
        return;
    }
    g_camera_settings = path;
    runtime::host_options().camera_chosen = camera_chosen;
    std::printf("options: remember camera: start on %d of %d, the player's choice written to %s [Game] LastCamera\n", runtime::host_options().default_camera,
                runtime::host_options().camera_views, g_camera_settings.c_str());
    std::fflush(stdout);
}

void read_options() {
    new_skaters_boot();
    g_options_read = true;
    GameOptions& o = g_options;
    if (const char* fog = std::getenv("OT_FOG_DISTANCE"); fog != nullptr && *fog != '\0') {
        if (std::strcmp(fog, "off") == 0) {
            o.fog_off = true;
            o.fog_scale = kFogOff;
        } else {
            const long percent = std::strtol(fog, nullptr, 10);
            if (percent >= 10 && percent <= 6400) {
                o.fog_scale = static_cast<float>(percent) / 100.0f;
            }
        }
    }
    if (const char* fov = std::getenv("OT_FOV")) {
        o.fov_fixed = std::strcmp(fov, "fixed") == 0;
    }
    if (const char* detail = std::getenv("OT_DETAIL_DISTANCE"); detail != nullptr && *detail != '\0') {
        if (std::strcmp(detail, "max") == 0) {
            o.detail_distance = kDetailMax;
        } else {
            const long percent = std::strtol(detail, nullptr, 10);
            if (percent > 100 && percent <= 10000) {
                o.detail_distance = static_cast<int>(percent);
            }
        }
    }
    runtime::host_options().detail_distance = o.detail_distance;
    // a fog distance of the player's: the sky goes behind the far plane when that is beyond the game's fixed sky depth (275 and up), so far buildings are not cut off by it
    runtime::host_options().sky_behind_yon = o.fog_scale > 0.0f;
    runtime::host_options().draw_hidden_areas = o.fog_scale > 0.0f;   // the areas a level's trigger boxes hide, drawn: with fog pushed out or off they appeared block by block (NYC)
    runtime::host_options().hide_traffic_sky_legs = o.fog_scale > 0.0f;   // a car's road where it leaves the level above it, not drawn: New York's trains flew back through the sky
    runtime::host_options().item_reach_scale = o.fog_scale;   // cash, letters and goal items shown out to the pushed far plane, not popping in at the level's own fog distance (School II)
    runtime::host_options().retail_fixes = flag("OT_RETAIL_FIXES");   // the retail game's own mistakes corrected (host_options.hpp); the launcher always sets it
    prompts_install();   // OT_BUTTON_ICONS (standalone_prompts.hpp)
    runtime::host_options().park_unlimited = flag("OT_PARK_UNLIMITED");   // the park editor without its piece limit (host_options.hpp); the launcher always sets it
    // the polygon arena those options fill: OT_POLY_BUFFER=N (1 retail .. 16), or 4 times retail's when one of them is on (runtime/host_options.hpp); read here, once per run.
    // The retail fixes take the enlarged arena too: at retail's size several writers test only that the cursor is not past the end and then write up to 0xc0 bytes (past the
    // block, into the game's heap), and a full arena stops the program; the enlarged one is padded and drops a polygon that does not fit (RenderKit::model_allocate_polygon)
    runtime::host_options().poly_buffer_scale = runtime::poly_buffer_scale_for(
        std::getenv("OT_POLY_BUFFER"), o.detail_distance != 100 || o.fog_scale > 0.0f || runtime::host_options().retail_fixes ||
        runtime::host_options().park_unlimited);
    // OT_ATMOSPHERE=hour=19.5,weather=clear (docs/LAUNCHER.md, "Atmosphere"): a time of day over the level, host-side; the launcher sets it only for a quick start
    if (const char* atmosphere = std::getenv("OT_ATMOSPHERE"); atmosphere != nullptr && *atmosphere != '\0') {
        if (runtime::atmosphere::parse(atmosphere, runtime::atmosphere::state())) {
            std::printf("options: atmosphere %s (hour %.2f)\n", atmosphere, static_cast<double>(runtime::atmosphere::state().hour));
            std::fflush(stdout);
        } else {
            std::fprintf(stderr, "options: OT_ATMOSPHERE=%s names nothing it understands: off\n", atmosphere);
        }
    }
    o.psx_textures = flag("OT_PSX_TEXTURES");
    o.psx_colour = flag("OT_PSX_COLOR");
    runtime::host_options().extended_font_characters = sizeof(void*) == 8 && flag("OT_EXTENDED_FONT_CHARACTERS");
    o.autokick = tristate("OT_AUTOKICK");
    if (const char* v = std::getenv("OT_AUTOKICK"); v != nullptr && std::strcmp(v, "2") == 0) {
        o.autokick = 2;   // on until a brake brings the skater to a stop, then off until an ollie or a trick
    }
    o.vibration = tristate("OT_VIBRATION");
    o.trick_tips = tristate("OT_TRICK_TIPS");
    if (const char* unlock = std::getenv("OT_UNLOCK")) {
        const std::string list = std::string(",") + unlock + ",";
        o.unlock_levels = list.find(",levels,") != std::string::npos || list.find(",all,") != std::string::npos;
        o.unlock_skaters = list.find(",skaters,") != std::string::npos || list.find(",all,") != std::string::npos;
        o.unlock_cheats = list.find(",cheats,") != std::string::npos || list.find(",all,") != std::string::npos;
        o.unlock_movies = list.find(",movies,") != std::string::npos || list.find(",all,") != std::string::npos;
        o.unlock_decks = list.find(",decks,") != std::string::npos || list.find(",all,") != std::string::npos;
    }
    if (const char* quick = std::getenv("OT_QUICK_START"); quick != nullptr && *quick != '\0') {
        int level = -1, skater = -1;
        const int fields = std::sscanf(quick, "%d,%d", &level, &skater);
        if (fields >= 1 && level >= 0 && level <= 12) {
            o.quick_level = level;
            o.quick_skater = fields == 2 ? new_skater_or_tony(skater) : -1;
            // a quick start opens every level and skater (and so every style) itself: the launcher has no switches for them. Safe for the career because a quick
            // start never writes the save file (host_options.hpp quick_play; standalone_userdata.hpp user_file_locked)
            o.unlock_levels = true;
            o.unlock_skaters = true;
        }
    }
    // Arcade Mode (OT_ARCADE=1, plans ArcadeMode.md): a quick start into New York's free skate (or OT_QUICK_START's level and skater) whose home is the Arcade menu over the
    // level; it implies what a quick start does (every level and skater open, the save lock) and max stats. Off: nothing changes
    // (always New York; OT_QUICK_START's skater is kept. A Split Screen launched with OT_ARCADE in the environment stays a Split Screen)
    const char* split = std::getenv("OT_SPLIT_SCREEN");
    if (flag("OT_ARCADE") && (split == nullptr || *split == '\0')) {
        if (o.quick_level < 0) {
            o.quick_skater = -1;
        }
        o.quick_level = 3;
        o.unlock_levels = true;
        o.unlock_skaters = true;
        runtime::host_options().arcade = true;
        runtime::host_options().arcade_menu = true;
        runtime::host_options().arcade_home = true;
        runtime::host_options().arcade_hold_music = true;
        runtime::host_options().thps1_levels = !arena::kFlat;   // THPS1's page of the level lists (plans thps1.md T3): the set swap needs the 64-bit arena
        for (const int set : {2, 3}) {   // THPS3's and THPS4's pages (plans THPS3+4.md L5b): open with the disc imported
            if (level_set_imported(set)) {
                runtime::host_options().imported_sets |= 1u << set;
            }
        }
        const int thps3 = (runtime::host_options().imported_sets & (1u << 2)) != 0 ? career_import_start() : 0;
        runtime::host_options().career_thps3 = thps3 >= 1;            // SPEED RUN's THPS3 page: its goals
        runtime::host_options().career_thps3_contests = thps3 >= 2;   // CAREER's: its contests' judges too (ClassicCareer.md C3)
        runtime::host_options().career_thps4 = (runtime::host_options().imported_sets & (1u << 3)) != 0 && !level_set_thps4_goals().empty();   // THPS4career.md F2
        if (!runtime::atmosphere::state().on) {
            // the launcher's fixed weather settings (settings.cpp launch_environment), for a weather Arcade's Settings choose
            (void)runtime::atmosphere::parse("hour=own,intensity=0.4,wind=0.0,wet=0.6,cover=0.6", runtime::atmosphere::state());   // the home's clock hour needs the atmosphere on (standalone_video.cpp does too)
        }
    }
    runtime::host_options().quick_play = o.quick_level >= 0;
    if (o.quick_level >= 0) {
        (void)split_options();   // OT_SPLIT_SCREEN: the launcher's Split Screen, a two-player quick play (standalone_split.cpp); sets host_options() itself
    }
    o.max_stats = flag("OT_MAX_STATS") || runtime::host_options().arcade;
    if (const char* tricks = std::getenv("OT_QUICK_TRICKS"); tricks != nullptr && o.quick_level >= 0) {
        o.has_quick_tricks = parse_trick_block(tricks, o.quick_tricks);
    }
    if (const char* initials = std::getenv("OT_INITIALS"); initials != nullptr && std::strlen(initials) == 3) {
        bool valid = true;
        for (int k = 0; k < 3; ++k) {
            valid = valid && ((initials[k] >= 'A' && initials[k] <= 'Z') || initials[k] == ' ');
        }
        if (valid) {
            std::memcpy(o.initials, initials, 3);
            o.has_initials = true;
        }
    }
    if (const char* camera = std::getenv("OT_CAMERA")) {
        o.camera = static_cast<int>((std::clamp)(std::strtol(camera, nullptr, 10), 1L, 5L));   // 1 the first camera .. 5 (2 the game's far one)
    }
    const auto level = [](const char* name) {
        const char* text = std::getenv(name);
        return text != nullptr && *text != '\0' ? static_cast<int>((std::clamp)(std::strtol(text, nullptr, 10), 0L, 10L)) : -1;
    };
    o.music_level = level("OT_MUSIC_LEVEL");
    o.sfx_level = level("OT_SFX_LEVEL");
    runtime::host_options().unlock_movies = o.unlock_movies;
    runtime::host_options().disable_controls = flag("OT_DISABLE_CONTROLS_MENU");
    runtime::host_options().disable_multiplayer = flag("OT_DISABLE_MULTIPLAYER_MENU");
    runtime::host_options().disable_display = flag("OT_DISABLE_DISPLAY_MENU");
    runtime::host_options().camera_views = flag("OT_CAMERA_VIEWS") ? 5 : 2;
    // the first level's camera: one the views do not have (High, Low or Wide with the game's two) is the game's first (camera_choice.hpp start)
    runtime::host_options().default_camera = runtime::camera_choice::start(o.camera - 1, runtime::host_options().camera_views);
    remember_camera_boot();
    runtime::host_options().retail_two_player_levels = flag("OT_RETAIL_2P_LEVELS");   // retail's cut-down two-player levels (host_options.hpp); not in the launcher
    runtime::host_options().hide_hud = flag("OT_HIDE_HUD");
    runtime::host_options().grind_meter = flag("OT_GRIND_METER");
    runtime::host_options().sky_class_check = flag("OT_SKY_CLASS");
    runtime::host_options().gap_gates = flag("OT_GAP_GATES");   // the gap gates (gap_gates.hpp): not in the launcher, to look at a level's gaps
    // E2, distance haze (enhancedgraphics.md): OT_HAZE = 1..100 percent of its tuned strength; unset, empty or 0: off
    if (const char* haze = std::getenv("OT_HAZE"); haze != nullptr && *haze != '\0') {
        const int strength = std::atoi(haze);
        runtime::host_options().haze = strength < 0 ? 0 : strength > 100 ? 100 : strength;
    }
    // E7, ambient effects: OT_AMBIENT_FX = 1..100 percent of the most motes; unset, empty or 0: off
    if (const char* ambient = std::getenv("OT_AMBIENT_FX"); ambient != nullptr && *ambient != '\0') {
        const int amount = std::atoi(ambient);
        runtime::host_options().ambient = amount < 0 ? 0 : amount > 100 ? 100 : amount;
    }
    if (const char* lights = std::getenv("OT_NIGHT_LIGHTS"); lights != nullptr && std::strcmp(lights, "0") == 0) {
        runtime::host_options().night_lights = false;
    }
    // E3, E4, E5: film grain, vignette, glow and sun shafts are drawn by the video; the runtime only sends the look while one is on
    for (const char* name : {"OT_FILM_GRAIN", "OT_VIGNETTE", "OT_GLOW", "OT_SUN_SHAFTS"}) {
        if (const char* text = std::getenv(name); text != nullptr && std::atoi(text) > 0) {
            runtime::host_options().lens = true;
        }
    }
    // single HUD elements left out (the launcher's Display > HUD toggles): OT_HUD_HIDE is a comma list of score, clock, switch, tricks and manual. Unset: all drawn
    if (const char* hide = std::getenv("OT_HUD_HIDE")) {
        using Opts = runtime::HostOptions;
        static constexpr std::pair<const char*, std::uint32_t> kParts[] = {
            {"score", Opts::kHudScore}, {"clock", Opts::kHudClock}, {"switch", Opts::kHudSwitch}, {"tricks", Opts::kHudTricks}, {"manual", Opts::kHudManual}};
        std::uint32_t hidden = 0;
        const std::string list = hide;
        for (std::size_t at = 0; at <= list.size();) {
            const std::size_t comma = (std::min)(list.find(',', at), list.size());
            const std::string name = list.substr(at, comma - at);
            for (const auto& [word, part] : kParts) {
                if (name == word) {
                    hidden |= part;
                }
            }
            at = comma + 1;
        }
        runtime::host_options().hud_hidden = hidden;
    }
    // the in-level HUD's layout (host_options.hpp): OT_HUD_ANCHOR 1 puts the elements by the left and right edges of a wide picture, OT_HUD_SCALE is its size in percent
    // (the launcher works out its Auto), OT_HUD_MARGIN the part of the picture in percent kept clear at the edges. Unset: the game's layout.
    {
        const auto percent = [](const char* name, double low, double high, double normal) {
            const char* text = std::getenv(name);
            return text != nullptr && *text != '\0' ? (std::clamp)(std::strtod(text, nullptr), low, high) : normal;
        };
        runtime::host_options().hud_anchor = flag("OT_HUD_ANCHOR");
        runtime::host_options().hud_scale = static_cast<float>(percent("OT_HUD_SCALE", 25.0, 200.0, 100.0) / 100.0);
        runtime::host_options().hud_margin = static_cast<float>(percent("OT_HUD_MARGIN", 0.0, 10.0, 0.0) / 100.0);
    }
    if (const char* rate = std::getenv("OT_FRAME_RATE"); rate != nullptr && *rate != '\0') {
        char* end = nullptr;
        const long value = std::strtol(rate, &end, 10);
        if (end != rate && *end == '\0' && runtime::framepacing::supported_frame_rate(static_cast<int>(value))) {
            o.frame_rate = static_cast<int>(value);
        } else {
            std::printf("options: frame rate '%s' is not supported (30, 60, 120, 144, 165 or 240); staying at 30\n", rate);
            std::fflush(stdout);
        }
    }
    {
        runtime::framepacing::Pacing pacing = runtime::framepacing::pacing_for(o.frame_rate);
        if (o.frame_rate == 60 && flag("OT_SUB_TICK")) {
            pacing.sub_tick = true;   // F2A: OT_SUB_TICK=1 puts 60 on the sub-tick clock too (a measurement switch: it must give what 60 gives on whole ticks)
        }
        if (pacing.carry_fraction && std::getenv("OT_CARRY") != nullptr && std::strcmp(std::getenv("OT_CARRY"), "0") == 0) {
            pacing.carry_fraction = false;   // F2B: OT_CARRY=0 switches the carried fractions off (a measurement switch)
        }
        runtime::framepacing::set_pacing(pacing);
    }
    read_freelook_options();
    read_ride_options();
    if (const char* mode = std::getenv("OT_QUICK_MODE")) {
        o.quick_mode = std::strcmp(mode, "single") == 0        ? QuickMode::Single
                       : std::strcmp(mode, "speedrun") == 0    ? QuickMode::SpeedRun
                       : std::strcmp(mode, "competition") == 0 ? QuickMode::Competition
                       : std::strcmp(mode, "gaps") == 0        ? QuickMode::GapAttack
                       : std::strcmp(mode, "career") == 0 && thps4_career_switch() && level_set_from_environment() == 3 /* THPS4 */
                           ? QuickMode::Career   // THPS4's own career (standalone_thps4.cpp), the quick start's only one
                                                               : QuickMode::FreeSkate;
    }
    // a speed run is a level with goals of its own (standalone_challenge.cpp speed_run_level): another level has none to finish, so it is a single session
    if (o.quick_mode == QuickMode::SpeedRun && !speed_run_level(o.quick_level)) {
        std::printf("options: quick start: level %d has no goals for a speed run; a single session instead\n", o.quick_level);
        std::fflush(stdout);
        o.quick_mode = QuickMode::Single;
    }
    if (runtime::host_options().arcade) {
        o.quick_mode = QuickMode::FreeSkate;   // the boot backdrop is a free skate; the Arcade menu picks the mode of each run (A3)
    }
    runtime::host_options().speed_run = o.quick_level >= 0 && o.quick_mode == QuickMode::SpeedRun;
    // the end-of-run menu's Level Select (host_options.hpp quick_levels): every level of the game (not a custom park); a speed run only the levels with goals, where a
    // speed run stays one. The Split Screen keeps the line greyed (its players and rules are chosen for its level in the launcher)
    if (o.quick_level >= 0 && !split_options().active) {
        for (int level = 0; level <= 12; ++level) {
            if (o.quick_mode != QuickMode::SpeedRun || speed_run_level(level)) {
                runtime::host_options().quick_levels |= 1u << level;
            }
        }
    }
    // a Quick Start that is not a competition plays a level's opening shot without the heat title (host_options.hpp plain_intro); a Split Screen has two players, where the shot never plays
    runtime::host_options().plain_intro = o.quick_level >= 0 && (o.quick_mode == QuickMode::Single || o.quick_mode == QuickMode::GapAttack || o.quick_mode == QuickMode::FreeSkate);
    // a Quick Start that is not a competition: no crowd cheers, roars, groans or boos (host_options.hpp quiet_crowd); the Split Screen and Career keep them
    runtime::host_options().quiet_crowd = o.quick_level >= 0 && o.quick_mode != QuickMode::Competition && !split_options().active;
    o.quick_wait = o.quick_level >= 0 && (o.quick_mode == QuickMode::Single || o.quick_mode == QuickMode::GapAttack || o.quick_mode == QuickMode::Competition) && flag("OT_QUICK_WAIT");
    runtime::host_options().quick_wait_play = o.quick_wait;
    if (const char* look = std::getenv("OT_QUICK_LOOK"); look != nullptr && (look[0] >= '0' && look[0] <= '3' && look[1] == '\0')) {
        o.quick_look = *look - '0';
    }
    if (o.fog_scale > 0.0f || o.psx_textures || o.psx_colour || o.autokick >= 0 || o.vibration >= 0 || o.unlock_levels || o.unlock_skaters || o.unlock_cheats ||
        o.unlock_decks || o.quick_level >= 0 || o.frame_rate != 30 || o.has_initials) {
        std::printf("options: frame rate %d, fog %s, textures %s, colour %s, autokick %s, vibration %s, unlock%s%s%s%s%s, quick start %d (skater %d), initials '%s'\n", o.frame_rate,
                    o.fog_off ? "off" : o.fog_scale > 0.0f ? std::to_string(static_cast<int>(o.fog_scale * 100.0f + 0.5f)).c_str() : "the game's",
                    o.psx_textures ? "PSX" : "PC", o.psx_colour ? "PSX" : "PC", o.autokick < 0 ? "the game's" : o.autokick == 2 ? "on until stopped" : o.autokick != 0 ? "on" : "off",
                    o.vibration < 0 ? "the game's" : o.vibration != 0 ? "on" : "off", o.unlock_levels ? " levels" : "", o.unlock_skaters ? " skaters" : "",
                    o.unlock_cheats ? " cheats" : "", o.unlock_decks ? " decks" : "",
                    !o.unlock_levels && !o.unlock_skaters && !o.unlock_cheats && !o.unlock_decks ? " nothing" : "", o.quick_level, o.quick_skater,
                    o.has_initials ? o.initials : "the game's");
        std::fflush(stdout);
    }
    if (runtime::host_options().arcade || o.quick_level >= 0) {   // not Classic Mode; the launcher sends OT_MOVES with Arcade and the Split Screen only
        moves_install();   // before Arcade's settings, whose file has the choice too
    }
    if (runtime::host_options().arcade) {
        arcade_settings_boot(o);
    }
    if (runtime::host_options().arcade || (o.quick_level >= 0 && split_options().active)) {
        runtime::host_options().board_picture = deck_board_picture;   // Arcade and the Split Screen only (standalone_deck.cpp)
        runtime::host_options().style_model = style_model;            // the same (standalone_style.cpp)
    }
    if (runtime::host_options().arcade || o.quick_level >= 0) {   // not Classic Mode (standalone_pictures.cpp)
        runtime::host_options().loading_picture = loading_picture;
        runtime::host_options().level_items = level_items;
    }
}

// A screen wider than 4:3. The game has a branch for one (PixelAspectY = width x 3 / (height x 4)), written for displays whose pixels are not square and never reached
// by a mode retail lists: it magnifies the view by that ratio squared across and once down. With square pixels the view should keep its height and gain at the
// sides. The projection (M3D_BeginRenderView, 0x0045e8e0) is x = (w / 2) Ay^2 X / (t Z) and y = (w / 2) Ay Ax Y / (t Z), t the view's half-angle tangent; at
// 640 x 480 both aspects are 1 and both scales 320 / t. A screen r = w / 640 times wider keeps those scales with Ax = Ay = 1 / sqrt(r). The view's planes are built
// from the same two words, so what is culled follows.
void write_wide_aspect() {
    const Display& d = g_display;
    if (d.width <= 640 || d.height != 480) {
        return;
    }
    // OT_FOV=fixed leaves the game's 4:3 words (1.0): the same horizontal angle at every width, the extra width magnifies the view and crops it above and below
    const std::uint32_t aspect = game_options().fov_fixed ? 0x1000u : static_cast<std::uint32_t>(std::lround(4096.0 * std::sqrt(640.0 / static_cast<double>(d.width))));
    if (retail<std::uint32_t>(kPixelAspectX) != aspect || retail<std::uint32_t>(kPixelAspectY) != aspect) {
        retail<std::uint32_t>(kPixelAspectX) = aspect;
        retail<std::uint32_t>(kPixelAspectY) = aspect;
    }
}

// The unlocks, put back at every poll (a loaded save, a new career and the cheat menu rewrite them): the game's own "all levels" switch; the hidden characters as
// Career::unlock_character opens them (available, the two "locked" bits of the row cleared); every cheat listed as earned (it is still off until the player switches
// it on in Options > Cheats); every deck of the Skate Shop owned by every character (the texture census: an unowned deck shows a placeholder, its picture never loads).
void write_unlocks(const GameOptions& o) {
    if (o.unlock_levels && retail<std::uint32_t>(kAllLevelsOpen) == 0) {
        retail<std::uint32_t>(kAllLevelsOpen) = 1;
    }
    if (o.unlock_skaters) {
        for (std::uint32_t row = 0; row < 20; ++row) {
            const std::uint32_t at = kSkaterRows + row * kSkaterRowStride;
            const std::uint32_t flags = retail<std::uint32_t>(at + kSkaterRowFlags);
            if ((flags & 0x3c0u) != 0 && (retail<std::uint32_t>(at + kSkaterRowUnlocked) == 0 || (flags & 0x18u) != 0)) {
                retail<std::uint32_t>(at + kSkaterRowUnlocked) = 1;
                retail<std::uint32_t>(at + kSkaterRowFlags) = flags & 0xffffffe7u;
            }
        }
    }
    if (o.unlock_cheats) {
        for (std::uint32_t cheat = 0; cheat < kCheatCount; ++cheat) {
            if (retail<std::uint8_t>(kCheats + 4 * cheat) == 0) {
                retail<std::uint8_t>(kCheats + 4 * cheat) = 1;
            }
        }
    }
    if (o.unlock_decks) {
        for (std::uint32_t character = 0; character < kCareerRecordCount; ++character) {
            const std::uint32_t at = kCareerRecords + character * kCareerRecordStride + kRecDecksOwned;
            if ((retail<std::uint32_t>(at) & kAllDecks) != kAllDecks) {
                retail<std::uint32_t>(at) |= kAllDecks;
            }
        }
    }
}

// The launcher's score initials, put back at every poll: the game remembers the last entry in two places (the save image's copy, which the score tables take their
// letters from, and the live string a save is made from), and the entry screen's accept copies the row's letters into both. Writing here makes the launcher's letters win
// again at the next poll, so each entry starts from them; an accepted entry replaces them (initials_entered, 2026-12-13: the last used letters are the default). The live copy is a C string: its terminator stays.
void write_initials(const GameOptions& o) {
    if (!o.has_initials) {
        return;
    }
    for (std::uint32_t k = 0; k < 3; ++k) {
        const std::uint8_t letter = static_cast<std::uint8_t>(o.initials[k]);
        if (retail<std::uint8_t>(kInitialsImage + k) != letter) {
            retail<std::uint8_t>(kInitialsImage + k) = letter;
        }
        if (retail<std::uint8_t>(kInitialsLive + k) != letter) {
            retail<std::uint8_t>(kInitialsLive + k) = letter;
        }
    }
    if (retail<std::uint8_t>(kInitialsLive + 3) != 0) {
        retail<std::uint8_t>(kInitialsLive + 3) = 0;
    }
}

}  // namespace

void initials_entered(const std::string& letters) {
    if (letters.size() != 3) {
        return;
    }
    for (char letter : letters) {
        if (!((letter >= 'A' && letter <= 'Z') || letter == ' ')) {
            return;
        }
    }
    if (!g_options_read) {
        read_options();
    }
    std::memcpy(g_options.initials, letters.data(), 3);
    g_options.has_initials = true;
    const char* path = std::getenv("OPENTONY_SETTINGS");
    if (path == nullptr || *path == '\0') {
        return;
    }
    thpsource2::IniFile ini = thpsource2::IniFile::load(path);   // read again: only this key changes
    ini.set("Game", "Initials", "\"" + letters + "\"");          // quoted as the launcher writes it (a trailing space survives)
    if (!ini.save(path, true)) {
        std::printf("options: initials: could not write %s\n", path);
        std::fflush(stdout);
    }
}

namespace {

// the quick start's steps, each once and in this order
struct QuickStart {
    bool key_armed = true;      // the main menu's confirm key
    bool answer_armed = true;   // the main menu's answer
    int level_select = 0;       // 0 waiting for the pre-load, 1 the screen, 2 the unload, 3 done
    bool summary_armed = true;  // the rules screen's PLAY
    bool summary_active = false;
    std::uint32_t summary_ticks = 0;
    bool finished() const { return level_select == 3 && !summary_armed && !summary_active; }
} g_quick;

// Every skater's ten stats at the maximum, 10. The game reads a stat from the skater's career record (SkaterKit::profile_value: the record's signed byte x 10, one
// player), where the row's base stats are only what a career starts from and what a point costs; writing the rows changed nothing.
void write_max_stats() {
    for (std::uint32_t character = 0; character < 20; ++character) {
        for (std::uint32_t stat = 0; stat < 10; ++stat) {
            retail<std::uint8_t>(kCareerRecords + character * kCareerRecordStride + kRecordStatsOffset + stat) = 10;
        }
    }
}

// The launcher's trick set (OT_QUICK_TRICKS): the binding block of every skater's career record (+0xcc: 30 ordinary combinations used of 43, then five special tricks
// and their five special combinations; re/evidence/functions/trick-database-runtime.md), and the alternate block Tony Hawk's third style reads. The level's object set-up
// builds the player's trick table from it (CreateObjKit::trick_table_build), after the level select; nothing is saved in a quick start.
void write_quick_tricks(std::uint8_t (&block)[0x35]) {
    usable_tricks(block);
    for (std::uint32_t character = 0; character < kCareerRecordCount; ++character) {
        for (std::uint32_t k = 0; k < sizeof block; ++k) {
            retail<std::uint8_t>(kCareerRecords + character * kCareerRecordStride + kRecordBindings + k) = block[k];
        }
    }
    for (std::uint32_t k = 0; k < sizeof block; ++k) {
        retail<std::uint8_t>(kAlternateBindings + k) = block[k];
    }
}

// Once the level runs (a few seconds after the quick start's last step): how many of the set's tricks player one's trick table holds, each a combination's buttons
// and the trick's script (the entries TrickTable_BuildForPlayer writes: count, buttons, source, descriptor). A line in run.txt: the set reached the game, or not.
void report_quick_tricks(const std::uint8_t (&block)[0x35]) {
    const std::uint32_t image_at = retail<std::uint32_t>(kTricksImage);
    const std::uint32_t table_at = retail<std::uint32_t>(kTrickTableOne);
    if (image_at == 0 || table_at == 0) {
        std::printf("options: quick start: the trick set: no trick table to check\n");
        std::fflush(stdout);
        return;
    }
    try {
        std::vector<std::uint8_t> image(tricks_image_size());
        std::memcpy(image.data(), arena::host<const std::uint8_t>(image_at), image.size());
        const runtime::TrickDatabase db = runtime::TrickDatabase::build(image);
        std::vector<std::uint16_t> table(0x200);
        std::memcpy(table.data(), arena::host<const std::uint16_t>(table_at), table.size() * 2);
        const auto holds = [&](const runtime::ComboWords& combo, std::uint16_t source) {
            for (std::size_t at = 0; at < table.size() && table[at] != 0; at += table[at] + 3u) {
                const std::size_t count = table[at];
                if (count == combo[0] && at + count + 1 < table.size() && std::equal(combo.begin() + 1, combo.begin() + 1 + count, table.begin() + at + 1) &&
                    table[at + count + 1] == source) {
                    return true;
                }
            }
            return false;
        };
        int expected = 0;
        int found = 0;
        for (std::size_t k = 0; k < runtime::builtin_combos().size(); ++k) {
            if (block[k] < db.count()) {
                ++expected;
                found += holds(runtime::builtin_combos()[k], db.record(block[k]).source) ? 1 : 0;
            }
        }
        for (std::size_t slot = 0; slot < 5; ++slot) {
            const std::uint8_t record = block[0x2b + slot];
            const std::uint8_t combo = block[0x30 + slot];
            if (record < db.count() && combo < runtime::special_combos().size()) {
                ++expected;
                found += holds(runtime::special_combos()[combo], db.record(record).source) ? 1 : 0;
            }
        }
        std::printf("options: quick start: the trick set: %d of its %d tricks in player one's trick table\n", found, expected);
    } catch (const std::exception& e) {
        std::printf("options: quick start: the trick set: the trick table cannot be checked (%s)\n", e.what());
    }
    std::fflush(stdout);
}

// The skater's look, A (costume 0) or B (costume 1): the player's slot and the character's remembered costume (SkaterManager::select_costume), for the character the
// slot holds. A look the row has no model for is left alone.
void write_look(int look) {
    const std::uint32_t character = retail<std::uint32_t>(kSkaterSlot);
    if (character >= 20 || look < 0 || look > 3) {
        return;
    }
    const std::uint32_t row = kSkaterRows + character * kSkaterRowStride;
    const std::uint32_t flags = retail<std::uint32_t>(row + kSkaterRowFlags);
    if (retail<std::uint32_t>(row + static_cast<std::uint32_t>(look) * 8) == 0 || (look == 2 && (flags & 0x08u) != 0) || (look == 3 && (flags & 0x10u) != 0)) {
        return;   // no such style, or one still locked (Tony's C opens with "All skaters available")
    }
    retail<std::uint32_t>(kSkaterSlot + kSlotCostume) = static_cast<std::uint32_t>(look);
    retail<std::uint32_t>(kSkaterManager + kRememberedCostume + 4 * character) = static_cast<std::uint32_t>(look);
}

// A random level track to start the music on, not always the first. The game's next-track step moves on from the group and track it holds, so the one before the
// pick is written; with no level track on the disc (or the level-picked music) nothing changes.
void shuffle_first_song() {
    std::uint32_t usable[32];
    std::uint32_t count = 0;
    for (std::uint32_t index = 0x10; index < 32; ++index) {
        if (retail<std::int32_t>(kTrackLengths + 4 * index) != -1) {
            usable[count++] = index;
        }
    }
    if (count < 2) {
        return;
    }
    const std::uint32_t pick = usable[std::random_device{}() % count];
    const std::uint32_t before = pick - 1;
    retail<std::uint32_t>(kXaGroup) = before / 8;
    retail<std::uint32_t>(kXaTrack) = before % 8;
    std::printf("options: quick start: music starts on track %u\n", pick - 0x0f);
    std::fflush(stdout);
}

// A Goals Speed Run waits on its goals screen (the level's checklist, with Play and Back) so the player can read the goals, and a single session or competition from the
// launcher (OT_QUICK_WAIT) on its rules screen, which then has PLAY alone (GoalScreens::loading_start); every other quick start presses Play itself, and so does a speed
// run under OT_SPEED_RUN_TEST (a headless check has no one to press it)
// Arcade (2026-12-23, the person's ask): every run picked from a level list waits, on whatever screen its mode has; its home (the boot, QUIT, Settings' reload) never does.
// OT_ARCADE_TEST_PLAY=1: only a speed run and a career on a goals screen wait, as before that day, for scripts whose steps are timed so
bool player_starts_run() {
    static const bool test = std::getenv("OT_SPEED_RUN_TEST") != nullptr || std::getenv("OT_CAREER_TEST") != nullptr;
    if (runtime::host_options().arcade) {
        static const bool pressed = flag("OT_ARCADE_TEST_PLAY");
        const bool goals = !thps4_active() && (game_options().quick_mode == QuickMode::SpeedRun || game_options().quick_mode == QuickMode::Career);
        return !runtime::host_options().arcade_home && !test && (goals || !pressed);
    }
    // (THPS4's own career from a probe, OT_THPS4_CAREER: its goals are met in the level, nothing to read before it)
    if (thps4_active()) {
        return false;
    }
    return ((game_options().quick_mode == QuickMode::SpeedRun || game_options().quick_mode == QuickMode::Career) && !test) || game_options().quick_wait;
}

// Enter for the first five tests of the key since the rules screen came up, then up (standalone_scenario.cpp's summary_tick)
void summary_tick() {
    if (g_quick.summary_active && g_quick.summary_ticks < 20) {
        retail<std::uint8_t>(kKeyboardState + kSummaryScanCode) = g_quick.summary_ticks < 5 ? 0x80 : 0;
        if (++g_quick.summary_ticks == 20) {
            g_quick.summary_active = false;
        }
    }
}

void push_presentation() {
    runtime::drawkit::Presentation presentation;
    presentation.psx_colour = game_options().psx_colour;   // (reads the options, which set the HUD's layout too)
    if (g_display.width > g_display.hud_width) {
        presentation.screen_width = g_display.width;
        presentation.hud_width = g_display.hud_width;
    } else if (g_display.width != 640 || runtime::host_options().hud_layout()) {
        // (a 4:3 picture takes part when the HUD's own layout is asked for: its size and margin apply there too)
        presentation.screen_width = g_display.width;
        presentation.hud_width = g_display.width;
    }
    runtime::drawkit::set_presentation(presentation);
}

}  // namespace

const Display& display() { return g_display; }

std::int32_t movie_volume_offset_mb() {
    const std::uint32_t level = retail<std::uint32_t>(kMusicLevel);
    if (level >= kLevelMax) {
        return 0;
    }
    if (level == 0) {
        return OT_HAL_VOLUME_SILENT;
    }
    return (std::max)(static_cast<std::int32_t>(OT_HAL_VOLUME_SILENT), static_cast<std::int32_t>(std::lround(2000.0 * std::log10(static_cast<double>(level) / kLevelMax))));
}

const GameOptions& game_options() {
    if (!g_options_read) {
        read_options();
    }
    return g_options;
}

void options_after_load() {
    const GameOptions& o = game_options();
    if (const int set = level_set_from_environment(); set != 0) {
        (void)level_set_apply(set);   // before the front end reads the level table and Audio_Init the banks
    }
    runtime::host_options().dreamcast_levels = dreamcast_files::levels();
    if (runtime::host_options().dreamcast_levels != 0) {
        std::printf("options: THPS1's levels from its Dreamcast disc (%03x)\n", runtime::host_options().dreamcast_levels);
        std::fflush(stdout);
    }
    if (o.fog_scale > 0.0f) {
        retail<float>(kVideoFogYonScale) = o.fog_scale;
    }
    if (o.psx_textures) {
        retail<std::uint8_t>(kConfiguredTextureRoot) = 0;
    }
    options_after_options_reset();
    push_presentation();
}

// The launcher's music and sound effect levels (0..10, as Options > Sound shows them; the game keeps 0..12) and trick tips are what the game starts with, every launch:
// whatever the game's sliders and Display Options were left at, in a save or not, is replaced. Retail's Options_Init (the start of main, a new game) and a loaded save
// set them themselves, so this runs after both (the call seam). The menus still change them within a run.
// The save image's copies are set too: after a loaded save they held the save's levels, so the pause menu showed those (a music level of 0 with the launcher's music
// playing, TRACK "--") and set the music mixer from them as it closed, which silenced the music (a mixer of 0 is the level's ambience at the effects volume). A quick
// start loads no save, so its copies were already the launcher's
// The sound levels as the launcher's settings file has them (0..12, the game's words): the launcher's levels at the boot, then each one a menu set and
// options_each_poll wrote back (sound_levels_sync); -1 none (no OT_MUSIC_LEVEL / OT_SFX_LEVEL: every gate, nothing written)
std::int32_t g_music_written = -1;
std::int32_t g_sfx_written = -1;

void options_after_options_reset() {
    const GameOptions& o = game_options();
    if (o.trick_tips >= 0) {
        // the live word is the one Options > Display Options shows and sets; the tips themselves (TrickTips_Show, WorldKit::tips_show) read the save image's copy,
        // which Career_SerializeLiveState refreshes from the live word as the menu closes
        retail<std::uint32_t>(kTrickTipsOption) = static_cast<std::uint32_t>(o.trick_tips);
        retail<std::uint32_t>(kTrickTipsImage) = static_cast<std::uint32_t>(o.trick_tips);
        std::printf("options: trick tips %s\n", o.trick_tips != 0 ? "on" : "off");
        std::fflush(stdout);
    }
    if (o.music_level >= 0) {
        const std::uint32_t level = static_cast<std::uint32_t>(o.music_level) * 6 / 5;
        retail<std::uint32_t>(kMusicLevel) = level;
        retail<std::uint32_t>(kMusicMixer) = level * 0x15;
        retail<std::uint32_t>(kMusicImage) = level;
        g_music_written = static_cast<std::int32_t>(level);
    }
    if (o.sfx_level >= 0) {
        const std::uint32_t level = static_cast<std::uint32_t>(o.sfx_level) * 6 / 5;
        retail<std::uint32_t>(kSfxLevel) = level;
        retail<std::uint32_t>(kSfxMixer) = level * 0x555;
        retail<std::uint32_t>(kSfxImage) = level;
        g_sfx_written = static_cast<std::int32_t>(level);
    }
}

// Sound levels sync (2026-12-13): a level the game's Options > Sound levels or the pause menu's SOUND LEVELS set, Classic and Arcade alike, is written to the
// launcher's [Sound] MusicLevel / SfxLevel (OPENTONY_SETTINGS) at once, so the launcher shows it and the next launch starts with it. The launcher's 0..10 is the
// menu's slider, taken back from the game's 0..12 word as the menu takes it (front_screens.cpp: ((level * 5 + 5) * 2) / 12). A save's levels never reach it:
// options_after_options_reset replaces them in the same call. Only these two keys change; the rest of the file stays as it is
void sound_levels_sync() {
    if (g_music_written < 0 && g_sfx_written < 0) {
        return;
    }
    const std::int32_t music = static_cast<std::int32_t>(retail<std::uint32_t>(kMusicLevel));
    const std::int32_t sfx = static_cast<std::int32_t>(retail<std::uint32_t>(kSfxLevel));
    const bool music_new = g_music_written >= 0 && music != g_music_written && music >= 0 && music <= static_cast<std::int32_t>(kLevelMax);
    const bool sfx_new = g_sfx_written >= 0 && sfx != g_sfx_written && sfx >= 0 && sfx <= static_cast<std::int32_t>(kLevelMax);
    if (!music_new && !sfx_new) {
        return;
    }
    const char* path = std::getenv("OPENTONY_SETTINGS");
    if (path == nullptr || *path == '\0') {
        g_music_written = g_sfx_written = -1;
        return;
    }
    const auto slider = [](std::int32_t level) { return ((level * 5 + 5) * 2) / 12; };
    thpsource2::IniFile ini = thpsource2::IniFile::load(path);
    if (music_new) {
        ini.set_int("Sound", "MusicLevel", slider(music));
    }
    if (sfx_new) {
        ini.set_int("Sound", "SfxLevel", slider(sfx));
    }
    const bool saved = ini.save(path, true);
    if (music_new) {
        g_music_written = music;
    }
    if (sfx_new) {
        g_sfx_written = sfx;
    }
    std::printf("options: sound levels %s to the launcher (music %d, effects %d)\n", saved ? "written" : "NOT written", slider(music), slider(sfx));
    std::fflush(stdout);
}

void write_controller_options();

void options_after_input() {
    write_controller_options();
    options_each_poll();
}

// the controller options as the Options menu's controller page would set them: the live flags and the page's copies (one word a player); once, so the menu can change them
void write_controller_options() {
    const GameOptions& o = game_options();
    for (std::uint32_t player = 0; player < 2; ++player) {
        if (o.autokick >= 0) {
            retail<std::uint32_t>(kAutoKickSetting + 4 * player) = o.autokick != 0 ? 1u : 0u;
            retail<std::uint32_t>(kAutoKickState + 4 * player) = o.autokick != 0 ? 1u : 0u;
        }
        if (o.vibration >= 0) {
            retail<std::uint32_t>(kVibrationSetting + 4 * player) = static_cast<std::uint32_t>(o.vibration);
            retail<std::uint32_t>(kVibrationState + 4 * player) = static_cast<std::uint32_t>(o.vibration);
        }
    }
}

// Arcade Mode's menu camera: the game's follow camera behind the idling skater, pulled back a little, and the picture's centre moved right so the skater stands beside
// the menu in the left third (RenderKit::view_matrices, host_options.hpp view_shift_percent); the player's camera again once the menu closes. The HUD is hidden under it.
// The Arcade menu's music (the person, 2026-12-12): while the menu's view is up the level's song is paused and the shell's own music plays (sound 0x9d of
// shell.vab, the bank Front_StartShellMusic plays it from), as the game's main menu; the level's own front end bank is put back as play resumes.
static void arcade_menu_music(bool up) {
    static bool on = false;
    static std::uint32_t handle = 0xffffffffu;
    static std::uint32_t bank = 0xffffffffu;
    constexpr std::uint32_t kFrontendVab = 0x00537928;   // audio_game.hpp kFrontendVab: the front end bank open (0 shell.vab, 1..3 the skaters' banks)
    constexpr std::uint32_t kBankNames[4] = {0x0052ce64, 0x0052ca64, 0x0052ca7c, 0x0052ca98};   // shell.vab, skate2.vab, skate2g.vab, skate2p.vab
    if (up == on) {
        return;
    }
    on = up;
    // the open front end bank is freed before another opens (SFX_CloseFrontendVab): opening one never frees the last, so the skater's and the shell's sounds
    // piled up in the 128 slots and, after a reload (a new skater), the shell's no longer fit ("Too many sound effects": the menu was silent)
    if (up) {
        call_native_or_seam(0x004abe20, {1});   // the level's song paused (Redbook_SetPaused); the home's load already holds it (host arcade_hold_music)
        bank = retail<std::uint32_t>(kFrontendVab);
        runtime::host_options().arcade_bank_swap = true;   // the level's start sound plays to its end (standalone_audio.cpp keep_one_shots)
        call_native_or_seam(0x004acff0, {});
        runtime::host_options().arcade_bank_swap = false;
        call_native_or_seam(0x004ad020, {kBankNames[0]});   // shell.vab
        const std::uint32_t saved = retail<std::uint32_t>(0x0052be44);
        retail<std::uint32_t>(0x0052be44) = 0x3fff;
        // as loud as the soundtrack: the music level (the mixer is level x 0x15, 0..0xd2) as a share of a sound's full volume, 0x3fff (the shell's own
        // level/2 was barely heard over the level's sounds, the person 2026-12-12)
        const std::uint32_t volume = std::min<std::uint32_t>(retail<std::uint32_t>(kMusicMixer) * 0x3fff / 0xd2, 0x3fff);
        handle = call_native_or_seam(0x004ad620, {0x9d, volume, 0});
        retail<std::uint32_t>(0x0052be44) = saved;
        std::printf("options: arcade: the menu music plays (front end bank %d)\n", static_cast<int>(bank));
    } else {
        if (handle != 0xffffffffu) {
            call_native_or_seam(0x004ad9f0, {handle});   // stopped
            handle = 0xffffffffu;
        }
        if (bank < 4 && bank != 0) {
            runtime::host_options().arcade_bank_swap = true;   // the menu's last sound plays to its end
            call_native_or_seam(0x004acff0, {});
            runtime::host_options().arcade_bank_swap = false;
            call_native_or_seam(0x004ad020, {kBankNames[bank]});   // the skater's bank again
        }
        // the song resumes only into play on this level; a menu closed by a reload (a new skater, QUIT) or a level list's pick leaves it paused, and the
        // next level's song starts by itself (the loading screen stays quiet)
        const bool play = retail<std::uint32_t>(kFrontStatus) == 0 && retail<std::uint32_t>(kLoopExit) == 0;
        if (play) {
            call_native_or_seam(0x004abe20, {0});
        }
        std::printf("options: arcade: the menu music stops%s\n", play ? ", the song resumes" : "");
    }
    std::fflush(stdout);
}

static void arcade_each_poll() {
    // the skater's turn under the menu is drawn only (core_main.cpp game_display): the camera stays behind the skater as the game puts it
    static constexpr runtime::freelook::Look kMenuLook = {0, 0, 0x90, 0};   // the distance in the camera's units (free_look.hpp): about a third farther
    static constexpr runtime::freelook::Look kMenuRideLook = {0, 0, 0xf0, 0};   // a ride is larger: whole beside the menu's lines
    static bool held = false;
    const std::uint32_t status = retail<std::uint32_t>(kFrontStatus);
    // the menu's view: the Arcade menu, and a level list opened from it; a level list opened from a run (CHANGE LEVEL) keeps the run's camera and skater as paused
    // (Settings opens only on the home: always the menu's view, also when the home's reload opens it at the first frame)
    // (CHANGE LEVEL's modes list is the main menu's status, A10: the run's view too). The home's level list is the menu's view also when the home opens in it
    // (the end menu's CHANGE LEVEL, 2026-12-13: FrontScreens::arcade_line_go)
    const bool up = (status == kStatusArcade && !runtime::host_options().arcade_modes_list) || status == kStatusArcadeSettings || status == kStatusArcadeProgress ||
                    (status == kStatusArcadeLevels && (held || runtime::host_options().arcade_home));
    runtime::host_options().arcade_menu_view = up;
    arcade_menu_music(up);
    if (up && !held && runtime::host_options().arcade_home) {
        runtime::host_options().arcade_loops_after = standalone_clock_micros() + 1000000u;   // the home's start loops stay off (standalone_audio.cpp play_sound)
    }
    if (up && !held) {
        runtime::freelook::hold(runtime::ride::drives() ? kMenuRideLook : kMenuLook);
    } else if (!up && held) {
        runtime::freelook::release();
    }
    held = up;
    runtime::host_options().view_shift_percent = !up ? 0 : runtime::ride::drives() ? 38 : 30;
    static const bool hud_hidden = runtime::host_options().hide_hud;
    runtime::host_options().hide_hud = hud_hidden || up;
    static std::uint32_t last_status = 0xffffffffu;
    static std::uint32_t polls_up = 0;
    polls_up = up ? polls_up + 1 : 0;
    if (status != last_status || (up && polls_up % 60 == 0)) {
        // the run's log: each Arcade menu, and where the skater stands (Q12) as it opens and closes, which no pad under it may change
        const std::uint32_t skater = retail<std::uint32_t>(0x0056a960);
        const bool real = skater >= 0x00400000u && skater < 0x7ff00000u;
        std::printf("options: arcade: status 0x%x, skater at %d %d %d\n", status, real ? static_cast<int>(retail<std::uint32_t>(skater + 8)) : 0,
                    real ? static_cast<int>(retail<std::uint32_t>(skater + 12)) : 0, real ? static_cast<int>(retail<std::uint32_t>(skater + 16)) : 0);
        std::fflush(stdout);
    }
    last_status = status;
    {
        // the run's log: a loading screen that waits for the player's PLAY, and the press
        static bool waiting = false;
        const bool waits = runtime::host_options().goals_screen_up && player_starts_run();
        if (waits != waiting) {
            waiting = waits;
            std::printf("options: arcade: the loading screen %s\n", waits ? "waits for PLAY" : "is gone, the run plays");
            std::fflush(stdout);
        }
    }
    {
        // the run's log, once a skater object: the deck bonus SkaterKit::init_stats gave (tenths of a level on stats 0..3 and 5, from the best deck owned) and the
        // trucks it took (+0x29b7: 0 Tight, 1 Medium, 2 Loose)
        static std::uint32_t logged = 0;
        const std::uint32_t skater = retail<std::uint32_t>(0x0056a960);
        if (skater != logged && skater >= 0x00400000u && skater < 0x7ff00000u && status == 0x41) {
            logged = skater;
            std::printf("options: arcade: skater bonus %d %d %d %d %d, trucks %d\n", retail<std::int16_t>(skater + 0x29f8), retail<std::int16_t>(skater + 0x29fa),
                        retail<std::int16_t>(skater + 0x29fc), retail<std::int16_t>(skater + 0x29fe), retail<std::int16_t>(skater + 0x2a02),
                        static_cast<int>(retail<std::uint8_t>(skater + 0x29b7)));
            std::fflush(stdout);
        }
    }
    // the run's log: the line under the cursor of the Arcade menu and level lists, as it opens and moves (the headless flows check where a menu opens)
    static std::string last_line;
    static std::uint32_t last_line_status = 0;
    std::string line;
    if (status == kStatusArcade || status == kStatusArcadeLevels) {
        const std::uint32_t list = retail<std::uint32_t>(0x00561c44);   // front.hpp kMenuRestart
        if (list >= 0x00400000u && list < 0x7ff00000u) {
            const std::uint32_t text = retail<std::uint32_t>(list + 0x18 * (retail<std::uint8_t>(list + 6) + 1u));
            for (std::uint32_t k = 0; text >= 0x00400000u && k < 0x20 && retail<std::uint8_t>(text + k) != 0; ++k) {
                line += static_cast<char>(retail<std::uint8_t>(text + k));
            }
        }
    }
    if (!line.empty() && (line != last_line || status != last_line_status)) {
        std::printf("options: arcade: menu 0x%x on %s\n", status, line.c_str());
        std::fflush(stdout);
    }
    last_line = line;
    last_line_status = status;
    if (g_arcade_trip && retail<std::uint32_t>(kLoopExit) == 7) {
        g_arcade_trip = false;   // the next level loads: its loading screen is shown
    }
    // the sky (2026-12-11): the Settings' time and weather on the home as in a run (A3b's clear clock sky on the home is gone); Real Time follows the clock
    static bool sky_set = false;
    if (!sky_set) {
        sky_set = true;
        arcade_apply_sky(g_arcade_settings.loaded);
    }
    if (g_arcade_settings.loaded.time_of_day == arcade::kRealTime) {
        const float clock = clock_hour();
        if (std::abs(runtime::atmosphere::state().hour - clock) > 0.01f) {
            runtime::atmosphere::set_hour(clock);
        }
    }
}

// Autokick "on until stopped" (OT_AUTOKICK=2): on, until the player brakes (physics state 7, skater_brake.cpp) down to a standstill on the ground; then off (the
// skater stays put, the game's own Off pushing only on the push button) until forward, an ollie or any trick: forward held, the skater leaves the ground (states 1, 2, 3, 6: the air) or the
// trick stack has an entry. A new level loop (a level, a Retry) starts on. Player one's skater (0x0056a858), read only while the level loop runs (stats_collector.hpp S1)
// Forward on the pad or the stick: the skater's input record (+0x2ccc) byte +0xa0 (Up; +0x80 Left, +0x90 Right, +0xb0 Down), or the stick's vertical byte (+0x31a2)
// pushed forward (< -40), as the physics frame reads it (skater_physics_frame.cpp)
static bool forward_held(std::uint32_t skater) {
    const std::uint32_t record = retail<std::uint32_t>(skater + 0x2ccc);
    return (record != 0 && retail<std::uint8_t>(record + 0xa0) != 0) || retail<std::int8_t>(skater + 0x31a2) < -40;
}

static bool autokick_until_stopped() {
    constexpr std::uint32_t kLoopExit = 0x0056a8d0;
    constexpr std::uint32_t kPlayerOne = 0x0056a858;
    constexpr std::uint32_t kVelocity = 0x4c;        // three dwords, Q12 units per 30 Hz frame, y down
    constexpr std::uint32_t kState = 0x30b8;         // 0 ground, 7 braking, 1/2/3/6 air, 4 grind, 5 wall, 8 lip
    constexpr std::uint32_t kStackCount = 0x2858;
    constexpr std::int32_t kStill = 0x400;           // a quarter unit a frame: a standstill
    static bool stopped = false;
    static std::uint32_t skater = 0;
    const std::uint32_t player = retail<std::uint32_t>(kPlayerOne);
    if (retail<std::uint32_t>(kLoopExit) != 0 || player == 0) {
        stopped = false;
        skater = 0;
        return true;
    }
    if (player != skater) {   // the skater object is rebuilt at every level loop
        skater = player;
        stopped = false;
    }
    const std::uint32_t state = retail<std::uint32_t>(player + kState);
    if (!stopped) {
        const std::int32_t vx = retail<std::int32_t>(player + kVelocity);
        const std::int32_t vz = retail<std::int32_t>(player + kVelocity + 8);
        if (state == 7 && std::abs(vx) < kStill && std::abs(vz) < kStill) {
            stopped = true;
        }
    } else if (forward_held(player) || state == 1 || state == 2 || state == 3 || state == 6 || state == 4 || state == 5 || state == 8 || retail<std::uint32_t>(player + kStackCount) != 0) {
        stopped = false;
    }
    return !stopped;
}

void options_each_poll() {
    const GameOptions& o = game_options();
    sound_levels_sync();
    if (runtime::host_options().quit_to_launcher) {   // the quick start's Quit, confirmed (FrontScreens::update): back to the launcher, as the Quit hotkey does
        std::printf("options: quick start: quit to the launcher\n");
        std::fflush(stdout);
        challenge_shutdown();
        scores_shutdown();
        stats_shutdown();
        ExitProcess(0);
    }
    if (int& next = runtime::host_options().quick_next_level; next >= 0) {
        // the end-of-run menu's level list chose a level (FrontScreens::update_late): the game leaves the level for the shell's level select, which the quick start
        // passes over again as at the start (options_before_call), now answering this level; the mode, skater, look, tricks, stats and the atmosphere stay the launcher's
        std::printf("options: quick start: level select, level %d next\n", next);
        std::fflush(stdout);
        if (runtime::host_options().thps1_levels) {
            // Arcade's THPS1 page (plans thps1.md T3; arcade_lists.hpp): ids 14..22 are THPS1's rows 0..8 in the THPS1 set, 23..31 THPS3's and 32..39 THPS4's
            // (THPS3+4.md L5b). The set is swapped here, as the game leaves the level: the next load reads its row, gap list and bank afresh (T1's swap)
            const int set = runtime::arcade::set_of(next);
            if (!level_set_apply(set)) {
                std::printf("options: arcade: level %d's set refused, New York\n", next);
                std::fflush(stdout);
                (void)level_set_apply(0);
                next = 3;   // a set whose files are gone: New York rather than a row of the wrong set
            } else {
                next -= runtime::arcade::set_first(set);
            }
        }
        g_options.quick_level = next;
        next = -1;
        if (int& mode = runtime::host_options().quick_next_mode; mode >= 0 && runtime::host_options().arcade) {
            // an Arcade level list: its mode too (a speed run is always every goal and the cash); the shell's frames are held (ot_standalone_hold_present)
            g_options.quick_mode = static_cast<QuickMode>(mode);
            runtime::host_options().arcade_mode = mode;
            runtime::host_options().speed_run = g_options.quick_mode == QuickMode::SpeedRun;
            scores_set_speed_run(runtime::host_options().speed_run);
            std::printf("options: arcade: mode %d next\n", mode);
            std::fflush(stdout);
            mode = -1;
            g_arcade_trip = true;
            // the Settings' values the pick drew (A4), or the home's reload after a new skater: the skater and look the level select chooses (options_before_call),
            // the sky the level loads with
            ArcadeSettingsState& a = g_arcade_settings;
            a.loaded = a.next;
            a.ride_word = a.choice.ride;
            choose_ride(a.loaded.ride, a.loaded.paint);
            g_options.quick_skater = a.loaded.skater;
            g_options.quick_look = a.loaded.look;
            arcade_apply_sky(a.loaded);
        }
        g_quick.level_select = 0;
        g_quick.summary_armed = true;
        g_quick.summary_active = false;
        g_quick.summary_ticks = 0;
    }
    if (runtime::host_options().arcade) {
        arcade_each_poll();
    }
    write_wide_aspect();
    write_unlocks(o);
    write_initials(o);
    // the physics reads the save image's word (AutoKickSetting), a save read or applied at boot sets it and the controller page's copy back to the save's; the
    // in-game controller page is disabled, so the launcher's choice is written to both at every poll
    // (Arcade, A3b) no autokick under an Arcade menu: the skater held still stands braked instead of pushing on the spot
    const std::uint32_t front = retail<std::uint32_t>(kFrontStatus);
    const bool arcade_up = runtime::host_options().arcade && (front == kStatusArcade || front == kStatusArcadeLevels || front == kStatusArcadeSettings || front == kStatusArcadeProgress);
    // (THPS4's career) nor while a goal's briefing holds the skater; the game's own setting, when no option sets one, goes back after it
    const bool held = thps4_holds_skater();
    static bool was_held = false;
    static std::uint32_t before_hold[2] = {1, 1};
    if (o.autokick < 0 && held != was_held) {
        for (std::uint32_t player = 0; player < 2; ++player) {
            if (held) {
                before_hold[player] = retail<std::uint32_t>(kAutoKickSetting + 4 * player);
            }
            retail<std::uint32_t>(kAutoKickSetting + 4 * player) = held ? 0u : before_hold[player];
        }
    }
    was_held = held;
    const bool autokick_now = !arcade_up && !held && (o.autokick == 2 ? autokick_until_stopped() : o.autokick != 0);
    for (std::uint32_t player = 0; player < 2; ++player) {
        if (o.autokick >= 0 || arcade_up) {
            retail<std::uint32_t>(kAutoKickSetting + 4 * player) = autokick_now ? 1u : 0u;
            retail<std::uint32_t>(kAutoKickState + 4 * player) = autokick_now ? 1u : 0u;
        }
        if (o.vibration >= 0) {
            retail<std::uint32_t>(kVibrationSetting + 4 * player) = static_cast<std::uint32_t>(o.vibration);
            retail<std::uint32_t>(kVibrationState + 4 * player) = static_cast<std::uint32_t>(o.vibration);
        }
    }
    if (o.trick_tips >= 0) {
        // the tips read the save image's copy, the menu the live word: a save read into the image without being applied must not bring them back behind an "Off" menu
        retail<std::uint32_t>(kTrickTipsImage) = retail<std::uint32_t>(kTrickTipsOption);
    }
    moves_each_poll();    // the moves in play (standalone_moves.cpp): nothing in Classic Mode
    scores_each_poll();   // the score file (standalone_scores.cpp): nothing without OT_SCORES_FILE
    split_each_poll();    // the Split Screen's new modes and its rounds (standalone_split.cpp): nothing without OT_SPLIT_SCREEN
    gap_attack_each_poll();   // Arcade's GAP ATTACK (standalone_gaps.cpp): nothing in the other modes; before the stats, which take its points
    stats_each_poll();    // the stats file (standalone_stats.cpp): reads only; nothing without OT_STATS_FILE
    if (const auto* lent = lent_tricks(); (o.has_quick_tricks || lent != nullptr) && g_quick.level_select == 3 && !g_quick.summary_armed) {
        static int polls_in_level = 0;
        if (++polls_in_level == 60) {   // the rules screen comes after the level and its trick table are built; a second or two on
            report_quick_tricks(o.has_quick_tricks ? o.quick_tricks : *lent);
        }
    }
    challenge_each_poll();   // the speed run's clock, the competition's heats (standalone_challenge.cpp): nothing in the other modes
    if (o.quick_level >= 0 && !player_starts_run() && g_quick.summary_active) {
        // while the rules screen's PLAY is pulsed, the pulse is the key's only state (DirectInput's real state would replace it at every poll). Not after it: that cleared the
        // player's own Enter (and Q) at every poll for the rest of the run, so "PRESS ENTER TO CONTINUE" and the menus never saw the keyboard's Enter
        retail<std::uint8_t>(kKeyboardState + kSummaryScanCode) = 0;
        retail<std::uint8_t>(kKeyboardState + kConfirmScanCode) = 0;
        if (retail<std::uint32_t>(kControlMode) == 0) {
            g_quick.summary_active = false;   // the level has the controls: the pulse is over (its count only runs in the menus' control mode, so it never reached 20)
        }
    }
    if (o.fog_scale > 0.0f) {
        retail<float>(kVideoFogYonScale) = o.fog_scale;   // the Options menu's fog slider and its file stop at 500 %
    }
    if (o.psx_textures && retail<std::uint8_t>(kConfiguredTextureRoot) != 0) {
        retail<std::uint8_t>(kConfiguredTextureRoot) = 0;   // the Options menu's renderer page sets it again
    }
}

// The quick start is the scenario bootstrap's way into a level (standalone_scenario.cpp: the retail capture's own, run thousands of times) with the free skate's mode
// and the player's skater: the main menu sees its confirm key and its answer becomes "level select"; the level select is passed over, its answer the level.
// After that the game is on its own, until the end-of-run menu's level list picks another level (options_each_poll): the level select is passed over once more.
bool options_watch_calls() { return game_options().quick_level >= 0 && !g_quick.finished(); }

bool options_watch_call(std::uint32_t address) { return options_watch_calls() || challenge_watches(address); }

void options_before_bindings() {
    if (options_watch_calls() && retail<std::uint32_t>(kControlMode) != 0) {
        summary_tick();
    }
}

// The created skaters of the player's newest career save, for a Quick Start that chose one (characters 13..16). A quick start loads no save, so the game has the
// created skaters a fresh image makes (its own "Skater A" .. "Skater D", each slot a look of its own); this copies the three parts of the save's career image that
// make them (re/evidence/functions/career-save-runtime.md): their career records (rows 13..16, 0x104 bytes each: stats, tricks, the appearance blob), the four custom
// records (image +0x1a20, 0x200: name, valid byte, parts) and the appearance staging block (+0x1c64, 0x160). The file is only read. The level builds the skater from
// these when it loads, as after the main menu's Load Game. No usable save: nothing is copied and the game's own created skaters play.
void load_saved_custom_skaters() {
    constexpr std::uint32_t kImage = 0x00568a68;           // the career image (Career, career_save.cpp)
    constexpr std::size_t kPayload = 0x200;                // the image's place in a .SAV, after the memory card header
    constexpr std::size_t kImageSize = 0x1dc4;
    constexpr std::uint32_t kMagic = 0x101500;
    constexpr std::size_t kValid = 0x1a46;                 // custom record 0's valid byte (0 or 1; Career_ApplyLoadedSave)
    struct Part {
        std::size_t offset, size;
    };
    static constexpr Part kParts[] = {{4 + 13 * 0x104, 4 * 0x104}, {0x1a20, 0x200}, {0x1c64, 0x160}};
    const char* folder = std::getenv("OPENTONY_SAVES_DIR");
    std::error_code error;
    const std::filesystem::path dir = folder != nullptr && *folder != '\0' ? std::filesystem::u8path(folder) : std::filesystem::current_path(error);
    std::vector<std::uint8_t> best;
    std::filesystem::path best_path;
    std::filesystem::file_time_type best_time{};
    for (std::filesystem::directory_iterator it(dir, error), end; !error && it != end; it.increment(error)) {
        std::string ext = it->path().extension().string();
        for (char& c : ext) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (ext != ".sav" || !it->is_regular_file(error)) {
            continue;
        }
        const std::filesystem::file_time_type time = it->last_write_time(error);
        if (error || (!best.empty() && time <= best_time)) {
            continue;
        }
        std::ifstream file(it->path(), std::ios::binary);   // a path, so the name is wide on Windows and bytes elsewhere
        if (!file) {
            continue;
        }
        std::vector<std::uint8_t> bytes(kPayload + kImageSize);
        const bool whole = static_cast<bool>(file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
        std::uint32_t magic = 0;
        std::memcpy(&magic, bytes.data() + kPayload, 4);
        if (whole && magic == kMagic && bytes[kPayload + kValid] <= 1) {   // a career save (a replay or a park has no such image) that the game itself would load
            best = std::move(bytes);
            best_path = it->path();
            best_time = time;
        }
    }
    if (best.empty()) {
        std::printf("options: quick start: no career save with created skaters; the game's own\n");
        std::fflush(stdout);
        return;
    }
    for (const Part& part : kParts) {
        for (std::size_t k = 0; k < part.size; ++k) {
            retail<std::uint8_t>(kImage + static_cast<std::uint32_t>(part.offset + k)) = best[kPayload + part.offset + k];
        }
    }
    std::printf("options: quick start: created skaters from %s\n", reinterpret_cast<const char*>(best_path.filename().u8string().c_str()));
    std::fflush(stdout);
}

// Arcade's deck and trucks (2026-12-18; arcade_settings.hpp): what the Skate Shop's Accept writes (EquipSelect::window_update, 0x004450e0), the skater's own set
// and the deck in it, for the character (FrontScreens::sync_skater_slots copies those to a player whose character changes) and for player one, kept and live
// (the level's load reads the live set and deck for the board's picture, SkaterKit::init_stats the live trucks). Every character owns every deck of its own set
// (2026-12-18, the person's pick: the full shop's stat bonus): init_stats raises the stats from the best deck owned (the owned bits counted, that deck's three
// levels), so all owned gives the last deck's 5/5/5: on top of max stats Speed 110, Ollie and Landing 120 (Air and Hangtime capped at 100). Only the set's own
// bits: a pro with more than 8 counted would read past its set (SkaterKit::deck_record).
void write_arcade_equipment(int skater, const arcade::Run& run) {
    if (skater < 0 || skater >= static_cast<int>(thpsource2::kSkaterSlots)) {
        return;
    }
    const auto character = static_cast<std::uint32_t>(row_of_skater(skater, 0));
    const auto deck = static_cast<std::uint8_t>(std::clamp(run.deck, 0, thpsource2::skater_deck_count(skater) - 1));
    const auto truck = static_cast<std::uint8_t>(std::clamp(run.truck, 0, 2));
    retail<std::uint8_t>(kCharacterDeckSet + character) = static_cast<std::uint8_t>(character);
    retail<std::uint8_t>(kCharacterDeck + character) = deck;
    retail<std::uint8_t>(kCharacterTruck + character) = truck;
    retail<std::uint8_t>(kPlayerSavedSet) = static_cast<std::uint8_t>(character);
    retail<std::uint8_t>(kPlayerSavedDeck) = deck;
    retail<std::uint8_t>(kPlayerSavedTruck) = truck;
    retail<std::uint8_t>(kPlayerDeckSet) = static_cast<std::uint8_t>(character);
    retail<std::uint8_t>(kPlayerDeck) = deck;
    retail<std::uint8_t>(kPlayerTruck) = truck;
    // the deck bonus is the skater's switch (Edit Stats' Deck bonus, 2026-12-18): off, the first deck alone, which gives no bonus
    for (std::uint32_t c = 0; c < 20; ++c) {
        const int who = skater_of_row(static_cast<int>(c));
        const bool premium = g_arcade_settings.file.arcade_deck_premium[thpsource2::stats_row(who)] != 0;
        retail<std::uint32_t>(kCareerRecords + c * kCareerRecordStride + kRecDecksOwned) =
            !premium ? 0x1u : thpsource2::skater_is_custom(who) ? 0x000fffffu : 0x000000ffu;
    }
    std::printf("options: arcade: skater %d rides deck %d (%s), %s trucks\n", skater, deck, thpsource2::skater_deck_name(skater, deck),
                thpsource2::kTruckNames[truck]);
    std::fflush(stdout);
}

// Arcade's stats (2026-12-18, the person's ask; the launcher's Edit Stats): each character's ten stat bytes of the career record (what SkaterKit::profile_value
// reads, x10, one player) from [Arcade] Stats, or the skater row's base stats with Original stats on; 0..10, the maximum by default. Written after
// write_max_stats at the level select, like it nothing is saved (quick play's save lock)
void write_arcade_stats() {
    for (std::uint32_t character = 0; character < 20; ++character) {
        const std::array<int, 10> stats = thpsource2::arcade_skater_stats(g_arcade_settings.file, skater_of_row(static_cast<int>(character)));
        for (std::uint32_t stat = 0; stat < 10; ++stat) {
            retail<std::uint8_t>(kCareerRecords + character * kCareerRecordStride + kRecordStatsOffset + stat) = static_cast<std::uint8_t>(std::clamp(stats[stat], 0, 10));
        }
    }
    const std::size_t k = thpsource2::stats_row(g_arcade_settings.loaded.skater);
    const std::array<int, 10> mine = thpsource2::arcade_skater_stats(g_arcade_settings.file, g_arcade_settings.loaded.skater);
    std::printf("options: arcade: stats %d %d %d %d %d %d %d %d %d %d%s, deck bonus %s\n", mine[0], mine[1], mine[2], mine[3], mine[4], mine[5], mine[6], mine[7], mine[8],
                mine[9], g_arcade_settings.file.arcade_vanilla_stats[k] != 0 ? " (original)" : "", g_arcade_settings.file.arcade_deck_premium[k] != 0 ? "on" : "off");
    std::fflush(stdout);
}

std::string options_deck_ref(std::uint32_t character) {
    const arcade::Run& run = g_arcade_settings.loaded;
    if (!runtime::host_options().arcade || run.skater != skater_of_row(static_cast<int>(character))) {
        return {};
    }
    // (a new skater's row has a THPS2 skater's decks: his own go the same way as one from elsewhere)
    return run.deck_ref.empty() && runtime::new_skaters::is_new(run.skater) ? runtime::new_skaters::found(run.skater).decks[static_cast<std::size_t>(std::clamp(run.deck, 0, 7))] : run.deck_ref;
}

std::string options_style_ref(std::uint32_t character) {
    const arcade::Run& run = g_arcade_settings.loaded;
    return runtime::host_options().arcade && run.skater == skater_of_row(static_cast<int>(character)) ? run.style_ref : std::string();
}

int options_choose_skater(int skater, int look) {
    if (skater >= 0 && skater < 20 && retail<std::uint32_t>(kSkaterRows + static_cast<std::uint32_t>(skater) * kSkaterRowStride + kSkaterRowUnlocked) != 0) {
        call_native_or_seam(kSelectCharacter, {static_cast<std::uint32_t>(skater), 0});
    }
    // (a style of another game over it: the first style, whose tricks are the skater's usual ones; Tony's third has its own, kAlternateBindings)
    write_look(style_there(0, retail<std::uint32_t>(kSkaterSlot)) ? 0 : look);   // after the choice: selecting the character a slot holds already leaves its costume alone
    return static_cast<int>(retail<std::uint32_t>(kSkaterSlot + kSlotCostume));
}

bool options_before_call(std::uint32_t address, std::vector<std::uint32_t>& args, const char* caller, std::uint32_t (*live)(std::uint32_t), std::uint32_t& result) {
    QuickStart& q = g_quick;
    const GameOptions& o = game_options();
    result = 0;
    if (challenge_watches(address)) {
        challenge_before_call(address);
        return false;
    }
    if (address == kKeyDown) {
        if (q.key_armed && !args.empty() && args[0] == kConfirmScanCode && caller != nullptr && std::strcmp(caller, "MainMenu_RunWrapper") == 0) {
            q.key_armed = false;
            retail<std::uint8_t>(kKeyboardState + kConfirmScanCode) = 0x80;
        }
        summary_tick();
        return false;
    }
    if (address == kPrintfLog && q.summary_armed && q.level_select == 3 && !args.empty() && args[0] == kSummaryLogFormat) {
        q.summary_armed = false;
        if (player_starts_run()) {
            return false;   // the goals screen stays up until the player presses Play
        }
        q.summary_active = true;
        q.summary_ticks = 0;
        retail<std::uint8_t>(kKeyboardState + kSummaryScanCode) = 0x80;
        return false;
    }
    if (q.level_select == 0 && address == kPreLoad && args.size() >= 2 && args[1] == kLevelSelectPre && !q.answer_armed) {
        q.level_select = 1;
        return true;
    }
    if (q.level_select == 1 && address == kLevelSelectScreen && args.size() >= 2) {
        retail<std::uint32_t>(kFrontMode) = quick_front_mode();
        retail<std::uint8_t>(kFrontTwoPlayers) = split_options().active ? split_two_player_byte() : 0;
        if (o.max_stats) {
            write_max_stats();
        }
        shuffle_first_song();
        if (o.quick_skater >= 13 && o.quick_skater <= 16 && !split_options().active) {   // a created skater: the player's own, from their newest career save
            load_saved_custom_skaters();
        }
        new_skaters_host(o.quick_skater, split_options().active ? split_options().p2_skater : -1, {o.has_quick_tricks, split_options().active && split_options().has_p2_tricks},
                         game_of_level(o.quick_level));
        options_choose_skater(row_of_skater(o.quick_skater, 0), o.quick_look);
        if (runtime::host_options().arcade && !split_options().active) {
            write_arcade_equipment(o.quick_skater, g_arcade_settings.loaded);   // after the choice, which copies the character's own bytes to the player
            write_arcade_stats();
        }
        if (o.has_quick_tricks && !split_options().active) {
            write_quick_tricks(g_options.quick_tricks);   // after the choice, so nothing the select does can set the record's tricks again
        }
        if (split_options().active) {   // the Split Screen: player two's slot, the mode, the handicaps, each player's tricks to their own skater (standalone_split.cpp)
            split_level_select([](std::uint32_t character, std::uint32_t player) { call_native_or_seam(kSelectCharacter, {character, player}); },
                               o.has_quick_tricks ? o.quick_tricks : nullptr);
        }
        challenge_prepare_level();
        const std::uint32_t answer_level = arcade_park_answer(o.quick_level);
        *arena::host<volatile std::uint32_t>(live(args[1])) = answer_level;
        q.level_select = 2;
        static const char* const kModeNames[] = {"free skate", "single session", "goals speed run", "competition session", "career", "gap attack"};
        std::printf("options: quick start: %s, level %d, skater %d, look %d%s\n", kModeNames[static_cast<int>(o.quick_mode)], o.quick_level, o.quick_skater, o.quick_look,
                    o.has_quick_tricks ? ", the launcher's trick set" : "");
        std::fflush(stdout);
        return true;
    }
    if (q.level_select == 2 && address == kPreUnload && args.size() >= 2 && args[1] == kLevelSelectPre) {
        q.level_select = 3;
        return true;
    }
    return false;
}

namespace {
// Arcade's pre-made parks (plans THPS3+4.md L9; docs/ARCADE_MODE.md "Parks page"), as retail's Pre-made parks menu loads one (LevelEditor::menu_process mode 0):
// the file through FileIO_OpenResource / LoadResource / SyncResource into the park editor's block (*(*0x005614cc), taken by the front shell's alloc_maps), map
// state 3 (LevelEditor::load_buffer parses it at the level's load), the custom-park byte (the end menus, the HUD and the score table 13 read it) and the name.
constexpr std::uint32_t kParkFileName = 0x7ff0ffc0;   // the file's name for FileIO (0x20, free in the scratch window)
constexpr std::uint32_t kParkRows = 0x005614cc;       // a pointer to the editor's block pointer
constexpr std::uint32_t kParkMapState = 0x005614bc;   // 0 none, 1 allocated, 2 loaded, 3 to parse from the block
constexpr std::uint32_t kCustomParkByte = 0x005614c4;
constexpr std::uint32_t kParkIsNew = 0x00561450;
constexpr std::uint32_t kParkName = 0x0053d7b4;       // "Custom park name goes here"
constexpr std::uint32_t kParkNameBytes = 0x20;

// a game file into the editor's block (its size, 0: not loaded)
std::uint32_t park_block_load(const char* name) {
    const std::uint32_t rows = retail<std::uint32_t>(kParkRows);
    const std::uint32_t block = rows != 0 ? retail<std::uint32_t>(rows) : 0;
    if (block == 0 || retail<std::uint32_t>(kParkMapState) == 0) {
        return 0;
    }
    std::snprintf(arena::chars(kParkFileName), 0x20, "%s", name);
    const std::uint32_t size = call_native_or_seam(0x00449030, {kParkFileName});   // FileIO_OpenResource
    if (size == 0 || size > 0x3840) {
        return 0;   // (the block holds 0x3840 bytes at least; a park file is 7680 at most)
    }
    call_native_or_seam(0x00449230, {block});   // FileIO_LoadResource
    call_native_or_seam(0x00449660, {});        // FileIO_SyncResource
    return size;
}

// CDPARKS.TXT ("N<tab>$Name" a line, the game's own labels) into host_options().park_names, upper case; read once, while the block is free (the boot's level select)
void park_names_load() {
    std::vector<std::string>& names = runtime::host_options().park_names;
    if (!names.empty()) {
        return;
    }
    const std::uint32_t size = park_block_load("CDParks.txt");
    if (size == 0) {
        std::printf("options: arcade: CDParks.txt not read: the parks are named PARK n\n");
        return;
    }
    const std::uint32_t block = retail<std::uint32_t>(retail<std::uint32_t>(kParkRows));
    const std::string text(arena::text(block), size);
    names.assign(runtime::arcade::kParks, std::string());
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find_first_of("\r\n", at);
        end = end == std::string::npos ? text.size() : end;
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const std::size_t dollar = line.find('$');
        const int index = std::atoi(line.c_str());
        if (dollar == std::string::npos || index < 0 || index >= runtime::arcade::kParks) {
            continue;
        }
        std::string name = line.substr(dollar + 1);
        while (!name.empty() && name.back() == ' ') {
            name.pop_back();
        }
        names[static_cast<std::size_t>(index)] = name;
    }
    std::printf("options: arcade: %zu park names\n", names.size());
}
}  // namespace

// The level select's answer for the quick start's level: the game's row, or for a pre-made park (Arcade's PARKS page) 0xd after the park is loaded
std::uint32_t arcade_park_answer(int level) {
    runtime::HostOptions& host = runtime::host_options();
    if (host.arcade && host.thps1_levels) {
        park_names_load();
    }
    if (host.arcade_park >= 0) {
        retail<std::uint8_t>(kCustomParkByte) = 0;   // the park played last: the next level is a level again (its own score table, HUD and end menus)
        host.arcade_park = -1;
    }
    if (!runtime::arcade::park_level(level)) {
        return static_cast<std::uint32_t>(level);
    }
    const int index = level - runtime::arcade::kParkFirst;
    char file[0x20];
    std::snprintf(file, sizeof file, "park%d.prk", index);
    const std::uint32_t size = park_block_load(file);
    if (size == 0) {
        std::printf("options: arcade: %s not loaded: New York\n", file);
        std::fflush(stdout);
        return 3;
    }
    retail<std::uint32_t>(kParkMapState) = 3;
    retail<std::uint8_t>(kCustomParkByte) = 1;
    retail<std::uint8_t>(kParkIsNew) = 0;
    const std::string name = static_cast<std::size_t>(index) < host.park_names.size() && !host.park_names[static_cast<std::size_t>(index)].empty()
                                 ? host.park_names[static_cast<std::size_t>(index)]
                                 : "Park " + std::to_string(index + 1);
    std::snprintf(arena::chars(kParkName), kParkNameBytes, "%s", name.c_str());
    host.arcade_park = index;
    std::printf("options: arcade: park %d (%s), %u bytes\n", index, name.c_str(), size);
    std::fflush(stdout);
    return runtime::arcade::kParkLevel;
}

void options_after_call(std::uint32_t address,const std::vector<std::uint32_t>& args, std::uint32_t (*live)(std::uint32_t)) {
    QuickStart& q = g_quick;
    if (address == kMainMenuScreen && q.answer_armed && args.size() >= 2) {
        q.answer_armed = false;
        retail<std::uint8_t>(kKeyboardState + kConfirmScanCode) = 0;
        *arena::host<volatile std::uint32_t>(live(args[1])) = kPlayResult;
        // answer 0x26 goes straight to the level select, which takes the mode from here (retail's free skate sets it on the way); setting it only at the level select
        // came after the screen had read it, so every quick start was a single session
        retail<std::uint32_t>(kFrontMode) = quick_front_mode();
        retail<std::uint8_t>(kFrontTwoPlayers) = split_options().active ? split_two_player_byte() : 0;
    }
}

std::uint32_t quick_front_mode() {
    if (split_options().active) {
        return split_options().mode;   // the Split Screen's two-player mode: 4 Free Skate, 5 Trick Attack, 7 Horse, 8 Graffiti, 9 Tag
    }
    switch (game_options().quick_mode) {
    case QuickMode::Single:
    case QuickMode::GapAttack: return kModeSingleSession;
    case QuickMode::SpeedRun:
    case QuickMode::Competition:
    case QuickMode::Career: return kModeCareer;   // (Arcade's CAREER: the career's own 2-minute run, A11)
    default: return kModeFreeSkate;
    }
}

// The PlayStation pad's two motors on a pad of today: motor 0 is the small one (on or off), motor 1 the large one with a strength of 0..255. The duration is in the
// game's units of about four frames (PARTYMOD's PCINPUT_ActuatorOn, src/input.c: duration * 66 ms).
void options_rumble(std::uint32_t port, std::uint32_t duration, std::uint32_t motor, std::uint32_t strength) {
    const OtHalInputBackend* input = platform_input();
    const int pad = split_rumble_pad(port);   // port 0 to the first pad; a Split Screen's to the controller of the port's player (standalone_split.cpp)
    if (input == nullptr || input->rumble == nullptr || pad < 0) {
        return;
    }
    const std::uint32_t milliseconds = (std::min)((duration & 0xffff) * 66u, 2000u);
    if ((motor & 0xff) == 0) {
        input->rumble(static_cast<std::uint32_t>(pad), 0, 0x7fff, milliseconds);
    } else {
        const std::uint32_t level = (std::min)(strength & 0xffffu, 255u);
        const auto low = static_cast<std::uint16_t>(0x3000u + level * (0xffffu - 0x3000u) / 255u);
        input->rumble(static_cast<std::uint32_t>(pad), low, static_cast<std::uint16_t>(low / 2), milliseconds);
    }
}

void options_rumble_stop() {
    const OtHalInputBackend* input = platform_input();
    if (input != nullptr && input->rumble != nullptr) {
        for (std::uint32_t pad = 0; pad < (split_options().active ? OT_HAL_MAX_GAMEPADS : 1u); ++pad) {
            input->rumble(pad, 0, 0, 0);
        }
    }
}

}  // namespace opentony::kitdll

// The display the program made: the game's screen size (640 x 480 unless the picture is wider), the width the 2D layer keeps its shape for, and whether the picture is
// stretched over the window. Before the boot.
extern "C" __declspec(dllexport) void __cdecl ot_standalone_set_display(std::int32_t width, std::int32_t height, std::int32_t hud_width, std::int32_t stretch) {
    using namespace opentony::kitdll;
    g_display.width = (std::max)(width, 320);
    g_display.height = (std::max)(height, 240);
    g_display.hud_width = (std::min)((std::max)(hud_width, 320), g_display.width);
    g_display.stretch = stretch != 0;
    push_presentation();
}

// The Debug mode camera counter (standalone_video.cpp draw_camera): the camera drawn since the last present, its count in the high half (0: none), cleared
extern "C" __declspec(dllexport) int __cdecl ot_standalone_camera_shown() {
    opentony::runtime::HostOptions& host = opentony::runtime::host_options();
    const int shown = host.camera_shown;
    host.camera_shown = 0;
    return shown > 0 ? (host.camera_views << 16) | shown : 0;
}

// The shell's frames between an Arcade level list's choice and the next level's load are not shown (the present keeps the faded picture): the shell's main menu
// would flash for two frames (plans ArcadeMode.md, A1)
extern "C" __declspec(dllexport) int __cdecl ot_standalone_hold_present() {
    using namespace opentony::kitdll;
    const std::uint32_t loop_exit = retail<std::uint32_t>(kLoopExit);
    const opentony::runtime::HostOptions& host = opentony::runtime::host_options();
    if (host.arcade && loop_exit == 0) {
        // the home's first frames (2026-12-12): the menu asked for but not open, or open before arcade_each_poll put its view on (the game's own camera and
        // HUD for a frame, then a jump): the loading picture stays until the menu's view is drawn
        const std::uint32_t status = retail<std::uint32_t>(kFrontStatus);
        const bool home_menu = (status == kStatusArcade && !host.arcade_modes_list) || status == kStatusArcadeSettings || status == kStatusArcadeProgress ||
                               (status == kStatusArcadeLevels && host.arcade_home);   // (the home opened in a level list: CHANGE LEVEL after a run)
        // a goals screen's Back (goals_loading.cpp) plays no frame of the level it leaves: held from the Back until the home's menu view, through the trip (2026-12-12:
        // the level flashed and its song started before the home)
        if (host.arcade_open_levels || (host.arcade_menu && (status == 0 || status == 8)) || (home_menu && !host.arcade_menu_view)) {
            return 1;
        }
    }
    if (!g_arcade_trip) {
        return 0;
    }
    return loop_exit != 0 && loop_exit != 7 ? 1 : 0;
}
