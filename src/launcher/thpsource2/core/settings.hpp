// THPSource2 launcher settings: PARTYMOD's partymod.ini schema ([Window], [Graphics], [Miscellaneous], [Gamepad] MovementStick; ported from PARTYMOD's
// config/main.c, MIT licence, see THIRD_PARTY_NOTICES.md) plus the launcher's own [Launcher] section. A partymod.ini can be read as it is.
//
// The key and pad bindings are not kept here: the game reads them from THawk2.ini ([KEYBOARD], [JOYPAD]) and its own Options menu writes them there, so that
// file stays the one place they live (bindings.hpp). PARTYMOD's [Keybinds] and [Gamepad] sections are read only to import them.
#pragma once

#include "ini.hpp"
#include "../../../runtime/cheat_choice.hpp"
#include "../../../runtime/new_skaters.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace thpsource2 {

constexpr int kDetailMaxDistance = 1000;   // object detail at its most: OT_DETAIL_DISTANCE=max
constexpr int kFogOffDistance = 1000;      // Settings::fog_distance with no fog: OT_FOG_DISTANCE=off

enum class WindowMode { Windowed = 0, Borderless = 1, Fullscreen = 2 };
enum class Theme { Dark = 0, Light = 1, System = 2 };   // [Launcher] Theme = dark | light | system (system follows the OS's light or dark setting)
enum class MovementStick { None = -1, Left = 0, Right = 1 };   // PARTYMOD's controllerStick values

// A hotkey the host watches while the game runs ([Hotkeys] of THPSource2.ini; OT_HOTKEY_<NAME> = "key,mods,pad,hold", standalone_platform.cpp): a keyboard key and / or a
// set of controller buttons held together (a combination), either of which fires it. Not the game's own bindings: these are not in [KEYBOARD] / [JOYPAD].
enum class Hotkey { Screenshot = 0, Retry, Quit, Fullscreen, HourBack, HourForward, Weather, NextTrack };   // the hour's two and the weather's: only in a Quick Start with a time of day or a weather (the atmosphere)
constexpr std::size_t kHotkeyCount = 8;
constexpr std::uint32_t kHotkeyCtrl = 1, kHotkeyAlt = 2, kHotkeyShift = 4;   // Binding::mods
constexpr int kHotkeyPadBits = 17;   // the pad mask's bits: SDL's gamepad button numbers 0..14, then 15 the left trigger and 16 the right (OtHalGamepadButton and the standalone's triggers)
struct HotkeyBinding {
    std::uint8_t key = 0;        // the game's key code (DirectInput; 0 = none), the codes of [KEYBOARD]
    std::uint32_t mods = 0;      // kHotkeyCtrl | kHotkeyAlt | kHotkeyShift, held with the key
    std::uint32_t pad = 0;       // controller buttons that must all be held (bit mask, kHotkeyPadBits wide; 0 = none)
    int hold_ms = 0;             // how long the key or the buttons must stay down (0 = on the press, at most 10000)
    bool operator==(const HotkeyBinding&) const = default;
    bool bound() const { return key != 0 || pad != 0; }
};
struct HotkeyInfo {
    const char* label;     // the name the launcher shows
    const char* ini_name;  // the prefix of its [Hotkeys] entries
    const char* env_name;  // OT_HOTKEY_<this>
    const char* note;      // what it does
};
extern const std::array<HotkeyInfo, kHotkeyCount> kHotkeys;
HotkeyBinding default_hotkey(Hotkey which);
// The name of one controller button of the pad mask (0..16) and of a whole combination ("Back + Start", "None")
const char* hotkey_pad_bit_name(int bit);
std::string hotkey_pad_name(std::uint32_t mask);
// The value of OT_HOTKEY_<NAME>
std::string hotkey_env_value(const HotkeyBinding& binding);

inline constexpr int kHudSizeMin = 50;
inline constexpr int kHudSizeMax = 150;
inline constexpr int kHudMarginMax = 10;

// The HUD size (percent) Auto gives a picture  lines tall (0 = not known: 1080). The game lays its 2D layer out as a part of the picture, so it is the same
// fraction of the screen at 1080p and at 4K, and on a big display at a normal distance the same fraction is too large: up to 1080 lines it is the game's, beyond that it shrinks
// with the square root of the height (1440 lines 87%, 2160 lines 70%), no smaller than 70%.
int auto_hud_size(int picture_height);

// Split Screen (the home page's Together section opens its page; docs/LAUNCHER.md "Split Screen"): a quick play of one of the game's own two-player modes. The page's
// choices are [SplitScreen] in THPSource2.ini; player two's device and second key set are [Player2] (Controls > Players), player one's device [Gamepad] Player1Device.
constexpr int kHandicapMin = -7;   // a Split Screen handicap: every stat starts at 10 and -7 reaches the game's floor of 3 (two-player stats are (level + 2 + handicap) x 10, at least 30)
constexpr std::size_t kSplitModeCount = 7;
extern const std::array<const char*, kSplitModeCount> kSplitModeNames;   // Free Skate, Trick Attack, Graffiti, Tag, Horse, then the new modes Combo Duel and Gap Hunt
extern const std::array<int, kSplitModeCount> kSplitModeValues;          // the game's numbers for them (the shell's front mode): 4, 5, 8, 9, 7; the new modes play as 5
extern const std::array<const char*, kSplitModeCount> kSplitModeWords;   // OT_SPLIT_SCREEN's mode=: the game's number, or combo / gaps for the new modes
constexpr int kSplitHorse = 4;                                           // Horse: turns on one full screen, its own word
constexpr int kSplitFirstNew = 5;                                        // the new modes (not the game's own) from here
constexpr int kSplitGapHunt = kSplitFirstNew + 1;
bool split_mode_timed(int mode);                                         // a time limit: Trick Attack, Graffiti, Tag and the new modes
extern const std::array<const char*, 4> kSplitTimeNames;                 // the game's time select: One Minute, Two Minutes, Five Minutes, Ten Minutes
extern const std::array<int, 4> kSplitTimeMinutes;
extern const std::array<const char*, 4> kPlayerOneDevices;               // Keyboard and Controller 1 (retail's), Keyboard, Controller 1, Controller 2
extern const std::array<const char*, 3> kPlayerTwoDevices;               // Controller 2, Controller 1, Keyboard (second key set)
constexpr int kPlayerTwoKeyboard = 2;
// The controller (0 the first, 1 the second, -1 none) a player's device row gives them
int player_one_pad(int device);
int player_two_pad(int device);
// Player two's second key set: up to three DirectInput key codes for each action of bindings.hpp's kActions (0 = none). The default is the right-hand half of the game's own
// keys (the arrows, the keypad's tricks), so player one keeps the left half (W A S D, Space, C, V, B, P, O)
using KeySet = std::array<std::array<std::uint8_t, 3>, 14>;
KeySet default_player_two_keys();
std::string key_set_text(const KeySet& keys);               // "50,48,...,cd": each action's codes in hex joined by '+', actions separated by ','
KeySet key_set_from_text(std::string_view text, const KeySet& fallback);   // the reverse; a text that is not 14 fields gives the fallback
// Horse's word as the game takes it: 1 to 10 letters A to Z, upper-cased; anything else is HORSE
std::string normalize_horse_word(std::string_view text);
struct SplitPlayer {
    int skater = 0;           // THPS2's row: the one played when new_skater's disc is gone
    int look = 0;
    std::string trick_set;    // a set of Config\TrickSets.ini, empty: the skater's own tricks
    int handicap = 0;         // kHandicapMin..0: the stats start at 10 and it takes from every one
    std::string deck;         // [SplitScreen] P1Deck, P2Deck: a deck by game and file ("thps3:s2dbi01a", runtime/deck_pictures.hpp), empty: the skater's first
    bool shuffle_deck = false;   // P1ShuffleDeck, P2ShuffleDeck: drawn at each start from the deck page's filters
    std::string style;        // [SplitScreen] P1ImportedStyle, P2ImportedStyle: a style of another game ("thps3:hawk2"), worn in place of look; empty: none
    std::string new_skater{};   // [SplitScreen] P1NewSkater, P2NewSkater: a skater of a disc by key ("thps3:bam", runtime/new_skaters.hpp), in place of `skater`; empty: none
    bool shuffle_style = false;   // P1ShuffleStyle, P2ShuffleStyle: any of the skater's styles, drawn at each start
    bool match_tricks = true;    // P1MatchTricks, P2MatchTricks: with no set, the skater's tricks of the game the level is from; else his own
};

