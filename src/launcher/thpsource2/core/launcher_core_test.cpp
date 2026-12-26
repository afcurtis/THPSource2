// The THPSource2 launcher's portable core (src/launcher/thpsource2/core): INI editing, PARTYMOD's settings schema, the game's binding rules, the disc-image
// reader and the import of a game folder. The retail tables are synthetic here (no game data); OPENTONY_THAWK2_EXE names a real THawk2.exe to check the table reader on it.
#include "launcher/layout.hpp"
#include "launcher/disc_music.hpp"
#include "launcher/music_library.hpp"
#include "runtime/xa_audio.hpp"
#include "launcher/scores.hpp"
#include "launcher/stats.hpp"
#include "hooks/kits/arcade_progress.hpp"
#include "launcher/arcade_saves.hpp"
#include "launcher/thps4_progress.hpp"
#include "launcher/trophies.hpp"
#include "trophy_board.hpp"
#include "launcher/split_rounds.hpp"
#include "bindings.hpp"
#include "digest.hpp"
#include "game_files.hpp"
#include "ini.hpp"
#include "inno_setup.hpp"
#include "chd.hpp"
#include "iso9660.hpp"
#include "launcher/static_image.hpp"
#include "lzma.hpp"
#include "lzma_test_vectors.inc"
#include "neversoft_wad.hpp"
#include "deck_library.hpp"
#include "runtime/style_models.hpp"
#include "skater_model.hpp"
#include "film_library.hpp"
#include "media_files.hpp"
#include "level_bars.hpp"
#include "music_index.hpp"
#include "song_library.hpp"
#include "xa_song.hpp"
#include "psx_film.hpp"
#include "ps1_assets.hpp"
#include "ps1_sound.hpp"
#include "runtime/level_set.hpp"
#include "runtime/thps4_goals_fixture.hpp"
#include "disk_room.hpp"
#include "zip_archive.hpp"
#include "settings.hpp"
#include "trick_sets.hpp"
#include "update_check.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <tuple>
#include <numeric>
#include <string>
#include <vector>

#include <zlib.h>

#ifndef _WIN32
#include <csignal>
#include <sys/resource.h>
#endif

using namespace thpsource2;
namespace fs = std::filesystem;

int test_psx6(const char* tricks);   // psx6_convert_test.cpp: its failures
int test_dreamcast(const fs::path& scratch);   // dreamcast_disc_test.cpp: its failures

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                \
        }                                                                                \
    } while (0)

void test_ini() {
    IniFile ini = IniFile::parse("; top comment\r\n[VIDEO]\r\nRESOLUTION=640x480\r\n\r\n[keyboard]\r\nJUMP = PAD2,SPACE \r\nDebug=0\t; a comment\r\n");
    CHECK(ini.get_string("Keyboard", "jump") == "PAD2,SPACE");
    CHECK(ini.get_int("KEYBOARD", "Debug", 7) == 0);
    CHECK(ini.get_int("KEYBOARD", "Missing", 7) == 7);
    ini.set("KEYBOARD", "JUMP", "PAD5");
    ini.set("VIDEO", "GAMMA", "0");
    ini.set("New", "Key", "1");
    const std::string text = ini.text();
    CHECK(text.find("; top comment\r\n") == 0);
    CHECK(text.find("JUMP=PAD5\r\n") != std::string::npos);
    CHECK(text.find("RESOLUTION=640x480\r\nGAMMA=0\r\n") != std::string::npos);   // a new key goes after the section's last entry
    CHECK(text.find("Debug=0\t; a comment") != std::string::npos);                 // other lines are kept as they were
    CHECK(text.find("[New]\r\nKey=1\r\n") != std::string::npos);
    CHECK(IniFile::parse(text).get_string("video", "gamma") == "0");
}

// PARTYMOD's shipped partymod.ini (Reference/PartyMod), the part the settings read: the settings layout stays compatible with it
const char* const kPartyModIni =
    "[Window]\nResolutionX=0\nResolutionY=0\nWindowed=0\nBorderless=0\n\n[Graphics]\nUsePSXTextures=1\nFogDistance=150\nTextureFilter=0\nInternalResolution=0\n\n"
    "[Miscellaneous]\nDebug=0\t; enables debug output\n\n[Keybinds]\nOllie=90\nGrab=94\nFlip=92\nGrind=96\n"
    "SpinLeft=89\nSpinRight=91\nNollie=95\nSwitch=97\nPause=19\nUp=26\nDown=22\nLeft=4\nRight=7\nCameraUp=12\nViewToggle=18\n\n[Gamepad]\nPause=6\nViewToggle=4\n"
    "Grind=3\nGrab=1\nOllie=0\nFlip=2\nSpinLeft=9\nSpinRight=10\nNollie=22\nSwitch=21\nUp=11\nDown=12\nRight=14\nLeft=13\nMovementStick=0\n";

std::string read_file(const fs::path& path);   // (below)

// A disk with no room left, and a file another program holds: what was in the file stays (the other files' own tests: arcade_career_test.cpp)
void test_files_kept(const fs::path& scratch) {
    const fs::path ini = scratch / "kept.ini";
    fs::create_directory(ini);   // there, and not to be read
    IniFile file = IniFile::load(ini);
    file.set("Game", "LastCamera", "1");
    CHECK(file.unreadable() && !file.save(ini) && fs::is_directory(ini));
    fs::remove(ini);
    file = IniFile::load(ini);
    file.set("Game", "LastCamera", "1");
    CHECK(!file.unreadable() && file.save(ini) && IniFile::load(ini).get_int("Game", "LastCamera", 0) == 1);
    {   // the settings file's spare copy (launcher/spare_copy.hpp); a file saved without one keeps none
        const fs::path spare = opentony::spare::path_of(ini);
        CHECK(!fs::exists(spare) && file.save(ini) && !fs::exists(spare));
        file.set("Game", "LastCamera", "2");
        CHECK(file.save(ini, true) && IniFile::load(spare).get_int("Game", "LastCamera", 0) == 1);
        for (const std::string& damaged : {std::string(), std::string("\r\n"), std::string(64, '\0')}) {
            std::ofstream(ini, std::ios::binary | std::ios::trunc) << damaged;
            CHECK(IniFile::load(ini).get_int("Game", "LastCamera", 0) == 1 && fs::file_size(ini) == fs::file_size(spare));
        }
        fs::remove(ini);   // taken away: the defaults, and the old settings do not come back
        CHECK(!IniFile::load(ini).get("Game", "LastCamera") && file.save(ini, true) && !fs::exists(spare));
        file.set("Game", "LastCamera", "1");
        CHECK(file.save(ini));
    }
#ifndef _WIN32
    const fs::path scores = scratch / "kept_scores.tsv", stats = scratch / "kept_stats.tsv", trophies = scratch / "kept_trophies.tsv";
    opentony::scores::Record run;
    run.level_name = "Hangar", run.skater_name = "Tony Hawk", run.initials = "AAA", run.date = "2026-12-24 01:00:00", run.score = 123456;
    opentony::stats::Visit visit;
    visit.date = run.date, visit.id = 7, visit.mode = "single", visit.level_name = "Hangar", visit.skater_name = "Tony Hawk", visit.millis = 60'000;
    const std::vector<opentony::trophies::Entry> earned{{0, run.date, opentony::trophies::How::Play, 1, 1}};
    CHECK(opentony::scores::append(scores, run) && opentony::stats::append(stats, visit) && opentony::trophies::append_log(trophies, earned));
    const std::string before[] = {read_file(scores), read_file(stats), read_file(trophies), read_file(ini)};
    for (const std::size_t room : {std::size_t{0}, std::size_t{9}}) {   // so many bytes more, then "file too large", as a full disk stops a write
        rlimit was{};
        getrlimit(RLIMIT_FSIZE, &was);
        const auto handler = std::signal(SIGXFSZ, SIG_IGN);
        const auto with = [&](std::size_t bytes, const auto& write) {
            const rlimit now{bytes, was.rlim_max};
            setrlimit(RLIMIT_FSIZE, &now);
            const bool wrote = write();
            setrlimit(RLIMIT_FSIZE, &was);
            return wrote;
        };
        const bool a = with(before[0].size() + room, [&] { return opentony::scores::append(scores, run); });
        const bool b = with(before[1].size() + room, [&] { return opentony::stats::append(stats, visit); });
        const bool c = with(before[2].size() + room, [&] { return opentony::trophies::append_log(trophies, earned); });
        const bool d = with(room, [&] { return file.save(ini); });
        std::signal(SIGXFSZ, handler);
        CHECK(!a && !b && !c && !d);
        CHECK(read_file(scores) == before[0] && read_file(stats) == before[1] && read_file(trophies) == before[2] && read_file(ini) == before[3]);
    }
    CHECK(opentony::scores::append(scores, run) && opentony::scores::load(scores).records.size() == 2);
#endif
}

void test_settings() {
    const Settings partymod = read_settings(IniFile::parse(kPartyModIni));
    CHECK(!partymod.windowed && !partymod.borderless && partymod.window_mode() == WindowMode::Fullscreen);
    CHECK(!partymod.use_psx_textures && partymod.fog_distance == 150 && partymod.texture_filter == 1 && partymod.internal_resolution == 2);   // no SettingsVersion: PARTYMOD's graphics values are not read as choices
    CHECK(partymod.movement_stick == MovementStick::Left);
    const Settings fresh = read_settings(IniFile{});
    CHECK(!fresh.windowed && fresh.window_mode() == WindowMode::Fullscreen && fresh.vsync == 0 && fresh.frame_rate == 60 && fresh.music_now_playing &&
          fresh.game_dir.empty() && !fresh.game_font_titles);

    Settings s;
    s.set_window_mode(WindowMode::Borderless);
    s.resolution_x = 320;   // below 640 x 480: PARTYMOD's saveSettings raises it
    s.resolution_y = 1080;
    s.fog_distance = 275;
    s.internal_resolution = 2;
    s.movement_stick = MovementStick::Right;
    s.game_dir = "C:\\Games\\THPS2";
    s.vsync = 0;
    s.frame_rate = 60;
    IniFile ini;
    write_settings(ini, s);
    const Settings back = read_settings(ini);
    CHECK(back.window_mode() == WindowMode::Borderless && back.resolution_x == 640 && back.resolution_y == 1080);
    CHECK(back.fog_distance == 275 && back.internal_resolution == 2 && back.movement_stick == MovementStick::Right && back.vsync == 0);
    CHECK(back.game_dir == "C:\\Games\\THPS2");
    IniFile titles_on;   // game font titles are gone: an old file's key is ignored
    titles_on.set_bool("Launcher", "GameFontTitles", true);
    CHECK(!read_settings(titles_on).game_font_titles);
    CHECK(fog_option_index(100) == 0 && fog_option_index(150) == 1 && fog_option_index(200) == 2 && fog_option_index(500) == 3 && fog_option_index(9999) == 4);

    const auto env = launch_environment(back, "");
    auto value = [&env](const char* name) {
        for (const auto& [key, text] : env) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    CHECK(value("OT_WINDOW_MODE") == "borderless");
    CHECK(value("OT_WINDOW_SIZE") == "640x1080");
    CHECK(value("OT_VSYNC") == "0");
    {   // V-Sync is Off or On: an older file's -1 (the driver's default) reads as On
        IniFile old;
        old.set_int("Window", "VSync", -1);
        CHECK(read_settings(old).vsync == 1 && value("OT_VSYNC") == "0");
        Settings on = s;
        on.vsync = 1;
        bool found = false;
        for (const auto& [key, text] : launch_environment(on, "")) {
            found = found || (key == "OT_VSYNC" && text == "1");
        }
        CHECK(found);
    }
    CHECK(back.frame_rate == 60 && value("OT_FRAME_RATE") == "60");
    {   // F2D: 120 round-trips, any other value is 30
        Settings s120 = s;
        s120.frame_rate = 120;
        IniFile ini120;
        write_settings(ini120, s120);
        CHECK(read_settings(ini120).frame_rate == 120);
        const auto env120 = launch_environment(s120, "");
        bool found = false;
        for (const auto& kv : env120) { found = found || (kv.first == "OT_FRAME_RATE" && kv.second == "120"); }
        CHECK(found);
        ini120.set_int("Window", "FrameRate", 100);
        CHECK(read_settings(ini120).frame_rate == 30);
    }
    {   // F2E: 144, 165 and 240 round-trip and reach the game as themselves
        for (const int rate : {144, 165, 240}) {
            Settings sr = s;
            sr.frame_rate = rate;
            IniFile ini;
            write_settings(ini, sr);
            CHECK(read_settings(ini).frame_rate == rate);
            bool found = false;
            for (const auto& kv : launch_environment(sr, "")) { found = found || (kv.first == "OT_FRAME_RATE" && kv.second == std::to_string(rate)); }
            CHECK(found);
        }
        CHECK(supported_frame_rate(30) && supported_frame_rate(240) && !supported_frame_rate(100) && !supported_frame_rate(0));
    }
    // the judder warning: vertical sync on or the driver's default, a refresh that is not a whole multiple of the rate; 119.88 counts as 120; off or unknown never warns
    CHECK(frame_rate_judders(120, 1, 144.0f) && frame_rate_judders(120, -1, 144.0f) && frame_rate_judders(60, 1, 144.0f) && frame_rate_judders(120, 1, 60.0f));
    CHECK(!frame_rate_judders(120, 0, 144.0f) && !frame_rate_judders(120, 1, 120.0f) && !frame_rate_judders(120, 1, 119.88f) && !frame_rate_judders(120, 1, 240.0f));
    CHECK(!frame_rate_judders(60, 1, 120.0f) && frame_rate_judders(30, 1, 144.0f) && !frame_rate_judders(30, 1, 60.0f) && !frame_rate_judders(120, 1, 0.0f));
    CHECK(launch_environment(fresh, "").size() > 0);
    CHECK(value("OT_PAD_STICK") == "right" && value("OT_BUTTON_ICONS") == "off");
    {   // Button icons is Arcade Mode's alone; [Gamepad] ClassicButtonIcons=1 gives Classic Mode and Split Screen them too
        const auto icons_of = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_BUTTON_ICONS") return text;
            }
            return std::string("<absent>");
        };
        Settings classic = default_settings(), arcade = classic, split = classic;
        arcade.arcade_start = true;
        split.arcade_start = split.split_start = true;
        CHECK(icons_of(classic) == "off" && icons_of(arcade) == "auto" && icons_of(split) == "off");
        IniFile file;
        write_settings(file, classic);
        CHECK(file.get_int("Gamepad", "ClassicButtonIcons", -1) == 0 && !read_settings(IniFile::parse("")).classic_button_icons);
        file.set("Gamepad", "ClassicButtonIcons", "1");
        classic = read_settings(file);
        split.classic_button_icons = true;
        CHECK(classic.classic_button_icons && icons_of(classic) == "auto" && icons_of(split) == "auto");
    }
    {   // the Menu Back button: B / circle by default, also for a file without the key; no preset touches it
        const auto back_of = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_MENU_BACK") {
                    return text;
                }
            }
            return std::string();
        };
        Settings original = read_settings(IniFile::parse("[Gamepad]\nMenuBack=1\n"));
        CHECK(read_settings(IniFile{}).menu_back == 0 && default_settings().menu_back == 0 && read_settings(IniFile::parse("[Gamepad]\nMenuBack=7\n")).menu_back == 0);
        CHECK(original.menu_back == 1 && back_of(original) == "north" && back_of(default_settings()) == "east");
        for (int preset = 0; preset < kPresetCount; ++preset) {
            apply_preset(original, preset);
            CHECK(original.menu_back == 1 && preset_of(original, false) == preset);
        }
        IniFile file;
        write_settings(file, original);
        CHECK(read_settings(file).menu_back == 1);
    }
    {   // the camera stick: on by default (also for a file without the key), the stick that does not move the skater, sensitivity and invert
        const Settings blank = read_settings(IniFile{});
        CHECK(blank.camera_stick && blank.camera_mode == 0 && blank.camera_sensitivity == 5 && !blank.camera_invert_x && !blank.camera_invert_y);
        const auto env_of = [](const Settings& s, const char* name) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == name) {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        Settings c = default_settings();
        CHECK(env_of(c, "OT_FREELOOK") == "spring" && env_of(c, "OT_FREELOOK_STICK") == "right" && env_of(c, "OT_FREELOOK_SENS") == "5" && env_of(c, "OT_FREELOOK_INVERT").empty());
        c.movement_stick = MovementStick::Right;
        c.camera_sensitivity = 9;
        c.camera_invert_y = true;
        CHECK(env_of(c, "OT_FREELOOK_STICK") == "left" && env_of(c, "OT_FREELOOK_SENS") == "9" && env_of(c, "OT_FREELOOK_INVERT") == "y");
        c.camera_invert_x = true;
        CHECK(env_of(c, "OT_FREELOOK_INVERT") == "xy");
        c.movement_stick = MovementStick::None;
        CHECK(env_of(c, "OT_FREELOOK_STICK") == "right");
        c.camera_mode = 1;
        CHECK(env_of(c, "OT_FREELOOK") == "stay");
        IniFile file;
        write_settings(file, c);
        const Settings back = read_settings(file);
        CHECK(back.camera_stick && back.camera_mode == 1 && back.camera_sensitivity == 9 && back.camera_invert_x && back.camera_invert_y);
        c.camera_stick = false;
        CHECK(env_of(c, "OT_FREELOOK").empty() && env_of(c, "OT_FREELOOK_SENS").empty() && env_of(c, "OT_FREELOOK_INVERT").empty());
    }
    CHECK(value("OT_INTERNAL_RESOLUTION") == "window");
    CHECK(value("OT_WINDOW_SIZE") != "<absent>");
    Settings automatic;
    CHECK(launch_environment(automatic, "")[1].second.empty());   // automatic size: OT_WINDOW_SIZE is unset (opentony.exe's OT_WINDOW_SCALE=auto applies)

    // the enhanced defaults of a new file, and what each reaches the game as
    const Settings enhanced = default_settings();
    CHECK(enhanced.aspect == 0 && !enhanced.fov_fixed && !enhanced.use_psx_textures && enhanced.psx_colour && enhanced.fog_distance == kFogOffDistance && enhanced.texture_filter == 1 &&
          enhanced.internal_resolution == 2 && enhanced.msaa == 2 && enhanced.supersample == 100 && preset_of(enhanced) == 0 && enhanced.scaling == 0 && enhanced.autokick == 2 && enhanced.play_movies && enhanced.night_lights && enhanced.vibration == 1 && !enhanced.quick_start &&
          enhanced.music_now_playing && !enhanced.grind_meter && enhanced.frame_rate == 60 && enhanced.vsync == 0);
    Settings game = enhanced;
    game.aspect = 2;
    game.fog_distance = kFogOffDistance;
    game.internal_resolution = 1;   // PC: the output looks exist at the original sizes only
    game.msaa = 8;
    game.scaling = 1;
    game.autokick = 2;
    game.vibration = 0;
    game.unlock_cheats = game.unlock_movies = true;
    game.last_camera = 1;   // [Game] LastCamera's Default far 
    game.music_level = 3;
    game.quick_start = true;
    game.quick_level = 12;
    game.quick_skater = 19;
    game.quick_mode = 1;
    game.quick_look = 3;
    game.time_of_day = 3;
    game.weather = 2;
    game.show_fps = true;
    game.hide_hud = true;
    game.directinput_pads = true;
    game.grind_meter = true;
    game.game_dir = "C:\\Games\\THPS2";
    const auto genv = launch_environment(game, "C:\\Games\\THPS2\\Screenshots");
    auto gvalue = [&genv](const char* name) {
        for (const auto& [key, text] : genv) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    CHECK(gvalue("OT_ASPECT") == "16:9" && gvalue("OT_HUD") == "<absent>" && gvalue("OT_FOG_DISTANCE") == "off" && gvalue("OT_INTERNAL_RESOLUTION") == "pc");
    CHECK(gvalue("SDL_JOYSTICK_DIRECTINPUT").empty());   // on: unset, SDL's default
    CHECK(gvalue("OT_MSAA") == "8" && gvalue("OT_SCALING") == "sharp" && gvalue("OT_AUTOKICK") == "2" && gvalue("OT_VIBRATION") == "0");
    CHECK(gvalue("OT_UNLOCK") == "cheats,movies" && gvalue("OT_QUICK_START") == "12,19" && gvalue("OT_FPS").empty() && gvalue("OT_PSX_COLOR") == "1");
    CHECK(gvalue("OT_QUICK_MODE") == "single" && gvalue("OT_QUICK_LOOK") == "3" && gvalue("OT_HIDE_HUD") == "1" && gvalue("OT_GRIND_METER") == "1");
    CHECK(gvalue("OT_SCREENSHOTS") == "C:\\Games\\THPS2\\Screenshots");
    CHECK(gvalue("OT_HUD_HIDE").empty());   // every element on by default
    {
        Settings until = game;   // Autokick "On until stopped" (2) is the game's OT_AUTOKICK=2
        until.autokick = 2;
        bool found = false;
        for (const auto& [key, text] : launch_environment(until, "C:\\Games\\THPS2\\Screenshots")) {
            found = found || (key == "OT_AUTOKICK" && text == "2");
        }
        CHECK(found);
    }
    {
        Settings parts = game;   // the HUD's master switch hides the FPS counter; each element on its own
        parts.hide_hud = false;
        parts.hud_clock = false;
        parts.hud_manual_meter = false;
        parts.hud_switch_icon = false;
        std::string fps, hidden;
        for (const auto& [key, text] : launch_environment(parts, "")) {
            fps = key == "OT_FPS" ? text : fps;
            hidden = key == "OT_HUD_HIDE" ? text : hidden;
        }
        CHECK(fps == "1" && hidden == "clock,switch,manual");
        IniFile parts_file;
        write_settings(parts_file, parts);
        const Settings parts_back = read_settings(parts_file);
        CHECK(parts_back.hud_score && !parts_back.hud_clock && !parts_back.hud_switch_icon && parts_back.hud_trick_string && !parts_back.hud_manual_meter);
        const Settings fresh_parts = default_settings();
        CHECK(fresh_parts.hud_score && fresh_parts.hud_clock && fresh_parts.hud_switch_icon && fresh_parts.hud_trick_string && fresh_parts.hud_manual_meter);
    }
    CHECK(gvalue("OT_VEHICLE_SOUND_FIX") == "1" && gvalue("OT_RETAIL_FIXES") == "1");
    CHECK(gvalue("OT_PARK_UNLIMITED") == "1");
    CHECK(gvalue("OT_TRICK_TIPS") == "0");   // trick tips off by default (Display > HUD)
    CHECK(gvalue("OT_NEW_GAP") == "1");   // the NEW GAP! message on by default (Display > HUD)
    {
        Settings quiet = game;
        quiet.new_gap_message = false;
        std::string gap = "<absent>";
        for (const auto& [key, text] : launch_environment(quiet, "")) {
            gap = key == "OT_NEW_GAP" ? text : gap;
        }
        CHECK(gap.empty());
        IniFile quiet_file;
        write_settings(quiet_file, quiet);
        CHECK(!read_settings(quiet_file).new_gap_message && default_settings().new_gap_message);
    }
    CHECK(gvalue("OT_TROPHY_POPUPS") == "1" && gvalue("OT_TROPHY_SOUND") == "1");   // the trophy card and its chime on by default (Display > HUD)
    for (const bool popups : {false, true}) {   // each off on its own, and no chime without the card
        Settings quiet = game;
        quiet.trophy_popups = popups;
        quiet.trophy_sound = !popups;
        std::string card = "<absent>", sound = "<absent>";
        for (const auto& [key, text] : launch_environment(quiet, "")) {
            card = key == "OT_TROPHY_POPUPS" ? text : card;
            sound = key == "OT_TROPHY_SOUND" ? text : sound;
        }
        CHECK(card == (popups ? "1" : "") && sound.empty());
        IniFile quiet_file;
        write_settings(quiet_file, quiet);
        const Settings back = read_settings(quiet_file);
        CHECK(back.trophy_popups == popups && back.trophy_sound == !popups);
    }
    CHECK(default_settings().trophy_popups && default_settings().trophy_sound);
    CHECK(gvalue("OT_CAMERA_VIEWS") == "6");   // the six cameras by default
    CHECK(gvalue("OT_REMEMBER_CAMERA") == "1");   // the game writes [Game] LastCamera 
    {
        // a single-screen launch starts on the camera last used and has the game write the next; Classic turns High, Low and Wide into Default close; a Split Screen
        // the game's first camera and nothing written
        auto camera_env = [](const Settings& s) {
            std::string camera = "<absent>", file = "<absent>", views = "<absent>";
            for (const auto& [key, value] : launch_environment(s, "")) {
                camera = key == "OT_CAMERA" ? value : camera;
                file = key == "OT_REMEMBER_CAMERA" ? value : file;
                views = key == "OT_CAMERA_VIEWS" ? value : views;
            }
            return camera + "|" + file + "|" + views;
        };
        Settings one = game;
        one.last_camera = 3;   // Low
        CHECK(camera_env(one) == "4|1|6");
        one.last_camera = 5;   // First person
        CHECK(camera_env(one) == "6|1|6");
        one.last_camera = 0;
        CHECK(camera_env(one) == "|1|6");
        one.camera_views = 0;   // Classic: High, Low, Wide start on Default close; far is kept
        one.last_camera = 2;
        CHECK(camera_env(one) == "|1|" && start_camera(one) == 0);
        one.last_camera = 4;
        CHECK(start_camera(one) == 0);
        one.last_camera = 5;
        CHECK(start_camera(one) == 0);
        one.last_camera = 1;
        CHECK(camera_env(one) == "2|1|");
        Settings split = game;
        split.last_camera = 4;
        split.split_start = true;   // a Split Screen keeps its own cameras
        CHECK(camera_env(split) == "||6" && start_camera(split) == 0);
        Settings arcade = game;
        arcade.last_camera = 4;
        arcade.quick_start = false;
        arcade.arcade_start = true;   // Arcade is single-screen
        CHECK(camera_env(arcade) == "5|1|6");
        // the old Saves\camera.txt as the game wrote it (taken once into LastCamera); anything else is Default close
        CHECK(parse_camera_file("3\r\n") == 3 && parse_camera_file("4") == 4 && parse_camera_file(" 1 \n") == 1 && parse_camera_file("0\r\n") == 0);
        CHECK(parse_camera_file("") == 0 && parse_camera_file("5\r\n") == 0 && parse_camera_file("-1") == 0 && parse_camera_file("12") == 0 && parse_camera_file("x") == 0);
        // an old file's box, off or on, is not read, and goes nowhere
        IniFile remember_file = IniFile::parse("[Game]\nRememberCamera=0\nCameraViews=0\nLastCamera=1\n");
        CHECK(camera_env(read_settings(remember_file)) == "2|1|");
        write_settings(remember_file, one);
        CHECK(read_settings(remember_file).last_camera == 1 && remember_file.get_int("Game", "LastCamera", -1) == 1);   // the camera as the game writes it
        CHECK(read_settings(IniFile::parse("[Game]\nLastCamera=4\n")).last_camera == 4 && read_settings(IniFile::parse("[Game]\nLastCamera=9\n")).last_camera == 5);
        CHECK(read_settings(IniFile::parse("[Game]\n")).last_camera == 0);
        {
            Settings two = game;
            two.camera_views = 0;
            two.trick_tips = true;
            std::string views, tips;
            for (const auto& [key, value] : launch_environment(two, "")) {
                views = key == "OT_CAMERA_VIEWS" ? value : views;
                tips = key == "OT_TRICK_TIPS" ? value : tips;
            }
            CHECK(views.empty() && tips == "1");
        }
    }
    CHECK(gvalue("OT_CAMERA") == "2" && gvalue("OT_MUSIC_LEVEL") == "3" && gvalue("OT_SFX_LEVEL") == "10" && default_settings().music_level == 5);
    CHECK(launch_environment(enhanced, "")[0].first == "OT_WINDOW_MODE" && launch_environment(enhanced, "")[1].first == "OT_WINDOW_SIZE");
    {
        // screenshots are always on: an old file's Screenshots=0 is not read, and the folder is always passed on
        const Settings old = read_settings(IniFile::parse("[Game]\nScreenshots=0\n"));
        int passed = 0;
        for (const auto& [key, text] : launch_environment(old, "C:\\Games\\THPS2\\Screenshots")) {
            if (key == "OT_SCREENSHOTS") {
                passed += text == "C:\\Games\\THPS2\\Screenshots" ? 1 : 100;
            }
        }
        CHECK(passed == 1);
        const auto plain = launch_environment(enhanced, "");
        for (const auto& [key, text] : plain) {
            if (key == "OT_QUICK_START" || key == "OT_QUICK_MODE" || key == "OT_QUICK_LOOK" || key == "OT_UNLOCK" || key == "OT_FPS" || key == "OT_CAMERA" || key == "OT_HIDE_HUD" || key == "OT_GRIND_METER" ||
                key == "OT_QUICK_WAIT") {
                CHECK(text.empty());   // off: unset, so nothing of an earlier run leaks
            }
        }
    }
    // the quick start's four buttons: the mode word (the speed run's 100% switch is gone: OT_SPEED_RUN_CASH is never sent)
    {
        const auto env_of = [](const Settings& s, const char* name) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == name) {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        Settings quick = enhanced;
        quick.quick_start = true;
        quick.quick_level = 0;
        quick.quick_mode = 0;
        CHECK(env_of(quick, "OT_QUICK_MODE").empty() && env_of(quick, "OT_SPEED_RUN_CASH") == "<absent>" && env_of(quick, "OT_QUICK_WAIT").empty());
        quick.quick_mode = 1;   // a single session's rules screen waits for PLAY, as a competition's does
        CHECK(env_of(quick, "OT_QUICK_MODE") == "single" && env_of(quick, "OT_QUICK_WAIT") == "1");
        quick.quick_mode = 2;
        CHECK(env_of(quick, "OT_QUICK_MODE") == "speedrun" && env_of(quick, "OT_SPEED_RUN_CASH") == "<absent>" && env_of(quick, "OT_QUICK_WAIT").empty());
        quick.quick_mode = 3;
        quick.ground_mist = quick.glow = false;   // the effects on by default; the strings below are without them
        CHECK(env_of(quick, "OT_QUICK_MODE") == "competition" && env_of(quick, "OT_QUICK_WAIT") == "1");
        // the dropdowns' Default and a clear sky are sent as the level's own (the hotkeys need the atmosphere on, 2026-12-20)
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=own,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        quick.time_of_day = 4;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=23.5,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        quick.time_of_day = 3;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=19.0,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        quick.time_of_day = 1;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=6.0,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        // E9: ground mist adds its field only when ticked, and only to a weather that is sent
        quick.ground_mist = true;
        quick.ground_mist_strength = 40;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=6.0,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40");
        quick.ground_mist_strength = 5;
        CHECK(env_of(quick, "OT_ATMOSPHERE").ends_with(",mist=0.05"));
        quick.ground_mist_strength = 100;
        CHECK(env_of(quick, "OT_ATMOSPHERE").ends_with(",mist=1.00"));
        quick.time_of_day = 0;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=own,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");   // no mist at Default: the game's own picture
        quick.ground_mist = false;
        // the weather's settings are fixed (the Advanced tab was taken out, 2026-12-06), the same with every weather; no weather sound
        for (const char* name : {"overcast", "rain", "snow", "sunny"}) {
            quick.weather = name == std::string("overcast") ? 1 : name == std::string("rain") ? 2 : name == std::string("snow") ? 3 : 4;
            CHECK(env_of(quick, "OT_ATMOSPHERE") == std::string("hour=own,weather=") + name + ",intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        }
        quick.weather = 2;
        {   // the lit textures' overrides file (W4): handed over with an atmosphere or the glow, never without one
            const std::string lit = "C:\\Games\\THPS2\\Config\\Atmosphere\\lit_textures.txt";
            const auto with_lit = [&](const Settings& value) {
                for (const auto& [key, text] : launch_environment(value, "", 0, "", "", "", "", lit)) {
                    if (key == "OT_LIT_TEXTURES") {
                        return text;
                    }
                }
                return std::string("(missing)");
            };
            CHECK(with_lit(quick) == lit);
            Settings plain = quick;
            plain.weather = 0;
            plain.glow = false;
            CHECK(with_lit(plain) == lit);   // the level's own time and a clear sky is an atmosphere too (the hotkeys, 2026-12-20); the lit textures act only at an hour set
        }
        quick.quick_start = false;
        CHECK(env_of(quick, "OT_ATMOSPHERE").rfind("hour=own,weather=rain,", 0) == 0);   // Career (PLAY) takes it too, from 2026-12-07
        CHECK(env_of(quick, "OT_ARCADE").empty());
        {
            // the Arcade tile: OT_ARCADE, no quick start (the game reads the skater and sky from the file), Career's sky not sent, the fixed weather values and the mist always
            Settings arcade = quick;
            arcade.arcade_start = true;
            arcade.time_of_day = kDayToNight;
            arcade.ground_mist = true;
            arcade.ground_mist_strength = 40;
            CHECK(env_of(arcade, "OT_ARCADE") == "1");
            CHECK(env_of(arcade, "OT_QUICK_START").empty() && env_of(arcade, "OT_QUICK_MODE").empty());
            CHECK(env_of(arcade, "OT_ATMOSPHERE") == "hour=own,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40");
            arcade.glow = false;
            bool lit = false;   // the lit textures always (the home's sky is the game's, so the launcher cannot tell whether it is plain)
            for (const auto& [key, text] : launch_environment(arcade, "", 0, "", "", "", "", "lit.txt")) {
                lit = lit || (key == "OT_LIT_TEXTURES" && text == "lit.txt");
            }
            CHECK(lit);
            arcade.split_start = true;   // a Split Screen is never Arcade
            CHECK(env_of(arcade, "OT_ARCADE").empty());
        }
        {
            // Arcade's keys: [Arcade] read and written, and taken again from the file after a run
            IniFile ini;
            Settings a;
            a.arcade_time_of_day = 2;
            a.arcade_weather = 3;
            a.arcade_shuffle_weather = true;
            a.arcade_shuffle_style = a.split_players[1].shuffle_style = true;
            a.quick_skater = 5;
            a.arcade_decks[5] = 6;
            a.arcade_decks[14] = 12;
            a.arcade_trucks[5] = 2;
            a.arcade_ride = "bmx";   // a word of a newer version: kept
            a.arcade_kart_paint = "pink";
            write_settings(ini, a);
            CHECK(ini.get_string("Arcade", "Ride") == "bmx" && ini.get_string("Arcade", "KartPaint") == "pink");
            CHECK(ini.get_string("Arcade", "Decks") == "0,0,0,0,0,6,0,0,0,0,0,0,0,0,12,0,0,0,0,0" && ini.get_string("Arcade", "Trucks") == "1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1");
            CHECK(std::string(skater_deck_name(5, 6)) == "Boombox" && std::string(skater_deck_name(14, 12)) == "Team Silhouette" && skater_deck_count(14) == 20 && skater_deck_count(5) == 8);
            CHECK(ini.get_int("Arcade", "TimeOfDay", -1) == 2 && ini.get_int("Arcade", "Weather", -1) == 3 && ini.get_bool("Arcade", "ShuffleWeather", false));
            const Settings back = read_settings(ini);
            CHECK(back.arcade_time_of_day == 2 && back.arcade_weather == 3 && back.arcade_shuffle_weather && !back.arcade_shuffle_time_of_day);
            CHECK(back.arcade_shuffle_style && back.split_players[1].shuffle_style && !back.split_players[0].shuffle_style);
            Settings stale;
            stale.time_of_day = 4;
            copy_arcade_keys(stale, back);
            CHECK(stale.arcade_shuffle_style && stale.quick_skater == 5 && stale.arcade_time_of_day == 2 && stale.time_of_day == 4);
            CHECK(stale.arcade_ride == "bmx" && stale.arcade_kart_paint == "pink" && read_settings(IniFile{}).arcade_ride == "skater" && read_settings(IniFile{}).arcade_kart_paint == "cream");
            CHECK(back.arcade_decks == a.arcade_decks && back.arcade_trucks == a.arcade_trucks && stale.arcade_decks[14] == 12 && stale.arcade_trucks[5] == 2);
            CHECK(Settings{}.arcade_time_of_day == kRealTimeOfDay && Settings{}.arcade_weather == 4 && Settings{}.show_reminders && Settings{}.upscale_reminder_off.empty());   // a new file: Real Time, Clear, as the game's default
        }
        {
            Settings s = default_settings();
            // the Stats row's text
            CHECK(arcade_stats_summary(s) == "Maxed Stats");
            s.arcade_deck_premium.fill(0);
            CHECK(arcade_stats_summary(s) == "Maxed Stats, no deck bonus");
            s.arcade_stats[4][2] = 7;
            s.arcade_deck_premium.fill(1);
            CHECK(arcade_stats_summary(s) == "Custom");
            s.arcade_vanilla_stats[0] = 1;
            CHECK(arcade_stats_summary(s) == "Original");
        }
        {
            // Arcade's stats: all 10 and the deck bonus on by default; per skater, kept through the file; vanilla plays the skater row's base stats
            const Settings d;
            CHECK(arcade_skater_stats(d, 7)[0] == 10 && d.arcade_deck_premium[7] == 1 && d.arcade_vanilla_stats[7] == 0);
            IniFile ini;
            Settings a;
            a.arcade_stats[3] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10};
            a.arcade_vanilla_stats[0] = 1;
            a.arcade_deck_premium[3] = 0;
            write_settings(ini, a);
            CHECK(ini.get_string("Arcade", "Stats").substr(0, 44) == "AAAAAAAAAA,AAAAAAAAAA,AAAAAAAAAA,012345678A,");
            const Settings back = read_settings(ini);
            CHECK(back.arcade_stats == a.arcade_stats && back.arcade_vanilla_stats == a.arcade_vanilla_stats && back.arcade_deck_premium == a.arcade_deck_premium);
            CHECK(arcade_skater_stats(back, 0) == vanilla_stats(0) && vanilla_stats(0)[4] == 8 && arcade_skater_stats(back, 3)[9] == 10);
            CHECK(arcade_stats_values("garbage,AAAAAAAA0")[1] == arcade_max_stats()[1]);   // a malformed group keeps the default
        }
        {
            Settings career = quick;
            career.time_of_day = kDayToNight;
            career.quick_mode = 2;   // Fast Cycle's day is two minutes, as Arcade's
            CHECK(env_of(career, "OT_ATMOSPHERE").find(",day=120,") != std::string::npos);
            career.time_of_day = kRealTimeOfDay;   // Real Time: the PC's clock
            CHECK(env_of(career, "OT_ATMOSPHERE").rfind("hour=clock,", 0) == 0);
        }
        quick.quick_start = true;
        quick.time_of_day = 0;
        quick.weather = 0;
        CHECK(time_of_day_hour(0) < 0.0f && time_of_day_hour(2) == 12.5f && time_of_day_hour(99) < 0.0f);
        // Day to Night: Morning's hour, the passing and the day length in seconds (a countdown's own length wins in the game)
        CHECK(time_of_day_hour(kDayToNight) == 6.0f && std::string(kTimeOfDayNames[kDayToNight]) == "Fast Cycle");
        quick.time_of_day = kDayToNight;
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=6.0,weather=clear,pass=day,day=120,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        const int mode_was = quick.quick_mode;
        quick.quick_mode = 2;   // a Goals Speed Run's day is two minutes whatever the day length
        CHECK(env_of(quick, "OT_ATMOSPHERE") == "hour=6.0,weather=clear,pass=day,day=120,intensity=0.4,wind=0.0,wet=0.6,cover=0.6");
        quick.quick_mode = mode_was;
        quick.time_of_day = 0;
        // the speed run's levels: the five with goals of their own
        int levels = 0;
        for (int level = 0; level < 13; ++level) {
            levels += speed_run_level(level) ? 1 : 0;
        }
        CHECK(levels == 5 && speed_run_level(0) && speed_run_level(1) && speed_run_level(3) && speed_run_level(4) && speed_run_level(6));
        CHECK(!speed_run_level(2) && !speed_run_level(5) && !speed_run_level(7) && !speed_run_level(12) && !speed_run_level(13));
        // the boards' speed run levels: those, and THPS1's goal levels (rows 0,1,2,4,5,7 at 14 + row), not its contests
        CHECK(board_speed_run_level(0) && !board_speed_run_level(2) && !board_speed_run_level(13));
        CHECK(board_speed_run_level(14) && board_speed_run_level(15) && board_speed_run_level(16) && board_speed_run_level(18) && board_speed_run_level(19) && board_speed_run_level(21));
        CHECK(!board_speed_run_level(17) && !board_speed_run_level(20) && !board_speed_run_level(22));
        CHECK(board_speed_run_level(23) && board_speed_run_level(24) && board_speed_run_level(26) && board_speed_run_level(27) && board_speed_run_level(29));
        CHECK(!board_speed_run_level(25) && !board_speed_run_level(28) && !board_speed_run_level(30) && !board_speed_run_level(31) && !board_speed_run_level(32));
    }
    // the in-level HUD's layout: anchored and sized Auto by default (the game's size up to 1080 lines, smaller beyond), a size or a margin of the player's
    CHECK(enhanced.hud_size == 0 && enhanced.hud_margin == 0);
    CHECK(auto_hud_size(0) == 100 && auto_hud_size(720) == 100 && auto_hud_size(1080) == 100 && auto_hud_size(1440) == 85 && auto_hud_size(2160) == 70 && auto_hud_size(4320) == 70);
    {
        const auto hud_value = [](const Settings& s, const char* name, int display_height) {
            for (const auto& [key, text] : launch_environment(s, "", display_height)) {
                if (key == name) {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        CHECK(hud_value(enhanced, "OT_HUD_ANCHOR", 0) == "1" && hud_value(enhanced, "OT_HUD_SCALE", 0) == "100" && hud_value(enhanced, "OT_HUD_MARGIN", 0) == "0");
        CHECK(hud_value(enhanced, "OT_HUD_SCALE", 2160) == "70");   // Auto: the display's height when the window's size is not set
        Settings sized = enhanced;
        sized.resolution_x = 1920;
        sized.resolution_y = 1080;
        CHECK(hud_value(sized, "OT_HUD_SCALE", 2160) == "100");     // ... the set window's when it is
        sized.hud_size = 80;
        sized.hud_margin = 5;
        CHECK(hud_value(sized, "OT_HUD_ANCHOR", 0) == "1" && hud_value(sized, "OT_HUD_SCALE", 2160) == "80" && hud_value(sized, "OT_HUD_MARGIN", 0) == "5");
        sized.hud_size = 500;
        sized.hud_margin = 90;
        CHECK(hud_value(sized, "OT_HUD_SCALE", 0) == std::to_string(kHudSizeMax) && hud_value(sized, "OT_HUD_MARGIN", 0) == std::to_string(kHudMarginMax));
        IniFile hud_file;
        write_settings(hud_file, sized);
        const Settings hud_back = read_settings(hud_file);
        CHECK(hud_back.hud_size == kHudSizeMax && hud_back.hud_margin == kHudMarginMax);
        CHECK(read_settings(IniFile::parse("[Window]\nHudSize=10\n")).hud_size == kHudSizeMin);   // an old file: the defaults
        // the field of view: Hor+ unless FovFixed is set by hand; the older FovAdjust (an Original preset saved it off) is not read
        CHECK(hud_value(sized, "OT_FOV", 0) == "adjust");
        sized.fov_fixed = true;
        CHECK(hud_value(sized, "OT_FOV", 0) == "fixed");
        IniFile fov_file;
        write_settings(fov_file, sized);
        CHECK(read_settings(fov_file).fov_fixed && !read_settings(IniFile::parse("[Window]\nFovAdjust=0\n")).fov_fixed);
    }
    // the options survive a save and a load; a file from before they did anything gets the new defaults for the three that changed meaning
    IniFile saved;
    write_settings(saved, game);
    const Settings reloaded = read_settings(saved);
    CHECK(reloaded.aspect == 2 && reloaded.msaa == 8 && reloaded.scaling == 1 && reloaded.autokick == 2 && reloaded.vibration == 0);
    // the file keeps Autokick's old numbers: 3 on until stopped, 2 the removed "Game setting" (on)
    CHECK(read_settings(IniFile::parse("[Game]\nAutokick=2\n")).autokick == 1 && read_settings(IniFile::parse("[Game]\nAutokick=3\n")).autokick == 2);
    // the stretched 4:3 (Aspect=5) is no longer offered: an older file's is Auto, and the game is told the window's shape
    const Settings old_stretch = read_settings(IniFile::parse("[Window]\nAspect=5\n"));
    const auto old_env = launch_environment(old_stretch, "");
    CHECK(old_stretch.aspect == 0 &&
          std::any_of(old_env.begin(), old_env.end(), [](const auto& entry) { return entry.first == "OT_ASPECT" && entry.second == "window"; }));
    CHECK(reloaded.unlock_cheats && reloaded.unlock_movies && !reloaded.quick_start && reloaded.quick_level == 12 && reloaded.quick_skater == 19 &&
          reloaded.quick_mode == 1 && reloaded.quick_look == 3);
    CHECK(reloaded.time_of_day == 3 && reloaded.weather == 2 && default_settings().time_of_day == 0 && default_settings().weather == 0);
    CHECK(read_settings(IniFile::parse("[Atmosphere]\nTimeOfDay=99\nWeather=-4\n")).time_of_day == 6 && read_settings(IniFile::parse("[Atmosphere]\nWeather=-4\n")).weather == 0);
    // the created skaters A..C are Quick Start choices that keep (2026-12-05); the fourth (16) is never offered and becomes Tony; one look each; files written with the
    // old names read them as the new
    CHECK(read_settings(IniFile::parse("[Game]\nQuickSkater=14\n")).quick_skater == 14 && read_settings(IniFile::parse("[Game]\nQuickSkater=16\n")).quick_skater == 0);
    CHECK(skater_style_count(13) == 1 && std::string(kSkaterNames[13]) == "Custom Skater A" && std::string(kSkaterNames[15]) == "Custom Skater C");
    CHECK(opentony::scores::current_skater_name("Custom Skater 2") == "Custom Skater B" && opentony::scores::current_skater_name("Tony Hawk") == "Tony Hawk");
    // the Shuffle boxes: stored, off by default; each pick is in range, never the fourth created skater or Default, and every choice turns up; the boxes that are off keep the choice
    {
        Settings boxes = default_settings();
        CHECK(!boxes.shuffle_level && !boxes.shuffle_skater && !boxes.shuffle_time_of_day && !boxes.shuffle_weather);
        boxes.shuffle_level = boxes.shuffle_skater = boxes.shuffle_time_of_day = boxes.shuffle_weather = true;
        IniFile box_file;
        write_settings(box_file, boxes);
        const Settings box_back = read_settings(box_file);
        CHECK(box_back.shuffle_level && box_back.shuffle_skater && box_back.shuffle_time_of_day && box_back.shuffle_weather);
        bool seen_skater[kSkaterNames.size()] = {};
        bool seen_level[kLevelNames.size()] = {};
        bool seen_hour[kTimeOfDayNames.size()] = {};
        bool seen_weather[kWeatherNames.size()] = {};
        bool picks_ok = true;
        for (std::uint32_t k = 0; k < 2000; ++k) {
            Settings pick = boxes;
            shuffle_quick_start(pick, k * 2654435761u);
            picks_ok = picks_ok && quick_skater_offered(pick.quick_skater) && pick.quick_look >= 0 && pick.quick_look < skater_style_count(pick.quick_skater) &&
                       pick.time_of_day >= 0 && pick.time_of_day <= kRealTimeOfDay && pick.weather >= 1 && pick.weather < static_cast<int>(kWeatherNames.size()) && pick.quick_level >= 0 && pick.quick_level <= 12;
            seen_skater[pick.quick_skater] = seen_hour[pick.time_of_day] = seen_weather[pick.weather] = seen_level[pick.quick_level] = true;
        }
        CHECK(picks_ok);
        for (bool seen : seen_hour) {
            CHECK(seen);   // Default and Day to Night too
        }
        CHECK(!seen_weather[0]);   // never Default (off)
        for (std::size_t w = 1; w < kWeatherNames.size(); ++w) {
            CHECK(seen_weather[w]);
        }
        for (bool seen : seen_level) {
            CHECK(seen);
        }
        // a Goals Speed Run picks only a level with goals of its own
        bool speed_ok = true;
        for (std::uint32_t k = 0; k < 500; ++k) {
            Settings pick = boxes;
            pick.quick_mode = 2;
            shuffle_quick_start(pick, k * 40503u + 7u);
            speed_ok = speed_ok && speed_run_level(pick.quick_level);
        }
        CHECK(speed_ok);
        for (int k = 0; k < static_cast<int>(kSkaterNames.size()); ++k) {
            CHECK(seen_skater[k] == quick_skater_offered(k));   // the created skaters A..C too, never the fourth (16)
        }
        Settings kept = default_settings();
        kept.quick_level = 4;
        kept.quick_skater = 5;
        kept.time_of_day = 2;
        shuffle_quick_start(kept, 12345u);
        CHECK(kept.quick_level == 4 && kept.quick_skater == 5 && kept.time_of_day == 2 && kept.weather == 0);
    }
    CHECK(reloaded.hide_hud && !default_settings().hide_hud);
    CHECK(reloaded.directinput_pads && !default_settings().directinput_pads);
    {
        bool off = false;   // off by default: its device scan can hold the start for 20 s
        for (const auto& [key, text] : launch_environment(default_settings(), "")) {
            off = off || (key == "SDL_JOYSTICK_DIRECTINPUT" && text == "0");
        }
        CHECK(off);
    }
    CHECK(reloaded.grind_meter && !default_settings().grind_meter);
    // debug mode: off by default, stored in [Launcher], and the only thing that sets OPENTONY_DEBUG (opentony.exe keeps every run and dumps textures only then)
    {
        const auto debug_value = [](const Settings& s) {
            for (const auto& [key, value] : launch_environment(s, "", 1080, "")) {
                if (key == "OPENTONY_DEBUG") {
                    return value;
                }
            }
            return std::string("(unset)");
        };
        Settings on = default_settings();
        on.debug_mode = true;
        IniFile file;
        write_settings(file, on);
        CHECK(!default_settings().debug_mode && debug_value(default_settings()).empty() && debug_value(on) == "1");
        CHECK(read_settings(file).debug_mode && !read_settings(IniFile::parse("[Launcher]\n")).debug_mode);
    }
    // the update notice: the check is on for a new file or an old one without the key, and the player's choice and the version they dismissed survive a save
    {
        CHECK(default_settings().check_updates && default_settings().skipped_update.empty());
        CHECK(read_settings(IniFile::parse("[Launcher]\n")).check_updates && read_settings(IniFile{}).check_updates);
        Settings chosen = default_settings();
        chosen.check_updates = false;
        chosen.skipped_update = "v0.8";
        IniFile file;
        write_settings(file, chosen);
        const Settings back = read_settings(IniFile::parse(file.text()));
        CHECK(!back.check_updates && back.skipped_update == "v0.8");
        CHECK(read_settings(IniFile::parse("[Launcher]\nCheckForUpdates=1\n")).check_updates && !read_settings(IniFile::parse("[Launcher]\nCheckForUpdates=0\n")).check_updates);
    }
    // the Stats page's units: metric for a new file or one without the key, imperial remembered
    {
        CHECK(!default_settings().stats_imperial && !read_settings(IniFile::parse("[Launcher]\n")).stats_imperial);
        Settings chosen = default_settings();
        chosen.stats_imperial = true;
        IniFile file;
        write_settings(file, chosen);
        CHECK(file.get_string("Launcher", "StatsUnits", "") == "imperial" && read_settings(IniFile::parse(file.text())).stats_imperial);
        CHECK(!read_settings(IniFile::parse("[Launcher]\nStatsUnits=metric\n")).stats_imperial && !read_settings(IniFile::parse("[Launcher]\nStatsUnits=junk\n")).stats_imperial);
    }
    // Console mode: off for a new file; the last mode and the System tab's "Start in console mode" both remembered
    {
        CHECK(!default_settings().console_mode && !default_settings().start_in_console);
        CHECK(!read_settings(IniFile::parse("[Launcher]\n")).console_mode && !read_settings(IniFile::parse("[Launcher]\n")).start_in_console);
        Settings chosen = default_settings();
        chosen.console_mode = true;
        chosen.start_in_console = true;
        IniFile file;
        write_settings(file, chosen);
        const Settings back = read_settings(IniFile::parse(file.text()));
        CHECK(back.console_mode && back.start_in_console);
        CHECK(file.get_bool("Launcher", "ConsoleMode", false) && file.get_bool("Launcher", "StartInConsole", false));
        CHECK(!read_settings(IniFile::parse("[Launcher]\nConsoleMode=0\nStartInConsole=0\n")).console_mode);
    }
    // score initials: three of A to Z or a space, upper-cased; anything else is empty and the variable stays set-but-empty so nothing leaks between runs
    {
        CHECK(normalize_initials("afc") == "AFC" && normalize_initials("A C") == "A C" && normalize_initials("AB ") == "AB " && normalize_initials("\"AB \"") == "AB ");
        CHECK(normalize_initials("").empty() && normalize_initials("AB").empty() && normalize_initials("ABCD").empty() && normalize_initials("A1C").empty() &&
              normalize_initials("A\tC").empty() && normalize_initials("\xc3\x84""BC").empty());
        const auto initials_env = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_INITIALS") {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        CHECK(default_settings().initials.empty() && initials_env(default_settings()).empty());
        Settings named = default_settings();
        named.initials = "afc";
        CHECK(initials_env(named) == "AFC");
        named.initials = "AB ";   // a trailing space survives the file
        IniFile initials_file;
        write_settings(initials_file, named);
        CHECK(read_settings(initials_file).initials == "AB " && initials_env(read_settings(initials_file)) == "AB ");
        named.initials = "A1C";
        CHECK(initials_env(named).empty());
        write_settings(initials_file, named);
        CHECK(read_settings(initials_file).initials.empty());
        CHECK(read_settings(IniFile::parse("[Game]\nInitials=AFC\n")).initials == "AFC" && read_settings(IniFile::parse("[Game]\nInitials=XXXXX\n")).initials.empty() &&
              read_settings(IniFile::parse("[Game]\n")).initials.empty());
    }
    CHECK(reloaded.unlock_movies && reloaded.music_level == 3 && reloaded.sfx_level == 10);
    CHECK(reloaded.internal_resolution == 1 && reloaded.fog_distance == kFogOffDistance);
    const Settings placeholder = read_settings(IniFile::parse("[Graphics]\nUsePSXTextures=1\nFogDistance=150\nTextureFilter=0\nInternalResolution=0\n"));
    CHECK(!placeholder.use_psx_textures && placeholder.texture_filter == 1 && placeholder.internal_resolution == 2);   // the old placeholders' values were not choices
    const Settings partymod_choice = read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nUsePSXTextures=1\nInternalResolution=0\n"));
    CHECK(partymod_choice.use_psx_textures && partymod_choice.internal_resolution == 0);

    // hotkeys: F8 screenshot, F5 retry, L3 + R3 held a second quits, Alt+Enter fullscreen; they round-trip, an unbound one is "0,0,0,0" (never empty: the game would keep
    // its own default), a file without the section gets the defaults, and out-of-range numbers are held to what the game reads
    {
        const auto hotkey_env = [](const Settings& s, const char* name) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == name) {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        CHECK(hotkey_env(enhanced, "OT_HOTKEY_SCREENSHOT") == "66,0,0,0" && hotkey_env(enhanced, "OT_HOTKEY_RETRY") == "63,0,0,0");
        CHECK(hotkey_env(enhanced, "OT_HOTKEY_QUIT") == "0,0,384,1000" && hotkey_env(enhanced, "OT_HOTKEY_FULLSCREEN") == "28,2,0,0");
        CHECK(hotkey_env(enhanced, "OT_HOTKEY_HOUR_BACK") == "26,0,0,0" && hotkey_env(enhanced, "OT_HOTKEY_HOUR_FORWARD") == "27,0,0,0");   // [ and ]
        CHECK(hotkey_env(enhanced, "OT_HOTKEY_WEATHER") == "53,0,0,0");   // slash
        CHECK(hotkey_env(enhanced, "OT_HOTKEY_NEXT_TRACK") == "49,0,0,0");   // N (A3b)
        CHECK(hotkey_pad_name(384) == "L3 + R3" && hotkey_pad_name(80) == "Back + Start" && hotkey_pad_name(0) == "None" && hotkey_pad_name((1u << 15) | (1u << 16)) == "LT + RT");
        Settings keys = enhanced;
        keys.hotkeys[0] = HotkeyBinding{};
        keys.hotkeys[1] = HotkeyBinding{0x13, kHotkeyCtrl | kHotkeyShift, 1u << 3, 250};
        CHECK(hotkey_env(keys, "OT_HOTKEY_SCREENSHOT") == "0,0,0,0" && hotkey_env(keys, "OT_HOTKEY_RETRY") == "19,5,8,250");
        IniFile file;
        write_settings(file, keys);
        const Settings again = read_settings(file);
        CHECK(again.hotkeys == keys.hotkeys);
        const Settings none = read_settings(IniFile::parse("[Game]\nScreenshots=1\n"));
        CHECK(none.hotkeys == enhanced.hotkeys);
        const Settings wild = read_settings(IniFile::parse("[Hotkeys]\nRetryKey=999\nRetryMods=99\nRetryPad=9999999\nRetryHold=-5\nQuitKey=0\nQuitMods=7\n"));
        CHECK(wild.hotkeys[1].key == 255 && wild.hotkeys[1].mods == 7 && wild.hotkeys[1].pad == (1u << kHotkeyPadBits) - 1 && wild.hotkeys[1].hold_ms == 0);
        CHECK(wild.hotkeys[2].mods == 0);   // modifiers with no key mean nothing
    }

    // texture detail: 16x by default; the env value per option; sharp textures pass 0 (nothing to filter); the key round-trips and a bad or missing one gets 16
    CHECK(enhanced.anisotropy == 16);
    {
        Settings detail = enhanced;
        const auto anisotropy_env = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_ANISOTROPY") {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        CHECK(anisotropy_env(detail) == "16");
        const char* const expected[] = {"0", "trilinear", "2", "4", "8", "16"};
        for (std::size_t k = 0; k < kAnisotropyValues.size(); ++k) {
            detail.anisotropy = kAnisotropyValues[k];
            CHECK(anisotropy_env(detail) == expected[k]);
            CHECK(anisotropy_option_index(detail.anisotropy) == static_cast<int>(k));
            IniFile file;
            write_settings(file, detail);
            CHECK(read_settings(file).anisotropy == kAnisotropyValues[k]);
        }
        detail.anisotropy = 8;
        detail.texture_filter = 0;   // sharp: nearest, so no mip maps whatever the row says; the row's value is kept for when it is smooth again
        CHECK(anisotropy_env(detail) == "0");
        IniFile sharp;
        write_settings(sharp, detail);
        CHECK(read_settings(sharp).anisotropy == 8);
        CHECK(read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nTextureFilter=1\n")).anisotropy == 16);   // a file made before the key existed
        CHECK(read_settings(IniFile::parse("[Graphics]\nAnisotropy=3\n")).anisotropy == 16);                                      // not one of the options
        CHECK(read_settings(IniFile::parse("[Graphics]\nAnisotropy=-1\n")).anisotropy == 16);
        CHECK(read_settings(IniFile::parse("[Graphics]\nAnisotropy=32\n")).anisotropy == 16);
        CHECK(read_settings(IniFile::parse("[Graphics]\nAnisotropy=0\n")).anisotropy == 0);
    }

    // supersampling and smooth cut-outs: off and on by default; env per option; PSX and PC sizes pass 1; keys round-trip and bad values fall back
    {
        CHECK(enhanced.supersample == 100 && enhanced.smooth_cutouts);
        const auto env_of = [](const Settings& s, const char* name) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == name) {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        Settings sample = enhanced;
        const char* const expected[] = {"1", "1.5", "2"};
        for (std::size_t k = 0; k < kSupersampleValues.size(); ++k) {
            sample.supersample = kSupersampleValues[k];
            CHECK(env_of(sample, "OT_SUPERSAMPLE") == expected[k]);
            CHECK(supersample_option_index(sample.supersample) == static_cast<int>(k));
            IniFile file;
            write_settings(file, sample);
            CHECK(read_settings(file).supersample == kSupersampleValues[k]);
        }
        sample.supersample = 200;
        sample.internal_resolution = 1;   // PC: ignores it
        CHECK(env_of(sample, "OT_SUPERSAMPLE") == "1");
        sample.internal_resolution = 0;
        CHECK(env_of(sample, "OT_SUPERSAMPLE") == "1");
        sample.internal_resolution = 2;
        CHECK(env_of(sample, "OT_SUPERSAMPLE") == "2");
        // the output looks (Sharp, Nearest, CRT) exist at the PlayStation and PC sizes only: Native sends smooth whatever is stored, and the stored choice stays
        sample.scaling = 3;
        CHECK(env_of(sample, "OT_SCALING") == "smooth" && sample.scaling == 3 && env_of(sample, "OT_SUPERSAMPLE") == "2");
        sample.internal_resolution = 1;
        CHECK(env_of(sample, "OT_SCALING") == "crt");
        sample.internal_resolution = 2;
        sample.scaling = 0;
        CHECK(env_of(enhanced, "OT_ALPHA_TO_COVERAGE") == "1");
        sample.msaa = 0;   // nothing to extend without multisampling
        CHECK(env_of(sample, "OT_ALPHA_TO_COVERAGE") == "0");
        sample.msaa = 4;
        sample.smooth_cutouts = false;
        CHECK(env_of(sample, "OT_ALPHA_TO_COVERAGE") == "0");
        IniFile cutouts;
        write_settings(cutouts, sample);
        CHECK(!read_settings(cutouts).smooth_cutouts);
        CHECK(read_settings(IniFile::parse("[Graphics]\nSupersample=125\n")).supersample == 100);   // not one of the options
        CHECK(read_settings(IniFile::parse("[Graphics]\nSupersample=300\n")).supersample == 200);   // 3x and 4x are gone: the most there is
        CHECK(read_settings(IniFile::parse("[Graphics]\nSupersample=400\n")).supersample == 200);
        {   // a saved preset holding 4x reads as 2x
            const std::vector<CustomPreset> read = read_presets(IniFile::parse("[Old four]\nSupersample=400\n"));
            CHECK(read.size() == 1 && read[0].values.supersample == 200);
        }
        CHECK(read_settings(IniFile::parse("[Graphics]\nSupersample=-1\n")).supersample == 100);
        CHECK(read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n")).smooth_cutouts);   // a file made before the keys existed
        Settings preset = enhanced;
        preset.supersample = 300;
        apply_preset(preset, 1);
        CHECK(preset.supersample == 100 && !preset.smooth_cutouts && preset.camera_views == 0);
        apply_preset(preset, 2);
        CHECK(preset.supersample == 100 && !preset.smooth_cutouts && preset.camera_views == 0);
        CHECK(preset_of(preset, false) == 2);
        preset.camera_views = 1;   // the cameras are a preset option: Extended is no longer Original PSX
        CHECK(preset_of(preset, false) == -1);
        preset.camera_views = 0;
        CHECK(preset_of(preset, false) == 2);
        for (const char* box : {"0", "1"}) {   // a file or a saved preset from when remembering the camera was a preset option still matches, whatever it said
            IniFile old;
            write_settings(old, preset);
            old.set("Game", "RememberCamera", box);
            CHECK(preset_of(read_settings(old), false) == 2);
        }
        apply_preset(preset, 0);
        CHECK(preset.supersample == 100 && preset.smooth_cutouts && preset.camera_views == 1);
        CHECK(preset_of(default_settings(), false) == 0);
        // Button icons: Enhanced Automatic, Original PC Off, Original PSX its own; a file from before the option stays on its preset, and one on none has Automatic
        CHECK(preset.button_icons == 1 && default_settings().button_icons == 1);
        const auto without = [](const IniFile& file) {   // the file as an older launcher left it
            std::string text = file.text();
            const std::size_t at = text.find("ButtonIcons=");
            text.erase(at, text.find('\n', at) + 1 - at);
            return read_settings(IniFile::parse(text));
        };
        for (int which = 0; which < kPresetCount; ++which) {
            for (const bool upscaled : {false, true}) {
                Settings on = default_settings();
                apply_preset(on, which, upscaled);
                IniFile file;
                write_settings(file, on);
                CHECK(file.get_int("Gamepad", "ButtonIcons", -1) == on.button_icons && on.button_icons == (which == 0 ? 1 : which == 1 ? 0 : 4));
                CHECK(preset_of(without(file), upscaled) == which && without(file).button_icons == on.button_icons);
                file.set("Gamepad", "ButtonIcons", "3");
                CHECK(preset_of(read_settings(file), upscaled) == -1 && read_settings(file).button_icons == 3);
                on.frame_rate = 144;
                write_settings(file, on);
                CHECK(without(file).button_icons == 1);
            }
        }
        CHECK(read_settings(IniFile::parse("[Gamepad]\nButtonIcons=9\n")).button_icons == 4);
        {
            Settings psx = default_settings();
            apply_preset(psx, 2);
            psx.arcade_start = true;
            bool found = false;
            for (const auto& [name, setting] : launch_environment(psx, "")) {
                found = found || (name == "OT_BUTTON_ICONS" && setting == "psx");
            }
            CHECK(found);
        }
        {   // a player's preset saved while remembering the camera was a box: read without it, and it matches the settings made from it
            const std::vector<CustomPreset> old = read_presets(IniFile::parse("[Old classic]\nCameraViews=0\nDefaultCamera=1\n[Old extended]\nCameraViews=1\nRememberCamera=0\n"));
            CHECK(old.size() == 2 && old[0].values.camera_views == 0 && old[1].values.camera_views == 1);
            CHECK(write_presets(old).text().find("RememberCamera") == std::string::npos);
        }
        // the originals are vanilla: no FPS counter, new gap message or added effects, the level's own time of day and weather; Enhanced leaves them
        Settings extras = enhanced;
        extras.show_fps = extras.new_gap_message = extras.trophy_popups = extras.trophy_sound = extras.glow = extras.haze = extras.shuffle_weather = true;
        extras.time_of_day = 3;
        extras.weather = 2;
        Settings vanilla = extras;
        apply_preset(vanilla, 1);
        CHECK(!vanilla.show_fps && !vanilla.new_gap_message && !vanilla.trophy_popups && !vanilla.trophy_sound && !vanilla.glow && !vanilla.haze && !vanilla.shuffle_weather && vanilla.time_of_day == 0 && vanilla.weather == 0);
        // v1.2.0: Enhanced night lighting follows the preset, and Arcade's time of day and weather too (Enhanced Real Time and Clear, the originals Level default)
        CHECK(!vanilla.night_lights && vanilla.arcade_time_of_day == 0 && vanilla.arcade_weather == 0 && !vanilla.arcade_shuffle_time_of_day && !vanilla.arcade_shuffle_weather);
        Settings psx = extras;
        psx.arcade_shuffle_weather = true;
        apply_preset(psx, 2);
        CHECK(!psx.night_lights && psx.arcade_time_of_day == 0 && psx.arcade_weather == 0 && !psx.arcade_shuffle_weather);
        Settings kept = extras;
        kept.night_lights = false;
        kept.arcade_time_of_day = 2;
        kept.arcade_weather = 3;
        kept.arcade_shuffle_time_of_day = true;
        apply_preset(kept, 0);
        CHECK(kept.show_fps && kept.new_gap_message && kept.trophy_popups && kept.trophy_sound && kept.glow && kept.time_of_day == 3 && kept.weather == 2);
        CHECK(kept.night_lights && kept.arcade_time_of_day == kRealTimeOfDay && kept.arcade_weather == 4 && !kept.arcade_shuffle_time_of_day);
        {   // a player's preset also keeps the extras the built-ins leave alone, and matches on them
            Settings mine = enhanced;
            mine.show_fps = true;
            mine.hud_score = false;
            mine.hud_manual_meter = false;
            mine.trick_tips = true;
            mine.new_gap_message = false;
            mine.trophy_popups = mine.trophy_sound = false;
            mine.time_of_day = 4;
            mine.weather = 2;
            mine.shuffle_time_of_day = true;
            mine.haze = false;
            mine.film_grain = true;
            mine.film_grain_strength = 77;
            mine.glow = mine.sun_shafts = false;
            mine.glow_strength = 12;
            mine.night_lights = false;
            mine.ground_mist = mine.ambient_effects = false;
            mine.music_level = 3;
            mine.sfx_level = 7;
            mine.custom_music = true;
            mine.music_shuffle = true;
            mine.music_folders_off = "Pack A|Pack B";
            const std::vector<CustomPreset> back = read_presets(write_presets({CustomPreset{"Mine", mine}}));
            CHECK(back.size() == 1 && back[0].extras.all());
            Settings now = enhanced;   // other values everywhere
            now.show_fps = false;
            apply_custom_preset(now, back[0]);
            CHECK(now.show_fps && !now.hud_score && !now.hud_manual_meter && now.trick_tips && !now.new_gap_message && !now.trophy_popups && !now.trophy_sound && now.time_of_day == 4 && now.weather == 2 &&
                  now.shuffle_time_of_day && !now.haze && now.film_grain_strength == 77 && !now.glow && !now.sun_shafts && now.glow_strength == 12 && !now.night_lights &&
                  !now.ground_mist && !now.ambient_effects && now.music_level == 3 && now.sfx_level == 7 && now.custom_music && now.music_shuffle &&
                  now.music_folders_off == "Pack A|Pack B");
            CHECK(custom_preset_matches(back[0], now));
            now.show_fps = false;   // an extra differs: no longer the preset
            CHECK(!custom_preset_matches(back[0], now));
            now.show_fps = true;
            now.music_level = 4;
            CHECK(!custom_preset_matches(back[0], now));
            now.music_level = 3;
            // what no preset holds stays: the window, V-Sync, hotkeys
            Settings player = enhanced;
            player.vsync = !player.vsync;
            const bool vsync = player.vsync;
            apply_custom_preset(player, back[0]);
            CHECK(player.vsync == vsync);
            // a section without the extra keys leaves them alone and does not compare them
            const std::vector<CustomPreset> old = read_presets(IniFile::parse("[Old]\nCameraViews=0\nShowFPS=1\nMusicLevel=2\n"));
            CHECK(old.size() == 1 && old[0].extras.count() == 2);
            Settings base = enhanced;
            base.show_fps = false;
            base.time_of_day = 5;
            base.haze = false;
            base.music_level = 9;
            base.sfx_level = 6;
            apply_custom_preset(base, old[0]);
            CHECK(base.show_fps && base.music_level == 2 && base.time_of_day == 5 && !base.haze && base.sfx_level == 6 && base.camera_views == 0);
            base.time_of_day = 1;   // not compared
            CHECK(custom_preset_matches(old[0], base));
            base.music_level = 1;
            CHECK(!custom_preset_matches(old[0], base));
            // writing keeps only the keys held
            const IniFile text = write_presets(old);
            CHECK(text.get("Old", "ShowFPS") && text.get("Old", "MusicLevel") && !text.get("Old", "TimeOfDay") && !text.get("Old", "Haze"));
            // the built-ins leave the extras alone (the originals' vanilla reset aside) and their match ignores them
            Settings b = enhanced;
            b.show_fps = true;
            b.music_level = 2;
            b.hud_score = false;
            apply_preset(b, 0);
            CHECK(b.show_fps && b.music_level == 2 && !b.hud_score && preset_of(b) == 0);
            b.sfx_level = 1;
            b.custom_music = true;
            CHECK(preset_of(b) == 0);
        }
    }

    // sharp menus and HUD: on by default, only with smooth textures; key round-trips; a file without it gets the default; presets
    {
        const auto hud_env = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_HUD_FILTER") {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        Settings hud = enhanced;
        CHECK(hud.sharp_hud && hud_env(hud) == "sharp");
        hud.texture_filter = 0;
        CHECK(hud_env(hud) == "smooth");
        // always on: an old file's SharpHud=0 is ignored, every preset keeps it
        CHECK(read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nTextureFilter=1\nSharpHud=0\n")).sharp_hud);
        for (int preset = 0; preset < 3; ++preset) {
            apply_preset(hud, preset);
            CHECK(hud.sharp_hud);
        }
        // the one Texture filtering dropdown: index round-trips over texture_filter and anisotropy
        Settings tf = enhanced;
        for (int k = 0; k < static_cast<int>(kTextureFilteringOptions.size()); ++k) {
            set_texture_filtering(tf, k);
            CHECK(texture_filtering_index(tf) == k && tf.texture_filter == (k > 0 ? 1 : 0));
        }
        set_texture_filtering(tf, 6);
        CHECK(tf.anisotropy == 16);
        set_texture_filtering(tf, 1);
        CHECK(tf.anisotropy == 0);
    }

    // G4: object detail follows the fog. The PlayStation and PC fog keep the game's own 100; farther fog or none is the most; it reaches the game as OT_DETAIL_DISTANCE
    {
        const auto detail_env = [](const Settings& s) {
            for (const auto& [key, text] : launch_environment(s, "")) {
                if (key == "OT_DETAIL_DISTANCE") {
                    return text;
                }
            }
            return std::string("<absent>");
        };
        Settings detail = enhanced;
        CHECK(detail.fog_distance == kFogOffDistance && detail_env(detail) == "max");
        detail.fog_distance = 500;
        CHECK(detail_env(detail) == "max");
        detail.fog_distance = 275;
        CHECK(detail_env(detail) == "max");
        detail.fog_distance = 150;
        CHECK(detail_env(detail) == "100");
        detail.fog_distance = 100;
        CHECK(detail_env(detail) == "100");
        // the old key is neither read nor written
        const IniFile old = IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nFogDistance=1000\nDetailDistance=100\n");
        CHECK(detail_env(read_settings(old)) == "max");
        IniFile file;
        write_settings(file, detail);
        CHECK(file.get_string("Graphics", "DetailDistance").empty());
        apply_preset(detail, 1);
        CHECK(detail_env(detail) == "100");
        apply_preset(detail, 2);
        CHECK(detail_env(detail) == "100");
        apply_preset(detail, 0);
        CHECK(detail_env(detail) == "max");
    }

    // the presets: Enhanced 16x, the original PC game and the PlayStation look off (nearest, no mips)
    {
        Settings preset = enhanced;
        preset.anisotropy = 4;
        apply_preset(preset, 1);
        CHECK(preset.anisotropy == 0 && preset.texture_filter == 1 && preset.msaa == 0 && preset.internal_resolution == 1);
        apply_preset(preset, 2);
        CHECK(preset.anisotropy == 0 && preset.texture_filter == 0 && preset.use_psx_textures && preset.fog_distance == 100);
        apply_preset(preset, 0);
        CHECK(preset.anisotropy == 16 && preset.texture_filter == 1 && preset.msaa == 2 && preset.supersample == 100 && preset.internal_resolution == 2);
        CHECK(!preset.use_psx_textures && preset.psx_colour && preset.fog_distance == kFogOffDistance);   // Enhanced is everything at its most, with the PC's sharper textures
        // the preset the values match, or none; a setting no preset holds (the window, sound, unlocks) does not change the match
        for (int k = 0; k < kPresetCount; ++k) {
            Settings named = enhanced;
            apply_preset(named, k);
            CHECK(preset_of(named) == k);
            named.windowed = true;
            named.resolution_x = 1280;
            named.vsync = 1;
            named.music_level = 2;
            named.unlock_cheats = true;
            named.show_fps = true;
            named.hide_hud = true;
            named.camera_sensitivity = 9;
            CHECK(preset_of(named) == k);
            named.aspect = 3;
            CHECK(preset_of(named) == -1);
        }
        preset.msaa = 4;
        CHECK(preset_of(preset) == -1);
        preset.msaa = 2;
        preset.fog_distance = 900;   // shown as Off: still Enhanced
        CHECK(preset_of(preset) == 0);
        CHECK(launch_environment(game, "")[0].first == "OT_WINDOW_MODE");
        for (const auto& [key, text] : launch_environment(game, "")) {
            if (key == "OT_MAX_STATS") {
                CHECK(text == "1");
            }
        }
    }
}

void test_sha256() {
    CHECK(sha256_bytes("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256_bytes("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::string million(1000000, 'a');
    CHECK(sha256_bytes(million.data(), million.size()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

// Synthetic retail tables in the shape of the real ones: names by code, the defaults of the game's layout, its reading order.
RetailTables synthetic_tables() {
    RetailTables t;
    for (int code = 0; code < 256; ++code) {
        t.key_names[code] = code == 0 ? "-?-" : "K" + std::to_string(code);
    }
    t.key_names[3] = "2 ";       // the retail name with a trailing space
    t.key_names[0x39] = "SPACE";
    t.key_names[0x1c] = "RETURN";
    t.key_names[0x19] = "P";
    t.key_names[0x01] = "ESC";
    t.key_names[0xdf] = "K13";   // a second code with the name of code 13: only the first is bindable
    // kActions order: JUMP GRIND KICK (Grab's keys) GRAB (Flip's keys) SPINLEFT NOLLIE SPINRIGHT SWITCH PAUSE CAMERA UP DOWN LEFT RIGHT
    const std::uint8_t defaults[kActionCount][3] = {{80, 0x39, 0x1c}, {72, 47, 0}, {77, 48, 0}, {75, 46, 0}, {71, 0, 0}, {79, 0, 0}, {73, 0, 0},
                                                    {81, 0, 0}, {74, 0x19, 0x01}, {78, 24, 0}, {200, 17, 0}, {208, 31, 0}, {203, 30, 0}, {205, 32, 0}};
    for (std::size_t a = 0; a < kActionCount; ++a) {
        for (std::size_t k = 0; k < 3; ++k) {
            t.default_keys[a][k] = defaults[a][k];
        }
    }
    t.default_pad = {1, 4, 2, 0, 3, 6, 5, 7, 9, 8};
    // the game reads JUMP GRIND GRAB KICK SPINLEFT NOLLIE SPINRIGHT SWITCH UP DOWN LEFT RIGHT PAUSE CAMERA
    t.load_order = {0, 1, 3, 2, 4, 5, 6, 7, 10, 11, 12, 13, 8, 9};
    return t;
}

bool same_keys(const Bindings& a, const Bindings& b) {
    for (std::size_t action = 0; action < kActionCount; ++action) {
        std::vector<std::uint8_t> x, y;
        for (std::size_t k = 0; k < kKeysPerAction; ++k) {
            if (a.keys[action][k] != 0) x.push_back(a.keys[action][k]);
            if (b.keys[action][k] != 0) y.push_back(b.keys[action][k]);
        }
        std::sort(x.begin(), x.end());
        std::sort(y.begin(), y.end());
        if (x != y) {
            return false;
        }
    }
    return a.pad == b.pad;
}

void test_bindings() {
    const RetailTables t = synthetic_tables();
    CHECK(!key_bindable(t, 0) && !key_bindable(t, 3) && !key_bindable(t, 0xdf) && key_bindable(t, 13) && key_bindable(t, 0x39));

    // a file without bindings reads as the defaults; the defaults write and read back unchanged
    Bindings defaults = read_bindings(IniFile{}, t);
    CHECK(same_keys(defaults, default_bindings(t)));
    CHECK(find_conflicts(defaults, t).empty());
    IniFile ini;
    write_bindings(ini, defaults, t);
    CHECK(ini.get_string("KEYBOARD", "JUMP") == "K80,SPACE,RETURN");
    CHECK(ini.get_string("KEYBOARD", "GRIND") == "K72,K47");   // as the game writes it
    CHECK(ini.get_int("JOYPAD", "PAUSE", -5) == 9);
    std::vector<std::string> problems;
    CHECK(same_keys(read_bindings(ini, t, &problems), defaults) && problems.empty());

    // the game's keyboard entries GRAB and KICK are crossed (GRAB flips, KICK grabs), its pad entries are not: each action shows and writes the key that does it
    CHECK(std::string(kActions[2].label) == "Grab" && std::string(kActions[3].label) == "Flip");
    CHECK(ini.get_string("KEYBOARD", "KICK") == "K77,K48" && ini.get_string("KEYBOARD", "GRAB") == "K75,K46");
    CHECK(ini.get_int("JOYPAD", "GRAB", -5) == 2 && ini.get_int("JOYPAD", "KICK", -5) == 0);
    const Bindings own = read_bindings(IniFile::parse("[KEYBOARD]\nKICK=K16,K16\n[JOYPAD]\nGRAB=10\n"), t);
    CHECK(own.keys[2][0] == 16 && own.keys[3][0] == 75 && own.pad[2] == 10 && own.pad[3] == 0);

    // a spare slot left out keeps the default key in the game: reading "GRIND=K16" gives K16 plus GRIND's second default key
    IniFile partial = IniFile::parse("[KEYBOARD]\nGRIND=K16\n");
    const Bindings partial_read = read_bindings(partial, t);
    CHECK(partial_read.keys[1][0] == 16 && partial_read.keys[1][1] == 47);
    // a code no key produces (0x5a) is inert: the reader leaves it out
    CHECK(read_bindings(IniFile::parse("[KEYBOARD]\nGRIND=K16,K90\n"), t).keys[1][1] == 0);

    // moving PAUSE's default key P (slot 1) to JUMP, which the game reads earlier: only slot 1 passes the game's "taken" check
    Bindings moved = defaults;
    assign_key(moved, 0, 0, 0x19);   // JUMP gets P in its first slot ...
    CHECK(moved.keys[8][0] == 74 && moved.keys[8][1] == 0x01);   // ... and P leaves PAUSE
    CHECK(find_conflicts(moved, t).empty());
    IniFile moved_ini;
    write_bindings(moved_ini, moved, t);
    const std::string jump = moved_ini.get_string("KEYBOARD", "JUMP");
    CHECK(jump.substr(jump.find(',') + 1, 2) == "P,");   // P is written in slot 1, where PAUSE's default has it
    problems.clear();
    CHECK(same_keys(read_bindings(moved_ini, t, &problems), moved) && problems.empty());

    // a written key in a slot the check refuses makes the game reset everything; the reader says so
    IniFile refused = IniFile::parse("[KEYBOARD]\nJUMP=P,K80,K80\n");
    problems.clear();
    CHECK(same_keys(read_bindings(refused, t, &problems), defaults) && problems.size() == 1);

    // one key on two actions; no key; a pad button twice
    Bindings bad = defaults;
    bad.keys[1][0] = 80;
    CHECK(!find_conflicts(bad, t).empty());
    CHECK(key_label("PAD2") == "Numpad 2" && key_label("PAD+") == "Numpad +" && key_label("SPACE") == "Space" && key_label("PAD") == "PAD");
    CHECK(key_label("LBRACE") == "[" && key_label("RBRACE") == "]" && key_label("RETURN") == "Enter" && key_label("PADENTR") == "Numpad Enter" && key_label("2 ") == "2" &&
          key_label("BKSLASH") == "\\" && key_label("P") == "P" && key_label("F1") == "F1");
    // the conflict messages say it the way the keyboard page does (the game's retail name for code 80 is PAD2)
    RetailTables named = t;
    named.key_names[80] = "PAD2";
    const auto named_conflicts = find_conflicts(bad, named);
    CHECK(!named_conflicts.empty() && named_conflicts[0].message.find("Numpad 2 is bound to both") == 0 && named_conflicts[0].message.find("PAD2") == std::string::npos);
    bad = defaults;
    bad.keys[4] = {0, 0, 0};
    CHECK(!find_conflicts(bad, t).empty());
    bad = defaults;
    bad.pad[1] = bad.pad[0];
    CHECK(!find_conflicts(bad, t).empty());
    IniFile pad_reset = IniFile::parse("[JOYPAD]\nJUMP=4\n");   // GRIND's default is 4 too
    problems.clear();
    CHECK(same_keys(read_bindings(pad_reset, t, &problems), defaults) && problems.size() == 1);
    Bindings pad = defaults;
    assign_pad(pad, 0, 4);
    CHECK(pad.pad[0] == 4 && pad.pad[1] == -1 && find_conflicts(pad, t).empty());

    // SDL scancodes and buttons
    CHECK(key_code_from_scancode(44) == 0x39);   // SDL_SCANCODE_SPACE -> DIK_SPACE
    CHECK(key_code_from_scancode(90) == 0x50);   // SDL_SCANCODE_KP_2 -> DIK_NUMPAD2
    CHECK(pad_button_from_sdl(0) == 1 && pad_button_from_sdl(2) == 0 && pad_button_from_sdl(11) == -1);
}

void test_moved_default_key() {
    RetailTables t = synthetic_tables();
    Bindings b = default_bindings(t);
    b.keys[2] = {75, 0, 0};   // Grab and Flip swap their first keys
    b.keys[3] = {77, 0, 0};
    CHECK(find_conflicts(b, t).empty());
    // Flip (entry GRAB) = keypad 6 is KICK's default (slot 0), which the game reads later: GRAB's spare slot 1 can neither repeat it nor keep its default C, so it
    // holds an inert filler; the file reads back to exactly these bindings
    IniFile ini;
    write_bindings(ini, b, t);
    const std::string grab = ini.get_string("KEYBOARD", "GRAB");
    CHECK(grab.rfind("K77,", 0) == 0 && grab != "K77,K77");
    std::vector<std::string> problems;
    CHECK(same_keys(read_bindings(ini, t, &problems), b) && problems.empty());
}

// ---------------------------------------------------------------- a disc image built here

void put32(std::vector<std::uint8_t>& s, std::size_t at, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        s[at + k] = static_cast<std::uint8_t>(v >> (8 * k));
        s[at + 4 + (3 - k)] = static_cast<std::uint8_t>(v >> (8 * k));   // both-endian
    }
}

void record(std::vector<std::uint8_t>& sector, std::size_t& at, const std::string& name, std::uint32_t extent, std::uint32_t size, bool directory) {
    const std::size_t length = 33 + name.size() + ((33 + name.size()) % 2);
    sector[at] = static_cast<std::uint8_t>(length);
    put32(sector, at + 2, extent);
    put32(sector, at + 10, size);
    sector[at + 25] = directory ? 2 : 0;
    sector[at + 32] = static_cast<std::uint8_t>(name.size());
    std::memcpy(sector.data() + at + 33, name.data(), name.size());
    at += length;
}

// sectors: 16 primary descriptor, 17 terminator, 18 root, 19 SETUP, 20 DATA, 21 THAWK2.EXE (one of more than a sector: 24 on), 22.. ALL.PKR
std::vector<std::vector<std::uint8_t>> build_iso(const std::string& exe, const std::string& pkr) {
    std::vector<std::vector<std::uint8_t>> sectors(24, std::vector<std::uint8_t>(2048, 0));
    auto& pvd = sectors[16];
    pvd[0] = 1;
    std::memcpy(pvd.data() + 1, "CD001", 5);
    pvd[6] = 1;
    std::size_t at = 156;
    record(pvd, at, std::string(1, '\0'), 18, 2048, true);
    sectors[17][0] = 255;
    std::memcpy(sectors[17].data() + 1, "CD001", 5);
    at = 0;
    record(sectors[18], at, std::string(1, '\0'), 18, 2048, true);
    record(sectors[18], at, std::string(1, '\1'), 18, 2048, true);
    record(sectors[18], at, "SETUP", 19, 2048, true);
    at = 0;
    record(sectors[19], at, std::string(1, '\0'), 19, 2048, true);
    record(sectors[19], at, std::string(1, '\1'), 18, 2048, true);
    record(sectors[19], at, "DATA", 20, 2048, true);
    at = 0;
    record(sectors[20], at, std::string(1, '\0'), 20, 2048, true);
    record(sectors[20], at, std::string(1, '\1'), 19, 2048, true);
    record(sectors[20], at, "THAWK2.EXE;1", exe.size() > 2048 ? 24 : 21, static_cast<std::uint32_t>(exe.size()), false);
    record(sectors[20], at, "ALL.PKR;1", 22, static_cast<std::uint32_t>(pkr.size()), false);
    std::memcpy(sectors[21].data(), exe.data(), std::min<std::size_t>(exe.size(), 2048));
    for (std::size_t from = 0; exe.size() > 2048 && from < exe.size(); from += 2048) {
        sectors.emplace_back(2048, 0);
        std::memcpy(sectors.back().data(), exe.data() + from, std::min<std::size_t>(exe.size() - from, 2048));
    }
    std::memcpy(sectors[22].data(), pkr.data(), std::min<std::size_t>(pkr.size(), 2048));
    if (pkr.size() > 2048) {
        std::memcpy(sectors[23].data(), pkr.data() + 2048, pkr.size() - 2048);
    }
    return sectors;
}

void write_image(const fs::path& path, const std::vector<std::vector<std::uint8_t>>& sectors, std::uint32_t size, std::uint32_t offset) {
    std::ofstream out(path, std::ios::binary);
    for (const auto& sector : sectors) {
        std::vector<std::uint8_t> raw(size, 0);
        std::memcpy(raw.data() + offset, sector.data(), 2048);
        out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    }
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void test_disc_image(const fs::path& scratch) {
    const std::string exe = "MZ not the real game";
    std::string pkr(3000, 'p');
    pkr[2999] = 'q';
    const auto sectors = build_iso(exe, pkr);
    // .iso, raw Mode 1 and Mode 2, Mode 2 at 2336 bytes, 2448 with the subchannel, and an image that starts late (a 150-sector pregap: the descriptor
    // is searched for)
    const struct { const char* name; std::uint32_t size, offset, lead; } layouts[] = {
        {"plain.iso", 2048, 0, 0}, {"mode1.bin", 2352, 16, 0}, {"mode2.img", 2352, 24, 0}, {"form.bin", 2336, 8, 0}, {"sub.img", 2448, 24, 0},
        {"pregap.mdf", 2352, 24, 150}};
    for (const auto& layout : layouts) {
        const fs::path image_path = scratch / layout.name;
        auto lead = sectors;
        lead.insert(lead.begin(), layout.lead, std::vector<std::uint8_t>(2048, 0));
        write_image(image_path, layout.lead == 0 ? sectors : lead, layout.size, layout.offset);
        std::string error;
        auto image = DiscImage::open(image_path, error);
        CHECK(image != nullptr);
        if (!image) {
            std::fprintf(stderr, "  %s: %s\n", layout.name, error.c_str());
            continue;
        }
        const auto found = image->find("setup/Data/all.pkr");
        CHECK(found && !found->directory && found->size == 3000 && found->name == "ALL.PKR");
        CHECK(!image->find("SETUP/MISSING"));
        const fs::path out = scratch / (std::string(layout.name) + ".pkr");
        CHECK(found && image->extract(*found, out, {}) && read_file(out) == pkr);

        // the import of a disc image: the plan, and the refusal of a THawk2.exe of no supported build (after the copy of the exe only)
        const ImportPlan plan = plan_import(image_path);
        CHECK(plan.error.empty() && plan.kind == ImportSource::DiscImage && plan.items.size() == 2 && plan.total_bytes() == exe.size() + pkr.size());
        ImportProgress progress;
        std::string import_error;
        const fs::path game = scratch / (std::string(layout.name) + ".game");
        CHECK(!run_import(plan, game, progress, import_error) && import_error.find("isn't a version THPSource2 can use") != std::string::npos);
        CHECK(read_file(game / "THawk2.exe") == exe && !fs::exists(game / "ALL.PKR"));
    }
    std::string not_an_image;
    CHECK(DiscImage::open(scratch / "plain.iso.pkr", not_an_image) == nullptr && !not_an_image.empty());

    // a cue sheet stands for its data track; an audio track for the data track the cue sheet beside it names, or the one its own name points to
    const fs::path set = scratch / "set";
    fs::create_directories(set);
    fs::copy_file(scratch / "mode2.img", set / "Game (Track 1).bin");
    std::ofstream(set / "Game (Track 2).bin") << std::string(5000, '\0');
    std::ofstream(set / "Game.cue") << "FILE \"Game (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n"
                                    << "FILE \"Game (Track 2).bin\" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 01 00:00:00\r\n";
    CHECK(cue_data_file("FILE \"a b.bin\" BINARY\n TRACK 01 AUDIO\nFILE c.bin BINARY\n  TRACK 02 MODE1/2352\n") == "c.bin");
    CHECK(cue_data_file("FILE x.bin BINARY\n TRACK 01 AUDIO\n").empty());
    PickedSource pick = resolve_pick(set / "Game.cue");
    CHECK(pick.error.empty() && pick.file == set / "Game (Track 1).bin" && pick.note.empty());
    pick = resolve_pick(set / "Game (Track 2).bin");
    CHECK(pick.error.empty() && pick.file == set / "Game (Track 1).bin" && pick.note.find("audio track") != std::string::npos);
    fs::remove(set / "Game.cue");
    pick = resolve_pick(set / "Game (Track 2).bin");   // no cue sheet: by the name
    CHECK(pick.error.empty() && pick.file == set / "Game (Track 1).bin");
    std::ofstream(set / "Broken.cue") << "FILE \"missing.bin\" BINARY\n TRACK 01 MODE1/2352\n";
    CHECK(resolve_pick(set / "Broken.cue").error.find("not beside it") != std::string::npos);
}

void test_folder_import(const fs::path& scratch) {
    // the disc layout (SETUP\data, SETUP\med\Movies), any case
    const fs::path disc = scratch / "disc";
    fs::create_directories(disc / "Setup" / "DATA" / "Music");
    fs::create_directories(disc / "Setup" / "med" / "movies");
    std::ofstream(disc / "Setup" / "DATA" / "thawk2.EXE") << "exe";
    std::ofstream(disc / "Setup" / "DATA" / "all.pkr") << "pkr!";
    std::ofstream(disc / "Setup" / "DATA" / "Music" / "LTIX01.DAT") << "music";
    std::ofstream(disc / "Setup" / "med" / "movies" / "intro.bik") << "movie";
    const ImportPlan plan = plan_import(disc);
    CHECK(plan.error.empty() && plan.kind == ImportSource::Folder && plan.items.size() == 4 && plan.total_bytes() == 3 + 4 + 5 + 5);
    bool music = false, movies = false;
    for (const ImportItem& item : plan.items) {
        music = music || item.target == "Music/LTIX01.DAT";
        movies = movies || item.target == "med/Movies/intro.bik";
    }
    CHECK(music && movies);
    CHECK(!plan_import(scratch / "nothing-here").error.empty());

    const GameCheck missing = check_game_folder(scratch / "nothing-here", scratch / "unpacked");
    CHECK(!missing.usable() && missing.summary() == "ALL.PKR is missing");
    const GameCheck wrong = check_game_folder(disc / "Setup" / "DATA", scratch / "unpacked");
    CHECK(!wrong.exe.empty() && !wrong.pkr.empty() && !wrong.exe_supported() && !wrong.usable() && wrong.music);
    CHECK(wrong.build == GameBuild::Unknown && wrong.summary().find("isn't a version THPSource2 can use") != std::string::npos);

    // the builds by their SHA-256: the Value re-release and the original 2000 release's unprotected executable run, the 2000 disc's own is named
    CHECK(build_of_sha256(kCanonicalSha256) == GameBuild::ValueRerelease && build_of_sha256(kOriginal2000Sha256) == GameBuild::Original2000);
    CHECK(build_of_sha256(kProtectedDiscSha256) == GameBuild::Original2000Protected && build_of_sha256(std::string(64, '0')) == GameBuild::Unknown);
    CHECK(build_supported(GameBuild::ValueRerelease) && build_supported(GameBuild::Original2000));
    CHECK(!build_supported(GameBuild::Original2000Protected) && !build_supported(GameBuild::Unknown));
    CHECK(build_problem(GameBuild::Original2000, kOriginal2000Sha256).empty());
    CHECK(build_problem(GameBuild::Original2000Protected, kProtectedDiscSha256).find("copy-protected") != std::string::npos);

    // a picked file: THawk2.exe or ALL.PKR stands for its folder, the disc's SETUP\data for the SETUP folder, the disc's SETUP.EXE for the disc
    std::ofstream(disc / "SETUP.EXE") << "MZ";
    CHECK(resolve_pick(disc / "Setup" / "DATA" / "thawk2.EXE").folder == disc / "Setup");
    CHECK(resolve_pick(disc / "SETUP.EXE").folder == disc);
    CHECK(resolve_pick(disc).folder == disc);
    std::ofstream(scratch / "other.exe") << "MZ not an installer";
    std::ofstream(scratch / "game.7z") << "7z";
    CHECK(resolve_pick(scratch / "other.exe").error.find("is a program") != std::string::npos);
    CHECK(resolve_pick(scratch / "game.7z").error.find("unpack it first") != std::string::npos);
    CHECK(!resolve_pick(scratch / "missing.iso").error.empty());

    // an installed game with its movies beside it in Movies (as a repack installs it): used where it is, the movies found
    const fs::path repack = scratch / "repack";
    fs::create_directories(repack / "Music");
    fs::create_directories(repack / "Movies");
    std::ofstream(repack / "THawk2.exe") << "exe";
    std::ofstream(repack / "ALL.PKR") << "pkr!";
    std::ofstream(repack / "Music" / "LTIX00.dat") << "music";
    std::ofstream(repack / "Movies" / "Intro.dat") << "movie";
    const GameCheck installed = check_game_folder(repack, scratch / "unpacked");
    CHECK(installed.music && installed.movies);
    CHECK(resolve_pick(repack / "THawk2.exe").folder == repack);
    const ImportPlan copy = plan_import(repack);
    CHECK(copy.error.empty() && copy.items.size() == 4 &&
          std::any_of(copy.items.begin(), copy.items.end(), [](const ImportItem& i) { return i.target == "med/Movies/Intro.dat"; }));

    // "Movies and music too": what is left out without the tick is what Storage counts; the menus' sounds and the levels' clips come either way
    std::ofstream(repack / "Music" / "ltix16.DAT") << "a song";
    std::ofstream(repack / "Movies" / "ny.dat") << "clip";
    ImportPlan part = plan_import(repack);
    CHECK(part.media && part.media_bytes() == 11 && part.total_bytes() == 3 + 4 + 5 + 5 + 6 + 4 && import_room(part, scratch / "part") == part.total_bytes());
    part.media = false;
    CHECK(part.total_bytes() == 3 + 4 + 5 + 4 && import_room(part, scratch / "part") == part.total_bytes());
    std::vector<std::string> kept;
    for (const ImportItem& item : part.items) {
        if (part.copies(item)) {
            kept.push_back(item.target);
        }
    }
    std::sort(kept.begin(), kept.end());
    CHECK((kept == std::vector<std::string>{"ALL.PKR", "Music/LTIX00.dat", "THawk2.exe", "med/Movies/ny.dat"}));
    // the copy itself, with a THawk2.exe of the right build where the disc is extracted
    std::error_code ec;
    if (const fs::path exe = fs::path(__FILE__).parent_path() / "../../../../build/disc/files/SETUP/data/THawk2.exe"; fs::is_regular_file(exe, ec)) {
        fs::copy_file(exe, repack / "THawk2.exe", fs::copy_options::overwrite_existing);
        ImportProgress progress;
        std::string error;
        part = plan_import(repack);
        part.media = false;
        const fs::path to = scratch / "part";
        CHECK(run_import(part, to, progress, error) && progress.done == part.total_bytes() && fs::exists(to / "Music" / "LTIX00.dat") && fs::exists(to / "med" / "Movies" / "ny.dat"));
        CHECK(media_files(Media::Movies, to, {}).empty() && media_files(Media::Music, to, {}).empty());
        part.media = true;   // again with the tick: only they are missing
        CHECK(import_room(part, to) == 11 && run_import(part, to, progress, error) && media_files(Media::Movies, to, {}).size() == 1 && game_song_tracks(to) == std::vector<int>{16});
        part.media = false;   // and without it: they stay
        CHECK(run_import(part, to, progress, error) && game_song_tracks(to).size() == 1);
    }
}

// A zip of `files` (name, bytes, deflated or stored)
void write_zip(const fs::path& path, const std::vector<std::tuple<std::string, std::string, bool>>& files) {
    std::string out, directory;
    auto put16 = [](std::string& s, unsigned v) {
        s += static_cast<char>(v & 0xff);
        s += static_cast<char>((v >> 8) & 0xff);
    };
    auto put32 = [&](std::string& s, std::uint32_t v) {
        put16(s, v & 0xffff);
        put16(s, v >> 16);
    };
    for (const auto& [name, data, packs] : files) {
        std::string packed = data;
        if (packs) {
            z_stream z{};
            deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            packed.assign(deflateBound(&z, static_cast<uLong>(data.size())), '\0');
            z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
            z.avail_in = static_cast<uInt>(data.size());
            z.next_out = reinterpret_cast<Bytef*>(packed.data());
            z.avail_out = static_cast<uInt>(packed.size());
            deflate(&z, Z_FINISH);
            packed.resize(z.total_out);
            deflateEnd(&z);
        }
        const std::uint32_t crc = crc32(0, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size()));
        const std::uint32_t offset = static_cast<std::uint32_t>(out.size());
        out += "PK\x03\x04";
        put16(out, 20);
        put16(out, 0);
        put16(out, packs ? 8 : 0);
        put32(out, 0);
        put32(out, crc);
        put32(out, static_cast<std::uint32_t>(packed.size()));
        put32(out, static_cast<std::uint32_t>(data.size()));
        put16(out, static_cast<unsigned>(name.size()));
        put16(out, 0);
        out += name + packed;
        directory += "PK\x01\x02";
        put16(directory, 20);
        put16(directory, 20);
        put16(directory, 0);
        put16(directory, packs ? 8 : 0);
        put32(directory, 0);
        put32(directory, crc);
        put32(directory, static_cast<std::uint32_t>(packed.size()));
        put32(directory, static_cast<std::uint32_t>(data.size()));
        put16(directory, static_cast<unsigned>(name.size()));
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put32(directory, 0);
        put32(directory, offset);
        directory += name;
    }
    const std::uint32_t start = static_cast<std::uint32_t>(out.size());
    out += directory + "PK\x05\x06";
    put32(out, 0);
    put16(out, static_cast<unsigned>(files.size()));
    put16(out, static_cast<unsigned>(files.size()));
    put32(out, static_cast<std::uint32_t>(directory.size()));
    put32(out, start);
    put16(out, 0);
    std::ofstream(path, std::ios::binary) << out;
}

void test_zip(const fs::path& scratch) {
    // an installed game, zipped: its files are taken straight out of the zip (the exe checked first, as from a folder)
    const std::string pkr(70000, 'k');
    write_zip(scratch / "game.zip", {{"THPS2/ALL.PKR", pkr, true}, {"THPS2/THawk2.exe", "MZ not the game", false},
                                     {"THPS2/Music/LTIX00.dat", "music", true}, {"THPS2/Movies/Intro.dat", "movie", false}, {"readme.txt", "hi", true}});
    std::string error;
    auto zip = ZipArchive::open(scratch / "game.zip", error);
    CHECK(zip && zip->entries().size() == 5 && zip->find("thps2/all.pkr") != nullptr);
    std::vector<std::uint8_t> bytes;
    CHECK(zip && zip->read(*zip->find("THPS2/ALL.PKR"), bytes, ~0ull, error) && std::string(bytes.begin(), bytes.end()) == pkr);
    CHECK(resolve_pick(scratch / "game.zip").file == scratch / "game.zip");
    ImportPlan plan = plan_import(scratch / "game.zip");
    CHECK(plan.error.empty() && plan.kind == ImportSource::Zip && plan.unpack.empty() && plan.items.size() == 4 && plan.items[0].target == "THawk2.exe");
    CHECK(std::any_of(plan.items.begin(), plan.items.end(), [](const ImportItem& i) { return i.target == "med/Movies/Intro.dat"; }));
    // checked before anything is imported: the exe read straight out of the zip
    CHECK(check_planned_exe(plan, scratch / "check").find("isn't a version THPSource2 can use") != std::string::npos);
    ImportProgress progress;
    const fs::path game = scratch / "zip.game";
    CHECK(!run_import(plan, game, progress, error) && error.find("isn't a version THPSource2 can use") != std::string::npos);
    CHECK(read_file(game / "THawk2.exe") == "MZ not the game" && !fs::exists(game / "ALL.PKR"));

    // a zip of a disc set: the data track its cue sheet names is unpacked into the destination for a moment, read, and removed
    write_image(scratch / "zip-track.bin", build_iso("MZ disc exe", "pkr"), 2352, 24);
    write_zip(scratch / "disc.zip", {{"Game (Track 2).bin", std::string(3000, '\0'), true}, {"Game.cue", "FILE \"Game (Track 1).bin\" BINARY\n TRACK 01 MODE2/2352\n", true},
                                     {"Game (Track 1).bin", read_file(scratch / "zip-track.bin"), true}});
    plan = plan_import(scratch / "disc.zip");
    CHECK(plan.error.empty() && plan.kind == ImportSource::Zip && plan.inner == "Game (Track 1).bin" && plan.unpack.size() == 1 && !plan.note.empty());
    // and out of a disc image inside a zip, unpacked only for the check and removed after
    CHECK(check_planned_exe(plan, scratch / "check").find("isn't a version THPSource2 can use") != std::string::npos && !fs::exists(scratch / "check"));
    const fs::path disc_game = scratch / "disc.game";
    std::vector<std::string> said;
    progress.log = [&said](const std::string& line) { said.push_back(line); };
    CHECK(!run_import(plan, disc_game, progress, error) && error.find("isn't a version THPSource2 can use") != std::string::npos);
    CHECK(read_file(disc_game / "THawk2.exe") == "MZ disc exe" && !fs::exists(disc_game / ".unpacking") && said.size() == 2);

    // kept for the import (`keep`): never a copy that cannot be used; one that can (OPENTONY_THAWK2_EXE) is not unpacked twice, and is unpacked again if it has gone
    CHECK(!check_planned_exe(plan, scratch / "check", nullptr, true).empty() && plan.kept.empty() && !fs::exists(scratch / "check"));
    if (const char* real = std::getenv("OPENTONY_THAWK2_EXE"); real != nullptr && *real != '\0') {
        write_image(scratch / "zip-real.bin", build_iso(read_file(real), "pkr"), 2352, 24);
        write_zip(scratch / "real.zip", {{"Game.bin", read_file(scratch / "zip-real.bin"), true}});
        for (const bool gone : {false, true}) {
            plan = plan_import(scratch / "real.zip");
            const std::uint64_t room = import_room(plan, disc_game);
            CHECK(check_planned_exe(plan, scratch / "check", nullptr, true).empty() && plan.kept == scratch / "check" && import_room(plan, disc_game) < room);
            CHECK(read_file(scratch / "check" / "Game.bin") == read_file(scratch / "zip-real.bin"));
            if (gone) {
                fs::remove_all(plan.kept);
            }
            said.clear();
            fs::remove_all(disc_game);
            CHECK(run_import(plan, disc_game, progress, error) && read_file(disc_game / "THawk2.exe") == read_file(real) && read_file(disc_game / "ALL.PKR") == "pkr");
            CHECK(said.size() == (gone ? 2u : 1u) && !fs::exists(scratch / "check") && !fs::exists(disc_game / ".unpacking"));
        }
        CHECK(check_planned_exe(plan, scratch / "check").empty() && plan.kept.empty() && !fs::exists(scratch / "check"));
    }

    write_zip(scratch / "nothing.zip", {{"readme.txt", "hi", true}});
    CHECK(plan_import(scratch / "nothing.zip").error.find("no game files") != std::string::npos);
    write_zip(scratch / "nested.zip", {{"THPS2.7z", "7z", false}});
    CHECK(plan_import(scratch / "nested.zip").error.find("unpack it first") != std::string::npos);
    // a damaged entry is refused by its CRC
    std::string damaged = read_file(scratch / "game.zip");
    damaged[damaged.find("MZ not the game")] = 'X';
    std::ofstream(scratch / "damaged.zip", std::ios::binary) << damaged;
    zip = ZipArchive::open(scratch / "damaged.zip", error);
    CHECK(zip && !zip->extract(*zip->find("THPS2/THawk2.exe"), scratch / "damaged.exe", {}, error) && error.find("CRC") != std::string::npos);
}

// A folder of downloads: every copy of the game in it and one level down is found once (a cue sheet, its tracks), the ones that cannot be checked
// without unpacking ranked by kind and by a name that says another language last, the ones whose THawk2.exe is of no supported build refused with
// the reason, and an archive this launcher cannot open named only when it is named as the game. Run after test_zip (zip-track.bin).
void test_scan_folder(const fs::path& scratch) {
    const fs::path downloads = scratch / "downloads";
    fs::create_directories(downloads / "Disc set");
    fs::create_directories(downloads / "Installed" / "THPS2");
    const std::string track = read_file(scratch / "zip-track.bin");
    write_zip(downloads / "THPS2_Win_DE_CD.zip", {{"Game.bin", track, true}});
    write_zip(downloads / "THPS2_Win_EN_CD.zip", {{"Game.bin", track, true}});
    write_zip(downloads / "photos.zip", {{"readme.txt", "hi", true}});
    std::ofstream(downloads / "Disc set" / "Game (Track 1).bin", std::ios::binary) << track;
    std::ofstream(downloads / "Disc set" / "Game (Track 2).bin") << std::string(5000, '\0');
    std::ofstream(downloads / "Disc set" / "Game.cue") << "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n"
                                                       << "FILE \"Game (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n";
    std::ofstream(downloads / "Installed" / "THPS2" / "THawk2.exe") << "MZ not the game";   // a game folder in a subfolder: found
    std::ofstream(downloads / "Installed" / "THPS2" / "ALL.PKR") << "pkr";
    std::ofstream(downloads / "Tony Hawk 2.7z") << "7z";
    std::ofstream(downloads / "holiday.7z") << "7z";
    std::ofstream(downloads / "notes.txt") << "hi";

    const FolderScan scan = scan_folder(downloads);
    CHECK(scan.found.size() == 2 && scan.refused.size() == 2 && scan.skipped.size() == 1);
    if (scan.found.size() == 2) {
        CHECK(scan.found[0].path.filename() == "THPS2_Win_EN_CD.zip" && scan.found[1].path.filename() == "THPS2_Win_DE_CD.zip");
        CHECK(scan.found[0].release.empty() && scan.found[0].rank < scan.found[1].rank);
    }
    if (scan.refused.size() == 2) {   // the installed game (a folder ranks first), then the disc set's data track, once; both refused by THawk2.exe
        CHECK(scan.refused[0].path == downloads / "Installed" / "THPS2" && scan.refused[1].path.filename() == "Game (Track 1).bin");
        CHECK(scan.refused[1].problem.find("isn't a version THPSource2 can use") != std::string::npos);
    }
    CHECK(scan.skipped.size() == 1 && scan.skipped[0] == "Tony Hawk 2.7z");
    // picked from its parent, and a folder with nothing of the game finds nothing
    const FolderScan installed = scan_folder(downloads / "Installed");
    CHECK(installed.found.empty() && installed.refused.size() == 1 && installed.refused[0].path == downloads / "Installed" / "THPS2");
    const FolderScan empty = scan_folder(scratch / "nothing-here");
    CHECK(empty.found.empty() && empty.refused.empty() && empty.skipped.empty());
}

std::vector<std::uint8_t> lzma_plain() {
    std::vector<std::uint8_t> out;
    const char* phrase = "Tony Hawk's Pro Skater 2 ";
    for (int i = 0; i < 24000; ++i) {
        out.push_back((i / 600) % 3 ? static_cast<std::uint8_t>(((i * 7) ^ (i >> 5) ^ (i / 97)) & 0xFF) : static_cast<std::uint8_t>(phrase[i % 25]));
    }
    return out;
}

void test_compression() {
    const std::vector<std::uint8_t> plain = lzma_plain();
    for (const bool two : {false, true}) {
        const std::uint8_t* data = two ? kLzma2Vector : kLzma1Vector;
        const std::size_t size = two ? sizeof kLzma2Vector : sizeof kLzma1Vector;
        for (const std::uint64_t limit : {~0ull, 1000ull, 23999ull}) {
            std::size_t at = 0;
            std::vector<std::uint8_t> out;
            std::string error;
            const LzmaRead read = [&](std::uint8_t* o, std::size_t n) {
                n = std::min(n, size - at);
                std::memcpy(o, data + at, n);
                at += n;
                return n;
            };
            const LzmaWrite write = [&](const std::uint8_t* d, std::size_t n) {
                out.insert(out.end(), d, d + n);
                return true;
            };
            const bool ok = two ? lzma2_decode(read, write, limit, error) : lzma1_decode(read, write, limit, error);
            const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(limit, plain.size()));
            CHECK(ok && out.size() == want && std::equal(out.begin(), out.end(), plain.begin()));
        }
        // cut short: what came before is written and the reason given
        std::size_t at = 0;
        std::vector<std::uint8_t> out;
        std::string error;
        const LzmaRead half = [&](std::uint8_t* o, std::size_t n) {
            n = std::min(n, size / 2 - at);
            std::memcpy(o, data + at, n);
            at += n;
            return n;
        };
        const LzmaWrite write = [&](const std::uint8_t* d, std::size_t n) {
            out.insert(out.end(), d, d + n);
            return true;
        };
        CHECK(!(two ? lzma2_decode(half, write, ~0ull, error) : lzma1_decode(half, write, ~0ull, error)) && error.find("cut short") != std::string::npos);
        CHECK(!out.empty() && out.size() < plain.size() && std::equal(out.begin(), out.end(), plain.begin()));
    }
    // the digests an installer keeps of its files
    auto sha1 = [](const std::string& s) {
        Sha1 h;
        h.update(s.data(), s.size());
        return hex_of(h.digest());
    };
    auto md5 = [](const std::string& s) {
        Md5 h;
        h.update(s.data(), s.size());
        return hex_of(h.digest());
    };
    CHECK(sha1("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709" && sha1("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(sha1(std::string(1000000, 'a')) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
    CHECK(md5("") == "d41d8cd98f00b204e9800998ecf8427e" && md5("abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(md5(std::string(1000000, 'a')) == "7707d6ae4e027c70eea2a935c2296f21");
}

// A 32-bit PE file based at 0x00400000 with a code section and a data section holding `data`
std::vector<std::uint8_t> synthetic_pe(const std::string& data) {
    std::vector<std::uint8_t> pe(0x400 + 0x200 + 0x200, 0);
    auto put32 = [&](std::size_t at, std::uint32_t v) { std::memcpy(pe.data() + at, &v, 4); };
    auto put16 = [&](std::size_t at, std::uint16_t v) { std::memcpy(pe.data() + at, &v, 2); };
    pe[0] = 'M';
    pe[1] = 'Z';
    put32(0x3c, 0x80);
    std::memcpy(pe.data() + 0x80, "PE\0\0", 4);
    put16(0x80 + 4, 0x14c);
    put16(0x80 + 6, 2);
    put16(0x80 + 20, 0xe0);
    put16(0x80 + 24, 0x10b);
    put32(0x80 + 24 + 28, 0x00400000u);
    const std::size_t table = 0x80 + 24 + 0xe0;
    std::memcpy(pe.data() + table, ".text", 5);
    put32(table + 8, 0x200);
    put32(table + 12, 0x1000);
    put32(table + 16, 0x200);
    put32(table + 20, 0x400);
    put32(table + 36, 0x60000020u);
    std::memcpy(pe.data() + table + 40, ".data", 5);
    put32(table + 48, 0x200);
    put32(table + 52, 0x2000);
    put32(table + 56, 0x200);
    put32(table + 60, 0x600);
    put32(table + 76, 0xc0000040u);
    std::memcpy(pe.data() + 0x600, data.data(), std::min<std::size_t>(data.size(), 0x200));
    return pe;
}

void test_exe_identity() {
    namespace image = opentony::static_image;
    std::string error, sha;
    const std::vector<std::uint8_t> plain = synthetic_pe("tables");
    const auto table = image::sections_of(plain, error);
    CHECK(table.size() == 2 && error.empty());
    const auto parts = image::data_sections(plain, table);
    CHECK(parts.size() == 1 && parts[0].va == 0x00402000u && parts[0].size == 0x200);
    const std::vector<std::uint8_t> img = image::image_of(parts);
    CHECK(img.size() == 4 + 5 * 4 + 8 + 0x200 && std::memcmp(img.data(), "OTSD", 4) == 0);
    CHECK(build_of_exe_bytes(plain, sha) == GameBuild::Unknown && sha.size() == 64);
    // a wrapped executable of no known build: named copy-protected
    CHECK(build_of_exe_bytes(synthetic_pe(std::string("xx") + "BoG_ *90.0&!!  Yy>"), sha) == GameBuild::Original2000Protected);
    std::vector<std::uint8_t> other_base = plain;
    other_base[0x80 + 24 + 28 + 2] = 0x10;   // based at 0x00100000... not the game
    CHECK(image::sections_of(other_base, error).empty() && !error.empty());
    CHECK(build_of_exe_bytes({'M', 'Z'}, sha) == GameBuild::Unknown);
    // the variants table names real builds only
    CHECK(image::find_variant(std::string(64, '0')) == nullptr);
    for (const auto& v : opentony::exe_variants::kVariants) {
        CHECK(image::find_variant(v.data_sha256) == &v && v.first_patch + v.patch_count <= std::size(opentony::exe_variants::kPatches));
    }
    // OPENTONY_THAWK2_VARIANTS: THawk2.exe files (';' between them) that must each be a supported build (a rebuilt Value exe, the 2000 disc's readable one)
    if (const char* list = std::getenv("OPENTONY_THAWK2_VARIANTS"); list != nullptr && *list != '\0') {
        std::string all = list;
        for (std::size_t start = 0; start <= all.size();) {
            std::size_t end = all.find(';', start);
            if (end == std::string::npos) {
                end = all.size();
            }
            const std::string one = all.substr(start, end - start);
            start = end + 1;
            if (one.empty()) {
                continue;
            }
            std::string variant;
            const GameBuild build = build_of_exe(one, sha, &variant);
            CHECK(build_supported(build));
            std::printf("launcher_core_test: %s: build %d %s\n", one.c_str(), static_cast<int>(build), variant.c_str());
        }
    }
}

// OPENTONY_INNO_SETUP: an Inno Setup installer of the game (a repack's Setup.exe beside its -1.bin): its file list, the plan, and its THawk2.exe out
void test_real_installer(const fs::path& scratch) {
    const char* path = std::getenv("OPENTONY_INNO_SETUP");
    if (path == nullptr || *path == '\0') {
        std::printf("launcher_core_test: OPENTONY_INNO_SETUP not set, the installer reader is not checked\n");
        return;
    }
    CHECK(InnoInstaller::is_installer(path));
    std::string error;
    auto installer = InnoInstaller::open(path, error);
    CHECK(installer != nullptr);
    if (!installer) {
        std::fprintf(stderr, "  %s\n", error.c_str());
        return;
    }
    const ImportPlan plan = plan_import(path);
    CHECK(plan.error.empty() && plan.kind == ImportSource::Installer && plan.items.size() > 2 && plan.items[0].target == "THawk2.exe");
    std::size_t exe = installer->files().size();
    for (std::size_t k = 0; k < installer->files().size(); ++k) {
        if (installer->files()[k].path == plan.items[0].source) {
            exe = k;
        }
    }
    CHECK(exe < installer->files().size() && installer->extract({{exe, scratch / "inno" / "THawk2.exe"}}, {}, error));
    std::string sha;
    CHECK(build_supported(build_of_exe(scratch / "inno" / "THawk2.exe", sha)));
    // every file, the chunks side by side (each checked against the installer's own sum), and stopped half-way: nothing half-written stays
    ImportProgress progress;
    CHECK(run_import(plan, scratch / "inno-all", progress, error) && progress.done == plan.total_bytes());
    progress.cancel = true;
    CHECK(!run_import(plan, scratch / "inno-stopped", progress, error) && error == "cancelled");
    for (const fs::directory_entry& left : fs::recursive_directory_iterator(scratch / "inno-stopped")) {
        CHECK(left.path().extension() != ".part");
    }
}

void test_real_tables() {
    const char* path = std::getenv("OPENTONY_THAWK2_EXE");
    if (path == nullptr || *path == '\0') {
        std::printf("launcher_core_test: OPENTONY_THAWK2_EXE not set, the retail table reader is checked on synthetic tables only\n");
        return;
    }
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::string error;
    const auto tables = read_retail_tables(bytes, error);
    CHECK(tables.has_value());
    if (!tables) {
        std::fprintf(stderr, "  %s\n", error.c_str());
        return;
    }
    CHECK(tables->key_names[0x39] == "SPACE" && tables->key_names[0x50] == "PAD2" && tables->key_names[3] == "2 ");
    CHECK(!key_bindable(*tables, 3) && key_bindable(*tables, 0x39));
    CHECK(tables->default_keys[0][0] == 0x50 && tables->default_keys[0][1] == 0x39 && tables->default_keys[0][2] == 0x1c);   // JUMP=PAD2,SPACE,RETURN
    CHECK(tables->default_pad[0] == 1 && tables->default_pad[3] == 0 && tables->default_pad[8] == 9 && tables->default_pad[9] == 8);
    CHECK(tables->load_order[8] == 10 && tables->load_order[12] == 8);   // UP is read ninth, PAUSE thirteenth
    const Bindings defaults = default_bindings(*tables);
    CHECK(find_conflicts(defaults, *tables).empty());
    IniFile ini;
    write_bindings(ini, defaults, *tables);
    std::vector<std::string> problems;
    CHECK(same_keys(read_bindings(ini, *tables, &problems), defaults) && problems.empty());
}

// OPENTONY_DISC_IMAGE: a Tony Hawk's Pro Skater 2 PC disc (game/THPS2.img, the Value re-release in raw Mode 2 sectors, or the original 2000 disc in raw
// Mode 1): the import finds the game's files and the THawk2.exe it copies out is a known build
void test_real_disc(const fs::path& scratch) {
    const char* path = std::getenv("OPENTONY_DISC_IMAGE");
    if (path == nullptr || *path == '\0') {
        std::printf("launcher_core_test: OPENTONY_DISC_IMAGE not set, the disc-image reader is checked on built images only\n");
        return;
    }
    const ImportPlan plan = plan_import(path);
    CHECK(plan.error.empty() && plan.kind == ImportSource::DiscImage);
    bool pkr = false, music = false, movies = false;
    for (const ImportItem& item : plan.items) {
        pkr = pkr || (item.target == "ALL.PKR" && item.size > 100000000);
        music = music || item.target.rfind("Music/", 0) == 0;
        movies = movies || item.target.rfind("med/Movies/", 0) == 0;
    }
    CHECK(pkr && music && movies);
    std::string error;
    auto image = DiscImage::open(path, error);
    const auto exe = image ? image->find("SETUP/data/THawk2.exe") : std::nullopt;
    CHECK(exe.has_value());
    if (exe) {
        const fs::path out = scratch / "THawk2.exe";
        CHECK(image->extract(*exe, out, {}) && build_of_sha256(sha256_file(out)) != GameBuild::Unknown);
    }
    std::printf("launcher_core_test: disc image %s: %zu files, %llu bytes to import\n", path, plan.items.size(), static_cast<unsigned long long>(plan.total_bytes()));
}

// The player's own sound files: names, tags, added folders and the background index (core/music_index.hpp)
void test_music_files(const fs::path& scratch) {
    namespace music = opentony::music;
    const auto named = [](const char* stem) {
        music::Track track;
        music::name_from_file(track, stem);
        return track.band + "|" + track.title;
    };
    CHECK(named("Motorhead - Ace of Spades") == "Motorhead|Ace of Spades" && named("Loose Song") == "|Loose Song" && named("03 - AFI - The Boy") == "AFI|The Boy");
    CHECK(named("03. The Boy") == "|The Boy" && named("03 The Boy") == "|The Boy" && named("12 - Title") == "|Title" && named("04) X") == "|X");
    CHECK(named("311 - Down") == "311|Down" && named("99 Luftballons") == "|99 Luftballons" && named("50 Cent - In Da Club") == "50 Cent|In Da Club" && named("1979") == "|1979");
    CHECK(named("24.7 Spyz - Jungle Boogie") == "24.7 Spyz|Jungle Boogie" && named("07") == "|07" && named("- odd") == "|- odd" && named("A - ") == "|A -");
    CHECK(music::clean_tag(" Bj\xc3\xb6rk\n") == "Bj\xc3\xb6rk" && music::clean_tag("Bj\xf6rk") == "Bj\xc3\xb6rk" && music::clean_tag("a\tb") == "a b" && music::clean_tag("\xe6\x9d") == "\xc3\xa6\xc2\x9d");
    CHECK(music::clean_tag(std::string(199, 'a') + "\xc3\xb6") == std::string(199, 'a'));
    for (const char* good : {"a.mp3", "a.MP3", "a.m4a", "a.aac", "a.flac", "a.ogg", "a.opus", "a.wav", "a.wma", "a.aiff", "a.aif", "a.bik"}) {
        CHECK(music::is_track_file(good));
    }
    CHECK(!music::is_track_file("cover.jpg") && !music::is_track_file("._a.mp3") && !music::is_track_file("list.m3u") && !music::is_track_file("mp3"));

    const fs::path root = scratch / "OwnMusic", added = scratch / "M\u00fasic library", away = scratch / "away";
    const auto write = [](const fs::path& file, const std::string& text) {
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << text;
    };
    write(root / "loose.mp3", "x");
    write(added / "B" / "02 second.mp3", "x");
    write(added / "B" / "01 first.flac", "x");
    write(added / "a.ogg", "x");
    write(added / "broken.wma", "bad");
    write(added / "cover.jpg", "x");
    const std::string path = music::utf8(added), gone = music::utf8(away);
    const music::Folder folder = music::scan_added(path);
    CHECK(folder.name == "dir:" + path && folder.pack_name == "M\xc3\xbasic library" && !folder.missing && folder.tracks.size() == 4);
    CHECK(folder.tracks.size() == 4 && folder.tracks[0].title == "a" && folder.tracks[1].title == "first" && folder.tracks[2].title == "second" && folder.tracks[3].title == "broken");
    CHECK(music::scan_added(gone).missing && music::scan_added(gone).tracks.empty());

    int asked = 0;
    const SoundReader reader = [&asked](const fs::path& file) -> std::optional<SoundInfo> {
        ++asked;
        if (file.extension() == ".wma") {
            return SoundInfo{"", "", 0.0, false};
        }
        return SoundInfo{file.extension() == ".ogg" ? "" : "T " + file.stem().string(), "Band\xf6", 61.5, true};
    };
    const fs::path cache = scratch / "songs.tsv";
    MusicIndex index;
    MusicIndex::Shown shown;
    const auto all = [&] {
        index.start(root, {path, gone}, cache, reader);
        index.wait(20.0);
        CHECK(index.take(shown) && !shown.listing && !shown.reading && shown.packs.size() == 1 && shown.added.size() == 2 && shown.added[1].missing);
        CHECK(shown.added[0].tracks[0].title == "a" && shown.added[0].tracks[0].band == "Band\xc3\xb6" && shown.added[0].tracks[1].title == "T 01 first" && shown.added[0].tracks[1].seconds == 61.5);
        CHECK(shown.added[0].tracks[3].bad && !index.take(shown));
    };
    all();
    CHECK(asked == 5);
    all();   // from the cache, but for the one that would not play
    CHECK(asked == 6);
    write(added / "a.ogg", "another song");
    all();   // a changed file is read again
    CHECK(asked == 8);
    fs::rename(added, scratch / "unplugged");   // the drive is away: its songs' tags are kept
    index.start(root, {path}, cache, reader);
    index.wait(20.0);
    CHECK(index.take(shown) && shown.added.size() == 1 && shown.added[0].missing && asked == 8);
    fs::rename(scratch / "unplugged", added);
    all();
    CHECK(asked == 9);
    const std::vector<Album> albums = with_packs({}, shown.added);
    CHECK(albums.size() == 1 && albums[0].name == "M\xc3\xbasic library" && albums[0].songs.size() == 3 && albums[0].songs[0].seconds == 61.5);
    {   // two folders of the same name are two albums that can be told apart (the page finds the album shown by its name)
        std::vector<music::Folder> twins = {shown.added[0], shown.added[0]};
        twins[1].name = "dir:E:/M\xc3\xbasic library";
        const std::vector<Album> two = with_packs({}, twins);
        CHECK(two.size() == 3 && two[1].name == "M\xc3\xbasic library" && two[2].name == "E:/M\xc3\xbasic library");
    }

    {   // Add folder: the same one twice, one inside another, one that holds others
        for (const char* folder : {"Lib/Rock/Live", "Lib/Jazz", "Lib2"}) {
            fs::create_directories(scratch / folder);
        }
        const auto at = [&](const char* folder) { return music::utf8(scratch / folder); };
        std::vector<std::string> dirs, off;
        const auto add = [&](const fs::path& folder) { return add_song_folder(folder, root, dirs, off); };
        fs::create_directories(root / "Pack");
        CHECK(add(scratch / "Lib/Rock") == FolderAdded::Yes && add(scratch / "Lib/Rock/") == FolderAdded::Already && add(scratch / "Lib/Rock/Live") == FolderAdded::Already);
        CHECK(add(root) == FolderAdded::Already && add(root / "Pack") == FolderAdded::Already && add(scratch / "a|b") == FolderAdded::BadName);
        CHECK(add(scratch / "Lib2") == FolderAdded::Yes && add(scratch / "Lib/Jazz") == FolderAdded::Yes && dirs.size() == 3);
        off = {"dir:" + at("Lib/Jazz"), "dir:" + at("Lib2")};
        CHECK(add(scratch / "Lib") == FolderAdded::Yes);
        CHECK((dirs == std::vector<std::string>{at("Lib2"), at("Lib")}) && (off == std::vector<std::string>{"dir:" + at("Lib2")}));
    }

    {   // a library of 5,000
        for (int k = 0; k < 5000; ++k) {
            write(scratch / "Big" / std::to_string(k / 100) / (std::to_string(k) + ".mp3"), "x");
        }
        const auto from = std::chrono::steady_clock::now();
        index.start(root, {music::utf8(scratch / "Big")}, scratch / "big.tsv", reader);
        CHECK(std::chrono::steady_clock::now() - from < std::chrono::milliseconds(200));   // the window's thread does not wait
        index.wait(30.0);
        CHECK(index.take(shown) && shown.added[0].tracks.size() == 5000 && shown.added[0].tracks[4999].seconds == 61.5);
        index.start(root, {music::utf8(scratch / "Big")}, scratch / "none.tsv", [](const fs::path&) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); return std::optional<SoundInfo>(); });
        index.wait(10.0, false);
        const auto stopping = std::chrono::steady_clock::now();
        index.stop();
        CHECK(std::chrono::steady_clock::now() - stopping < std::chrono::milliseconds(900));   // closing the launcher does not wait for the rest
    }

    // the settings: kept, and only the ticked folders reach the game
    Settings s = default_settings();
    CHECK(s.music_dirs.empty());
    s.music_dirs = path + "|D:/Songs";
    s.music_folders_off = "dir:D:/Songs|.";
    IniFile ini;
    write_settings(ini, s);
    s = read_settings(IniFile::parse(ini.text()));
    const auto dirs = [](const Settings& of) {
        for (const auto& [key, text] : launch_environment(of, "", 0, "C:\\Mods\\Music")) {
            if (key == "OT_MUSIC_DIRS") {
                return text;
            }
        }
        return std::string("<absent>");
    };
    CHECK(s.music_dirs == path + "|D:/Songs" && dirs(s).empty());
    s.custom_music = true;
    CHECK(dirs(s) == path);

    std::mt19937 random(3);
    music::Playlist longer(6, false, random);
    longer.continue_after(2);   // the list grew while its third song played
    CHECK(longer.request(20, [](int from, int by) { return from + by; }, random) == 3);
}

// The custom soundtrack: the folder scan (src/launcher/music_library.hpp, the game's playlist reads the same), its settings and what reaches the game
void test_music(const fs::path& scratch) {
    namespace music = opentony::music;
    const fs::path root = scratch / "Music";
    fs::create_directories(root / "2001-THPS3-Trax");
    fs::create_directories(root / "Mine" / "Deeper");
    fs::create_directories(root / "Empty");
    const auto touch = [](const fs::path& file) { std::ofstream(file, std::ios::binary) << "BIKf"; };
    touch(root / "2001-THPS3-Trax" / "Motorhead-Ace.bik");
    touch(root / "2001-THPS3-Trax" / "afi-boydestroyed.BIK");
    touch(root / "2001-THPS3-Trax" / "aa-afi.img.wpc");   // album art: not a song
    std::ofstream(root / "2001-THPS3-Trax" / "Pack.INI", std::ios::binary)
        << "\xef\xbb\xbf[PackInfo]\r\nName=Tony Hawk's Pro Skater 3\r\n\r\n[AFI-BoyDestroyed]\r\nband=AFI\r\ntrack_title=The Boy Who Destroyed the World\r\n"
           "[Motorhead-Ace]\r\nband = Motorhead \r\ntrack_title=Ace of Spades\r\n";
    touch(root / "Loose Song.bik");
    touch(root / "Mine" / "Deeper" / "b.bik");
    touch(root / "Mine" / "Deeper" / "A.bik");
    touch(root / "Empty" / "notes.txt");
    const std::vector<music::Folder> folders = music::scan(root);
    CHECK(folders.size() == 3);
    if (folders.size() == 3) {
        CHECK(folders[0].name == "." && folders[0].tracks.size() == 1 && folders[0].tracks[0].title == "Loose Song" && folders[0].tracks[0].band.empty());
        CHECK(folders[1].name == "2001-THPS3-Trax" && folders[1].pack_name == "Tony Hawk's Pro Skater 3" && folders[1].tracks.size() == 2);
        if (folders[1].tracks.size() == 2) {
            CHECK(folders[1].tracks[0].band == "AFI" && folders[1].tracks[0].title == "The Boy Who Destroyed the World");   // the section matched whatever the case
            CHECK(folders[1].tracks[1].band == "Motorhead" && folders[1].tracks[1].title == "Ace of Spades");
        }
        CHECK(folders[2].name == "Mine/Deeper" && folders[2].tracks.size() == 2 && folders[2].tracks[0].title == "A" && folders[2].tracks[1].title == "b");
    }
    CHECK(music::scan(scratch / "no such folder").empty());
    test_music_files(scratch);
    CHECK(music::split_list(" Mine/Deeper | . ||") == std::vector<std::string>({"Mine/Deeper", "."}) && music::join_list({"a", "b c"}) == "a|b c");
    CHECK(music::is_off(music::split_list("a|."), ".") && !music::is_off(music::split_list("a|."), "b"));

    // the playlist moved by the game's own walk: its level songs 16..30 (31 has no length), the next with a length or the one before, wrapping
    const auto walk = [](int from, int direction) {
        int index = from;
        for (int k = 0; k < 32; ++k) {
            index = (index + direction + 32) % 32;
            if (index >= 16 && index <= 30) {
                return index;
            }
        }
        return -1;
    };
    std::mt19937 random(7);
    {
        music::Playlist list(4, false, random);
        CHECK(list.request(23, walk, random) == 0 && list.moved() && list.place() == 0);   // the first request (a random first song) starts the list
        CHECK(list.request(24, walk, random) == 1 && list.moved());                       // a song ended, or TRACK: on
        CHECK(list.request(25, walk, random) == 2);
        CHECK(list.request(24, walk, random) == 1 && list.moved());                       // TRACK's left: back
        CHECK(list.request(24, walk, random) == 1 && !list.moved());                      // the same track again: the same song
        CHECK(list.request(25, walk, random) == 2 && list.request(26, walk, random) == 3);
        CHECK(list.request(27, walk, random) == 0);                                       // past the end: the top again
        CHECK(list.request(26, walk, random) == 3);                                       // back past the top: the end
        CHECK(list.request(30, walk, random) == 0);                                       // a jump (a new level's start): on
        CHECK(list.request(16, walk, random) == 1);                                       // the game's own wrap 30 -> 16 is a step on
        CHECK(list.request(30, walk, random) == 0);                                       // and 16 -> 30 a step back
        for (const int track : {29, 29, 28, 30}) {   // new levels on random tracks (come_back): always on, never the same song or a step back
            const int place = list.place();
            list.come_back();
            (void)list.request(track, walk, random);
            CHECK(list.moved() && list.place() == (place + 1) % 4);
        }
        // a song that cannot be played is passed over: one on, the game's place kept (its next track is still a step on)
        CHECK(list.advance(random) == 1 && list.moved() && list.advance(random) == 2 && list.advance(random) == 3 && list.advance(random) == 0);
        CHECK(list.request(16, walk, random) == 1);
    }
    {
        // shuffled: every song once a round, a new order each round, never the same song twice at the join
        music::Playlist list(20, true, random);
        int index = 16;
        std::size_t last = 99;
        for (int round = 0; round < 25; ++round) {
            std::vector<bool> seen(20, false);
            for (int k = 0; k < 20; ++k) {
                index = walk(index, 1);
                const std::size_t entry = list.request(index, walk, random);
                CHECK(entry < 20 && !seen[entry] && entry != last);
                seen[entry] = true;
                last = entry;
            }
        }
        music::Playlist one(1, true, random);
        CHECK(one.request(20, walk, random) == 0 && one.request(21, walk, random) == 0 && one.request(20, walk, random) == 0);
    }

    Settings s = default_settings();
    CHECK(!s.custom_music && !s.music_shuffle && !s.music_include_default && s.music_now_playing && s.music_folders_off.empty());   // the song title: on, as Enhanced
    s.custom_music = true;
    s.music_shuffle = true;
    s.music_include_default = true;
    s.music_now_playing = false;
    s.music_folders_off = "2001-THPS3-Trax|.";
    IniFile ini;
    write_settings(ini, s);
    const Settings back = read_settings(IniFile::parse(ini.text()));
    CHECK(back.custom_music && back.music_shuffle && back.music_include_default && !back.music_now_playing && back.music_folders_off == "2001-THPS3-Trax|.");
    const auto value = [](const std::vector<std::pair<std::string, std::string>>& env, const char* name) {
        for (const auto& [key, text] : env) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    const auto on = launch_environment(s, "", 0, "C:\\Games\\THPS2\\Mods\\Music");
    CHECK(value(on, "OT_CUSTOM_MUSIC") == "1" && value(on, "OT_MUSIC_DIR") == "C:\\Games\\THPS2\\Mods\\Music" && value(on, "OT_MUSIC_FOLDERS_OFF") == "2001-THPS3-Trax|.");
    CHECK(value(on, "OT_MUSIC_SHUFFLE") == "1" && value(on, "OT_MUSIC_DEFAULT") == "1" && value(on, "OT_MUSIC_NOW_PLAYING").empty());
    // off (or no folder to read): every switch is unset, so nothing of an earlier run leaks and the game plays its own music
    for (const auto& env : {launch_environment(default_settings(), "", 0, "C:\\Games\\THPS2\\Mods\\Music"), launch_environment(s, "")}) {
        for (const char* name : {"OT_CUSTOM_MUSIC", "OT_MUSIC_DIR", "OT_MUSIC_FOLDERS_OFF", "OT_MUSIC_SHUFFLE", "OT_MUSIC_DEFAULT"}) {
            CHECK(value(env, name).empty());
        }
    }
    // the song's name is a HUD setting: it follows its own tick box with the custom soundtrack off, and is unset (retail) when ticked off
    CHECK(value(launch_environment(default_settings(), "", 0, "C:\\Games\\THPS2\\Mods\\Music"), "OT_MUSIC_NOW_PLAYING") == "1");
    CHECK(value(launch_environment(default_settings(), ""), "OT_MUSIC_NOW_PLAYING") == "1");   // on for a new file (Enhanced)
    CHECK(value(launch_environment(s, ""), "OT_MUSIC_NOW_PLAYING").empty());

    // an imported disc with songs (plans PSXAssets.md A2): on with the game's own songs, shuffled, whatever an old file said while the custom soundtrack was off
    const auto with_discs = [&](const Settings& of) { return launch_environment(of, "", 0, "C:\\Mods\\Music", "", "", "", "", "", "", true); };
    Settings disc = default_settings();
    CHECK(value(launch_environment(disc, "", 0, "C:\\Mods\\Music"), "OT_DISC_MUSIC").empty() && value(launch_environment(disc, ""), "OT_MUSIC_BY_LEVEL").empty());
    CHECK(value(with_discs(disc), "OT_DISC_MUSIC") == "1" && value(with_discs(disc), "OT_CUSTOM_MUSIC").empty() && value(with_discs(disc), "OT_MUSIC_DIR").empty() &&
          value(with_discs(disc), "OT_MUSIC_SHUFFLE") == "1" && value(with_discs(disc), "OT_MUSIC_DEFAULT") == "1" && value(with_discs(disc), "OT_MUSIC_BY_LEVEL").empty());
    disc.music_folders_off = "disc:THPS1|disc:THPS3/song16.xa";
    disc.disc_music_original = false;
    disc.disc_music_shuffle = false;
    disc.music_by_level = true;
    write_settings(ini, disc);
    disc = read_settings(IniFile::parse(ini.text()));
    CHECK(value(with_discs(disc), "OT_MUSIC_SHUFFLE").empty() && value(with_discs(disc), "OT_MUSIC_DEFAULT").empty() && value(with_discs(disc), "OT_MUSIC_BY_LEVEL") == "1" &&
          value(with_discs(disc), "OT_MUSIC_FOLDERS_OFF") == "disc:THPS1|disc:THPS3/song16.xa");
    s.music_shuffle = false;   // with the custom soundtrack on its own choices stay
    s.music_include_default = false;
    CHECK(value(with_discs(s), "OT_CUSTOM_MUSIC") == "1" && value(with_discs(s), "OT_DISC_MUSIC") == "1" && value(with_discs(s), "OT_MUSIC_SHUFFLE").empty() &&
          value(with_discs(s), "OT_MUSIC_DEFAULT").empty());

    // a song of the game's own switched off, with no disc and no packs: the rest are a playlist in the game's order; with every song on nothing is set
    Settings songs_off = default_settings();
    CHECK(value(launch_environment(songs_off, ""), "OT_MUSIC_DEFAULT").empty());
    songs_off.music_folders_off = music::game_song_name(16) + "|disc:THPS3/song16.xa";
    const auto no_game_songs = launch_environment(songs_off, "", 0, "", "", "", "", "", "", "", true, "", false);   // THPS2's songs deleted: a disc's play alone
    CHECK(value(no_game_songs, "OT_DISC_MUSIC") == "1" && value(no_game_songs, "OT_MUSIC_DEFAULT").empty());
    CHECK(value(launch_environment(songs_off, ""), "OT_MUSIC_DEFAULT") == "1" && value(launch_environment(songs_off, ""), "OT_MUSIC_SHUFFLE").empty() &&
          value(launch_environment(songs_off, ""), "OT_MUSIC_FOLDERS_OFF") == songs_off.music_folders_off);
    CHECK(!music::game_song_on(music::split_list(songs_off.music_folders_off), 16) && music::game_song_on(music::split_list(songs_off.music_folders_off), 17));
    CHECK(value(launch_environment(songs_off, ""), "OT_SPEED_UNITS") == "metric");
    songs_off.stats_imperial = true;
    CHECK(value(launch_environment(songs_off, ""), "OT_SPEED_UNITS").empty());

    // a disc's soundtrack: THPS3's ambience is no song, a missing file is left out, an unknown one is called by its number; nothing without the manifest
    namespace im = opentony::runtime::imported;
    namespace ls = opentony::runtime::level_set;
    const fs::path discs = scratch / "Discs";
    const fs::path songs = discs / "THPS3" / "music";
    fs::create_directories(songs);
    std::ofstream(songs / im::kSongsFile, std::ios::binary) << im::write_songs({{2, "song02.xa", 1, 37800, 2}, {16, "song16.xa", 1, 37800, 2}, {17, "song17.xa", 1, 37800, 2}, {40, "song40.xa", 1, 37800, 2}});
    for (const char* file : {"song02.xa", "song16.xa", "song40.xa"}) {
        touch(songs / file);
    }
    CHECK(music::scan_disc(discs, ls::kThps3).tracks.empty());
    std::ofstream(discs / "THPS3" / "manifest.ini", std::ios::binary) << "[asset.music]\nversion = " << im::kKinds[im::kMusic].version << "\ncount = 3\n";
    const music::Folder three = music::scan_disc(discs, ls::kThps3);
    CHECK(three.name == "disc:THPS3" && three.pack_name == "THPS3" && three.tracks.size() == 2);
    if (three.tracks.size() == 2) {
        CHECK(three.tracks[0].band == "Ramones" && three.tracks[0].title == "Blitzkrieg Bop" && three.tracks[1].band.empty() && three.tracks[1].title == "THPS3 song 40");
        CHECK(!music::disc_song_on(music::split_list("disc:THPS3/song16.xa"), ls::kThps3, three.tracks[0]) && music::disc_song_on(music::split_list("disc:THPS3/song16.xa"), ls::kThps3, three.tracks[1]));
        CHECK(!music::disc_song_on(music::split_list("disc:THPS3"), ls::kThps3, three.tracks[1]) && music::disc_song_on(music::split_list("disc:THPS4|disc:THPS4/song16.xa"), ls::kThps3, three.tracks[0]));
    }
    CHECK(music::scan_disc(discs, ls::kThps4).tracks.empty());
}

// XA ADPCM (runtime/xa_audio.hpp): the formats, the filters and their memory. The decoder was compared with FFmpeg's on three whole songs (docs/PSX_ASSETS.md): the same samples
void test_xa() {
    namespace xa = opentony::runtime::xa;
    std::vector<std::uint8_t> sector(xa::kSectorBytes, 0);
    xa::Format format;
    CHECK(!xa::sector_format(sector.data(), format));   // a picture sector
    sector[2] = 0x64;
    sector[3] = 0x01;
    CHECK(xa::sector_format(sector.data(), format) && (format == xa::Format{37800, 2, 4}) && format.frames_per_sector() == 2016);
    sector[3] = 0x04;
    CHECK(xa::sector_format(sector.data(), format) && (format == xa::Format{18900, 1, 4}) && format.frames_per_sector() == 4032);
    sector[3] = 0x02;
    CHECK(!xa::sector_format(sector.data(), format));   // reserved
    // stereo, 4 bits: unit 0 (left) shift 8 and no filter, unit 1 (right) shift 12 with filter 1, unit 3 (right) goes on from it
    sector[3] = 0x01;
    std::uint8_t* group = sector.data() + xa::kGroupsAt;
    group[4] = 0x08;
    group[5] = 0x1c;
    group[7] = 0x1c;
    group[16] = 0x7f;      // sample 0: left -1 (<< 12 >> 8 = -16), right 7 (>> 12: 7)
    group[16 + 4] = 0x08;  // sample 1: left -8 (-128), right 0
    xa::Decoder decoder;
    std::vector<std::int16_t> out;
    CHECK(decoder.decode(sector.data(), out) && out.size() == 4032);
    CHECK(out[0] == -16 && out[1] == 7 && out[2] == -128 && out[3] == 7 && out[4] == 0);   // (7 * 60 + 32) >> 6 = 7: held by the filter
    CHECK(out[56] == 0 && out[57] == 7);   // unit 3's first sample from unit 1's last
    std::vector<std::int16_t> again;
    decoder.reset();
    CHECK(decoder.decode(sector.data(), again) && again == out);
    // mono, 8 bits: four units one after the other; the loudest sample is clipped, not wrapped
    sector.assign(xa::kSectorBytes, 0);
    sector[2] = 0x64;
    sector[3] = 0x10;
    group = sector.data() + xa::kGroupsAt;
    group[4] = 0x10;
    for (std::size_t k = 0; k < 28; ++k) group[16 + k * 4] = 0x7f;
    group[5] = 0x00;
    group[17] = 0x01;
    out.clear();
    decoder.reset();
    CHECK(decoder.decode(sector.data(), out) && out.size() == 18u * 4u * 28u && out[0] == 0x7f00 && out[1] == 32767 && out[27] == 32767 && out[28] == 0x100 && out[29] == 0);
}

// The stats file (src/launcher/stats.hpp, stats plan S2): format, append, the reader's rules, the totals and OT_STATS_FILE
void test_stats(const fs::path& scratch) {
    namespace st = opentony::stats;
    const fs::path dir = scratch / "stats";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto make = [](std::int64_t id, const char* date, const char* mode, int level, int skater, std::int64_t millis, bool cheat = false) {
        st::Visit v;
        v.id = id;
        v.date = date;
        v.mode = mode;
        v.level = level;
        v.level_name = opentony::scores::level_name(level);
        v.skater = skater;
        v.skater_name = opentony::scores::skater_name(skater);
        v.millis = millis;
        v.cheat = cheat;
        return v;
    };
    // the names are the launcher's, and the file is not one the memory card's scan of *.SAV finds
    CHECK(st::kLevelCount == static_cast<int>(kLevelNames.size()) + 1 && std::string(st::kFileName).find(".SAV") == std::string::npos);

    // a round trip, with a trick, a record and an unknown counter
    st::Visit a = make(100, "2026-11-26 21:04:33", "free", 12, 0, 312500);
    a.counters = {{"tricks", 41}, {"bails", 7}, {"session", 99}, {"future_thing", 5}};
    a.tricks = {{"kickflip", 12, 3}, {"BS Boardslide", 4, 0}};
    a.records = {{"top_speed", 2110, "Warehouse"}, {"longest_air", 640, ""}};
    const std::string text = st::header_text() + st::format_visit(a);
    CHECK(text.find("# THPSource2 stats v1\nvisit\t100\t2026-11-26 21:04:33\tfree\t12\tWarehouse\t0\tTony Hawk\t0\t312.500\tbails=7\tfuture_thing=5\tsession=99\ttricks=41\n") == 0);
    {
        const st::File f = st::parse_text(text);
        CHECK(f.visits.size() == 1 && f.bad_lines == 0 && f.unknown_lines == 0 && !f.missing);
        const st::Visit& v = f.visits[0];
        CHECK(v.id == 100 && v.date == "2026-11-26 21:04:33" && v.mode == "free" && v.level == 14 && v.level_name == "Warehouse" && v.skater == 0 &&
              v.skater_name == "Tony Hawk" && !v.cheat && v.millis == 312500);
        CHECK(v.counter("tricks") == 41 && v.counter("bails") == 7 && v.counter("future_thing") == 5 && v.counter("nothing") == 0);
        CHECK(v.tricks.size() == 2 && v.tricks[0].name == "Kickflip" && v.tricks[0].landed == 12 && v.tricks[0].switched == 3 && v.tricks[1].name == "BS Boardslide");
        CHECK(v.records.size() == 2 && v.records[0].key == "top_speed" && v.records[0].value == 2110 && v.records[0].text == "Warehouse" && v.records[1].text.empty());
    }

    // append: the header once, a line end added after a hand edit, never a rewrite; a missing and an empty file
    const fs::path file = dir / "stats.tsv";
    CHECK(st::load(file).missing && st::load(file).visits.empty());
    { std::ofstream(file, std::ios::binary); }
    CHECK(!st::load(file).missing && st::load(file).visits.empty());
    CHECK(st::append(file, a));
    st::Visit b = make(101, "2026-11-26 22:10:00", "career", 3, 1, 90000, true);
    b.counters = {{"tricks", 5}, {"session", 99}};
    b.tricks = {{"Kickflip", 2, 0}, {"nollie", 1, 1}};
    b.records = {{"top_speed", 2500, ""}};
    { std::ofstream(file, std::ios::binary | std::ios::app) << "# a remark"; }   // no line end
    CHECK(st::append(file, b));
    {
        std::ifstream in(file, std::ios::binary);
        const std::string whole((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(whole.find("# THPSource2 stats v1") == 0 && whole.find("# THPSource2 stats v1", 1) == std::string::npos);
        CHECK(whole.find("# a remark\nvisit\t101") != std::string::npos && whole.compare(0, text.size(), text) == 0);
    }
    st::File f = st::load(file);
    CHECK(f.visits.size() == 2 && f.bad_lines == 0 && f.visits[1].cheat && f.visits[1].mode == "career");

    // a checkpoint: the last visit line of an id wins, with its own trick and record lines; the visit keeps its place
    st::Visit a2 = a;
    a2.millis = 400000;
    a2.counters["tricks"] = 60;
    a2.tricks = {{"kickflip", 20, 0}};
    a2.records = {};
    CHECK(st::append(file, a2));
    f = st::load(file);
    CHECK(f.visits.size() == 2 && f.visits[0].id == 100 && f.visits[0].millis == 400000 && f.visits[0].counter("tricks") == 60 && f.visits[0].counter("bails") == 7);
    CHECK(f.visits[0].tricks.size() == 1 && f.visits[0].tricks[0].landed == 20 && f.visits[0].records.empty() && f.visits[0].order == 0);
    CHECK(f.visits[1].tricks.size() == 2 && f.visits[1].records.size() == 1);   // the other visit is untouched

    // bad lines are skipped and counted, in the middle too; unknown kinds, columns and keys are kept out of the way; CRLF and a byte order mark
    const std::string mixed =
        "\xEF\xBB\xBF# THPSource2 stats v1\r\n"
        "visit\t1\t2026-01-01 10:00:00\tsingle\t3\tNew York City\t0\tTony Hawk\t0\t60\ttricks=3\tweird\tbails=x\tmore=1\tnew_column_value\r\n"
        "visit\tnope\t2026-01-01 10:00:00\tsingle\t3\tx\t0\tx\t0\t60\n"      // bad id
        "visit\t2\t2026-01-01 10:00:00\tsingle\t99\tx\t0\tx\t0\t60\n"        // bad level
        "visit\t3\t2026-01-01 10:00:00\tsingle\t3\tx\t0\tx\t0\t-4\n"         // bad seconds
        "visit\t4\t2026-01-01\n"                                              // too short
        "\n"
        "trick\t1\tollie\t5\t0\n"
        "trick\t1\tgrab\tmany\t0\n"                                          // bad number
        "trick\t77\tollie\t5\t0\n"                                           // a visit the file does not have
        "record\t1\tair\t300\n"
        "record\t1\tair\tabc\n"                                              // bad value
        "badge\t1\tfirst\t1\n"                                               // a later version's kind
        "summary\t1\n"
        "visit\t5\t2026-01-02 11:00:00\tfree\t0\t\t-1\t\t0\t1.5\tsession=7\n";
    f = st::parse_text(mixed);
    CHECK(f.visits.size() == 2 && f.bad_lines == 7 && f.unknown_lines == 2);
    CHECK(f.visits[0].id == 1 && f.visits[0].counter("tricks") == 3 && f.visits[0].counter("more") == 1 && f.visits[0].counters.size() == 2 && f.visits[0].millis == 60000);
    CHECK(f.visits[0].tricks.size() == 1 && f.visits[0].records.size() == 1 && f.visits[0].records[0].value == 300);
    CHECK(f.visits[1].level_name == "The Hangar" && f.visits[1].skater_name == "Unknown skater" && f.visits[1].millis == 1500);   // empty names come from the lists
    CHECK(st::parse_text("").visits.empty() && st::parse_text("garbage without tabs\n").bad_lines == 0 && st::parse_text("garbage without tabs\n").unknown_lines == 1);
    // seconds: whole and decimals; a value this writer never makes is refused
    CHECK(st::format_visit_line(make(1, "d", "free", 0, 0, 5)).find("\t0.005") != std::string::npos && st::format_visit_line(make(1, "d", "free", 0, 0, 3600000)).find("\t3600.000") != std::string::npos);
    CHECK(!st::parse_text("visit\t1\td\tfree\t0\tx\t0\tx\t0\t1.2345\n").visits.size() && !st::parse_text("visit\t1\td\tfree\t0\tx\t0\tx\t0\t.5\n").visits.size());
    // a tab or a line end in a name never breaks the line
    {
        st::Visit odd = make(9, "d", "free", 0, 0, 1000);
        odd.level_name = "a\tb\nc";
        odd.counters = {{"k=ey", 1}};
        odd.tricks = {{"two\twords", 1, 0}};
        const st::File g = st::parse_text(st::format_visit(odd));
        CHECK(g.visits.size() == 1 && g.bad_lines == 0 && g.visits[0].level_name == "a b c" && g.visits[0].counter("k_ey") == 1 && g.visits[0].tricks[0].name == "Two Words");
    }

    // the totals
    st::Visit c = make(102, "2026-11-27 09:00:00", "single", 12, 0, 120000);
    c.counters = {{"tricks", 10}, {"bails", 1}, {"session", 150}};
    c.tricks = {{"KICKFLIP", 3, 1}, {"ollie", 9, 0}};
    c.records = {{"top_speed", 2300, ""}, {"longest_air", 640, "later"}};
    st::Visit d = make(103, "2026-11-27 09:40:00", "free", 12, 0, 30000);   // no session counter (38 minutes after c ended: a sitting of its own)
    d.records = {{"longest_air", 900, ""}};
    std::vector<st::Visit> all = {a2, b, c, d};
    const st::Totals life = st::lifetime(all);
    CHECK(life.visits == 4 && life.millis == 400000 + 90000 + 120000 + 30000 && life.marked_visits == 1);
    CHECK(life.counter("tricks") == 60 + 5 + 10 && life.counter("bails") == 7 + 1 && life.counter("session") == 0 && life.counter("future_thing") == 5);
    const auto levels = st::by_level(all);
    CHECK(levels.size() == 2 && levels.at(12).visits == 3 && levels.at(3).visits == 1 && levels.at(12).counter("tricks") == 70);
    const auto skaters = st::by_skater(all);
    CHECK(skaters.size() == 2 && skaters.at(0).visits == 3 && skaters.at(1).millis == 90000);
    const auto modes = st::by_mode(all);
    CHECK(modes.size() == 3 && modes.at("free").visits == 2 && modes.at("career").visits == 1 && modes.at("single").millis == 120000);
    // the tricks: counted across visits without regard to case, the most landed first, the first spelling shown
    const auto tricks = st::trick_counts(all);
    CHECK(tricks.size() == 3 && tricks[0].name == "kickflip" && tricks[0].landed == 20 + 2 + 3 && tricks[0].switched == 1 && tricks[1].name == "ollie" && tricks[1].landed == 9 &&
          tricks[2].name == "nollie");
    // the records: the best value, the earlier visit on a tie, and a marked visit (b, 2500) sets none
    const auto best = st::best_records(all);
    CHECK(best.size() == 2 && best.at("top_speed").value == 2300 && best.at("top_speed").visit_id == 102 && best.at("longest_air").value == 900 &&
          best.at("longest_air").visit_id == 103 && best.at("longest_air").level_name == "Warehouse");
    {
        st::Visit e = make(104, "2026-11-28 09:00:00", "free", 3, 1, 1000);
        e.records = {{"longest_air", 900, "tie"}};
        all.push_back(e);
        CHECK(st::best_records(all).at("longest_air").visit_id == 103 && st::best_records(all).at("longest_air").text.empty());
        all.pop_back();
    }
    // the days and the sessions
    const auto days = st::visits_per_day(all);
    CHECK(days.size() == 2 && days[0] == std::make_pair(std::string("2026-11-26"), 2) && days[1] == std::make_pair(std::string("2026-11-27"), 2));
    const auto sessions = st::sessions(all);
    CHECK(sessions.size() == 3 && sessions[0].key == 99 && sessions[0].visits == std::vector<std::size_t>({0, 1}) && sessions[1].key == 150 && sessions[1].visits.size() == 1 &&
          sessions[2].key == 0 && sessions[2].visits == std::vector<std::size_t>({3}));
    {   // a park's visit (level 13: THPS3+4.md L9) counts in the totals and sets no record
        st::Visit pk = make(105, "2026-11-28 10:00:00", "free", 13, 1, 5000);
        pk.records = {{"longest_air", 99999, ""}};
        all.push_back(pk);
        CHECK(st::best_records(all).at("longest_air").visit_id == 103 && st::lifetime(all).visits == static_cast<std::int64_t>(all.size()) && st::park_visit(pk));
        CHECK(st::home_turf(all).id != 13 && st::nemesis(all).id != 13);
        all.pop_back();
    }
    CHECK(st::lifetime({}).visits == 0 && st::best_records({}).empty() && st::sessions({}).empty() && st::visits_per_day({}).empty() && st::trick_counts({}).empty());
    // a sitting: game starts within 30 minutes of the one before's end (its start plus its skating) are one session; a start earlier than the one before is not joined
    {
        const auto start = [&make](std::int64_t id, const char* date, std::int64_t millis, std::int64_t session) {
            st::Visit v = make(id, date, "single", 0, 0, millis);
            v.counters = {{"session", session}};
            return v;
        };
        const std::vector<st::Visit> evening = {start(1, "2026-12-01 20:00:00", 120000, 500), start(2, "2026-12-01 20:03:00", 120000, 600),
                                                start(3, "2026-12-01 20:35:00", 60000, 700),    // 30 minutes after 20:05: still the sitting
                                                start(4, "2026-12-01 21:06:01", 60000, 800),    // 30 min 1 s after 20:36: a new one
                                                start(5, "2026-12-01 21:10:00", 60000, 800),    // the same game start as 4
                                                start(6, "2026-12-01 20:50:00", 60000, 900),    // before the start before it: a new one
                                                start(7, "bad date", 60000, 1000)};
        const auto sit = st::sessions(evening);
        CHECK(sit.size() == 4 && sit[0].key == 500 && sit[0].visits == std::vector<std::size_t>({0, 1, 2}) && sit[1].key == 800 &&
              sit[1].visits == std::vector<std::size_t>({3, 4}) && sit[2].key == 900 && sit[3].key == 1000);
        CHECK(st::last_session(evening).visits == 1 && st::last_session({evening[0], evening[1], evening[2]}).visits == 3 &&
              st::last_session({evening[0], evening[1], evening[2]}).millis == 300000);
        CHECK(st::date_seconds("2026-12-02 00:00:01").value() - st::date_seconds("2026-12-01 23:59:59").value() == 2 && !st::date_seconds("2026-12-01") &&
              !st::date_seconds("2026-12-01 24:00:00"));
    }

    // the Stats page: durations, distances, the lifetime rows and the newest session
    CHECK(st::duration_text(0) == "0 s" && st::duration_text(45999) == "45 s" && st::duration_text(60000) == "1 min" && st::duration_text(3599000) == "59 min" &&
          st::duration_text(3600000) == "1 h 0 min" && st::duration_text(45240000) == "12 h 34 min" && st::duration_text(-5) == "0 s" &&
          st::duration_text(86400000) == "1 d 0 h" && st::duration_text(183600000) == "2 d 3 h");
    CHECK(st::distance_text(0) == "0 m" && st::distance_text(291 * 1234) == "1.2 km" && st::distance_text(291 * 999) == "999 m" && st::distance_text(291 * 12345) == "12.3 km");
    CHECK(st::distance_text(5) == "0 m" && st::distance_text(700) == "2.4 m" && st::distance_text(291 * 99) == "99.0 m" && st::distance_text(291 * 100) == "100 m");
    CHECK(st::speed_text(2110) == "26 km/h" && st::speed_text(0) == "0 km/h" && st::moment_text(3449) == "3.4 s" && st::moment_text(3450) == "3.5 s" && st::moment_text(61000) == "1 min");
    CHECK(st::counter_text("air_ms", 90000) == "1 min" && st::counter_text("longest_grind_ms", 3400) == "3.4 s" && st::counter_text("longest_clean_ms", 125000) == "2 min" &&
          st::counter_text("highest_air", 695) == "2.3 m" && st::counter_text("longest_grind_dist", 4571) == "15.7 m" && st::counter_text("top_speed", 2110) == "26 km/h" &&
          st::counter_text("dist", 291 * 1234) == "1.2 km" && st::key_label("longest_grind_ms") == "Longest grind" && st::key_label("grind_ms") == "Time grinding");
    CHECK(st::key_label("tricks") == "Tricks landed" && st::key_label("future_thing") == "future_thing" && st::counter_text("air_s", 90) == "1 min" && st::counter_text("tricks", 12345) == "12,345");
    // imperial: 291 units a metre, 0.3048 m a foot, 5,280 ft a mile
    {
        const auto imp = st::Units::imperial;
        CHECK(st::distance_text(0, imp) == "0 ft" && st::distance_text(2, imp) == "0 ft" && st::distance_text(695, imp) == "7.8 ft" && st::distance_text(8800, imp) == "99.2 ft");
        CHECK(st::distance_text(8869, imp) == "99.9 ft" && st::distance_text(8870, imp) == "100 ft" && st::distance_text(291 * 1000, imp) == "3,280 ft" && st::distance_text(291 * 1609, imp) == "5,278 ft" &&
              st::distance_text(291 * 1610, imp) == "1.0 mi" && st::distance_text(291 * 16093, imp) == "9.9 mi" && st::distance_text(291 * 1609344, imp) == "1,000.0 mi");
        CHECK(st::speed_text(2110, imp) == "16 mph" && st::speed_text(0, imp) == "0 mph" && st::counter_text("top_speed", 2110, imp) == "16 mph" &&
              st::counter_text("highest_air", 695, imp) == "7.8 ft" && st::counter_text("tricks", 5, imp) == "5" && st::counter_text("air_ms", 90000, imp) == "1 min");
        CHECK(st::distance_text(291 * 1234, st::Units::metric) == "1.2 km" && st::speed_text(2110, st::Units::metric) == "26 km/h");
    }
    // S5's keys: labels and words
    CHECK(st::key_label("best_combo") == "Biggest combo" && st::key_label("longest_line") == "Longest trick line" && st::key_label("gaps") == "Gaps landed" &&
          st::counter_text("cash", 12500) == "$12,500" && st::counter_text("longest_line", 7) == "7 tricks" && st::counter_text("longest_line", 1) == "1 trick" &&
          st::counter_text("best_combo", 12345) == "12,345 points" && st::counter_text("perfect", 3) == "3");
    // gaps: a list per level, not a record; the share of lines bailed counts only visits that count lines
    {
        st::Visit g1 = make(201, "2026-11-30 10:00:00", "free", 0, 0, 60000);
        g1.counters = {{"lines_landed", 6}, {"bails", 2}, {"gaps", 3}};
        g1.records = {{"gap", 2, "Over the Pipe"}, {"gap", 1, "Kicker Gap"}, {"top_speed", 2000, ""}};
        st::Visit g2 = make(202, "2026-11-30 10:05:00", "single", 0, 0, 60000);
        g2.counters = {{"lines_landed", 2}, {"bails", 0}, {"gaps", 1}};
        g2.records = {{"gap", 1, "OVER THE PIPE"}};
        st::Visit g3 = make(203, "2026-11-30 10:10:00", "free", 12, 0, 60000);
        g3.counters = {{"bails", 50}};   // before S5: no lines counted, left out of the share
        g3.records = {{"gap", 4, "Over the Pipe"}};
        const std::vector<st::Visit> gv = {g1, g2, g3};
        const auto gaps = st::gaps_found(gv);
        CHECK(gaps.size() == 3 && gaps[0].level == 0 && gaps[0].name == "Kicker Gap" && gaps[0].times == 1 && gaps[1].name == "Over the Pipe" && gaps[1].times == 3 &&
              gaps[2].level == 12 && gaps[2].times == 4);
        const auto best_g = st::best_records(gv);
        CHECK(best_g.size() == 1 && best_g.count("gap") == 0);
        const std::vector<st::Row> rows = st::lifetime_rows(gv);
        const auto row = [&rows](const char* label) {
            for (const st::Row& r : rows) {
                if (r.label == label) {
                    return r.value;
                }
            }
            return std::string("<absent>");
        };
        CHECK(row("Trick lines landed") == "8" && row("Lines bailed") == "20 %" && row("Gaps landed") == "4" && row("Unique gaps") == "<absent>");
        CHECK(st::gaps_found({}).empty() && row("Bails") == "52");
        st::Visit marked = g2;   // a gap landed with a cheat on is not found
        marked.cheat = true;
        marked.records = {{"gap", 1, "Secret Gap"}};
        CHECK(st::gaps_found({marked}).empty() && st::gaps_found({g1, marked}).size() == 2);
        // a gap in a trick line (an older file's "[TABLE TRANSFER]") counts in Gaps landed as on the Tricks page's list
        st::Visit g4 = make(204, "2026-11-30 10:20:00", "free", 1, 0, 60000);
        g4.counters = {{"gaps", 0}};
        g4.tricks = {{"[TABLE TRANSFER]", 3, 0}};
        const std::vector<st::Row> rows4 = st::lifetime_rows({g1, g2, g3, g4});
        CHECK(std::any_of(rows4.begin(), rows4.end(), [](const st::Row& r) { return r.label == "Gaps landed" && r.value == "7"; }));   // 3 + 1 + the 3 of the trick line
        // the most gaps in one timed run: Free Skate and cheats left out
        CHECK(!st::most_gaps_in_run(std::vector<st::Visit>{}) && !st::most_gaps_in_run(std::vector<st::Visit>{g4, marked}));
        // nor THPS4's own career, which has no clock; THPS1..3's careers count
        st::Visit roam = make(205, "2026-12-22 10:00:00", "career", opentony::scores::kThps4First, 0, 600000), timed = make(206, "2026-12-22 10:20:00", "career", 1, 0, 120000);
        roam.counters = {{"gaps", 40}};
        timed.counters = {{"gaps", 5}};
        CHECK(!st::most_gaps_in_run(std::vector<st::Visit>{roam}) && st::most_gaps_in_run(std::vector<st::Visit>{roam, timed})->value == 5);
    }
    {
        const std::vector<st::Row> rows = st::lifetime_rows(all);
        // every tile from the start: the four totals, the 19 counters (a dash for one nothing counted), Average speed, Lines bailed; then any other counter
        const auto value_of = [&rows](const char* label) {
            for (const st::Row& r : rows) {
                if (r.label == label) {
                    return r.value;
                }
            }
            return std::string("<absent>");
        };
        CHECK(rows.size() == 24 && rows[0].label == "Time skating" && rows[0].value == "10 min" && rows[1].label == "Level visits" && rows[1].value == "4" &&
              value_of("Sessions played") == "<absent>" && value_of("Days played") == "<absent>" && value_of("Tricks landed") == "75" && value_of("Bails") != "-" && value_of("Distance") == "-" &&
              value_of("Average speed") == "-" && value_of("Total points") == "-" && rows.back().label == "future_thing");
        const auto career_goals_of = [&](std::int64_t n) {
            for (const st::Row& row : st::lifetime_rows(all, st::Units::metric, n)) {
                if (row.label == "Career goals completed") {
                    return row.value;
                }
            }
            return std::string();
        };
        CHECK(career_goals_of(0) == "-" && career_goals_of(12) == "12");   // the career files' count, in place of the visits' (speed runs')
        const std::vector<st::Row> none = st::lifetime_rows({});
        CHECK(none.size() == 23 && none[0].value == "0 s" && none[1].value == "0" && none[2].label == "Distance" && none[2].value == "-");
        // the records: every one the pages know, unset ones empty
        const auto slots = st::record_slots({});
        CHECK(slots.size() == std::size(st::kRecordKeys) && slots.size() == 9 && !slots[3].second && slots[3].first == "longest_manual_dist");
        const st::SessionSummary last = st::last_session(all);   // d alone: no session counter, a session of its own
        CHECK(last.any && last.visits == 1 && last.millis == 30000 && last.levels == std::vector<std::string>({"Warehouse"}) && last.counters.empty() &&
              last.new_records.size() == 1 && last.new_records[0].first == "longest_air" && last.new_records[0].second.value == 900);
        const st::SessionSummary mid = st::last_session({a2, b, c});   // c is the newest session and holds both records (a marked visit sets none)
        CHECK(mid.visits == 1 && mid.counters.at("tricks") == 10 && mid.counters.count("session") == 0 && mid.new_records.size() == 2 && mid.new_records[0].first == "longest_air" && mid.new_records[1].first == "top_speed");
        const st::SessionSummary first = st::last_session({a2, b});   // two visits of one game start
        CHECK(first.visits == 2 && first.millis == 400000 + 90000 && first.counters.at("tricks") == 65);
        CHECK(!st::last_session({}).any);
    }

    // the Overview (S7): style mix and archetype, the four cards, the fun facts
    {
        const auto motion = [&make](std::int64_t id, int level, int skater, std::int64_t millis, std::int64_t air, std::int64_t grind, std::int64_t manual,
                                    std::int64_t wall, std::int64_t bails = 0) {
            st::Visit v = make(id, "2026-12-02 10:00:00", "single", level, skater, millis);
            v.counters = {{"air_ms", air}, {"grind_ms", grind}, {"manual_ms", manual}, {"wall_ms", wall}, {"lip_ms", 0}, {"bails", bails}};
            return v;
        };
        // a file with no _ms keys (before S4): no mix, the archetype needs time; an empty file: nothing anywhere
        const st::Visit old = make(1, "2026-11-26 10:00:00", "free", 12, 0, 600000);
        CHECK(!st::style_mix({old}).any() && !st::archetype(st::style_mix({old})).known);
        CHECK(!st::style_mix({}).any() && !st::archetype(st::style_mix({})).known && st::archetype(st::style_mix({})).need.find("5 minutes") == 0);
        CHECK(!st::home_turf({}).any && !st::nemesis({}).any && !st::signature_trick({}).any && !st::main_skater({}).any && st::fun_facts({}).empty());
        CHECK(st::home_turf({}).need == "your first session" && st::nemesis({}).need == "10 minutes on one level" && st::signature_trick({}).need == "your first trick line");
        // the mix: ground is the rest; the old visit is left out of the whole
        const st::StyleMix mix = st::style_mix({old, motion(2, 1, 0, 400000, 100000, 28000, 16000, 4000)});
        CHECK(mix.total == 400000 && mix.millis[static_cast<int>(st::Style::ground)] == 252000 && mix.permille(st::Style::air) == 250 &&
              mix.permille(st::Style::grind) == 70);
        // parts over the whole (a hand edit): the whole grows, ground is 0
        const st::StyleMix over = st::style_mix({motion(3, 1, 0, 1000, 900, 900, 0, 0)});
        CHECK(over.total == 1800 && over.millis[static_cast<int>(st::Style::ground)] == 0);
        // the archetype: under 5 minutes needs time; the typical mix (the person's file) has no title (no line under it); a clear lean names the style
        CHECK(!st::archetype(st::style_mix({motion(4, 1, 0, 299999, 200000, 0, 0, 0)})).known);
        CHECK(st::archetype(mix).known && st::archetype(mix).title.empty() && st::archetype(mix).why.empty());
        const st::Archetype air = st::archetype(st::style_mix({motion(5, 1, 0, 600000, 240000, 42000, 24000, 6000)}));   // air 40 %: 1.6 x typical
        CHECK(air.known && air.title == "Air Junkie" && air.why == "40 % of your time in the air (average: 25 %)");
        CHECK(st::archetype(st::style_mix({motion(6, 1, 0, 600000, 150000, 66000, 24000, 6000)})).title == "Rail Rat");          // grind 11 %
        CHECK(st::archetype(st::style_mix({motion(7, 1, 0, 600000, 150000, 42000, 36000, 6000)})).title == "Manual Merchant");   // manual 6 %
        CHECK(st::archetype(st::style_mix({motion(8, 1, 0, 600000, 150000, 42000, 24000, 15000)})).title == "Wall Crawler");     // wall 2.5 %
        // two styles lean alike (grind 1.6 x, manual 1.5 x: under 1.25 x apart): no single one leads
        CHECK(st::archetype(st::style_mix({motion(9, 1, 0, 600000, 150000, 67200, 36000, 6000)})).title.empty());
        // a lean at 1.4 x is not enough
        CHECK(st::archetype(st::style_mix({motion(10, 1, 0, 600000, 210000, 42000, 24000, 6000)})).title.empty());
        CHECK(st::percent_text(37) == "3.7 %" && st::percent_text(30) == "3 %" && st::percent_text(264) == "26 %" && st::percent_text(1000) == "100 %");

        // Home Turf: most time, a tie to the level visited first
        const std::vector<st::Visit> tie = {motion(11, 5, 0, 60000, 0, 0, 0, 0), motion(12, 2, 1, 60000, 0, 0, 0, 0)};
        CHECK(st::home_turf(tie).any && st::home_turf(tie).id == 5 && st::home_turf(tie).millis == 60000);
        CHECK(st::home_turf({tie[0], tie[1], motion(13, 2, 1, 1, 0, 0, 0, 0)}).id == 2);
        // Nemesis: only levels with 10 minutes; most bails a minute; ties to the first visited; no bails, no nemesis
        const std::vector<st::Visit> levels = {motion(20, 1, 0, 9 * 60000, 0, 0, 0, 0, 90),     // 10 a minute, but 9 minutes: left out
                                               motion(21, 2, 0, 10 * 60000, 0, 0, 0, 0, 10),    // 1 a minute
                                               motion(22, 3, 0, 20 * 60000, 0, 0, 0, 0, 30)};   // 1.5 a minute
        CHECK(st::nemesis(levels).any && st::nemesis(levels).id == 3 && st::nemesis(levels).value == 30 && st::per_minute_text(30, 20 * 60000) == "1.5");
        CHECK(st::nemesis({levels[1], motion(23, 4, 0, 20 * 60000, 0, 0, 0, 0, 20)}).id == 2);   // 1 a minute both: the first
        CHECK(!st::nemesis({levels[0]}).any && st::nemesis({levels[0]}).need == "10 minutes on one level");
        CHECK(!st::nemesis({motion(24, 4, 0, 20 * 60000, 0, 0, 0, 0, 0)}).any && st::nemesis({motion(24, 4, 0, 20 * 60000, 0, 0, 0, 0, 0)}).need.find("a bail") == 0);
        CHECK(st::nemesis({motion(25, 6, 0, 6 * 60000, 0, 0, 0, 0, 1), motion(26, 6, 0, 4 * 60000, 0, 0, 0, 0, 1)}).id == 6);   // two visits make the 10 minutes
        // Signature Trick: most landed, merged without case, ties by name
        st::Visit tv = make(30, "2026-12-02 10:00:00", "free", 1, 0, 1000);
        tv.tricks = {{"kickflip", 3, 0}, {"Ollie", 4, 0}, {"KICKFLIP", 2, 0}};
        CHECK(st::signature_trick({tv}).any && st::signature_trick({tv}).name == "kickflip" && st::signature_trick({tv}).value == 5);
        tv.tricks = {{"ollie", 2, 0}, {"Heelflip", 2, 0}};
        CHECK(st::signature_trick({tv}).name == "Heelflip");
        // Main Skater: most time, the share of all, unknown skaters count in the whole and never win, ties to the first played
        const std::vector<st::Visit> skaters = {motion(40, 1, 3, 30000, 0, 0, 0, 0), motion(41, 1, -1, 50000, 0, 0, 0, 0), motion(42, 1, 7, 20000, 0, 0, 0, 0)};
        CHECK(st::main_skater(skaters).id == 3 && st::main_skater(skaters).value == 300);
        CHECK(st::main_skater({skaters[0], motion(43, 1, 7, 30000, 0, 0, 0, 0)}).id == 3 && st::main_skater({skaters[0], motion(43, 1, 7, 30000, 0, 0, 0, 0)}).value == 500);
        CHECK(!st::main_skater({skaters[1]}).any);

        // the fun facts: worked out from the totals, only those whose numbers exist
        st::Visit big = make(50, "2026-12-02 10:00:00", "free", 1, 0, 600000);
        big.counters = {{"dist", 300000}, {"air_ms", 420000}, {"bails", 10}, {"tricks", 100}, {"grind_dist", 40000}, {"lines_landed", 20}, {"perfect", 5},
                        {"switch", 10}};
        const std::vector<std::string> facts = st::fun_facts({big});
        const auto has = [&facts](const std::string& text) { return std::find(facts.begin(), facts.end(), text) != facts.end(); };
        CHECK(has("You have skated the Hangar end to end 11 times."));            // 300,000 / (86 x 291)
        CHECK(has("You have skated 1.0 km: 2 laps of a running track."));
        CHECK(has("Your air time is 7 min: 2 songs spent off the ground."));
        CHECK(has("You bail once every 60 s of skating.") && has("You land a trick every 6 s."));
        CHECK(has("Your grinds laid end to end: 137 m, longer than a football pitch (105 m)."));
        CHECK(has("25 % of your landings were Perfect.") && has("10 % of your tricks were done switch."));
        CHECK(facts.size() == 8);   // no gap found: no gap fact
        CHECK(st::fun_facts({old}).empty());   // time alone makes no fact
        st::Visit small = make(51, "2026-12-02 10:00:00", "free", 1, 0, 600000);
        small.counters = {{"bails", 1}};
        CHECK(st::fun_facts({small}).size() == 1 && st::fun_facts({small}).front() == "You bail once every 10 min of skating.");
        small.counters = {{"air_ms", 2 * 7200000 + 1}};
        CHECK(st::fun_facts({small}).front() == "Your air time is 4 h 0 min: 2 feature films.");
        CHECK(st::fun_facts({big}, st::Units::imperial)[1] == "You have skated 3,382 ft: 2 laps of a running track.");
    }

    // the Levels and Skaters pages (S8, S9)
    {
        const auto at = [&make](std::int64_t id, const char* date, int level, int skater, std::int64_t millis, std::int64_t bails, bool cheat = false) {
            st::Visit v = make(id, date, "single", level, skater, millis, cheat);
            v.counters = {{"bails", bails}, {"tricks", 10}, {"dist", 1000}, {"session", id / 10}};
            return v;
        };
        st::Visit one = at(10, "2026-11-30 10:00:00", 1, 1, 120000, 2);   // School II, once
        one.records = {{"top_speed", 2000, ""}, {"best_combo", 9000, "3 tricks"}, {"longest_line", 4, "a + b"}, {"goal", 41000, "3. Collect S-K-A-T-E"}};
        one.tricks = {{"kickflip", 5, 0}, {"[TABLE TRANSFER]", 2, 0}};
        st::Visit park = at(20, "2026-11-30 11:00:00", 13, 0, 60000, 9);  // the custom park
        st::Visit cheat = at(30, "2026-12-01 09:00:00", 1, 2, 300000, 4, true);
        cheat.records = {{"top_speed", 9999, ""}};
        const std::vector<st::Visit> vs = {one, park, cheat};
        // the cards: every level in order, never the custom park; a level never visited has nothing
        const std::vector<st::Place> levels = st::level_places(vs);
        // THPS1, THPS2, THPS3 (its career order), THPS4 (the person, 2026-12-21)
        CHECK(levels.size() == 36 && levels[0].id == 14 && levels[9].id == 0 && !levels[9].any() && levels[10].visits == 2 && levels[10].millis == 420000 &&
              levels[10].bails == 6 && levels[8].id == 22 && levels[18].id == 9 && levels[19].id == 23 && levels[20].id == 29 && levels[25].id == 24 &&
              levels[35].id == 39 && levels[10].has_dist && levels[10].dist == 2000);
        CHECK(st::level_places({one}).size() == 36 && st::visited_count(levels, true) == std::make_pair(1, 36));
        CHECK(st::progress_level(10) == 19 && st::progress_level(12) == 14 && st::progress_level(11) == 17 && st::progress_level(9) == 9);
        const std::vector<st::Place> skaters = st::skater_places(vs);
        CHECK(skaters.size() == 19 && skaters[1].visits == 1 && skaters[2].millis == 300000 && st::visited_count(skaters, false) == std::make_pair(3, 19));
        // a level's page works on its visits; a marked visit counts in the time and sets no record
        const std::vector<st::Visit> school = st::level_visits(vs, 1);
        CHECK(school.size() == 2 && st::skater_visits(vs, 0).size() == 1 && st::level_visits(vs, 5).empty());
        // a level card's biggest combo: its visits' best_combo in any mode; a marked visit sets none; none at all is -1
        st::Visit cheat_combo = at(40, "2026-12-01 10:00:00", 1, 2, 1000, 0, true);
        cheat_combo.records = {{"best_combo", 99999, ""}};
        st::Visit free_combo = at(50, "2026-12-01 11:00:00", 1, 2, 1000, 0);
        free_combo.records = {{"best_combo", 12000, ""}};
        CHECK(st::level_best_combo(vs, 1) == 9000 && st::level_best_combo(vs, 0) == -1 && st::level_best_combo(vs, 13) == -1);
        CHECK(st::level_best_combo({one, cheat_combo, free_combo}, 1) == 12000 && st::level_best_combo({cheat_combo}, 1) == -1);
        const auto records = st::record_list(school);   // best_combo is the Levels card's (level_best_combo): not a record
        CHECK(records.size() == 1 && records[0].first == "longest_line");   // top_speed is still in the file, no longer shown
        std::vector<st::Visit> dropped = school;
        dropped[0].records.push_back({"biggest_drop", 1455, ""});
        const auto with_drop = st::record_list(dropped);
        CHECK(with_drop.size() == 2 && with_drop[0].first == "biggest_drop" && st::counter_text("biggest_drop", 1455) == "5.0 m" &&
              st::key_label("biggest_drop") == "Biggest drop");
        // the average speed: the distance over the time skating of the visits that count distance (school's: 2,000 units over 420 s)
        CHECK(st::average_speed(school) == 5 && st::average_speed({}) == -1 && st::average_speed({at(1, "d", 0, 0, 1000, 0)}) == 1000);
        st::Visit no_dist = at(2, "d", 0, 0, 1000, 0);
        no_dist.counters.erase("dist");
        CHECK(st::average_speed({no_dist}) == -1);
        const auto pace = st::lifetime_rows({at(1, "d", 0, 0, 1000, 0)});
        CHECK(std::any_of(pace.begin(), pace.end(), [](const st::Row& r) { return r.label == "Average speed" && r.value == "12 km/h"; }));
        CHECK(!st::shown_record("top_speed") && !st::shown_record("best_combo") && !st::shown_record("gap") && !st::shown_record("goal") && st::shown_record("future"));
        CHECK(st::worst_day(school).any && st::worst_day(school).index == 1 && st::worst_day(school).value == 4 && st::marathon(school).index == 1);
        CHECK(!st::worst_day({at(1, "d", 0, 0, 1000, 0)}).any && !st::marathon({}).any);
        CHECK(st::worst_day({at(1, "d", 0, 0, 1000, 3), at(2, "d", 0, 0, 1000, 3)}).index == 0);   // a tie: the earlier
        const auto used = st::skaters_used(school);
        CHECK(used.size() == 2 && used[0].id == 2 && used[0].millis == 300000 && used[1].name == "Bob Burnquist");
        CHECK(st::levels_skated(vs).size() == 2 && st::levels_skated(vs)[0].id == 1);
        const auto grid = st::skater_level_grid(vs);
        CHECK(grid.size() == 3 && grid.at({1, 1}).visits == 1 && grid.at({2, 1}).millis == 300000 && grid.count({0, 1}) == 0);
        // gaps: a bracketed trick line is a gap, not a trick; with the S5 records
        CHECK(st::trick_counts({one}).size() == 1 && st::gaps_found({one}).size() == 1 && st::gaps_found({one})[0].name == "Table Transfer" &&
              st::gaps_found({one})[0].times == 2 && st::gaps_found({one})[0].level == 1);
        CHECK(st::level_places({}).size() == 36 && !st::level_places({})[10].any() && st::skater_places({}).size() == 19);
    }
    // what a trick's name says
    {
        CHECK(!st::is_pick_trick("Boneless") && !st::is_pick_trick("BONELESS") && !st::is_pick_trick("No Comply") && st::is_pick_trick("Kickflip") &&
              !st::is_pick_trick("Nose Manual"));   // too core to the game to be a pick; manuals link the others
        CHECK(st::trick_kind("[TABLE TRANSFER]") == st::TrickKind::gap && st::trick_kind("BIG DROP") == st::TrickKind::bonus &&
              st::trick_kind("Kissed the Rail") == st::TrickKind::bonus && st::trick_kind("WALL RIDE") == st::TrickKind::wall && st::trick_kind("wallie") == st::TrickKind::wall);
        CHECK(st::trick_kind("nose manual") == st::TrickKind::manual && st::trick_kind("manual") == st::TrickKind::manual && st::trick_kind("BS Boardslide") == st::TrickKind::grind &&
              st::trick_kind("fs 50-50") == st::TrickKind::grind && st::trick_kind("bs smith") == st::TrickKind::grind && st::trick_kind("FS Overcrook") == st::TrickKind::grind &&
              st::trick_kind("bs 5-0") == st::TrickKind::grind);
        CHECK(st::trick_kind("kickflip") == st::TrickKind::air && st::trick_kind("fs shove it") == st::TrickKind::air && st::trick_kind("varial kickflip") == st::TrickKind::air &&
              st::trick_kind("NO COMPLY") == st::TrickKind::air && st::trick_kind("melon") == st::TrickKind::air && st::trick_kind("rock n roll") == st::TrickKind::lip &&
              st::trick_kind("{layback grind}") == st::TrickKind::grind && st::trick_kind("{the 900}") == st::TrickKind::air && st::trick_kind("fs 540") == st::TrickKind::air);
        CHECK(st::is_special_name("{layback grind}") && !st::is_special_name("layback grind") && st::shown_name("{layback grind}") == "layback grind" &&
              st::shown_name("[GYM RAIL 2 RAIL]") == "GYM RAIL 2 RAIL" && st::match_key("BS Boardslide") == "boardslide");
        CHECK(st::trick_case("360 FLIP") == "360 Flip" && st::trick_case("360 flip") == "360 Flip" && st::trick_case("fs 50-50") == "FS 50-50" &&
              st::trick_case("Kissed the Rail") == "Kissed the Rail" && st::trick_case("[TABLE TRANSFER]") == "[Table Transfer]" &&
              st::trick_case("{layback grind}") == "{Layback Grind}" && st::trick_case("varial kickflip + nose manual") == "Varial Kickflip + Nose Manual");
        // the catalog: words agree without case or marks; a word cut short with a full stop is the start of the landed one; a stance prefix either way
        CHECK(st::catalog_matches("front foot impos.", "front foot impossible") && st::catalog_matches("kickflip", "KICKFLIP") && !st::catalog_matches("kickflip", "kickflip to indy") &&
              st::catalog_matches("fs shove it", "FS SHOVE IT") && st::catalog_matches("layback grind", "{layback grind}") && st::catalog_matches("bluntslide", "BS Bluntslide") &&
              !st::catalog_matches("impos.", "front foot impossible") && !st::catalog_matches("", "x"));
        // (the second trick has no page: its group comes from its kind)
        const std::vector<st::CatalogTrick> catalog = {{"kickflip", "Kickflip", st::TrickKind::air, false, "Flip"},
                                                       {"front foot impos.", "Front Foot Impos.", st::TrickKind::air, false, ""},
                                                       {"bluntslide", "Bluntslide", st::TrickKind::grind, false, "Grind"}, {"manual", "Manual", st::TrickKind::manual, false, "Manual"},
                                                       {"layback grind", "Layback Grind", st::TrickKind::grind, true, "Grind"}, {"the 900", "The 900", st::TrickKind::air, true, "Grab"}};
        st::Visit tv = make(40, "2026-12-01 10:00:00", "free", 0, 0, 60000);
        tv.tricks = {{"KICKFLIP", 7, 2}, {"front foot impossible", 1, 0}, {"Kickflip", 3, 0}, {"{layback grind}", 2, 0}, {"BIG DROP", 9, 0}, {"pop shove it", 1, 0},
                     {"[TABLE TRANSFER]", 4, 0}, {"Ollie", 0, 0, 3, 1}};
        const std::vector<std::size_t> never = st::never_landed({tv}, catalog);
        CHECK(never == std::vector<std::size_t>({3}));   // the manual; the grind is not listed (grinds cannot be told honestly), a trick not in the catalog is not either
        CHECK(st::never_landed({tv}, catalog, true) == std::vector<std::size_t>({5}) && (st::catalog_reach({tv}, catalog) == std::pair<std::int64_t, std::int64_t>(2, 3)) &&
              (st::catalog_reach({tv}, catalog, true) == std::pair<std::int64_t, std::int64_t>(1, 2)) && st::never_landed({}, catalog).size() == 3);
        CHECK(st::vocabulary({tv}) == 4 && st::specials_landed({tv}).size() == 1 && st::specials_landed({tv})[0].landed == 2);   // kickflip, ffi, layback, pop shove it
        // the checklist: the catalog's tricks by page (the catalog's grinds left out for the 26 named by stance, the manuals left out), the grinds by name, case ignored
        st::Visit gv = tv;
        gv.tricks.push_back({"bs noseGRIND", 2, 0});
        gv.tricks.push_back({"BS Bluntslide", 1, 0});
        const auto groups = st::trick_checklist({gv}, catalog);
        CHECK(groups.size() == 3 && groups[0].title == "Flip" && groups[0].tricks.size() == 1 && groups[0].tricks[0].landed == 10 &&
              groups[1].title == "Air" && groups[1].tricks[0].label == "Front Foot Impos." && groups[1].got() == 1 && groups[2].title == "Grind" &&
              groups[2].tricks.size() == std::size(st::kGrindNames) && groups[2].got() == 2 && groups[2].tricks[4].label == "BS NoseGrind" && groups[2].tricks[4].landed == 2);
        const auto specials = st::special_checklist({gv}, catalog);
        CHECK(specials.size() == 2 && specials[0].label == "Layback Grind" && specials[0].landed == 2 && specials[1].landed == 0);
        const auto own = st::own_specials({gv}, catalog, 0, {"the 900", "LAYBACK GRIND", "no such special"});
        CHECK(own.size() == 2 && own[0].label == "The 900" && own[0].landed == 0 && own[1].landed == 2 && st::own_specials({gv}, catalog, 1, {"layback grind"})[0].landed == 0);
        st::Visit cheated = gv;   // landed with a cheat on: no chip lit
        cheated.cheat = true;
        CHECK(st::special_checklist({cheated}, catalog)[0].landed == 0 && st::trick_checklist({cheated}, catalog)[0].got() == 0 &&
              st::own_specials({cheated}, catalog, 0, {"layback grind"})[0].landed == 0 && st::special_checklist({gv, cheated}, catalog)[0].landed == 2);
        const st::TrickSplit split = st::trick_split({tv});
        CHECK(split.landed[static_cast<int>(st::TrickKind::air)] == 12 && split.landed[static_cast<int>(st::TrickKind::grind)] == 0 &&
              split.landed[static_cast<int>(st::TrickKind::bonus)] == 9 && split.landed[static_cast<int>(st::TrickKind::gap)] == 4 && split.specials == 2 && split.total() == 27);
        // the signature trick is never a bonus; the pony needs 20 landings and leaves bonuses out
        CHECK(st::signature_trick({tv}).name == "KICKFLIP" && st::signature_trick({tv}).value == 10);
        CHECK(!st::one_trick_pony({tv}).known && st::one_trick_pony({tv}).need == "20 tricks landed (14 so far)");
        tv.tricks.push_back({"heelflip", 10, 0});   // ties kickflip: by name, heelflip leads
        const st::Pony pony = st::one_trick_pony({tv});
        CHECK(pony.known && pony.trick == "heelflip" && pony.permille == 417 && pony.title == "One-Trick Pony");
        tv.tricks.push_back({"melon", 30, 0});   // 30 of 54: the top trick changes
        CHECK(st::one_trick_pony({tv}).trick == "melon" && st::one_trick_pony({tv}).permille == 556);
        tv.tricks = {{"a", 5, 0}, {"b", 5, 0}, {"c", 5, 0}, {"d", 5, 0}, {"e", 4, 0}, {"f", 4, 0}};
        CHECK(st::one_trick_pony({tv}).title == "Creature of Habit");   // 5 of 28: 179
        tv.tricks.push_back({"g", 10, 0});
        tv.tricks[6].landed = 4;
        tv.tricks.push_back({"h", 4, 0});
        CHECK(st::one_trick_pony({tv}).title == "Mixed Bag");   // 5 of 36: 139
        // a manual links the others: never the signature, the pony's trick, the kryptonite or the most attempted, and not in the pony's whole
        tv.tricks = {{"NOSE MANUAL", 50, 0, 6, 6}, {"manual", 40, 0}, {"kickflip", 15, 0, 6, 5}, {"melon", 10, 0}};
        CHECK(st::is_pick_trick("kickflip") && !st::is_pick_trick("nose manual") && !st::is_pick_trick("BIG DROP"));
        CHECK(st::signature_trick({tv}).name == "kickflip" && st::one_trick_pony({tv}).trick == "kickflip" && st::one_trick_pony({tv}).permille == 600 &&
              st::kryptonite({tv}).name == "kickflip" && st::most_attempted({tv}).name == "kickflip");
        // Go-To Grind: the most-landed grind or lip trick; Go-To Air: the most-landed air trick but the signature
        CHECK(!st::go_to_trick({tv}, true).any && st::go_to_trick({tv}, true).need == "your first grind");
        CHECK(st::go_to_trick({tv}, false).name == "melon" && st::go_to_trick({tv}, false).value == 10);
        tv.tricks.push_back({"50-50", 3, 0});
        CHECK(st::go_to_trick({tv}, true).name == "50-50" && st::go_to_trick({tv}, true).value == 3);
        // the Signature cards: special, grind (no lip tricks, no specials), flip and grab (the catalog's page, else the name)
        tv.tricks = {{"{the 900}", 4, 0}, {"kickflip", 9, 0}, {"melon", 6, 0}, {"Indy Nosebone", 7, 0}, {"nosestall", 20, 0}, {"BS 50-50", 3, 0},
                     {"{layback grind}", 30, 0}, {"heelflip", 1, 0, 8, 8}, {"melon", 0, 0, 2, 2}};
        const std::vector<st::CatalogTrick> cat = {{"melon", "Melon", st::TrickKind::air, false, "Grab"}, {"kickflip", "Kickflip", st::TrickKind::air, false, "Flip"}};
        CHECK(st::signature_of({tv}, st::SignatureKind::special).name == "layback grind" && st::signature_of({tv}, st::SignatureKind::grind).name == "BS 50-50");
        CHECK(st::signature_of({tv}, st::SignatureKind::flip, cat).name == "kickflip" && st::signature_of({tv}, st::SignatureKind::grab, cat).name == "Indy Nosebone");
        CHECK(!st::signature_of({}, st::SignatureKind::grab).any && st::signature_of({}, st::SignatureKind::grab).need == "your first grab");
        const auto bails = st::most_bailed({tv}, 5);
        CHECK(bails.size() == 2 && bails[0].name == "heelflip" && bails[0].bailed_on == 8 && bails[1].name == "melon");
    }
    // records and history (S10): days across a month end and a year end, a visit just after midnight, timelines and ties
    {
        CHECK(st::days_from_civil(1970, 1, 1) == 0 && st::days_from_civil(2026, 12, 2) - st::days_from_civil(2026, 11, 30) == 2 &&
              st::days_from_civil(2027, 1, 1) - st::days_from_civil(2026, 12, 31) == 1 && st::days_from_civil(2024, 3, 1) - st::days_from_civil(2024, 2, 28) == 2);
        const std::int64_t d = st::days_from_civil(2026, 12, 2);
        CHECK(st::civil_from_days(d).year == 2026 && st::civil_from_days(d).month == 12 && st::civil_from_days(d).day == 2 && st::weekday(d) == 2 && st::weekday(0) == 3);
        CHECK(st::day_number("2026-12-02 00:00:05") == d && !st::day_number("nope") && !st::day_number("2026-13-01") && st::day_text(d) == "2 Dec 2026" &&
              st::hour_of("2026-12-02 00:00:05") == 0 && st::hour_of("2026-12-02 23:59:59") == 23 && st::hour_of("2026-12-02") == -1);
        const auto at = [&make](std::int64_t id, const char* date, std::int64_t millis, std::int64_t bails = 0) {
            st::Visit v = make(id, date, "free", 0, 0, millis);
            v.counters = {{"bails", bails}, {"session", id}};
            return v;
        };
        // a streak across a month end and a year end; the current one ends today or yesterday
        const std::vector<st::Visit> run = {at(1, "2026-12-30 20:00:00", 60000), at(2, "2026-12-31 23:59:00", 60000), at(3, "2027-01-01 00:01:00", 60000),
                                            at(4, "2027-01-03 10:00:00", 60000), at(5, "2026-11-30 10:00:00", 60000), at(6, "2026-12-01 10:00:00", 60000)};
        const std::int64_t jan3 = st::days_from_civil(2027, 1, 3);
        CHECK(st::streaks(run, jan3).longest == 3 && st::streaks(run, jan3).longest_end == st::days_from_civil(2027, 1, 1) && st::streaks(run, jan3).current == 1 &&
              st::streaks(run, jan3 + 1).current == 1 && st::streaks(run, jan3 + 2).current == 0 && st::streaks({}, jan3).longest == 0);
        CHECK(st::millis_per_day(run).size() == 6 && st::millis_per_day(run).at(st::days_from_civil(2027, 1, 1)) == 60000);   // just after midnight: the new day
        CHECK(st::streaks({at(1, "2026-12-02 10:00:00", 1000)}, d).current == 1 && st::streaks({at(1, "2026-12-02 10:00:00", 1000)}, d).longest == 1);
        // a record's timeline: each move, a tie does not move it, a marked visit never does; how long it has stood
        st::Visit r1 = at(10, "2026-11-01 10:00:00", 1000), r2 = at(11, "2026-11-05 10:00:00", 1000), r3 = at(12, "2026-11-09 10:00:00", 1000), r4 = at(13, "2026-11-10 10:00:00", 1000);
        r1.records = {{"top_speed", 2000, ""}};
        r2.records = {{"top_speed", 2000, ""}};   // a tie
        r3.records = {{"top_speed", 2100, ""}};
        r4.records = {{"top_speed", 2500, ""}};
        r4.cheat = true;
        const auto steps = st::record_timeline({r1, r2, r3, r4}, "top_speed");
        CHECK(steps.size() == 2 && steps[0].visit_id == 10 && steps[1].visit_id == 12 && steps[1].value == 2100 && st::record_timeline({r1}, "x").empty());
        CHECK(st::standing_days("2026-11-09 10:00:00", st::days_from_civil(2026, 11, 21)) == 12 && st::standing_text(12) == "held 12 days" &&
              st::standing_text(0) == "set today" && st::standing_text(1) == "held 1 day" && st::standing_days("bad", d) == 0);
        // when you play: the start's hour and weekday; the titles
        const st::WhenProfile when = st::when_profile(run);
        CHECK(when.by_hour[0] == 60000 && when.by_hour[23] == 60000 && when.total == 360000 && when.by_weekday[st::weekday(jan3)] == 60000);
        CHECK(!st::when_title(run).known && st::when_title(run).need.find("10 minutes") == 0);
        CHECK(st::when_title({at(1, "2026-12-02 23:00:00", 400000), at(2, "2026-12-02 01:00:00", 300000)}).title == "Night Owl");
        CHECK(st::when_title({at(1, "2026-12-02 07:00:00", 700000)}).title == "Early Bird");
        CHECK(st::when_title({at(1, "2026-12-02 12:00:00", 700000)}).title == "Lunch Break Legend" && st::when_title({at(1, "2026-12-02 19:00:00", 700000)}).title == "Prime Time");
        // 2026-12-05 and 06 are a Saturday and a Sunday: two thirds and three days played
        CHECK(st::when_title({at(1, "2026-12-05 19:00:00", 400000), at(2, "2026-12-06 19:00:00", 400000), at(3, "2026-12-02 19:00:00", 100000)}).title == "Weekend Warrior");
        CHECK(st::when_title({at(1, "2026-12-05 19:00:00", 400000), at(2, "2026-12-06 19:00:00", 400000)}).title == "Prime Time");   // two days: not yet
        // bails a minute by week, the trend over three weeks or more of five minutes
        const std::vector<st::Visit> weeks = {at(1, "2026-11-02 10:00:00", 600000, 30), at(2, "2026-11-09 10:00:00", 600000, 20), at(3, "2026-11-16 10:00:00", 300000, 5),
                                              at(4, "2026-11-22 23:00:00", 300000, 5)};   // a Sunday: the same week
        const auto rates = st::weekly_bails(weeks);
        CHECK(rates.size() == 3 && rates[2].bails == 10 && rates[2].millis == 600000 && rates[0].start == st::days_from_civil(2026, 11, 2) && st::weekday(rates[1].start) == 0);
        CHECK(st::bail_trend(rates).known && st::bail_trend(rates).title == "Improving" && st::bail_trend(rates).why == "from 3.0 to 1.0 bails per minute over 3 weeks");
        CHECK(!st::bail_trend(st::weekly_bails({weeks[0], weeks[1]})).known && !st::bail_trend({}).known);
        const std::vector<st::Visit> worse = {at(1, "2026-11-02 10:00:00", 600000, 10), at(2, "2026-11-09 10:00:00", 600000, 10), at(3, "2026-11-16 10:00:00", 600000, 30)};
        CHECK(st::bail_trend(st::weekly_bails(worse)).title == "Bailing more");
        // the sessions, newest first
        const auto rows = st::session_rows(run);
        CHECK(rows.size() == 5 && rows[0].key == 6 && rows[0].millis == 60000 && rows.back().key == 1 && st::session_rows({}).empty());
        CHECK(rows[3].key == 2 && rows[3].visits == std::vector<std::size_t>({1, 2}) && rows[3].millis == 120000);   // 23:59 and 00:01: one sitting across midnight
    }
    // bailed lines' tricks (S11): the trick lines' 6th and 7th columns; an S5 line of 5 columns still reads
    {
        st::Visit v = make(60, "2026-12-02 10:00:00", "free", 0, 0, 60000);
        v.tricks = {{"kickflip", 3, 1, 4, 2}, {"BS Boardslide", 0, 0, 6, 6}};
        const std::string text = st::header_text() + st::format_visit(v);
        CHECK(text.find("trick\t60\tkickflip\t3\t1\t4\t2\n") != std::string::npos && text.find("trick\t60\tBS Boardslide\t0\t0\t6\t6\n") != std::string::npos);
        st::File f = st::parse_text(text);
        CHECK(f.bad_lines == 0 && f.visits[0].tricks.size() == 2 && f.visits[0].tricks[0].bailed == 4 && f.visits[0].tricks[0].bailed_on == 2 && f.visits[0].tricks[1].bailed_on == 6);
        f = st::parse_text(st::header_text() + "visit\t1\td\tfree\t0\tHangar\t0\tTony Hawk\t0\t60\ntrick\t1\tollie\t5\t1\ntrick\t1\tnollie\t2\ntrick\t1\tx\t1\t0\t-1\t0\n");
        CHECK(f.visits[0].tricks.size() == 2 && f.visits[0].tricks[0].bailed == 0 && f.visits[0].tricks[1].switched == 0 && f.bad_lines == 1);
        const auto counts = st::trick_counts({v});
        CHECK(counts.size() == 2 && counts[0].name == "kickflip" && counts[0].attempts() == 7 && st::landing_rate(counts[0]) == 429 && st::landing_rate(counts[1]) == 0);
        CHECK(st::kryptonite({v}).any && st::kryptonite({v}).name == "BS Boardslide" && st::kryptonite({v}).value == 6 && st::most_attempted({v}).name == "kickflip");
        CHECK(!st::kryptonite({make(1, "d", "free", 0, 0, 1)}).any && st::kryptonite({make(1, "d", "free", 0, 0, 1)}).need == "5 bails on one trick");
        CHECK(st::has_bailed_tricks({v}) && !st::has_bailed_tricks({make(1, "d", "free", 0, 0, 1)}));
        // the signature trick still counts landings only: a trick with bails and no landing never wins
        CHECK(st::signature_trick({v}).name == "kickflip");
    }
    // career goals (S12): the fastest time to each, the times got and the different skaters, by level and number; a marked visit counts for nothing
    {
        st::Visit g1 = make(70, "2026-12-02 10:00:00", "career", 0, 0, 120000), g2 = make(71, "2026-12-02 10:05:00", "career", 0, 1, 120000),
                  g3 = make(72, "2026-12-02 10:10:00", "career", 0, 0, 120000, true), g4 = make(73, "2026-12-02 10:15:00", "career", 1, 0, 120000);
        g1.records = {{"goal", 41000, "3. Collect S-K-A-T-E"}, {"goal", 90000, "0. High Score - 10,000"}};
        g2.records = {{"goal", 35500, "3. Collect S-K-A-T-E"}};
        g3.records = {{"goal", 1000, "3. Collect S-K-A-T-E"}, {"goal", 2000, "5. Collect 5 Pilot Wings"}};
        g4.records = {{"goal", 60000, "Barrel Hunt"}};   // no number: kept, after the numbered ones
        const auto goals = st::goal_times({g1, g2, g3, g4});
        CHECK(goals.size() == 3 && goals[0].number == 0 && goals[0].words == "High Score - 10,000" && goals[0].skaters.size() == 1 && goals[1].number == 3 &&
              goals[1].best == 35500 && goals[1].times == 2 && goals[1].skater_name == "Bob Burnquist" && goals[1].skaters.size() == 2 &&
              goals[1].skaters[1] == "Bob Burnquist" && goals[2].level == 1 && goals[2].number == -1);
        st::Visit g5 = make(74, "2026-12-02 10:20:00", "career", 0, 1, 120000);   // the same skater again (a speed run): one more time, no more skaters
        g5.records = {{"goal", 50000, "3. Collect S-K-A-T-E"}};
        CHECK(st::goal_times({g1, g2, g5})[1].times == 3 && st::goal_times({g1, g2, g5})[1].skaters.size() == 2);
        CHECK(st::best_records({g1}).empty() && st::goal_times({}).empty());   // goals are not records
        // the level's whole list: ten rows, got by number (or by words when the record has none), the rest not got; a level with no goals has no list
        st::SavedCareer files;   // what the career files have: Tony's 0 and 3, Bob's 3
        files.masks[0][0] = 0x009, files.masks[1][0] = 0x008;
        const auto hangar = st::goal_checklist({g1, g2, g3, g4}, 0, files);
        CHECK(hangar.size() == 10 && hangar[0].got && hangar[0].time.best == 90000 && hangar[3].got && hangar[3].time.best == 35500 && !hangar[4].got &&
              !hangar[5].got && !hangar[9].got && hangar[9].words == "100% Goals and Cash");
        const auto school = st::goal_checklist({g4}, 1);
        CHECK(school.size() == 10 && std::none_of(school.begin(), school.end(), [](const st::GoalRow& r) { return r.got; }));   // "Barrel Hunt" is the Hangar's
        g4.records = {{"goal", 60000, "wallride 5 bells"}};
        // the visits alone (a speed run's goals are among them, unmarked) count nothing, anywhere
        CHECK(!st::goal_checklist({g1, g4}, 1)[4].got && !st::goal_checklist({g1, g2}, 0)[3].got && st::skater_career({g1, g2, g4}, 0, {}).got == 0 &&
              st::level_completion({g1, g2, g4}, {}, 0).goals == 0 && st::goals_got({g1, g2, g4}, {}) == 0);
        files.masks[0][1] = 0x010;
        CHECK(st::goal_checklist({g4}, 1, files)[4].got && st::goal_checklist({g4}, 1, files)[4].time.best == 60000 && st::goal_checklist({g1}, 2).empty() && st::goal_checklist({g1}, 10).empty() && st::level_goals(6) != nullptr);
        // a skater's career: the goals got with that skater on THPS2's five goal levels and THPS1's six, and a gold on each of the nine contest levels: 95 in all
        opentony::scores::Record silver, gold, other;
        silver.mode = gold.mode = other.mode = opentony::scores::Mode::Competition;
        silver.level = 2, silver.skater = 0, silver.medal = "silver";
        gold.level = 5, gold.skater = 0, gold.medal = "gold";
        other.level = 7, other.skater = 1, other.medal = "gold";   // another skater's
        const st::Career tony = st::skater_career({g1, g2, g3, g4}, 0, {silver, gold, other}, files);
        CHECK(tony.total == 95 && tony.rows.size() == 20 && tony.rows[0].level == 0 && tony.rows[0].got == 2 && tony.rows[0].total == 10 && tony.rows[0].missing.size() == 8 &&
              tony.rows[1].level == 1 && tony.rows[1].got == 1 && tony.rows[2].contest && tony.rows[2].medal == "silver" && tony.rows[2].got == 0 &&
              tony.rows[5].level == 5 && tony.rows[5].got == 1 && tony.rows[7].level == 7 && tony.rows[7].medal.empty() && tony.got == 4);
        CHECK(st::skater_career({}, 0, {}, {}, false).total == 92 && st::skater_career({}, 0, {}, {}, false).rows.size() == 17);   // without THPS3's disc
        CHECK(st::skater_career({g1, g2}, 1, {other}, files).got == 2 && st::skater_career({}, 3, {}).got == 0);
        // the retired ladder's golds on levels that were no contest (The Hangar, THPS1's Warehouse) count nowhere; THPS2's file of Chicago (11) is THPS1's (17)
        opentony::scores::Record hangar_gold = gold, ware_gold = gold, chicago = silver, tokyo = gold;
        hangar_gold.level = 0;
        ware_gold.level = 14;
        chicago.level = 11;
        tokyo.level = 30;
        const st::Career more = st::skater_career({g1, g2, g3, g4}, 0, {silver, gold, hangar_gold, ware_gold, chicago, tokyo}, files);
        CHECK(more.rows[0].got == 2 && more.rows[0].medal.empty() && more.got == 5 && more.rows[8].level == 14 && more.rows[8].got == 0 && more.rows[11].level == 17 &&
              more.rows[11].contest && more.rows[11].medal == "silver" && more.rows[19].level == 30 && more.rows[19].got == 1);
        CHECK(st::level_gaps({}, 0).size() == 21 && st::level_gaps({}, 9).size() == 70 && st::level_gaps({}, 12).empty() && st::level_gaps({}, 13).empty() && st::level_goal_count(14) == 6 && st::level_goal_count(17) == 0);
        const st::SkaterMedals medals = st::skater_medals({silver, gold, hangar_gold, ware_gold, chicago, tokyo, other}, 0);
        CHECK((medals.golds == 2 && medals.silvers == 2 && medals.bronzes == 0 && medals.levels == 9 && medals.gold_levels == std::vector<int>{5, 30}));
        CHECK(st::skater_medals({}, 0, {}, false).levels == 6);
        CHECK(st::level_completion({}, {hangar_gold}, 0).golds_total == 0 && st::contest_golds({hangar_gold}, 0).golds == 0 && st::level_completion({}, {tokyo}, 30).golds == 1);
        // a contest level's golds: every gold run there, and the different skaters with one; silver, another level and another mode count for nothing
        opentony::scores::Record again = gold, third = gold, single = gold;
        third.skater = 4;
        single.mode = opentony::scores::Mode::Single;
        const st::ContestGolds skate_street = st::contest_golds({silver, gold, other, again, third, single}, 5);
        CHECK((skate_street.golds == 3 && skate_street.skaters == std::vector<int>{0, 4}));
        CHECK(st::contest_golds({silver}, 2).golds == 0 && st::contest_golds({silver}, 2).skaters.empty() && st::contest_golds({other}, 7).golds == 1);
        {   // the Contests board's tiles: the best total, heat and combo, each a run of its own; other levels, moves, modes and cheats left out
            opentony::scores::Record big_heat = silver, revert = gold;
            silver.judged = 1700, gold.judged = 1800, big_heat.judged = 1500, hangar_gold.judged = 2900, revert.judged = 2990;
            silver.score = 40000, gold.score = 50000, big_heat.score = 90000, hangar_gold.score = 990000, revert.score = 990000;
            revert.rules = "thps3";
            const auto visit = [](int level, const char* mode, std::int64_t combo, bool cheat, int rules) {
                st::Visit v;
                v.level = level;
                v.mode = mode;
                v.cheat = cheat;
                if (rules != 0) {
                    v.counters[st::kRulesKey] = rules;
                }
                v.records.push_back({"best_combo", combo, {}});
                return v;
            };
            const std::vector<st::Visit> visits{visit(5, "career", 7000, false, 0), visit(7, "career", 9000, false, 0),  visit(5, "single", 80000, false, 0),
                                                visit(0, "career", 80000, false, 0), visit(5, "career", 80000, true, 0), visit(5, "career", 60000, false, 3)};
            const std::vector<opentony::scores::Record> runs{silver, gold, big_heat, hangar_gold, revert};
            const st::ContestBests all_bests = st::contest_bests(runs, visits, -1, "");
            CHECK(all_bests.total && all_bests.total->judged == 1800 && all_bests.heat && all_bests.heat->score == 90000 && all_bests.combo && all_bests.combo->value == 9000 &&
                  all_bests.combo->level == 7);
            const st::ContestBests here = st::contest_bests(runs, visits, 5, "");
            CHECK(here.combo && here.combo->value == 7000 && st::contest_bests(runs, visits, 5, "thps3").combo->value == 60000 && st::contest_bests(runs, visits, 5, "thps3").total->judged == 2990);
            const st::ContestBests none = st::contest_bests(runs, visits, 22, "");
            CHECK(!none.total && !none.heat && !none.combo);
            // All movesets: every game's runs ranked together, each keeping whose moves it had
            std::vector<opentony::scores::Record> mixed(3);
            for (std::size_t k = 0; k < mixed.size(); ++k) {
                mixed[k].mode = opentony::scores::Mode::Competition;
                mixed[k].level = 22;
                mixed[k].order = k;
                mixed[k].judged = 500 + 10 * static_cast<int>(k);
            }
            mixed[1].rules = "thps3";
            mixed[2].rules = "thps4";
            const auto together = opentony::scores::best(mixed, 22, opentony::scores::Board::Competitions, 20);
            CHECK(together.size() == 3 && together[0].rules == "thps4" && together[1].rules == "thps3" && together[2].rules.empty());
            CHECK(st::contest_bests(mixed, {}, 22, std::nullopt).total->judged == 520 && st::contest_bests(mixed, {}, 22, "").total->judged == 500 &&
                  st::contest_bests(mixed, {}, 22, "thps3").total->judged == 510);
            CHECK(opentony::runtime::moves::tag_game("") == "THPS2" && opentony::runtime::moves::tag_game("thps4") == "THPS4" && opentony::runtime::moves::tag_name("thps4") == "THPS4 moveset");
        }
        CHECK(st::percent_tenth(0, 0) == "-" && st::percent_tenth(168, 2791) == "6.0%" && st::percent_tenth(2790, 2791) == "99.9%" && st::percent_tenth(5, 5) == "100%" && st::percent_tenth(1, 2791) == "0.0%");
        CHECK(st::is_contest_level(2) && st::is_contest_level(5) && st::is_contest_level(7) && st::is_contest_level(17) && st::is_contest_level(28) && !st::is_contest_level(0) && !st::is_contest_level(8) &&
              !st::is_contest_level(14));
        {   // THPS4's contests: on the Contests board, in no completion and no medal count (their golds are the career's goals)
            CHECK(st::is_board_contest(2) && st::is_board_contest(32) && st::is_board_contest(38) && !st::is_board_contest(39) && !st::is_board_contest(31) && !st::is_board_contest(0));
            opentony::scores::Record college;
            college.mode = opentony::scores::Mode::Competition;
            college.level = 32, college.skater = 0, college.judged = 1900, college.score = 70000, college.medal = "gold";
            st::Visit roam;
            roam.level = 32, roam.mode = "career";
            roam.records.push_back({"best_combo", 99000, {}});
            const st::ContestBests bests = st::contest_bests({college}, {roam}, 32, "");
            CHECK(bests.total && bests.total->judged == 1900 && bests.heat && bests.heat->score == 70000 && !bests.combo && st::contest_bests({college}, {roam}, -1, "").total);
            CHECK(st::skater_medals({college}, 0).golds == 0 && st::skater_medals({college}, 0).levels == 9 && st::contest_golds({college}, 32).golds == 0 &&
                  st::level_completion({}, {college}, 32).golds_total == 0 && st::skater_career({}, 0, {college}).got == 0);
        }
        // the roster: every character but the fourth created skater (16), which the game never offers: "5 / 19 skaters"
        CHECK(st::is_listed_skater(0) && st::is_listed_skater(13) && st::is_listed_skater(15) && !st::is_listed_skater(16) && st::is_listed_skater(19) &&
              !st::is_listed_skater(20) && !st::is_listed_skater(-1) && st::skater_total() == 19);
        CHECK(st::skater_count({0, 4, 4, 12, 16, 17, 19}) == 5 && st::skater_count_text(5) == "5 / 19 skaters" && st::skater_count_text(st::skater_count({})) == "0 / 19 skaters");
        CHECK(st::skater_places({}).size() == 19);
        CHECK(goals[1].skater_ids == std::vector<int>({0, 1}));
        // a level's completion: its gaps (any skater), each goal with each of the 19 skaters, a contest's gold with each; one item each
        st::Visit spidey = make(75, "2026-12-02 10:25:00", "career", 0, 19, 120000);   // a secret skater's goal counts as any other
        spidey.records = {{"goal", 1000, "4. Barrel Hunt"}, {"gap", 2, "[BIG LIGHT HOPPER]"}, {"gap", 1, "[SOME GAP]"}};   // a name not on the list counts nothing
        files.masks[19][0] = 0x010;
        const st::Completion hangar_done = st::level_completion({g1, g2, g3, g4, spidey}, {}, 0, files);
        CHECK(hangar_done.goals_total == 10 && hangar_done.goals == 3 && hangar_done.gaps == 1 && hangar_done.gaps_total == st::level_gap_total(0) &&
              hangar_done.golds_total == 0 && hangar_done.total() == 10 + st::level_gap_total(0) && hangar_done.got() == 4);
        const st::Completion street = st::level_completion({}, {silver, gold, other, again, third, single}, 5);
        CHECK(street.golds == 1 && street.golds_total == 1 && street.goals_total == 0 && street.total() == 1 + st::level_gap_total(5));
        CHECK(st::level_completion({}, {}, 13).total() == 0);   // a park: no goals, no gaps, no medal
        CHECK(st::percent_of(0, 10) == "0%" && st::percent_of(199, 200) == "99%" && st::percent_of(3, 3) == "100%" && st::percent_of(1, 0) == "-");
    }
    // the original game's saves: goals, medals and gaps, joined to the visits' by skater, level and goal
    {
        const auto save = [](std::vector<std::pair<std::size_t, std::uint16_t>> words) {
            std::vector<std::uint8_t> b(0x2000);
            b[0] = 'S', b[1] = 'C', b[2] = 0x12, b[3] = 1;   // as the game writes it, a career, a replay and a park alike
            b[0x201] = 0x15, b[0x202] = 0x10;   // 0x101500
            for (const auto& [at, value] : words) {
                b[0x200 + at] = static_cast<std::uint8_t>(value & 0xff);
                b[0x201 + at] = static_cast<std::uint8_t>(value >> 8);
            }
            return b;
        };
        const auto mask = [](std::size_t skater, std::size_t level) { return 4 + skater * 0x104 + 0x0c + level * 2; };
        // Tony: the Hangar's goals 3 and 4, silver at Marseille, gold at The Bullring; Bob: goal 3; the unused skater 16: goal 3; the Hangar's first gap and School II's 33rd
        const std::vector<std::uint8_t> good = save({{mask(0, 0), 0x18}, {mask(0, 2), 0x1800}, {mask(0, 7), 0x9c00}, {mask(1, 0), 0x08}, {mask(16, 0), 0x08}, {0x17d4, 1}, {0x17d4 + 12 + 4, 1}});
        const auto parsed = st::parse_career_save(good);
        CHECK(parsed && parsed->goal(0, 0, 3) && parsed->goal(0, 0, 4) && !parsed->goal(0, 0, 5) && !parsed->goal(0, 0, 10) && !parsed->goal(20, 0, 3) && !parsed->goal(0, 10, 3) &&
              std::string(parsed->medal(0, 2)) == "silver" && std::string(parsed->medal(0, 7)) == "gold" && parsed->gap(0, 0) && !parsed->gap(0, 1) && parsed->gap(1, 32));
        // another program's file, no career image (a replay, a park), a bad created skater, a short file: passed over
        for (const auto& [at, value] : std::vector<std::pair<std::size_t, std::uint8_t>>{{0, 'X'}, {0x201, 0x16}, {0x200 + 0x1a46, 7}}) {
            std::vector<std::uint8_t> bad = good;
            bad[at] = value;
            CHECK(!st::parse_career_save(bad));
        }
        CHECK(!st::parse_career_save({}) && !st::parse_career_save({good.begin(), good.begin() + 0x1000}));
        const fs::path saves = dir / "saves";
        fs::create_directories(saves);
        const auto put = [&saves](const char* name, const std::vector<std::uint8_t>& b) {
            std::ofstream(saves / name, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        };
        put("A.SAV", good);
        put("B.sav", save({{mask(2, 0), 0x08}}));
        put("BROKEN.SAV", {'S', 'C', 0x12, 1});
        put("C.PRK", save({{mask(3, 0), 0x08}}));
        const st::SavedCareer all = st::load_career_saves(saves);
        CHECK(all.goal(0, 0, 3) && all.goal(2, 0, 3) && !all.goal(3, 0, 3) && !st::load_career_saves(saves / "none").goal(0, 0, 3));
        // the union: goal 3 seen in a visit with Tony counts once; the time is the visits', a goal only the save has is got with none
        st::Visit v = make(78, "2026-12-22 10:00:00", "career", 0, 0, 60000);
        v.records = {{"goal", 41000, "3. Collect S-K-A-T-E"}, {"gap", 2, "[BIG LIGHT HOPPER]"}};
        const auto rows = st::goal_checklist({v}, 0, all);
        CHECK(rows[3].got && rows[3].time.best == 41000 && rows[3].time.skater_ids == (std::vector<int>{0, 1, 2}) && rows[3].time.skaters[1] == "Bob Burnquist" &&
              rows[4].got && rows[4].time.best == -1 && rows[4].time.skater_ids == std::vector<int>{0} && !rows[5].got);
        opentony::scores::Record gold;
        gold.mode = opentony::scores::Mode::Competition;
        gold.level = 7, gold.skater = 0, gold.medal = "gold";
        const st::Career tony = st::skater_career({v}, 0, {gold}, all);
        CHECK(tony.rows[0].got == 2 && tony.rows[2].medal == "silver" && tony.rows[7].medal == "gold" && tony.got == 3 && st::skater_career({}, 1, {}, all).got == 1);
        CHECK(st::contest_golds({gold}, 7, all).golds == 1 && st::contest_golds({}, 7, all).golds == 1 && st::contest_golds({}, 2, all).golds == 0);
        CHECK(st::skater_medals({}, 0, all).golds == 1 && st::skater_medals({}, 0, all).silvers == 1);
        // Arcade's CAREER file: a set with the visits, the scores and the saves; read only; a v1 line, no skater's yet, counts for nobody
        {
            const std::string text = "# THPSource2 arcade career v2\nskater\tlevel\tgoals\tcash0\tcash1\n0\t0\t56\t255\t0\n0\t2\t1024\t0\t0\n0\t7\t1024\t0\t0\n1\t14\t1023\t0\t0\n"
                                     "1\t17\t2048\t0\t0\n16\t0\t1023\t0\t0\n22\t0\t3\t0\t0\n0\t33\t1023\t0\t0\nrubbish\n1\t1023\t0\t0\n";
            std::ofstream(saves / "arcade_career.tsv", std::ios::binary) << text;
            const st::SavedCareer arcade = st::load_arcade_career(saves, {v});
            st::SavedCareer both = all;
            both.add(arcade);
            const auto joined = st::goal_checklist({v}, 0, both);   // Tony's 3 (visit, save, file), 4 (save, file), 5 (file)
            CHECK(joined[3].time.best == 41000 && joined[3].time.skater_ids == (std::vector<int>{0, 1, 2}) && joined[4].time.skater_ids == std::vector<int>{0} && joined[5].got &&
                  joined[5].time.best == -1 && joined[5].time.skaters == std::vector<std::string>{"Tony Hawk"} && !joined[6].got && joined[0].time.skater_ids == std::vector<int>{22});
            const st::Career with = st::skater_career({v}, 0, {gold}, both);
            CHECK(with.rows[0].got == 3 && with.rows[2].medal == "gold" && with.got == 5 && with.total == tony.total);
            {   // by game: goals and golds apart, together the career
                const st::Completion two = st::career_share(with, 2), one = st::career_share(with, 1), three = st::career_share(with, 3);
                CHECK(two.goals == 3 && two.goals_total == 50 && two.golds == 2 && two.golds_total == 3 && one.goals_total == 36 && one.golds_total == 3 && one.got() == 0);
                CHECK(three.golds_total == 3 && st::career_share(with, 4).total() == 0);
                st::Completion sum = one;
                sum += two;
                sum += three;
                CHECK(sum.got() == with.got && sum.total() == with.total && !sum.complete() && !st::Completion{}.complete());
            }
            CHECK(st::skater_medals({gold}, 0, both).golds == 2 && st::contest_golds({gold}, 7, both).golds == 1 && st::contest_golds({}, 2, both).skaters == std::vector<int>{0});
            // with no stats file: the file alone; THPS1's six goals of a word of ten bits, a silver, a new skater's own page
            const st::Career bob = st::skater_career({}, 1, {}, arcade);
            CHECK(bob.got == 6 && st::skater_medals({}, 1, arcade).silvers == 1 && st::skater_career({}, 0, {}, arcade).got == 5 && st::skater_career({}, 22, {}, arcade).got == 2);
            CHECK(st::goals_got({}, arcade) == 9 && st::level_completion({}, {}, 0, arcade).goals == 3 && st::level_completion({}, {}, 14, arcade).goals == 6);
            // a goal got only with a cheat on is out, one a clean visit has too is not
            st::Visit cheat = v;
            cheat.cheat = true;
            cheat.records = {{"goal", 1000, "3. Collect S-K-A-T-E"}, {"goal", 2000, "4. Barrel Hunt"}, {"goal", 3000, "7. Other"}};
            const st::SavedCareer honest = st::load_arcade_career(saves, {cheat, v});
            CHECK(honest.goal(0, 0, 3) && !honest.goal(0, 0, 4) && honest.goal(0, 0, 5) && honest.goal(1, 14, 4) && std::string(honest.medal(0, 2)) == "gold");
            CHECK(!st::load_arcade_career(saves, {cheat}).goal(0, 0, 3) && st::skater_career({}, 0, {}, st::load_arcade_career(saves / "none", {})).got == 0);
            CHECK(read_file(saves / "arcade_career.tsv") == text);
        }
        // one career (ArcadePolishDec23.md M3d): the game joins the saves and the older contests to its own file, once, and the two shares of a skater are equal
        {
            namespace ac = opentony::kitdll::arcade_career;
            namespace ap = opentony::kitdll::arcade_progress;
            const std::vector<std::uint8_t> classic = save({{mask(0, 0), 0x3ff}, {mask(0, 2), 0x1800}, {4 + 0x44, 0x00ff}, {4 + 0x44 + 6, 0x0001}, {mask(16, 0), 0x3ff}, {mask(5, 1), 0x007}});
            const st::SavedCareer one = *st::parse_career_save(classic);
            CHECK(one.cash[0][0][0] == 0xff && one.cash[0][0][1] == 0x10000 && one.cash[0][1][0] == 0);
            opentony::scores::Record old_gold = gold, old_silver = gold, no_contest = gold, single = gold;
            old_gold.level = 2, old_gold.skater = 6;
            old_silver.level = 11, old_silver.skater = 6, old_silver.medal = "silver";   // THPS2's file of Chicago: THPS1's
            no_contest.level = 0;
            single.mode = opentony::scores::Mode::Single, single.level = 5, single.skater = 6;
            const std::vector<opentony::scores::Record> runs{gold, old_gold, old_silver, no_contest, single};
            ac::Career game;
            game.of(0).merge(0, 0x003, 0x1, 0);
            CHECK(!game.of(0).open(3));
            CHECK(st::join_careers(game, one, runs));
            const ac::Progress tony_game = game.of(0);
            CHECK(tony_game.level(0).goals == 0x3ff && tony_game.level(0).cash[0] == 0xff && tony_game.medal(2) == ac::kSilver && tony_game.medal(7) == ac::kGold && tony_game.open(3) &&
                  game.of(6).medal(2) == ac::kGold && game.of(6).medal(17) == ac::kSilver && game.of(6).medal(5) == ac::kNone && game.of(5).got(1) == 3 &&
                  game.find(16) == nullptr && game.find(3) == nullptr);
            const int paid = tony_game.game_cash(2);
            ac::Level hangar_level = tony_game.level(0);
            CHECK(paid == ac::cash(0, hangar_level) + ac::purse_paid(2, ac::kSilver) + ac::purse_paid(7, ac::kGold));
            CHECK(!st::join_careers(game, one, runs) && game.of(0).game_cash(2) == paid);   // at the next start: nothing new, nothing paid twice
            // and back (PolishList3.md M6): Classic loads a career and has what Arcade's file holds, each thing once
            {
                const auto image_of = [](std::vector<std::uint8_t>& bytes) { return std::span(bytes).subspan(0x200, st::save_image::kSize); };
                const auto word = [](const std::vector<std::uint8_t>& bytes, int skater, std::size_t at) {
                    std::uint32_t v = 0;
                    std::memcpy(&v, bytes.data() + 0x200 + 4 + static_cast<std::size_t>(skater) * 0x104 + at, 4);
                    return static_cast<int>(v);
                };
                ac::Career arcade;
                arcade.own(0).merge(0, 0x007, 0x3, 0);
                arcade.own(0).merge(2, 0x400, 0, 0);
                arcade.own(0).merge(5, 0x1000, 0, 0);
                arcade.own(0).merge(14, 0x3f, 0, 0);    // THPS1's, THPS3's and a new skater's stay Arcade's
                arcade.own(0).merge(23, 0x3ff, 0, 0);
                arcade.own(22).merge(0, 0x3ff, 0, 0);
                arcade.own(16).merge(0, 0x3ff, 0, 0);
                arcade.own(1).merge(1, 0x003, 0, 0);
                arcade.own(ac::kShared).merge(0, 0x3ff, 0, 0);
                // Tony has the first goal, its cash partly spent, a silver at Marseille and a better medal at Skatestreet; Bob has nothing; Rune (5) is in the save alone
                std::vector<std::uint8_t> loaded = save({{mask(0, 0), 0x001}, {mask(0, 2), 0x1800}, {mask(0, 5), 0x800}, {4, 1}, {4 + 4, 5000}, {4 + 8, 1000}, {mask(5, 1), 0x007}});
                for (std::size_t k = 0; k < 20; ++k) {   // Tony's and Bob's stat points (+0x38), as bought: Arcade's progress never changes them
                    loaded[0x204 + (k / 10) * 0x104 + 0x38 + k % 10] = static_cast<std::uint8_t>(2 + k % 7);
                }
                const std::vector<std::uint8_t> untouched = loaded;
                const st::ImageJoin first = st::join_into_image(image_of(loaded), arcade, {});
                const int goal_cash = 200 + 500 + 50 + 50, tony_cash = goal_cash + 2750;   // two goals, two icons, gold's own step over silver
                CHECK(first.skaters == 2 && first.goals == 4 && first.medals == 1 && first.cash == tony_cash + 200 + 350);
                const st::SavedCareer now = *st::parse_career_save(loaded);
                CHECK(now.masks[0][0] == 0x007 && now.cash[0][0][0] == 0x3 && std::string(now.medal(0, 2)) == "gold" && std::string(now.medal(0, 5)) == "silver" && now.masks[1][1] == 0x003);
                CHECK(word(loaded, 0, 4) == 5000 + tony_cash && word(loaded, 0, 8) == 1000 + tony_cash && word(loaded, 1, 4) == 550 && word(loaded, 1, 8) == 550);
                CHECK(loaded[0x204] == 3 && loaded[0x204 + 3] == 1 && loaded[0x204 + 0x104] == 2);   // the record's goals and golds, which the unlocks count
                for (const std::size_t at : {std::size_t{0x204 + 0x38}, std::size_t{0x204 + 0x104 + 0x38}}) {
                    CHECK(std::equal(loaded.data() + at, loaded.data() + at + 10, untouched.data() + at));   // the stats
                }
                // every other skater, the gaps and the rest of the image as they were
                CHECK(std::equal(loaded.begin() + 0x204 + 2 * 0x104, loaded.end(), untouched.begin() + 0x204 + 2 * 0x104));
                // loaded again, or saved and loaded: nothing new, and Arcade learns only what Classic had
                const std::vector<std::uint8_t> once = loaded;
                CHECK(!st::join_into_image(image_of(loaded), arcade, {}).any() && loaded == once);
                ac::Career back = arcade;
                CHECK(st::join_careers(back, now, {}) && !st::join_careers(back, now, {}) && back.own(0).medal(5) == ac::kSilver && back.own(5).got(1) == 3 && back.own(0).got(0) == 3);
                CHECK(!st::join_into_image(image_of(loaded), back, {}).any());
                // a cheat's goals stay out, those alone
                std::vector<std::uint8_t> clean = untouched;
                const st::ImageJoin honest_join = st::join_into_image(image_of(clean), arcade, {{{0, 0}, 0x002}});
                CHECK(honest_join.goals == 3 && st::parse_career_save(clean)->masks[0][0] == 0x005 && word(clean, 0, 4) == 5000 + tony_cash - 200);
                // nine goals in one, the cash in the other: whole together, so the tenth comes with its cash; not when it was a cheat's
                std::vector<std::uint8_t> halves = save({{mask(0, 0), 0x1ff}, {4, 9}});
                ac::Career icons;
                icons.own(0).merge(0, 0, 0xff, 0);
                std::vector<std::uint8_t> halves_cheat = halves;
                CHECK(st::join_into_image(image_of(halves), icons, {}).cash == 500 + 200 && st::parse_career_save(halves)->masks[0][0] == 0x3ff && halves[0x204] == 10);
                CHECK(st::join_into_image(image_of(halves_cheat), icons, {{{0, 0}, 0x200}}).cash == 500 && st::parse_career_save(halves_cheat)->masks[0][0] == 0x1ff);
                // no career image (an old format, a damaged one): left alone
                std::vector<std::uint8_t> old = untouched;
                old[0x202] = 0x11;
                const std::vector<std::uint8_t> old_was = old;
                CHECK(!st::join_into_image(image_of(old), arcade, {}).any() && old == old_was && !st::join_into_image(std::span(old).first(100), arcade, {}).any());
            }
            // a goal got only with a cheat on: not from a save, and not counted when the file has it; the levels it opened stay open
            st::Visit cheat = make(90, "2026-12-22 11:00:00", "career", 0, 0, 60000, true);
            cheat.records = {{"goal", 1000, "3. Collect S-K-A-T-E"}};
            const st::CheatGoals cheated = st::cheat_only_goals({cheat});
            const st::SavedCareer honest = st::honest_saves(one, cheated);
            CHECK(!honest.goal(0, 0, 3) && honest.goal(0, 0, 4) && std::string(honest.medal(0, 2)) == "silver");
            // the launcher before the game has joined them, and after, and the game: the same share for every skater
            const fs::path own = dir / "one-career";
            fs::create_directories(own);
            std::ofstream(own / "TONY.SAV", std::ios::binary).write(reinterpret_cast<const char*>(classic.data()), static_cast<std::streamsize>(classic.size()));
            ac::Career file;
            file.of(0).merge(3, 0x03f, 0, 0);
            file.of(0).merge(14, 0x3f, 0, 0);
            file.of(6).award(5, ac::kBronze);
            const auto launcher_share = [&](int skater) {
                st::SavedCareer files = st::honest_saves(st::load_career_saves(own), cheated);
                files.add(st::load_arcade_career(own, {cheat}));
                const st::Career c = st::skater_career({cheat, v}, skater, runs, files, false);
                return std::pair(c.got, c.total);
            };
            for (int start = 0; start < 2; ++start) {
                CHECK(file.save(own / "arcade_career.tsv"));
                std::vector<std::pair<int, int>> before;
                for (int skater = 0; skater < 8; ++skater) {
                    before.push_back(launcher_share(skater));
                }
                CHECK(st::drop_cheat_goals(file, cheated) == (start == 0));
                CHECK(st::join_careers(file, st::honest_saves(st::load_career_saves(own), cheated), runs) == (start == 0));
                for (int skater = 0; skater < 8; ++skater) {
                    const ac::Progress* p = file.find(skater);
                    const ac::Progress counted = p != nullptr ? *p : ac::Progress{};
                    int got = 0, of = 0;
                    for (const ap::Game& g : ap::games(&counted, true)) {
                        got += g.goals + g.gold, of += g.goals_of + g.gold_of;
                    }
                    CHECK(before[static_cast<std::size_t>(skater)] == std::pair(got, of) && st::percent_of(got, of) == std::to_string(ap::percent(ap::games(&counted, true))) + "%");
                }
            }
            CHECK(launcher_share(0).first == 9 + 6 + 6 + 1 && read_file(own / "TONY.SAV") == std::string(classic.begin(), classic.end()));
            // an older build kept the goal: taken out once, the levels it opened stay open, and got again without a cheat it counts, for the launcher too
            ac::Career kept;
            kept.own(0).merge(0, 0x3ff, 0, 0);
            kept.own(1).merge(0, 0x3ff, 0, 0);
            const int counter = kept.own(0).counter(2);
            CHECK(kept.save(own / "arcade_career.tsv") && !st::load_arcade_career(own, {cheat}).goal(0, 0, 3));
            CHECK(st::drop_cheat_goals(kept, cheated) && !st::drop_cheat_goals(kept, cheated));
            CHECK(kept.own(0).got(0) == 9 && kept.own(1).got(0) == 10 && kept.own(0).counter(2) == counter && kept.own(0).game_cash(2) < counter);
            CHECK(kept.save(own / "arcade_career.tsv"));
            ac::Career again;
            CHECK(again.load(own / "arcade_career.tsv") && again.checked() && again.own(0).got(0) == 9 && again.own(0).counter(2) == counter);
            CHECK(again.own(0).merge(0, 1u << 3, 0, 0) && again.save(own / "arcade_career.tsv") && st::load_arcade_career(own, {cheat}).goal(0, 0, 3));
        }
        // the Hangar's bit 0 is the first of its gaps in the game's table; the visits' gap is another
        const auto gaps = st::level_gaps({v}, 0, all);
        CHECK(std::count_if(gaps.begin(), gaps.end(), [](const st::GapFound& g) { return g.found(); }) == 2 && gaps[6].saved && gaps[6].times == 0 && gaps[6].name == "Halfpipe Hangtime");
        const st::Completion hangar = st::level_completion({v}, {}, 0, all);
        CHECK(hangar.goals == 2 && hangar.gaps == 2 && st::level_completion({}, {}, 7, all).golds == 1 && st::level_completion({}, {}, 1, all).gaps == 1);
        CHECK(st::goals_got({v}, all) == 4 && st::goals_got({}, {}) == 0);
        // the bits of a save the game wrote (2026-12-22, headless): a career that completed ROLLIN GAP and WINGTIP HANGTIME in the Hangar, LEAP OF FAITH and DROP OUT ROOF
        // GAP in School II; the names are the ones the game showed for them
        const auto partial = st::parse_career_save(save({{0x17d4, 0x14}, {0x17d4 + 12, 0x05}}));
        CHECK(partial.has_value());
        const auto named_gaps = [](const std::vector<st::GapFound>& list) {
            std::set<std::pair<int, std::string>> out;
            for (const st::GapFound& g : list) {
                if (g.found()) {
                    out.emplace(g.level, g.name);
                }
            }
            return out;
        };
        const std::set<std::pair<int, std::string>> hangar_two{{0, "Rollin Gap"}, {0, "Wingtip Hangtime"}}, school_two{{1, "Leap of Faith!!!"}, {1, "Drop Out Roof Gap!"}};
        CHECK(named_gaps(st::level_gaps({}, 0, *partial)) == hangar_two && named_gaps(st::level_gaps({}, 1, *partial)) == school_two);
        // the game's own checklist and NEW GAP! take them all at once
        std::set<std::pair<int, std::string>> four = hangar_two;
        four.insert(school_two.begin(), school_two.end());
        CHECK(named_gaps(st::saved_gaps(*partial)) == four && st::saved_gaps({}).empty());
        // every bit names one of its level's gaps, and every gap has a bit
        for (int level = 0; level < st::kSavedLevels; ++level) {
            std::set<int> named(st::kGapBitNames[level], st::kGapBitNames[level] + st::kGapBitCounts[level]);
            CHECK(static_cast<int>(named.size()) == st::level_gap_total(level) && *named.rbegin() == st::level_gap_total(level) - 1 && st::kGapBitCounts[level] <= 96);
        }
    }
    // THPS1's levels (14 + row): each level's gaps from its TRG, Streets' two Ramp 2 Ramps one name; a gap found on Warehouse lights its tile there only
    {
        CHECK(st::level_gap_total(14) == 16 && st::level_gap_total(18) == 25 && st::level_gap_total(21) == 22 && st::level_gap_total(22) == 10 &&
              st::level_gap_total(13) == 0 && st::level_gap_total(23) == 0 && st::level_gaps({}, 19).front().name == "25 Feet");
        st::Visit ware = make(76, "2026-12-02 10:30:00", "career", 14, 0, 60000);
        ware.records = {{"gap", 3, "[KICKER GAP]"}, {"gap", 1, "[LOMBARD GAP]"}};   // Streets' gap on Warehouse: not on its list
        const std::vector<st::GapFound> found = st::level_gaps({ware}, 14);
        CHECK(std::count_if(found.begin(), found.end(), [](const st::GapFound& g) { return g.times > 0; }) == 1 &&
              std::find_if(found.begin(), found.end(), [](const st::GapFound& g) { return g.name == "Kicker Gap"; })->times == 3);
        const st::Completion ware_done = st::level_completion({ware}, {}, 14);
        CHECK(ware_done.gaps == 1 && ware_done.gaps_total == 16 && ware_done.goals_total == 6 && st::level_completion({ware}, {}, 18).gaps == 0);
    }
    // THPS3's imported levels: gap names from gaps.bin rows at run time, by id; headers dropped; a long name cut to the game's 35; cleared with no rows
    {
        namespace ls = opentony::runtime::level_set;
        namespace ar = opentony::runtime::arcade;
        const std::string long_name(40, 'X');
        const std::vector<ls::GapRow> rows = {{0x80, 0xfffe, 0, "AIR GAPS"}, {0x13, 2500, 100, "FOUNDRY ONE"}, {0x13, 2501, 50, long_name}, {0x13, 1000, 75, "LA ONE"}};
        st::set_imported_gap_names(ar::kThps3Set, rows);
        const int foundry = ar::kThps3First + ls::imported_gap_level(ar::kThps3Set, 2500), la = ar::kThps3First + ls::imported_gap_level(ar::kThps3Set, 1000);
        CHECK(foundry != la && st::level_gap_total(foundry) == 2 && st::level_gap_total(la) == 1 && st::level_gap_total(ar::kThps4First) == 0);
        st::Visit v = make(77, "2026-12-21 10:30:00", "freeskate", foundry, 0, 60000);
        v.records = {{"gap", 2, "[FOUNDRY ONE]"}, {"gap", 1, "[" + long_name.substr(0, 35) + "]"}, {"gap", 1, "[LA ONE]"}};
        const st::Completion done = st::level_completion({v}, {}, foundry);
        {   // a skater's gaps in a game (the game's PROGRESS and a skater's Completion): each once, on every level of the game, landed without a cheat by that skater
            st::Visit other = v, cheated = v, chopper = v;
            other.skater = 1, other.level = la, other.records = {{"gap", 1, "[LA ONE]"}, {"gap", 3, "[NOT LISTED]"}};
            cheated.skater = 2, cheated.cheat = true;
            chopper.level = 8, chopper.records = {{"gap", 1, std::string(st::kGapNames[8][0])}};
            const st::SkaterGaps gaps = st::gaps_by_skater({v, v, other, cheated, chopper});
            CHECK(st::game_gaps(gaps, 0, 3).found == 2 && st::game_gaps(gaps, 0, 3).total == 3 && st::game_gaps(gaps, 1, 3).found == 1 && st::game_gaps(gaps, 2, 3).found == 0);
            CHECK(st::game_gaps(gaps, 0, 2).found == 1 && st::game_gaps(gaps, 0, 1).found == 0 && st::game_gaps(gaps, 0, 4).total == 0 && st::game_gaps(gaps, 0, 5).total == 0);
            int thps1 = 0, thps2 = 0;
            for (int level = 0; level < ar::kThps3First; ++level) {
                (level >= 14 ? thps1 : thps2) += st::level_gap_total(level);
            }
            CHECK(st::game_gaps({}, 0, 1).total == thps1 && st::game_gaps({}, 0, 2).total == thps2 && thps1 > 0 && thps2 > 0);
            // a level's alone, and the levels by game
            CHECK(st::skater_level_gaps(gaps, 0, foundry).found == 2 && st::skater_level_gaps(gaps, 0, foundry).total == 2 && st::skater_level_gaps(gaps, 1, la).found == 1 &&
                  st::skater_level_gaps(gaps, 0, 8).found == 1 && st::skater_level_gaps(gaps, 3, 8).found == 0 && st::skater_level_gaps(gaps, 0, 13).total == 0);
            CHECK(st::game_of_level(0) == 2 && st::game_of_level(9) == 2 && st::game_of_level(14) == 1 && st::game_of_level(foundry) == 3 && st::game_of_level(39) == 4);
        }
        CHECK(done.gaps == 2 && done.gaps_total == 2 && st::level_gaps({v}, foundry).front().name == "Foundry One");
        // the NEW GAP! message's rule: an imported level counts its own list's names only (marks and case aside); THPS2's and THPS1's count any
        CHECK(st::gap_counts(foundry, "[FOUNDRY ONE]") && st::gap_counts(foundry, "foundry one") && st::gap_counts(foundry, "[" + long_name.substr(0, 35) + "]"));
        CHECK(!st::gap_counts(foundry, "[LA ONE]") && !st::gap_counts(foundry, "[NOT LISTED]") && st::gap_counts(0, "[NOT LISTED]") && st::gap_counts(14, "[NOT LISTED]"));
        st::set_imported_gap_names(ar::kThps3Set, {});
        CHECK(st::level_gap_total(foundry) == 0 && st::level_gaps({v}, foundry).empty());
        // THPS4's: not its goals' own gaps (ids below 1000), nor its spine transfers
        st::set_imported_gap_names(ar::kThps4Set, {{0x80, 0xfffe, 0, "AIR GAPS"}, {0x37, 1001, 100, "KICKERS"}, {0x33, 101, 1, "A GOAL'S"}, {0x1017, 1002, 200, "SPINE"}});
        CHECK(st::level_gap_total(ar::kThps4First) == 1);
        st::set_imported_gap_names(ar::kThps4Set, {});
    }
    // THPS3's goals from the import's goals.bin: its goal levels count as THPS2's, by number; its contests keep their medal alone; nothing without them
    {
        namespace ls = opentony::runtime::level_set;
        std::vector<ls::GoalLevel> levels;
        for (const char* world : {"aafoun_T", "aaLA_T", "aaRio_T", "aaburb_T", "aaair_T", "aaskil_T", "aacana_T", "aajap_T"}) {
            ls::GoalLevel l;
            l.world = world;
            l.contest = l.world == "aaRio_T" || l.world == "aaskil_T" || l.world == "aajap_T" ? 1 : 0;
            for (int g = 0; g < 10; ++g) {
                l.goals[g].type = g == 6 ? 5 : g == 9 ? 7 : 0;
                l.goals[g].text = g == 6 ? "Cannonball the Test" : "Test " + std::to_string(g);
            }
            levels.push_back(l);
        }
        st::Visit v = make(78, "2026-12-23 10:30:00", "career", 23, 0, 60000), w = make(79, "2026-12-23 10:40:00", "career", 23, 1, 60000);
        v.records = {{"goal", 5000, "0. High"}, {"goal", 9000, "6. Other words"}};
        w.records = {{"goal", 4000, "0. High"}};
        st::SavedCareer files;
        files.masks[0][23] = 0x041, files.masks[1][23] = 0x001;
        const auto none = [&] {
            return st::level_goals(23) == nullptr && st::level_goal_count(23) == 0 && st::goal_checklist({v}, 23, files).empty() && st::level_completion({v}, {}, 23, files).total() == 0 &&
                   st::skater_career({v}, 0, {}, files).total == 95 && st::skater_career({v}, 0, {}, files).got == 0 && st::goals_got({v}, files) == 0;
        };
        CHECK(none());
        st::set_imported_goals(levels);
        for (int level = 23; level < 32; ++level) {
            const bool goals = level == 23 || level == 24 || level == 26 || level == 27 || level == 29;
            CHECK(st::level_goal_count(level) == (goals ? 10 : 0) && st::level_completion({}, {}, level).goals_total == (goals ? 10 : 0));
        }
        const auto rows = st::goal_checklist({v, w}, 23, files);
        CHECK(rows.size() == 10 && rows[0].got && rows[0].words == "Test 0" && rows[0].time.best == 4000 && rows[0].time.skater_ids.size() == 2 && rows[6].got && !rows[1].got &&
              rows[6].words == ls::imported_goal_text(levels[0].goals[6]) && rows[6].words.find("Cannonball") == std::string::npos);
        CHECK(st::level_completion({v, w}, {}, 23, files).goals == 2 && st::goals_got({v, w}, files) == 3 && st::goals_got({v, w}, {}) == 0 && st::level_goal_count(32) == 0 && st::level_goal_count(14) == 6);
        const st::Career tony = st::skater_career({v, w}, 0, {}, files);
        CHECK(tony.total == 145 && tony.got == 2 && tony.rows.size() == 25 && tony.rows[17].level == 23 && tony.rows[17].got == 2 && tony.rows[17].missing.size() == 8);
        CHECK(st::skater_career({v, w}, 0, {}, {}, false).total == 92);   // the disc's levels taken away
        levels[0].goals[3].type = -1;   // a level without its ten goals has none
        st::set_imported_goals(levels);
        CHECK(st::level_goal_count(23) == 0 && st::level_goal_count(24) == 10);
        st::set_imported_goals({});
        CHECK(none());
    }
    // a skater's points: the `points` counter of the visits with no cheat mark, in short past a million
    {
        st::Visit a = make(90, "d", "free", 0, 0, 1000), b = make(91, "d", "free", 1, 0, 1000), c = make(92, "d", "free", 1, 0, 1000, true);
        a.counters["points"] = 1500000;
        b.counters["points"] = 250;
        c.counters["points"] = 999999;   // a cheat's
        CHECK(st::total_points({a, b, c}) == 1500250 && st::total_points({}) == 0);
        CHECK(st::has_points({a}) && !st::has_points({make(93, "d", "free", 0, 0, 1000)}));
        CHECK(st::points_text(0) == "0" && st::points_text(999999) == "999,999" && st::points_text(1000000) == "1.00m" && st::points_text(1999999) == "1.99m" &&
              st::points_text(12345678) == "12.34m" && st::points_text(1205000000) == "1.20b" && st::points_text(25000000000LL) == "25.00b" &&
              st::counter_text("cash", 2130000) == "$2.13m" && st::counter_text("points", 2134567) == "2.13m");
    }
    // a gap's name in title case: small words small inside a name, acronyms kept, a capital after a hyphen and an opening apostrophe, none after a digit
    CHECK(st::gap_case("[TC'S ROOF GAP]") == "TC's Roof Gap" && st::gap_case("[Table Transfer]") == "Table Transfer" &&
          st::gap_case("[VB! HUGE TRANSFER!!!]") == "VB! Huge Transfer!!!" && st::gap_case("[BUUURP!  NOW GO SKATE.]") == "Buuurp! Now Go Skate." &&
          st::gap_case("[TELEPHONE CO. GAP]") == "Telephone Co. Gap" && st::gap_case("[SURFIN U.S.A.]") == "Surfin U.S.A." &&
          st::gap_case("[GUTTER 2 SAN DIEGUITO ROOF]") == "Gutter 2 San Dieguito Roof" && st::gap_case("['ROUND THE HORN!!!]") == "'Round the Horn!!!" &&
          st::gap_case("[JOEY'S SCULPTURE]") == "Joey's Sculpture" && st::gap_case("[HP TO BOWL]") == "HP to Bowl" && st::gap_case("[]").empty());
    CHECK(st::gap_case("[SKATIN ON THE DOCK OF THE BAY]") == "Skatin on the Dock of the Bay" && st::gap_case("[GRAB A SNACK AND SIT DOWN.]") == "Grab a Snack and Sit Down." &&
          st::gap_case("[THE OTHER HALF PIPE LIP]") == "The Other Half Pipe Lip" && st::gap_case("[RAIL-GUIDED MISSILE]") == "Rail-Guided Missile" &&
          st::gap_case("[RACK 'EM UP]") == "Rack 'Em Up" && st::gap_case("[70FT]") == "70ft" && st::gap_case("[MR. SMALL LIPS]") == "Mr. Small Lips" &&
          st::gap_case("[BS GRIND]") == "BS Grind" && st::gap_case("[MB EMERSON GRIND]") == "MB Emerson Grind" && st::gap_case("[ROLL IN CHANNEL GAP]") == "Roll In Channel Gap" &&
          st::gap_case("[DROPPING IN ON TONY]") == "Dropping In on Tony" && st::gap_case("[AND AWAY!!!]") == "And Away!!!");
    // where you skate and bail (S13): the lines, checkpoints, the heat map and the hotspot
    {
        st::Visit v = make(80, "2026-12-02 10:00:00", "free", 0, 0, 60000);
        v.cell_size = 582;
        v.cells = {{0, 0, 1500}, {-1, 3, 200}};
        v.bail_spots = {{100, 200, 'r'}, {-700, 1800, 'a'}};
        const std::string text = st::header_text() + st::format_visit(v);
        CHECK(text.find("cells\t80\t582\t0,0,1500\t-1,3,200\n") != std::string::npos && text.find("bails\t80\t100,200,r\t-700,1800,a\n") != std::string::npos);
        st::File f = st::parse_text(text);
        CHECK(f.bad_lines == 0 && f.visits[0].cell_size == 582 && f.visits[0].cells.size() == 2 && f.visits[0].cells[1].cz == 3 && f.visits[0].bail_spots.size() == 2 &&
              f.visits[0].bail_spots[1].doing == 'a');
        // a later checkpoint without places keeps them; a later places line replaces them; a column that cannot be read is left out
        st::Visit later = v;
        later.millis = 90000;
        later.cells.clear();
        later.bail_spots.clear();
        f = st::parse_text(text + st::format_visit(later));
        CHECK(f.visits.size() == 1 && f.visits[0].millis == 90000 && f.visits[0].cells.size() == 2 && f.visits[0].bail_spots.size() == 2);
        f = st::parse_text(text + st::format_visit(later) + "cells\t80\t582\t5,5,100\tjunk\t1,2\nbails\t80\t1,2,g\n");
        CHECK(f.visits[0].cells.size() == 1 && f.visits[0].cells[0].cx == 5 && f.visits[0].bail_spots.size() == 1 && f.bad_lines == 0);
        CHECK(st::parse_text(st::header_text() + "cells\t99\t582\t1,1,1\n").bad_lines == 1 && st::parse_text(text + "cells\t80\t0\t1,1,1\n").bad_lines == 1);
        // the heat map sums the cells of the level's visits; the hotspot needs three bails in a cell
        st::Visit w = v;
        w.id = 81;
        w.cells = {{0, 0, 500}};
        w.bail_spots = {{10, 20, 'r'}, {300, 300, 'g'}, {-700, 1800, 'a'}};
        const st::Heat heat = st::heat_map({v, w});
        CHECK(heat.cell_size == 582 && heat.cells.size() == 2 && heat.cells.at({0, 0}) == 2000 && heat.max_millis == 2000 && heat.bails.size() == 5 && heat.min_cx == -2 &&
              heat.max_cz == 3 && heat.min_cz == 0);
        const st::Hotspot hot = st::bail_hotspot(heat);
        CHECK(hot.any && hot.cx == 0 && hot.cz == 0 && hot.bails == 3 && hot.doing == 'r' && !st::bail_hotspot(st::heat_map({v})).any && !st::heat_map({}).any());
        // the hotspot is a patch of three by three cells: bails in neighbouring cells count together, the busiest patch wins
        st::Visit p = v;
        p.id = 82;
        p.bail_spots = {{10, 10, 'a'}, {600, 10, 'a'}, {10, 600, 'g'}, {5000, 5000, 'r'}, {5010, 5010, 'r'}};
        const st::Hotspot patch = st::bail_hotspot(st::heat_map({p}));
        CHECK(patch.any && patch.bails == 3 && patch.doing == 'a' && (patch.cx == 0 || patch.cx == 1) && (patch.cz == 0 || patch.cz == 1));
        p.bail_spots = {{10, 10, 'a'}, {1800, 10, 'a'}, {10, 1800, 'g'}};   // three cells apart: no patch holds three
        CHECK(!st::bail_hotspot(st::heat_map({p})).any);
        CHECK(st::cell_of(581, 582) == 0 && st::cell_of(582, 582) == 1 && st::cell_of(-1, 582) == -1 && st::cell_of(-582, 582) == -1 && st::cell_of(-583, 582) == -2);
    }

    // the variable: always the file (not a setting), no file given leaves it empty
    const auto value = [](const std::vector<std::pair<std::string, std::string>>& env, const char* name) {
        for (const auto& [key, text] : env) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    CHECK(value(launch_environment(default_settings(), "", 0, "", "", "", "", "", "C:\\Games\\THPS2\\Saves\\stats.tsv"), "OT_STATS_FILE") == "C:\\Games\\THPS2\\Saves\\stats.tsv");
    CHECK(value(launch_environment(default_settings(), ""), "OT_STATS_FILE").empty());
    IniFile ini;
    write_settings(ini, default_settings());
    CHECK(ini.get_string("Game", "Stats", "absent") == "absent");   // no key: recording is not a setting
    CHECK(opentony::layout::Layout{"C:/THPS2"}.stats() == fs::path("C:/THPS2") / "Saves" / "stats.tsv");
    CHECK(value(launch_environment(default_settings(), "", 0, "", "", "", "", "", "", "", false, "C:\\Games\\THPS2\\Saves\\trophies.tsv"), "OT_TROPHIES") == "C:\\Games\\THPS2\\Saves\\trophies.tsv");
    CHECK(value(launch_environment(default_settings(), ""), "OT_TROPHIES").empty());
    CHECK(opentony::layout::Layout{"C:/THPS2"}.trophies() == fs::path("C:/THPS2") / "Saves" / opentony::trophies::kLogName);
}

// The score file (src/launcher/scores.hpp, high scores plan H3): format, append, read, the board's views and OT_SCORES_FILE
void test_scores(const fs::path& scratch) {
    namespace sc = opentony::scores;
    // the file's names are the launcher's lists, and table 13 is the park editor's
    CHECK(sc::kLevelNames.size() == kLevelNames.size() + 1 && std::string(sc::kLevelNames[13]) == "Custom park");
    for (std::size_t k = 0; k < kLevelNames.size(); ++k) {
        CHECK(std::string(sc::kLevelNames[k]) == kLevelNames[k]);
    }
    CHECK(sc::kSkaterNames.size() == kSkaterNames.size());
    for (std::size_t k = 0; k < kSkaterNames.size(); ++k) {
        CHECK(std::string(sc::kSkaterNames[k]) == kSkaterNames[k]);
    }

    // a line, and back
    sc::Record r = sc::make_record(sc::Mode::Single, 9, 0, "A C", 48210, 0);
    r.date = "2026-11-15 21:04:33";
    CHECK(r.level_name == "Skatepark Heaven" && r.skater_name == "Tony Hawk");
    CHECK(sc::format_line(r) == "2026-11-15 21:04:33\tsingle\t9\tSkatepark Heaven\t0\tTony Hawk\tA C\t48210");
    const auto back = sc::parse_line(sc::format_line(r));
    CHECK(back && back->date == r.date && back->mode == sc::Mode::Single && back->level == 9 && back->skater == 0 && back->initials == "A C" && back->score == 48210);
    CHECK(sc::parse_line(sc::format_line(r) + "\r"));   // a line end an editor made
    sc::Record tabbed = r;
    tabbed.skater_name = "Tab\tName";
    CHECK(sc::format_line(tabbed).find("Tab Name") != std::string::npos);   // a field never holds a separator
    CHECK(sc::make_record(sc::Mode::Career, 13, 99, "AFC", 1, 0).level_name == "Custom park" &&
          sc::make_record(sc::Mode::Career, 13, 99, "AFC", 1, 0).skater_name == "Unknown skater");
    const sc::Record now = sc::make_record(sc::Mode::Career, 0, 1, "AFC", 1, std::time(nullptr));
    CHECK(now.date.size() == 19 && now.date[4] == '-' && now.date[10] == ' ' && now.date[13] == ':');
    // bad lines: no such mode, level out of range, not a number, too few columns
    CHECK(!sc::parse_line("2026-11-15 21:04:33\tfree\t12\tWarehouse\t0\tTony Hawk\tAFC\t1"));
    CHECK(!sc::parse_line("2026-11-15 21:04:33\tsingle\t14\tWarehouse\t0\tTony Hawk\tAFC\t1"));
    CHECK(!sc::parse_line("2026-11-15 21:04:33\tsingle\t12\tWarehouse\t0\tTony Hawk\tAFC\t12a"));
    CHECK(!sc::parse_line("2026-11-15 21:04:33\tsingle\t12"));
    CHECK(!sc::parse_line(""));

    // a new file: the header lines, then one line a run; appending keeps every earlier line
    const fs::path file = scratch / "Saves" / sc::kFileName;
    fs::create_directories(file.parent_path());
    CHECK(sc::load(file).missing);
    const auto run = [](sc::Mode mode, int level, const char* initials, std::int64_t score, const char* date) {
        sc::Record x = sc::make_record(mode, level, 3, initials, score, 0);
        x.date = date;
        return x;
    };
    CHECK(sc::append(file, run(sc::Mode::Single, 9, "AFC", 1000, "2026-11-15 10:00:00")));
    CHECK(sc::append(file, run(sc::Mode::Career, 9, "AFC", 3000, "2026-11-15 10:05:00")));
    {
        std::ifstream in(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(text.rfind(sc::header_text(), 0) == 0);
        CHECK(text.find("# THPSource2 scores v2\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\tset\trules\tstats\n") == 0);
        CHECK(std::count(text.begin(), text.end(), '\n') == 4);
    }
    // a bad line in the middle (the player's edit, with no line end) is skipped and counted, the next append starts a line of its own
    { std::ofstream(file, std::ios::binary | std::ios::app) << "not a run"; }
    CHECK(sc::append(file, run(sc::Mode::Single, 9, "BOB", 3000, "2026-11-15 10:10:00")));
    CHECK(sc::append(file, run(sc::Mode::Single, 1, "AFC", 500, "2026-11-15 10:15:00")));
    CHECK(sc::append(file, run(sc::Mode::Single, 9, "AFC", 2000, "2026-11-15 10:20:00")));
    sc::File loaded = sc::load(file);
    CHECK(!loaded.missing && loaded.bad_lines == 1 && loaded.records.size() == 5);
    CHECK(loaded.records.size() == 5 && loaded.records[2].initials == "BOB" && loaded.records[2].order == 2);

    // the views: best of a level (ties: the earlier run first), by mode, best per level, recent
    const auto top = sc::best(loaded.records, 9, std::nullopt, 10);
    CHECK(top.size() == 4 && top[0].score == 3000 && top[0].mode == sc::Mode::Career && top[1].initials == "BOB" && top[2].score == 2000 && top[3].score == 1000);
    CHECK(sc::best(loaded.records, 9, std::nullopt, 2).size() == 2);
    const auto single = sc::best(loaded.records, 9, sc::Mode::Single, 10);
    CHECK(single.size() == 3 && single[0].initials == "BOB");
    CHECK(sc::best(loaded.records, 9, sc::Mode::Career, 10).size() == 1);
    CHECK(sc::best(loaded.records, 5, std::nullopt, 10).empty());
    const auto per_level = sc::best_per_level(loaded.records, std::nullopt);
    CHECK(per_level.size() == 2 && per_level[0].level == 1 && per_level[1].level == 9 && per_level[1].score == 3000);
    const auto latest = sc::recent(loaded.records, std::nullopt, 3);
    CHECK(latest.size() == 3 && latest[0].date == "2026-11-15 10:20:00" && latest[2].initials == "BOB");
    CHECK(sc::recent(loaded.records, sc::Mode::Career, 20).size() == 1);
    // the new high scores: the session's runs that are now the best of their level (the five runs above: level 9 best is run 1, level 1's run 3)
    CHECK(sc::new_bests(loaded.records, 5).empty());   // a session that added nothing
    CHECK(sc::new_bests(loaded.records, 4).empty());   // 2000 on level 9 is not the best
    {
        const auto fresh = sc::new_bests(loaded.records, 3);   // runs 3 (level 1, its only run) and 4 (level 9, not its best): one new high score
        CHECK(fresh.size() == 1 && fresh[0].level == 1 && fresh[0].score == 500);
        const auto both = sc::new_bests(loaded.records, 0);
        CHECK(both.size() == 2 && both[0].level == 1 && both[1].level == 9 && both[1].score == 3000);
        std::vector<sc::Record> tied = loaded.records;
        sc::Record tie = run(sc::Mode::Single, 9, "ZED", 3000, "2026-11-15 10:30:00");
        tie.order = tied.size();
        tied.push_back(tie);
        CHECK(sc::new_bests(tied, 5).empty());   // a tie goes to the earlier run
    }

    // every run of the session that just ended, record or not, and where each stands on its level (the "Run recorded" callout and the page's This session list)
    {
        const auto session = sc::session_runs(loaded.records, 3);
        CHECK(session.size() == 2 && session[0].level == 1 && session[1].level == 9 && session[1].score == 2000);
        CHECK(sc::session_runs(loaded.records, 5).empty());
        const sc::Placing only = sc::placing(loaded.records, session[0]);   // level 1's only run
        CHECK(sc::placing_text(only, 20) == "#1 of 1");
        CHECK(sc::placing_text(sc::Placing{3, 57}, 20) == "#3 of 20" && sc::placing_text(sc::Placing{21, 57}, 20) == "Not in top 20");
        CHECK(only.rank == 1 && only.of == 1);
        const sc::Placing third = sc::placing(loaded.records, session[1]);   // 3000, 3000, then 2000, then 1000
        CHECK(third.rank == 3 && third.of == 4);
        CHECK(sc::board_of(session[1]) == sc::Board::Scores);
    }

    // an empty file gets the header lines too; columns the reader does not know are passed by, and a reordered column line is read by name
    const fs::path empty = scratch / "empty.tsv";
    { std::ofstream touch(empty, std::ios::binary); }
    CHECK(sc::load(empty).records.empty() && !sc::load(empty).missing && sc::load(empty).bad_lines == 0);
    CHECK(sc::append(empty, run(sc::Mode::Career, 0, "AFC", 7, "2026-11-15 11:00:00")));
    CHECK(sc::load(empty).records.size() == 1);
    const sc::File later = sc::parse_text(
        "# THPSource2 scores v2\r\nscore\tcombo\tmode\tlevel\tinitials\tdate\r\n120\t9\tcareer\t3\tZZ \t2027-01-01 00:00:00\r\n\r\n# a remark\r\n77\t1\tsingle\t13\tQQQ\t\r\n");
    CHECK(later.bad_lines == 0 && later.records.size() == 2);
    CHECK(later.records.size() == 2 && later.records[0].score == 120 && later.records[0].level == 3 && later.records[0].initials == "ZZ " &&
          later.records[0].level_name == "NY City" && later.records[0].skater == -1 && later.records[1].level_name == "Custom park");
    // v1's order without a column line, and extra columns at the end
    const sc::File bare = sc::parse_text("2026-11-15 21:04:33\tsingle\t12\tWarehouse\t0\tTony Hawk\tAFC\t48210\textra\n");
    CHECK(bare.records.size() == 1 && bare.records[0].score == 48210);
    CHECK(bare.records[0].level == sc::thps1_level(0));   // THPS2's Warehouse (12) is THPS1's Warehouse, in every mode (career too, 2026-12-13)
    CHECK(sc::parse_line("2026-11-15 21:04:33\tcareer\t12\tWarehouse\t0\tTony Hawk\tAFC\t1")->level == sc::thps1_level(0));
    CHECK(sc::parse_line("2026-11-15 21:04:33\tcareer\t11\tVans Skatepark\t0\tTony Hawk\tAFC\t1")->level_name == "Skatepark Chicago");
    {   // a run the game ends on row 10..12 is written as THPS1's level
        sc::Record jam = sc::make_record(sc::Mode::Career, 10, 0, "AFC", 1, 0);
        CHECK(jam.level == sc::thps1_level(5) && jam.level_name == "Downhill Jam" && sc::format_line(jam).ends_with("\tthps1"));
        CHECK(!sc::thps2_copy(9) && sc::thps2_copy(10) && sc::thps2_copy(12) && !sc::thps2_copy(13) && sc::as_thps1(3) == 3);
    }
    CHECK(sc::parse_line("2026-11-15 21:04:33\tcombo\t10\tDownhill Jam\t0\tTony Hawk\tAFC\t1\t\t\t\t3")->level == sc::thps1_level(5));

    // THPS1's levels (plans thps1.md T3): the set column, the row in the file, 14 + the row in memory
    {
        CHECK(sc::kBoardLevelCount == 40 && sc::is_thps1(14) && !sc::is_thps1(13) && std::string(sc::level_name(17)) == "Skatepark Chicago" &&
              sc::level_label(22) == "Roswell (THPS1)" && sc::level_label(3) == "NY City (THPS2)" &&
              sc::level_label(13) == "Custom park" && sc::level_label(200) == "Unknown level");
        sc::Record t = sc::make_record(sc::Mode::Single, sc::thps1_level(3), 0, "AFC", 4500, 0);
        t.date = "d";
        CHECK(t.level_name == "Skatepark Chicago");
        CHECK(sc::format_line(t) == "d\tsingle\t3\tSkatepark Chicago\t0\tTony Hawk\tAFC\t4500\t\t\t\t\t\tthps1");
        const auto tb = sc::parse_line(sc::format_line(t));
        CHECK(tb && tb->level == 17 && tb->level_name == "Skatepark Chicago");
        sc::Record ts = sc::make_record(sc::Mode::SpeedRunCash, sc::thps1_level(7), 0, "AFC", 1, 0);
        ts.date = "d";
        ts.time_ms = 5000;
        ts.splits = {{0, 1000}, {4, 5000}};
        CHECK(sc::format_line(ts) == "d\tspeedrun_cash\t7\tStreets\t0\tTony Hawk\tAFC\t1\t5000\t\t\t\t0:1000;4:5000\tthps1");
        const auto tsb = sc::parse_line(sc::format_line(ts));
        CHECK(tsb && tsb->level == 21 && tsb->splits.size() == 2);
        CHECK(!sc::parse_line("d\tsingle\t9\tX\t0\tTony Hawk\tAFC\t1\t\t\t\t\t\tthps1"));   // THPS1 has nine levels
        {   // THPS3's and THPS4's imported levels (plans THPS3+4.md L5b): ids 23 + row and 32 + row, the set column "thps3" / "thps4"
            sc::Record f = sc::make_record(sc::Mode::Combo, sc::set_level(2, 0), 0, "AFC", 1200, 0);
            f.date = "d";
            CHECK(f.level == 23 && f.level_name == "Foundry" && sc::level_label(23) == "Foundry (THPS3)" && sc::level_label(39) == "Little Big World (THPS4)");
            CHECK(sc::format_line(f).ends_with("\tthps3") && sc::format_line(f).starts_with("d\tcombo\t0\tFoundry\t"));
            const auto fb = sc::parse_line(sc::format_line(f));
            CHECK(fb && fb->level == 23 && fb->level_name == "Foundry");
            sc::Record c = sc::make_record(sc::Mode::Single, sc::set_level(3, 7), 0, "AFC", 1200, 0);
            const auto cb = sc::parse_line(sc::format_line(c));
            CHECK(c.level == 39 && cb && cb->level == 39 && sc::format_line(c).ends_with("\tthps4"));
            CHECK(!sc::parse_line("d\tsingle\t8\tX\t0\tTony Hawk\tAFC\t1\t\t\t\t\t\tthps4"));   // THPS4 has eight levels
            CHECK(sc::set_level(1, 3) == 17 && sc::set_level(0, 3) == 3 && sc::set_level(2, 9) == 9 && sc::set_level(3, 13) == 13);
        }
        {   // Arcade's pre-made parks (plans THPS3+4.md L9): id 64 + index, the set column "park", the level column the index; never THPS2's
            sc::Record pk = sc::make_record(sc::Mode::Single, sc::kParkFirst + 9, 0, "AFC", 5000, 0);
            pk.date = "d";
            CHECK(sc::is_park(pk.level) && !sc::is_park(sc::kCustomParkLevel) && pk.level_name == "Pre-made park");
            CHECK(sc::format_line(pk).ends_with("\tpark") && sc::format_line(pk).starts_with("d\tsingle\t9\t"));
            const auto pb = sc::parse_line(sc::format_line(pk));
            CHECK(pb && pb->level == sc::kParkFirst + 9 && sc::level_set_of(pb->level) == 0);
            CHECK(!sc::parse_line("d\tsingle\t50\tX\t0\tTony Hawk\tAFC\t1\t\t\t\t\t\tpark"));   // fifty parks
        }
        // an old file (no set column) gets the column line again before its first THPS1 run
        const fs::path v1 = scratch / "v1.tsv";
        { std::ofstream(v1, std::ios::binary) << "# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\n"; }
        CHECK(sc::append(v1, t) && sc::append(v1, t));
        const sc::File f1 = sc::load(v1);
        CHECK(f1.records.size() == 2 && f1.records[0].level == 17 && f1.records[1].level == 17 && f1.bad_lines == 0);
        CHECK(sc::best_per_level(f1.records, sc::Board::Scores).size() == 1);
    }
    CHECK(sc::thousands(48210) == "48,210" && sc::thousands(999) == "999" && sc::thousands(1234567) == "1,234,567" && sc::thousands(0) == "0");
    {   // the Leaderboard's When column
        std::tm now{};
        now.tm_year = 2026 - 1900;
        now.tm_mon = 11;
        now.tm_mday = 20;
        now.tm_hour = 14;
        CHECK(sc::short_date("2026-12-20 13:10:40", now) == "Today 13:10");
        CHECK(sc::short_date("2026-12-19 21:04:33", now) == "Yesterday 21:04");
        CHECK(sc::short_date("2026-12-15 08:00:00", now) == "Dec 15");
        CHECK(sc::short_date("2025-11-03 10:00:00", now) == "2025-11-03");
        CHECK(sc::short_date("garbage", now) == "garbage" && sc::short_date("2026-13-01 00:00:00", now) == "2026-13-01 00:00:00");
        std::tm first = now;   // the 1st's yesterday is the month before's last day
        first.tm_mon = 0;
        first.tm_mday = 1;
        CHECK(sc::short_date("2025-12-31 23:59:00", first) == "Yesterday 23:59");
    }

    // the speed runs and the competitions: their lines, an old file's column line given the new columns once, and their boards
    {
        sc::Record speed = sc::make_record(sc::Mode::SpeedRun, 0, 0, "AFC", 912400, 0);
        speed.date = "2026-11-20 18:02:10";
        speed.time_ms = 245320;
        CHECK(sc::format_line(speed) == "2026-11-20 18:02:10\tspeedrun\t0\tThe Hangar\t0\tTony Hawk\tAFC\t912400\t245320\t\t");
        const auto speed_back = sc::parse_line(sc::format_line(speed));
        CHECK(speed_back && speed_back->mode == sc::Mode::SpeedRun && speed_back->time_ms == 245320 && speed_back->judged == -1);
        CHECK(!sc::parse_line("2026-11-20 18:02:10\tspeedrun\t0\tHangar\t0\tTony Hawk\tAFC\t912400"));   // a speed run without its time
        sc::Record comp = sc::make_record(sc::Mode::Competition, 3, 0, "AFC", 151230, 0);
        comp.judged = 1786;
        comp.medal = "gold";
        const auto comp_back = sc::parse_line(sc::format_line(comp));
        CHECK(comp_back && comp_back->mode == sc::Mode::Competition && comp_back->judged == 1786 && comp_back->medal == "gold" && comp_back->score == 151230);
        CHECK(sc::run_time(245320) == "4:05.32" && sc::run_time(59999) == "0:59.99" && sc::run_time(3600000) == "60:00.00" && sc::judged_text(1786) == "178.6");

        const fs::path old = scratch / "old.tsv";
        { std::ofstream(old, std::ios::binary) << "# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\n"
                                                  "2026-11-15 21:04:33\tsingle\t0\tHangar\t0\tTony Hawk\tAFC\t48210\n"; }
        CHECK(sc::append(old, run(sc::Mode::Career, 0, "AFC", 9000, "2026-11-20 10:00:00")));   // a score run: no new column line
        speed.time_ms = 300000;
        CHECK(sc::append(old, speed));
        speed.time_ms = 200000;
        CHECK(sc::append(old, speed));
        sc::Record cash = speed;
        cash.mode = sc::Mode::SpeedRunCash;
        cash.time_ms = 400000;
        CHECK(sc::append(old, cash));
        CHECK(sc::append(old, comp));
        comp.judged = 1500;
        comp.score = 999999;
        comp.medal = "none";
        CHECK(sc::append(old, comp));
        std::ifstream in(old, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::size_t lines = 0;
        for (std::size_t at = text.find("date\tmode"); at != std::string::npos; at = text.find("date\tmode", at + 1)) {
            ++lines;
        }
        CHECK(lines == 2);   // the old column line, and the new one once
        const sc::File both = sc::load(old);
        CHECK(both.bad_lines == 0 && both.records.size() == 7);
        const auto fastest = sc::best(both.records, 0, sc::Board::SpeedRuns, 10);
        CHECK(fastest.size() == 2 && fastest[0].time_ms == 200000 && fastest[1].time_ms == 300000);
        CHECK(sc::best(both.records, 0, sc::Board::SpeedRunsCash, 10).size() == 1);
        const auto judged = sc::best(both.records, 3, sc::Board::Competitions, 10);
        CHECK(judged.size() == 2 && judged[0].judged == 1786 && judged[1].judged == 1500);   // by the total, not the trick score
        // the score board: the career and single runs only, never a speed run or a competition's heat
        const auto scored = sc::best(both.records, 0, std::nullopt, 10);
        CHECK(scored.size() == 2 && scored[0].score == 48210);
        CHECK(sc::best(both.records, 3, sc::Board::Scores, 10).empty());
        CHECK(sc::recent(both.records, std::nullopt, 20).size() == 2 && sc::recent(both.records, sc::Board::SpeedRuns, 20).size() == 2);
    }

    // the moves (plans PSXAssets.md A7): a run with other moves than THPS2's has the rules column and boards of its own; every line before the column is THPS2's
    {
        sc::Record r = sc::make_record(sc::Mode::Single, 0, 0, "AFC", 500, 0);
        CHECK(r.rules.empty() && sc::format_line(r).find("\t\t") == std::string::npos);
        r.date = "2026-12-22 10:00:00";
        r.rules = "thps4";
        CHECK(sc::format_line(r) == "2026-12-22 10:00:00\tsingle\t0\tThe Hangar\t0\tTony Hawk\tAFC\t500\t\t\t\t\t\t\tthps4");
        CHECK(sc::parse_line(sc::format_line(r))->rules == "thps4");
        r.level = sc::thps1_level(0);
        CHECK(sc::format_line(r).ends_with("\t\t\t\t\t\tthps1\tthps4") && sc::parse_line(sc::format_line(r))->level == sc::thps1_level(0));
        // an older build's columns: it reads the line, without the column it does not know
        sc::Columns before;
        before.at[sc::kRulesColumn] = -1;
        CHECK(sc::parse_line(sc::format_line(r), before) && sc::parse_line(sc::format_line(r), before)->rules.empty());
        // onto an older file: its lines kept, the column line given once
        const fs::path old = scratch / "Saves" / "moves.tsv";
        {
            std::ofstream out(old, std::ios::binary);
            out << "# THPSource2 scores v2\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\tset\n"
                << "2026-12-01 10:00:00\tsingle\t0\tThe Hangar\t0\tTony Hawk\tAFC\t400\n";
        }
        r.level = 0;
        CHECK(sc::append(old, r) && sc::append(old, r));
        const sc::File both = sc::load(old);
        CHECK(both.bad_lines == 0 && both.records.size() == 3 && both.records[0].rules.empty() && both.records[2].rules == "thps4");
        std::ifstream in(old, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(text.find("\tset\trules\tstats\n") != std::string::npos && text.find("\tset\trules\tstats\n") == text.rfind("\tset\trules\tstats\n"));
        CHECK((sc::rules_of(both.records) == std::vector<std::string>{"", "thps4"}) && sc::with_rules(both.records, "").size() == 1);
        CHECK((sc::moves_offered(both.records) == std::vector<std::string>{"thps1", "", "thps3", "thps4"}) && sc::moves_offered({}) == sc::moves_offered(both.records));
        // both games' bests are new bests, and a placing counts only its own moves
        CHECK(sc::new_bests(both.records, 0).size() == 2 && sc::placing(both.records, both.records[0]).rank == 1 && sc::placing(both.records, both.records[2]).rank == 2 &&
              sc::placing(both.records, both.records[2]).of == 2);
        // the setting: one for Arcade and the Split Screen, never Classic Mode
        const auto moves_env = [](Settings s) {
            std::string found = "unset";
            for (const auto& [name, value] : launch_environment(s, "")) {
                found = name == "OT_MOVES" ? value : found;
            }
            return found;
        };
        Settings s;
        s.moves = "thps3";
        CHECK(moves_env(s).empty());
        s.arcade_start = true;
        CHECK(moves_env(s) == "thps3");
        s.arcade_start = false;
        s.split_start = true;
        CHECK(moves_env(s) == "thps3");
        s.moves = "thps2";
        CHECK(moves_env(s).empty());
        CHECK(read_settings(IniFile::parse("[Game]\nMoves=junk\n")).moves == "thps2");
    }

    // the combos: a visit's biggest (any mode), by points, the trick count shown; an old file's column line given the tricks column once
    {
        sc::Record combo = sc::make_record(sc::Mode::Combo, 12, 0, "AFC", 24560, 0);
        combo.date = "2026-12-01 20:11:05";
        combo.tricks = 7;
        CHECK(sc::format_line(combo) == "2026-12-01 20:11:05\tcombo\t0\tWarehouse\t0\tTony Hawk\tAFC\t24560\t\t\t\t7\t\tthps1");   // row 12: written as THPS1's Warehouse
        const auto combo_back = sc::parse_line(sc::format_line(combo));
        CHECK(combo_back && combo_back->mode == sc::Mode::Combo && combo_back->score == 24560 && combo_back->tricks == 7 && combo_back->time_ms == -1);
        const auto no_count = sc::parse_line("2026-12-01 20:11:05\tcombo\t12\tWarehouse\t0\tTony Hawk\tAFC\t900");   // shown as "-", still a combo
        CHECK(no_count && no_count->mode == sc::Mode::Combo && no_count->tricks == -1);
        CHECK(sc::board_of(combo) == sc::Board::Combos && !sc::on_score_board(combo));

        const fs::path old = scratch / "old_combo.tsv";
        { std::ofstream(old, std::ios::binary) << "# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\n"
                                                  "2026-11-15 21:04:33\tsingle\t12\tWarehouse\t0\tTony Hawk\tAFC\t48210\n"; }
        CHECK(sc::append(old, combo));
        combo.score = 31000;
        combo.tricks = 9;
        CHECK(sc::append(old, combo));
        combo.level = 0;
        combo.level_name = "Hangar";
        combo.score = 5000;
        combo.tricks = 3;
        CHECK(sc::append(old, combo));
        std::ifstream in(old, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::size_t lines = 0;
        for (std::size_t at = text.find("date\tmode"); at != std::string::npos; at = text.find("date\tmode", at + 1)) {
            ++lines;
        }
        CHECK(lines == 2);   // the old column line, and the new one once
        const sc::File file = sc::load(old);
        CHECK(file.bad_lines == 0 && file.records.size() == 4);
        const auto biggest = sc::best(file.records, sc::thps1_level(0), sc::Board::Combos, 10);
        CHECK(biggest.size() == 2 && biggest[0].score == 31000 && biggest[0].tricks == 9 && biggest[1].score == 24560 && biggest[1].tricks == 7);
        CHECK(sc::best(file.records, sc::thps1_level(0), sc::Board::Scores, 10).size() == 1);   // a combo is not a run's score (the old Arcade's Warehouse 12: THPS1's)
        const auto per_level = sc::best_per_level(file.records, sc::Board::Combos);
        CHECK(per_level.size() == 2 && per_level[0].level == 0 && per_level[1].score == 31000);
        // All on Combos: the top runs whatever the level, so Warehouse's two both come before Hangar's, and the count caps it
        const auto overall = sc::best_overall(file.records, sc::Board::Combos, 10);
        CHECK(overall.size() == 3 && overall[0].score == 31000 && overall[1].score == 24560 && overall[2].level == 0);
        CHECK(sc::best_overall(file.records, sc::Board::Combos, 2).size() == 2);
        // the new bests of the session from the second combo on: Warehouse's 31,000 and Hangar's first
        const auto fresh = sc::new_bests(file.records, 2);
        CHECK(fresh.size() == 2 && fresh[0].mode == sc::Mode::Combo && fresh[0].level == 0 && fresh[1].score == 31000);
        const sc::Placing second = sc::placing(file.records, file.records[1]);
        CHECK(second.rank == 2 && second.of == 2);
    }
    {   // Gap Attack's board (plans gapattack.md G3): the points, then the count, then the sooner last gap; its new bests; on no other board
        sc::Record a;
        a.mode = sc::Mode::GapAttack;
        a.level = 3;
        a.score = 9000;
        a.tricks = 14;
        a.time_ms = 90000;
        sc::Record b = a;
        b.time_ms = 61000;
        b.order = 1;
        sc::Record c = a;
        c.tricks = 13;
        c.time_ms = 1000;
        c.order = 2;
        sc::Record d = c;
        d.score = 8000;
        d.tricks = 20;
        d.order = 3;
        const std::vector<sc::Record> runs = {d, a, b, c};
        const auto top = sc::best(runs, 3, sc::Board::Gaps, 10);
        CHECK(top.size() == 4 && top[0].time_ms == 61000 && top[1].time_ms == 90000 && top[2].tricks == 13 && top[3].tricks == 20);
        const auto fresh = sc::new_bests(runs, 1);
        CHECK(fresh.size() == 1 && fresh[0].order == 1 && sc::new_bests(runs, 2).empty() && sc::best(runs, 3, sc::Board::Scores, 10).empty());
    }

    // the launcher passes the file's place on, and an empty one records nothing
    const auto value = [](const std::vector<std::pair<std::string, std::string>>& env, const char* name) {
        for (const auto& [key, text] : env) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    CHECK(value(launch_environment(default_settings(), "", 0, "", "C:\\Games\\THPS2\\Saves\\highscores.tsv"), "OT_SCORES_FILE") == "C:\\Games\\THPS2\\Saves\\highscores.tsv");
    CHECK(value(launch_environment(default_settings(), ""), "OT_SCORES_FILE").empty());
    // the game's tables from the file: always, whenever there is a file (no setting); an old file's ScoresInGame=0 is ignored
    CHECK(value(launch_environment(default_settings(), "", 0, "", "C:\\x\\highscores.tsv"), "OT_SCORES_IN_GAME") == "1");
    CHECK(value(launch_environment(default_settings(), ""), "OT_SCORES_IN_GAME").empty());
    IniFile old_ini;
    old_ini.set("Game", "ScoresInGame", "0");
    CHECK(value(launch_environment(read_settings(old_ini), "", 0, "", "C:\\x\\highscores.tsv"), "OT_SCORES_IN_GAME") == "1");

    // Upscaled textures (texture-upscaling T5): off by default; the folder only when ticked, a set exists and texture detail is on; round trip; presets
    Settings up = default_settings();
    CHECK(!up.upscaled_textures);
    CHECK(value(launch_environment(up, "", 0, "", "", "C:\\x\\Data\\Upscaled"), "OT_TEXTURE_PACK").empty());
    up.upscaled_textures = true;
    up.texture_filter = 1;
    up.anisotropy = 16;
    CHECK(value(launch_environment(up, "", 0, "", "", "C:\\x\\Data\\Upscaled"), "OT_TEXTURE_PACK") == "C:\\x\\Data\\Upscaled");
    CHECK(value(launch_environment(up, "", 0, "", "", ""), "OT_TEXTURE_PACK").empty());   // no set
    Settings no_detail = up;
    no_detail.anisotropy = 0;
    CHECK(value(launch_environment(no_detail, "", 0, "", "", "C:\\x\\Data\\Upscaled"), "OT_TEXTURE_PACK").empty());
    Settings sharp = up;
    sharp.texture_filter = 0;
    CHECK(!upscaled_textures_usable(sharp) && upscaled_textures_usable(up));
    IniFile up_ini;
    write_settings(up_ini, up);
    CHECK(read_settings(up_ini).upscaled_textures && up_ini.get_string("Graphics", "UpscaledTextures") == "1");
    Settings preset = up;
    apply_preset(preset, 0, true);
    CHECK(preset.upscaled_textures && preset_of(preset, true) == 0 && preset_of(preset, false) == -1);   // Enhanced uses the set once it has been made
    apply_preset(preset, 0, false);
    CHECK(!preset.upscaled_textures && preset_of(preset, false) == 0);
    apply_preset(preset, 1);
    CHECK(!preset.upscaled_textures);
    preset.upscaled_textures = true;
    apply_preset(preset, 2);
    CHECK(!preset.upscaled_textures);
    // True-colour textures (graphics-2 G5): on by default, used with the PC textures only, after the upscaled folder in the pack; round trip; Enhanced on, the originals off
    Settings tc = default_settings();
    CHECK(tc.true_colour && true_colour_usable(tc));
    CHECK(value(launch_environment(tc, "", 0, "", "", "", "C:\\x\\Data\\TrueColour"), "OT_TEXTURE_PACK") == "C:\\x\\Data\\TrueColour");
    CHECK(value(launch_environment(tc, "", 0, "", "", "", ""), "OT_TEXTURE_PACK").empty());
    Settings tc_up = up;
    tc_up.true_colour = true;
    CHECK(value(launch_environment(tc_up, "", 0, "", "", "C:\\x\\Data\\Upscaled", "C:\\x\\Data\\TrueColour"), "OT_TEXTURE_PACK") == "C:\\x\\Data\\Upscaled|C:\\x\\Data\\TrueColour");
    tc_up.upscaled_textures = false;
    CHECK(value(launch_environment(tc_up, "", 0, "", "", "C:\\x\\Data\\Upscaled", "C:\\x\\Data\\TrueColour"), "OT_TEXTURE_PACK") == "C:\\x\\Data\\TrueColour");
    tc.use_psx_textures = true;
    CHECK(!true_colour_usable(tc) && value(launch_environment(tc, "", 0, "", "", "", "C:\\x\\Data\\TrueColour"), "OT_TEXTURE_PACK").empty());
    tc.use_psx_textures = false;
    tc.true_colour = false;
    IniFile tc_ini;
    write_settings(tc_ini, tc);
    CHECK(!read_settings(tc_ini).true_colour && tc_ini.get_string("Graphics", "TrueColour") == "0");
    IniFile no_key;
    CHECK(read_settings(no_key).true_colour);   // a file without the key gets the default
    apply_preset(tc, 0);
    CHECK(tc.true_colour && preset_of(tc) == 0);
    apply_preset(tc, 1);
    CHECK(!tc.true_colour);
    tc.true_colour = true;
    apply_preset(tc, 2);
    CHECK(!tc.true_colour);
    // Vector fonts (fonts.md F3): on by default, first in the pack when on and made, nothing when off; round trip
    Settings vf = up;
    vf.true_colour = true;
    CHECK(default_settings().vector_fonts && read_settings(IniFile{}).vector_fonts);
    vf.vector_fonts = false;
    CHECK(default_settings().extended_font_characters);   // always on: an old file's 0 is ignored
    CHECK(value(launch_environment(vf, "", 0, "", "", "", ""), "OT_EXTENDED_FONT_CHARACTERS") == "1");
    CHECK(value(launch_environment(vf, "", 0, "", "", "C:\\x\\Data\\Upscaled", "C:\\x\\Data\\TrueColour", "", "", "C:\\x\\Data\\VectorFonts"), "OT_TEXTURE_PACK") ==
          "C:\\x\\Data\\Upscaled|C:\\x\\Data\\TrueColour");
    vf.vector_fonts = true;
    CHECK(value(launch_environment(vf, "", 0, "", "", "C:\\x\\Data\\Upscaled", "C:\\x\\Data\\TrueColour", "", "", "C:\\x\\Data\\VectorFonts"), "OT_TEXTURE_PACK") ==
          "C:\\x\\Data\\VectorFonts|C:\\x\\Data\\Upscaled|C:\\x\\Data\\TrueColour");
    CHECK(value(launch_environment(vf, "", 0, "", "", "", "", "", "", "C:\\x\\Data\\VectorFonts"), "OT_TEXTURE_PACK") == "C:\\x\\Data\\VectorFonts");
    CHECK(value(launch_environment(vf, "", 0, "", "", "", "", "", "", ""), "OT_TEXTURE_PACK").empty());
    IniFile vf_ini;
    write_settings(vf_ini, vf);
    CHECK(read_settings(vf_ini).vector_fonts && vf_ini.get_string("Graphics", "VectorFonts") == "1");
    {   // the presets, and a file from before they set it (SettingsVersion 3)
        Settings p = default_settings();
        CHECK(preset_of(p) == 0);
        for (const int original : {1, 2}) {
            apply_preset(p, original);
            CHECK(!p.vector_fonts && preset_of(p) == original);
            IniFile file;
            write_settings(file, p);
            CHECK(!read_settings(file).vector_fonts);
            file.set_int("Launcher", "SettingsVersion", 3);
            CHECK(!read_settings(file).vector_fonts);   // not on Enhanced: its own value
            file.set("Graphics", "VectorFonts", "1");
            CHECK(read_settings(file).vector_fonts);
        }
        for (const bool upscaled : {false, true}) {
            apply_preset(p, 0, upscaled);
            CHECK(p.vector_fonts);
            p.vector_fonts = false;
            IniFile file;
            write_settings(file, p);
            CHECK(!read_settings(file).vector_fonts);   // unticked since: stays
            file.set_int("Launcher", "SettingsVersion", 3);
            CHECK(read_settings(file).vector_fonts);
            p.fog_distance = 100;   // Enhanced but for one option
            write_settings(file, p);
            file.set_int("Launcher", "SettingsVersion", 3);
            CHECK(!read_settings(file).vector_fonts);
        }
        CHECK(!read_settings(IniFile::parse("[Launcher]\nSettingsVersion=3\n[Window]\nFrameRate=30\n")).vector_fonts);   // no key, not on Enhanced
        const std::vector<CustomPreset> own = read_presets(IniFile::parse("[Old]\nCameraViews=0\n"));   // an own preset from before leaves them alone
        Settings kept = default_settings();
        kept.vector_fonts = false;
        apply_custom_preset(kept, own[0]);
        CHECK(!kept.vector_fonts && custom_preset_matches(own[0], kept));
    }
    {   // the home page's reminders: Not now for 7 days
        CHECK(!reminder_hidden("", "2026-12-25") && !reminder_hidden("soon", "2026-12-25"));
        CHECK(reminder_hidden("2026-12-25", "2026-12-25") && reminder_hidden("2026-12-25", "2026-12-31") && !reminder_hidden("2026-12-25", "2027-01-01") &&
              !reminder_hidden("2026-12-25", "2027-12-25"));
        CHECK(reminder_hidden("2026-12-25", "2026-12-20") && !reminder_hidden("2099-01-01", "2026-12-25"));   // the clock set back: a few days, and years
        const IniFile old = IniFile::parse("[Launcher]\nSettingsVersion=3\nDiscsPromptDismissed=1\nUpscalePromptDismissed=0\n");
        Settings s = read_settings(old);
        CHECK(s.show_reminders && s.discs_reminder_off.empty());
        take_old_reminders(old, s, "2026-12-25");
        CHECK(s.discs_reminder_off == "2026-12-25" && s.upscale_reminder_off.empty());
        s.show_reminders = false;
        IniFile file = old;
        write_settings(file, s);
        Settings again = read_settings(file);
        take_old_reminders(file, again, "2027-02-01");   // said once: the old key counts no more
        CHECK(!again.show_reminders && again.discs_reminder_off == "2026-12-25" && again.upscale_reminder_off.empty());
    }
    IniFile efc_off;
    efc_off.set_bool("Graphics", "ExtendedFontCharacters", false);
    CHECK(read_settings(efc_off).extended_font_characters);
    // ambient occlusion (graphics-2 G8): High by default and in Enhanced, off in the originals, three values, round trip, clamped, its own environment variable
    Settings ao = default_settings();
    CHECK(ao.ambient_occlusion == 2 && value(launch_environment(ao, "", 0, "", "", "", ""), "OT_AMBIENT_OCCLUSION") == "high");
    ao.ambient_occlusion = 2;
    CHECK(value(launch_environment(ao, "", 0, "", "", "", ""), "OT_AMBIENT_OCCLUSION") == "high");
    ao.ambient_occlusion = 1;
    CHECK(value(launch_environment(ao, "", 0, "", "", "", ""), "OT_AMBIENT_OCCLUSION") == "low");
    IniFile ao_ini;
    write_settings(ao_ini, ao);
    CHECK(read_settings(ao_ini).ambient_occlusion == 1 && ao_ini.get_string("Graphics", "AmbientOcclusion") == "1");
    CHECK(read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nAmbientOcclusion=9\n")).ambient_occlusion == 2);
    CHECK(read_settings(IniFile{}).ambient_occlusion == 2 && read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n")).ambient_occlusion == 0);   // a new file is Enhanced; an older launcher file keeps off
    for (int preset = 0; preset < 3; ++preset) {
        ao.ambient_occlusion = 1;
        apply_preset(ao, preset);
        CHECK(ao.ambient_occlusion == (preset == 0 ? 2 : 0));
    }
    apply_preset(ao, 0);
    ao.ambient_occlusion = 0;
    CHECK(preset_of(ao) == -1 && preset_of(default_settings()) == 0);   // part of a preset's match
    // the Graphical Enhancements (enhancedgraphics.md): distance haze on in a new file and an old one, Enhanced leaves it and the originals untick it, preset_of ignores it,
    // ticked sends 60, unticked sends nothing, the box round-trips
    {
        Settings hz = default_settings();
        CHECK(hz.haze && value(launch_environment(hz, "", 0, "", "", "", ""), "OT_HAZE") == "70");
        CHECK(read_settings(IniFile{}).haze && read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n")).haze);
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = default_settings();
            apply_preset(p, preset);
            CHECK(p.haze == (preset == 0));   // the originals untick it (vanilla)
            p.haze = false;
            apply_preset(p, preset);
            CHECK(p.haze == (preset == 0) && preset_of(p) == preset);   // Enhanced ticks it again
        }
        hz.haze = false;
        CHECK(value(launch_environment(hz, "", 0, "", "", "", ""), "OT_HAZE").empty());
        IniFile hz_ini;
        write_settings(hz_ini, hz);
        CHECK(!read_settings(hz_ini).haze && hz_ini.get_string("Graphics", "Haze") == "0" && hz_ini.get_string("Graphics", "HazeStrength").empty());
    }
    // E3: film grain (the grain and the vignette, one box from 2026-12-11) on in a new file, ticked sends both strengths, unticked nothing, round-trips, the originals untick it
    {
        Settings fg = default_settings();
        CHECK(fg.film_grain && fg.film_grain_strength == 30 && fg.vignette_strength == 50);
        fg.film_grain = false;
        CHECK(value(launch_environment(fg, "", 0, "", "", "", ""), "OT_FILM_GRAIN").empty() && value(launch_environment(fg, "", 0, "", "", "", ""), "OT_VIGNETTE").empty());
        fg.film_grain = true;
        fg.film_grain_strength = 35;
        CHECK(value(launch_environment(fg, "", 0, "", "", "", ""), "OT_FILM_GRAIN") == "35" && value(launch_environment(fg, "", 0, "", "", "", ""), "OT_VIGNETTE") == "50");
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = fg;
            apply_preset(p, preset);
            CHECK(p.film_grain == (preset == 0) && p.night_lights == (preset == 0));   // night lights follow the preset from v1.2.0
        }
        IniFile fg_ini;
        write_settings(fg_ini, fg);
        const Settings back = read_settings(fg_ini);
        CHECK(back.film_grain && back.film_grain_strength == 35 && back.vignette_strength == 50);
        CHECK(read_settings(IniFile{}).film_grain);
        // Enhanced night lighting: on in a new file (Enhanced's, v1.2.0); off sends OT_NIGHT_LIGHTS=0; on sends nothing and round-trips
        CHECK(read_settings(IniFile{}).night_lights);
        fg.night_lights = false;
        CHECK(value(launch_environment(fg, "", 0, "", "", "", ""), "OT_NIGHT_LIGHTS") == "0");
        fg.night_lights = true;
        CHECK(value(launch_environment(fg, "", 0, "", "", "", ""), "OT_NIGHT_LIGHTS").empty());
        IniFile nl_ini;
        write_settings(nl_ini, fg);
        CHECK(read_settings(nl_ini).night_lights);
        // v1.2.0: a version 2 file (v1.1.0 wrote NightLights=0, a hidden option) still on Enhanced gets night lights once; on another preset, or version 3, it keeps its 0
        {
            Settings old = default_settings();
            old.night_lights = false;
            IniFile v2;
            write_settings(v2, old);
            CHECK(v2.get_int("Launcher", "SettingsVersion", 0) == 4 && !read_settings(v2).night_lights);
            v2.set_int("Launcher", "SettingsVersion", 2);
            CHECK(read_settings(v2).night_lights);
            apply_preset(old, 1);
            IniFile pc;
            write_settings(pc, old);
            pc.set_int("Launcher", "SettingsVersion", 2);
            CHECK(!read_settings(pc).night_lights);
        }
    }
    // E4: glow off in a new file, ticked sends the slider, unticked nothing, round-trips, no preset touches it
    {
        Settings gl = default_settings();
        CHECK(gl.glow && gl.glow_strength == 5);
        gl.glow = false;
        CHECK(value(launch_environment(gl, "", 0, "", "", "", ""), "OT_GLOW").empty());
        gl.glow = true;
        gl.glow_strength = 65;
        CHECK(value(launch_environment(gl, "", 0, "", "", "", ""), "OT_GLOW") == "65");
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = gl;
            apply_preset(p, preset);
            CHECK(p.glow == (preset == 0) && p.glow_strength == 65);
        }
        IniFile gl_ini;
        write_settings(gl_ini, gl);
        CHECK(read_settings(gl_ini).glow && read_settings(gl_ini).glow_strength == 65 && read_settings(IniFile{}).glow);
    }
    // E5: sun shafts off in a new file, ticked sends the slider, unticked nothing, round-trips, no preset touches it
    {
        Settings ss = default_settings();
        CHECK(ss.sun_shafts && ss.sun_shafts_strength == 5);
        ss.sun_shafts = false;
        CHECK(value(launch_environment(ss, "", 0, "", "", "", ""), "OT_SUN_SHAFTS").empty());
        ss.sun_shafts = true;
        ss.sun_shafts_strength = 70;
        CHECK(value(launch_environment(ss, "", 0, "", "", "", ""), "OT_SUN_SHAFTS") == "70");
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = ss;
            apply_preset(p, preset);
            CHECK(p.sun_shafts == (preset == 0) && p.sun_shafts_strength == 70);
        }
        CHECK(preset_of(ss) == preset_of(default_settings()));
        IniFile ss_ini;
        write_settings(ss_ini, ss);
        CHECK(read_settings(ss_ini).sun_shafts && read_settings(ss_ini).sun_shafts_strength == 70 && read_settings(IniFile{}).sun_shafts);
    }
    // E7: ambient effects off in a new file, ticked sends the slider, unticked nothing, round-trips, no preset touches it
    {
        Settings ae = default_settings();
        CHECK(ae.ambient_effects && ae.ambient_effects_amount == 40);
        ae.ambient_effects = false;
        CHECK(value(launch_environment(ae, "", 0, "", "", "", ""), "OT_AMBIENT_FX").empty());
        ae.ambient_effects = true;
        ae.ambient_effects_amount = 30;
        CHECK(value(launch_environment(ae, "", 0, "", "", "", ""), "OT_AMBIENT_FX") == "30");
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = ae;
            apply_preset(p, preset);
            CHECK(p.ambient_effects == (preset == 0) && p.ambient_effects_amount == 30);
        }
        CHECK(preset_of(ae) == preset_of(default_settings()));
        IniFile ae_ini;
        write_settings(ae_ini, ae);
        CHECK(read_settings(ae_ini).ambient_effects && read_settings(ae_ini).ambient_effects_amount == 30 && read_settings(IniFile{}).ambient_effects);
    }
    // E9: ground mist off in a new file, no preset touches it, round-trips
    {
        Settings gm = default_settings();
        CHECK(gm.ground_mist && gm.ground_mist_strength == 40);
        gm.ground_mist = true;
        gm.ground_mist_strength = 30;
        for (int preset = 0; preset < 3; ++preset) {
            Settings p = gm;
            apply_preset(p, preset);
            CHECK(p.ground_mist == (preset == 0) && p.ground_mist_strength == 30);
        }
        CHECK(preset_of(gm) == preset_of(default_settings()));
        IniFile gm_ini;
        write_settings(gm_ini, gm);
        CHECK(read_settings(gm_ini).ground_mist && read_settings(gm_ini).ground_mist_strength == 30 && read_settings(IniFile{}).ground_mist);
    }
    // the merged boxes: a file with one of a pair on (older launchers wrote them apart) has the pair on; both off stays off; the variables stay apart
    {
        const auto pair = [](const char* keys) { return read_settings(IniFile::parse(std::string("[Graphics]\n") + keys)); };
        Settings a = pair("Glow=0\nSunShafts=1\nGroundMist=1\nAmbientEffects=0\n");
        CHECK(a.glow && a.sun_shafts && a.ground_mist && a.ambient_effects);
        Settings b = pair("Glow=1\nSunShafts=0\nGroundMist=0\nAmbientEffects=1\n");
        CHECK(b.glow && b.sun_shafts && b.ground_mist && b.ambient_effects);
        Settings c = pair("Glow=0\nSunShafts=0\nGroundMist=0\nAmbientEffects=0\n");
        CHECK(!c.glow && !c.sun_shafts && !c.ground_mist && !c.ambient_effects);
        CHECK(value(launch_environment(c, "", 0, "", "", "", ""), "OT_GLOW").empty() && value(launch_environment(c, "", 0, "", "", "", ""), "OT_SUN_SHAFTS").empty());
        CHECK(!value(launch_environment(a, "", 0, "", "", "", ""), "OT_GLOW").empty() && !value(launch_environment(a, "", 0, "", "", "", ""), "OT_SUN_SHAFTS").empty());
        CHECK(!value(launch_environment(a, "", 0, "", "", "", ""), "OT_AMBIENT_FX").empty());
    }
    // the presets' display and gameplay options, the custom presets' file, and the light theme
    {
        Settings d = default_settings();
        CHECK(preset_of(d) == 0);
        apply_preset(d, 1);
        CHECK(d.aspect == 1 && !d.fov_fixed && d.hud_size == 100 && !d.grind_meter && !d.music_now_playing && d.frame_rate == 30 && preset_of(d) == 1);
        CHECK(!d.camera_stick && d.autokick == 1 && d.vibration == 2 && d.play_movies && !d.psx_colour && d.fog_distance == 150 && d.internal_resolution == 1);
        apply_preset(d, 2);
        CHECK(d.aspect == 1 && !d.grind_meter && d.frame_rate == 30 && preset_of(d) == 2);
        CHECK(!d.camera_stick && d.scaling == 3 && d.psx_dither && d.internal_resolution == 0 && d.use_psx_textures && d.texture_filter == 0);
        apply_preset(d, 0);
        CHECK(d.aspect == 0 && !d.fov_fixed && d.hud_size == 0 && d.frame_rate == 60 && d.music_now_playing && !d.grind_meter && preset_of(d) == 0);
        CHECK(d.camera_stick && d.autokick == 2 && d.play_movies);
        d.frame_rate = 120;
        CHECK(preset_of(d) == -1);   // the frame rate is part of the match
        d.frame_rate = 60;
        d.aspect = 3;
        CHECK(preset_of(d) == -1);
        // names: not empty, not a built-in's, no brackets or surrounding spaces
        CHECK(preset_name_valid("My look") && !preset_name_valid("") && !preset_name_valid("enhanced") && !preset_name_valid("Original PSX") &&
              !preset_name_valid(" a") && !preset_name_valid("[a]") && !preset_name_valid(std::string(kPresetNameMax + 1, 'x')));
        // the custom presets' file: the preset options round-trip, nothing else is kept, a key a preset lacks is the default, a bad name is skipped
        Settings mine = default_settings();
        apply_preset(mine, 2);
        mine.frame_rate = 120;
        mine.fog_distance = 275;
        mine.music_level = 1;   // a player's preset keeps the sound levels
        mine.vsync = 1;         // not a preset option
        const std::vector<CustomPreset> saved = {{"Telly", mine}, {"Enhanced", default_settings()}};
        const IniFile file = write_presets(saved);
        CHECK(file.get_string("Telly", "FrameRate") == "120" && file.get_string("Telly", "Scaling") == "3" && file.get_string("Telly", "MusicLevel") == "1" && !file.get("Telly", "VSync"));
        const std::vector<CustomPreset> back = read_presets(IniFile::parse(file.text()));
        CHECK(back.size() == 1 && back[0].name == "Telly" && same_preset_options(back[0].values, mine) && back[0].values.music_level == 1 && back[0].values.vsync == default_settings().vsync);
        Settings onto = default_settings();
        apply_custom_preset(onto, back[0]);
        CHECK(same_preset_options(onto, mine) && preset_of(onto) == -1 && onto.music_level == 1 && onto.vsync == default_settings().vsync);
        const std::vector<CustomPreset> partial = read_presets(IniFile::parse("[Half]\nAspect=1\n"));
        CHECK(partial.size() == 1 && partial[0].values.aspect == 1 && partial[0].values.msaa == default_settings().msaa);
        CHECK(default_settings().theme == Theme::System);
        Settings light = default_settings();
        light.theme = Theme::Light;
        IniFile light_ini;
        write_settings(light_ini, light);
        CHECK(read_settings(light_ini).theme == Theme::Light && light_ini.get_string("Launcher", "Theme") == "light" && read_settings(IniFile{}).theme == Theme::System);
        Settings dark = default_settings();
        dark.theme = Theme::Dark;
        IniFile dark_ini;
        write_settings(dark_ini, dark);
        CHECK(read_settings(dark_ini).theme == Theme::Dark && dark_ini.get_string("Launcher", "Theme") == "dark" && read_settings(IniFile::parse("[Launcher]\nTheme=bogus\n")).theme == Theme::System);
        write_settings(dark_ini, default_settings());
        CHECK(dark_ini.get_string("Launcher", "Theme") == "system");
    }
    // CRT scaling and the PlayStation dither (graphics-2 G7): the fourth Scaling value, the dither only at the PSX size, off in every preset, round trip
    Settings crt = default_settings();
    CHECK(!crt.psx_dither && value(launch_environment(crt, "", 0, "", "", "", ""), "OT_PSX_DITHER") == "0");
    crt.scaling = 3;
    CHECK(value(launch_environment(crt, "", 0, "", "", "", ""), "OT_SCALING") == "smooth");   // Native: always Clean
    crt.internal_resolution = 1;
    CHECK(value(launch_environment(crt, "", 0, "", "", "", ""), "OT_SCALING") == "crt");
    crt.psx_dither = true;
    crt.internal_resolution = 2;
    CHECK(value(launch_environment(crt, "", 0, "", "", "", ""), "OT_PSX_DITHER") == "0");   // not at the window's size
    crt.internal_resolution = 0;
    CHECK(value(launch_environment(crt, "", 0, "", "", "", ""), "OT_PSX_DITHER") == "1");
    IniFile crt_ini;
    write_settings(crt_ini, crt);
    CHECK(read_settings(crt_ini).psx_dither && read_settings(crt_ini).scaling == 3 && crt_ini.get_string("Graphics", "PSXDither") == "1");
    CHECK(read_settings(IniFile::parse("[Launcher]\nSettingsVersion=2\n[Graphics]\nScaling=9\n")).scaling == 3);
    CHECK(!read_settings(IniFile{}).psx_dither);
    for (int preset = 0; preset < 3; ++preset) {
        crt.psx_dither = preset != 2;
        apply_preset(crt, preset);
        CHECK(crt.psx_dither == (preset == 2) && (crt.scaling == 3) == (preset == 2));   // the PlayStation's look is the console on a TV
        CHECK(crt.crt_curve == (preset == 2));   // the curved screen with it, and with it only
    }
    // the curved screen is its own option: any output and any render resolution carry it, it round-trips, and a file without the key reads it off
    {
        Settings curve = default_settings();
        CHECK(!curve.crt_curve && value(launch_environment(curve, "", 0, "", "", "", ""), "OT_CRT_CURVE") == "0");
        curve.crt_curve = true;
        for (const int resolution : {0, 1, 2}) {
            for (const int look : {0, 1, 2, 3}) {
                curve.internal_resolution = resolution;
                curve.scaling = look;
                CHECK(value(launch_environment(curve, "", 0, "", "", "", ""), "OT_CRT_CURVE") == "1");
            }
        }
        IniFile curve_ini;
        write_settings(curve_ini, curve);
        CHECK(read_settings(curve_ini).crt_curve && curve_ini.get_string("Graphics", "CrtCurve") == "1" && !read_settings(IniFile{}).crt_curve);
        // and it is part of a preset's match
        Settings psx_preset = default_settings();
        apply_preset(psx_preset, 2);
        CHECK(preset_of(psx_preset) == 2);
        psx_preset.crt_curve = false;
        CHECK(preset_of(psx_preset) == -1);
    }
    crt.psx_dither = false;
    CHECK(preset_of(crt) == -1);   // part of a preset's match
    CHECK(opentony::layout::Layout{"C:/THPS2"}.scores() == fs::path("C:/THPS2") / "Saves" / "highscores.tsv");
}

// The Quick Start's trick sets: the combinations' names and pages, the labels, the file, and (with the game's TRICKS.BIN, the path given as the first argument or
// OPENTONY_TRICKS_BIN) the catalog: every skater's own set and the block the game takes
void test_trick_sets(const char* tricks_bin) {
    const auto& combos = trick_combos();
    CHECK(combos[0].key == "Up+Grind" && combos[0].label == "\xE2\x86\x91 + Grind" && combos[0].page == TrickPage::Lip);
    CHECK(combos[4].key == "Up,Up+Grind" && combos[4].label == "\xE2\x86\x91, \xE2\x86\x91 + Grind" && combos[4].page == TrickPage::Grind);
    CHECK(combos[6].key == "Up+Flip" && combos[6].page == TrickPage::Flip);
    CHECK(combos[7].key == "UpRight+Flip" && combos[7].label == "\xE2\x86\x97 + Flip");
    CHECK(combos[14].key == "Up+Grab" && combos[14].page == TrickPage::Grab);
    CHECK(combos[22].key == "Up,Up+Flip" && combos[29].key == "Left,Left+Grab");
    int pages[kTrickPageCount] = {};
    for (const TrickCombo& combo : combos) {
        ++pages[static_cast<int>(combo.page)];
    }
    CHECK(pages[0] == 12 && pages[1] == 12 && pages[2] == 4 && pages[3] == 2 && pages[4] == 0);
    const auto& specials = special_trick_combos();
    CHECK(specials[0].key == "Up,Right+Grind" && specials[12].key == "Up,Right+Flip" && specials[35].key == "Left,Down+Grab");
    CHECK(find_special_combo("right,down+grab") >= 0 && find_trick_combo("UP+FLIP") == 6 && find_trick_combo("Up+Ollie") == -1);
    CHECK(trick_label("kickflip to indy") == "Kickflip to Indy");
    CHECK(trick_label("fs shove it") == "FS Shove It");
    CHECK(trick_label("the 900") == "The 900");
    CHECK(trick_label("180 rock n roll") == "180 Rock n Roll");
    CHECK(trick_label("beni f-flip. crooks") == "Beni F-Flip. Crooks");
    CHECK(trick_label("to") == "To");
    CHECK(trick_set_name_valid("My tricks") && !trick_set_name_valid("") && !trick_set_name_valid(" a") && !trick_set_name_valid("a]") &&
          !trick_set_name_valid(";a") && !trick_set_name_valid(std::string(41, 'a')));

    TrickSet set;
    set.name = "Mine";
    set.combos[6] = "kickflip";
    set.specials[1] = {"Right,Down+Grab", "the 900"};
    TrickSet other;
    other.name = "Second";
    TrickSet bad;
    bad.name = "bad]";
    apply_fixed_grinds(set);   // every set read has the fixed grinds
    apply_fixed_grinds(other);
    const std::vector<TrickSet> sets = {set, other, bad};
    const IniFile file = write_trick_sets(sets);
    const std::vector<TrickSet> back = read_trick_sets(IniFile::parse(file.text()));
    CHECK(back.size() == 2 && back[0] == set && back[1] == other);
    CHECK(file.text().find("[Mine]\r\nUp+Grind=\r\n") != std::string::npos && file.text().find("Up+Flip=kickflip\r\n") != std::string::npos);
    CHECK(file.text().find("Special2=Right,Down+Grab: the 900\r\n") != std::string::npos);
    const std::vector<TrickSet> edited = read_trick_sets(IniFile::parse("[Hand]\nup+flip = Kickflip\nSpecial1 = right,down+grab : The 900\n"));
    CHECK(edited.size() == 1 && edited[0].combos[6] == "kickflip" && edited[0].combos[4] == "nosebluntslide");
    CHECK(edited[0].specials[0].combo == "Right,Down+Grab" && edited[0].specials[0].trick == "the 900");

    // the set chosen on the Quick Start page is stored; the block reaches the game only with a quick start (PLAY never passes it)
    Settings quick = default_settings();
    quick.quick_trick_set = "Mine";
    IniFile stored;
    write_settings(stored, quick);
    CHECK(read_settings(stored).quick_trick_set == "Mine" && stored.get_string("Game", "QuickTrickSet") == "Mine");
    CHECK(read_settings(stored).quick_trick_game == 0 && read_settings(IniFile::parse("")).moves == "match");   // Match the level's game
    stored.set("Game", "QuickTrickGame", "4");
    CHECK(read_settings(stored).quick_trick_game == 4);
    stored.set("Game", "QuickTrickGame", "7");
    CHECK(read_settings(stored).quick_trick_game == 0);
    stored.set("Game", "QuickTrickGame", "2");
    CHECK(read_settings(stored).quick_trick_game == 2);
    quick.quick_tricks = std::string(106, 'f');
    const auto tricks_env = [](const Settings& s) {
        for (const auto& [key, text] : launch_environment(s, "")) {
            if (key == "OT_QUICK_TRICKS") {
                return text;
            }
        }
        return std::string("missing");
    };
    CHECK(tricks_env(quick).empty());
    quick.quick_start = true;
    CHECK(tricks_env(quick) == quick.quick_tricks);
    quick.quick_tricks = "ff";
    CHECK(tricks_env(quick).empty());

    std::string path = tricks_bin != nullptr ? tricks_bin : "";
    if (const char* given = std::getenv("OPENTONY_TRICKS_BIN"); given != nullptr && *given != '\0') {
        path = given;
    }
    std::string error;
    CHECK(!TrickCatalog::load("no such file", error) && !error.empty());
    const auto catalog = path.empty() ? std::nullopt : TrickCatalog::load(path, error);
    if (!catalog) {
        std::printf("launcher_core_test: no TRICKS.BIN (%s), the trick catalog is not checked\n", path.empty() ? "none given" : error.c_str());
        return;
    }
    CHECK(catalog->tricks().size() == 105);
    const int kickflip = catalog->find_trick("Kickflip");
    const int the_900 = catalog->find_trick("the 900");
    const int handplant = catalog->find_trick("handplant");
    const int bluntslide = catalog->find_trick("bluntslide");
    const int casper = catalog->find_trick("casper");
    const int overturn = catalog->find_trick("overturn");
    CHECK(kickflip >= 0 && the_900 >= 0 && handplant >= 0 && bluntslide >= 0 && casper >= 0 && overturn >= 0);
    CHECK(catalog->tricks()[static_cast<std::size_t>(the_900)].special && catalog->tricks()[static_cast<std::size_t>(the_900)].kind == TrickKind::Grab);
    CHECK(catalog->tricks()[static_cast<std::size_t>(casper)].kind == TrickKind::Manual);
    // each trick's base score, from its script (the editor's "Kickflip (100)")
    CHECK(catalog->tricks()[static_cast<std::size_t>(kickflip)].points == 100 && catalog->tricks()[static_cast<std::size_t>(the_900)].points == 8000);
    CHECK(catalog->tricks()[static_cast<std::size_t>(handplant)].points == 750 && catalog->tricks()[static_cast<std::size_t>(casper)].points == 500);
    CHECK(catalog->fits(6, kickflip) && catalog->fits(14, kickflip) && !catalog->fits(0, kickflip) && !catalog->fits(6, the_900));
    CHECK(catalog->fits(0, handplant) && !catalog->fits(4, handplant) && catalog->fits(4, bluntslide) && !catalog->fits(6, bluntslide));
    const int grab_special = find_special_combo("Right,Down+Grab");
    const int grind_special = find_special_combo("Down,Left+Grind");
    CHECK(catalog->fits_special(grab_special, the_900) && !catalog->fits_special(grind_special, the_900) && catalog->fits_special(grab_special, casper));
    CHECK(catalog->fits_special(grind_special, overturn) && !catalog->fits_special(grab_special, overturn) && !catalog->fits_special(grab_special, kickflip));
    CHECK(!catalog->fits_special(grind_special, casper));   // a manual special on Flip or Grab only: on Grind it never starts
    {   // the Grinds page is fixed: Nosebluntslide and Bluntslide whatever the set says
        TrickSet grinds;
        grinds.combos[static_cast<std::size_t>(find_trick_combo("Up,Up+Grind"))] = "bluntslide";
        const auto fixed = catalog->block(grinds);
        CHECK(fixed[static_cast<std::size_t>(find_trick_combo("Up,Up+Grind"))] == catalog->find_trick("nosebluntslide") &&
              fixed[static_cast<std::size_t>(find_trick_combo("Down,Down+Grind"))] == bluntslide);
    }
    // Tony Hawk's own set as a new career starts it: the 900 on Right, Down + Grab, three specials, Kickflip on Left + Flip
    const TrickSet hawk = catalog->skater_set(0);
    CHECK(hawk.combos[12] == "kickflip" && hawk.combos[23].empty());
    CHECK(hawk.specials[1].combo == "Right,Down+Grab" && hawk.specials[1].trick == "the 900" && hawk.specials[3].combo.empty());
    std::vector<std::string> problems;
    const auto block = catalog->block(hawk, &problems);
    CHECK(problems.empty() && block[12] == kickflip && block[30] == 0xff && block[42] == 0xff);
    CHECK(block[0x2c] == the_900 && block[0x31] == grab_special && block[0x2e] == 0xff && block[0x34] == 0xff);
    CHECK(trick_block_hex(block).size() == 106);
    for (int skater = 0; skater < 20; ++skater) {   // every skater's own set goes into a block whole
        problems.clear();
        (void)catalog->block(catalog->skater_set(skater), &problems);
        CHECK(problems.empty());
    }
    // what does not fit is left out, with a line each
    TrickSet wrong;
    wrong.combos[0] = "kickflip";       // a flip on a lip combination
    wrong.combos[1] = "no such trick";
    wrong.specials[0] = {"Right,Down+Grab", "the 900"};
    wrong.specials[1] = {"Up,Down+Grab", "the 900"};          // the same special twice
    wrong.specials[2] = {"Right,Down+Grab", "sacktap"};       // the same combination twice
    wrong.specials[3] = {"Right,Down+Grind", "the 900"};      // a grab special on a Grind combination
    wrong.specials[4] = {"Up,Left+Flip", ""};                 // no trick
    problems.clear();
    const auto left_out = catalog->block(wrong, &problems);
    CHECK(problems.size() == 6 && left_out[0] == 0xff && left_out[1] == 0xff);
    CHECK(left_out[0x2b] == the_900 && left_out[0x2c] == 0xff && left_out[0x30] == grab_special && left_out[0x31] == 0xff);
    // Shuffle: a page's tricks change to others of the page's kind, none twice, none left None, the rest of the set untouched; the specials keep their buttons and their
    // kind, and an empty slot gets buttons and a special
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        for (std::size_t page = 0; page < kTrickPageCount; ++page) {
            TrickSet mixed = hawk;
            catalog->shuffle(mixed, static_cast<TrickPage>(page), seed);
            problems.clear();
            (void)catalog->block(mixed, &problems);
            CHECK(problems.empty());   // still a set the game takes whole
            std::vector<std::string> seen;
            int changed = 0;
            for (std::size_t k = 0; k < kTrickCombos; ++k) {
                if (trick_combos()[k].page != static_cast<TrickPage>(page)) {
                    CHECK(mixed.combos[k] == hawk.combos[k]);
                    continue;
                }
                CHECK(!mixed.combos[k].empty());
                const TrickInfo& info = catalog->tricks()[static_cast<std::size_t>(catalog->find_trick(mixed.combos[k]))];
                CHECK(static_cast<std::size_t>(info.kind) == page && !info.special);   // TrickPage and TrickKind share the first four
                CHECK(std::find(seen.begin(), seen.end(), mixed.combos[k]) == seen.end());
                seen.push_back(mixed.combos[k]);
                changed += mixed.combos[k] != hawk.combos[k] ? 1 : 0;
            }
            if (static_cast<TrickPage>(page) == TrickPage::Flip || static_cast<TrickPage>(page) == TrickPage::Grab) {
                int had = 0;
                for (std::size_t k = 0; k < kTrickCombos; ++k) {
                    had += trick_combos()[k].page == static_cast<TrickPage>(page) && !hawk.combos[k].empty() ? 1 : 0;
                }
                CHECK(changed >= had);   // plenty of flips and grabs: every row gets another
            }
            const auto air = [](TrickKind k) { return k == TrickKind::Flip || k == TrickKind::Grab; };
            for (std::size_t slot = 0; slot < kSpecialSlots; ++slot) {
                if (static_cast<TrickPage>(page) != TrickPage::Special) {
                    CHECK(mixed.specials[slot] == hawk.specials[slot]);
                    continue;
                }
                CHECK(!mixed.specials[slot].combo.empty() && !mixed.specials[slot].trick.empty());
                if (!hawk.specials[slot].combo.empty()) {
                    CHECK(mixed.specials[slot].combo == hawk.specials[slot].combo);
                }
                if (!hawk.specials[slot].trick.empty()) {
                    const TrickKind was = catalog->tricks()[static_cast<std::size_t>(catalog->find_trick(hawk.specials[slot].trick))].kind;
                    const TrickKind now = catalog->tricks()[static_cast<std::size_t>(catalog->find_trick(mixed.specials[slot].trick))].kind;
                    CHECK(air(was) ? air(now) : now == was);
                }
            }
        }
    }
    {   // an empty set: every page's Shuffle fills it whole, a set the game takes
        TrickSet empty;
        for (std::size_t page = 0; page < kTrickPageCount; ++page) {
            catalog->shuffle(empty, static_cast<TrickPage>(page), 11);
        }
        problems.clear();
        (void)catalog->block(empty, &problems);
        CHECK(problems.empty());
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            CHECK(!empty.combos[k].empty());
        }
        for (const TrickSet::Special& special : empty.specials) {
            CHECK(!special.combo.empty() && !special.trick.empty());
        }
    }
    {   // locks: a locked row and a locked special are kept by every Shuffle, and no shuffled trick repeats one held elsewhere in the set
        TrickSet held = catalog->skater_set(0);
        held.combo_locked[12] = true;
        held.special_locked[1] = true;
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            TrickSet mixed = held;
            for (std::size_t page = 0; page < kTrickPageCount; ++page) {
                catalog->shuffle(mixed, static_cast<TrickPage>(page), seed);
            }
            CHECK(mixed.combos[12] == held.combos[12] && mixed.specials[1] == held.specials[1]);
            std::vector<std::string> seen;
            for (const std::string& name : mixed.combos) {
                CHECK(std::find(seen.begin(), seen.end(), name) == seen.end());
                seen.push_back(name);
            }
        }
        const std::vector<TrickSet> back = read_trick_sets(IniFile::parse(write_trick_sets({[&] { TrickSet n = held; n.name = "L"; return n; }()}).text()));
        CHECK(back.size() == 1 && back[0].combo_locked == held.combo_locked && back[0].special_locked == held.special_locked);
    }
    {   // the same seed, the same set
        TrickSet a = hawk, b = hawk;
        catalog->shuffle(a, TrickPage::Flip, 7);
        catalog->shuffle(b, TrickPage::Flip, 7);
        CHECK(a == b && a != hawk);
    }
}

// The tricks of the imported THPS3 and THPS4 discs in the list (TrickCatalog::load with an import folder); the merge itself: src/runtime/trick_list_test.cpp
void test_imported_tricks(const char* tricks_bin, const char* imported) {
    Settings quick = default_settings();
    const auto id_env = [](const Settings& s) {
        for (const auto& [key, text] : launch_environment(s, "")) {
            if (key == "OT_TRICK_LIST") {
                return text;
            }
        }
        return std::string("missing");
    };
    quick.trick_list = "0123abcd";
    CHECK(id_env(quick).empty());   // PLAY: never
    quick.quick_start = true;
    CHECK(id_env(quick) == "0123abcd");
    CHECK(trick_label("dbl kf madonna flip") == "Dbl KF Madonna Flip");
    const std::filesystem::path tricks = tricks_bin != nullptr ? tricks_bin : "", root = imported != nullptr ? imported : "";
    const std::filesystem::path bank = tricks.parent_path() / "SK2ANIM.PSX";
    std::error_code ec;
    if (!std::filesystem::exists(bank, ec) || !std::filesystem::exists(root / "THPS3" / "tricks" / "tricks.bin", ec) || !std::filesystem::exists(root / "THPS4" / "tricks" / "tricks.bin", ec)) {
        std::printf("launcher_core_test: no imported THPS3 and THPS4, the merged trick list is not checked\n");
        return;
    }
    std::string error;
    const auto base = TrickCatalog::load(tricks, error);
    const auto all = TrickCatalog::load(tricks, bank, root, error);
    CHECK(base && all && all->tricks().size() == 165 && all->import_error().empty());
    if (!base || !all) {
        return;
    }
    for (std::size_t k = 0; k < base->tricks().size(); ++k) {   // THPS2's keep their places
        CHECK(all->tricks()[k].name == base->tricks()[k].name && all->tricks()[k].game == 2 && all->tricks()[k].points == base->tricks()[k].points);
    }
    CHECK(all->skater_games(0) == (std::vector<int>{1, 2, 3, 4}) && all->skater_games(1) == (std::vector<int>{1, 2, 4}) && all->skater_games(19) == std::vector<int>{2});
    CHECK(base->skater_games(0) == std::vector<int>{2} && all->skater_set(0) == base->skater_set(0) && all->skater_set(19, 4) == base->skater_set(19));
    CHECK(all->list_id(all->block(all->skater_set(0))).empty() && base->list_id(base->block(base->skater_set(0))).empty());
    const auto trick = [&](const TrickCatalog& in, const char* name) { return in.find_trick(name) < 0 ? TrickInfo{} : in.tricks()[static_cast<std::size_t>(in.find_trick(name))]; };
    CHECK(trick(*all, "misty flip").game == 3 && trick(*all, "misty flip").special && trick(*all, "misty flip").points == 3500);
    CHECK(trick(*all, "little tornado").game == 4 && trick(*all, "little tornado").points == 8000 && all->find_trick("revert") < 0 && all->find_trick("the big hitter ii") < 0);
    for (int skater = 0; skater < 20; ++skater) {   // every skater's tricks of every game go in whole, with something of that game
        for (const int game : all->skater_games(skater)) {
            std::vector<std::string> problems, notes;
            const TrickSet set = all->skater_set(skater, game, &notes);
            const auto block = all->block(set, &problems);
            CHECK(problems.empty());
            CHECK(game == 1 || (game == 2) == all->list_id(block).empty());   // (Rowley's in THPS1 are all in THPS2)
            CHECK(game != 2 || notes.empty());
            for (std::size_t a = 0; a < kTrickCombos && game != 2; ++a) {
                CHECK(!set.combos[a].empty() && std::count(set.combos.begin(), set.combos.end(), set.combos[a]) == 1);
            }
        }
    }
    // "THPS4 Default" for everyone: a skater without THPS4's tricks plays THPS2's, a new one his own first
    CHECK(all->tricks_game(0, 4) == 4 && all->tricks_game(1, 3) == 2 && all->tricks_game(19, 4) == 2 && all->tricks_game(13, 1) == 2 && base->tricks_game(0, 4) == 2);
    CHECK(all->default_tricks_text({0, 1, 19}, 2).empty() && all->default_tricks_text({19}, 4).empty());
    {
        const std::string text = all->default_tricks_text({0, 1, 19}, 4);
        CHECK(text.find(";0:" + trick_block_hex(all->block(all->skater_set(0, 4))) + ",1:") == 8 && text.find(",19:") == std::string::npos);
        const std::vector<int> bam = all->skater_games(20);
        CHECK(bam == (std::vector<int>{3, 4}) && all->tricks_game(20, 4) == 4 && all->tricks_game(20, 2) == 3 && all->tricks_game(20, 1) == 3);
        CHECK(all->default_tricks_text({20}, 2).find(";20:" + trick_block_hex(all->block(all->skater_set(20, 3)))) == 8);
    }
    {   // Match the level's game: each game's of the skater beside his own; a new skater's first is what the other games' levels get
        const std::string text = all->default_tricks_text({0, 1, 19, 20}, TrickCatalog::kMatchLevel);
        const auto entry = [&](int skater, int game) { return std::to_string(skater) + "@" + std::to_string(game) + ":" + trick_block_hex(all->block(all->skater_set(skater, game))); };
        CHECK(text.find(";" + entry(0, 1) + "," + entry(0, 3) + "," + entry(0, 4) + "," + entry(1, 1) + "," + entry(1, 4) + ",20:") == 8);
        CHECK(text.ends_with(",20:" + trick_block_hex(all->block(all->skater_set(20, 3))) + "," + entry(20, 4)) && text.find("@2:") == std::string::npos && text.find("19") != 0);
        CHECK(all->tricks_game(0, TrickCatalog::kMatchLevel) == 2 && all->tricks_game(20, TrickCatalog::kMatchLevel) == 3);
        CHECK(base->default_tricks_text({0, 1, 19}, TrickCatalog::kMatchLevel).empty());
    }
    std::vector<std::string> notes;
    CHECK(all->skater_set(6, 3, &notes).specials[0] == (TrickSet::Special{"Right,Down+Flip", "misty flip"}) && notes.size() == 1);
    // one disc alone: another list, and a set that names a trick of the other plays without it
    const std::filesystem::path alone = std::filesystem::temp_directory_path(ec) / "thpsource2-one-disc";
    std::filesystem::remove_all(alone, ec);
    std::filesystem::create_directories(alone / "THPS3", ec);
    std::filesystem::copy(root / "THPS3" / "tricks", alone / "THPS3" / "tricks", ec);
    const auto three = TrickCatalog::load(tricks, bank, alone, error);
    CHECK(three && three->tricks().size() == 159 && three->find_trick("little tornado") < 0 && three->skater_games(0) == (std::vector<int>{1, 2, 3}));
    if (three) {
        TrickSet set = three->skater_set(0);
        set.specials[4] = {"Up,Right+Grab", "little tornado"};
        std::vector<std::string> problems;
        CHECK(three->list_id(three->block(set, &problems)).empty() && problems.size() == 1);
        set.specials[4].trick = "misty flip";
        set.specials[4].combo = "Up,Right+Flip";
        CHECK(three->list_id(three->block(set)).size() == 8 && three->list_id(three->block(set)) != all->list_id(all->block(set)));
    }
    // a damaged disc leaves THPS2's list and THPS1's, and says so
    std::filesystem::resize_file(alone / "THPS3" / "tricks" / "sk2anim.psx", 5000, ec);
    const auto damaged = TrickCatalog::load(tricks, bank, alone, error);
    CHECK(damaged && damaged->tricks().size() == 120 && !damaged->import_error().empty() && damaged->skater_games(0) == (std::vector<int>{1, 2}));
    // no disc: THPS1's tricks and sets all the same
    const auto none = TrickCatalog::load(tricks, bank, alone / "nothing", error);
    CHECK(none && none->tricks().size() == 120 && none->import_error().empty());
    if (none) {
        CHECK(trick(*none, "burntwist").game == 1 && trick(*none, "burntwist").special && trick(*none, "burntwist").kind == TrickKind::Lip && trick(*none, "burntwist").points == 5000);
        CHECK(trick(*none, "primo grind").kind == TrickKind::Grind && trick(*none, "primo grind").points == 750 && trick(*none, "finger flip").kind == TrickKind::Flip);
        CHECK(!trick(*none, "finger flip").special && all->find_trick("finger flip") < 0 && trick(*all, "fingerflip").game == 3 && trick(*all, "judo madonna").game == 3);
        CHECK(none->skater_games(0) == (std::vector<int>{1, 2}) && none->skater_games(5) == std::vector<int>{2});
        const TrickSet hawk = none->skater_set(0, 1, &notes);
        const auto holds = [&](const TrickSet& set, const char* name) {
            return std::any_of(set.specials.begin(), set.specials.end(), [&](const TrickSet::Special& s) { return s.trick == name; }) || std::find(set.combos.begin(), set.combos.end(), name) != set.combos.end();
        };
        CHECK(hawk.specials[0] == (TrickSet::Special{"Right,Down+Grab", "the 900"}) && holds(hawk, "kickflip mctwist") && holds(hawk, "540 board varial") && holds(hawk, "360 flip to mute"));
        CHECK(holds(hawk, "finger flip") && holds(all->skater_set(0, 1), "fingerflip") && !notes.empty());
        CHECK(holds(none->skater_set(17, 1), "neckbreak grind") && holds(none->skater_set(18, 1), "ho ho handplant") && none->list_id(none->block(none->skater_set(10, 1))).empty());
        CHECK(none->list_id(none->block(hawk)).size() == 8 && none->list_id(none->block(hawk)) != all->list_id(all->block(hawk)));
    }
    std::filesystem::remove_all(alone, ec);
}

// The update notice's rules (core/update_check.hpp): what is a version, which is newer, and which redirect is believed
void test_update_check() {
    namespace up = thpsource2::update;
    const std::string repo = "https://github.com/afcurtis/THPSource2";
    // versions: a v, one to four numbers; anything else is no version
    CHECK(up::parse_version("v0.8") && up::parse_version("V1.2.3") && up::parse_version("0.10") && up::parse_version("7") && up::parse_version("1.2.3.4"));
    CHECK(!up::parse_version("") && !up::parse_version("v") && !up::parse_version("v.") && !up::parse_version("0.") && !up::parse_version(".8") && !up::parse_version("0..8"));
    CHECK(!up::parse_version("v0.8-rc1") && !up::parse_version("v0.8 ") && !up::parse_version("vv0.8") && !up::parse_version("1.2.3.4.5") && !up::parse_version("0.x") &&
          !up::parse_version("1234567") && !up::parse_version("-1") && !up::parse_version("v0.8/../x"));
    CHECK(*up::parse_version("v0.8") == *up::parse_version("0.8.0") && !(*up::parse_version("v0.8") == *up::parse_version("0.8.1")));
    // newer is numeric, part by part: 0.10 is after 0.9, never before
    CHECK(up::is_newer("v0.8", "v0.7") && up::is_newer("v0.10", "v0.9") && up::is_newer("v1.0", "v0.99") && up::is_newer("v0.7.1", "v0.7") && up::is_newer("v0.7.0.1", "v0.7"));
    CHECK(!up::is_newer("v0.7", "v0.7") && !up::is_newer("v0.7.0", "v0.7") && !up::is_newer("v0.6", "v0.7") && !up::is_newer("v0.9", "v0.10"));
    CHECK(!up::is_newer("nightly", "v0.7") && !up::is_newer("v0.8", "dev") && !up::is_newer("", "") && !up::is_newer("v0.8-beta", "v0.7"));
    // the redirect: this repository's release page, a version for a tag, nothing else is believed
    CHECK(up::tag_from_redirect(repo + "/releases/tag/v0.8", repo) == std::optional<std::string>("v0.8"));
    CHECK(up::tag_from_redirect(repo + "/releases/tag/v0.8\r\n", repo) == std::optional<std::string>("v0.8"));   // as curl's write-out and the pipe leave it
    CHECK(up::tag_from_redirect("https://GitHub.com/AFCurtis/thpsource2/releases/tag/v1.0.2", repo) == std::optional<std::string>("v1.0.2"));   // GitHub's own capitals
    CHECK(up::tag_from_redirect(repo + "/releases/tag/v0.8", repo + "/") == std::optional<std::string>("v0.8"));
    CHECK(!up::tag_from_redirect("", repo) && !up::tag_from_redirect(repo + "/releases", repo) && !up::tag_from_redirect(repo + "/releases/latest", repo) &&
          !up::tag_from_redirect(repo + "/releases/tag/", repo) && !up::tag_from_redirect(repo + "/releases/tag/v0.8-rc1", repo) &&
          !up::tag_from_redirect(repo + "/releases/tag/v0.8/extra", repo) && !up::tag_from_redirect(repo + "/releases/tag/v0.8%20x", repo) &&
          !up::tag_from_redirect(repo + "/releases/tag/v0.8?x=1", repo) && !up::tag_from_redirect(repo + "/releases/tag/nightly", repo));
    CHECK(!up::tag_from_redirect("https://github.com/someone/else/releases/tag/v9.9", repo) && !up::tag_from_redirect("https://evil.example/afcurtis/THPSource2/releases/tag/v9.9", repo) &&
          !up::tag_from_redirect(repo + "-fork/releases/tag/v9.9", repo) && !up::tag_from_redirect("http://github.com/afcurtis/THPSource2/releases/tag/v9.9", repo));
    CHECK(!up::tag_from_redirect(repo + "/releases/tag/v0.8", ""));
}


// The change log: a release's Markdown as lines, the shipped log, GitHub's list over it, and what counts as missed
void test_change_log() {
    namespace up = thpsource2::update;
    using Kind = up::LogLine::Kind;
    const std::vector<up::LogLine> lines = up::log_lines("# THPSource2 v1.2.1\r\n\r\nSmall fixes. No game files are included. You still need your own copy of THPS2 for PC.\r\n\r\n---\r\n\r\n"
                                                         "## \xf0\x9f\x94\xa7 Fixes\r\n\r\n- **One** `x`\r\n  - Under it\r\n* Two\r\n");
    CHECK(lines.size() == 5);
    CHECK(lines.size() == 5 && lines[0].kind == Kind::Text && lines[0].text.starts_with("Small fixes.") && lines[1].kind == Kind::Heading && lines[1].text == "Fixes" &&
          lines[2].kind == Kind::Bullet && lines[2].text == "One x" && lines[2].indent == 0 && lines[3].text == "Under it" && lines[3].indent == 1 && lines[4].text == "Two");
    const std::vector<up::LogLine> between = up::log_lines("All in one game. No game files are included. You still need your own copy of THPS2 for PC. Discs are optional.\n");
    CHECK(between.size() == 1 && between[0].text == "All in one game. Discs are optional.");
    CHECK(up::log_lines("").empty() && up::log_lines("---\n\n***").empty());
    const std::vector<up::LogEntry> bundled = up::bundled_log();
    CHECK(bundled.size() >= 12 && bundled.back().tag == "v0.7");
    for (std::size_t k = 0; k < bundled.size(); ++k) {
        CHECK(!bundled[k].lines.empty() && bundled[k].date.size() == 10 && (k == 0 || up::is_newer(bundled[k - 1].tag, bundled[k].tag)));
    }
    const std::vector<up::LogEntry> online = up::parse_release_list(
        R"([{"tag_name":"v9.1","published_at":"2027-01-02T03:04:05Z","draft":false,"prerelease":false,"body":"- New"},{"tag_name":"v9.2","draft":true,"body":"x"},)"
        R"({"tag_name":"v9.3","prerelease":true},{"tag_name":"v9.4-rc1"},{"tag_name":"v0.7","published_at":"2026-11-23T00:00:00Z","body":"- Edited"}])");
    CHECK(online.size() == 2 && online[0].tag == "v9.1" && online[0].date == "2027-01-02" && online[0].lines.size() == 1);
    CHECK(up::parse_release_list("").empty() && up::parse_release_list("{}").empty() && up::parse_release_list("[1,").empty() && up::parse_release_list(R"([1,"x",{}])").empty());
    const std::vector<up::LogEntry> merged = up::merge_log(bundled, online);
    CHECK(merged.size() == bundled.size() + 1 && merged.front().tag == "v9.1" && merged.back().lines.size() == 1 && merged.back().lines[0].text == "Edited");
    CHECK(up::releases_between(merged, "v1.0.0", "v1.2.1") == 3 && up::releases_between(merged, "v1.2.1", "v1.2.1") == 0);
    CHECK(up::was_updated("v1.2.1", "v1.2.2", true) && !up::was_updated("v1.2.2", "v1.2.2", true) && !up::was_updated("v1.3", "v1.2.2", true));
    CHECK(up::was_updated("", "v1.2.2", true) && !up::was_updated("", "v1.2.2", false));   // from a launcher that did not write it; a first run
    CHECK(up::list_url("https://github.com/afcurtis/THPSource2/") == "https://api.github.com/repos/afcurtis/THPSource2/releases?per_page=50" && up::list_url("http://x/y").empty());
}

// The release the update installs: the GitHub API's answer, the notes made plain, the checksum file, the addresses and the script
void test_update_release() {
    namespace up = thpsource2::update;
    const std::string repo = "https://github.com/afcurtis/THPSource2";
    const std::string json =
        R"({"url":"https://api.github.com/repos/afcurtis/THPSource2/releases/1","tag_name":"v0.8","draft":false,"author":{"login":"afcurtis","body":"not this"},)"
        R"("body":"## What's new\r\n\r\n* **Faster** menus — see [the README](https://example.com/x#y)\r\n* `OT_X` is gone 😀\r\n\r\n\r\n\r\nThanks é","assets":[)"
        R"({"name":"thpsource2-win64.zip.sha256","size":87},{"name":"thpsource2-win64.zip","size":8156075,"browser_download_url":"https://evil.example/x.zip"}]})";
    const std::optional<up::Release> release = up::parse_release(json, "v0.8", up::kWindowsPackageName);
    CHECK(release && release->tag == "v0.8" && release->zip_size == 8156075);
    CHECK(release && release->notes == "What's new\n\n- Faster menus - see the README\n- OT_X is gone\n\nThanks \xc3\xa9");
    CHECK(!up::parse_release(json, "v0.9") && !up::parse_release("", "v0.8") && !up::parse_release("[]", "v0.8") && !up::parse_release(R"({"tag_name":"v0.8"} x)", "v0.8") &&
          !up::parse_release(R"({"tag_name":"v0.8","body":"unterminated)", "v0.8") && !up::parse_release(R"({"tag_name":"v0.8","body":"\q"})", "v0.8"));
    const std::optional<up::Release> bare = up::parse_release(R"({"tag_name":"v0.8"})", "v0.8");   // no notes, no assets: still the release
    CHECK(bare && bare->notes.empty() && bare->zip_size == 0);
    CHECK(!up::parse_release(std::string(300, '[') + std::string(300, ']'), "v0.8"));   // nested too deep to be a release
    CHECK(up::plain_notes("# One\n## Two\ntext\r\n> quoted\n![shot](a.png) and [a](b) [c](d)\n+ plus\n  * indented").find("](") == std::string::npos);
    CHECK(up::plain_notes("a\n\n\n\n\nb") == "a\n\nb" && up::plain_notes("\n\n") .empty() && up::plain_notes("**bold** __x__ ~~y~~") == "bold x y");
    CHECK(up::plain_notes(std::string(500, 'x') + "\n" + std::string(500, 'y'), 600) == std::string(500, 'x') + "\n...");
    const std::string hash = "73c05042bb96cff977a5e53fd953bcfb91d453de906293ae87add109f7ef82da";
    CHECK(up::checksum_from_file(hash + "  thpsource2-win64.zip\n", up::kWindowsPackageName) == std::optional<std::string>(hash));
    CHECK(up::checksum_from_file(hash + " *thpsource2-win64.zip\r\n", up::kWindowsPackageName) == std::optional<std::string>(hash));
    CHECK(up::checksum_from_file("73C05042BB96CFF977A5E53FD953BCFB91D453DE906293AE87ADD109F7EF82DA  thpsource2-win64.zip", up::kWindowsPackageName) == std::optional<std::string>(hash));
    CHECK(!up::checksum_from_file(hash + "  other.zip\n", up::kWindowsPackageName) && !up::checksum_from_file(hash.substr(1) + "  thpsource2-win64.zip", up::kWindowsPackageName) &&
          !up::checksum_from_file("zz" + hash.substr(2) + "  thpsource2-win64.zip", up::kWindowsPackageName) && !up::checksum_from_file(hash + "thpsource2-win64.zip", up::kWindowsPackageName) &&
          !up::checksum_from_file("", up::kWindowsPackageName));
    CHECK(up::api_url(repo, "v0.8") == "https://api.github.com/repos/afcurtis/THPSource2/releases/tags/v0.8" && up::api_url("http://elsewhere/x/y", "v0.8").empty());
    CHECK(up::asset_url(repo + "/", "v0.8", up::kWindowsPackageName) == repo + "/releases/download/v0.8/thpsource2-win64.zip");
    const std::string script = up::apply_script("v0.8");
    CHECK(script.find("@TAG@") == std::string::npos && script.find("@PACKAGE@") == std::string::npos && script.find("updated to v0.8") != std::string::npos && script.find("thpsource2-win64.zip") != std::string::npos);
    CHECK(script.find("Build /MIR") != std::string::npos && script.find("Licenses /MIR") != std::string::npos && script.find("failed.txt") != std::string::npos);
    // the player's folders are named only in the comment that promises to leave them alone, and only Build and Licenses are mirrored
    CHECK(script.find("Saves", script.find("Saves") + 1) == std::string::npos && script.find("Mods", script.find("Mods") + 1) == std::string::npos);
    std::size_t mirrors = 0;
    for (std::size_t at = script.find("/MIR"); at != std::string::npos; at = script.find("/MIR", at + 1)) {
        ++mirrors;
    }
    CHECK(mirrors == 2 && script.find("\r\n") != std::string::npos && script.find("\n") == script.find("\r\n") + 1);
    // Linux: its own package (the size read from its asset, its own checksum line) and a /bin/sh updater with the same promises
    const std::string linux_json = R"({"tag_name":"v0.8","assets":[{"name":"thpsource2-win64.zip","size":8156075},{"name":"thpsource2-linux-x86_64.tar.gz","size":9000001}]})";
    const std::optional<up::Release> linux_release = up::parse_release(linux_json, "v0.8", up::kLinuxPackageName);
    CHECK(linux_release && linux_release->zip_size == 9000001);
    CHECK(up::checksum_from_file(hash + "  thpsource2-linux-x86_64.tar.gz\n", up::kLinuxPackageName) == std::optional<std::string>(hash));
#ifndef _WIN32
    CHECK(std::string(up::kPackageName) == up::kLinuxPackageName && std::string(up::kChecksumName) == std::string(up::kLinuxPackageName) + ".sha256" &&
          std::string(up::kScriptName) == "apply.sh" && std::string(up::kPackageFolder) == "thpsource2-linux-x86_64");
#endif
    const std::string shell = up::apply_shell_script("v0.8");
    CHECK(shell.rfind("#!/bin/sh\n", 0) == 0 && shell.find("\r") == std::string::npos && shell.find('@') == std::string::npos);
    CHECK(shell.find("updated to v0.8") != std::string::npos && shell.find("unpack/thpsource2-linux-x86_64") != std::string::npos &&
          shell.find("thpsource2-linux-x86_64.tar.gz") != std::string::npos && shell.find("failed.txt") != std::string::npos);
    CHECK(shell.find("replace Build\n") != std::string::npos && shell.find("replace Licenses\n") != std::string::npos && shell.find("kill -0") != std::string::npos);
    CHECK(shell.find("Saves", shell.find("Saves") + 1) == std::string::npos && shell.find("Mods", shell.find("Mods") + 1) == std::string::npos &&
          shell.find("Config", shell.find("Config") + 1) == std::string::npos && shell.find("Screenshots", shell.find("Screenshots") + 1) == std::string::npos);
}

// The trophies (launcher/trophy_table.hpp, launcher/trophies.hpp; plans trophies.md T1): the table, every rule kind below, at and above its target, the log, what is given for past play
void test_trophies(const fs::path& scratch, const char* tricks_bin, const char* imported) {
    namespace tr = opentony::trophies;
    namespace st = opentony::stats;
    namespace sc = opentony::scores;
    namespace ls = opentony::runtime::level_set;
    namespace t4 = opentony::runtime::thps4;
    const auto at = [](const char* id) {
        const int k = tr::find(id);
        if (k < 0) {
            std::fprintf(stderr, "test_trophies: no trophy %s\n", id);
            ++g_failures;
        }
        return static_cast<std::size_t>(std::max(k, 0));
    };

    {   // the table
        std::set<std::string> ids, names;
        for (const tr::Trophy& t : tr::kRows) {
            ids.insert(t.id);
            names.insert(t.name);
            const std::string id = t.id;
            CHECK(id.find('\t') == std::string::npos && id.rfind(t.set == tr::Set::Skater ? "sk." : t.set == tr::Set::Thps1 ? "t1." : t.set == tr::Set::Thps2 ? "t2." : t.set == tr::Set::Thps3 ? "t3." : "t4.", 0) == 0);
            CHECK((t.grade == tr::Grade::Platinum) == (t.rule.kind == tr::Kind::WholeSet) && t.rule.target > 0 && std::string(t.words).back() == '.');
        }
        CHECK(tr::kCount == 198 && ids.size() == tr::kCount && names.size() == tr::kCount && tr::find("sk.nothing") == -1);
        CHECK(tr::grade_counts(tr::Set::Skater) == (std::array{32, 30, 6, 1}) && tr::grade_counts(tr::Set::Thps1) == (std::array{12, 13, 4, 1}));
        CHECK(tr::grade_counts(tr::Set::Thps2) == (std::array{12, 18, 5, 1}) && tr::grade_counts(tr::Set::Thps3) == (std::array{12, 12, 4, 1}));
        CHECK(tr::grade_counts(tr::Set::Thps4) == (std::array{14, 15, 4, 1}));
        const tr::World world;
        for (std::size_t k = 0; k < tr::kCount; ++k) {   // every THPS1 and THPS2 gap is on its level's list
            if (!world.gaps_known(k) && tr::kRows[k].rule.kind != tr::Kind::GapId) {
                std::fprintf(stderr, "test_trophies: %s names a gap its level does not have\n", tr::kRows[k].id);
                ++g_failures;
            }
        }
    }

    // an import made up here: two gaps a level at least, the ones the table names among them; THPS4's goals with HORSE, a contest and pros' goals on every level
    tr::Import discs;
    discs.gaps3 = {{0x80, 0xfffe, 0, "A HEADER"}};
    discs.gaps4 = {{0x80, 0xfffe, 0, "A HEADER"}, {0x33, 101, 1, "A GOAL'S"}, {0x1017, 1002, 200, "A SPINE"}};
    for (const tr::Trophy& t : tr::kRows) {
        if (t.rule.kind == tr::Kind::GapId) {
            (t.set == tr::Set::Thps3 ? discs.gaps3 : discs.gaps4).push_back({0x13, static_cast<std::uint16_t>(t.rule.number), 100, "GAP " + std::to_string(t.rule.number)});
        }
    }
    for (int k = 0; k < 9; ++k) {
        discs.gaps4.push_back({0x13, static_cast<std::uint16_t>(9001 + k), 100, "BIG " + std::to_string(k)});
    }
    discs.goals3 = true;
    discs.goals4.levels.resize(t4::kLevels);
    for (std::size_t l = 0; l + 1 < t4::kLevels; ++l) {
        for (t4::Goal& g : discs.goals4.levels[l].goals) {
            g.type = t4::kCount;
        }
        discs.goals4.levels[l].goals[l == 1 ? 6 : 7].type = t4::kHorse;
        discs.goals4.levels[l].goals[l == 0 ? 25 : 24].type = t4::kContest;
        discs.goals4.levels[l].goals[21].skater = static_cast<std::int32_t>(l);
        discs.goals4.levels[l].goals[20].skater = -2;   // after a pro's goal, nobody's own
    }

    std::int64_t next_id = 1;
    const auto visit = [&next_id](int level, int skater, const char* date = "2026-12-01 12:00:00") {
        st::Visit v;
        v.id = next_id++;
        v.date = date;
        v.mode = "career";
        v.level = level;
        v.skater = skater;
        v.millis = 1000;
        return v;
    };
    const auto run = [](sc::Mode mode, int level, int skater, std::int64_t score, const char* date = "2026-12-01 12:00:00") {
        sc::Record r;
        r.date = date;
        r.mode = mode;
        r.level = level;
        r.skater = skater;
        r.score = score;
        return r;
    };
    const auto value = [&](const char* id, const tr::Sources& from) { return tr::build_world(discs, from).progress(at(id)); };
    // the trophy is met with `enough` and not with `short_of`; and laid over an empty World as the visit in play, the same
    const auto by_visits = [&](const char* id, const std::vector<st::Visit>& short_of, const std::vector<st::Visit>& enough) {
        tr::Sources a, b;
        a.visits = short_of;
        b.visits = enough;
        const bool right = !value(id, a).met && value(id, b).met;
        tr::Sources before = b;
        const st::Visit last = before.visits.back();
        before.visits.pop_back();
        tr::World world = tr::build_world(discs, before);
        const auto now = world.facts(last);
        const bool live = now && world.with(at(id), *now).met && world.with(at(id), *now).value == value(id, b).value && (world.progress(at(id)).met || world.with(at(id), *now).date == last.date);
        if (!right || !live) {
            std::fprintf(stderr, "test_trophies: %s: files %d, live %d\n", id, right ? 1 : 0, live ? 1 : 0);
            ++g_failures;
        }
    };
    const auto by_runs = [&](const char* id, const std::vector<sc::Record>& short_of, const std::vector<sc::Record>& enough) {
        tr::Sources a, b;
        a.runs = short_of;
        b.runs = enough;
        if (value(id, a).met || !value(id, b).met) {
            std::fprintf(stderr, "test_trophies: %s by its runs\n", id);
            ++g_failures;
        }
    };
    const auto with_count = [&](int level, int skater, const char* key, std::int64_t n) {
        st::Visit v = visit(level, skater);
        v.counters[key] = n;
        return v;
    };
    const auto with_record = [&](const char* key, std::int64_t n) {
        st::Visit v = visit(0, 0);
        v.records = {{key, n, ""}};
        return v;
    };
    const auto with_tricks = [&](int level, int skater, std::vector<st::Trick> tricks) {
        st::Visit v = visit(level, skater);
        v.tricks = std::move(tricks);
        return v;
    };
    const auto with_gaps = [&](int level, int skater, const std::vector<std::string>& gaps) {
        st::Visit v = visit(level, skater);
        for (const std::string& gap : gaps) {
            v.records.push_back({"gap", 1, gap});
        }
        return v;
    };
    const auto with_goals = [&](int level, int skater, const std::vector<int>& goals) {
        st::Visit v = visit(level, skater);
        for (const int goal : goals) {
            v.records.push_back({"goal", 1000, std::to_string(goal) + ". A goal"});
        }
        return v;
    };

    {   // visits, sums, records
        by_visits("sk.textbook", {with_count(0, 0, "perfect", 600), with_count(1, 0, "perfect", 399)}, {with_count(0, 0, "perfect", 600), with_count(1, 0, "perfect", 400)});
        by_visits("sk.both_ways", {with_count(0, 1, "switch", 99), with_count(0, 0, "switch", 500)}, {with_count(0, 1, "switch", 101)});
        for (const auto& [id, key, target] : {std::tuple{"sk.run_on", "longest_line", 10}, {"sk.show_off", "line_specials", 2}, {"sk.connect_four", "line_gaps", 4}, {"sk.no_repeats", "line_distinct", 12},
                                              {"sk.so_close", "bailed_line", 12}, {"sk.slow_burn", "longest_grind_ms", 3000}, {"sk.wheelie_good", "longest_manual_ms", 8000},
                                              {"sk.end_of_the_line", "longest_grind_dist", 14550}, {"sk.low_orbit", "highest_air", 1746}, {"sk.knees_of_steel", "biggest_drop", 2328},
                                              {"sk.squeaky_clean", "longest_clean_ms", 180000}, {"sk.linked_up", "best_combo", 10000}}) {
            by_visits(id, {with_record(key, target - 1), with_record(key, target - 1)}, {with_record(key, target)});
            by_visits(id, {}, {with_record(key, target + 1)});
        }
    }
    {   // a goal got with a cheat on is in the career's save like any other: it counts only when a visit without a cheat has it too
        tr::Sources from;
        from.career.of(0).merge(0, (1u << 4) | (1u << 8), 0, 0);
        CHECK(value("t2.barrel_of_laughs", from).met && value("t2.directors_cut", from).value == 1);
        st::Visit cheat = with_goals(0, 0, {4});
        cheat.cheat = true;
        from.visits = {cheat};
        CHECK(!value("t2.barrel_of_laughs", from).met && value("t2.directors_cut", from).value == 1);
        from.visits = {with_goals(0, 1, {5}), cheat, with_goals(0, 0, {8})};
        CHECK(!value("t2.barrel_of_laughs", from).met);
        from.career.of(1).merge(0, 1u << 4, 0, 0);   // another skater's, got before the visits were kept
        CHECK(value("t2.barrel_of_laughs", from).met);
        tr::Sources again;
        again.career.of(0).merge(0, 1u << 4, 0, 0);
        again.visits = {with_goals(0, 0, {4}), cheat};
        CHECK(value("t2.barrel_of_laughs", again).met);
        again.visits = {cheat};   // a checked career file (no goal in it was got with a cheat on): got again, it counts
        CHECK(!value("t2.barrel_of_laughs", again).met);
        again.career.set_checked();
        CHECK(value("t2.barrel_of_laughs", again).met);
    }
    {   // tricks: the name with its marks, stance and short forms; whose, where; a special is not the ordinary trick of its name
        by_visits("sk.nine_hundred", {with_tricks(0, 0, {{"{the 900}", 9, 0, 0, 0}}), with_tricks(0, 1, {{"{THE 900}", 9, 0, 0, 0}}), with_tricks(0, 0, {{"the 900", 9, 0, 0, 0}})},
                  {with_tricks(0, 0, {{"{the 900}", 9, 0, 0, 0}}), with_tricks(5, 0, {{"{THE 900}", 1, 0, 0, 0}})});
        by_visits("sk.cab_fare", {with_tricks(0, 2, {{"{fs 540}", 4, 0, 0, 0}})}, {with_tricks(0, 2, {{"{FS 540}", 5, 0, 0, 0}})});
        by_visits("sk.city_bird", {with_tricks(0, 3, {{"{ghetto bird}", 1, 0, 0, 0}})}, {with_tricks(3, 3, {{"{ghetto bird}", 1, 0, 0, 0}})});
        by_visits("sk.the_boss", {with_tricks(0, 9, {{"{triple heelflip}", 1, 0, 0, 0}}), with_tricks(0, 9, {{"{hardflip late flip}", 1, 0, 0, 0}})},
                  {with_tricks(0, 9, {{"{triple heelflip}", 2, 0, 0, 0}, {"{hardflip late flip}", 1, 0, 0, 0}})});
        by_visits("sk.at_ease", {with_tricks(0, 18, {{"{double splits}", 5, 0, 0, 0}})}, {with_tricks(0, 18, {{"{double splits}", 1, 0, 0, 0}}), with_tricks(2, 18, {{"{ho ho handplant}", 1, 0, 0, 0}})});
        by_visits("sk.off_the_wall", {with_tricks(0, 0, {{"Wall Ride", 200, 0, 0, 0}, {"WALLIE", 49, 0, 0, 0}, {"kickflip", 90, 0, 0, 0}})},
                  {with_tricks(0, 0, {{"Wall Ride", 200, 0, 0, 0}, {"WALLIE", 50, 0, 0, 0}})});
        by_visits("sk.lip_service", {with_tricks(0, 0, {{"nosestall", 49, 0, 0, 0}})}, {with_tricks(0, 0, {{"nosestall", 49, 0, 0, 0}, {"{ho ho handplant}", 2, 0, 0, 0}})});
        std::vector<st::Trick> ordinary, special, grinds;
        for (int k = 0; k < 44; ++k) {
            ordinary.push_back({"trick " + std::to_string(k), 1, 0, 0, 0});
            special.push_back({"{special " + std::to_string(k) + "}", 1, 0, 0, 0});
        }
        for (const char* name : st::kGrindNames) {
            grinds.push_back({name, 1, 0, 0, 0});
        }
        std::vector<st::Trick> same = ordinary;   // case, stance, specials, gaps, bonuses and a bailed trick add none
        same.insert(same.end(), {{"TRICK 1", 1, 0, 0, 0}, {"BS trick 2", 1, 0, 0, 0}, {"{fs overturn}", 1, 0, 0, 0}, {"[A GAP]", 1, 0, 0, 0}, {"BIG DROP", 1, 0, 0, 0}, {"never landed", 0, 0, 3, 1}});
        by_visits("sk.vocabulary", {with_tricks(0, 0, same)}, {with_tricks(0, 0, same), with_tricks(0, 0, {{"trick 44", 1, 0, 0, 0}, {"trick 45", 1, 0, 0, 0}})});
        by_visits("sk.secret_menu", {with_tricks(0, 0, {special.begin(), special.begin() + 24})}, {with_tricks(0, 0, {special.begin(), special.begin() + 25})});
        by_visits("sk.grind_school", {with_tricks(0, 0, {grinds.begin() + 1, grinds.end()}), with_tricks(0, 0, same)}, {with_tricks(0, 0, {grinds.begin() + 1, grinds.end()}), with_tricks(0, 0, {grinds[0]})});
    }
    {   // days, hours, skaters, levels
        std::vector<st::Visit> days, pros, levels;
        for (int k = 0; k < 10; ++k) {
            days.push_back(visit(0, 0, ("2026-12-" + std::to_string(10 + k) + " 12:00:00").c_str()));
            levels.push_back(visit(k, 0));
        }
        for (int k = 0; k < 13; ++k) {
            pros.push_back(visit(0, k));
            pros.back().millis = 60000;
        }
        std::vector<st::Visit> nine = days, twelve = pros, one_short = levels;
        nine.back().date = "2026-12-10 23:00:00";
        twelve.back().millis = 59999;
        one_short.back().level = 3;
        by_visits("sk.regular", nine, days);
        by_visits("sk.roll_call", twelve, pros);
        by_visits("t2.road_trip", one_short, levels);
        by_visits("sk.midnight", {visit(0, 0, "2026-12-01 23:59:59"), visit(0, 0, "2026-12-01 04:00:00")}, {visit(0, 0, "2026-12-01 03:59:59")});
        tr::Sources from;
        from.visits = one_short;
        const std::vector<tr::Part> missing = tr::build_world(discs, from).missing(at("t2.road_trip"));
        CHECK(missing.size() == 1 && missing[0].level == 9);
        from.visits = {twelve.begin(), twelve.end() - 1};
        CHECK(tr::build_world(discs, from).missing(at("sk.roll_call")).size() == 1 && tr::build_world(discs, from).missing(at("sk.roll_call"))[0].skater == 12);
    }
    {   // runs, combos, speed runs, medals
        const auto speed = [&](sc::Mode mode, int level, std::int64_t ms) {
            sc::Record r = run(mode, level, 0, 1);
            r.time_ms = ms;
            return r;
        };
        const auto contest = [&](int level, const char* medal) {
            sc::Record r = run(sc::Mode::Competition, level, 0, 1);
            r.medal = medal;
            return r;
        };
        by_runs("sk.on_the_board", {run(sc::Mode::Single, 0, 0, 49999), run(sc::Mode::SpeedRun, 0, 0, 90000), run(sc::Mode::Combo, 0, 0, 90000), run(sc::Mode::Single, sc::kCustomParkLevel, 0, 90000), run(sc::Mode::Single, sc::kParkFirst, 0, 90000)},
                {run(sc::Mode::Career, 0, 0, 50000)});
        by_runs("t2.sunset_session", {run(sc::Mode::Single, 4, 0, 399999), run(sc::Mode::Single, 3, 0, 900000)}, {run(sc::Mode::Single, 4, 0, 400001)});
        by_runs("t1.where_it_began", {run(sc::Mode::Single, 14, 0, 199999)}, {run(sc::Mode::Single, 12, 0, 200000)});   // (row 12 is THPS1's Warehouse)
        by_runs("sk.self_made", {run(sc::Mode::Single, 0, 13, 99999), run(sc::Mode::Single, 0, 12, 200000), run(sc::Mode::Single, 0, 17, 200000)}, {run(sc::Mode::Single, 0, 15, 100000)});
        by_runs("sk.combination_lock", {run(sc::Mode::Combo, 0, 0, 49999), run(sc::Mode::Single, 0, 0, 90000)}, {run(sc::Mode::Combo, 0, 0, 50000)});
        by_runs("sk.against_the_clock", {run(sc::Mode::Single, 0, 0, 1)}, {speed(sc::Mode::SpeedRun, 0, 500000)});
        by_runs("t2.hangar_time", {speed(sc::Mode::SpeedRunCash, 0, 240000), speed(sc::Mode::SpeedRun, 0, 100000), speed(sc::Mode::SpeedRunCash, 1, 100000)}, {speed(sc::Mode::SpeedRunCash, 0, 239999)});
        by_runs("t2.five_star", {speed(sc::Mode::SpeedRunCash, 0, 1), speed(sc::Mode::SpeedRunCash, 1, 1), speed(sc::Mode::SpeedRunCash, 3, 1), speed(sc::Mode::SpeedRunCash, 4, 1), speed(sc::Mode::SpeedRun, 6, 1)},
                {speed(sc::Mode::SpeedRunCash, 0, 1), speed(sc::Mode::SpeedRunCash, 1, 1), speed(sc::Mode::SpeedRunCash, 3, 1), speed(sc::Mode::SpeedRunCash, 4, 1), speed(sc::Mode::SpeedRunCash, 6, 1)});
        by_runs("t1.windy_city", {contest(17, "none"), contest(20, "gold")}, {contest(17, "bronze")});
        by_runs("t2.vive_la_planche", {contest(2, "silver")}, {contest(2, "gold")});
        by_runs("t2.medal_detector", {contest(2, "gold"), contest(5, "gold"), contest(7, "silver"), contest(0, "gold")}, {contest(2, "gold"), contest(5, "gold"), contest(7, "gold")});
        tr::Sources career;   // the same medals out of the saves
        career.career.of(4).merge(2, 0x400, 0, 0);
        career.career.of(5).merge(5, 0x400, 0, 0);
        career.runs = {contest(7, "gold")};
        CHECK(value("t2.medal_detector", career).met && value("t2.vive_la_planche", career).skater == 4 && value("t2.vive_la_planche", career).date.empty() && !value("t2.by_the_horns", career).date.empty());
        for (int row = 0; row < 7; ++row) {
            CHECK(!value("t4.seven_wonders", career).met);
            career.career4.of(row).merge(row, row == 0 ? 1u << 28 | 1u << 29 | 1u << 30 : 1u << 24, 0);   // a contest's goal is got with gold
        }
        CHECK(value("t4.seven_wonders", career).value == (t4::medal_got(1u << 28 | 1u << 29 | 1u << 30) == 3 ? 7 : 6));
    }
    {   // gaps: a level's own, whose, an imported one by its id, how many (never one on no list, nor THPS4's goals' and spine gaps), every one of a level
        by_visits("t1.flying_leap", {with_gaps(15, 0, {"[THE FLYING LEAP]"}), with_gaps(16, 0, {"[NOT THERE]"})}, {with_gaps(16, 0, {"[THE FLYING LEAP]"})});
        by_visits("sk.boombox", {with_gaps(4, 0, {"[MUSKA'S GAP]"})}, {with_tricks(4, 8, {{"[Muska's Gap]", 1, 0, 0, 0}})});
        by_visits("t2.key_master", {with_gaps(5, 0, {"[VAN SECRET AREA KEY]"})}, {with_gaps(5, 0, {"[VAN SECRET AREA KEY]"}), with_gaps(5, 3, {"[RAIL SECRET AREA KEY]"})});
        by_visits("t3.rush_hour", {with_gaps(24, 0, {"[GAP 2562]"}), with_gaps(23, 0, {"[GAP 1051]"})}, {with_gaps(24, 0, {"[GAP 1051]"})});
        by_visits("t4.small_world", {with_gaps(39, 0, {"[BIG 0]", "[BIG 1]", "[BIG 2]", "[BIG 3]", "[BIG 4]", "[BIG 5]", "[BIG 6]", "[big 6]", "[BIG 60]"})},
                  {with_gaps(39, 0, {"[BIG 0]", "[BIG 1]", "[BIG 2]", "[BIG 3]", "[BIG 4]", "[BIG 5]", "[BIG 6]"}), with_gaps(39, 0, {"[BIG 6]", "[BIG 7]"})});
        std::vector<std::string> burnside(st::kGapNames[20], st::kGapNames[20] + st::kLevelGapTotals[20]);
        by_visits("t1.local_knowledge", {with_gaps(20, 0, {burnside.begin() + 1, burnside.end()})}, {with_gaps(20, 0, {burnside.begin() + 1, burnside.end()}), with_gaps(20, 5, {burnside[0]})});
        std::vector<std::string> skatepark(st::kGapNames[9], st::kGapNames[9] + 49);
        by_visits("sk.mind_the_gap", {with_gaps(9, 0, skatepark), with_gaps(32, 0, {"[A SPINE]", "[A GOAL'S]"})}, {with_gaps(9, 0, skatepark), with_gaps(8, 0, {"[HELI GRIND]"})});
        tr::Sources saves;   // the original game's saves: a gap nobody is named for
        saves.saved.gaps[8] = {0x1ff, 0, 0};
        CHECK(value("t2.the_chopper", saves).met && value("t2.the_chopper", saves).skater == -1 && value("t2.the_chopper", saves).date.empty());
    }
    {   // goals, by the visits, Arcade's career and the original game's saves, nothing twice
        by_visits("t2.barrel_of_laughs", {with_goals(0, 0, {3, 5}), with_goals(1, 0, {4})}, {with_goals(0, 0, {4})});
        by_visits("t1.language", {}, {with_gaps(14, 0, {"[HOLY SHI...]"})});
        by_visits("t1.boxed_in", {with_goals(14, 0, {6, 9})}, {with_goals(12, 0, {3})});
        by_visits("t4.party_planner", {with_goals(32, 0, {2})}, {with_goals(32, 0, {3})});
        st::Visit old = visit(0, 0);
        old.records = {{"goal", -1, "barrel hunt"}};   // a line with no number: by its words
        by_visits("t2.barrel_of_laughs", {}, {old});
        tr::Sources from;
        from.visits = {with_goals(0, 0, {9}), with_goals(0, 1, {9}), with_goals(0, 1, {9})};
        from.career.of(1).merge(0, 0x3ff, 0, 0);
        from.career.of(2).merge(0, 0x200, 0, 0);
        CHECK(value("t2.team_rider", from).value == 3);
        from.saved.masks[5][0] = 0x3ff;
        CHECK(value("t2.team_rider", from).value == 4 && !value("t2.team_rider", from).met);
        from.saved.masks[16][0] = 0x3ff;   // (a skater the game never offers)
        CHECK(!value("t2.team_rider", from).met);
        from.visits.push_back(with_goals(0, 23, {9}));
        CHECK(value("t2.team_rider", from).met);
        // a career is one skater's, wherever each goal is from
        CHECK(value("t2.turning_pro", from).value == 10);
        for (const int level : {1, 3, 4, 6}) {
            from.career.of(1).merge(level, level == 6 ? 0x3fe : 0x3ff, 0, 0);
            from.career.of(2).merge(level, 0x3ff, 0, 0);
        }
        CHECK(value("t2.turning_pro", from).value == 49 && !value("t2.turning_pro", from).met);
        const std::vector<tr::Part> to_go = tr::build_world(discs, from).missing(at("t2.turning_pro"));
        CHECK(to_go.size() == 1 && to_go[0].level == 6 && to_go[0].skater == 1 && to_go[0].goal == 0);
        CHECK(value("t2.directors_cut", from).met && value("t2.sick_note", from).met);
        from.visits.push_back(with_goals(6, 1, {0}));
        CHECK(value("t2.turning_pro", from).met && value("t2.turning_pro", from).value == 50);
        // THPS4's
        tr::Sources four;
        for (int row = 0; row < 7; ++row) {
            CHECK(!value("t4.horse_whisperer", four).met);
            four.career4.of(row).merge(row, (1u << (row == 1 ? 6 : 7)) | 1u << 20 | (row < 4 ? 1u << 21 : 0u), 0);
        }
        CHECK(value("t4.horse_whisperer", four).met && value("t4.friends_in_high_places", four).value == 4);
        four.career4.of(20).merge(4, 1u << 21, 0);
        CHECK(value("t4.friends_in_high_places", four).met && !value("t4.freelancer", four).met && value("t4.nothing_left", four).value == 0);
        four.career4.of(3).merge(0, 0x0fffffff, 0);
        four.career4.of(3).merge(1, 0x000fffff, 0);
        CHECK(value("t4.freelancer", four).value == 28 + 20 + 3 && value("t4.freelancer", four).skater == 3 && value("t4.nothing_left", four).value == 1);
    }
    {   // the right moves and the wrong ones: only what a visit or a run got with them, and one skater's
        const auto moved = [](st::Visit v, int rules) {
            if (rules != 0) {
                v.counters["rules"] = rules;
            }
            return v;
        };
        const std::vector<int> ten = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, six = {0, 1, 2, 3, 4, 5};
        const auto career = [&](std::initializer_list<int> levels, const std::vector<int>& goals, int rules, int skater) {
            std::vector<st::Visit> out;
            for (const int level : levels) {
                out.push_back(moved(with_goals(level, skater, goals), rules));
            }
            return out;
        };
        const auto last = [](std::vector<st::Visit> visits, const st::Visit& v) {   // the last one in another way
            visits.back() = v;
            return visits;
        };
        struct Case {
            const char* id;
            std::vector<st::Visit> enough;
            int right, wrong;
        };
        for (const Case& c : {Case{"t1.no_manual", career({14, 15, 16, 18, 19, 21}, six, 1, 2), 1, 0}, Case{"t1.back_to_the_future", career({14, 15, 16, 18, 19, 21}, six, 4, 2), 4, 3},
                              Case{"t2.manual_labour", career({0, 1, 3, 4, 6}, ten, 0, 2), 0, 9}, Case{"t3.revert_to_type", career({23, 24, 26, 27, 29}, ten, 3, 2), 3, 4}}) {
            const st::Visit& end = c.enough.back();
            std::vector<int> most = end.level < 23 && end.level >= 14 ? six : ten;
            most.pop_back();
            by_visits(c.id, last(c.enough, moved(with_goals(end.level, 2, end.level < 23 && end.level >= 14 ? six : ten), c.wrong)), c.enough);   // the wrong moves
            by_visits(c.id, last(c.enough, moved(with_goals(end.level, 2, most), c.right)), c.enough);                                           // a goal short
            by_visits(c.id, last(c.enough, moved(with_goals(end.level, 3, ten), c.right)), c.enough);                                            // another skater
        }
        std::vector<int> all28(28), five(5), four(4);
        std::iota(all28.begin(), all28.end(), 0);
        std::iota(five.begin(), five.end(), 0);
        std::iota(four.begin(), four.end(), 0);
        std::vector<int> sixteen(all28.begin(), all28.begin() + 16), fifteen(all28.begin(), all28.begin() + 15);
        std::vector<st::Visit> book = career({32, 33, 34}, all28, 4, 2);
        std::vector<st::Visit> short_book = book;
        book.push_back(moved(with_goals(35, 2, sixteen), 4));
        short_book.push_back(moved(with_goals(35, 2, fifteen), 4));
        short_book.push_back(moved(with_goals(35, 2, sixteen), 0));
        by_visits("t4.by_the_book", short_book, book);
        by_visits("t4.wrong_decade", {moved(with_goals(32, 2, ten), 1), moved(with_goals(33, 2, four), 1), moved(with_goals(33, 2, five), 4)},
                  {moved(with_goals(32, 2, ten), 1), moved(with_goals(33, 2, five), 1)});
        tr::Sources saved;   // a save does not say with which moves
        for (const int level : {0, 1, 3, 4, 6}) {
            saved.career.of(1).merge(level, 0x3ff, 0, 0);
        }
        CHECK(value("t2.turning_pro", saved).met && value("t2.manual_labour", saved).value == 0);
        saved.visits = {moved(with_goals(0, 1, {4}), 0), moved(with_goals(0, 1, {5}), 3)};
        const std::vector<tr::Part> to_go = tr::build_world(discs, saved).missing(at("t2.manual_labour"));
        CHECK(value("t2.manual_labour", saved).value == 1 && to_go.size() == 49 && to_go[0].skater == 1);

        // a big combo with each: a visit's or the score file's
        const auto combo = [&](int rules, std::int64_t n) { return moved(with_record("best_combo", n), rules); };
        by_visits("sk.time_traveller", {combo(0, 100000), combo(1, 100000), combo(3, 100000), combo(4, 99999), combo(9, 900000)},
                  {combo(0, 100000), combo(1, 100000), combo(3, 100000), combo(4, 100000)});
        std::vector<sc::Record> runs(4, run(sc::Mode::Combo, 0, 0, 100000));
        runs[1].rules = "thps1";
        runs[2].rules = "thps3";
        std::vector<sc::Record> other = runs;
        runs[3].rules = "thps4";
        other[3].rules = "custom";
        by_runs("sk.time_traveller", other, runs);
        tr::Sources three;
        three.runs = other;
        const std::vector<tr::Part> left = tr::build_world(discs, three).missing(at("sk.time_traveller"));
        CHECK(left.size() == 1 && left[0].name == "THPS4 moveset");
    }
    {   // zero stats: the same done with any is nothing
        const auto zero = [](st::Visit v) {
            v.counters["zero_stats"] = 1;
            return v;
        };
        by_visits("sk.zero_hero", {with_record("best_combo", 90000), zero(with_record("best_combo", 49999))}, {zero(with_record("best_combo", 50000))});
        by_visits("sk.gravity_wins", {with_count(0, 0, "bails", 90), zero(with_count(0, 0, "bails", 24))}, {zero(with_count(0, 0, "bails", 24)), zero(with_count(3, 1, "bails", 1))});
        by_visits("t2.humble_beginnings", {zero(with_goals(0, 1, {0, 1, 2, 3, 4, 5, 6, 7, 8})), with_goals(0, 1, {9}), zero(with_goals(0, 2, {9}))},
                  {zero(with_goals(0, 1, {0, 1, 2, 3, 4, 5, 6, 7, 8})), zero(with_goals(0, 1, {9}))});
        const std::vector<std::string> many(st::kGapNames[9], st::kGapNames[9] + 25), most(many.begin(), many.end() - 1);
        by_visits("sk.small_gap", {zero(with_gaps(9, 0, most)), with_gaps(9, 0, many)}, {with_gaps(9, 0, many), zero(with_gaps(9, 0, most)), zero(with_gaps(9, 0, {many.back()}))});
        const auto with_none = [](sc::Record r, const char* medal = "") {
            r.zero_stats = true;
            r.medal = medal;
            return r;
        };
        const auto medal = [&](int level, const char* what, bool none) {
            sc::Record r = with_none(run(sc::Mode::Competition, level, 0, 1), what);
            r.zero_stats = none;
            return r;
        };
        by_runs("sk.bare_minimum", {run(sc::Mode::Single, 0, 0, 900000), with_none(run(sc::Mode::Single, 0, 0, 99999))}, {with_none(run(sc::Mode::Career, 0, 0, 100000))});
        by_runs("sk.something_from_nothing", {run(sc::Mode::Single, 0, 0, 900000), with_none(run(sc::Mode::Single, 0, 0, 199999))}, {with_none(run(sc::Mode::Single, 0, 0, 200000))});
        by_runs("sk.zero_hero", {run(sc::Mode::Combo, 0, 0, 90000)}, {with_none(run(sc::Mode::Combo, 0, 0, 50000))});
        by_runs("sk.participation", {medal(2, "gold", false), medal(2, "none", true), medal(0, "gold", true)}, {medal(28, "bronze", true)});
        by_runs("t2.natural_talent", {medal(2, "gold", true), medal(5, "gold", true), medal(7, "gold", false), medal(7, "silver", true)}, {medal(2, "gold", true), medal(5, "gold", true), medal(7, "gold", true)});
        // the score file's column: there and back, a file from before it, a line without it as it was
        const fs::path file = scratch / "zero_scores.tsv";
        fs::remove(file);
        const sc::Record plain = run(sc::Mode::Single, 0, 0, 5000);
        std::ofstream(file, std::ios::binary) << "# THPSource2 scores v2\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\tset\trules\n";
        CHECK(sc::format_line(plain).find("\t\t\t\t") == std::string::npos && sc::append(file, plain) && sc::append(file, with_none(plain)) && sc::append(file, plain));
        const sc::File back = sc::load(file);
        CHECK(back.bad_lines == 0 && back.records.size() == 3 && !back.records[0].zero_stats && back.records[1].zero_stats && back.records[1].rules.empty() && !back.records[2].zero_stats);
    }
    {   // what counts for nothing, and the order: a cheat, a park; the first time by date, whatever the file's order
        tr::Sources from;
        from.visits = {visit(0, 0), visit(sc::kCustomParkLevel, 0)};
        from.visits[0].cheat = true;
        CHECK(tr::reconcile(tr::build_world(discs, from), {}).empty());
        from.visits = {visit(3, 5, "2026-12-09 10:00:00"), visit(1, 2, "2026-12-03 10:00:00"), visit(0, 0, "")};
        from.runs = {run(sc::Mode::Combo, 6, 7, 260000, "2026-12-08 10:00:00"), run(sc::Mode::Combo, 4, 8, 120000, "2026-12-04 10:00:00")};
        const tr::World world = tr::build_world(discs, from);
        const tr::Progress six = world.progress(at("sk.six_figures")), quarter = world.progress(at("sk.quarter_pounder"));
        CHECK(six.date == "2026-12-04 10:00:00" && six.level == 4 && six.skater == 8 && six.value == 260000 && quarter.date == "2026-12-08 10:00:00" && quarter.share() == 1.0);
        CHECK(!world.progress(at("sk.one_breath")).met && world.progress(at("sk.one_breath")).share() == 0.52 && world.progress(at("sk.one_breath")).date.empty());

        // given once, written, read back, not given again
        const fs::path file = scratch / "trophies.tsv";
        fs::remove(file);
        CHECK(tr::load_log(file).missing);
        const std::vector<tr::Entry> given = tr::reconcile(world, tr::load_log(file));
        CHECK(given.size() == 4 && given[0].trophy == tr::find("sk.linked_up") && given[0].how == tr::How::Past && tr::append_log(file, given));
        CHECK(read_file(file).rfind("# THPSource2 trophies v1\nsk.linked_up\t2026-12-04 10:00:00\tpast\t4\t8\n", 0) == 0);
        const tr::Log log = tr::load_log(file);
        CHECK(log.entries.size() == 4 && log.passed_over == 0 && tr::reconcile(world, log).empty() && tr::append_log(file, {}));
        // a line cut short, an id of a later version, a second line of an id: passed over and kept; a last line with no end gets one
        std::ofstream(file, std::ios::binary | std::ios::app) << "zz.later\t2027-01-01 10:00:00\tplay\t1\t2\nrubbish\nsk.six_figures\t2030-01-01 10:00:00\tplay\t1\t2\r\nsk.run_on\t\tplay\t\t";
        CHECK(tr::append_log(file, {{tr::find("sk.regular"), "2026-12-20 10:00:00", tr::How::Play, -1, 24}}));
        const tr::Log again = tr::load_log(file);
        CHECK(again.entries.size() == 6 && again.passed_over == 2 && again.find(at("sk.six_figures"))->level == 4 && again.find(at("sk.run_on"))->date.empty() && again.find(at("sk.run_on"))->level == -1);
        CHECK(again.entries.back().skater == 24 && again.entries.back().how == tr::How::Play && read_file(file).find("zz.later") != std::string::npos);
    }
    {   // the platinum: with every other trophy of its set in the log, once; the sets that are not there give nothing
        tr::Log log;
        std::size_t last = 0;
        for (std::size_t k = 0; k < tr::kCount; ++k) {
            if (tr::kRows[k].set == tr::Set::Thps3 && tr::kRows[k].grade != tr::Grade::Platinum) {
                log.entries.push_back({static_cast<int>(k), "2026-12-05 10:00:00", tr::How::Play, 23, 1});
                last = k;
            }
        }
        const tr::World world(discs), bare;
        const std::vector<tr::Entry> due = tr::platinums_due(world, log, tr::How::Play);
        CHECK(due.size() == 1 && due[0].trophy == tr::find("t3.thps3_platinum") && due[0].date == "2026-12-05 10:00:00" && due[0].how == tr::How::Play && tr::reconcile(world, log).size() == 1);
        CHECK(tr::platinums_due(bare, log, tr::How::Play).empty());
        log.entries.pop_back();
        const tr::Progress p = tr::progress(at("t3.thps3_platinum"), world, log);
        CHECK(last == at("t3.world_tour") && !p.met && p.value == 27 && p.target == 28 && tr::reconcile(world, log).empty());
        // the last trophy and its platinum in one go
        tr::Sources from;
        for (int level = 23; level < 32; ++level) {
            from.visits.push_back(visit(level, 0, "2026-12-07 10:00:00"));
        }
        const std::vector<tr::Entry> both = tr::reconcile(tr::build_world(discs, from), log);
        CHECK(both.size() == 2 && both.back().trophy == tr::find("t3.thps3_platinum") && both.back().date == "2026-12-07 10:00:00");
        CHECK(world.there(tr::Set::Thps3) && world.there(tr::Set::Thps4) && !bare.there(tr::Set::Thps3) && !bare.there(tr::Set::Thps4) && bare.there(tr::Set::Thps1));
        for (const tr::Entry& e : tr::reconcile(tr::build_world({}, from), {})) {
            CHECK(tr::kRows[static_cast<std::size_t>(e.trophy)].set == tr::Set::Skater);
        }
        CHECK(!tr::load_import(scratch / "none", true, true, false).there(tr::Set::Thps3));
    }
    {   // the words: every token gone, the units, the stand-in, the imported gap's name; the numbers
        for (std::size_t k = 0; k < tr::kCount; ++k) {
            for (const st::Units units : {st::Units::metric, st::Units::imperial}) {
                CHECK(tr::words(k, discs, units).find_first_of("{}") == std::string::npos && tr::words(k, {}, units).find_first_of("{}") == std::string::npos);
            }
        }
        const auto imperial = st::Units::imperial;
        CHECK(tr::words(at("sk.end_of_the_line"), {}) == "Grind 50 metres without leaving the rail." && tr::words(at("sk.end_of_the_line"), {}, imperial) == "Grind 164 feet without leaving the rail.");
        CHECK(tr::words(at("sk.marathon"), {}) == "Skate 42.195 kilometres in all." && tr::words(at("sk.marathon"), {}, imperial) == "Skate 26.2 miles in all.");
        CHECK(tr::words(at("t3.rush_hour"), discs) == "Los Angeles: land \"Gap 1051\"." && tr::words(at("t4.making_a_splash"), discs) == "London: do a Rocket Air over the fountain.");
        tr::Import tricks = discs;
        tricks.disc_tricks = true;
        CHECK(tr::words(at("t4.making_a_splash"), tricks) == "London: do a Cannonball over the fountain.");
        CHECK(tr::value_text(at("sk.seven_figures"), 612291) == "612,291" && tr::value_text(at("sk.rail_baron"), 4400) == "4.4 s" && tr::value_text(at("sk.end_of_the_line"), 14550) == "50.0 m");
        CHECK(tr::value_text(at("t2.cash_in_hand"), 59303) == "$59,303" && tr::value_text(at("t2.hangar_time"), 240000) == "4:00.00" && tr::value_text(at("t2.hangar_time"), 0) == "-");
        CHECK(tr::counted(at("sk.filibuster")) && tr::counted(at("sk.skater_platinum")) && !tr::counted(at("t1.under_the_bridge")) && !tr::counted(at("t2.hangar_time")) && !tr::counted(at("sk.midnight")));
    }

    // with the game's TRICKS.BIN: every special the table names is one, by its name there; enough of each to land
    std::string error;
    const auto catalog = tricks_bin != nullptr ? TrickCatalog::load(tricks_bin, error) : std::nullopt;
    if (!catalog) {
        std::printf("launcher_core_test: no TRICKS.BIN, the trophies' specials are not checked\n");
    } else {
        std::size_t specials = 0, ordinary = 0;
        for (const TrickInfo& t : catalog->tricks()) {
            ++(t.special ? specials : ordinary);
        }
        CHECK(specials >= 25 && ordinary >= 45);
        for (const tr::Trophy& t : tr::kRows) {
            const bool tricks = t.rule.kind == tr::Kind::Trick || t.rule.kind == tr::Kind::EachTrick || t.rule.kind == tr::Kind::InOneVisit;
            for (std::size_t k = 0; tricks && k < t.rule.names.size() && t.rule.names[k] != nullptr; ++k) {
                const std::string wanted = t.rule.names[k];
                const auto found = std::find_if(catalog->tricks().begin(), catalog->tricks().end(), [&](const TrickInfo& c) {
                    return c.special && (st::catalog_matches(c.name, wanted) || st::catalog_matches(wanted, c.name));
                });
                if (found == catalog->tricks().end()) {
                    std::fprintf(stderr, "test_trophies: %s: no special \"%s\" in TRICKS.BIN\n", t.id, wanted.c_str());
                    ++g_failures;
                } else {   // landed under that name, with and without a stance
                    for (const char* stance : {"", "BS ", "FS "}) {
                        tr::World world;
                        st::Visit v = visit(3, t.rule.skater);
                        v.level = t.rule.levels == tr::kAnyLevel ? 3 : std::countr_zero(t.rule.levels);
                        v.tricks = {{"{" + std::string(stance) + found->name + "}", 100, 0, 0, 0}};
                        world.add(*world.facts(v));
                        CHECK(world.progress(static_cast<std::size_t>(&t - tr::kRows)).value > 0);
                    }
                }
            }
        }
    }
    // with a real import: every gap id the table names is a counted gap of its disc
    const fs::path root = imported != nullptr ? imported : "";
    const tr::Import real = tr::load_import(root, true, true, true);
    if (!real.there(tr::Set::Thps3) || !real.there(tr::Set::Thps4)) {
        std::printf("launcher_core_test: no imported THPS3 and THPS4, the trophies' imported gaps are not checked\n");
        return;
    }
    const tr::World world(real);
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        CHECK(world.gaps_known(k));
    }
}

}  // namespace

// The Split Screen (docs/LAUNCHER.md "Split Screen"): its settings round-trip, the defaults (Free Skate, top / bottom, Two Minutes, HORSE, player two on Controller 2
// with the right-hand keys), the environment of a Split Screen launch and of every other launch (all three variables empty), the device clash and the key set's text
// The Trophies page's contents (core/trophy_board.hpp; plans trophies.md T5): the counts, the rows by filter and order, the ones nearly there, what is new, an opened row's words
void test_trophy_board() {
    namespace tr = opentony::trophies;
    namespace st = opentony::stats;
    const auto at = [](const char* id) { return static_cast<std::size_t>(std::max(tr::find(id), 0)); };
    const auto place = [](const std::vector<std::size_t>& rows, std::size_t k) { return std::find(rows.begin(), rows.end(), k) - rows.begin(); };
    st::Visit v;
    v.id = 1;
    v.date = "2026-12-01 12:00:00";
    v.level = 14;
    v.skater = 0;
    v.millis = 60000;
    v.counters = {{"bails", 60}, {"switch", 5000}, {"perfect", 499}};
    v.records = {{"longest_line", 19, ""}};
    tr::World world;
    world.add(*world.facts(v));
    tr::Log log;
    log.entries = {{static_cast<int>(at("sk.linked_up")), "2026-12-01 10:00:00", tr::How::Past, 4, 0},
                   {static_cast<int>(at("sk.combination_lock")), "", tr::How::Past, -1, -1},
                   {static_cast<int>(at("sk.one_breath")), "2026-12-02 10:00:00", tr::How::Play, 0, 0},
                   {static_cast<int>(at("t3.timber")), "2026-12-03 10:00:00", tr::How::Past, 29, 0}};   // its disc is not there
    const tr::Board board(world, log, 1);

    CHECK(board.there(tr::Set::Thps2) && !board.there(tr::Set::Thps3));
    CHECK(board.count(tr::Set::Skater).got == 3 && board.count(tr::Set::Skater).of == 69 && board.count().got == 3 && board.count().of == 135);
    CHECK(board.count(tr::Grade::Bronze).got == 2 && board.count(tr::Grade::Gold).got == 1 && board.count(tr::Grade::Platinum).of == 3);
    CHECK(!board[at("sk.linked_up")].fresh && board[at("sk.combination_lock")].fresh && board.fresh([](const auto&, const auto&) { return true; }) == 2);
    CHECK(board.fresh_past(tr::Grade::Bronze) == 1 && board.fresh_past(tr::Grade::Gold) == 0);
    CHECK(tr::Board::platinum(tr::Set::Thps2) == at("t2.thps2_platinum") && board[at("sk.skater_platinum")].progress.value == 3);

    // the platinum is not a row; earned by the records alone is not earned until it is logged
    const auto all = board.rows(tr::Set::Skater, tr::Show::All, tr::Order::List);
    CHECK(all.size() == 68 && all.front() == at("sk.linked_up"));
    CHECK(board.rows(tr::Set::Skater, tr::Show::Earned, tr::Order::List).size() == 3 && board.rows(tr::Set::Skater, tr::Show::ToEarn, tr::Order::List).size() == 65);
    CHECK(board.rows(tr::Set::Thps1, tr::Show::Earned, tr::Order::List).empty());
    const auto newest = board.rows(tr::Set::Skater, tr::Show::All, tr::Order::Newest);
    CHECK(newest[0] == at("sk.one_breath") && newest[1] == at("sk.linked_up") && newest[2] == at("sk.combination_lock") && newest[3] == at("sk.six_figures"));
    const auto grades = board.rows(tr::Set::Skater, tr::Show::All, tr::Order::Grade);
    CHECK(tr::kRows[grades[0]].grade == tr::Grade::Gold && grades[0] == at("sk.one_breath") && tr::kRows[grades.back()].grade == tr::Grade::Bronze);
    const auto closest = board.rows(tr::Set::Skater, tr::Show::All, tr::Order::Closest);
    CHECK(place(closest, at("sk.filibuster")) < place(closest, at("sk.road_rash")) && place(closest, at("sk.road_rash")) < place(closest, at("sk.textbook")) &&
          place(closest, at("sk.linked_up")) >= 65);
    const auto near = board.nearly(tr::Set::Skater);   // 19 / 20 and what the visit met, but 499 / 1,000 is under half
    CHECK(near.size() == 3 && place(near, at("sk.textbook")) == 3 && board.nearly(tr::Set::Thps2).empty());

    CHECK(tr::how_far(at("sk.filibuster"), board[at("sk.filibuster")].progress, st::Units::metric) == "19 / 20");
    tr::Progress p;
    p.value = 2;
    p.target = 3;
    CHECK(tr::how_far(at("t2.vive_la_planche"), p, st::Units::metric) == "Best: silver" && tr::how_far(at("t2.barrel_of_laughs"), {}, st::Units::metric).empty());
    p.value = 245460;
    CHECK(tr::how_far(at("t2.hangar_time"), p, st::Units::metric) == "Best: 4:05.46");
    CHECK(tr::level_of(at("t2.vive_la_planche"), world.import()) == 2 && tr::level_of(at("t2.road_trip"), world.import()) == -1 && tr::level_of(at("sk.linked_up"), world.import()) == -1);
    CHECK(tr::how_to(at("sk.linked_up")).empty() && tr::how_to(at("sk.zero_hero")).find("deck bonus off") != std::string::npos);
    CHECK(tr::how_to(at("t1.back_to_the_future")).find("to THPS4.") != std::string::npos && tr::how_to(at("t4.wrong_decade")).find("no speed runs") != std::string::npos);
    CHECK(tr::skater_of(at("sk.the_leap")) == 12 && tr::skater_of(at("sk.roll_call")) == -1 && tr::skater_of(at("sk.linked_up")) == -1);
    CHECK(tr::score_board(at("sk.linked_up")) == tr::ScoreBoard::Combos && tr::score_board(at("t2.road_trip")) == tr::ScoreBoard::None);

    // a session's trophies: those logged after the run began, in play (not the past play given with them)
    CHECK((tr::earned_in_play(log, 0) == std::vector<std::string>{tr::kRows[at("sk.one_breath")].name}) && tr::earned_in_play(log, 3).empty() && tr::earned_in_play(log, 9).empty());
    CHECK(tr::earned_in_play(log, -1).size() == 1);

    Settings seen;   // [Launcher] TrophiesSeen
    seen.trophies_seen = 38;
    IniFile ini;
    write_settings(ini, seen);
    CHECK(read_settings(ini).trophies_seen == 38 && read_settings(IniFile::parse("[Launcher]\nTrophiesSeen=-4\n")).trophies_seen == 0);

    const auto levels = tr::to_go(at("t1.grand_tour"), world);
    CHECK(levels.size() == 8 && levels[0].level == 15 && levels[0].text == "School");
    const auto pros = tr::to_go(at("sk.roll_call"), world);
    CHECK(pros.size() == 12 && pros[0].skater == 1 && pros[0].text == "Bob Burnquist");
    const auto career = tr::to_go(at("t2.turning_pro"), world);   // a line a level, its goals in the tip
    CHECK(career.size() == 5 && career[0].text == "The Hangar: 10 goals" && career[0].level == 0 && career[0].tip.find("Barrel Hunt") != std::string::npos);
}

void test_split_screen() {
    const auto env_of = [](const Settings& s, const char* name) {
        for (const auto& [key, text] : launch_environment(s, "")) {
            if (key == name) {
                return text;
            }
        }
        return std::string("<absent>");
    };
    const Settings d = default_settings();
    CHECK(d.split_mode == 0 && d.split_time == 1 && d.split_word == "HORSE" && d.player_one_device == 0 && d.player_two_device == 0);
    CHECK(d.split_players[0].skater == 0 && d.split_players[1].skater == 1 && d.split_players[0].handicap == 0);
    CHECK(kSplitModeValues[0] == 4 && kSplitModeValues[1] == 5 && kSplitModeValues[2] == 8 && kSplitModeValues[3] == 9 && kSplitModeValues[kSplitHorse] == 7);
    CHECK(!split_mode_timed(0) && split_mode_timed(1) && split_mode_timed(2) && split_mode_timed(3) && !split_mode_timed(kSplitHorse));
    // every launch that is not a Split Screen sets the three empty, so nothing leaks into the next run
    for (const char* name : {"OT_SPLIT_SCREEN", "OT_P1_INPUT", "OT_P2_INPUT"}) {
        CHECK(env_of(d, name).empty());
        Settings quick = d;
        quick.quick_start = true;
        CHECK(env_of(quick, name).empty());
    }
    // a Split Screen launch: Free Skate by default, side by side, the level and player one through the quick start's variables, no Quick Start mode, stats or weather
    Settings s = d;
    s.split_start = true;
    s.split_level = 6;
    s.split_players[0] = SplitPlayer{3, 1, "", -2};
    s.split_players[1] = SplitPlayer{5, 0, "", -5};
    s.quick_mode = 1;   // a Quick Start's own choices do not reach it
    s.time_of_day = 2;
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=4,layout=side,p2=5:0,hcap=-2:-5");
    CHECK(env_of(s, "OT_QUICK_START") == "6,3" && env_of(s, "OT_QUICK_LOOK") == "1" && env_of(s, "OT_QUICK_MODE").empty() && env_of(s, "OT_MAX_STATS").empty());
    CHECK(env_of(s, "OT_LEVEL_SET").empty() && env_of(d, "OT_LEVEL_SET").empty());
    {   // THPS1's levels (plans thps1.md T4): ids 14..22, played as THPS1's rows in the THPS1 set; an old file's 10 and 12 are THPS1's Downhill Jam and Warehouse
        Settings t = s;
        t.split_level = 16;
        CHECK(env_of(t, "OT_QUICK_START") == "2,3" && env_of(t, "OT_LEVEL_SET") == "thps1");
        CHECK(split_level_id(10) == 19 && split_level_id(12) == 14 && split_level_id(13) == 0 && split_level_id(22) == 22 && split_level_id(11) == 17);
        CHECK(std::string(split_level_name(17)) == "THPS1 Skatepark Chicago" && std::string(split_level_name(3)) == "NY City");
        CHECK(split_level_index(22) == 18 && kSplitLevelIds[static_cast<std::size_t>(split_level_index(9))] == 9);
        for (std::size_t k = 0; k < kSplitLevelIds.size(); ++k) {
            CHECK(kSplitLevelIds[k] != 10 && kSplitLevelIds[k] != 12);
        }
    }
    {   // THPS3's and THPS4's (plans THPS3+4.md L5): ids 23 + row and 32 + row, listed only when imported, played in their set
        Settings t = s;
        t.split_level = 25;
        t.split_start = true;
        CHECK(env_of(t, "OT_QUICK_START") == "2,3" && env_of(t, "OT_LEVEL_SET") == "thps3");
        t.split_level = 39;
        CHECK(env_of(t, "OT_QUICK_START") == "7,3" && env_of(t, "OT_LEVEL_SET") == "thps4");
        CHECK(split_level_id(23) == 23 && split_level_id(39) == 39 && split_level_id(40) == 0 && split_level_set(31) == 2 && split_level_set(32) == 3);
        CHECK(std::string(split_level_name(23)) == "THPS3 Foundry" && std::string(split_level_name(32)) == "THPS4 College");
        CHECK(split_level_list(false, false).ids.size() == kSplitLevelIds.size() && split_level_list(true, false).ids.size() == kSplitLevelIds.size() + 9);
        const SplitLevelList both = split_level_list(true, true);
        CHECK(both.ids.size() == kSplitLevelIds.size() + 17 && both.ids.back() == 39 && both.names.size() == both.ids.size());
    }
    CHECK(env_of(s, "OT_ATMOSPHERE").rfind("hour=12.5,", 0) == 0);   // the home page's time of day reaches it (2026-12-07)
    s.weather = 2;
    CHECK(env_of(s, "OT_ATMOSPHERE").find(",weather=rain,") != std::string::npos);
    s.time_of_day = 0;
    s.weather = 0;
    CHECK(env_of(s, "OT_ATMOSPHERE").rfind("hour=own,weather=clear,", 0) == 0);
    {
        Settings shuffled = s;
        shuffled.shuffle_time_of_day = true;
        shuffled.shuffle_weather = true;
        bool varied = false;
        for (std::uint32_t seed = 1; seed < 40; ++seed) {
            Settings one = shuffled;
            shuffle_atmosphere(one, seed);
            CHECK(one.time_of_day >= 0 && one.time_of_day < static_cast<int>(kTimeOfDayNames.size()));
            CHECK(one.weather >= 1 && one.weather < static_cast<int>(kWeatherNames.size()));   // never the level's default
            CHECK(one.split_level == shuffled.split_level && one.quick_skater == shuffled.quick_skater);   // only the pair
            varied = varied || one.time_of_day != 0;
        }
        CHECK(varied);
        Settings kept = s;
        shuffle_atmosphere(kept, 7);   // no box ticked: nothing changes
        CHECK(kept.time_of_day == 0 && kept.weather == 0);
    }
    CHECK(env_of(s, "OT_P1_INPUT") == "keyboard+pad1" && env_of(s, "OT_P2_INPUT") == "pad2");
    // the rules: a time for Trick Attack, Graffiti and Tag; the word for Horse; side by side; player two's trick set
    s.split_mode = 2;
    s.split_time = 3;
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=8,layout=side,p2=5:0,hcap=-2:-5,time=10");
    s.split_mode = kSplitHorse;
    s.split_word = "Skate";
    s.split_tricks = std::string(106, 'f');
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=7,layout=side,p2=5:0,hcap=-2:-5,word=SKATE,tricks=" + std::string(106, 'f'));
    // the new modes (SS5, SS6): their own word, with a time limit
    s.split_tricks.clear();
    s.split_mode = kSplitFirstNew;
    s.split_time = 0;
    CHECK(kSplitModeNames[kSplitFirstNew] == std::string("Combo Duel") && split_mode_timed(kSplitFirstNew) && split_mode_timed(kSplitFirstNew + 1));
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=combo,layout=side,p2=5:0,hcap=-2:-5,time=1");
    s.split_mode = kSplitFirstNew + 1;
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=gaps,layout=side,p2=5:0,hcap=-2:-5,time=1,gates=1");   // Show the gaps: on to begin with
    s.split_show_gaps = false;
    CHECK(env_of(s, "OT_SPLIT_SCREEN") == "mode=gaps,layout=side,p2=5:0,hcap=-2:-5,time=1");
    s.split_show_gaps = true;
    // the devices: player one on the keyboard only, player two on the second key set
    s.player_one_device = 1;
    s.player_two_device = kPlayerTwoKeyboard;
    CHECK(env_of(s, "OT_P1_INPUT") == "keyboard");
    CHECK(env_of(s, "OT_P2_INPUT") == "keys:50,48,4b,4d,47,4f,49,51,4a,4e,c8,d0,cb,cd");
    CHECK(split_device_clash(s).empty());
    s.player_one_device = 3;   // Controller 2
    s.player_two_device = 0;   // Controller 2
    CHECK(!split_device_clash(s).empty());
    s.player_two_device = 1;
    CHECK(split_device_clash(s).empty() && env_of(s, "OT_P1_INPUT") == "pad2" && env_of(s, "OT_P2_INPUT") == "pad1");
    s.player_one_device = 0;   // Keyboard and Controller 1
    CHECK(!split_device_clash(s).empty());
    // the key set's text and its reverse; a broken text keeps the fallback
    KeySet keys = default_player_two_keys();
    keys[0] = {0x39, 0x1c, 0};
    CHECK(key_set_from_text(key_set_text(keys), KeySet{}) == keys);
    CHECK(key_set_text(keys).rfind("39+1c,48,", 0) == 0);
    CHECK(key_set_from_text("50,48", keys) == keys && key_set_from_text("zz,48,4b,4d,47,4f,49,51,4a,4e,c8,d0,cb,cd", keys) == keys);
    CHECK(normalize_horse_word("sk8") == "HORSE" && normalize_horse_word("pig") == "PIG" && normalize_horse_word("") == "HORSE" && normalize_horse_word("abcdefghijk") == "HORSE");
    // round trip through the file
    Settings r = d;
    r.split_mode = 3;
    r.split_level = 9;
    r.split_shuffle_level = true;
    r.split_time = 2;
    r.split_word = "PIG";
    r.split_show_gaps = false;
    r.split_time_of_day = 4;
    r.split_weather = 2;
    r.split_shuffle_weather = true;
    r.split_players[0] = SplitPlayer{2, 1, "Mine", -3};
    r.split_players[1] = SplitPlayer{19, 3, "", -7};
    r.split_players[1].match_tricks = false;
    r.player_one_device = 2;
    r.player_two_device = 2;
    r.player_two_keys = keys;
    r.split_start = true;   // never stored
    IniFile ini;
    write_settings(ini, r);
    const Settings back = read_settings(ini);
    CHECK(back.split_mode == 3 && back.split_level == 9 && back.split_shuffle_level && back.split_time == 2 && back.split_word == "PIG" && !back.split_show_gaps);
    CHECK(back.split_time_of_day == 4 && back.split_weather == 2 && back.split_shuffle_weather && !back.split_shuffle_time_of_day && back.time_of_day == 0);
    CHECK(back.split_players[0].skater == 2 && back.split_players[0].look == 1 && back.split_players[0].trick_set == "Mine" && back.split_players[0].handicap == -3);
    CHECK(back.split_players[1].skater == 19 && back.split_players[1].look == 3 && back.split_players[1].handicap == -7);
    CHECK(back.split_players[0].match_tricks && !back.split_players[1].match_tricks);
    CHECK(back.player_one_device == 2 && back.player_two_device == 2 && back.player_two_keys == keys && !back.split_start);
    // out of range values fall back: a custom skater, a handicap past either end (stats start at max: never above 0), a mode past the list
    ini.set_int("SplitScreen", "P2Skater", 14);
    ini.set_int("SplitScreen", "P1Handicap", 9);
    ini.set_int("SplitScreen", "P2Handicap", -9);
    ini.set_int("SplitScreen", "Mode", 9);
    const Settings clamped = read_settings(ini);
    CHECK(clamped.split_players[1].skater == 1 && clamped.split_players[0].handicap == 0 && clamped.split_players[1].handicap == kHandicapMin && clamped.split_mode == 6);
}

// The Split Screen's rounds (src/launcher/split_rounds.hpp): the line the game writes and the card's words, and the Gap Hunt's counter on made-up trick stacks
void test_split_rounds() {
    namespace sr = opentony::splitrounds;
    sr::Round r{"combo", 3, 12345, 9800, 1};
    CHECK(sr::line_of(r) == "round combo 3 12345 9800 1");
    sr::Round back;
    CHECK(sr::parse_line(sr::line_of(r), back) && back.mode == "combo" && back.level == 3 && back.p1 == 12345 && back.p2 == 9800 && back.winner == 1);
    CHECK(!sr::parse_line("round 5 0 1 2 3", back) && !sr::parse_line("visit 5 0 1 2 1", back) && !sr::parse_line("round 5 0 1", back));
    CHECK(sr::round_text(r) == "Player 1 wins, 12,345 to 9,800" && sr::mode_name("combo") == "Combo Duel" && sr::mode_name("8") == "Graffiti");
    CHECK(sr::round_text(sr::Round{"9", 0, -1, -1, 2}) == "Player 2 wins" && sr::round_text(sr::Round{"gaps", 0, 3, 3, 0}) == "A draw, 3 gaps to 3");
    CHECK(sr::grouped(0) == "0" && sr::grouped(999) == "999" && sr::grouped(1000) == "1,000" && sr::grouped(1234567) == "1,234,567");
    const std::vector<sr::Round> rounds = sr::parse_text("round 5 0 10 20 2\r\nround 5 0 30 20 1\r\ngarbage\r\nround 5 0 30 30 0\r\nround 5 0 1");
    CHECK(rounds.size() == 3 && sr::tally_text(rounds) == "3 rounds: Player 1 won 1, Player 2 won 1" && sr::tally_text({r}).empty());
    // the Gap Hunt: a line with two gaps lands whole (the stack still in memory), one is landed again, a bailed line's gap is lost, a landing read from the
    // copy of the poll before (the stack already begun again), a new round (the counts start over)
    using Entry = sr::GapCounter::Entry;
    std::vector<Entry> stack;
    const auto read = [&stack](std::uint32_t k) { return k < stack.size() ? stack[k] : Entry{}; };
    sr::GapCounter gaps;
    gaps.poll(0, 0, 0, read);
    stack = {{false, "Kickflip"}, {true, "[Big Ollie]"}, {true, "[Rail Hop]"}};
    gaps.poll(0, 0, 3, read);
    CHECK(gaps.found() == 0);
    gaps.poll(3, 0, 0, read);   // landed: the stack's count is 0 but its entries still read
    CHECK(gaps.found() == 2);
    stack = {{true, "[Big Ollie]"}};
    gaps.poll(3, 0, 1, read);
    gaps.poll(4, 0, 0, read);
    CHECK(gaps.found() == 2);   // the same gap again
    stack = {{true, "[Long Grind]"}};
    gaps.poll(4, 0, 1, read);
    stack.clear();
    gaps.poll(4, 1, 0, read);   // bailed
    CHECK(gaps.found() == 2);
    stack = {{true, "[Transfer]"}, {false, "Grind"}};
    gaps.poll(4, 1, 2, read);
    stack = {{false, "Ollie"}};
    gaps.poll(6, 1, 1, read);   // landed, and a new line already begun over entry 0: the copy of the poll before is the line
    CHECK(gaps.found() == 3);
    gaps.poll(0, 0, 0, read);   // a Retry: the skaters made again
    CHECK(gaps.found() == 0);
    // Arcade's GAP ATTACK: only the level's names count, whatever their case and brackets; the ones in the combo; the time of the last new one
    sr::GapCounter attack;
    attack.only({"[BIG OLLIE]", "Rail Hop"});
    attack.worth("[BIG OLLIE]", 100);
    attack.worth("Rail Hop", 250);
    stack = {{true, "[Big Ollie]"}, {true, "[A Goal's Own]"}, {true, "[rail hop]"}, {false, "Rail Hop"}};
    attack.poll(0, 0, 4, read, 1000);
    CHECK(attack.found() == 0 && attack.last_new_ms() == -1 && (attack.pending() == std::set<std::string>{"big ollie", "rail hop"}));
    attack.poll(4, 0, 0, read, 2000);
    CHECK(attack.found() == 2 && attack.points() == 350 && attack.last_new_ms() == 2000 && attack.pending().empty());
    attack.poll(4, 0, 4, read, 3000);
    CHECK(attack.pending().empty());            // landed before: not new
    attack.poll(8, 0, 0, read, 4000);
    CHECK(attack.found() == 2 && attack.points() == 350 && attack.last_new_ms() == 2000 && attack.landed_gaps().count("rail hop") == 1);
    attack.reset();
    attack.poll(0, 0, 4, read, 100);
    CHECK(attack.pending().size() == 2);        // the names stay over a reset
    attack.poll(0, 1, 0, read, 200);            // bailed
    CHECK(attack.found() == 0 && attack.pending().empty() && attack.last_new_ms() == -1);
    attack.give("[Rail Hop]", 300);
    attack.give("[Not Here]", 400);
    CHECK(attack.found() == 1 && attack.points() == 250 && attack.last_new_ms() == 300);
    CHECK(sr::gap_key("[ Big  Ollie ]") == "big  ollie" && sr::gap_key("[]").empty() && sr::gap_key("").empty());
}

// ---- THPS3 / THPS4 PSX discs (plans THPS3+4.md L4): CHD, CD.HED/CD.WAD, the import ----

// MSB-first bits, as the CHD map reads them
struct BitWriter {
    std::vector<std::uint8_t> bytes;
    int used = 8;
    void put(std::uint64_t value, int count) {
        for (int k = count - 1; k >= 0; --k) {
            if (used == 8) {
                bytes.push_back(0);
                used = 0;
            }
            if ((value >> k) & 1u) {
                bytes.back() |= static_cast<std::uint8_t>(0x80 >> used);
            }
            ++used;
        }
    }
};

std::vector<std::uint8_t> deflate_raw(const std::uint8_t* data, std::size_t size) {
    z_stream z{};
    deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::vector<std::uint8_t> out(deflateBound(&z, static_cast<uLong>(size)) + 16);
    z.next_in = const_cast<Bytef*>(data);
    z.avail_in = static_cast<uInt>(size);
    z.next_out = out.data();
    z.avail_out = static_cast<uInt>(out.size());
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
}

// A CD CHD v5 of 2448-byte frames (2048 data at +24, Mode 2), 8 frames a hunk: hunk 1 plain, an all-zero hunk after the first as a copy of it, the
// rest cdzl; the map Huffman-coded with every symbol 4 bits. `damage_map` breaks the map's CRC.
void write_chd(const fs::path& path, const std::vector<std::vector<std::uint8_t>>& sectors, bool damage_map) {
    constexpr std::uint32_t kFrame = 2448, kFrames = 8, kHunk = kFrame * kFrames;
    std::vector<std::uint8_t> frames;
    for (const auto& s : sectors) {
        std::vector<std::uint8_t> f(kFrame, 0);
        std::memcpy(f.data() + 24, s.data(), 2048);
        frames.insert(frames.end(), f.begin(), f.end());
    }
    frames.resize((frames.size() / kHunk + 3) * kHunk, 0);   // two zero hunks at least at the end
    const std::uint32_t hunks = static_cast<std::uint32_t>(frames.size() / kHunk);
    struct Hunk {
        int type;
        std::vector<std::uint8_t> data;
        std::uint32_t self = 0;
        std::uint16_t crc = 0;
    };
    std::vector<Hunk> list;
    std::int64_t first_zero = -1;
    for (std::uint32_t h = 0; h < hunks; ++h) {
        const std::uint8_t* p = frames.data() + static_cast<std::size_t>(h) * kHunk;
        Hunk hunk{0, {}, 0, ChdFile::crc16(p, kHunk)};
        const bool zero = std::all_of(p, p + kHunk, [](std::uint8_t b) { return b == 0; });
        if (zero && first_zero >= 0) {
            hunk.type = 5;
            hunk.self = static_cast<std::uint32_t>(first_zero);
        } else if (h == 1) {
            hunk.type = 4;
            hunk.data.assign(p, p + kHunk);
        } else {
            if (zero) {
                first_zero = h;
            }
            std::vector<std::uint8_t> data, sub;
            for (std::uint32_t f = 0; f < kFrames; ++f) {
                data.insert(data.end(), p + f * kFrame, p + f * kFrame + 2352);
                sub.insert(sub.end(), p + f * kFrame + 2352, p + (f + 1) * kFrame);
            }
            const auto base = deflate_raw(data.data(), data.size());
            const auto subcode = deflate_raw(sub.data(), sub.size());
            hunk.data = {0x00, static_cast<std::uint8_t>(base.size() >> 8), static_cast<std::uint8_t>(base.size())};
            hunk.data.insert(hunk.data.end(), base.begin(), base.end());
            hunk.data.insert(hunk.data.end(), subcode.begin(), subcode.end());
        }
        list.push_back(std::move(hunk));
    }
    BitWriter bits;
    for (int k = 0; k < 16; ++k) {
        bits.put(4, 4);   // every code 4 bits long: code = symbol
    }
    for (const Hunk& h : list) {
        bits.put(static_cast<std::uint64_t>(h.type), 4);
    }
    for (const Hunk& h : list) {
        if (h.type == 0) {
            bits.put(h.data.size(), 24);
            bits.put(h.crc, 16);
        } else if (h.type == 4) {
            bits.put(h.crc, 16);
        } else {
            bits.put(h.self, 16);
        }
    }
    const std::uint64_t first = 124 + 16 + bits.bytes.size();
    std::vector<std::uint8_t> raw;
    std::uint64_t offset = first;
    for (const Hunk& h : list) {
        const std::uint32_t length = h.type == 5 ? 0 : static_cast<std::uint32_t>(h.data.size());
        const std::uint64_t at = h.type == 5 ? h.self : offset;
        const std::uint16_t crc = h.type == 5 ? 0 : h.crc;
        raw.push_back(static_cast<std::uint8_t>(h.type));
        for (int b = 2; b >= 0; --b) raw.push_back(static_cast<std::uint8_t>(length >> (8 * b)));
        for (int b = 5; b >= 0; --b) raw.push_back(static_cast<std::uint8_t>(at >> (8 * b)));
        raw.push_back(static_cast<std::uint8_t>(crc >> 8));
        raw.push_back(static_cast<std::uint8_t>(crc));
        offset += length;
    }
    std::uint16_t map_crc = ChdFile::crc16(raw.data(), raw.size());
    if (damage_map) {
        map_crc ^= 0x5a5a;
    }
    auto be = [](std::vector<std::uint8_t>& out, std::uint64_t v, int bytes) {
        for (int b = bytes - 1; b >= 0; --b) out.push_back(static_cast<std::uint8_t>(v >> (8 * b)));
    };
    std::vector<std::uint8_t> file(reinterpret_cast<const std::uint8_t*>("MComprHD"), reinterpret_cast<const std::uint8_t*>("MComprHD") + 8);
    be(file, 124, 4);
    be(file, 5, 4);
    be(file, 0x63647a6c, 4);   // cdzl
    be(file, 0, 12);
    be(file, frames.size(), 8);
    be(file, 124, 8);   // the map
    be(file, 0, 8);     // no metadata
    be(file, kHunk, 4);
    be(file, kFrame, 4);
    file.resize(124, 0);
    be(file, bits.bytes.size(), 4);
    be(file, first, 6);
    be(file, map_crc, 2);
    file.insert(file.end(), {24, 16, 0, 0});
    file.insert(file.end(), bits.bytes.begin(), bits.bytes.end());
    for (const Hunk& h : list) {
        if (h.type != 5) {
            file.insert(file.end(), h.data.begin(), h.data.end());
        }
    }
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
}

// A PSX disc's root: SYSTEM.CNF booting `boot`, CD.HED and CD.WAD with `files` (name, or "#" and its HED hash in hex; bytes) at unaligned offsets, and the
// exe under its boot name when there is one
std::vector<std::vector<std::uint8_t>> build_ps1_iso(const std::string& boot, const std::vector<std::pair<std::string, std::string>>& files, const std::string& exe = {},
                                                     const std::string& names = {}) {   // names: a CD.HED of its own (THPS1's)
    std::string wad, hed;
    auto le = [](std::string& s, std::uint32_t v) {
        for (int k = 0; k < 4; ++k) s.push_back(static_cast<char>(v >> (8 * k)));
    };
    for (const auto& [name, bytes] : files) {
        wad += std::string(37, '\xee');   // something between the files, so no offset is a sector's start
        le(hed, name[0] == '#' ? static_cast<std::uint32_t>(std::stoul(name.substr(1), nullptr, 16)) : neversoft_name_hash(name));
        le(hed, static_cast<std::uint32_t>(wad.size()));
        le(hed, static_cast<std::uint32_t>(bytes.size()));
        wad += bytes;
    }
    le(hed, 0);
    hed = names.empty() ? hed : names;
    const std::string cnf = "BOOT = cdrom:\\" + boot + ";1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n";
    const std::uint32_t hed_at = 20, wad_at = hed_at + static_cast<std::uint32_t>((hed.size() + 2047) / 2048);
    const std::uint32_t exe_at = wad_at + static_cast<std::uint32_t>((wad.size() + 2047) / 2048);
    const std::size_t count = exe_at + (exe.size() + 2047) / 2048;
    std::vector<std::vector<std::uint8_t>> sectors(count, std::vector<std::uint8_t>(2048, 0));
    auto& pvd = sectors[16];
    pvd[0] = 1;
    std::memcpy(pvd.data() + 1, "CD001\1", 6);
    std::memcpy(pvd.data() + 8, "PLAYSTATION", 11);
    std::size_t at = 156;
    record(pvd, at, std::string(1, '\0'), 18, 2048, true);
    sectors[17][0] = 255;
    std::memcpy(sectors[17].data() + 1, "CD001", 5);
    at = 0;
    record(sectors[18], at, std::string(1, '\0'), 18, 2048, true);
    record(sectors[18], at, std::string(1, '\1'), 18, 2048, true);
    record(sectors[18], at, "CD.HED;1", hed_at, static_cast<std::uint32_t>(hed.size()), false);
    record(sectors[18], at, "CD.WAD;1", wad_at, static_cast<std::uint32_t>(wad.size()), false);
    if (!exe.empty()) {
        record(sectors[18], at, boot + ";1", exe_at, static_cast<std::uint32_t>(exe.size()), false);
    }
    record(sectors[18], at, "SYSTEM.CNF;1", 19, static_cast<std::uint32_t>(cnf.size()), false);
    std::memcpy(sectors[19].data(), cnf.data(), cnf.size());
    auto put = [&](std::uint32_t first, const std::string& bytes) {
        for (std::size_t k = 0; k < bytes.size(); ++k) sectors[first + k / 2048][k % 2048] = static_cast<std::uint8_t>(bytes[k]);
    };
    put(hed_at, hed);
    put(wad_at, wad);
    put(exe_at, exe);
    return sectors;
}

// THPS1's CD.HED for the same CD.WAD layout: names, not hashes
std::string named_hed(const std::vector<std::pair<std::string, std::string>>& files) {
    std::string hed;
    std::uint32_t at = 0;
    for (const auto& [name, bytes] : files) {
        at += 37;
        for (const char c : name) hed.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        hed.append(4 - name.size() % 4, '\0');
        for (const std::uint32_t v : {at, static_cast<std::uint32_t>(bytes.size())}) {
            for (int k = 0; k < 4; ++k) hed.push_back(static_cast<char>(v >> (8 * k)));
        }
        at += static_cast<std::uint32_t>(bytes.size());
    }
    return hed + '\xff';
}

// Adds a file of raw sectors (2336 bytes each: subheader, data) to a built disc's root, and the image writer that keeps them (a .bin)
using RawSectors = std::map<std::uint32_t, std::string>;
void add_raw_file(std::vector<std::vector<std::uint8_t>>& disc, RawSectors& raw, const std::string& name, const std::vector<std::string>& sectors) {
    std::size_t at = 0;
    while (disc[18][at] != 0) at += disc[18][at];
    const auto first = static_cast<std::uint32_t>(disc.size());
    record(disc[18], at, name + ";1", first, static_cast<std::uint32_t>(sectors.size() * 2048), false);
    for (const std::string& s : sectors) {
        raw[static_cast<std::uint32_t>(disc.size())] = s;
        disc.emplace_back(s.begin() + 8, s.begin() + 8 + 2048);
    }
}
void write_raw_image(const fs::path& path, const std::vector<std::vector<std::uint8_t>>& disc, const RawSectors& raw) {
    write_image(path, disc, 2352, 24);
    std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out);
    for (const auto& [lba, bytes] : raw) {
        out.seekp(static_cast<std::streamoff>(lba) * 2352 + 16);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
}
std::string raw_sector(int channel, int submode, int coding, char fill) {
    std::string s(2336, fill);
    const char head[4] = {1, static_cast<char>(channel), static_cast<char>(submode), static_cast<char>(coding)};
    s.replace(0, 4, head, 4);
    s.replace(4, 4, head, 4);
    return s;
}
// A PSX program with words and strings: load address 0x80010000 at file offset 0x800
struct ExeMaker {
    std::string bytes = std::string(0x4000, '\0');
    std::size_t strings = 0x2000;
    void word(std::size_t at, std::uint32_t v) {
        for (int k = 0; k < 4; ++k) bytes[at + static_cast<std::size_t>(k)] = static_cast<char>(v >> (8 * k));
    }
    void text(std::size_t at, const std::string& s) {
        word(at, static_cast<std::uint32_t>(0x80010000 - 0x800 + strings));
        bytes.replace(strings, s.size(), s);
        strings += s.size() / 4 * 4 + 4;
    }
};
std::string deck_picture(char fill) {
    std::string b(17462, fill);
    b.replace(0, 2, "BM");
    const char size[8] = {64, 0, 0, 0, 0, 1, 0, 0};
    b.replace(18, 8, size, 8);
    return b;
}

std::string ps1_test_vab();
std::string ps1_test_sfx();

// The assets besides the levels (plans PSXAssets.md A1), on made-up discs
// ---- the films of the discs (plans PSXAssets.md A13): made-up ones ----
struct FilmBits {   // the pictures' bitstream: 16-bit little-endian words, the high bit first
    std::vector<std::uint8_t> bytes;
    int used = 16;
    void put(unsigned value, int count) {
        for (int k = count - 1; k >= 0; --k) {
            if (used == 16) {
                bytes.insert(bytes.end(), 2, 0);
                used = 0;
            }
            if ((value >> k & 1u) != 0) {
                bytes[bytes.size() - (used < 8 ? 1 : 2)] |= static_cast<std::uint8_t>(0x80 >> (used % 8));
            }
            ++used;
        }
    }
};
// 32x32: every luma block at `luma`, chroma cb / cr; the first luma block also has one coefficient, by its code or as an escape
std::vector<std::uint8_t> film_bitstream(int luma, int cb, int cr, bool escape) {
    FilmBits bits;
    for (int mb = 0; mb < 4; ++mb) {
        for (int block = 0; block < 6; ++block) {
            const int level = block == 0 ? cr : block == 1 ? cb : luma;
            bits.put(static_cast<unsigned>((level - 128) * 4) & 0x3ff, 10);   // DC: twice this and 1024, over 8
            if (mb == 0 && block == 2) {
                if (escape) {   // run 0, level 2
                    bits.put(1, 6);
                    bits.put(0, 6);
                    bits.put(2, 10);
                } else {        // run 0, level 2, plus
                    bits.put(4, 4);
                    bits.put(0, 1);
                }
            }
            bits.put(2, 2);
        }
    }
    std::vector<std::uint8_t> out = {0, 0, 0x00, 0x38, 8, 0, 2, 0};   // scale 8, version 2
    out.insert(out.end(), bits.bytes.begin(), bits.bytes.end());
    return out;
}
void film_sector(std::vector<std::uint8_t>& file, const std::vector<std::uint8_t>& data, int chunk, int chunks, int number, int width = 32, int height = 32) {
    std::vector<std::uint8_t> sector(2336, 0);
    const std::uint8_t sub[8] = {1, 1, 0x48, 0, 1, 1, 0x48, 0};
    std::copy(sub, sub + 8, sector.begin());
    const int words[10] = {0x0160, 0x8001, chunk, chunks, number, 0, static_cast<int>(data.size()), 0, width, height};
    for (std::size_t k = 0; k < 10; ++k) {
        sector[8 + k * 2] = static_cast<std::uint8_t>(words[k]);
        sector[9 + k * 2] = static_cast<std::uint8_t>(words[k] >> 8);
    }
    const std::size_t from = static_cast<std::size_t>(chunk) * 2016;
    if (from < data.size()) {
        std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(from), std::min<std::size_t>(2016, data.size() - from), sector.begin() + 40);
    }
    file.insert(file.end(), sector.begin(), sector.end());
}
void film_sound(std::vector<std::uint8_t>& file, std::uint8_t channel = 1) {
    std::vector<std::uint8_t> sector(2336, 0);
    const std::uint8_t sub[8] = {1, channel, 0x64, 1, 1, channel, 0x64, 1};   // 37800 Hz, stereo, 4 bits
    std::copy(sub, sub + 8, sector.begin());
    file.insert(file.end(), sector.begin(), sector.end());
}
void write_film(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// A made-up skater: two parts, a square whose fourth corner is the other part's vertex, one 16-colour texture whose colour 1 is red and 2 the see-through magenta
std::vector<std::uint8_t> small_model(int colour) {
    std::vector<std::uint8_t> b;
    const auto u16 = [&](int v) { b.push_back(static_cast<std::uint8_t>(v & 255)); b.push_back(static_cast<std::uint8_t>(v >> 8 & 255)); };
    const auto u32 = [&](std::uint32_t v) { u16(static_cast<int>(v & 0xffff)); u16(static_cast<int>(v >> 16)); };
    const auto set32 = [&](std::size_t at, std::size_t v) {
        for (std::size_t k = 0; k < 4; ++k) {
            b[at + k] = static_cast<std::uint8_t>(v >> (8 * k) & 255);
        }
    };
    u16(4); u16(2); u32(0); u32(2);
    for (int k = 0; k < 2; ++k) {   // hung 10 units to the right, 20 up
        u32(0); u32(10 * 4096); u32(static_cast<std::uint32_t>(-20 * 4096)); u32(0);
        b.resize(b.size() + 20);
    }
    u32(2); u32(0); u32(0);
    set32(88, b.size());
    u16(0); u16(4); u16(1); u16(1);   // part 0: four vertices, a normal, a face
    b.resize(b.size() + 20);
    for (const auto& v : {std::array<int, 4>{0, 0, 0, 0}, {320, 0, 0, 0}, {0, 640, 0, 0}, {0, 0, 0, 2}}) {   // the last: entry 0 of the shared list
        for (int n : v) {
            u16(n);
        }
    }
    u32(0); u32(0);
    u16(3); u16(28);
    for (int n : {0, 1, 2, 3}) b.push_back(static_cast<std::uint8_t>(n));
    u32(0); u16(0); u16(0); u32(0);
    for (int n : {0, 0, 3, 0, 0, 3, 3, 3}) b.push_back(static_cast<std::uint8_t>(n));
    set32(92, b.size());
    u16(0); u16(1); u16(0); u16(0);   // part 1: the shared vertex alone
    b.resize(b.size() + 20);
    u16(320); u16(640); u16(0); u16(1);
    set32(4, b.size());
    u32(0xffffffff); u32(0); u32(0); u32(1); u32(77);
    u32(1); u32(5);
    for (int k = 0; k < 16; ++k) {
        u16(k == 1 ? 31 : k == 2 ? 0x7c1f : 0);
    }
    u32(0); u32(1); u32(static_cast<std::uint32_t>(b.size() + 4));
    u32(0); u32(16); u32(5); u32(0); u16(4); u16(4);
    b.resize(b.size() + 8, static_cast<std::uint8_t>(colour * 17));
    return b;
}

void test_skater_model(const fs::path& scratch, const char* tricks) {
    using thpsource2::draw_skater_model;
    thpsource2::ModelPicture picture;
    const std::vector<std::uint8_t> red = small_model(1);
    CHECK(draw_skater_model(red, 80, picture));
    CHECK(picture.height == 80 && picture.width == 37);   // 20 by 40 units, turned 25 degrees
    CHECK(picture.rgba.size() == 80u * 37u * 4u);
    const auto pixel = [&](int x, int y) { return &picture.rgba[static_cast<std::size_t>((y * picture.width + x) * 4)]; };
    for (const auto& [x, y] : {std::pair{3, 3}, {33, 3}, {3, 76}, {33, 76}}) {   // whole: the corner taken from the other part too
        CHECK(pixel(x, y)[0] > 240 && pixel(x, y)[1] == 0 && pixel(x, y)[3] == 255);
    }
    CHECK(draw_skater_model(small_model(2), 80, picture));
    CHECK(std::all_of(picture.rgba.begin(), picture.rgba.end(), [](std::uint8_t v) { return v == 0; }));
    // a long flat part is his skateboard, left out: here that leaves nothing to draw
    {
        std::vector<std::uint8_t> board = red;
        const std::size_t vertices = static_cast<std::size_t>(board[88] | board[89] << 8) + 28;
        const auto shape = [&](int thick) {
            const std::array<std::array<int, 4>, 4> corners{{{0, 0, -800, 0}, {320, 0, -800, 0}, {0, thick, 800, 0}, {320, thick, 800, 0}}};
            for (std::size_t v = 0; v < 4; ++v) {
                for (std::size_t n = 0; n < 4; ++n) {
                    board[vertices + 8 * v + 2 * n] = static_cast<std::uint8_t>(corners[v][n] & 255);
                    board[vertices + 8 * v + 2 * n + 1] = static_cast<std::uint8_t>(corners[v][n] >> 8 & 255);
                }
            }
        };
        shape(100);
        CHECK(!draw_skater_model(board, 80, picture));
        shape(1600);
        CHECK(draw_skater_model(board, 80, picture));
    }
    // damaged: refused or drawn, never read outside
    CHECK(!draw_skater_model({}, 80, picture) && !draw_skater_model(red, 0, picture));
    for (std::size_t size = 0; size < red.size(); ++size) {
        CHECK(!draw_skater_model(std::vector<std::uint8_t>(red.begin(), red.begin() + static_cast<std::ptrdiff_t>(size)), 80, picture));
    }
    for (std::size_t at = 0; at < red.size(); ++at) {
        for (const int value : {0x00, 0x7f, 0xff}) {
            std::vector<std::uint8_t> bad = red;
            bad[at] = static_cast<std::uint8_t>(value);
            (void)draw_skater_model(bad, 16, picture);
        }
    }
    // which file
    const fs::path data = scratch / "models" / "data", imported = scratch / "models" / "imported";
    for (const fs::path& file : {data / "HAWK2.PSX", data / "SECRET4.PSX", data / "HAWK.PSX", data / "HAWK.PSH", imported / "THPS3" / "skaters" / "hawk2.psx",
                                 imported / "THPS3" / "skaters" / "hawk2.psh", imported / "THPS3" / "skaters" / "bam.psx", imported / "THPS3" / "skaters" / "bam.psh"}) {
        write_film(file, {1});
    }
    using thpsource2::skater_model_file;
    CHECK(skater_model_file(data, imported, 0, 0, "").filename() == "HAWK2.PSX");
    CHECK(skater_model_file(data, imported, 0, 2, "").filename() == "SECRET4.PSX");
    CHECK(skater_model_file(data, imported, 0, 0, "thps1:hawk") == data / "HAWK.PSX");
    CHECK(skater_model_file(data, imported, 0, 0, "thps3:hawk2") == imported / "THPS3" / "skaters" / "hawk2.psx");
    CHECK(skater_model_file(data, imported, 0, 0, "thps4:hawk2") == data / "HAWK2.PSX");   // not here: the THPS2 style is worn
    CHECK(skater_model_file(data, imported, 20, 0, "").filename() == "bam.psx");
    CHECK(skater_model_file(data, imported, 13, 0, "").empty() && skater_model_file(data, imported, 1, 0, "").empty());
    // the game's own files, where they are: every look of THPS2's and THPS1's skaters has the player select's idle
    if (const fs::path own = fs::path(tricks != nullptr ? tricks : "").parent_path(); fs::exists(own / "ANIMS_FE.PSX")) {
        int looks = 0;
        const auto moves = [&](int who, int look, const std::string& ref) {
            if (const fs::path file = skater_model_file(own, {}, who, look, ref); !file.empty()) {
                thpsource2::SkaterModel model;
                CHECK(model.load(file, own, who) && model.frames() >= 46 && model.width(340) > 100 && model.width(340) < 190 && model.hanging() == (who == 19));
                ++looks;
            }
        };
        for (int who = 0; who < 20; ++who) {
            for (int look = 0; look < 4; ++look) {
                moves(who, look, "");
            }
            for (const auto* style : thpsource2::skater_styles(own, {}, who)) {
                moves(who, 0, opentony::runtime::styles::format(opentony::runtime::styles::ref_of(*style)));
            }
        }
        CHECK(looks > 35);
    }
}

void test_films(const fs::path& scratch) {
    namespace psx = thpsource2::psx;
    psx::Picture picture;
    std::vector<std::uint8_t> rgba;
    for (const bool escape : {false, true}) {
        const std::vector<std::uint8_t> data = film_bitstream(100, 90, 200, escape);
        CHECK(psx::decode_picture(data.data(), data.size(), 32, 32, picture));
        CHECK(picture.stride == 32 && picture.y.size() == 1024 && picture.cb.size() == 256);
        CHECK(picture.y[31 * 32 + 31] == 100 && picture.y[8] == 100 && picture.cb[17] == 90 && picture.cr[255] == 200);
        // the coefficient: 2 * 8 * 16 / 8 = 32 (31 as an escape) of the first cosine across: brighter at the left, darker at the right by 5
        CHECK(picture.y[0] >= 105 && picture.y[0] <= 106 && picture.y[7] >= 94 && picture.y[7] <= 95 && picture.y[0] == picture.y[7 * 32]);
        psx::to_rgba(picture, rgba);
        CHECK(rgba.size() == 4096 && rgba[4095] == 255);
        CHECK(rgba[4092] == 201 && rgba[4093] == 62 && rgba[4094] == 33);   // 100 + 1.402 * 72, 100 + 0.344 * 38 - 0.714 * 72, 100 - 1.772 * 38
        // cut short, or not such a picture
        for (std::size_t size = 0; size < data.size(); size += 2) {
            CHECK(!psx::decode_picture(data.data(), size, 32, 32, picture));
        }
        CHECK(!psx::decode_picture(data.data(), data.size(), 0, 32, picture) && !psx::decode_picture(data.data(), data.size(), 32000, 32, picture));
        std::vector<std::uint8_t> other = data;
        other[6] = 3;
        CHECK(!psx::decode_picture(other.data(), other.size(), 32, 32, picture));
    }

    // three pictures of two sectors, a sound sector every eighth: sectors 0 1 | 2 3 | 4 5 | 7
    std::vector<std::uint8_t> file;
    for (int k = 0; k < 3; ++k) {
        const std::vector<std::uint8_t> data = film_bitstream(50 + k * 50, 128, 128, false);
        film_sector(file, data, 0, 2, k + 1);
        film_sector(file, data, 1, 2, k + 1);
    }
    film_sector(file, {}, 9, 2, 4);   // no such chunk
    film_sound(file);
    const fs::path path = scratch / "Films" / "x.str";
    write_film(path, file);
    std::string error;
    {
        psx::Film film;
        CHECK(film.open(path, error) && film.pictures() == 3 && film.width == 32 && film.height == 32 && film.sound_sectors() == 1);
        CHECK(film.starts(0) == 0.0 && std::abs(film.starts(2) - 4.0 / 150.0) < 1e-9 && std::abs(film.seconds() - 2016.0 / 37800.0) < 1e-9);
        CHECK(film.picture(2, picture) && picture.y[1023] == 150 && film.picture(0, picture) && picture.y[1023] == 50 && !film.picture(3, picture));
        std::vector<std::int16_t> sound;
        CHECK(film.sound_sector(0, sound) && sound.size() == 4032 && !film.sound_sector(1, sound));
        CHECK(psx::Film::peek(path, 0.3, picture) && picture.y[1023] == 100 && !psx::Film::peek(path, 1.0, picture) && !psx::Film::peek(scratch / "none.str", 0.5, picture));
    }
    {   // a picture that lacks its end, one of another size, another sound channel and a cut last sector are left out
        std::vector<std::uint8_t> damaged;
        const std::vector<std::uint8_t> data = film_bitstream(70, 128, 128, false);
        film_sector(damaged, data, 0, 2, 1);
        film_sector(damaged, data, 0, 1, 2);
        film_sector(damaged, data, 0, 1, 3, 64, 32);
        film_sound(damaged);
        film_sound(damaged, 2);
        film_sector(damaged, data, 0, 2, 4);
        film_sector(damaged, data, 1, 2, 5);
        film_sector(damaged, data, 0, 1, 6);
        damaged.resize(damaged.size() - 100);
        write_film(path, damaged);
        psx::Film film;
        CHECK(film.open(path, error) && film.pictures() == 1 && film.sound_sectors() == 1 && film.picture(0, picture) && picture.y[1023] == 70);
    }
    for (const std::size_t size : {std::size_t{0}, std::size_t{100}, std::size_t{2336}, std::size_t{9000}}) {   // nothing of a film in it
        write_film(path, std::vector<std::uint8_t>(size, 0xff));
        psx::Film film;
        CHECK(!film.open(path, error) && !error.empty());
    }
    // damage anywhere: whatever comes out, nothing is read or written out of bounds (run once under -fsanitize=address,undefined)
    std::mt19937 random(13);
    for (int round = 0; round < 300; ++round) {
        std::vector<std::uint8_t> hurt = file;
        for (int k = 0; k < 40; ++k) {   // half of it in the headers and the pictures' first bytes
            const std::size_t at = k % 2 == 0 ? random() % hurt.size() : random() % 8 * 2336 + random() % 80;
            hurt[at] = static_cast<std::uint8_t>(random());
        }
        hurt.resize(hurt.size() - random() % 5000);
        write_film(path, hurt);
        psx::Film film;
        if (film.open(path, error)) {
            std::vector<std::int16_t> sound;
            for (std::size_t k = 0; k < film.pictures(); ++k) {
                if (film.picture(k, picture)) {
                    psx::to_rgba(picture, rgba);
                }
            }
            for (std::size_t k = 0; k < film.sound_sectors(); ++k) {
                film.sound_sector(k, sound);
            }
            CHECK(film.seconds() >= 0.0 && film.seconds() < 1.0);
        }
        (void)psx::Film::peek(path, 0.2, picture);
        std::vector<std::uint8_t> noise(2048);
        std::generate(noise.begin(), noise.end(), [&random] { return static_cast<std::uint8_t>(random()); });
        const std::uint8_t head[8] = {0, 0, 0x00, 0x38, static_cast<std::uint8_t>(random() % 64), 0, 2, 0};
        std::copy(head, head + 8, noise.begin());
        (void)psx::decode_picture(noise.data(), noise.size(), 320, 240, picture);
    }

    // the list: what is there, by game, the logos last
    const fs::path game = scratch / "FilmGame", imported = scratch / "FilmDiscs";
    CHECK(list_films(game, imported).empty() && list_films({}, {}).empty());
    for (const char* name : {"MED/Movies/Hawk.dat", "MED/Movies/ms.DAT", "MED/Movies/ATVILOGO.dat", "MED/Movies/Intro.dat", "MED/Movies/ny.dat", "MED/Movies/other.dat", "MED/Movies/Hawk.txt"}) {
        write_film(game / name, {1});
    }
    const std::vector<FilmEntry> own = list_films(game, imported);   // no disc: the PC game's alone
    CHECK(own.size() == 4 && own[0].name == "Intro" && own[1].name == "Tony Hawk" && own[2].name == "McSqueeb" && own[3].name == "Activision logo");   // (ny: a level's clip, left out)
    CHECK(own[0].game == 2 && !own[0].psx() && own[3].kind == FilmKind::Intros);
    for (const char* name : {"THPS1/films/goldfing.sfd", "THPS1/films/hawk.sfd", "THPS1/films/never.sfd", "THPS1/films/bails.sfd", "THPS1/films/thomas.str", "THPS4/films/kona.str", "THPS4/films/new.str"}) {
        write_film(imported / name, {1});
    }
    const std::vector<FilmEntry> all = list_films(game, imported);
    CHECK(all.size() == 10 && all[0].name == "Tony Hawk" && !all[0].psx() && all[8].psx() && all[1].name == "Bails" && all[2].name == "Goldfinger - Superman" && all[3].name == "Neversoft logo");
    CHECK(all[4].game == 2 && all[8].name == "Kona Skatepark" && all[9].name == "new" && all[9].game == 4);
    CHECK(filter_films(all, 0, 0).size() == 10 && filter_films(all, 1, 0).size() == 4 && filter_films(all, 3, 0).empty());
    CHECK((filter_films(all, 0, static_cast<int>(FilmKind::Music) + 1) == std::vector<int>{2}) && filter_films(all, 2, static_cast<int>(FilmKind::Skaters) + 1).size() == 2);

    // System's Storage: what is deleted and what stays (core/media_files.hpp)
    namespace im = opentony::runtime::imported;
    for (const char* name : {"MUSIC/LTIX05.dat", "MUSIC/ltix16.dat", "MUSIC/ltix30.DAT"}) {
        write_film(game / name, {1, 2});
    }
    write_film(imported / "THPS4/music/song00.xa", {1, 2, 3});
    write_film(imported / "THPS4/decks/one.bmp", {1});
    const std::string before = "[disc]\ngame = THPS4\n\n[asset.music]\nversion = 1\ncount = 1\nsong00.xa = 3 00\n\n[asset.films]\nversion = 1\ncount = 2\n\n[asset.decks]\nversion = 2\ncount = 1\n";
    std::ofstream(imported / "THPS4" / "manifest.ini", std::ios::binary) << before;
    CHECK(files_bytes(media_files(Media::Music, game, imported)) == 7 && files_bytes(media_files(Media::Music, {}, imported)) == 3);
    const std::size_t films = media_files(Media::Movies, game, imported).size(), discs = media_files(Media::Movies, {}, imported).size();
    CHECK(films == discs + 4 && media_files(Media::Movies, {}, {}).empty());
    {   // its rows add up to the install, less the player's own songs
        const fs::path install = scratch / "StorageInstall";
        fs::create_directories(install / "Data");
        fs::copy(game, install / "Data" / "Game", fs::copy_options::recursive);
        fs::copy(imported, install / "Data" / "Imported", fs::copy_options::recursive);
        const std::uint64_t before_own = folder_bytes(install);
        write_film(install / "Mods" / "Music" / "Pack" / "mine.mp3", std::vector<std::uint8_t>(1000));
        const StorageSizes sizes = storage_sizes(install, install / "Data" / "Game", install / "Data" / "Imported", install / "Mods" / "Music");
        CHECK(sizes.movies == films && sizes.music == 7 && sizes.game > 0 && sizes.whole() == before_own && folder_bytes(install) == before_own + 1000);
        const StorageSizes elsewhere = storage_sizes(install, {}, install / "Data" / "Imported", install / "Mods" / "Music");   // a game elsewhere: its movies are not counted as such
        CHECK(elsewhere.movies == discs && elsewhere.music == 3 && elsewhere.whole() == before_own);
    }
    CHECK((game_song_tracks(game) == std::vector<int>{16, 30}));
    const std::uint64_t whole = folder_bytes(game);
    error.clear();
    CHECK(delete_media(Media::Movies, {}, imported, error) && media_files(Media::Movies, game, imported).size() == 4 && folder_bytes(game) == whole);   // a game elsewhere: not touched
    CHECK(delete_media(Media::Movies, game, imported, error) && error.empty() && media_files(Media::Movies, game, imported).empty() && list_films(game, imported).empty());
    CHECK(fs::exists(game / "MED/Movies/ny.dat") && fs::exists(game / "MED/Movies/Hawk.txt") && !fs::exists(game / "MED/Movies/Hawk.dat") && !fs::exists(imported / "THPS4" / "films"));
    im::States left = im::parse_manifest(read_file(imported / "THPS4" / "manifest.ini"));
    CHECK(!im::has(left, im::kFilms) && left[im::kFilms].deleted && im::has(left, im::kMusic) && im::has(left, im::kDecks) && !left[im::kMusic].deleted);
    CHECK(delete_media(Media::Music, game, imported, error) && game_song_tracks(game).empty() && fs::exists(game / "MUSIC/LTIX05.dat") && !fs::exists(game / "MUSIC/ltix16.dat") && !fs::exists(game / "MUSIC/ltix30.DAT"));
    left = im::parse_manifest(read_file(imported / "THPS4" / "manifest.ini"));
    CHECK(!im::has(left, im::kMusic) && left[im::kMusic].deleted && left[im::kFilms].deleted && im::has(left, im::kDecks) && fs::exists(imported / "THPS4/decks/one.bmp"));
    CHECK(read_file(imported / "THPS4" / "manifest.ini").rfind("[disc]\ngame = THPS4\n", 0) == 0 && delete_media(Media::Music, game, imported, error));
}

// The music player's songs (core/xa_song.hpp, core/song_library.hpp): an .xa's length, sound and jumps, the albums, and the order they play in
void test_songs(const fs::path& scratch) {
    namespace xa = opentony::runtime::xa;
    namespace im = opentony::runtime::imported;
    const fs::path root = scratch / "Songs", imported = root / "Imported", game = root / "Game", packs = root / "Packs";
    fs::create_directories(imported / "THPS3" / "music");
    fs::create_directories(game / "MUSIC");
    fs::create_directories(packs / "Mine");
    const auto write = [](const fs::path& path, const std::vector<std::uint8_t>& bytes) {
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    // twenty sectors of noise, one in the middle that is not sound
    std::mt19937 random(7);
    std::vector<std::uint8_t> bytes(20 * xa::kSectorBytes);
    std::generate(bytes.begin(), bytes.end(), [&random] { return static_cast<std::uint8_t>(random()); });
    for (std::size_t k = 0; k < 20; ++k) {
        bytes[k * xa::kSectorBytes + 2] = k == 9 ? 0x08 : 0x64;
        bytes[k * xa::kSectorBytes + 3] = 0x01;
    }
    const fs::path file = imported / "THPS3" / "music" / "song16.xa";
    write(file, bytes);
    XaSong song;
    std::string error;
    CHECK(song.open(file, error) && song.rate() == 37800 && song.channels() == 2 && std::fabs(song.seconds() - 20.0 * 2016 / 37800) < 1e-9);
    std::vector<std::int16_t> whole, part;
    while (song.next(whole)) {
    }
    CHECK(whole.size() == 19u * 4032u && !song.next(whole));
    song.jump(0.0);
    CHECK(song.next(part) && part.size() == 4032 && std::equal(part.begin(), part.end(), whole.begin()));
    part.clear();
    song.jump((3 * 2016 + 100) / 37800.0);   // into the fourth sector; the sector before gives the filters' memory, near enough after noise
    CHECK(song.next(part) && part.size() == 4032 - 200);
    std::size_t off = 0;
    for (std::size_t k = 1000; k < part.size(); ++k) {
        off += std::abs(part[k] - whole[3 * 4032 + 200 + k]) > 64 ? 1 : 0;
    }
    CHECK(off == 0);
    song.jump(1e9);
    part.clear();
    CHECK(!song.next(part) || part.size() < 4032);
    write(root / "silent.xa", std::vector<std::uint8_t>(3 * xa::kSectorBytes, 0));
    CHECK(!XaSong().open(root / "silent.xa", error) && !XaSong().open(root / "none.xa", error) && song_seconds(root / "silent.xa", true) == 0.0);

    // a Bink header: 300 pictures at 15 a second
    std::vector<std::uint8_t> bink(36, 0);
    bink[0] = 'B', bink[1] = 'I', bink[2] = 'K', bink[3] = 'i', bink[8] = 300 & 255, bink[9] = 300 >> 8, bink[28] = 15, bink[32] = 1;
    for (const fs::path& path : {game / "MUSIC" / "LTIX00.dat", game / "MUSIC" / "ltix17.dat", game / "MUSIC" / "LTIX16.DAT", packs / "Mine" / "one.bik", packs / "loose.bik"}) {
        write(path, bink);
    }
    CHECK(song_seconds(packs / "loose.bik", false) == 20.0 && song_seconds(file, false) == 0.0);
    CHECK(game_albums({}, {}).empty());
    std::vector<Album> albums = game_albums(game, {});
    CHECK(albums.size() == 1 && albums[0].name == "THPS2" && albums[0].songs.size() == 2 && albums[0].songs[0].band == "Papa Roach" && albums[0].songs[1].seconds == 20.0 && !albums[0].songs[0].xa);
    std::ofstream(imported / "THPS3" / "music" / im::kSongsFile, std::ios::binary) << im::write_songs({{16, "song16.xa", 20, 37800, 2}});
    std::ofstream(imported / "THPS3" / "manifest.ini", std::ios::binary) << "[asset.music]\nversion = " << im::kKinds[im::kMusic].version << "\ncount = 1\n";
    {
        MusicIndex index;
        MusicIndex::Shown shown;
        index.start(packs, {}, root / "songs.tsv", {});
        index.wait(20.0);
        CHECK(index.take(shown) && !fs::exists(root / "songs.tsv"));
        albums = with_packs(game_albums(game, imported), shown.packs);
    }
    CHECK(albums.size() == 5 && albums[0].name == "All songs" && albums[0].songs.size() == 5 && albums[1].name == "THPS2" && albums[2].name == "THPS3" && albums[2].songs[0].xa &&
          albums[2].songs[0].band == "Ramones" && albums[2].songs[0].seconds > 1.0 && albums[3].name == "Mods\\Music" && albums[4].name == "Mine");

    SongQueue queue;
    CHECK(queue.empty() && !queue.step(1, false, SongRepeat::All));
    queue.start(3, 1, false, 0);
    CHECK(queue.current() == 1 && queue.step(1, true, SongRepeat::Off) && queue.current() == 2 && !queue.step(1, true, SongRepeat::Off) && queue.current() == 2);
    CHECK(queue.step(1, true, SongRepeat::One) && queue.current() == 2 && queue.step(1, true, SongRepeat::All) && queue.current() == 0);
    CHECK(queue.step(-1, false, SongRepeat::Off) && queue.current() == 2 && queue.step(1, false, SongRepeat::Off) && queue.current() == 0);
    queue.start(10, 4, true, 99);
    std::vector<std::size_t> heard{queue.current()};
    while (queue.step(1, true, SongRepeat::Off)) {
        heard.push_back(queue.current());
    }
    CHECK(heard.size() == 10 && heard[0] == 4 && std::set<std::size_t>(heard.begin(), heard.end()).size() == 10 && !std::is_sorted(heard.begin(), heard.end()));
    const std::size_t last = queue.current();
    queue.shuffle(false, 0);
    CHECK(queue.current() == last && (last == 0 || (queue.step(-1, false, SongRepeat::Off) && queue.current() == last - 1)));

    // The level bars: a tone lights its own band most, and silence lets them fall, the peak after the bar
    for (const double hz : {150.0, 1000.0, 6000.0}) {
        for (const int rate : {37800, 44100}) {
            std::vector<std::int16_t> tone(LevelBars::kWindow);
            for (std::size_t k = 0; k < tone.size(); ++k) {
                tone[k] = static_cast<std::int16_t>(5000.0 * std::sin(6.283185307 * hz * static_cast<double>(k) / rate));
            }
            LevelBars bars;
            bars.step(tone.data(), rate, 0.016f);
            const auto& levels = bars.levels();
            const std::size_t band = LevelBars::band_of(hz);
            CHECK(levels[band] > 0.5f && *std::max_element(levels.begin(), levels.end()) == levels[band] && levels[(band + 7) % LevelBars::kBands] < 0.3f);
            const float before = levels[band];
            bars.step(nullptr, 0, 0.1f);
            CHECK(bars.levels()[band] < before && bars.peaks()[band] == before);
            for (int k = 0; k < 60; ++k) {
                bars.step(nullptr, 0, 0.05f);
            }
            CHECK(bars.levels()[band] == 0.0f && bars.peaks()[band] == 0.0f);
        }
    }

    Settings s = default_settings();
    CHECK(!s.film_autoplay && s.song_volume == 80 && !s.song_shuffle && s.song_repeat == 0);
}

void test_ps1_assets(const fs::path& scratch) {
    namespace ls = opentony::runtime::level_set;
    namespace im = opentony::runtime::imported;
    const fs::path root = scratch / "ImportedAssets";
    LevelImport result;
    std::string error;

    // THPS1's PlayStation disc is refused, by name, also from a zip; nothing is written (its Dreamcast disc: dreamcast_disc_test.cpp)
    std::vector<std::pair<std::string, std::string>> files{{"hawk.psx", "model"}, {"b1hawk01.bmp", deck_picture('l')}, {"load_war.bmp", "picture"}};
    const auto one = build_ps1_iso("SLUS_008.60", files, std::string(0x1000, 'x'), named_hed(files));
    write_raw_image(scratch / "thps1.bin", one, {});
    write_image(scratch / "thps1.iso", one, 2048, 0);
    write_zip(scratch / "thps1.zip", {{"thps1.bin", read_file(scratch / "thps1.bin"), true}});
    for (const char* name : {"thps1.bin", "thps1.iso", "thps1.zip"}) {
        error.clear();
        CHECK(ps1_image_level_set(scratch / name, error) == (std::string(name) == "thps1.zip" ? kPs1Zipped : 0));
        CHECK(!import_ps1_levels(scratch / name, root, result, {}, error) && error == "this is the PlayStation disc of THPS1; add the Dreamcast one" && !fs::exists(root / "THPS1") && !fs::exists(root / "disc.part.bin"));
    }

    // THPS4: hashed names, the roster in the program, songs interleaved by eight channels; the levels as ever
    files.clear();
    im::States got;
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(ls::kThps4, &count);
    for (int k = 0; k < count; ++k) {
        for (const std::string& name : ls::imported_files(ls::kThps4, levels[k])) files.emplace_back(name, "level");
    }
    for (const char* name : {"hawk2.psx", "hawk2.psh", "hawk2_l.psx", "hawk2_l.psh", "hawk2b.psx", "hawk2b.psh", "nopsh.psx", "s2face5.bmp", "secret2.psx", "secret2.psh", "tricks.bin",
                             "sk2anim.psx", "sk2anim.psh", "a1ls1car.bmp", "sk4items.psx"}) {
        files.emplace_back(name, name);
    }
    ExeMaker four;
    const std::size_t at = 0x1000;
    four.text(at - 40, "hawk2");
    four.text(at - 36, "hawk2_L");
    four.text(at - 32, "hawk2b");
    four.text(at - 28, "gone_L");
    four.text(at - 24, "nopsh");
    four.text(at - 8, "Some One");
    four.text(at - 4, "Some");
    four.text(at + 268, "s2face5.bmp");
    for (int k = 0; k < 8; ++k) {
        four.text(at + 0x20 * static_cast<std::size_t>(k), "s2dBi0" + std::to_string(k + 1) + "a.bmp");
        four.text(at + 4 + 0x20 * static_cast<std::size_t>(k), "Deck");
        files.emplace_back("s2dbi0" + std::to_string(k + 1) + "a.bmp", deck_picture(static_cast<char>('a' + k)));
    }
    files.emplace_back("s2dzz42q.bmp", deck_picture('q'));   // found by its hash alone
    files.emplace_back("s2gbi01a.bmp", "board");             // a deck's board in play, taken beside its art
    // two rows of songs, 300 and 301 sectors a channel; channel 2 of the first row is silence, channel 7 of the second has none
    for (int k = 0; k < 16; ++k) four.word(0x1800 + 4 * static_cast<std::size_t>(k), k == 15 ? 0xffffffffu : k < 8 ? 300u : k == 8 ? 301u : 300u);
    std::vector<std::string> music;
    for (int row = 0; row < 601; ++row) {
        for (int c = 0; c < 8; ++c) music.push_back(raw_sector(c, 0x64, 1, row < 300 && c == 2 ? '\0' : static_cast<char>(row < 300 ? 1 + c : 101 + c)));
    }
    auto disc4 = build_ps1_iso("SLUS_014.85", files, four.bytes);
    RawSectors raw4;
    add_raw_file(disc4, raw4, "COMPILED.XA", music);
    write_raw_image(scratch / "thps4a.bin", disc4, raw4);
    CHECK(import_ps1_levels(scratch / "thps4a.bin", root, result, {}, error) && result.files.size() == 32);
    const fs::path set = root / "THPS4";
    got = ps1_assets(root, ls::kThps4);
    CHECK(got[im::kSkaters].count == 3 && got[im::kDecks].count == 9 && got[im::kMusic].count == 14 && got[im::kTricks].count == 4 && got[im::kPictures].count == 1 && got[im::kItems].count == 1 &&
          !im::has(got, im::kFilms) && !got[im::kFilms].error.empty());
    const auto roster = im::parse_roster(read_file(set / "skaters" / im::kRosterFile));
    CHECK(roster.size() == 2 && roster[0].name == "Some One" && roster[0].short_name == "Some" && roster[0].face == "s2face5.bmp" && roster[0].decks.size() == 8 && roster[0].styles.size() == 2 &&
          roster[0].styles[0].low == "hawk2_l" && roster[0].styles[1].model == "hawk2b" && roster[0].styles[1].low.empty() && roster[1].name.empty() && roster[1].styles[0].model == "secret2");
    const auto decks = im::parse_decks(read_file(set / "decks" / im::kDecksFile));
    CHECK(decks.size() == 9 && decks[0].file == "s2dbi01a.bmp" && decks[0].owner == "Some One" && decks[8].file == "s2dzz42q.bmp");
    CHECK(read_file(set / "decks" / "s2gbi01a.bmp") == "board" && !fs::exists(set / "decks" / "s2gbi02a.bmp"));
    const auto played = im::parse_songs(read_file(set / "music" / im::kSongsFile));
    CHECK(played.size() == 14 && played[2].index == 3 && played[7].index == 8 && played[7].sectors == 301 && played[7].channels == 2 && !fs::exists(set / "music" / "song02.xa"));
    const std::string song = read_file(set / "music" / "song09.xa");
    CHECK(song.size() == 300 * 2336 && song[1] == 1 && song[8] == 102 && song[song.size() - 1] == 102);
    CHECK(ps1_exe_songs({four.bytes.begin(), four.bytes.end()}, 602).empty());
    write_image(scratch / "thps4a.iso", disc4, 2048, 0);   // the songs of the import before are taken over, the stale decks are not
    std::ofstream(set / "decks" / "stale.bmp") << "x";
    CHECK(import_ps1_levels(scratch / "thps4a.iso", root, result, {}, error) && im::has(result.assets, im::kMusic) && read_file(set / "music" / "song09.xa") == song &&
          !fs::exists(set / "decks" / "stale.bmp") && !fs::exists(root / "THPS4.old") && !fs::exists(root / "THPS4.part"));
    CHECK(!import_ps1_levels(scratch / "thps4a.bin", root, result, [](std::uint64_t done, std::uint64_t) { return done < 5000; }, error) && error == "stopped" &&
          im::has(ps1_assets(root, ls::kThps4), im::kMusic));   // stopped: the import before stays whole

    // its films, picture and sound sectors as they are; then without them, from an image without raw sectors: those of the import before stay; then all goes
    const std::string video = raw_sector(1, 0x48, 0, 'v'), sound = raw_sector(1, 0x64, 0, 's');
    add_raw_file(disc4, raw4, "HAWK.STR", {video, sound, video});
    write_raw_image(scratch / "thps4b.bin", disc4, raw4);
    std::uint64_t seen = 0, all = 0;
    CHECK(import_ps1_levels(scratch / "thps4b.bin", root, result, [&](std::uint64_t a, std::uint64_t b) { seen = a; all = b; return true; }, error) && seen == all && all > (4808 + 3) * 2336);
    CHECK(result.assets[im::kFilms].count == 1 && read_file(set / "films" / "hawk.str") == video + sound + video);
    write_image(scratch / "thps4b.iso", disc4, 2048, 0);
    CHECK(import_ps1_levels(scratch / "thps4b.iso", root, result, {}, error, im::kAllKinds & ~im::bit(im::kFilms)));
    got = ps1_assets(root, ls::kThps4);
    CHECK(im::has(got, im::kMusic) && im::has(got, im::kFilms) && got[im::kFilms].count == 1 && read_file(set / "music" / "song09.xa") == song && fs::exists(set / "films" / "hawk.str"));
    CHECK(remove_ps1_levels(root, ls::kThps4, error) && !fs::exists(set));
    CHECK(import_ps1_levels(scratch / "thps4b.iso", root, result, {}, error) && result.assets[im::kMusic].version == 0 && result.assets[im::kMusic].error.find(".iso") != std::string::npos &&
          result.assets[im::kFilms].version == 0 && im::has(result.assets, im::kDecks));   // a kind that fails leaves the others

    // "Movies and music too" unticked: neither is written and both are "left out", which is nothing the disc lacks; from a zip too. With the tick they come, and a later
    // import without it leaves them
    bool about = false;
    CHECK(ps1_media_bytes(scratch / "thps4b.bin", ls::kThps4, about) == (4501 + 3) * 2336 && !about && ps1_media_bytes(scratch / "thps4b.iso", ls::kThps4, about) == 0);
    CHECK(ps1_import_room(scratch / "thps4b.bin", ls::kThps4) == (4808 + 3) * 2336 + (60u << 20) && ps1_import_room(scratch / "thps4b.bin", ls::kThps4, im::kAllKinds & ~im::kMediaKinds) == 60u << 20);
    write_zip(scratch / "Tony Hawk's Pro Skater 4.zip", {{"disc.bin", read_file(scratch / "thps4b.bin"), true}});
    CHECK(ps1_media_bytes(scratch / "Tony Hawk's Pro Skater 4.zip", kPs1Zipped, about) == 550u << 20 && about);
    for (const char* name : {"thps4b.bin", "Tony Hawk's Pro Skater 4.zip"}) {
        CHECK(remove_ps1_levels(root, ls::kThps4, error));
        CHECK(import_ps1_levels(scratch / name, root, result, [&](std::uint64_t a, std::uint64_t b) { seen = a; all = b; return true; }, error, im::kAllKinds & ~im::kMediaKinds) && seen == all);
        got = ps1_assets(root, ls::kThps4);
        CHECK(result.files.size() == 32 && im::has(got, im::kDecks) && im::has(got, im::kSkaters) && !fs::exists(set / "music") && !fs::exists(set / "films"));
        for (const im::Kind kind : {im::kMusic, im::kFilms}) {
            CHECK(!im::has(got, kind) && got[kind].left_out && got[kind].deleted && got[kind].error.empty());
        }
        CHECK(!got[im::kDecks].left_out && read_file(set / "manifest.ini").find("[asset.films]\nversion = 0\nleft_out = 1\n") != std::string::npos);
    }
    CHECK(import_ps1_levels(scratch / "thps4b.bin", root, result, {}, error) && result.assets[im::kMusic].count == 14 && result.assets[im::kFilms].count == 1 && !result.assets[im::kFilms].deleted);
    CHECK(import_ps1_levels(scratch / "thps4b.bin", root, result, {}, error, im::kAllKinds & ~im::kMediaKinds) && result.assets[im::kMusic].count == 14 && result.assets[im::kFilms].count == 1 &&
          fs::exists(set / "films" / "hawk.str"));
    CHECK(delete_media(Media::Movies, {}, root, error) && import_ps1_levels(scratch / "thps4b.bin", root, result, {}, error, im::kAllKinds & ~im::kMediaKinds) && result.assets[im::kFilms].deleted &&
          im::has(result.assets, im::kMusic));   // deleted, then added without: still not asked for

    // a zip, unpacked as far as the last film
    write_zip(scratch / "thps4b.zip", {{"thps4b.bin", read_file(scratch / "thps4b.bin"), true}});
    CHECK(import_ps1_levels(scratch / "thps4b.zip", root, result, {}, error) && result.assets[im::kFilms].count == 1);
    // and as far as the films of folder X, whose own list is further on than the first looks (4 MB a look): the European THPS4's
    disc4.resize(disc4.size() + 2500, std::vector<std::uint8_t>(2048, 0));
    {
        const auto folder = static_cast<std::uint32_t>(disc4.size());
        std::size_t end = 0;
        while (disc4[18][end] != 0) end += disc4[18][end];
        record(disc4[18], end, "X", folder, 2048, true);
        disc4.emplace_back(2048, std::uint8_t{0});
        disc4.resize(disc4.size() + 2500, std::vector<std::uint8_t>(2048, 0));
        end = 0;
        record(disc4[folder], end, "BAM.STR;1", static_cast<std::uint32_t>(disc4.size()), 2048, false);
        raw4[static_cast<std::uint32_t>(disc4.size())] = video;
        disc4.emplace_back(video.begin() + 8, video.begin() + 8 + 2048);
    }
    write_raw_image(scratch / "far.bin", disc4, raw4);
    write_zip(scratch / "far.zip", {{"far.bin", read_file(scratch / "far.bin"), true}});
    CHECK(import_ps1_levels(scratch / "far.zip", root, result, {}, error) && result.assets[im::kFilms].count == 2 && read_file(set / "films" / "bam.str") == video);
}

void test_ps1_levels(const fs::path& scratch) {
    namespace ls = opentony::runtime::level_set;
    CHECK(neversoft_name_hash("a1col_g.psx") == 0x1188fcc3u && neversoft_name_hash("AAFOUN.PSX") == 0x1bc10c51u);
    // THPS4's 32 files, each its own bytes (some over a sector, some over a hunk), and a file the import leaves (a _2.psx)
    std::vector<std::pair<std::string, std::string>> files;
    int count = 0;
    const ls::ImportedLevel* levels = ls::imported_levels(ls::kThps4, &count);
    for (int k = 0; k < count; ++k) {
        for (const std::string& name : ls::imported_files(ls::kThps4, levels[k])) {
            std::string bytes;
            for (std::size_t n = 0; n < 500 + 1311u * files.size(); ++n) bytes.push_back(static_cast<char>((n * 7 + files.size()) & 0xff));
            files.emplace_back(name, bytes);
        }
    }
    CHECK(files.size() == 32);
    files.emplace_back("a1col_2.psx", std::string(100, 'x'));
    const auto disc = build_ps1_iso("SLUS_014.85", files);
    const fs::path chd = scratch / "thps4.chd";
    write_chd(chd, disc, false);

    // read straight on (the next hunks unpacked on other threads), with jumps, and with bytes damaged: what each hunk gives by itself, errors too
    {
        std::string whole = read_file(chd);
        for (std::size_t k = whole.size() / 2; k < whole.size() / 2 + 40000 && k < whole.size(); k += 9000) {
            whole[k] = static_cast<char>(whole[k] ^ 0x55);
        }
        std::ofstream(scratch / "bytes.chd", std::ios::binary) << whole;
        int failed = 0;
        for (const char* name : {"thps4.chd", "bytes.chd"}) {
            std::string why;
            const auto on = ChdFile::open(scratch / name, why), alone = ChdFile::open(scratch / name, why);
            CHECK(on && alone && on->hunk_count() > 30);
            if (!on || !alone) {
                continue;
            }
            const std::uint32_t hunks = on->hunk_count();
            std::vector<std::uint32_t> order;
            for (std::uint32_t h = 0; h < hunks; ++h) order.push_back(h);
            for (std::uint32_t h = 3; h < 20; ++h) order.push_back(h);
            for (std::uint32_t h = 22; h < hunks; ++h) order.push_back(h);   // a little on, among those asked for
            for (std::uint32_t h = 0; h < 12; ++h) order.push_back(h);       // left with hunks on their way
            bool same = true;
            for (const std::uint32_t h : order) {
                std::vector<std::uint8_t> a(on->hunk_bytes()), b;
                const bool got_a = on->read(static_cast<std::uint64_t>(h) * on->hunk_bytes(), a.data(), a.size()), got_b = alone->read_hunk(h, b);
                same = same && got_a == got_b && on->error() == alone->error() && (!got_a || a == b);
                failed += got_a ? 0 : 1;
            }
            CHECK(same);
            CHECK((failed != 0) == (std::string(name) == "bytes.chd"));
        }
    }

    // the CHD reads as a disc: frame 16's descriptor, the root, a file across hunks
    std::string error;
    auto image = DiscImage::open(chd, error);
    CHECK(image != nullptr);
    if (!image) {
        std::fprintf(stderr, "  %s\n", error.c_str());
        return;
    }
    std::string boot;
    CHECK(ps1_disc_level_set(*image, boot, error) == ls::kThps4 && boot == "SLUS_014.85");
    auto wad = NeversoftWad::open(*image, error);
    CHECK(wad && wad->entries().size() == 33);
    std::vector<std::uint8_t> got;
    const auto last = wad ? wad->find("A9XXX_T.TRG") : std::nullopt;
    CHECK(last && wad->read(*last, got) && std::string(got.begin(), got.end()) == files[31].second);

    // the import: every file under its name, the manifest, no _2.psx; again over the first (replaces it)
    const fs::path root = scratch / "Imported";
    LevelImport result;
    std::uint64_t seen = 0, all = 0;
    for (int round = 0; round < 2; ++round) {
        CHECK(import_ps1_levels(chd, root, result, [&](std::uint64_t done, std::uint64_t total) { seen = done; all = total; return true; }, error));
    }
    CHECK(result.set == ls::kThps4 && result.folder == "THPS4" && result.files.size() == 32 && seen == all && all == result.bytes);
    CHECK(result.sound_files == 0 && result.sound_error.empty() && !ps1_levels_sound(root, ls::kThps4));   // no banks on that disc: THPS2's sound
    CHECK(result.gaps == 0 && result.gaps_error.find("gap overlay") != std::string::npos && !ps1_levels_gaps(root, ls::kThps4));   // no overlay: no gaps
    bool same = true;
    for (std::size_t k = 0; k < 32; ++k) same = same && read_file(root / "THPS4" / files[k].first) == files[k].second;
    CHECK(same && !fs::exists(root / "THPS4" / "a1col_2.psx") && !fs::exists(root / "THPS4.part"));
    const std::string manifest = read_file(root / "THPS4" / "manifest.ini");
    CHECK(manifest.find("boot = SLUS_014.85") != std::string::npos &&
          manifest.find("a1col_g.psx = " + std::to_string(files[0].second.size()) + " " + sha256_bytes(files[0].second.data(), files[0].second.size())) !=
              std::string::npos);

    // with the bank (L6): the WAVs under sound/, the .sfx beside the levels, the manifest's [sound]
    {
        auto with_sound = files;
        with_sound.emplace_back("sub.vab", ps1_test_vab());
        with_sound.emplace_back("sub.sfx", ps1_test_sfx());
        write_image(scratch / "sound.iso", build_ps1_iso("SLUS_014.85", with_sound), 2048, 0);
        CHECK(import_ps1_levels(scratch / "sound.iso", scratch / "ImportedSound", result, {}, error) && result.sound_files == 3);
        const fs::path set = scratch / "ImportedSound" / "THPS4";
        CHECK(fs::file_size(set / "sound" / "ps1_sub_0_0.wav") == 44 + 56 * 4 * 2 && read_file(set / "sub.sfx") == ps1_test_sfx() &&
              ps1_levels_sound(scratch / "ImportedSound", ls::kThps4) && read_file(set / "manifest.ini").find("[sound]\nsound/ps1_sub_0_0.wav = 492\n") != std::string::npos);
    }

    // with the goals (THPS4career F2): goals4.bin and the two item models, in the manifest and seen; without a model, or with another exe, the levels alone
    {
        namespace t4 = opentony::runtime::thps4;
        CHECK(result.goal_levels == 0 && !result.goals_error.empty() && !ps1_levels_goals(root, ls::kThps4) && ps1_levels_imported(root, ls::kThps4));   // an import without them
        const t4::fixture::Disc made = t4::fixture::disc();
        const std::string exe(made.exe.begin(), made.exe.end());
        auto with_goals = files;
        with_goals.emplace_back("#9eb19417", std::string(made.overlay.begin(), made.overlay.end()));
        with_goals.emplace_back("sk4items.psx", "items");
        const fs::path set = scratch / "ImportedGoals" / "THPS4";
        write_image(scratch / "goals_short.iso", build_ps1_iso("SLUS_014.85", with_goals, exe), 2048, 0);
        CHECK(import_ps1_levels(scratch / "goals_short.iso", scratch / "ImportedGoals", result, {}, error) && result.goal_levels == 0 &&
              result.goals_error == "the disc lacks skmedals.psx" && !fs::exists(set / t4::kFile) && !fs::exists(set / "sk4items.psx"));
        with_goals.emplace_back("skmedals.psx", "medals");
        write_image(scratch / "goals.iso", build_ps1_iso("SLUS_014.85", with_goals, exe), 2048, 0);
        CHECK(import_ps1_levels(scratch / "goals.iso", scratch / "ImportedGoals", result, {}, error) && result.goal_levels == 8 && result.goals_error.empty() &&
              ps1_levels_goals(scratch / "ImportedGoals", ls::kThps4) && result.files.size() == 32);
        const std::string goals = read_file(set / t4::kFile);
        CHECK(t4::parse_goals({goals.begin(), goals.end()}).levels.size() == 8 && read_file(set / "sk4items.psx") == "items" && read_file(set / "sk4medal.psx") == "medals");
        CHECK(read_file(set / "manifest.ini").find("[goals]\ngoals4.bin = " + std::to_string(goals.size()) + " " + sha256_bytes(goals.data(), goals.size()) +
                                                   "\nsk4items.psx = 5 ") != std::string::npos);
        {   // the Progress pages' THPS4 career (THPS4career F7) over it: the goals with their stand-ins, each skater's; no save, damaged lines, no import; nothing written
            opentony::thps4_progress::Progress p;
            const fs::path saves = scratch / "saves4";
            fs::create_directories(saves);
            p.load(set / t4::kFile, saves, false);
            CHECK(!p.empty() && p.goals_of(32) == 28 && p.goals_of(39) == 0 && p.goals_of(31) == 0 && p.goals_of(40) == 0 && p.goals_of(3) == 0);
            CHECK(p.totals(0).goals == 0 && p.totals(0).goals_of == 7 * 28 && p.totals(0).open == 1 && p.level_completion(32) == std::pair(0, 28) && p.opened_by(32).size() == 19);
            CHECK(p.rows(32).size() == 28 && p.rows(32)[0].name == "A Goal" && p.rows(39).empty() && p.missing(0, 32).size() == 28 && !fs::exists(saves / "arcade_career4.tsv"));
            const std::string text = "# THPSource2 arcade career THPS4 v1\nskater\tlevel\tbought\tpaid\tgoals\titems\n0\t0\t0\t0\t536870919\t0\n0\t1\t1\t2\t1\t0\n16\t0\t0\t0\t7\t0\n"
                                     "3\t0\t0\t0\t1\t0\nrubbish\n5\t0\t0\t0\n5\t9\t0\t0\t1\t0\n40\t0\t0\t0\t1\t0\n";
            std::ofstream(saves / "arcade_career4.tsv", std::ios::binary) << text;
            p.load(set / t4::kFile, saves, true);
            const auto t = p.totals(0);
            CHECK(t.goals == 4 && t.silver == 1 && t.medals() == 1 && t.points == 4 + 2 - 2 && t.open == 2 && t.levels == 0 && p.totals(5).goals == 0 && p.totals(-1).goals == 0);
            // the medals beside the other games' (the first level's contest got with silver; then the second's with gold)
            opentony::stats::SkaterMedals others;
            others.golds = 2, others.levels = 9, others.gold_levels = {2, 5};
            const auto medals = p.with_medals(others, 0);
            CHECK(medals.golds == 2 && medals.silvers == 1 && medals.levels == 9 + t.contests && medals.gold_levels.size() == 2 && p.with_medals(others, 5).silvers == 0);
            {
                const fs::path golds = scratch / "saves4gold";
                fs::create_directories(golds);
                std::ofstream(golds / "arcade_career4.tsv", std::ios::binary) << text << "0\t1\t1\t2\t" << (1u << 28 | 1u) << "\t0\n";
                opentony::thps4_progress::Progress won;
                won.load(set / t4::kFile, golds, true);
                const auto with = won.with_medals(others, 0);
                CHECK(with.golds == 3 && with.silvers == 1 && with.gold_levels == (std::vector<int>{2, 5, 33}));
                // a level's contest is one of its goals: its gold shown as both, counted once
                t4::Goals judged = t4::parse_goals({goals.begin(), goals.end()});
                judged.levels[1].goals[0].type = t4::kContest;
                const std::vector<std::uint8_t> bytes = t4::write_goals(judged);
                std::ofstream(golds / "judged.bin", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                won.load(golds / "judged.bin", golds, true);
                const auto share = won.share(0);
                CHECK(share.golds == 1 && share.golds_total == 1 && share.goals == won.totals(0).goals && share.goals > 1 && share.got() == share.goals && share.total() == 7 * 28);
                CHECK(won.gold_skaters(33) == std::vector<int>{0} && !won.gold_skaters(32) && !won.gold_skaters(39) && !won.gold_skaters(2) && won.share(5).golds == 0);
            }
            CHECK(p.goals_got(0, 32) == 3 && p.medal(0, 32) == 2 && p.open(0, 33) && !p.open(3, 33) && p.opened_by(33) == std::vector<int>{0} && p.missing(0, 32).size() == 25);
            CHECK(p.level_completion(32) == std::pair(3, 28) && p.goals_got_by_all(32) == 4 && p.rows(32)[0].skaters == (std::vector<int>{0, 3}));   // (16, the skater the game never offers, is not counted)
            CHECK(read_file(saves / "arcade_career4.tsv") == text);
            p.load({}, saves, true);
            CHECK(p.with_medals(others, 0).levels == 9 && p.with_medals(others, 0).silvers == 0);
            CHECK(p.empty() && p.totals(0).goals == 0 && p.totals(0).goals_of == 0 && p.level_completion(32) == std::pair(0, 0) && p.rows(32).empty() && !p.open(0, 32));
            p.load(set / "manifest.ini", saves, true);   // not a goals4.bin
            CHECK(p.empty());
        }
        std::ofstream(set / t4::kFile, std::ios::binary | std::ios::trunc) << goals.substr(0, goals.size() - 1);   // damaged: asked for again
        CHECK(!ps1_levels_goals(scratch / "ImportedGoals", ls::kThps4));
        write_image(scratch / "goals_exe.iso", build_ps1_iso("SLUS_014.85", with_goals, std::string(4096, '\1')), 2048, 0);
        CHECK(import_ps1_levels(scratch / "goals_exe.iso", scratch / "ImportedGoals", result, {}, error) && result.goal_levels == 0 && !result.goals_error.empty() &&
              !fs::exists(set / t4::kFile) && result.files.size() == 32);
    }

    // the same disc as a raw .bin and its .cue
    write_image(scratch / "thps4.bin", disc, 2352, 24);
    std::ofstream(scratch / "thps4.cue") << "FILE \"thps4.bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n";
    CHECK(import_ps1_levels(scratch / "thps4.cue", scratch / "Imported2", result, {}, error) && result.files.size() == 32);
    CHECK(read_file(scratch / "Imported2" / "THPS4" / "a9xxx_t.trg") == files[31].second);
    // the same as an uncompressed CHD (chdman -c none: a map of offsets, no CRCs)
    {
        constexpr std::uint32_t kHunk = 2448 * 8;
        const std::size_t hunks = (disc.size() + 7) / 8 + 1;
        const auto put = [](std::string& to, std::size_t at, std::uint64_t value, int bytes) {
            for (int b = 0; b < bytes; ++b) to[at + static_cast<std::size_t>(b)] = static_cast<char>(value >> (8 * (bytes - 1 - b)));
        };
        std::string file((124 + hunks * 4 + kHunk - 1) / kHunk * kHunk, '\0');
        const std::size_t first = file.size() / kHunk;
        std::memcpy(file.data(), "MComprHD", 8);
        put(file, 8, 124, 4), put(file, 12, 5, 4), put(file, 32, static_cast<std::uint64_t>(hunks) * kHunk, 8), put(file, 40, 124, 8), put(file, 56, kHunk, 4), put(file, 60, 2448, 4);
        for (std::size_t h = 0; h + 1 < hunks; ++h) put(file, 124 + 4 * h, first + h, 4);   // (the last: zeros)
        for (const auto& sector : disc) {
            file.append(24, '\0').append(reinterpret_cast<const char*>(sector.data()), 2048).append(2448 - 24 - 2048, '\0');
        }
        file.resize((first + hunks - 1) * kHunk, '\0');
        std::ofstream(scratch / "plain.chd", std::ios::binary) << file;
        CHECK(import_ps1_levels(scratch / "plain.chd", scratch / "ImportedPlain", result, {}, error) && result.files.size() == 32);
        CHECK(read_file(scratch / "ImportedPlain" / "THPS4" / "a9xxx_t.trg") == files[31].second);
    }
    // what a crash in the middle of an import leaves: the old import comes back, a half-made one goes once it is old
    {
        const fs::path at = scratch / "ImportedCrash";
        fs::create_directories(at / "THPS4.old");
        fs::create_directories(at / "THPS3.old");
        fs::create_directories(at / "THPS3");
        fs::create_directories(at / "THPS4.part");
        fs::create_directories(at / "THPS1.part");
        std::ofstream(at / "THPS4.old" / "manifest.ini") << "x";
        std::ofstream(at / "disc.part.bin") << "x";
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours(2);
        fs::last_write_time(at / "THPS4.part", old);
        fs::last_write_time(at / "disc.part.bin", old);
        tidy_imports(at);
        CHECK(ps1_levels_imported(at, ls::kThps4) && !fs::exists(at / "THPS4.old") && !fs::exists(at / "THPS3.old") && fs::exists(at / "THPS3"));
        CHECK(!fs::exists(at / "THPS4.part") && !fs::exists(at / "disc.part.bin") && fs::exists(at / "THPS1.part"));
        tidy_imports(scratch / "no such folder");
    }
    // again over it: the old folder steps aside whole and is gone afterwards
    std::ofstream(scratch / "Imported2" / "THPS4" / "stale.bin") << "x";
    CHECK(import_ps1_levels(scratch / "thps4.cue", scratch / "Imported2", result, {}, error) && !fs::exists(scratch / "Imported2" / "THPS4" / "stale.bin") &&
          fs::exists(scratch / "Imported2" / "THPS4" / "a9xxx_t.trg") && !fs::exists(scratch / "Imported2" / "THPS4.old") && !fs::exists(scratch / "Imported2" / "THPS4.part"));

    // a zip of it (a drop is told by the track's head); an unpacked image never stays; a zip of the PC game, or of no disc, is not one
    {
        const std::string bin = read_file(scratch / "thps4.bin");
        write_zip(scratch / "thps4.zip", {{"thps4.cue", "FILE \"thps4.bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n", true}, {"thps4.bin", bin, true}});
        write_zip(scratch / "thps4chd.zip", {{"a/thps4.chd", read_file(chd), true}});
        // past the first look at 4 MB the rest of the track is not unpacked: a tail cut short of its CRC is never reached
        write_zip(scratch / "long.zip", {{"thps4.bin", bin + std::string(12u << 20, '\0'), true}});
        for (const char* name : {"thps4.zip", "thps4chd.zip", "long.zip"}) {
            const fs::path to = scratch / "ImportedZip";
            CHECK(ps1_image_level_set(scratch / name, error) == kPs1Zipped);
            CHECK(import_ps1_levels(scratch / name, to, result, {}, error) && result.set == ls::kThps4 && result.files.size() == 32);
            CHECK(read_file(to / "THPS4" / "a9xxx_t.trg") == files[31].second && std::distance(fs::directory_iterator(to), fs::directory_iterator()) == 1);
            std::string named;
            CHECK(ps1_levels_imported(to, 3, &named) && named == name);
        }
        write_zip(scratch / "plain.zip", {{"plain.iso", read_file(scratch / "plain.iso"), true}});
        CHECK(ps1_image_level_set(scratch / "plain.zip", error) == -1 && ps1_image_level_set(scratch / "game.zip", error) == -1);
        CHECK(!import_ps1_levels(scratch / "plain.zip", scratch / "ImportedNoZip", result, {}, error) && error.find("no PlayStation or Dreamcast disc image") != std::string::npos);
        write_zip(scratch / "thps2ps1.zip", {{"d.iso", [&] { write_image(scratch / "d.iso", build_ps1_iso("SLUS_010.66", files), 2048, 0); return read_file(scratch / "d.iso"); }(), true}});
        CHECK(!import_ps1_levels(scratch / "thps2ps1.zip", scratch / "ImportedNoZip", result, {}, error) && error.find("THPS2's PSX disc") != std::string::npos);
        CHECK(!import_ps1_levels(scratch / "long.zip", scratch / "ImportedNoZip", result, [](std::uint64_t, std::uint64_t) { return false; }, error) && error == "stopped");
        CHECK(fs::is_empty(scratch / "ImportedNoZip"));
    }

    {   // a file list that points past the disc's end: said to be damaged, not to be another game
        std::string broken = read_file(scratch / "sound.iso");
        const std::uint32_t hash = neversoft_name_hash(files[0].first);
        const char want[4] = {static_cast<char>(hash), static_cast<char>(hash >> 8), static_cast<char>(hash >> 16), static_cast<char>(hash >> 24)};
        const std::size_t at = broken.find(std::string(want, 4));
        CHECK(at != std::string::npos);
        if (at != std::string::npos) broken[at + 7] = '\x7f';
        std::ofstream(scratch / "broken.iso", std::ios::binary) << broken;
        CHECK(ps1_image_level_set(scratch / "broken.iso", error) == 0 && error.find("damaged") != std::string::npos);
    }

    // another region is the same disc by its files
    write_image(scratch / "pal.iso", build_ps1_iso("SLES_039.54", files), 2048, 0);
    CHECK(import_ps1_levels(scratch / "pal.iso", scratch / "ImportedPal", result, {}, error) && result.set == ls::kThps4 && result.files.size() == 32);

    // refusals: another game, THPS2's PSX disc, a level file missing, a stop, a damaged map; nothing written
    const fs::path none = scratch / "ImportedNone";
    write_image(scratch / "other.iso", build_ps1_iso("SLES_012.34", {{"other.psx", "x"}}), 2048, 0);
    CHECK(!import_ps1_levels(scratch / "other.iso", none, result, {}, error) && error.find("not a THPS3 or THPS4 PSX disc") != std::string::npos);
    write_image(scratch / "thps2ps1.iso", build_ps1_iso("SLUS_010.66", files), 2048, 0);
    CHECK(!import_ps1_levels(scratch / "thps2ps1.iso", none, result, {}, error) && error.find("THPS2's PSX disc") != std::string::npos);
    auto short_files = files;
    short_files.erase(short_files.begin() + 5);
    write_image(scratch / "short.iso", build_ps1_iso("SLUS_014.85", short_files), 2048, 0);
    CHECK(!import_ps1_levels(scratch / "short.iso", none, result, {}, error) && error.find("a2sfp_l.psx") != std::string::npos);
    CHECK(!import_ps1_levels(chd, none, result, [](std::uint64_t, std::uint64_t) { return false; }, error) && error == "stopped");
    CHECK(!fs::exists(none / "THPS4") && !fs::exists(none / "THPS4.part"));
    write_chd(scratch / "damaged.chd", disc, true);
    CHECK(DiscImage::open(scratch / "damaged.chd", error) == nullptr && error.find("hunk map is damaged") != std::string::npos);
    CHECK(!import_ps1_levels(scratch / "plain.iso", none, result, {}, error) && error.find("PC disc") != std::string::npos);

    // the launcher's drop (L5): a PSX disc is told from the PC game's files; the imported set is seen and removed
    CHECK(ps1_image_level_set(scratch / "thps4.cue", error) == 3 && ps1_image_level_set(chd, error) == 3);
    CHECK(ps1_image_level_set(scratch / "pal.iso", error) == 3 && ps1_image_level_set(scratch / "other.iso", error) == 0);
    CHECK(ps1_image_level_set(scratch / "plain.iso", error) == -1 && ps1_image_level_set(scratch, error) == -1);
    std::string from;
    CHECK(ps1_levels_imported(root, 3, &from) && from == chd.filename().string() && !ps1_levels_imported(root, 2) && !ps1_levels_imported(none, 3));
    // a level file cut short, changed in length or gone: the game refuses the set, so the launcher must not offer it
    const fs::path level = root / "THPS4" / ls::imported_files(ls::kThps4, levels[3])[1];
    CHECK(ps1_levels_whole(root, 3) && ps1_levels_whole(root, ls::kThps1) && !ps1_levels_whole(none, 3));
    const auto size = fs::file_size(level);
    fs::resize_file(level, size / 2);
    CHECK(!ps1_levels_whole(root, 3) && ps1_levels_imported(root, 3));
    fs::resize_file(level, size);
    CHECK(ps1_levels_whole(root, 3));
    fs::rename(level, scratch / "away.psx");
    CHECK(!ps1_levels_whole(root, 3));
    fs::rename(scratch / "away.psx", level);
    CHECK(remove_ps1_levels(scratch / "Imported2", 3, error) && !ps1_levels_imported(scratch / "Imported2", 3) && !fs::exists(scratch / "Imported2" / "THPS4"));
}

// A bank of two tones over one VAG (THPS4's "sub"), and its .sfx: id 1 looping at tuning 60, id 450 (past the bank table) at volume 2.0
std::string ps1_test_vab() {
    std::string v(0x20 + 128 * 16 + 16 * 32 + 512, '\0');
    auto at16 = [&](std::size_t at, std::uint16_t x) { v[at] = static_cast<char>(x); v[at + 1] = static_cast<char>(x >> 8); };
    std::memcpy(v.data(), "pBAV", 4);
    at16(0x12, 1);                       // one program
    at16(0x14, 2);                       // two tones
    at16(0x16, 1);                       // one VAG
    v[0x20] = 2;                         // program 0: two tones, volume 127
    v[0x21] = 127;
    const std::size_t tones = 0x20 + 128 * 16;
    v[tones + 2] = 127;                  // tone 0: volume 127, centre 84 (11025 Hz), VAG 1
    v[tones + 4] = 84;
    at16(tones + 22, 1);
    v[tones + 32 + 2] = 127;             // tone 1: centre 72 (22050 Hz), VAG 1
    v[tones + 32 + 4] = 72;
    at16(tones + 32 + 22, 1);
    at16(tones + 16 * 32 + 2, 4);        // VAG 1: 32 bytes
    std::string block(16, '\0');
    for (int k = 2; k < 16; ++k) block[k] = 0x11;        // filter 0, shift 0: 28 samples of 4096
    std::string last(16, '\0');
    last[1] = 1;                                           // the end
    for (int k = 2; k < 16; ++k) last[k] = 0x77;           // 28 samples of 28672
    return v + block + last;
}
std::string ps1_test_sfx() {
    std::string s;
    auto entry = [&](unsigned char loop, unsigned char tone, unsigned char tuning, std::uint16_t volume, std::uint16_t id) {
        const unsigned char e[16] = {loop, 0, tone, tuning, 0, 0x10, static_cast<unsigned char>(volume), static_cast<unsigned char>(volume >> 8),
                                     static_cast<unsigned char>(id), static_cast<unsigned char>(id >> 8), 0, 0, 0, 0, 0, 0};
        s.append(reinterpret_cast<const char*>(e), 16);
    };
    entry(0xfe, 0, 60, 4096, 1);
    entry(0, 1, 70, 8192, 450);
    return s + std::string(4, '\xff');
}

void test_ps1_sound() {
    namespace ls = opentony::runtime::level_set;
    const std::string vab_text = ps1_test_vab(), sfx_text = ps1_test_sfx();
    const std::vector<std::uint8_t> vab(vab_text.begin(), vab_text.end()), sfx(sfx_text.begin(), sfx_text.end());
    // the .sfx and the VAB
    const auto sounds = ls::parse_ps1_sfx(sfx);
    CHECK(sounds.size() == 2 && sounds[0].loop && sounds[0].id == 1 && sounds[0].volume == 4096 && sounds[0].tuning == 60 && !sounds[1].loop &&
          sounds[1].tone == 1 && sounds[1].id == 450 && sounds[1].volume == 8192);
    CHECK(ls::parse_ps1_sfx(std::vector<std::uint8_t>(sfx.begin(), sfx.end() - 4)).empty());   // no end word
    Vab parsed;
    std::string error;
    CHECK(parse_vab(vab, parsed, error) && parsed.tones.size() == 2 && parsed.vags.size() == 1 && parsed.vags[0].second == 32 && parsed.tones[1].centre == 72);
    const auto pcm = decode_vag(vab.data() + parsed.vags[0].first, 32);
    CHECK(pcm.size() == 56 && pcm[0] == 4096 && pcm[27] == 4096 && pcm[28] > 4096 && pcm[55] > 28000);   // the second block's filter 0: 28672
    // the WAVs: one a tone, 44100 Hz, resampled from the tone's rate at note 60
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> wavs;
    std::vector<std::uint8_t> kept;
    CHECK(ps1_bank_wavs("sub", vab, sfx, wavs, kept, error) && kept == sfx && wavs.size() == 2 && wavs[0].first == "ps1_sub_0_0.wav" && wavs[1].first == "ps1_sub_0_1.wav");
    auto u32 = [](const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | b[at + 3] << 24); };
    CHECK(wavs.size() == 2 && u32(wavs[0].second, 24) == 44100 && u32(wavs[0].second, 40) == 56 * 4 * 2 && u32(wavs[1].second, 40) == 56 * 2 * 2);
    auto missing = sfx;
    missing[16 + 2] = 5;   // a tone the VAB lacks: its entry left out
    CHECK(ps1_bank_wavs("sub", vab, missing, wavs, kept, error) && wavs.size() == 1 && kept.size() == 20 && ls::parse_ps1_sfx(kept).size() == 1);
    missing[2] = 5;        // none it has
    CHECK(!ps1_bank_wavs("sub", vab, missing, wavs, kept, error) && error.find("none of the samples") != std::string::npos);
    // the bank records: THPS4's one bank at 4, id 450 under the highest id nothing names (399), the end; the rows name bank 4 ("hangar")
    CHECK(ls::imported_banks(ls::kThps4) == std::vector<std::string>{"sub"} && ls::imported_banks(ls::kThps3).size() == 9 && ls::imported_banks(ls::kThps3)[8] == "down");
    const ls::SoundBanks banks = ls::imported_sound_banks(ls::kThps4, {sfx}, nullptr);
    CHECK(banks.writes.size() == 1 && banks.writes[0].address == ls::kVabLookup + 4 * ls::kBankBytes && banks.aliases.size() == 1 && banks.aliases[0].first == 450 &&
          banks.aliases[0].second == 399);
    if (banks.writes.size() == 1) {
        const auto& b = banks.writes[0].bytes;
        float volume = 0;
        std::memcpy(&volume, b.data() + 52 + 4, 4);
        CHECK(u32(b, 0) == 1 && u32(b, 8) == 60 && std::string(reinterpret_cast<const char*>(b.data() + 12)) == "ps1_sub_0_0" && u32(b, 44) == 1);
        CHECK(u32(b, 52) == 399 && volume == 2.0f && u32(b, 52 + 8) == 70 && u32(b, 52 + 44) == 0 && u32(b, 104) == 0xffffffffu);
    }
    ls::set_sound_aliases(banks.aliases);
    CHECK(ls::sound_alias(450) == 399 && ls::sound_alias(451) == -1);
    ls::set_sound_aliases({});
    CHECK(ls::sound_alias(450) == -1 && ls::imported_sound_banks(ls::kThps3, {sfx}, nullptr).writes.empty());   // THPS3 needs its nine
    const auto rows = ls::imported_writes(ls::kThps4, true);
    const auto strings = std::find_if(rows.begin(), rows.end(), [](const ls::Write& w) { return w.address == ls::kStrings; });
    CHECK(strings != rows.end() && std::string(strings->bytes.begin(), strings->bytes.end()).find(std::string("hangar\0", 7)) != std::string::npos &&
          std::string(strings->bytes.begin(), strings->bytes.end()).find("school2") == std::string::npos);
    CHECK(ls::ps1_sound_file("ps1_sub_0_1.wav") && !ls::ps1_sound_file("ps1_.wav") && !ls::ps1_sound_file("rollwooda.wav"));
}

// The person's own discs (OPENTONY_PS1_DISCS: a folder with "Tony Hawk's Pro Skater 3 (USA).chd" and "... 4 (USA).chd"); skipped without it
void test_ps1_gaps() {
    namespace ls = opentony::runtime::level_set;
    // a table of THPS2's PSX records: a header, two gaps; names after it
    const auto put = [](std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t kind, std::uint16_t id, std::uint16_t points, std::uint32_t name) {
        const std::uint32_t w[3] = {kind, static_cast<std::uint32_t>(id) | static_cast<std::uint32_t>(points) << 16, name};
        for (int k = 0; k < 12; ++k) d[at + k] = static_cast<std::uint8_t>(w[k / 4] >> (8 * (k % 4)));
    };
    const auto text = [](std::vector<std::uint8_t>& d, std::size_t at, const char* s) { std::copy(s, s + std::strlen(s) + 1, d.begin() + static_cast<std::ptrdiff_t>(at)); };
    // THPS3: the exe, the table at 0x800bd108 = file +0xad908, the end row kind 0 id 0xffff
    std::vector<std::uint8_t> exe(0xae000, 0);
    const std::uint32_t load = 0x80010000 - 0x800;
    text(exe, 0xadc00, "AIR GAPS");
    text(exe, 0xadc10, "[Flyin High!]");
    text(exe, 0xadc20, "[carwash]");
    put(exe, 0xad908, 0x80, 0xfffe, 0, load + 0xadc00);
    put(exe, 0xad914, 0x13, 1000, 250, load + 0xadc10);
    put(exe, 0xad920, 0x20013, 1001, 500, load + 0xadc20);
    put(exe, 0xad92c, 0, 0xffff, 0, 0);
    std::string why;
    auto rows = ps1_exe_gaps(exe, why);
    CHECK(rows.size() == 3 && rows[0].header() && rows[0].name == "AIR GAPS" && rows[2].kind == 0x20013 && rows[2].id == 1001 && rows[2].points == 500 &&
          rows[2].name == "[carwash]");
    put(exe, 0xad92c, 0x13, 1002, 100, 0x12345678);   // no end row
    CHECK(ps1_exe_gaps(exe, why).empty() && why.find("THPS3") != std::string::npos);
    // THPS4: an overlay, name pointers offsets into it, empty slots and strings between the blocks skipped
    std::vector<std::uint8_t> ov(0x400, 0);
    text(ov, 0x300, "AIR GAPS");
    text(ov, 0x310, "[OVER THE TRENCH]");
    text(ov, 0x330, "GRIND GAPS");
    text(ov, 0x340, "[TOP RAIL]");
    put(ov, 0x100, 0x80, 0xfffe, 0, 0x300);
    put(ov, 0x10c, 0x117, 1104, 250, 0x310);
    text(ov, 0x150, "[Quarter strings between blocks]");
    put(ov, 0x1a4, 0x80, 0xfffe, 0, 0x330);
    put(ov, 0x1b0, 0x37, 2001, 150, 0x340);
    rows = ps1_overlay_gaps(ov, why);
    CHECK(rows.size() == 4 && rows[1].id == 1104 && rows[1].name == "[OVER THE TRENCH]" && rows[2].name == "GRIND GAPS" && rows[3].points == 150);
    CHECK(ps1_overlay_gaps(std::vector<std::uint8_t>(64, 0), why).empty());
    // gaps.bin round trip; a cut file is refused
    const auto file = ls::write_imported_gaps(rows);
    const auto back = ls::parse_imported_gaps(file);
    CHECK(back.size() == 4 && back[1].kind == 0x117 && back[1].name == "[OVER THE TRENCH]" && back[3].id == 2001);
    CHECK(ls::parse_imported_gaps(std::vector<std::uint8_t>(file.begin(), file.end() - 1)).empty() && ls::parse_imported_gaps({}).empty());
}

// THPS3's goals (THPS3goals G2): a synthetic level table found by "aafoun_T", rows read while +0x14 names an "aa..._T" world; goals.bin round trip
void test_ps1_goals() {
    namespace ls = opentony::runtime::level_set;
    const std::uint32_t load = 0x80010000 - 0x800;
    std::vector<std::uint8_t> exe(0x3000, 0);
    const auto put = [&](std::size_t at, std::uint32_t v) { for (int k = 0; k < 4; ++k) exe[at + k] = static_cast<std::uint8_t>(v >> (8 * k)); };
    const auto text = [&](std::size_t at, const char* s) { std::copy(s, s + std::strlen(s) + 1, exe.begin() + static_cast<std::ptrdiff_t>(at)); return load + static_cast<std::uint32_t>(at); };
    const std::uint32_t foun = text(0x2000, "aafoun_T");
    const std::uint32_t la = text(0x2010, "aaLA_T");
    const std::uint32_t high = text(0x2020, "High Score - 10,000");
    const std::uint32_t valves = text(0x2040, "VALVES");
    const std::uint32_t unjam = text(0x2050, "Valves Unjammed");
    const std::size_t row = 0x400;
    put(row + 0x14, foun);
    put(row + 0x174 + 0x14, la);
    put(row + 0x174 + 0xc, 1);
    put(row + 0x174 + 0x44, 4);
    put(row + 0x174 + 0x18, 50000); put(row + 0x174 + 0x1c, 35000); put(row + 0x174 + 0x20, 20000);   // LA made a contest: judges and purses (C3)
    put(row + 0x174 + 0x24, 20000); put(row + 0x174 + 0x28, 7000); put(row + 0x174 + 0x2c, 3000);
    for (std::size_t r : {row, row + 0x174}) {
        for (int g = 0; g < 10; ++g) put(r + 0x80 + g * 0x18, 0xffffffffu);
    }
    put(row + 0x80, 0); put(row + 0x84, 10000); put(row + 0x8c, 100); put(row + 0x90, high);
    put(row + 0x98, 4); put(row + 0x9c, 5); put(row + 0xa0, valves); put(row + 0xa4, 150); put(row + 0xa8, unjam);
    std::string why;
    auto levels = ps1_exe_goals(exe, why);
    CHECK(levels.size() == 2 && levels[0].world == "aafoun_T" && levels[1].world == "aaLA_T" && levels[1].contest == 1 && levels[1].open_goals == 4);
    CHECK(levels.size() == 2 && levels[0].goals[0].type == 0 && levels[0].goals[0].count == 10000 && levels[0].goals[0].text == "High Score - 10,000" &&
          levels[0].goals[1].type == 4 && levels[0].goals[1].noun == "VALVES" && levels[0].goals[1].cash == 150 && levels[0].goals[2].type == -1);
    const auto file = ls::write_imported_goals(levels);
    const auto back = ls::parse_imported_goals(file);
    CHECK(back.size() == 2 && back[0].goals[1].text == "Valves Unjammed" && back[0].goals[1].noun == "VALVES" && back[0].goals[2].text.empty() && back[1].world == "aaLA_T");
    CHECK(back.size() == 2 && back[1].judges[0] == 50000 && back[1].judges[2] == 20000 && back[1].purses[0] == 20000 && back[1].purses[2] == 3000 &&
          ls::contest_judged(back[1]) && !ls::contest_judged(back[0]) && file[3] == '2');
    {   // a goals.bin from before C3 ("OTGL", no judges or purses) still reads, its contests not judged
        std::vector<std::uint8_t> old{'O', 'T', 'G', 'L', 1, 0, 0, 0};
        const std::uint32_t words[4] = {0, 1, 0, 0};
        for (std::uint32_t w : words) for (int k = 0; k < 4; ++k) old.push_back(static_cast<std::uint8_t>(w >> (8 * k)));
        for (int g = 0; g < 10; ++g) for (int k = 0; k < 20; ++k) old.push_back(k < 4 || k >= 12 ? 0xff : 0);
        old.insert(old.end(), {'a', 'a', 'r', 'i', 'o', '_', 'T', 0});
        const auto read = ls::parse_imported_goals(old);
        CHECK(read.size() == 1 && read[0].world == "aario_T" && read[0].contest == 1 && read[0].goals[0].type == -1 && !ls::contest_judged(read[0]));
    }
    CHECK(ls::parse_imported_goals(std::vector<std::uint8_t>(file.begin(), file.end() - 1)).empty() && ls::parse_imported_goals({}).empty());
    put(row + 0x90, 0x12345678);   // a text pointer off the exe: no table
    CHECK(ps1_exe_goals(exe, why).empty() && why.find("THPS3") != std::string::npos);
}

void test_real_ps1_discs(const fs::path& scratch) {
    const char* folder = std::getenv("OPENTONY_PS1_DISCS");
    if (folder == nullptr || *folder == '\0') {
        std::printf("launcher_core_test: OPENTONY_PS1_DISCS not set, the THPS3/THPS4 import is checked on built images only\n");
        return;
    }
    const struct { const char* file; int set; std::size_t files; int gaps; } discs[] = {
        {"Tony Hawk's Pro Skater 3 (USA).chd", opentony::runtime::level_set::kThps3, 36, 237},
        {"Tony Hawk's Pro Skater 4 (USA).chd", opentony::runtime::level_set::kThps4, 32, 285}};
    const auto ls_gaps = [](const fs::path& set) {
        std::ifstream in(set / opentony::runtime::level_set::kGapsFile, std::ios::binary);
        const auto rows = opentony::runtime::level_set::parse_imported_gaps(std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {}));
        return static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), [](const auto& r) { return !r.header(); }));
    };
    // every other THPS3 / THPS4 image there, any region, .chd or .zip: the USA disc's import byte for byte, but for the texts of a translated one's goals
    const auto tree = [](const fs::path& root) {
        std::map<std::string, std::string> files;
        for (const auto& e : fs::recursive_directory_iterator(root)) {
            if (e.is_regular_file() && e.path().filename() != "manifest.ini") files[fs::relative(e.path(), root).generic_string()] = read_file(e.path());
        }
        return files;
    };
    std::map<int, std::map<std::string, std::string>> usa;
    namespace im = opentony::runtime::imported;
    constexpr unsigned small = im::kAllKinds & ~im::bit(im::kFilms) & ~im::bit(im::kMusic);   // (the songs and films are checked on the USA discs below)
    for (const auto& d : discs) {
        LevelImport result;
        std::string error;
        if (import_ps1_levels(fs::path(folder) / d.file, scratch / "RealUsa", result, {}, error, small)) usa[d.set] = tree(scratch / "RealUsa" / result.folder);
    }
    for (const auto& e : fs::directory_iterator(folder)) {
        const std::string name = e.path().filename().string(), ext = e.path().extension().string();
        const int set = name.find("Skater 3") != std::string::npos ? 2 : name.find("Skater 4") != std::string::npos ? 3 : 0;   // (THPS1's PSX discs: refused)
        if (ext != ".chd" && ext != ".zip") {
            continue;
        }
        LevelImport result;
        std::string error;
        const auto start = std::chrono::steady_clock::now();
        const int seen = ps1_image_level_set(e.path(), error);
        const auto told = std::chrono::steady_clock::now();
        const bool ok = import_ps1_levels(e.path(), scratch / "RealAny", result, {}, error, small);
        const auto ms = [](auto a, auto b) { return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count()); };
        std::printf("launcher_core_test: %s: %s, told in %d ms, read in %d ms%s%s\n", name.c_str(), ok ? result.boot.c_str() : "refused", ms(start, told),
                    ms(told, std::chrono::steady_clock::now()), error.empty() ? "" : ": ", error.c_str());
        CHECK(seen == (ext == ".zip" ? kPs1Zipped : set) && ok == (set != 0) && (!ok || result.set == set));
        for (int k = 0; ok && k < im::kKindCount; ++k) {
            const auto kind = static_cast<im::Kind>(k);
            CHECK(im::has(result.assets, kind) == (im::offers(set, kind) && (small & im::bit(kind)) != 0));
            if (!result.assets[static_cast<std::size_t>(k)].error.empty()) std::printf("  %s: %s\n", im::kKinds[static_cast<std::size_t>(k)].folder, result.assets[static_cast<std::size_t>(k)].error.c_str());
        }
        if (ok && !usa[set].empty()) {
            auto expected = usa[set];
            auto got = tree(scratch / "RealAny" / result.folder);
            CHECK(result.goal_levels == (set == 2 ? 9 : 8) && result.goals_error.empty() && result.gaps_error.empty() && result.sound_error.empty());
            if (result.boot != "SLUS_014.19" && result.boot != "SLUS_014.85" && result.boot != "SLES_036.45" && result.boot != "SLES_039.54") {
                // translated: the goals' numbers are the USA disc's all the same
                namespace rt = opentony::runtime;
                const auto bytes = [](const std::string& s) { return std::vector<std::uint8_t>(s.begin(), s.end()); };
                if (set == 2) {
                    const auto a = rt::level_set::parse_imported_goals(bytes(expected["goals.bin"])), b = rt::level_set::parse_imported_goals(bytes(got["goals.bin"]));
                    CHECK(a.size() == b.size());
                    for (std::size_t k = 0; k < std::min(a.size(), b.size()); ++k) {
                        CHECK(a[k].world == b[k].world && a[k].contest == b[k].contest && a[k].open_goals == b[k].open_goals && a[k].open_medals == b[k].open_medals);
                        for (int g = 0; g < 10; ++g) {
                            const auto &x = a[k].goals[g], &y = b[k].goals[g];
                            CHECK(x.type == y.type && x.count == y.count && x.cash == y.cash && x.text.empty() == y.text.empty() && (x.type != 5 || x.noun == y.noun));
                        }
                    }
                } else {
                    const auto a = rt::thps4::parse_goals(bytes(expected["goals4.bin"])), b = rt::thps4::parse_goals(bytes(got["goals4.bin"]));
                    CHECK(a.levels.size() == 8 && b.levels.size() == 8);
                    for (std::size_t k = 0; k < std::min(a.levels.size(), b.levels.size()); ++k) {
                        CHECK(a.levels[k].world == b.levels[k].world && a.levels[k].price == b.levels[k].price && a.levels[k].items == b.levels[k].items);
                        for (std::size_t g = 0; g < rt::thps4::kRows; ++g) {
                            const auto &x = a.levels[k].goals[g], &y = b.levels[k].goals[g];
                            CHECK(x.type == y.type && x.argument == y.argument && x.noun_count == y.noun_count && x.always == y.always && x.stat_point == y.stat_point &&
                                  x.seconds == y.seconds && x.skater == y.skater && x.needs == y.needs && (x.type != rt::thps4::kTrickGap || x.noun == y.noun));
                        }
                    }
                }
                for (const char* goals : {"goals.bin", "goals4.bin"}) {
                    expected.erase(goals);
                    got.erase(goals);
                }
                for (const char* level : {"a1", "a2", "a3", "a5", "a6", "a7", "a8", "a9", "aa"}) {   // (words are drawn into THPS4's loading pictures)
                    expected.erase(std::string("pictures/") + level + "ls1car.bmp");
                    got.erase(std::string("pictures/") + level + "ls1car.bmp");
                }
            }
            for (const char* own : {"tricks/exe.bin"}) {   // each region's program is its own
                expected.erase(own);
                got.erase(own);
            }
            CHECK(got == expected);
            for (const auto& [file, bytes] : expected) {
                if (const auto at = got.find(file); at == got.end() || at->second != bytes) std::printf("  %s differs\n", file.c_str());
            }
        }
        fs::remove_all(scratch / "RealAny");
    }
    // every kind of the USA discs, whole: the counts, the songs' lengths
    if (std::getenv("OPENTONY_PS1_KEEP") != nullptr) {
        const struct { const char* file; int set, styles, decks, songs, films; } whole[] = {{"Tony Hawk's Pro Skater 3 (USA).chd", 2, 0, 0, 12, 19},
                                                                                             {"Tony Hawk's Pro Skater 4 (USA).chd", 3, 0, 0, 16, 21}};
        for (const auto& w : whole) {
            LevelImport result;
            std::string error;
            const auto start = std::chrono::steady_clock::now();
            const bool ok = import_ps1_levels(fs::path(folder) / w.file, std::getenv("OPENTONY_PS1_KEEP"), result, {}, error);
            std::printf("launcher_core_test: %s: %s in %.1f s:", w.file, ok ? "imported" : error.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            for (int k = 0; k < im::kKindCount; ++k) {
                const auto& s = result.assets[static_cast<std::size_t>(k)];
                std::printf(" %d %s (%.1f MB)%s%s", s.count, im::kKinds[static_cast<std::size_t>(k)].many, static_cast<double>(s.bytes) / 1048576.0, s.error.empty() ? "," : ": ", s.error.c_str());
            }
            std::printf("\n");
            CHECK(ok && result.assets[im::kMusic].count == w.songs && result.assets[im::kFilms].count == w.films);
        }
    }
    for (const auto& d : discs) {
        const fs::path image = fs::path(folder) / d.file;
        if (!fs::exists(image)) {
            std::printf("launcher_core_test: %s absent, skipped\n", d.file);
            continue;
        }
        LevelImport result;
        std::string error;
        const bool ok = import_ps1_levels(image, scratch / "RealImported", result, {}, error, small);
        CHECK(ok && result.set == d.set && result.files.size() == d.files && result.sound_error.empty() && result.sound_files > 0);   // the levels' sound (L6)
        CHECK(result.gaps == d.gaps && ps1_levels_gaps(scratch / "RealImported", d.set) &&   // the gaps (L8)
              ls_gaps(scratch / "RealImported" / opentony::runtime::level_set::imported_folder(d.set)) == static_cast<std::size_t>(d.gaps));
        if (d.set == opentony::runtime::level_set::kThps3) {   // the goals (THPS3goals G2): Foundry .. Downhill
            std::ifstream in(scratch / "RealImported" / opentony::runtime::level_set::imported_folder(d.set) / opentony::runtime::level_set::kGoalsFile, std::ios::binary);
            const auto goals = opentony::runtime::level_set::parse_imported_goals(std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {}));
            CHECK(result.goal_levels == 9 && goals.size() == 9 && goals[0].world == "aafoun_T" && goals[0].goals[6].noun == "Cannonball" &&
                  goals[2].contest == 1 && goals[8].world == "aadnhl_T" && ps1_levels_goals(scratch / "RealImported", d.set));
            CHECK(ps1_levels_items(scratch / "RealImported", d.set) && fs::file_size(scratch / "RealImported" / "THPS3" / "sk3items.psx") == 33616);   // (FixBatchDec22 B3)
            CHECK(goals.size() == 9 && goals[2].judges[0] == 50000 && goals[2].judges[1] == 35000 && goals[2].judges[2] == 20000 && goals[2].purses[0] == 20000 &&
                  goals[7].judges[0] == 100000 && goals[3].open_medals == 1 && goals[7].open_goals == 35);
        }
        if (d.set == opentony::runtime::level_set::kThps4) {   // the goals (THPS4career F2), and that the TRGs' own icons fit them
            namespace t4 = opentony::runtime::thps4;
            const fs::path set = scratch / "RealImported" / "THPS4";
            const auto bytes = [&](const std::string& name) {
                std::ifstream in(set / name, std::ios::binary);
                return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
            };
            const t4::Goals goals = t4::parse_goals(bytes(t4::kFile));
            CHECK(result.goal_levels == 8 && result.goals_error.empty() && ps1_levels_goals(scratch / "RealImported", d.set) && goals.levels.size() == 8 && !goals.free_roam.empty());
            int count = 0;
            const auto* levels = opentony::runtime::level_set::imported_levels(d.set, &count);
            for (std::size_t k = 0; k < goals.levels.size() && static_cast<int>(k) < count; ++k) {
                const t4::Level& level = goals.levels[k];
                CHECK(level.world == levels[k].trg);
                std::array<int, t4::kRows> icons{};
                std::map<int, int> kinds;
                for (const t4::Powerup& p : t4::trg_powerups(bytes(std::string(levels[k].base) + "_t.trg"))) {
                    ++kinds[p.kind];
                    if (t4::icon_kind(p.kind)) {
                        CHECK(p.last < t4::kRows);
                        if (p.last < t4::kRows) {
                            ++icons[p.last];
                            const std::int32_t type = level.goals[p.last].type;
                            CHECK((type != t4::kSkate && type != t4::kCombo) || !p.links.empty());   // (the letters are made by the icon's links)
                        }
                    }
                }
                const bool played = k + 1 < goals.levels.size();   // Little Big World has neither goals nor power-ups
                CHECK(kinds.empty() != played);
                for (std::size_t g = 0; g < t4::kRows; ++g) {
                    CHECK(icons[g] == (played && g < 26 ? 1 : 0) && (level.goals[g].type == t4::kEmpty) == !played);   // an icon each, but the tape and 100%
                }
                for (const int kind : {1, 3, 7, 4, 5, 6, 10, 15}) {   // the letters: an easy and a hard set
                    CHECK(kinds[kind] == (played ? 2 : 0));
                }
                CHECK(kinds[2] == (played ? 4 : 0) && kinds[16] == (played ? 1 : 0));
                CHECK(kinds[0x18] + kinds[0x19] + kinds[0x1a] == static_cast<int>(level.items));
            }
        }
        std::printf("launcher_core_test: %s: %d gaps%s%s\n", d.file, result.gaps, result.gaps_error.empty() ? "" : ": ", result.gaps_error.c_str());
        std::printf("launcher_core_test: %s: %d levels' goals%s%s\n", d.file, result.goal_levels, result.goals_error.empty() ? "" : ": ", result.goals_error.c_str());
        std::printf("launcher_core_test: %s: %d sound files%s%s\n", d.file, result.sound_files, result.sound_error.empty() ? "" : ": ", result.sound_error.c_str());
        if (!ok) {
            std::fprintf(stderr, "  %s: %s\n", d.file, error.c_str());
        }
    }
}

// The styles of the other games (plans PSXAssets.md A4): each skater's own only, the settings, and THPS1's models made to fit (a made-up one)
void test_styles(const fs::path& scratch) {
    namespace styles = opentony::runtime::styles;
    CHECK(styles::parse("thps3:hawk2") == (styles::Ref{3, "hawk2"}) && styles::format({1, "hawk"}) == "thps1:hawk");
    CHECK(!styles::parse("thps2:hawk2") && !styles::parse("thps3:../x") && !styles::parse("thps3:toolongname") && !styles::parse(""));
    // no model of a game belongs to two skaters
    for (const auto& a : styles::kStyles) {
        for (const auto& b : styles::kStyles) {
            CHECK(a.row == b.row || styles::ref_of(a) != styles::ref_of(b));
        }
        CHECK(a.row >= 0 && a.row < static_cast<int>(kSkaterSlots) && !skater_is_custom(a.row));
    }

    const fs::path data = scratch / "style_data", imported = scratch / "style_imported";
    const auto touch = [](const fs::path& path) {
        fs::create_directories(path.parent_path());
        std::ofstream(path) << "x";
    };
    touch(data / "HAWK.PSX");
    touch(data / "HAWK.PSH");
    touch(imported / "THPS3" / "skaters" / "hawk2.psx");
    touch(imported / "THPS3" / "skaters" / "hawk2.psh");
    touch(imported / "THPS4" / "skaters" / "hawk2.psx");   // no .psh: not offered
    const auto tony = skater_styles(data, imported, 0);
    CHECK(tony.size() == 2 && styles::label(*tony[0]) == "THPS1 A" && styles::label(*tony[1]) == "THPS3 A" && skater_styles(data, imported, 1).empty());

    Settings a;
    a.arcade_style_refs[0] = "thps3:hawk2";
    a.arcade_style_refs[1] = "thps4:burnq2";
    a.split_players[0].style = "thps1:hawk";
    a.split_players[1].skater = 1;
    a.split_players[1].style = "thps3:hawk2";   // Tony's on Bob: left out
    IniFile ini;
    write_settings(ini, a);
    Settings b = read_settings(ini);
    CHECK(b.arcade_style_refs == a.arcade_style_refs && b.split_players[0].style == "thps1:hawk" && b.split_players[1].style.empty());
    b.split_start = true;
    std::string rules;
    for (const auto& [name, value] : launch_environment(b, "")) {
        rules = name == "OT_SPLIT_SCREEN" ? value : rules;
    }
    CHECK(rules.find(",style1=thps1:hawk") != std::string::npos && rules.find("style2") == std::string::npos);
    ini.set("Arcade", "ImportedStyles", "thps4:burnq2,thps4:burnq2,junk");   // the first is Bob's, on Tony's row
    CHECK(read_settings(ini).arcade_style_refs[0].empty() && read_settings(ini).arcade_style_refs[1] == "thps4:burnq2" && read_settings(ini).arcade_style_refs[2].empty());

    // a THPS1 file: every part one vertex at its joint, all of them hung from the shoulder's height; two names the wrong way round
    std::vector<std::uint8_t> model;
    const auto u16 = [&](int v) { model.push_back(static_cast<std::uint8_t>(v)); model.push_back(static_cast<std::uint8_t>(v >> 8)); };
    const auto u32 = [&](int v) { u16(v); u16(v >> 16); };
    u16(4), u16(2), u32(0), u32(19);
    std::vector<std::string> names;
    for (const styles::Joint& j : styles::kJoints) {
        names.emplace_back(j.part);
        const bool head = names.back() == "head";
        u32(0), u32(head ? j.x * 4096 : 0), u32(head ? j.y * 4096 : -143 * 4096), u32(head ? j.z * 4096 : 0);
        for (int k = 0; k < 5; ++k) {
            u32(0);
        }
    }
    u32(19);
    const std::size_t first = model.size() + 4 * 19 + 4;
    for (int k = 0; k < 19; ++k) {
        u32(static_cast<int>(first) + k * 44);
    }
    u32(0);
    for (const styles::Joint& j : styles::kJoints) {
        const bool head = std::string(j.part) == "head";
        u16(0), u16(2), u16(0), u16(0), u32(0);
        for (int k = 0; k < 6; ++k) {
            u16(0);
        }
        u32(0);
        u16(head ? 0 : j.x * 16), u16(head ? 0 : (j.y + 143) * 16), u16(head ? 0 : j.z * 16), u16(0);
        u16(0), u16(7), u16(0), u16(2);   // a neighbour's vertex, by number: never moved
    }
    std::vector<std::string> given = names;
    std::swap(given[7], given[8]);   // stomach, chest
    std::vector<std::uint8_t> cut(model.begin(), model.begin() + 700), kept = cut;
    std::vector<std::string> same = given;
    CHECK(!styles::fit_thps1(cut, same) && cut == kept);
    CHECK(styles::fit_thps1(model, given) && given == names);
    bool at_joint = true;
    for (std::size_t k = 0; k < 19; ++k) {
        const std::size_t at = first + k * 44 + 28;
        for (std::size_t b8 = 0; b8 < 6; ++b8) {
            at_joint = at_joint && model[at + b8] == 0;
        }
        at_joint = at_joint && model[at + 10] == 7;
    }
    CHECK(at_joint);
    const std::string psh = styles::write_parts("ots1", {"right_thigh", "head"});
    CHECK(psh.find("#define OTS1PART_X_RIGHT_THIGH") == std::string::npos && psh.find("#define OTS1PART_X_right_thigh\t") == 0 && styles::part_names(psh) == (std::vector<std::string>{"right_thigh", "head"}));
    CHECK(styles::part_names("#define MUSKAPART_BOOMBOX\t\t\t0\n//   parent: x\n#define MUSKAPART_MUSKA_HEAD 1\r\n") == (std::vector<std::string>{"boombox", "head"}));
}

// The deck page's list (plans PSXAssets.md A3) on made-up pictures, and the board in play made from one
void test_deck_library(const fs::path& scratch) {
    namespace decks = opentony::runtime::decks;
    CHECK(decks::parse("thps3:s2dbi01a") == (decks::Ref{3, "s2dbi01a"}) && decks::format({1, "b1hawk01"}) == "thps1:b1hawk01");
    CHECK(!decks::parse("thps5:s2dbi01a") && !decks::parse("thps3:../../ab") && !decks::parse("") && !decks::parse("3"));
    CHECK(decks::board_file({3, "s2dbi01a"}) == "s2gbi01a.bmp" && decks::board_file({1, "b1hawk01"}) == "g1hawk01.bmp" && decks::board_file({1, "hawk"}).empty());

    // a picture of one colour with a square of `mark`, its margin another colour
    const auto picture = [](std::uint32_t colour, std::uint32_t mark, int side, std::uint32_t margin) {
        decks::Picture p{64, 256, std::vector<std::uint32_t>(64 * 256, margin)};
        for (int y = 4; y < 252; ++y) {
            for (int x = 4; x < 60; ++x) {
                p.at(x, y) = x >= 20 && x < 20 + side && y >= 100 && y < 100 + side ? mark : colour;
            }
        }
        return p;
    };
    const decks::Picture red = picture(0xc02020, 0, 0, 0xff00ff);
    decks::Picture back;
    CHECK(decks::decode(decks::encode(red), back) && back.width == 64 && back.height == 256 && back.pixels == red.pixels);
    CHECK(!decks::decode(std::vector<std::uint8_t>(20, 0), back));
    // a PSX disc's 15-bit colours and another margin: the same deck; a mark of 16 x 16 in another colour: not
    CHECK(same_deck(red, picture(0xc02020 & 0xf8f8f8, 0, 0, 0x806040)));
    CHECK(!same_deck(red, picture(0xc02020, 0x2020c0, 16, 0xff00ff)));

    const fs::path data = scratch / "deck_data", imported = scratch / "deck_imported";
    const auto write = [](const fs::path& path, const std::vector<std::uint8_t>& bytes) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    const auto text = [&](const fs::path& path, const std::string& s) { write(path, {s.begin(), s.end()}); };
    write(data / "S2DBI01A.BMP", decks::encode(red));   // Tony Hawk's first
    write(imported / "THPS3" / "decks" / "s2dbi01a.bmp", decks::encode(picture(0xc02020, 0x2020c0, 16, 0)));   // other art under the same name
    write(imported / "THPS3" / "decks" / "s2dcc01a.bmp", decks::encode(red));                                   // THPS2's under another
    write(imported / "THPS3" / "decks" / "s2dzz09q.bmp", decks::encode(picture(0x20c020, 0, 0, 0)));            // unlisted
    write(imported / "THPS3" / "decks" / "s2dze01a.bmp", decks::encode(picture(0xe02c3c, 0, 0, 0)));            // a numbered placeholder
    text(imported / "THPS3" / "decks" / "decks.tsv",
         "file\tname\towner\tslot\ns2dbi01a.bmp\tNew Art\tBam Margera\t0\ns2dcc01a.bmp\tCopy\tBam Margera\t1\ns2dzz09q.bmp\t\t\t-1\ns2dze01a.bmp\t\t\t-1\nmissing.bmp\tGone\t\t-1\n");
    const std::vector<Deck> list = load_decks(data, imported);
    const int first = find_deck(list, {2, "s2dbi01a"}), art = find_deck(list, {3, "s2dbi01a"}), unlisted = find_deck(list, {3, "s2dzz09q"});
    CHECK(first == 0 && art > 0 && unlisted > 0 && find_deck(list, {3, "s2dcc01a"}) == first && find_deck(list, {3, "s2dze01a"}) < 0);
    CHECK(list[0].games == (1u << 2 | 1u << 3) && list[0].skaters.size() == 2 && list[0].skaters[1] == "Bam Margera");
    CHECK(list[static_cast<std::size_t>(unlisted)].name == "THPS3 deck 1" && list[static_cast<std::size_t>(unlisted)].skaters.empty());
    const auto bam = filter_decks(list, 0, "Bam Margera", "Tony Hawk");
    CHECK(bam.size() == 2 && bam[0] == 0 && bam[1] == art);
    const auto three = filter_decks(list, 3, "", "Bam Margera");
    CHECK(three.size() == 3 && three[0] == 0 && three[1] == art && three[2] == unlisted);
    CHECK(describe_deck(data, imported, {3, "s2dzz09q"}).name == "THPS3 deck 1" && describe_deck(data, imported, {3, "s2dbi01a"}).name == "New Art" && describe_deck(data, imported, {3, "s2dqq01a"}).art.empty());

    // a THPS1 board: the art small, the stand-in's trucks and margin
    decks::Picture stand{32, 64, std::vector<std::uint32_t>(32 * 64, 0x808080)}, board;
    CHECK(decks::board_from_art(red, stand, board) && board.at(0, 0) == 0x808080 && board.at(16, 10) == 0x808080 && board.at(16, 30) == 0xc02020);
    CHECK(!decks::board_from_art(stand, stand, board));

    // the settings: a deck by skater row and by player, through the file
    Settings a;
    a.arcade_deck_refs[1] = "thps3:s2dbi01a";
    a.arcade_shuffle_deck = true;
    a.deck_filter_game = 3;
    a.deck_filter_skater = "Bam Margera";
    a.split_players[1].deck = "thps1:b1hawk01";
    a.split_players[0].shuffle_deck = true;
    IniFile ini;
    write_settings(ini, a);
    const Settings b = read_settings(ini);
    CHECK(b.arcade_deck_refs == a.arcade_deck_refs && b.arcade_shuffle_deck && b.deck_filter_game == 3 && b.deck_filter_skater == "Bam Margera" &&
          b.split_players[1].deck == "thps1:b1hawk01" && b.split_players[0].shuffle_deck && b.split_players[0].deck.empty());
    ini.set("Arcade", "ImportedDecks", "junk,thps9:x");
    CHECK(read_settings(ini).arcade_deck_refs == (PerSkater<std::string>{}));
}

// The skaters of the discs (plans PSXAssets.md A5) from made-up imports: who is there, the lists, the settings with and without his disc, his decks and styles, the files
void test_new_skaters(const fs::path& scratch) {
    namespace ns = opentony::runtime::new_skaters;
    namespace im = opentony::runtime::imported;
    const fs::path imported = scratch / "new_skaters", nothing = scratch / "new_skaters_none";
    const auto write = [&](const std::string& file, const std::string& text) {
        fs::create_directories((imported / file).parent_path());
        std::ofstream(imported / file, std::ios::binary) << text;
    };
    const auto model = [&](const std::string& game, const std::string& name) {
        write(game + "/skaters/" + name + ".psx", "x");
        write(game + "/skaters/" + name + ".psh", "x");
    };
    find_new_skaters(nothing);
    const std::vector<int> today = offered_skaters();
    CHECK(today == (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 17, 18, 19, 13, 14, 15}));   // THPS2's order, the bonus ones, the custom ones
    CHECK(skater_list_name(17) == "Officer Dick (bonus)" && skater_list_name(20) == "Bam Margera" && skater_list_name(21) == "Wolverine (bonus)" && skater_list_name(13) == "Custom Skater A" && skater_is_bonus(23) && !skater_is_bonus(20) && !skater_is_bonus(13));
    CHECK(thps2_deck_count() > 100);
    CHECK(today.size() == 19 && today.back() == 15 && !ns::there(20) && opentony::stats::skater_places({}).size() == 19);
    CHECK(ns::number("thps3:bam") == 20 && ns::number("thps4:chef") == 23 && ns::number("thps3:officer") == -1 && ns::number("thps3:nobody") == -1 && ns::number("") == -1);

    im::Skater first;
    first.name = "Disc Name One";
    first.short_name = "One";
    first.face = "face1.bmp";
    first.styles = {{"bam", "bam_l"}};
    first.decks = {"s2dxx01n.bmp", "s2dxx02n.bmp"};
    im::Skater officer = first;
    officer.name = "Officer Dick";
    officer.styles = {{"secret1", ""}};
    officer.decks.clear();
    im::Skater no_model = first;   // in the roster, his model not on the disc
    no_model.styles = {{"secret2", ""}};
    write("THPS3/skaters/roster.tsv", im::write_roster({first, officer, no_model}));
    write("THPS3/decks/decks.tsv", im::write_decks({{"s2dxx01n.bmp", "Deck One", "Disc Name One"}}));
    model("THPS3", "bam");
    model("THPS3", "secret1");
    first.name = "Another Name";
    im::Skater nameless;
    nameless.styles = {{"secret2", ""}};
    write("THPS4/skaters/roster.tsv", im::write_roster({first, nameless}));
    model("THPS4", "bam");
    model("THPS4", "secret2");
    find_new_skaters(imported);
    CHECK(ns::there(20) && !ns::there(21) && !ns::there(22) && ns::there(23));
    CHECK(std::string(skater_label(20)) == "Disc Name One" && std::string(skater_label(23)) == ns::of(23).name);
    CHECK(ns::found(20).styles == (std::vector<std::string>{"thps3:bam", "thps4:bam"}) && ns::found(23).styles == std::vector<std::string>{"thps4:secret2"});
    CHECK(offered_skaters() == (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 20, 17, 18, 19, 23, 13, 14, 15}) && skater_deck_count(20) == 8 && skater_style_count(20) == 1);
    {   // completion counts the skaters there are
        namespace st = opentony::stats;
        CHECK(st::skater_total() == 21 && st::is_counted_skater(20) && !st::is_counted_skater(21) && !st::is_listed_skater(20) && st::skater_count({0, 20, 21}) == 2);
        ns::table()[1].there = ns::table()[2].there = true;
        CHECK(st::skater_total() == 23 && st::skater_count_text(st::skater_count({0, 16, 20, 21})) == "3 / 23 skaters" && offered_skaters().size() == 23);
        CHECK(offered_skaters()[13] == 20 && offered_skaters()[19] == 23 && offered_skaters()[20] == 13);
        st::SavedCareer saved;
        saved.masks[20][0] = 0x008;
        saved.masks[21][5] = 0x400;
        const st::Completion hangar = st::level_completion({}, {}, 0, saved), street = st::level_completion({}, {}, 5, saved);
        CHECK(hangar.goals_total == 10 && hangar.goals == 1 && street.golds_total == 1 && street.golds == 1);
        ns::table()[1].there = ns::table()[2].there = false;
        CHECK(st::level_completion({}, {}, 5, saved).golds == 0);
    }
    CHECK(own_deck_ref(20, 0) == (decks::Ref{3, "s2dxx01n"}) && std::string(skater_deck_name(20, 0)) == "Deck One");
    CHECK(own_deck_ref(20, 2) == own_deck_ref(13, 2) && own_deck_ref(23, 0) == own_deck_ref(13, 0) && !own_deck_ref(20, 8));   // the created skaters' where he has none
    CHECK(deck_owner(17) == "Officer Dick" && deck_owner(20) == "Disc Name One" && deck_owner(0) == "Tony Hawk");
    CHECK(skater_styles(nothing, imported, 20).size() == 2 && skater_styles(nothing, imported, 21).empty());
    CHECK(skater_styles(nothing, imported, 17).size() == 1 && skater_styles(nothing, imported, 17)[0]->game == 3);   // THPS3's Officer Dick: a style of the one there is

    // the settings: by key, his own section, the old keys as they were
    Settings a;
    a.quick_skater = 4;
    IniFile plain;
    write_settings(plain, a);
    CHECK(!plain.get("Skater thps3:bam", "Deck") && plain.get_string("Game", "NewSkater") == "");
    choose_skater(a, 20);
    choose_skater(a.split_players[1], 23);
    a.split_players[1].style = "thps4:secret2";
    a.arcade_decks[20] = 3;
    a.arcade_style_refs[20] = "thps4:bam";
    a.arcade_trucks[20] = 2;
    IniFile ini;
    write_settings(ini, a);
    for (const char* key : {"Decks", "Trucks", "ImportedDecks", "ImportedStyles", "Stats"}) {
        CHECK(ini.get_string("Arcade", key) == plain.get_string("Arcade", key));
    }
    CHECK(ini.get_string("Game", "NewSkater") == "thps3:bam" && ini.get_int("Game", "QuickSkater", -1) == 4 && !ini.get("Skater thps4:chef", "Deck"));
    const Settings b = read_settings(ini);
    CHECK(chosen_skater(b) == 20 && chosen_skater(b.split_players[1]) == 23 && b.split_players[1].style == "thps4:secret2" && b.arcade_decks[20] == 3 &&
          b.arcade_style_refs[20] == "thps4:bam" && b.arcade_trucks[20] == 2);
    ini.set("Skater thps3:bam", "ImportedStyle", "thps3:hawk2");   // another skater's
    ini.set("Skater thps3:bam", "Deck", "77");
    CHECK(read_settings(ini).arcade_style_refs[20].empty() && read_settings(ini).arcade_decks[20] == 7);
    // the disc removed: the THPS2 skater chosen before plays, the setting stays and is written again
    find_new_skaters(nothing);
    CHECK(chosen_skater(b) == 4 && chosen_skater(b.split_players[1]) == b.split_players[1].skater && offered_skaters() == today && !own_deck_ref(20, 8));
    IniFile kept;
    write_settings(kept, b);
    CHECK(kept.get_string("Game", "NewSkater") == "thps3:bam" && kept.get_string("SplitScreen", "P2NewSkater") == "thps4:chef" &&
          kept.get_string("SplitScreen", "P2ImportedStyle") == "thps4:secret2" && kept.get_int("Skater thps3:bam", "Deck", -1) == 3);
    Settings c = b;
    choose_skater(c, 7);
    CHECK(c.new_skater.empty() && c.quick_skater == 7);

    // the files: his number and name in a record, a page of his own; without his disc no total counts him
    CHECK(std::string(opentony::scores::skater_name(20)) == ns::of(20).name && std::string(opentony::scores::skater_name(77)) == "Unknown skater");
    opentony::stats::Visit v;
    v.skater = 20;
    CHECK(opentony::stats::skater_places({v}).size() == 20 && opentony::stats::skater_places({v}).back().id == 20 && opentony::stats::skater_total() == 19 &&
          !opentony::stats::is_counted_skater(20));
}

// The room check before a disc or the game is added: a bare image, a zip of one, and the words
void test_disk_room(const fs::path& scratch) {
    constexpr std::uint64_t kMb = 1u << 20;
    std::string error;
    // THPS4's built disc of test_ps1_levels: no songs or movies on it, so only the rest's share
    const fs::path chd = scratch / "thps4.chd";
    const int set = ps1_image_level_set(chd, error);
    CHECK(set == opentony::runtime::level_set::kThps4 && ps1_import_room(chd, set) == 60 * kMb);
    // in a zip: the image unpacked is on top of it
    const std::string bytes = read_file(chd);
    write_zip(scratch / "room.zip", {{"readme.txt", "hi", true}, {"disc/thps4.chd", bytes, true}});
    CHECK(ps1_image_level_set(scratch / "room.zip", error) == kPs1Zipped && ps1_import_room(scratch / "room.zip", kPs1Zipped) == bytes.size() + 700 * kMb);
    CHECK(ps1_import_room(scratch / "nothing.zip", kPs1Zipped) == 0 && ps1_import_room(scratch / "none.chd", set) == 0);
    // THPS2: a zip of its files, less what is there already; a zipped disc image is there twice for a moment; a zipped installer unpacks to the whole game
    ImportPlan plan = plan_import(scratch / "game.zip");
    const std::uint64_t whole = import_room(plan, scratch / "room.new");
    CHECK(plan.error.empty() && whole == plan.total_bytes() && whole > 0);
    CHECK(!plan.items.empty());
    fs::create_directories(scratch / "room.some");
    std::ofstream(scratch / "room.some" / plan.items[0].target, std::ios::binary) << std::string(static_cast<std::size_t>(plan.items[0].size), 'x');
    CHECK(import_room(plan, scratch / "room.some") == whole - plan.items[0].size);
    plan = plan_import(scratch / "disc.zip");
    CHECK(!plan.unpack.empty() && import_room(plan, scratch / "room.new") == 2 * plan.unpack_bytes);
    plan.inner = "setup.exe";
    CHECK(import_room(plan, scratch / "room.new") == plan.unpack_bytes + 600 * kMb);

    CHECK(room_problem("THPS3", 500 * kMb, 500 * kMb).empty());
    CHECK(room_problem("THPS3", 500 * kMb + 1, 210 * kMb + 5) == "Not enough free space to add THPS3. It needs 501 MB and 210 MB is free.");
    CHECK(room_text(1300 * kMb, true) == "1.3 GB" && room_text(1300 * kMb, false) == "1.2 GB" && room_text(1024 * kMb, true) == "1.0 GB");
    CHECK(free_room(scratch / "not" / "there" / "yet") == free_room(scratch) && free_room(scratch) > 0);
}

int main(int argc, char** argv) {
    const fs::path scratch = fs::temp_directory_path() / ("thpsource2_core_test_" + std::to_string(std::rand()));
    fs::remove_all(scratch);
    fs::create_directories(scratch);
    test_ini();
    test_settings();
    test_files_kept(scratch);
    test_split_screen();
    test_split_rounds();
    test_update_check();
    test_update_release();
    test_change_log();
    test_sha256();
    test_bindings();
    test_moved_default_key();
    test_music(scratch);
    test_xa();
    test_scores(scratch);
    test_stats(scratch);
    test_disc_image(scratch);
    test_folder_import(scratch);
    test_zip(scratch);
    test_scan_folder(scratch);
    test_compression();
    test_exe_identity();
    test_real_installer(scratch);
    test_real_tables();
    test_real_disc(scratch);
    test_ps1_levels(scratch);
    test_disk_room(scratch);
    g_failures += test_dreamcast(scratch);
    g_failures += test_psx6(argc > 1 ? argv[1] : nullptr);
    test_ps1_assets(scratch);
    test_deck_library(scratch);
    test_new_skaters(scratch);
    test_films(scratch);
    test_songs(scratch);
    test_skater_model(scratch, argc > 1 ? argv[1] : nullptr);
    test_styles(scratch);
    test_ps1_sound();
    test_ps1_gaps();
    test_ps1_goals();
    test_real_ps1_discs(scratch);
    test_trick_sets(argc > 1 ? argv[1] : nullptr);
    test_imported_tricks(argc > 1 ? argv[1] : nullptr, argc > 2 ? argv[2] : nullptr);
    test_trophy_board();
    test_trophies(scratch, argc > 1 ? argv[1] : nullptr, argc > 2 ? argv[2] : nullptr);
    fs::remove_all(scratch);
    if (g_failures != 0) {
        std::fprintf(stderr, "launcher_core_test: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("launcher_core_test: ok\n");
    return 0;
}