// Arcade's default stats table: every skater's ten stats at 10
// A value a skater: THPS2's 20 rows, then the new skaters' (runtime/new_skaters.hpp), whose values are kept in a section of their own ([Skater <key>])
constexpr std::size_t kSkaterSlots = opentony::runtime::new_skaters::kSlots;
template <typename T>
using PerSkater = std::array<T, kSkaterSlots>;
inline PerSkater<int> per_skater(int value) {
    PerSkater<int> t{};
    t.fill(value);
    return t;
}
inline PerSkater<std::array<int, 10>> arcade_max_stats() {
    PerSkater<std::array<int, 10>> t{};
    for (auto& row : t) {
        row.fill(10);
    }
    return t;
}

inline constexpr std::array<const char*, 5> kButtonIconKeys = {"off", "auto", "xbox", "playstation", "psx"};   // OT_BUTTON_ICONS (runtime/button_prompts.hpp kIconsKeys)

struct Settings {
    // [Window] (PARTYMOD). ResolutionX/Y 0 = automatic: the largest whole multiple of 640 x 480 for a window, the desktop's size for fullscreen.
    int resolution_x = 0;
    int resolution_y = 0;
    bool windowed = false;     // fullscreen, as PARTYMOD's default and the first run of a new file
    bool borderless = false;
    int frame_rate = 60;       // OpenTony: 30 (the game's), 60, 120, 144, 165 or 240 (kFrameRates); reaches the game as OT_FRAME_RATE (empty at 30)
    int vsync = 0;            // OpenTony: 0 = off, 1 = on (an older file's -1, the driver's default, reads as 1)

    // [Window] (THPSource2): the picture's shape. 0 follows the window or display, 1 the original 4:3, then widescreen shapes (a 5 from an older file, the 4:3 picture
    // stretched to fill, is read as 0: the launcher no longer offers it; OT_ASPECT=stretch still works by hand)
    int aspect = 0;
    bool fov_fixed = false;        // off: a wide picture widens the view (Hor+, the 4:3 view's height is kept); on: the 4:3 view's horizontal angle at every shape,
                                   // cropped above and below; OT_FOV. Not on a launcher page or in a preset: set [Window] FovFixed in the file by hand. The
                                   // older FovAdjust key is not read: the Original presets saved it off, and with no row left nothing could turn it back on
    int hud_size = 0;              // the in-level HUD's size: 0 Auto (from the picture's height, auto_hud_size), else a percent, kHudSizeMin..kHudSizeMax; OT_HUD_SCALE
    int hud_margin = 0;            // percent (0..kHudMarginMax) of the picture kept clear at the edges the HUD is anchored to, for a TV that overscans; OT_HUD_MARGIN. Not on a
                                   // launcher page: set [Window] HudMargin in the file by hand

    // [Graphics] (PARTYMOD, with THPSource2's additions). A new settings file gets the Enhanced preset (apply_preset 0); PARTYMOD's own are the ones it ships.
    bool use_psx_textures = false; // the PlayStation textures of the level files, not the PC port's replacement bitmaps (PARTYMOD: on)
    bool psx_colour = true;        // PlayStation-style colour (texel x colour x 2) for the PlayStation's own textures, not the PC port's gamma curve
    int fog_distance = kFogOffDistance;   // 100 PSX, 150 PC, 275 Dreamcast, 500 max, kFogOffDistance none
    int texture_filter = 1;        // 0 sharp, 1 smooth
    int anisotropy = 16;           // texture detail for the 3D world's smooth textures: 0 off, 1 mip maps (trilinear), 2, 4, 8 or 16 taps; unused with sharp textures
    bool sharp_hud = true;         // always on from 2026-12-19 (no box; [Graphics] SharpHud ignored and not written): with smooth textures: menus, fonts and the HUD keep whole texels instead of being blurred when magnified; unused with sharp textures
    bool true_colour = true;       // the PC port's 24-bit bitmaps are drawn in all 24 bits, not cut to 15 (Data\TrueColour, made from the unpacked game files); unused with PSX textures
    bool vector_fonts = true;      // the game's fonts drawn from vector glyphs at the screen's size (Data\VectorFonts, made at the first PLAY from the unpacked .FNT files; plans fonts.md F3)
    bool extended_font_characters = true;    // always on from 2026-12-19 (no box; [Graphics] ExtendedFontCharacters ignored): adds the missing punctuation and arrows to 64-bit standalone fonts (plans fonts.md F8)
    bool upscaled_textures = false; // the upscaled set (Data\Upscaled, made by "Upscale textures...") is drawn; needs smooth textures with texture detail (mip maps)
    int internal_resolution = 2;   // 0 PSX (512 x 240), 1 PC (640 x 480), 2 match the window (a file from before the list was cut to three, with 3 or 4, reads as 2)
    int msaa = 2;                  // 0 off, 2, 4 or 8 samples
    bool smooth_cutouts = true;    // with multisampling: fences and leaves (cut-out textures) get smooth edges (alpha-to-coverage)
    int supersample = 100;         // x100: 100 off, 150, 200 times the internal resolution's size; PSX and PC ignore it (the backend lowers a factor the GPU cannot hold)
    int scaling = 0;               // how the picture is scaled to the window: 0 smooth, 1 sharp (whole pixels, soft edges), 2 nearest, 3 CRT (scanlines, soft columns, a faint mask); only at the PSX and PC render resolutions (Native always sends smooth)
    bool crt_curve = false;        // the picture bent as on a curved tube, with rounded corners; with any output and any render resolution. On in Original PlayStation only
    bool psx_dither = false;       // the PlayStation's 4 x 4 dither and 15-bit colour over the finished picture; only offered at the PSX render resolution, off in every preset (G7); not part of a preset's match
    // The Graphical Enhancements (enhancedgraphics.md): all on in a new file, after Reset and in Enhanced; the originals untick them; preset_of
    // ignores them (a player's preset keeps them). The strengths have no launcher slider: tuned only in THPSource2.ini [Graphics] (*Strength, AmbientEffectsAmount, 1..100).
    bool haze = true;              // E2, distance haze: OT_HAZE = 70 (percent of the tuned most) when ticked, else empty
    // E3, film grain: one box for the grain and the vignette (2026-12-11), each sending its strength (1..100) when ticked, else empty
    bool film_grain = true;       // OT_FILM_GRAIN and OT_VIGNETTE
    int film_grain_strength = 30;
    int vignette_strength = 50;
    bool night_lights = true;     // [Graphics] NightLights: Enhanced night lighting (the lit textures and lamp pools at night); off sends OT_NIGHT_LIGHTS=0. Enhanced ticks it and the originals untick it (v1.2.0; untouched by presets and off by default 2026-12-13..20), not part of a built-in's match; a box in Graphical Enhancements
    // E4, glow: off in a new file; sends its slider (1..100, 50 the middle) when ticked, else empty
    bool glow = true;             // OT_GLOW; the launcher's one box "Glow and sun rays" sets this and sun_shafts together (read_settings makes a pair equal)
    int glow_strength = 5;
    // E5, sun shafts: off in a new file; sends its slider when ticked, else empty. Only shows with a chosen hour (Quick Start), outdoors
    bool sun_shafts = true;       // OT_SUN_SHAFTS
    int sun_shafts_strength = 5;
    // E7, ambient effects (dust in the indoor levels' light beams; later moths and steam): off in a new file; sends its slider (how many) when ticked, else empty
    bool ambient_effects = true;  // OT_AMBIENT_FX; one box "Mist and dust" with ground_mist
    int ambient_effects_amount = 40;
    // E9, ground mist (weather only: Quick Start or Split Screen with a chosen hour or weather): off in a new file; adds mist=<slider / 100> to OT_ATMOSPHERE when ticked
    bool ground_mist = true;
    int ground_mist_strength = 40;
    int ambient_occlusion = 2;     // soft darkening where surfaces meet (0 off, 1 low, 2 high): High in Enhanced, off in the originals; not part of a preset's match. A launcher file from before the option (no key) reads 0

    // [Gamepad] (PARTYMOD)
    MovementStick movement_stick = MovementStick::Left;
    // Button icons ([Gamepad] ButtonIcons, an index of kButtonIconKeys): the game's texts name the button of the device used last, a controller's as a picture, and
    // Arcade's menus have a line of buttons (standalone_prompts.cpp, OT_BUTTON_ICONS). 0 Off, every text as in the original; 1 Automatic, by the controller; 2 Xbox,
    // 3 PlayStation, 4 Original PSX. A preset option: Enhanced Automatic, Original PC Off, Original PSX 4. A file without the key: the value of the built-in
    // preset the rest of it is on, else Automatic
    int button_icons = 1;
    // [Gamepad] ClassicButtonIcons (0; no control in the launcher; the person, 2026-12-24): 1 lets Button icons change the texts of Classic Mode and Split Screen too.
    // 0: Button icons is Arcade Mode's alone, and the others keep the original's texts
    bool classic_button_icons = false;
    // Menu Back button ([Gamepad] MenuBack): B / circle goes back in the game's menus as Y / triangle does (0, also for a file without the key), or Y / triangle alone, the
    // original's (1). What a button does, not a look: no preset has it (OT_MENU_BACK, src/hooks/kits/menu_back.hpp)
    int menu_back = 0;
    // the camera stick: the stick that does not move the skater swings the camera round the skater and springs back (src/runtime/free_look.hpp)
    bool camera_stick = true;      // on for a file without the key: the stick did nothing before
    int camera_mode = 0;           // 0 spring back, 1 stay (not offered until the game has it)
    int camera_sensitivity = 5;    // 1 to 9 (5 is the middle of the slider and the game's base reach)
    bool camera_invert_x = false;
    bool camera_invert_y = false;
    // SDL's DirectInput gamepad driver, for older controllers that are neither XInput nor a known HID pad. Off: on some PCs its device scan held the launcher's start
    // and the game's for about 20 s each (2026-11-20; Xbox, PlayStation and Switch pads use the other drivers). The launcher reads it before SDL starts; SDL_JOYSTICK_DIRECTINPUT
    bool directinput_pads = false;

    // [Game] (THPSource2). Autokick and vibration are the game's controller options, set when it starts; 2 leaves them to the game's own menu
    int autokick = 2;              // OT_AUTOKICK: 0 off, 1 on, 2 on until a brake stops the skater (the in-game controller page is disabled: no "leave")
    int vibration = 1;
    // (every level and skater has no switch: a quick start opens them itself and cannot write the save, so PLAY keeps the career as it was earned)
    bool unlock_cheats = false;    // "Unlock all cheats": the game's Cheats menu names them all and the three hidden skaters can be chosen; none is switched on, no save changes
    opentony::cheats::Choice cheats;   // Classic Mode's cheats, on from its first menu ([Game] Cheats, OT_CHEATS; runtime/cheat_choice.hpp)
    bool unlock_movies = false;    // every movie of the Options > Movies list playable
    int camera_views = 1;          // the cameras the view button goes round: 0 Classic, the game's two; 1 Extended, all six ([Game] CameraViews)
    // a single-screen launch starts on the camera last chosen with the view button (the game writes it to [Game] LastCamera of this file, OT_REMEMBER_CAMERA)
    int last_camera = 0;           // [Game] LastCamera, written by the game (0 Default close, 1 Default far, 2 High, 3 Low, 4 Wide, 5 First person); Saves\camera.txt until 2026-12-13, taken once
    bool arcade_start = false;     // never stored: the home page's Arcade tile sets it for one launch (OT_ARCADE=1; the game reads [Game] and [Arcade] itself)
    // [Arcade] (plans ArcadeMode.md A4b): Arcade's own time of day and weather, written by the game's Settings too (the launcher re-reads them after a run)
    // Presets set them (v1.2.0): Enhanced Real Time and Clear, the originals Level default for both, each with its Shuffle box off; not part of a built-in's match
    int arcade_time_of_day = 6;    // kArcadeTimeNames: kTimeOfDayNames (6 Real Time, the PC's clock, the default from v1.2.0, Sunset before; 5 Fast Cycle)
    int arcade_weather = 4;        // kWeatherNames (4 Clear, the default)
    bool arcade_shuffle_time_of_day = false;
    bool arcade_shuffle_weather = false;
    // [Arcade] Decks, Trucks: each skater's own deck (0 .. skater_deck_count - 1, retail's Skate Shop order of the skater's set) and trucks (kTruckNames: 0 Tight,
    // 1 Medium, 2 Loose), one comma list of 20 a key, by skater row; written by the game's Settings too. Only the ride: the stats stay the Arcade's maximum
    PerSkater<int> arcade_decks{};
    PerSkater<int> arcade_trucks = per_skater(1);
    // [Arcade] ImportedDecks: by skater row, a deck from elsewhere ridden in place of arcade_decks' (another skater's or another game's, "thps3:s2dbi01a"; empty:
    // none). arcade_decks' stays the one whose stats count and the one ridden if the named disc is removed. ShuffleDeck: drawn at each start from the deck page's
    // filters. DeckGame (0 All, 1..4) and DeckSkater (a name, empty: All) are those filters
    PerSkater<std::string> arcade_deck_refs{};
    // [Arcade] ImportedStyles: by skater row, a style of another game worn in place of quick_look ("thps3:hawk2", runtime/style_models.hpp; empty: none).
    // quick_look stays the one worn if the disc is removed
    PerSkater<std::string> arcade_style_refs{};
    bool arcade_shuffle_deck = false;
    bool arcade_shuffle_style = false;   // [Arcade] ShuffleStyle: any of the skater's styles, of every game, for each Arcade level (drawn by the game)
    // [Arcade] Ride, KartPaint (plans golfcart.md C4): what Arcade's Free Skate is played on (runtime/ride.hpp kRideNames) and the kart's paint
    // (runtime/kart_model.hpp kPaintNames), chosen in the game's Settings. Words, kept as they are: one from a newer version survives this launcher
    std::string arcade_ride = "skater";
    std::string arcade_kart_paint = "cream";
    // [Game] Moves (plans PSXAssets.md A7, runtime/moves_presets.hpp): whose moves Arcade and the Split Screen are played with (kChoiceKeys: thps1, thps2,
    // thps3, thps4, match the level's game). Written by Arcade's Settings too
    std::string moves = "match";
    int film_volume = 80;   // [Launcher] FilmVolume: the Movies page's movies, 0..100
    bool film_autoplay = false;   // [Launcher] MoviesAutoplay: on to the next at a movie's end
    int song_volume = 80;         // [Launcher] SongVolume, SongShuffle, SongRepeat: the launcher's music player (core/song_library.hpp SongRepeat), none of the game's
    bool song_shuffle = false;
    int song_repeat = 0;
    int deck_filter_game = 0;
    std::string deck_filter_skater;
    // OT_DECK, for one launch (never stored): the deck ShuffleDeck drew
    std::string arcade_drawn_deck;
    // [Arcade] Stats, VanillaStats, DeckPremium (2026-12-18, the person's ask): each skater's ten stats (kStatNames order, 0..10; default all 10), whether the
    // skater plays their original starting stats instead (vanilla_stats), and whether the full deck shop's bonus goes on top (on by default). The game writes
    // them into the career records at Arcade's level select (standalone_options.cpp write_arcade_stats); Stats is 20 groups of ten characters 0-9, A for 10
    // (a new skater has the first row's: the launcher sets one table for all)
    PerSkater<std::array<int, 10>> arcade_stats = arcade_max_stats();
    PerSkater<int> arcade_vanilla_stats{};
    PerSkater<int> arcade_deck_premium = per_skater(1);
    bool quick_start = false;      // start in quick_level as quick_skater, skipping the menus; never stored: the Quick Start page's buttons set it for one launch
    int quick_mode = 0;            // 0 free skate, 1 single session, 2 goals speed run, 3 competition session (the button that started it)
    int quick_level = 0;           // the game's level numbers: 0 Hangar .. 12 Warehouse
    int quick_skater = 0;          // the game's skater rows 0..19; the one played when new_skater's disc is gone
    std::string new_skater;        // [Game] NewSkater: a skater of a disc by key ("thps3:bam", runtime/new_skaters.hpp), in place of quick_skater; empty: none. Read
                                   // both through chosen_skater, set both through choose_skater
    int quick_look = 0;            // the skater's style: 0 A, 1 B, 2 C, 3 D (a skater without it keeps the style it has)
    // the Quick Start page's Shuffle boxes: each Quick Start button picks again (shuffle_quick_start, on the launch's copy: the stored choice is kept); a restart in the game
    // keeps the run's picks (the launcher is not asked again)
    bool shuffle_level = false;       // any level (a Goals Speed Run: any of the levels with goals of their own, speed_run_level)
    bool shuffle_skater = false;      // any skater but the four custom rows, and any of that skater's styles
    bool shuffle_time_of_day = false; // any of the six, Default and Day to Night too
    bool shuffle_weather = false;     // any of the five, Default too
    // [Atmosphere] (the weather plan, W2): the Quick Start page's Experimental dropdowns. Read only for a quick start launch (a PLAY launch gets no OT_ATMOSPHERE at all)
    int time_of_day = 0;           // kTimeOfDayNames: 0 Default (the game's own picture), then morning, midday, sunset, night, 5 Fast Cycle (morning to night over the run), 6 Real Time (the PC's clock)
    int weather = 0;               // kWeatherNames: 0 Default (the game's own: no weather added), 1 Overcast, 2 Rainy, 3 Snowy, 4 Clear (the engine's sunny) (warmer by day, none of it at night)
    std::string quick_trick_set;   // quick start only: the trick set (Config\TrickSets.ini, trick_sets.hpp) every skater gets; empty: each skater's own tricks
    int quick_trick_game = 0;      // with no set: whose of the skater's own, THPS1's to THPS4's, 0 the game's the level is from; one choice for everyone (TrickCatalog::tricks_game says what a skater without them plays)
    std::string quick_tricks;      // the chosen set as the game takes it (106 hex digits, trick_block_hex); never stored: the launch sets it from the set
    std::string trick_list;        // the merged trick list's id when a chosen set (either player's) has a trick of an imported disc (TrickCatalog::list_id); never stored
    std::string default_tricks;    // the skaters' own tricks with no set chosen, where they are not THPS2's (TrickCatalog::default_tricks_text); never stored: the launch sets it
    // [SplitScreen]: the Split Screen page. split_start is never stored: its Start sets it for one launch (with split_tricks, player two's set as the game takes it)
    int split_mode = 0;            // kSplitModeNames
    int split_level = 0;
    bool split_shuffle_level = false;
    // always side by side (layout=side): the page's Top / bottom choice was taken out on 2026-12-03 (a wide screen suits side by side)
    // the page's own Time of day and Weather (back on 2026-12-12; the Settings page's pair is Classic Mode's alone)
    int split_time_of_day = 0;     // kTimeOfDayNames
    int split_weather = 0;         // kWeatherNames
    bool split_shuffle_time_of_day = false;
    bool split_shuffle_weather = false;
    int split_time = 1;            // kSplitTimeNames: Two Minutes, the game's own first choice
    std::string split_word = "HORSE";
    bool split_show_gaps = true;   // Gap Hunt's "Show the gaps": the glowing gap gates (OT_SPLIT_SCREEN gates=1)
    std::array<SplitPlayer, 2> split_players = {SplitPlayer{0, 0, "", 0, "", false, ""}, SplitPlayer{1, 0, "", 0, "", false, ""}};
    bool split_start = false;
    std::string split_tricks;
    // the devices of a Split Screen ([Gamepad] Player1Device; [Player2] Device, Keys)
    int player_one_device = 0;     // kPlayerOneDevices
    int player_two_device = 0;     // kPlayerTwoDevices
    KeySet player_two_keys = default_player_two_keys();
    bool show_fps = false;
    bool hide_hud = false;         // the in-level HUD is not drawn (screenshots and video): the master switch, over every element below, the grind meter, the song title and the FPS counter
    // the in-level HUD's elements, each on its own (Display > HUD; [Game] HudScore and so on; OT_HUD_HIDE lists the ones off). Not in a preset: the player's own
    bool hud_score = true;         // the score and the special meter
    bool hud_clock = true;         // the clock
    bool hud_switch_icon = true;   // the switch / fakie icon
    bool hud_trick_string = true;  // the trick names and their points
    bool hud_manual_meter = true;  // the manual balance meter
    bool trick_tips = false;       // the game's trick tips ([Game] TrickTips; the game's Options > Display Options is greyed, so this is the one switch)
    bool new_gap_message = true;   // NEW GAP! with the level's count and the gap's name when a gap lands for the first time ([Game] NewGapMessage; not in retail)
    bool trophy_popups = true;     // a card in the game when a trophy is earned ([Game] TrophyPopups; plans trophies.md)
    bool trophy_sound = true;      // and a chime with it, heard only while the card is on ([Game] TrophySound)
    bool grind_meter = false;      // a balance bar is drawn while a skater grinds
    Theme theme = Theme::System;   // the launcher's own colours (System > Appearance): following the system (the default; dark when the system cannot say), dark or light. [Launcher] Theme
    std::string initials;          // score initials: exactly three of A to Z or a space, or empty (leave the game's own); every score entry starts from them
    // [Sound] (THPSource2): the game's own Options > Sound levels, 0..10 as it shows them; the game starts with these every launch, whatever it was left at
    int music_level = 5;           // the game's stock music level
    int sfx_level = 10;            // and its stock effects level
    // the custom soundtrack (src/hooks/kits/standalone_music.cpp): the player's own sound files, in <install>\Mods\Music and in music_dirs, play in levels in place of the game's songs
    bool custom_music = false;
    bool music_shuffle = false;           // a random order, a new one each time round; off: the folders and files in name order
    bool music_include_default = false;   // the game's own songs are in the playlist too
    std::string music_folders_off;        // the packs switched off: folder names relative to Mods\Music ("." its own files), '|' between them
    std::string music_dirs;               // [Sound] MusicDirs: the folders the player added, whole paths, '|' between them; one switched off is "dir:" and its path in the list above
    // the imported PSX discs' soundtracks (launcher/disc_music.hpp): in the playlist from the import on, with the game's own songs, shuffled; what is switched off is in
    // music_folders_off ("disc:THPS3", "disc:THPS3/song16.xa"). The next two stand for music_shuffle and music_include_default while custom_music is off: those were
    // no choice then, and an old settings file has them off
    bool disc_music_shuffle = true;
    bool disc_music_original = true;
    bool music_by_level = false;          // each game's songs on its own levels
    bool music_now_playing = true;        // [Sound] MusicNowPlaying, a HUD setting: a new song's band and title come up at the bottom left, the game's own songs too (Enhanced)
    // [Hotkeys] (THPSource2): indexed by Hotkey. Screenshot F8; Retry F5; Quit to the launcher L3 + R3 held a second; Fullscreen Alt+Enter
    std::array<HotkeyBinding, kHotkeyCount> hotkeys = {default_hotkey(Hotkey::Screenshot), default_hotkey(Hotkey::Retry), default_hotkey(Hotkey::Quit), default_hotkey(Hotkey::Fullscreen),
                                                         default_hotkey(Hotkey::HourBack), default_hotkey(Hotkey::HourForward), default_hotkey(Hotkey::Weather),
                                                         default_hotkey(Hotkey::NextTrack)};

    // [Launcher] (THPSource2)
    std::string game_dir;          // UTF-8; empty until the setup has found the game's files
    bool play_movies = true;       // opentony.exe --movies (on in every preset from 2026-12-11; Arcade never plays them)
    bool debug_mode = false;       // [Launcher] DebugMode: every run is logged and kept in full (input log, texture dump, run history); off, only the last session is kept and a crash asks what happened
    bool check_updates = true;     // [Launcher] CheckForUpdates: when the launcher opens it asks GitHub for the newest release (core/update_check.hpp); off, it never touches the network
    std::string skipped_update;    // [Launcher] SkippedUpdate: the release tag ("v0.8") whose notice the player dismissed; a newer release shows its notice again
    std::string last_version;      // [Launcher] LastVersion: the launcher that last ran here ("v1.2.2"); a newer one shows "What's new" once (update::was_updated)
    int trophies_seen = 0;         // [Launcher] TrophiesSeen: how many trophies Saves\trophies.tsv had when the Trophies page was last opened; those after them are new
    bool show_reminders = true;    // [Launcher] ShowReminders (System): the home page's two reminders, to add the missing discs and to upscale the textures
    std::string discs_reminder_off;     // [Launcher] DiscsReminderOff: the day "Not now" was pressed on it ("2026-12-25"): hidden for kReminderDays (reminder_hidden); empty: never
    std::string upscale_reminder_off;   // [Launcher] UpscaleReminderOff: the same for the textures'
    bool console_mode = false;      // [Launcher] ConsoleMode: the launcher was last left in Console mode (full screen, sized for a TV, led by a controller); it opens in it again
    bool start_in_console = false;  // [Launcher] StartInConsole: the launcher always opens in Console mode (System > Appearance), whatever it was left in
    bool stats_imperial = false;   // [Launcher] StatsUnits: the Stats page's distances and speeds in feet, miles and mph ("imperial"); else metres, km and km/h ("metric")
    bool game_font_titles = false;  // always off from 2026-12-19 (no box; [Launcher] GameFontTitles ignored): use redrawn S2FONT1 glyphs for page and home-card titles

    WindowMode window_mode() const;
    void set_window_mode(WindowMode mode);
};

Settings default_settings();
// Score initials as the game takes them: upper-cased, exactly three characters each A to Z or a space; anything else is empty (a value in quotes, as the settings file
// stores it so that a trailing space survives, is unquoted first)
std::string normalize_initials(std::string_view text);
// The presets (the launcher footer's Presets list): one set of the options that make the game's look and feel. The Display tab's picture shape, field of view, HUD
// layout and size, balance meter, song title and frame rate; every Graphics option; the camera stick, autokick, vibration, camera views, Remember last used camera and intro movies. The rest is
// the person's and their machine's and no preset touches it: the window's mode and size, V-Sync, the HUD's visibility, sound, unlocks, initials,
// controls, hotkeys, trick sets. The originals also turn off the FPS counter, the new gap message and the added picture effects and set the level's own time of day and
// weather (not part of the match: Enhanced leaves them as they are). A preset the player saves also keeps those and the sound (CustomPreset::extras).
// 0 Enhanced (everything at its most at 60 fps, with the upscaled textures once they exist), 1 Original PC (the game as it ran), 2 Original PlayStation (the console on a TV:
// 512 x 240, its textures, fog and dither, the CRT). A new settings file is Enhanced (default_settings() holds its values, with no upscaled set).
constexpr int kPresetCount = 3;
extern const std::array<const char*, kPresetCount> kPresetNames;
// upscaled_available: Data\Upscaled holds a set, which Enhanced turns on
void apply_preset(Settings& settings, int preset, bool upscaled_available = false);
// The built-in preset whose options `settings` holds, or -1
int preset_of(const Settings& settings, bool upscaled_available = false);
// The preset options from one Settings onto another, and whether two hold the same (the fog compared by the option it shows)
void copy_preset_options(const Settings& from, Settings& to);
bool same_preset_options(const Settings& a, const Settings& b);
// A preset the person saved and named (Config\Presets.ini, one section a preset with THPSource2.ini's keys for the preset options). Beyond the preset options it holds
// the "extras" a built-in leaves alone: the FPS counter and the HUD ticks, the time of day and weather with their Shuffle boxes, the Graphical Enhancements with their
// strengths, the sound levels and the custom soundtrack (kPresetExtraCount keys). `extras` says which of them the section had: a key it lacks leaves that setting alone when
// the preset is applied and is not compared when the options are matched. A preset made in the launcher holds all of them.
constexpr std::size_t kPresetExtraCount = 37;
struct CustomPreset {
    std::string name;
    Settings values;
    std::bitset<kPresetExtraCount> extras = std::bitset<kPresetExtraCount>().set();
};
// A custom preset onto the options: its preset options and the extras it holds
void apply_custom_preset(Settings& settings, const CustomPreset& preset);
// Whether the options are the custom preset's: the preset options and the extras it holds
bool custom_preset_matches(const CustomPreset& preset, const Settings& settings);
constexpr std::size_t kPresetNameMax = 32;
// 1..kPresetNameMax characters, no surrounding spaces, no brackets, not a built-in's name (in any case)
bool preset_name_valid(std::string_view name);
std::vector<CustomPreset> read_presets(const IniFile& ini);
IniFile write_presets(const std::vector<CustomPreset>& presets);
Settings read_settings(const IniFile& ini);
void write_settings(IniFile& ini, const Settings& settings);

// The option lists of PARTYMOD's configurator (fog distance values, internal resolution, texture filter)
struct FogOption {
    const char* label;
    int distance;
};
extern const std::array<FogOption, 5> kFogOptions;
// How far objects keep their detailed model and stay drawn (OT_DETAIL_DISTANCE, percent of the game's) for a fog distance: the game's own 100
// with the PlayStation or PC fog, kDetailMaxDistance with any farther fog or none
int detail_distance_for_fog(int fog_distance);
int fog_option_index(int distance);   // PARTYMOD's update_general_page: the first option at or above the distance
extern const std::array<const char*, 3> kInternalResolutionOptions;
extern const std::array<const char*, 2> kTextureFilterOptions;
extern const std::array<const char*, 6> kAnisotropyOptions;   // Off, Mip maps, 2x .. 16x, in the order of kAnisotropyValues
extern const std::array<int, 6> kAnisotropyValues;            // Settings::anisotropy for each
int anisotropy_option_index(int value);
// the Graphics tab's one Texture filtering dropdown (2026-12-19): Original (sharp), Bilinear, Trilinear, Anisotropic 2x..16x over texture_filter and anisotropy
extern const std::array<const char*, 7> kTextureFilteringOptions;
int texture_filtering_index(const Settings& s);
void set_texture_filtering(Settings& s, int index);
extern const std::array<const char*, 3> kSupersampleOptions;  // Off, 1.5x, 2x, in the order of kSupersampleValues
extern const std::array<int, 3> kSupersampleValues;           // Settings::supersample for each
int supersample_option_index(int value);
extern const std::array<const char*, 5> kAspectOptions;
extern const std::array<const char*, 4> kScalingOptions;
extern const std::array<const char*, 3> kAmbientOcclusionOptions;
extern const std::array<const char*, 3> kSwitchOptions;   // Off, On, Leave to the game's menu, in the order of Settings::autokick's values 0, 1, 2
extern const std::array<const char*, 13> kLevelNames;
// The Split Screen page's level list (plans thps1.md T4): THPS2's levels less Downhill Jam (10), Skatepark Chicago (11) and Warehouse (12), then THPS1's nine as ids 14..22 (scores.hpp
// kThps1First: THPS1 row = id - 14, played in the THPS1 set, OT_LEVEL_SET=thps1). Split Screen's level is stored as the id; Downhill Jam and Warehouse are THPS1's
constexpr int kSplitThps1First = 14;
extern const std::array<int, 19> kSplitLevelIds;
extern const std::array<const char*, 19> kSplitLevelNames;   // "THPS1 Warehouse" .. for THPS1's
int split_level_id(int stored);                              // an INI value to a listed id: THPS2's 10, 11 and 12 to THPS1's Downhill Jam, Skate Park and Warehouse, else Hangar
int split_level_index(int id);                               // the id's line in kSplitLevelIds (0 if not listed)
const char* split_level_name(int id);                        // a round's or a pick's level name ("THPS1 Mall"), "?" if none
// THPS3's and THPS4's levels imported from a PSX disc (plans THPS3+4.md L5): ids 23 + row and 32 + row, listed after THPS1's only while the set is
// imported (Data\Imported\THPS3|THPS4\manifest.ini); played in that set (OT_LEVEL_SET=thps3|thps4, OT_QUICK_START=row)
constexpr int kSplitThps3First = 23;
constexpr int kSplitThps4First = 32;
int split_level_set(int id);   // the id's level set (runtime/level_set.hpp: 0 THPS2, 1 THPS1, 2 THPS3, 3 THPS4)
int split_level_row(int id);   // its row in that set
struct SplitLevelList {
    std::vector<int> ids;
    std::vector<const char*> names;
};
SplitLevelList split_level_list(bool thps3, bool thps4);   // kSplitLevelIds, then the imported sets' levels
extern const std::array<const char*, 7> kTimeOfDayNames;
constexpr int kDayToNight = 5;   // kTimeOfDayNames: the hour passes from Morning to Night
constexpr int kFastCycleSeconds = 120;   // Fast Cycle with no countdown (Free Skate, a speed run): seconds from morning to night, as Arcade's
constexpr int kRealTimeOfDay = 6;   // kTimeOfDayNames: the PC's clock (OT_ATMOSPHERE hour=clock)
extern const std::array<const char*, 5> kWeatherNames;
float time_of_day_hour(int time_of_day);
extern const std::array<const char*, 7> kArcadeTimeNames;   // Arcade's time of day list ([Arcade] TimeOfDay), as the game's Settings name them
std::string arcade_stats_summary(const Settings& s);   // the Stats row: "Maxed Stats" (every one 10), "All 7", "Custom", "Original" (an older file's), with ", no deck bonus" when that is off
// The keys the game's Arcade Settings writes ([Game] QuickSkater, QuickLook, ShuffleSkater; [Arcade]): copied from `from` (a fresh read of the file after a run)
void copy_arcade_keys(Settings& to, const Settings& from);   // the clock hour of a stop (0..24), or -1 for "the level's own"
// A Quick Start launch's picks for the Shuffle boxes that are on, from `random` (any 32-bit number: the launcher gives a fresh one each launch); the level's pick follows
// settings.quick_mode (set it first)
void shuffle_quick_start(Settings& settings, std::uint32_t random);
void shuffle_atmosphere(Settings& settings, std::uint32_t random);   // the home page's time of day and weather Shuffle boxes, on the launch's copy (Career and Split Screen)
bool skater_is_custom(int skater);      // rows 13..16, the four custom skaters (placeholder models until the player makes one)
// The Quick Start's Skater list (and its Shuffle): every row but the fourth created skater (16), which the game's create screens never offer. A created skater
// (13..15, Custom Skater A..C) plays as the player's newest career save has it, or as the game makes one (standalone_options.cpp load_saved_custom_skaters)
bool quick_skater_offered(int skater);
// The Quick Start's Goals Speed Run takes a level with ten goals of its own: Hangar, School II, New York City, Venice Beach, Philadelphia (not the three
// competitions, not Chopper Drop and Skatepark Heaven, which have none, nor Downhill Jam, Skate Park and Warehouse, whose rows are Hangar's copied and whose
// items the game never shows). The game's DLL has the same list (standalone_challenge.cpp speed_run_level).
bool speed_run_level(int level);
// A board level (scores.hpp: THPS2 0..13, THPS1 14..22) with Arcade's speed run: speed_run_level for THPS2, THPS1's goal rows 0,1,2,4,5,7 (not its contests), THPS3's
// five goal levels 23, 24, 26, 27, 29 (THPS3goals.md G5)
bool board_speed_run_level(int level);
// Why a Split Screen cannot start with these devices ("" when it can): one controller given to both players
std::string split_device_clash(const Settings& settings);
// A skater's decks (retail's scope, the Skate Shop's own set: 8; a created skater's set has 12 more, 20) and their names as the shop shows them
// (deck_names_generated.hpp, from the exe); a deck out of range is the first
int skater_deck_count(int skater);
extern const std::array<const char*, 10> kStatNames;              // the game's stat order: Air, Hangtime, Ollie, Speed, Spin, Landing, Switch, Rail, Lip, Manuals
std::array<int, 10> vanilla_stats(int skater);                    // the skater row's base stats in THawk2.exe (0x0053a3b8 + row * 0x170 + 0x144): a new career's
std::size_t stats_row(int skater);   // whose of the stats' values (arcade_stats, arcade_vanilla_stats, arcade_deck_premium) are a skater's: a new skater has the first row's
std::array<int, 10> arcade_skater_stats(const Settings& s, int skater);   // what Arcade plays: the vanilla stats or the skater's own table
std::string arcade_stats_text(const PerSkater<std::array<int, 10>>& stats);
PerSkater<std::array<int, 10>> arcade_stats_values(const std::string& text);
const char* skater_deck_name(int skater, int deck);
extern const std::array<const char*, 3> kTruckNames;   // the Skate Shop's trucks: Tight, Medium, Loose (the ground turn: 0x3c, 0x78, 0xb4 a frame)
// [Arcade] ImportedDecks: 20 deck names, comma-separated, by skater row; anything that is no deck's name reads as none
PerSkater<std::string> deck_refs_from(const std::string& text);
std::string deck_refs_text(const PerSkater<std::string>& refs);
// [Arcade] ImportedStyles, the same way; a style the row's skater does not have reads as none
PerSkater<std::string> style_refs_from(const std::string& text);
std::string style_refs_text(const PerSkater<std::string>& refs);
std::string style_ref_for(int skater, const std::string& text);   // the style's ref, "" when the skater does not have it

// [Arcade] Decks / Trucks: 20 numbers, comma-separated, by skater row. Reading takes each number in 0..limit(row) - 1, else `fallback`
std::string per_skater_text(const PerSkater<int>& values);
PerSkater<int> per_skater_values(const std::string& text, int fallback, int (*limit)(int skater));
int skater_style_count(int skater);     // styles the row has in retail's table (THawk2.exe): 2 (A, B), Tony 3 (C opens with "All skaters available"), Spider-Man 4
extern const std::array<const char*, 20> kSkaterNames;   // the game's skater rows, as the skater select lists them
const char* skater_label(int skater);   // the row's name, or a new skater's (runtime/new_skaters.hpp)

// The new skaters (plans PSXAssets.md A5): the skater the settings play now: the new one while his disc is there, else THPS2's
int chosen_skater(const Settings& s);
int chosen_skater(const SplitPlayer& player);
void choose_skater(Settings& s, int skater);        // a new skater leaves THPS2's as it was, to fall back on
void choose_skater(SplitPlayer& player, int skater);
bool skater_before(int a, int b);                   // the order of every list of skaters: THPS2's pros in its own order, the discs' pro (Bam Margera), the bonus skaters, the custom ones
std::vector<int> offered_skaters();                 // in that order
bool skater_is_bonus(int skater);                   // the secret skaters, and the discs' but Bam Margera
std::string skater_list_name(int skater);           // "Bob Burnquist", "Officer Dick (bonus)"
// [Skater <key>]: a new skater's own Deck (0..7), ImportedDeck, ImportedStyle, Trucks; written once one of them is not the default
void read_new_skaters(Settings& s, const IniFile& ini);
void write_new_skaters(IniFile& ini, const PerSkater<int>& decks, const PerSkater<std::string>& deck_refs, const PerSkater<std::string>& style_refs, const PerSkater<int>& trucks);

// PARTYMOD's saveSettings: a set resolution is at least 640 x 480
void clamp_resolution(Settings& settings);

// The frame rates the launcher offers and the game accepts (framepacing::supported_frame_rate), in the order of the Frame rate list; 30 is the game's own.
inline constexpr int kFrameRates[] = {30, 60, 120, 144, 165, 240};
inline constexpr int kFrameRateCount = static_cast<int>(sizeof(kFrameRates) / sizeof(kFrameRates[0]));
inline bool supported_frame_rate(int rate) {
    for (const int r : kFrameRates) {
        if (r == rate) {
            return true;
        }
    }
    return false;
}

// True when the frame rate cannot be shown evenly: vertical sync is not off (on, or the driver's default, usually on) and the display's refresh rate (Hz, 0 = unknown) is not a
// whole multiple of it, so some frames stay up for one more refresh than others (120 on 144 Hz: 24 a second; 60 on 144 Hz too). A variable-refresh display does not judder, but
// the launcher cannot tell one from the refresh rate.
bool frame_rate_judders(int frame_rate, int vsync, float refresh_hz);

// The environment opentony.exe passes on to the game (docs/LAUNCHER.md, "What the game reads"). Every name the launcher owns is in the list, an empty value
// meaning "unset it", so a value of an earlier run never leaks into the next. `screenshots_dir` (UTF-8) is where F8 writes (always passed on).
//  (lines, 0 unknown) is the primary display's: the picture's height when the settings do not give a window size, for the HUD's Auto size.
// music_dir: <install>\Mods\Music, passed on when the custom soundtrack is on
// disc_music: an imported PSX disc has songs (OT_DISC_MUSIC); without it nothing of theirs is passed on
// game_songs: the PC game's songs are there (Storage can delete them): without them they are in no playlist
// scores_file: <install>\Saves\highscores.tsv (src/launcher/scores.hpp), where the game appends every finished run; empty records nothing
// texture_pack_dir: <install>\Data\Upscaled when a set exists there (empty otherwise); OT_TEXTURE_PACK is it when "Upscaled textures" is on and usable
// true_colour_dir: <install>\Data\TrueColour when its set exists (empty otherwise); named after the upscaled folder in OT_TEXTURE_PACK ('|' between) when "True colour" is usable
// vector_fonts_dir: <install>\Data\VectorFonts when "Vector fonts" is on and its set is made at this launch (empty otherwise): first in OT_TEXTURE_PACK, so its glyphs win
// stats_file: <install>\Saves\stats.tsv (src/launcher/stats.hpp); OT_STATS_FILE is always it (not a setting: the game always records; empty, no file given, it collects nothing)
// trophies_file: <install>\Saves\trophies.tsv (src/launcher/trophies.hpp), where the game adds what is earned in play; empty, it looks for none
// lit_textures_file: <install>\Config\Atmosphere\lit_textures.txt (the player's `+<key>` / `-<key>` lines over the built-in list of lit textures); OT_LIT_TEXTURES is it for a quick start with an atmosphere
std::vector<std::pair<std::string, std::string>> launch_environment(const Settings& settings, const std::string& screenshots_dir, int display_height = 0,
                                                                  const std::string& music_dir = "", const std::string& scores_file = "",
                                                                  const std::string& texture_pack_dir = "", const std::string& true_colour_dir = "",
                                                                  const std::string& lit_textures_file = "", const std::string& stats_file = "",
                                                                  const std::string& vector_fonts_dir = "", bool disc_music = false,
                                                                  const std::string& trophies_file = "", bool game_songs = true);

// The old Saves\camera.txt (until 2026-12-13) as the game wrote it (the camera's id 0..4 and a line end): the id, or 0 (Default close) for anything else, an empty or missing file too
int parse_camera_file(std::string_view text);
// The camera a launch starts on: Default close (0) with Remember last used camera off or in a Split Screen; else the remembered one, Default close when the views
// lack it (High, Low or Wide with Classic)
int start_camera(const Settings& settings);

// "Upscaled textures" takes effect: ticked, with smooth textures and texture detail on (mip maps)
// "True-colour textures" takes effect: ticked, and the PC port's bitmaps are the ones in use (the PlayStation textures are 15-bit at source)
inline bool true_colour_usable(const Settings& s) { return s.true_colour && !s.use_psx_textures; }

// The home page's reminders: "Not now" on day `off` hides one for kReminderDays. A clock set back a little keeps it hidden; a day further ahead than that is no answer
constexpr int kReminderDays = 7;
bool reminder_hidden(const std::string& off, const std::string& today);
// A file from before the 7 days holds DiscsPromptDismissed=1 / UpscalePromptDismissed=1: taken once as said `today`
void take_old_reminders(const IniFile& ini, Settings& settings, const std::string& today);

inline bool upscaled_textures_usable(const Settings& s) { return s.upscaled_textures && s.texture_filter == 1 && s.anisotropy != 0; }

}  // namespace thpsource2
