#include "settings.hpp"

#include "../../speed_run_levels.hpp"
#include "deck_names_generated.hpp"
#include "launcher/disc_music.hpp"
#include "launcher/stats.hpp"
#include "runtime/deck_pictures.hpp"
#include "runtime/level_set.hpp"
#include "runtime/moves_presets.hpp"
#include "runtime/style_models.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <tuple>

namespace thpsource2 {

namespace {

// [Game] Autokick in the file: 0 off, 1 on, 2 the old "Game setting" (the in-game page, now disabled: on, the game's default), 3 on until stopped (Settings 2)
int autokick_from_ini(int stored) {
    return stored == 0 ? 0 : stored == 3 ? 2 : 1;
}
constexpr const char* kWindow = "Window";
constexpr const char* kGraphics = "Graphics";
constexpr const char* kGamepad = "Gamepad";
constexpr const char* kLauncher = "Launcher";
constexpr const char* kGame = "Game";
constexpr const char* kSound = "Sound";
constexpr const char* kAtmosphere = "Atmosphere";
constexpr const char* kHotkeysSection = "Hotkeys";
constexpr const char* kSplitScreen = "SplitScreen";   // the Split Screen page's choices
constexpr const char* kPlayer2 = "Player2";           // player two's device and second key set (Controls > Players)
}  // namespace

const std::array<HotkeyInfo, kHotkeyCount> kHotkeys = {{
    {"Screenshot", "Screenshot", "SCREENSHOT", "Saved in the Screenshots folder."},
    {"Retry", "Retry", "RETRY", "Restart the current run."},
    {"Quit to launcher", "Quit", "QUIT", "Quit to the launcher."},
    {"Toggle fullscreen", "Fullscreen", "FULLSCREEN", "Toggle fullscreen."},
    {"Hour back", "HourBack", "HOUR_BACK", "Needs a chosen time of day or weather."},
    {"Hour forward", "HourForward", "HOUR_FORWARD", "Needs a chosen time of day or weather."},
    {"Next weather", "Weather", "WEATHER", "Needs a chosen time of day or weather."},
    {"Next track", "NextTrack", "NEXT_TRACK", "Skip to the next song."},
}};

HotkeyBinding default_hotkey(Hotkey which) {
    HotkeyBinding binding;
    switch (which) {
    case Hotkey::Screenshot:
        binding.key = 0x42;   // F8
        break;
    case Hotkey::Retry:
        binding.key = 0x3f;   // F5
        break;
    case Hotkey::Quit:
        binding.pad = (1u << 7) | (1u << 8);   // L3 + R3 (the two stick clicks)
        binding.hold_ms = 1000;
        break;
    case Hotkey::Fullscreen:
        binding.key = 0x1c;   // Enter
        binding.mods = kHotkeyAlt;
        break;
    case Hotkey::HourBack:
        binding.key = 0x1a;   // [
        break;
    case Hotkey::HourForward:
        binding.key = 0x1b;   // ]
        break;
    case Hotkey::Weather:
        binding.key = 0x35;   // /
        break;
    case Hotkey::NextTrack:
        binding.key = 0x31;   // N
        break;
    }
    return binding;
}

const char* hotkey_pad_bit_name(int bit) {
    static const char* const kNames[kHotkeyPadBits] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB",
                                                       "D-pad up", "D-pad down", "D-pad left", "D-pad right", "LT", "RT"};
    return bit >= 0 && bit < kHotkeyPadBits ? kNames[bit] : "?";
}

std::string hotkey_pad_name(std::uint32_t mask) {
    std::string text;
    for (int bit = 0; bit < kHotkeyPadBits; ++bit) {
        if ((mask & (1u << bit)) != 0) {
            text += (text.empty() ? "" : " + ") + std::string(hotkey_pad_bit_name(bit));
        }
    }
    return text.empty() ? "None" : text;
}

std::string hotkey_env_value(const HotkeyBinding& binding) {
    // an unbound hotkey is "0,0,0,0", not an empty value: the launcher's empty value unsets the variable, and the game then keeps its own default (F8 for the screenshot)
    return std::to_string(binding.key) + "," + std::to_string(binding.mods) + "," + std::to_string(binding.pad) + "," + std::to_string(binding.hold_ms);
}

// the multiples are of each level's own fog distance (the PlayStation's, OT_FOG_DISTANCE 100)
const std::array<FogOption, 5> kFogOptions = {{
    {"PSX (1x)", 100},
    {"PC (1.5x)", 150},
    {"Dreamcast (2.75x)", 275},
    {"Far (5x)", 500},
    {"Unlimited (no fog)", kFogOffDistance},
}};

const std::array<const char*, 3> kInternalResolutionOptions = {"PSX (512 x 240)", "PC (640 x 480)", "Native"};
const std::array<const char*, 2> kTextureFilterOptions = {"Sharp", "Smooth"};
const std::array<const char*, 6> kAnisotropyOptions = {"Off", "Trilinear", "2x", "4x", "8x", "16x"};
const std::array<int, 6> kAnisotropyValues = {0, 1, 2, 4, 8, 16};
const std::array<const char*, 3> kSupersampleOptions = {"Off", "1.5x", "2x"};
const std::array<int, 3> kSupersampleValues = {100, 150, 200};
const std::array<const char*, 5> kAspectOptions = {"Auto", "4:3", "16:9", "16:10", "21:9"};
const std::array<const char*, 4> kScalingOptions = {"Clean", "Sharp pixels", "Nearest pixels", "CRT"};
const std::array<const char*, 3> kAmbientOcclusionOptions = {"Off", "Low", "High"};
const std::array<const char*, 3> kSwitchOptions = {"Off", "On", "Use in-game option"};
const std::array<const char*, kSplitModeCount> kSplitModeNames = {"Free Skate", "Trick Attack", "Graffiti", "Tag", "Horse", "Combo Duel", "Gap Hunt"};
const std::array<int, kSplitModeCount> kSplitModeValues = {4, 5, 8, 9, 7, 5, 5};
const std::array<const char*, kSplitModeCount> kSplitModeWords = {"4", "5", "8", "9", "7", "combo", "gaps"};
const std::array<const char*, 4> kSplitTimeNames = {"One Minute", "Two Minutes", "Five Minutes", "Ten Minutes"};
const std::array<int, 4> kSplitTimeMinutes = {1, 2, 5, 10};
const std::array<const char*, 4> kPlayerOneDevices = {"Keyboard and Controller 1", "Keyboard", "Controller 1", "Controller 2"};
const std::array<const char*, 3> kPlayerTwoDevices = {"Controller 2", "Controller 1", "Keyboard (second key set)"};

bool split_mode_timed(int mode) { return (mode >= 1 && mode <= 3) || mode >= kSplitFirstNew; }

int player_one_pad(int device) { return device == 0 || device == 2 ? 0 : device == 3 ? 1 : -1; }
int player_two_pad(int device) { return device == 0 ? 1 : device == 1 ? 0 : -1; }

KeySet default_player_two_keys() {
    // in kActions' order: Ollie Numpad 2, Grind Numpad 8, Grab Numpad 4, Flip Numpad 6, Spin Left Numpad 7, Nollie Numpad 1, Spin Right Numpad 9, Switch Numpad 3,
    // Pause Numpad -, Camera Numpad +, and the arrows
    static constexpr std::uint8_t kCodes[14] = {0x50, 0x48, 0x4b, 0x4d, 0x47, 0x4f, 0x49, 0x51, 0x4a, 0x4e, 0xc8, 0xd0, 0xcb, 0xcd};
    KeySet keys{};
    for (std::size_t a = 0; a < keys.size(); ++a) {
        keys[a] = {kCodes[a], 0, 0};
    }
    return keys;
}

std::string key_set_text(const KeySet& keys) {
    std::string text;
    for (std::size_t a = 0; a < keys.size(); ++a) {
        text += a == 0 ? "" : ",";
        bool first = true;
        for (const std::uint8_t code : keys[a]) {
            if (code != 0) {
                char hex[4];
                std::snprintf(hex, sizeof hex, "%02x", static_cast<unsigned>(code));
                text += (first ? "" : "+") + std::string(hex);
                first = false;
            }
        }
    }
    return text;
}

KeySet key_set_from_text(std::string_view text, const KeySet& fallback) {
    KeySet keys{};
    std::size_t action = 0, at = 0;
    while (true) {
        const std::size_t comma = text.find(',', at);
        const std::string_view field = text.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at);
        if (action >= keys.size()) {
            return fallback;
        }
        std::size_t slot = 0, from = 0;
        while (from < field.size()) {
            const std::size_t plus = field.find('+', from);
            const std::string code(field.substr(from, plus == std::string_view::npos ? std::string_view::npos : plus - from));
            from = plus == std::string_view::npos ? field.size() : plus + 1;
            char* end = nullptr;
            const unsigned long value = std::strtoul(code.c_str(), &end, 16);
            if (code.empty() || end == nullptr || *end != '\0' || value == 0 || value > 255 || slot >= 3) {
                return fallback;
            }
            keys[action][slot++] = static_cast<std::uint8_t>(value);
        }
        ++action;
        if (comma == std::string_view::npos) {
            break;
        }
        at = comma + 1;
    }
    return action == keys.size() ? keys : fallback;
}

std::string normalize_horse_word(std::string_view text) {
    std::string word;
    for (const char c : text) {
        if (c == ' ') {
            continue;
        }
        const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (upper < 'A' || upper > 'Z') {
            return "HORSE";
        }
        word.push_back(upper);
    }
    return word.empty() || word.size() > 10 ? "HORSE" : word;
}

std::string split_device_clash(const Settings& s) {
    const int one = player_one_pad(s.player_one_device);
    const int two = player_two_pad(s.player_two_device);
    if (one >= 0 && one == two) {
        return std::string("Both players are on Controller ") + std::to_string(one + 1) + ". Choose another device for player 2 in Settings > Controls > Players.";
    }
    return "";
}

const std::array<const char*, 13> kLevelNames = {"The Hangar", "School II", "Marseille", "NY City", "Venice Beach", "Skatestreet", "Philadelphia",
                                                 "The Bullring", "Chopper Drop", "Skatepark Heaven", "Downhill Jam", "Skatepark Chicago", "Warehouse"};
const std::array<int, 19> kSplitLevelIds = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 14, 15, 16, 17, 18, 19, 20, 21, 22};
const std::array<const char*, 19> kSplitLevelNames = {"The Hangar",      "School II",      "Marseille",      "NY City",          "Venice Beach",
                                                      "Skatestreet",     "Philadelphia",   "The Bullring",   "Chopper Drop",     "Skatepark Heaven",
                                                      "THPS1 Warehouse", "THPS1 School",  "THPS1 Mall",       "THPS1 Skatepark Chicago",
                                                      "THPS1 Downtown",  "THPS1 Downhill Jam", "THPS1 Burnside", "THPS1 Streets", "THPS1 Roswell"};
int split_level_index(int id) {
    for (std::size_t k = 0; k < kSplitLevelIds.size(); ++k) {
        if (kSplitLevelIds[k] == id) {
            return static_cast<int>(k);
        }
    }
    return 0;
}
namespace {
// "THPS3 Foundry" .. "THPS4 a9xxx": the imported sets' names, index = id - kSplitThps3First
const std::vector<std::string>& imported_split_names() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> out;
        for (const int set : {opentony::runtime::level_set::kThps3, opentony::runtime::level_set::kThps4}) {
            int count = 0;
            const opentony::runtime::level_set::ImportedLevel* levels = opentony::runtime::level_set::imported_levels(set, &count);
            for (int k = 0; k < (set == opentony::runtime::level_set::kThps3 ? kSplitThps4First - kSplitThps3First : count); ++k) {
                out.push_back(k < count ? std::string(set == opentony::runtime::level_set::kThps3 ? "THPS3 " : "THPS4 ") + levels[k].name : std::string("?"));
            }
        }
        return out;
    }();
    return names;
}
}  // namespace
int split_level_set(int id) {
    const int thps4 = static_cast<int>(imported_split_names().size()) + kSplitThps3First;
    return id >= kSplitThps4First && id < thps4 ? opentony::runtime::level_set::kThps4 : id >= kSplitThps3First && id < kSplitThps4First ? opentony::runtime::level_set::kThps3
         : id >= kSplitThps1First && id < kSplitThps3First                         ? opentony::runtime::level_set::kThps1
                                                                                     : 0;
}
int split_level_row(int id) {
    switch (split_level_set(id)) {
    case opentony::runtime::level_set::kThps1: return id - kSplitThps1First;
    case opentony::runtime::level_set::kThps3: return id - kSplitThps3First;
    case opentony::runtime::level_set::kThps4: return id - kSplitThps4First;
    default: return id;
    }
}
SplitLevelList split_level_list(bool thps3, bool thps4) {
    SplitLevelList list;
    list.ids.assign(kSplitLevelIds.begin(), kSplitLevelIds.end());
    list.names.assign(kSplitLevelNames.begin(), kSplitLevelNames.end());
    const std::vector<std::string>& names = imported_split_names();
    for (int k = 0; k < static_cast<int>(names.size()); ++k) {
        const int id = kSplitThps3First + k;
        const int set = split_level_set(id);
        if (names[static_cast<std::size_t>(k)] != "?" && ((set == opentony::runtime::level_set::kThps3 && thps3) || (set == opentony::runtime::level_set::kThps4 && thps4))) {
            list.ids.push_back(id);
            list.names.push_back(names[static_cast<std::size_t>(k)].c_str());
        }
    }
    return list;
}
int split_level_id(int stored) {
    if (split_level_set(stored) >= opentony::runtime::level_set::kThps3 && imported_split_names()[static_cast<std::size_t>(stored - kSplitThps3First)] != "?") {
        return stored;   // an imported level (whether it is still imported is checked at launch)
    }
    if (stored == 10) {
        return kSplitThps1First + 5;   // Downhill Jam: THPS1's row 5
    }
    if (stored == 11) {
        return kSplitThps1First + 3;   // Skatepark Chicago: THPS1's, row 3
    }
    if (stored == 12) {
        return kSplitThps1First;   // Warehouse: THPS1's row 0
    }
    return kSplitLevelIds[static_cast<std::size_t>(split_level_index(stored))];
}
const char* split_level_name(int id) {
    for (std::size_t k = 0; k < kSplitLevelIds.size(); ++k) {
        if (kSplitLevelIds[k] == id) {
            return kSplitLevelNames[k];
        }
    }
    if (split_level_set(id) >= opentony::runtime::level_set::kThps3) {
        return imported_split_names()[static_cast<std::size_t>(id - kSplitThps3First)].c_str();
    }
    return id >= 0 && id < static_cast<int>(kLevelNames.size()) ? kLevelNames[static_cast<std::size_t>(id)] : "?";
}
const std::array<const char*, 7> kTimeOfDayNames = {"Level default", "Dawn", "Midday", "Sunset", "Night", "Fast Cycle", "Real Time"};   // as Arcade's (2026-12-20)
const std::array<const char*, 7> kArcadeTimeNames = {"Level default", "Dawn", "Midday", "Sunset", "Night", "Fast Cycle", "Real Time"};
void copy_arcade_keys(Settings& to, const Settings& from) {
    to.quick_skater = from.quick_skater;
    to.new_skater = from.new_skater;
    to.quick_look = from.quick_look;
    to.shuffle_skater = from.shuffle_skater;
    to.arcade_time_of_day = from.arcade_time_of_day;
    to.arcade_weather = from.arcade_weather;
    to.arcade_shuffle_time_of_day = from.arcade_shuffle_time_of_day;
    to.arcade_shuffle_weather = from.arcade_shuffle_weather;
    to.arcade_decks = from.arcade_decks;
    to.arcade_deck_refs = from.arcade_deck_refs;
    to.arcade_style_refs = from.arcade_style_refs;
    to.arcade_shuffle_deck = from.arcade_shuffle_deck;
    to.arcade_shuffle_style = from.arcade_shuffle_style;
    to.deck_filter_game = from.deck_filter_game;
    to.deck_filter_skater = from.deck_filter_skater;
    to.arcade_trucks = from.arcade_trucks;
    to.arcade_ride = from.arcade_ride;
    to.arcade_kart_paint = from.arcade_kart_paint;
    to.moves = from.moves;
    to.arcade_stats = from.arcade_stats;
    to.arcade_vanilla_stats = from.arcade_vanilla_stats;
    to.arcade_deck_premium = from.arcade_deck_premium;
}
std::string arcade_stats_summary(const Settings& s) {
    if (s.arcade_vanilla_stats != PerSkater<int>{}) {
        return "Original";
    }
    const int first = s.arcade_stats[0][0];
    bool same = true;
    for (const auto& skater : s.arcade_stats) {
        same = same && std::all_of(skater.begin(), skater.end(), [first](int value) { return value == first; });
    }
    return (!same ? std::string("Custom") : first == 10 ? std::string("Maxed Stats") : "All " + std::to_string(first)) + (s.arcade_deck_premium[0] != 0 ? "" : ", no deck bonus");
}
const std::array<const char*, 5> kWeatherNames = {"Level default", "Overcast", "Rainy", "Snowy", "Clear"};
void shuffle_quick_start(Settings& s, std::uint32_t random) {
    // a small mixer of its own (splitmix32): every pick its own draw from the one number
    const auto draw = [&random](int count) {
        random += 0x9e3779b9u;
        std::uint32_t z = random;
        z = (z ^ (z >> 16)) * 0x85ebca6bu;
        z = (z ^ (z >> 13)) * 0xc2b2ae35u;
        z ^= z >> 16;
        return static_cast<int>(z % static_cast<std::uint32_t>(count));
    };
    if (s.shuffle_level) {
        int levels[kLevelNames.size()];
        int count = 0;
        for (int k = 0; k < static_cast<int>(kLevelNames.size()); ++k) {
            if (s.quick_mode != 2 || speed_run_level(k)) {
                levels[count++] = k;
            }
        }
        s.quick_level = levels[draw(count)];
    }
    if (s.shuffle_skater) {
        const std::vector<int> skaters = offered_skaters();
        const int skater = skaters[static_cast<std::size_t>(draw(static_cast<int>(skaters.size())))];
        choose_skater(s, skater);
        s.quick_look = draw(skater_style_count(skater));
    }
    if (s.shuffle_time_of_day) {
        s.time_of_day = draw(static_cast<int>(kTimeOfDayNames.size()));
    }
    if (s.shuffle_weather) {   // never Default (off): a shuffle picks a weather
        s.weather = 1 + draw(static_cast<int>(kWeatherNames.size()) - 1);
    }
}

void shuffle_atmosphere(Settings& s, std::uint32_t random) {
    // the home page's time of day and weather Shuffle boxes for a launch that is not a Quick Start (Career, Split Screen), drawn as shuffle_quick_start draws
    const auto draw = [&random](int count) {
        random += 0x9e3779b9u;
        std::uint32_t z = random;
        z = (z ^ (z >> 16)) * 0x85ebca6bu;
        z = (z ^ (z >> 13)) * 0xc2b2ae35u;
        z ^= z >> 16;
        return static_cast<int>(z % static_cast<std::uint32_t>(count));
    };
    if (s.shuffle_time_of_day) {
        s.time_of_day = draw(static_cast<int>(kTimeOfDayNames.size()));
    }
    if (s.shuffle_weather) {   // never Default (off)
        s.weather = 1 + draw(static_cast<int>(kWeatherNames.size()) - 1);
    }
}

float time_of_day_hour(int time_of_day) {
    static constexpr float kHours[6] = {-1.0f, 6.0f, 12.5f, 19.0f, 23.5f, 6.0f};   // between the stops of runtime/atmosphere.cpp (Morning as set with the hour keys, 2026-12-05; Sunset one [ tap before the 19.5 stop, 2026-12-07); Day to Night starts at Morning
    return time_of_day >= 0 && time_of_day < 6 ? kHours[time_of_day] : -1.0f;
}
const std::array<const char*, 20> kSkaterNames = {"Tony Hawk", "Bob Burnquist", "Steve Caballero", "Kareem Campbell", "Rune Glifberg", "Eric Koston", "Bucky Lasek",
                                                  "Rodney Mullen", "Chad Muska", "Andrew Reynolds", "Geoff Rowley", "Elissa Steamer", "Jamie Thomas",
                                                  "Custom Skater A", "Custom Skater B", "Custom Skater C", "Custom Skater D", "Officer Dick", "Private Carrera",
                                                  "Spider-Man"};

bool skater_is_custom(int skater) { return skater >= 13 && skater <= 16; }
bool quick_skater_offered(int skater) { return skater >= 0 && skater < static_cast<int>(kSkaterNames.size()) && skater != 16; }

bool speed_run_level(int level) { return opentony::speed_run_level(level); }
bool board_speed_run_level(int level) {
    if (level >= 14 && level < 23) {   // scores.hpp kThps1First..kBoardLevelCount
        const int row = level - 14;
        return row != 3 && row != 6 && row != 8;   // arcade_lists.hpp thps1_contest_row
    }
    if (level >= 23 && level < 32) {   // THPS3's goal levels: Foundry, Los Angeles, Suburbia, Airport, Canada (arcade_lists.hpp kCareerThps3)
        const int row = level - 23;
        return row == 0 || row == 1 || row == 3 || row == 4 || row == 6;
    }
    return speed_run_level(level);
}

const char* skater_label(int skater) {
    return skater >= 0 && skater < static_cast<int>(kSkaterNames.size()) ? kSkaterNames[static_cast<std::size_t>(skater)] : opentony::runtime::new_skaters::name(skater);
}
bool skater_is_bonus(int skater) {
    return (skater >= 17 && skater < static_cast<int>(kSkaterNames.size())) || (opentony::runtime::new_skaters::is_new(skater) && skater != opentony::runtime::new_skaters::kFirst);   // (kFirst: Bam Margera, a pro)
}
std::string skater_list_name(int skater) { return std::string(skater_label(skater)) + (skater_is_bonus(skater) ? " (bonus)" : ""); }
int chosen_skater(const Settings& s) { return opentony::runtime::new_skaters::playable(s.new_skater, s.quick_skater); }
int chosen_skater(const SplitPlayer& player) { return opentony::runtime::new_skaters::playable(player.new_skater, player.skater); }
namespace {
void choose(int& row, std::string& key, int skater) {
    if (opentony::runtime::new_skaters::is_new(skater)) {
        key = opentony::runtime::new_skaters::of(skater).key;
    } else {
        row = skater;
        key.clear();
    }
}
}  // namespace
void choose_skater(Settings& s, int skater) { choose(s.quick_skater, s.new_skater, skater); }
void choose_skater(SplitPlayer& player, int skater) { choose(player.skater, player.new_skater, skater); }
bool skater_before(int a, int b) {
    const auto group = [](int k) { return skater_is_custom(k) ? 3 : skater_is_bonus(k) ? 2 : opentony::runtime::new_skaters::is_new(k) ? 1 : 0; };
    return std::pair(group(a), a) < std::pair(group(b), b);
}
std::vector<int> offered_skaters() {
    std::vector<int> out;
    for (int k = 0; k < static_cast<int>(kSkaterSlots); ++k) {
        if (quick_skater_offered(k) || opentony::runtime::new_skaters::there(k)) {
            out.push_back(k);
        }
    }
    std::sort(out.begin(), out.end(), skater_before);
    return out;
}

int skater_deck_count(int skater) { return skater_is_custom(skater) ? 20 : 8; }

std::string style_ref_for(int skater, const std::string& text) {
    namespace styles = opentony::runtime::styles;
    const styles::Ref ref = styles::parse(text);
    return styles::find(skater, ref) != nullptr ? styles::format(ref) : std::string();
}

PerSkater<std::string> style_refs_from(const std::string& text) {
    PerSkater<std::string> out;
    std::size_t at = 0;
    for (std::size_t k = 0; k < kSkaterNames.size() && at <= text.size(); ++k) {
        const std::size_t end = std::min(text.find(',', at), text.size());
        out[k] = style_ref_for(static_cast<int>(k), text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

std::string style_refs_text(const PerSkater<std::string>& refs) { return deck_refs_text(refs); }   // the same list form

PerSkater<std::string> deck_refs_from(const std::string& text) {
    PerSkater<std::string> out;
    std::size_t at = 0;
    for (std::size_t k = 0; k < kSkaterNames.size(); ++k) {
        std::string& ref = out[k];
        const std::size_t comma = at > text.size() ? std::string::npos : text.find(',', at);
        if (at <= text.size()) {
            ref = opentony::runtime::decks::format(opentony::runtime::decks::parse(text.substr(at, comma == std::string::npos ? comma : comma - at)));
        }
        at = comma == std::string::npos ? text.size() + 1 : comma + 1;
    }
    return out;
}

std::string deck_refs_text(const PerSkater<std::string>& refs) {
    std::string out;
    bool any = false;
    for (std::size_t k = 0; k < kSkaterNames.size(); ++k) {
        out += (k ? "," : "") + refs[k];
        any = any || !refs[k].empty();
    }
    return any ? out : std::string();
}

const char* skater_deck_name(int skater, int deck) {
    if (opentony::runtime::new_skaters::is_new(skater)) {
        const char* name = opentony::runtime::new_skaters::found(skater).deck_names[static_cast<std::size_t>(deck >= 0 && deck < 8 ? deck : 0)];
        return name != nullptr ? name : "?";
    }
    if (skater < 0 || skater >= static_cast<int>(kDeckSetNames.size())) {
        return "?";
    }
    if (deck < 0 || deck >= skater_deck_count(skater)) {
        deck = 0;
    }
    return deck < 8 ? kDeckSetNames[static_cast<std::size_t>(skater)][static_cast<std::size_t>(deck)] : kExtraDeckNames[static_cast<std::size_t>(deck - 8)];
}

const std::array<const char*, 3> kTruckNames = {"Tight", "Medium", "Loose"};

namespace {
int truck_limit(int) { return static_cast<int>(kTruckNames.size()); }
int switch_limit(int) { return 2; }
}  // namespace

const std::array<const char*, 10> kStatNames = {"Air", "Hangtime", "Ollie", "Speed", "Spin", "Landing", "Switch", "Rail Balance", "Lip Balance", "Manuals"};

std::array<int, 10> vanilla_stats(int skater) {
    static constexpr std::array<std::array<int, 10>, 20> kBase = {{
        {7, 5, 2, 6, 8, 5, 3, 3, 6, 5}, {6, 5, 5, 5, 5, 3, 8, 2, 7, 4}, {6, 5, 5, 6, 3, 5, 5, 6, 5, 4}, {7, 2, 6, 5, 8, 4, 5, 6, 2, 5},
        {7, 7, 5, 6, 5, 3, 4, 4, 6, 3}, {4, 3, 7, 5, 4, 4, 7, 7, 3, 6}, {7, 7, 3, 6, 7, 3, 5, 3, 7, 2}, {2, 2, 6, 5, 8, 2, 8, 7, 2, 8},
        {4, 3, 8, 6, 4, 7, 5, 8, 3, 2}, {4, 2, 8, 4, 5, 7, 5, 8, 4, 3}, {6, 2, 6, 4, 5, 5, 4, 8, 7, 3}, {6, 4, 5, 5, 5, 4, 5, 6, 5, 5},
        {4, 3, 7, 6, 4, 8, 4, 7, 4, 3}, {5, 4, 5, 5, 4, 4, 4, 5, 4, 5}, {5, 4, 5, 5, 4, 4, 4, 5, 4, 5}, {5, 4, 5, 5, 4, 4, 4, 5, 4, 5},
        {5, 4, 5, 5, 4, 4, 4, 5, 4, 5}, {6, 6, 5, 7, 5, 4, 5, 4, 4, 4}, {5, 5, 4, 5, 4, 4, 4, 6, 6, 7}, {7, 7, 5, 5, 5, 4, 4, 6, 3, 4},
    }};
    return kBase[static_cast<std::size_t>(std::clamp(skater, 0, 19))];
}

std::size_t stats_row(int skater) { return static_cast<std::size_t>(skater < static_cast<int>(kSkaterNames.size()) ? std::max(skater, 0) : 0); }
std::array<int, 10> arcade_skater_stats(const Settings& s, int skater) {
    const std::size_t k = stats_row(skater);
    return s.arcade_vanilla_stats[k] != 0 ? vanilla_stats(opentony::runtime::new_skaters::is_new(skater) ? opentony::runtime::new_skaters::of(skater).like : skater) : s.arcade_stats[k];
}

std::string arcade_stats_text(const PerSkater<std::array<int, 10>>& stats) {
    std::string text;
    for (std::size_t k = 0; k < kSkaterNames.size(); ++k) {
        text += k == 0 ? "" : ",";
        for (const int v : stats[k]) {
            text += v >= 10 ? 'A' : static_cast<char>('0' + std::clamp(v, 0, 9));
        }
    }
    return text;
}

PerSkater<std::array<int, 10>> arcade_stats_values(const std::string& text) {
    auto stats = arcade_max_stats();
    std::size_t at = 0;
    for (std::size_t k = 0; k < kSkaterNames.size() && at < text.size(); ++k) {
        const std::size_t end = std::min(text.find(',', at), text.size());
        const std::string item = text.substr(at, end - at);
        if (item.size() == 10) {
            for (std::size_t i = 0; i < 10; ++i) {
                const char c = item[i];
                if (c >= '0' && c <= '9') {
                    stats[k][i] = c - '0';
                } else if (c == 'A' || c == 'a') {
                    stats[k][i] = 10;
                }
            }
        }
        at = end + 1;
    }
    return stats;
}

std::string per_skater_text(const PerSkater<int>& values) {
    std::string text;
    for (std::size_t k = 0; k < kSkaterNames.size(); ++k) {
        text += (k == 0 ? "" : ",") + std::to_string(values[k]);
    }
    return text;
}

PerSkater<int> per_skater_values(const std::string& text, int fallback, int (*limit)(int skater)) {
    PerSkater<int> values = per_skater(fallback);
    std::size_t at = 0;
    for (std::size_t k = 0; k < kSkaterNames.size() && at <= text.size(); ++k) {
        const std::size_t end = std::min(text.find(',', at), text.size());
        const std::string item = text.substr(at, end - at);
        char* stop = nullptr;
        const long value = std::strtol(item.c_str(), &stop, 10);
        if (!item.empty() && stop != nullptr && *stop == '\0' && value >= 0 && value < limit(static_cast<int>(k))) {
            values[k] = static_cast<int>(value);
        }
        at = end + 1;
    }
    return values;
}

int skater_style_count(int skater) {   // a created skater has one look, its own; a new skater none of THPS2's (one, so that a look is always 0)
    return skater == 0 ? 3 : skater == 19 ? 4 : skater_is_custom(skater) || skater >= static_cast<int>(kSkaterNames.size()) ? 1 : 2;
}

namespace {
std::string new_skater_section(int skater) { return std::string("Skater ") + opentony::runtime::new_skaters::of(skater).key; }
std::string new_skater_key(const std::string& text) { return opentony::runtime::new_skaters::number(text) >= 0 ? text : std::string(); }
}  // namespace

void read_new_skaters(Settings& s, const IniFile& ini) {
    namespace decks = opentony::runtime::decks;
    s.new_skater = new_skater_key(ini.get_string("Game", "NewSkater", ""));
    for (int skater = static_cast<int>(kSkaterNames.size()); skater < static_cast<int>(kSkaterSlots); ++skater) {
        const std::string section = new_skater_section(skater);
        const auto k = static_cast<std::size_t>(skater);
        s.arcade_decks[k] = std::clamp(ini.get_int(section.c_str(), "Deck", 0), 0, skater_deck_count(skater) - 1);
        s.arcade_deck_refs[k] = decks::format(decks::parse(ini.get_string(section.c_str(), "ImportedDeck", "")));
        s.arcade_style_refs[k] = style_ref_for(skater, ini.get_string(section.c_str(), "ImportedStyle", ""));
        s.arcade_trucks[k] = std::clamp(ini.get_int(section.c_str(), "Trucks", 1), 0, truck_limit(skater) - 1);
    }
}

void write_new_skaters(IniFile& ini, const PerSkater<int>& decks, const PerSkater<std::string>& deck_refs, const PerSkater<std::string>& style_refs, const PerSkater<int>& trucks) {
    for (int skater = static_cast<int>(kSkaterNames.size()); skater < static_cast<int>(kSkaterSlots); ++skater) {
        const std::string section = new_skater_section(skater);
        const auto k = static_cast<std::size_t>(skater);
        if (decks[k] == 0 && deck_refs[k].empty() && style_refs[k].empty() && trucks[k] == 1 && !ini.get(section.c_str(), "Deck")) {
            continue;   // never changed: the file has no such section, as without a disc
        }
        ini.set_int(section.c_str(), "Deck", decks[k]);
        ini.set(section.c_str(), "ImportedDeck", deck_refs[k]);
        ini.set(section.c_str(), "ImportedStyle", style_refs[k]);
        ini.set_int(section.c_str(), "Trucks", trucks[k]);
    }
}

int fog_option_index(int distance) {
    for (std::size_t k = 0; k + 1 < kFogOptions.size(); ++k) {
        if (distance <= kFogOptions[k].distance) {
            return static_cast<int>(k);
        }
    }
    return static_cast<int>(kFogOptions.size() - 1);
}

int anisotropy_option_index(int value) {
    for (std::size_t k = 0; k < kAnisotropyValues.size(); ++k) {
        if (kAnisotropyValues[k] == value) {
            return static_cast<int>(k);
        }
    }
    return static_cast<int>(kAnisotropyValues.size() - 1);
}

const std::array<const char*, 7> kTextureFilteringOptions = {"Original (pixelated)", "Bilinear", "Trilinear", "Anisotropic 2x",
                                                             "Anisotropic 4x", "Anisotropic 8x", "Anisotropic 16x"};

int texture_filtering_index(const Settings& s) {
    return s.texture_filter != 1 ? 0 : 1 + anisotropy_option_index(s.anisotropy);   // kAnisotropyValues: 0 bilinear, 1 trilinear, 2..16
}

void set_texture_filtering(Settings& s, int index) {
    if (index <= 0) {
        s.texture_filter = 0;   // anisotropy kept: it means nothing with sharp textures
        return;
    }
    s.texture_filter = 1;
    s.anisotropy = kAnisotropyValues[static_cast<std::size_t>(std::min<int>(index - 1, static_cast<int>(kAnisotropyValues.size()) - 1))];
}

// the fog sets object detail too: the PlayStation and PC fog keep the game's own distances (100: its pop-in and rougher models, as the originals),
// any farther fog or none draws every object at full detail as far as it can (OT_DETAIL_DISTANCE=max)
int detail_distance_for_fog(int fog_distance) {
    return fog_distance <= 150 ? 100 : kDetailMaxDistance;
}

bool frame_rate_judders(int frame_rate, int vsync, float refresh_hz) {
    if (vsync == 0 || refresh_hz <= 0.0f || frame_rate <= 0) {
        return false;
    }
    const float multiple = refresh_hz / static_cast<float>(frame_rate);
    const float nearest = std::round(multiple);
    // a display at 119.88 or 59.94 Hz counts as 120 or 60 (within 1 Hz of a multiple)
    return nearest < 1.0f || std::abs(refresh_hz - nearest * static_cast<float>(frame_rate)) > 1.0f;
}

int supersample_option_index(int value) {
    for (std::size_t k = 0; k < kSupersampleValues.size(); ++k) {
        if (kSupersampleValues[k] == value) {
            return static_cast<int>(k);
        }
    }
    return 0;
}

WindowMode Settings::window_mode() const {
    if (!windowed) {
        return WindowMode::Fullscreen;
    }
    return borderless ? WindowMode::Borderless : WindowMode::Windowed;
}

void Settings::set_window_mode(WindowMode mode) {
    windowed = mode != WindowMode::Fullscreen;
    borderless = mode == WindowMode::Borderless;
}

Settings default_settings() {
    return Settings{};
}

const std::array<const char*, kPresetCount> kPresetNames = {"Enhanced", "Original PC", "Original PSX", "Potato PC"};
namespace {
constexpr int kPotatoPreset = 3;
}

void copy_preset_options(const Settings& from, Settings& to) {
    to.aspect = from.aspect;
    to.hud_size = from.hud_size;
    to.grind_meter = from.grind_meter;
    to.music_now_playing = from.music_now_playing;
    to.frame_rate = from.frame_rate;
    to.internal_resolution = from.internal_resolution;
    to.msaa = from.msaa;
    to.smooth_cutouts = from.smooth_cutouts;
    to.supersample = from.supersample;
    to.texture_filter = from.texture_filter;
    to.anisotropy = from.anisotropy;
    to.sharp_hud = from.sharp_hud;
    to.scaling = from.scaling;
    to.crt_curve = from.crt_curve;
    to.psx_colour = from.psx_colour;
    to.use_psx_textures = from.use_psx_textures;
    to.fog_distance = from.fog_distance;
    to.psx_dither = from.psx_dither;
    to.ambient_occlusion = from.ambient_occlusion;
    to.true_colour = from.true_colour;
    to.upscaled_textures = from.upscaled_textures;
    to.camera_stick = from.camera_stick;
    to.autokick = from.autokick;
    to.vibration = from.vibration;
    to.camera_views = from.camera_views;
    to.play_movies = from.play_movies;
    to.button_icons = from.button_icons;
}

namespace {
// the preset options as compared: the fog by the option it shows (a distance beyond the last is Off), every other value as it is
auto preset_options(const Settings& s) {
    return std::make_tuple(s.aspect, s.hud_size, s.grind_meter, s.music_now_playing, s.frame_rate, s.internal_resolution, s.msaa,
                           s.smooth_cutouts, s.supersample, s.texture_filter, s.anisotropy, s.sharp_hud, s.scaling, s.crt_curve, s.psx_colour, s.use_psx_textures,
                           fog_option_index(s.fog_distance), s.psx_dither, s.ambient_occlusion, s.true_colour, s.upscaled_textures, s.camera_stick,
                           s.autokick, s.vibration, s.camera_views, s.play_movies, s.button_icons);
}

// The keys of THPSource2.ini that hold the preset options, with their sections: a custom preset in Config\Presets.ini keeps these under its own section
struct PresetKey {
    const char* section;
    const char* key;
};
constexpr PresetKey kPresetKeys[] = {
    {kWindow, "FrameRate"},          {kWindow, "Aspect"},           {kWindow, "HudSize"},
    {kGraphics, "PSXColor"},         {kGraphics, "MSAA"},           {kGraphics, "SmoothCutouts"},    {kGraphics, "Supersample"},   {kGraphics, "Scaling"},         {kGraphics, "CrtCurve"},
    {kGraphics, "UsePSXTextures"},   {kGraphics, "FogDistance"},    {kGraphics, "TextureFilter"}, {kGraphics, "Anisotropy"},
    {kGraphics, "SharpHud"},         {kGraphics, "UpscaledTextures"}, {kGraphics, "TrueColour"},     {kGraphics, "PSXDither"},     {kGraphics, "AmbientOcclusion"},
    {kGraphics, "InternalResolution"}, {kGamepad, "CameraStick"},   {kGame, "Autokick"},             {kGame, "Vibration"},         {kGame, "CameraViews"},
    {kGame, "GrindMeter"},           {kSound, "MusicNowPlaying"},   {kLauncher, "PlayMovies"},         {kGamepad, "ButtonIcons"},
};

// The extras of a player's preset (CustomPreset::extras, in this order): what a built-in preset leaves alone. Each is a field of Settings with its THPSource2.ini key
struct PresetExtra {
    const char* section;
    const char* key;
    void (*copy)(const Settings& from, Settings& to);
    bool (*same)(const Settings& a, const Settings& b);
};
template <auto Member>
constexpr PresetExtra extra(const char* section, const char* key) {
    return PresetExtra{section, key, [](const Settings& from, Settings& to) { to.*Member = from.*Member; },
                       [](const Settings& a, const Settings& b) { return a.*Member == b.*Member; }};
}
constexpr PresetExtra kPresetExtras[kPresetExtraCount] = {
    extra<&Settings::show_fps>(kGame, "ShowFPS"),
    extra<&Settings::hud_score>(kGame, "HudScore"),
    extra<&Settings::hud_clock>(kGame, "HudClock"),
    extra<&Settings::hud_switch_icon>(kGame, "HudSwitchIcon"),
    extra<&Settings::hud_trick_string>(kGame, "HudTrickString"),
    extra<&Settings::hud_manual_meter>(kGame, "HudManualMeter"),
    extra<&Settings::trick_tips>(kGame, "TrickTips"),
    extra<&Settings::new_gap_message>(kGame, "NewGapMessage"),
    extra<&Settings::trophy_popups>(kGame, "TrophyPopups"),
    extra<&Settings::trophy_sound>(kGame, "TrophySound"),
    extra<&Settings::time_of_day>(kAtmosphere, "TimeOfDay"),
    extra<&Settings::weather>(kAtmosphere, "Weather"),
    extra<&Settings::shuffle_time_of_day>(kAtmosphere, "ShuffleTimeOfDay"),
    extra<&Settings::shuffle_weather>(kAtmosphere, "ShuffleWeather"),
    extra<&Settings::haze>(kGraphics, "Haze"),
    extra<&Settings::film_grain>(kGraphics, "FilmGrain"),
    extra<&Settings::film_grain_strength>(kGraphics, "FilmGrainStrength"),
    extra<&Settings::vignette_strength>(kGraphics, "VignetteStrength"),
    extra<&Settings::night_lights>(kGraphics, "NightLights"),
    extra<&Settings::glow>(kGraphics, "Glow"),
    extra<&Settings::glow_strength>(kGraphics, "GlowStrength"),
    extra<&Settings::sun_shafts>(kGraphics, "SunShafts"),
    extra<&Settings::sun_shafts_strength>(kGraphics, "SunShaftsStrength"),
    extra<&Settings::ambient_effects>(kGraphics, "AmbientEffects"),
    extra<&Settings::ambient_effects_amount>(kGraphics, "AmbientEffectsAmount"),
    extra<&Settings::ground_mist>(kGraphics, "GroundMist"),
    extra<&Settings::ground_mist_strength>(kGraphics, "GroundMistStrength"),
    extra<&Settings::music_level>(kSound, "MusicLevel"),
    extra<&Settings::sfx_level>(kSound, "SfxLevel"),
    extra<&Settings::custom_music>(kSound, "CustomMusic"),
    extra<&Settings::music_shuffle>(kSound, "MusicShuffle"),
    extra<&Settings::music_include_default>(kSound, "MusicIncludeDefault"),
    extra<&Settings::music_folders_off>(kSound, "MusicFoldersOff"),
    extra<&Settings::disc_music_shuffle>(kSound, "DiscMusicShuffle"),
    extra<&Settings::disc_music_original>(kSound, "DiscMusicOriginal"),
    extra<&Settings::music_by_level>(kSound, "MusicByLevel"),
    extra<&Settings::vector_fonts>(kGraphics, "VectorFonts"),   // the built-in presets set it, as the effects; an extra, so an own preset from before leaves it alone
};
}  // namespace

bool same_preset_options(const Settings& a, const Settings& b) { return preset_options(a) == preset_options(b); }

void apply_preset(Settings& s, int preset, bool upscaled_available) {
    // Potato PC (2026-12-26): the modern look for an old laptop or PC, that is Enhanced less what costs most (measured: docs/launcher/settings.md, "Presets")
    const bool potato = preset == kPotatoPreset, enhanced = preset == 0 || potato, psx = preset == 2;
    // Display: Enhanced the window's own shape and the HUD at the edges, 60 fps (every display holds it) and the song title; the originals 4:3, the
    // HUD at the game's own size and 30 fps; none of them shows the balance meter (a player can tick it)
    s.aspect = enhanced ? 0 : 1;
    s.hud_size = enhanced ? 0 : 100;
    s.grind_meter = false;
    s.music_now_playing = enhanced;
    s.frame_rate = enhanced ? 60 : 30;
    // Graphics: Enhanced everything at its most but supersampling (off: 2x took a laptop i5-8250U from 60 to 15 fps), with the PC's sharper textures (the upscaled set once it has been made); Original PC as it ran (640 x 480, PC
    // colour and fog); Original PSX the console on a TV (512 x 240, its own textures unfiltered, its colour, fog and dither, through the CRT)
    s.internal_resolution = enhanced ? 2 : psx ? 0 : 1;
    s.msaa = enhanced && !potato ? 2 : 0;
    s.smooth_cutouts = enhanced && !potato;
    s.supersample = 100;
    s.texture_filter = psx ? 0 : 1;
    s.anisotropy = enhanced ? 16 : 0;
    s.sharp_hud = true;   // always: no box since 2026-12-19
    s.scaling = psx ? 3 : 0;
    s.crt_curve = psx;
    s.psx_colour = preset != 1;
    s.use_psx_textures = psx;
    s.fog_distance = enhanced && !potato ? kFogOffDistance : psx ? 100 : 150;
    s.psx_dither = psx;
    s.ambient_occlusion = enhanced && !potato ? 2 : 0;
    s.true_colour = enhanced;
    s.vector_fonts = enhanced;   // no part of the match (kPresetExtras)
    s.upscaled_textures = enhanced && !potato && upscaled_available;   // they lengthen a slow PC's loads; the true-colour ones do not
    // Gameplay: neither original had the camera stick; Enhanced autokick on until a brake stops the skater, the originals plain on; every preset plays the intro movies
    s.camera_stick = enhanced;
    s.autokick = enhanced ? 2 : 1;
    s.vibration = enhanced ? 1 : 2;
    s.camera_views = enhanced ? 1 : 0;   // the originals the game's two cameras (Classic), Enhanced all six (Extended)
    s.play_movies = true;
    s.button_icons = enhanced ? 1 : psx ? 4 : 0;   // Original PC's texts name the keys, as it did; the PlayStation's its own button pictures
    // The originals are vanilla: no FPS counter, no new gap message or trophy card, none of the added picture effects, the level's own time of day and weather
    if (!enhanced) {
        s.show_fps = false;
        s.new_gap_message = false;
        s.trophy_popups = s.trophy_sound = false;
        s.haze = s.film_grain = s.glow = s.sun_shafts = s.ambient_effects = s.ground_mist = false;
        s.time_of_day = 0;
        s.weather = 0;
        s.shuffle_time_of_day = s.shuffle_weather = false;
        s.night_lights = false;
        s.arcade_time_of_day = 0;   // Arcade too: the level's own time of day and weather (v1.2.0)
        s.arcade_weather = 0;
        s.arcade_shuffle_time_of_day = s.arcade_shuffle_weather = false;
    } else {
        // Enhanced: the new gap message, the trophy card and every picture effect on, at the strengths THPSource2.ini holds. Potato PC: the effects off but
        // the night lighting, which costs little
        s.new_gap_message = true;
        s.trophy_popups = s.trophy_sound = true;
        s.haze = s.film_grain = s.glow = s.sun_shafts = s.ambient_effects = s.ground_mist = !potato;
        s.night_lights = true;   // v1.2.0: Enhanced night lighting is part of Enhanced
        // Arcade at the PC's own hour under a clear sky (v1.2.0); Classic Mode's time of day and weather stay the player's
        // (Potato PC leaves Arcade's to the player as well)
        if (!potato) {
            s.arcade_time_of_day = kRealTimeOfDay;
            s.arcade_weather = 4;
            s.arcade_shuffle_time_of_day = s.arcade_shuffle_weather = false;
        }
    }
}

void apply_custom_preset(Settings& settings, const CustomPreset& preset) {
    copy_preset_options(preset.values, settings);
    for (std::size_t k = 0; k < kPresetExtraCount; ++k) {
        if (preset.extras.test(k)) {
            kPresetExtras[k].copy(preset.values, settings);
        }
    }
}

bool custom_preset_matches(const CustomPreset& preset, const Settings& settings) {
    if (!same_preset_options(preset.values, settings)) {
        return false;
    }
    for (std::size_t k = 0; k < kPresetExtraCount; ++k) {
        if (preset.extras.test(k) && !kPresetExtras[k].same(preset.values, settings)) {
            return false;
        }
    }
    return true;
}

int preset_of(const Settings& settings, bool upscaled_available) {
    for (int preset = 0; preset < kPresetCount; ++preset) {
        Settings values = settings;
        apply_preset(values, preset, upscaled_available);
        if (same_preset_options(values, settings)) {
            return preset;
        }
    }
    return -1;
}

bool preset_name_valid(std::string_view name) {
    if (name.empty() || name.size() > kPresetNameMax || trim(name) != name || name.front() == ';' || name.front() == '#') {
        return false;
    }
    if (std::any_of(kPresetNames.begin(), kPresetNames.end(), [&](const char* builtin) { return equal_nocase(builtin, name); })) {
        return false;
    }
    return std::none_of(name.begin(), name.end(), [](char c) { return c == '[' || c == ']' || c == '\r' || c == '\n'; });
}

std::vector<CustomPreset> read_presets(const IniFile& ini) {
    std::vector<CustomPreset> presets;
    const std::vector<std::string> sections = ini.sections();
    for (const std::string& section : sections) {
        std::string name = section;
        if (equal_nocase(section, kPresetNames[kPotatoPreset])) {   // the player's own, from before the built-in one
            const auto taken = [&](const std::string& other) { return equal_nocase(other, name); };
            name = section + " (own)";
            for (int k = 2; std::any_of(sections.begin(), sections.end(), taken); ++k) {
                name = section + " (own " + std::to_string(k) + ")";
            }
        }
        if (!preset_name_valid(name)) {
            continue;
        }
        // the preset's keys over a file of defaults, read as THPSource2.ini is: a key it lacks is the default, a value out of range is corrected the same way
        IniFile file;
        write_settings(file, default_settings());
        for (const PresetKey& key : kPresetKeys) {
            if (const auto value = ini.get(section, key.key)) {
                file.set(key.section, key.key, *value);
            }
        }
        std::bitset<kPresetExtraCount> held;
        for (std::size_t k = 0; k < kPresetExtraCount; ++k) {
            if (const auto value = ini.get(section, kPresetExtras[k].key)) {
                file.set(kPresetExtras[k].section, kPresetExtras[k].key, *value);
                held.set(k);
            }
        }
        presets.push_back(CustomPreset{name, read_settings(file), held});
    }
    return presets;
}

IniFile write_presets(const std::vector<CustomPreset>& presets) {
    IniFile ini = IniFile::parse(
        "; THPSource2's own presets (the launcher's Presets list, under the built-in ones). One section a preset, holding the keys of\r\n"
        "; THPSource2.ini that a preset sets. A key a section lacks leaves that setting as it is when the preset is picked.\r\n");
    for (const CustomPreset& preset : presets) {
        if (!preset_name_valid(preset.name)) {
            continue;
        }
        IniFile file;
        write_settings(file, preset.values);
        for (const PresetKey& key : kPresetKeys) {
            ini.set(preset.name, key.key, file.get_string(key.section, key.key));
        }
        for (std::size_t k = 0; k < kPresetExtraCount; ++k) {
            if (preset.extras.test(k)) {
                ini.set(preset.name, kPresetExtras[k].key, file.get_string(kPresetExtras[k].section, kPresetExtras[k].key));
            }
        }
    }
    return ini;
}

Settings read_settings(const IniFile& ini) {
    const Settings d;
    Settings s;
    s.resolution_x = ini.get_int(kWindow, "ResolutionX", d.resolution_x);
    s.resolution_y = ini.get_int(kWindow, "ResolutionY", d.resolution_y);
    s.windowed = ini.get_bool(kWindow, "Windowed", d.windowed);
    s.borderless = ini.get_bool(kWindow, "Borderless", d.borderless);
    s.vsync = ini.get_int(kWindow, "VSync", d.vsync);
    // an older file may hold -1 (the driver's default, no longer offered): it usually meant on
    s.vsync = s.vsync != 0 ? 1 : 0;
    s.frame_rate = ini.get_int(kWindow, "FrameRate", d.frame_rate);
    if (!supported_frame_rate(s.frame_rate)) {
        s.frame_rate = 30;   // anything else is 30
    }
    // A file from before these options did anything holds their placeholder defaults, not choices: it gets the new defaults for the three that changed
    const bool chosen = ini.get_int(kLauncher, "SettingsVersion", 0) >= 2;
    s.aspect = ini.get_int(kWindow, "Aspect", d.aspect);
    s.aspect = s.aspect >= 0 && s.aspect < static_cast<int>(kAspectOptions.size()) ? s.aspect : d.aspect;   // 5, the old 4:3 stretched, is Auto
    s.hud_size = ini.get_int(kWindow, "HudSize", d.hud_size);
    s.hud_size = s.hud_size == 0 ? 0 : std::clamp(s.hud_size, kHudSizeMin, kHudSizeMax);
    s.hud_margin = std::clamp(ini.get_int(kWindow, "HudMargin", d.hud_margin), 0, kHudMarginMax);
    s.fov_fixed = ini.get_bool(kWindow, "FovFixed", d.fov_fixed);
    s.psx_colour = ini.get_bool(kGraphics, "PSXColor", d.psx_colour);
    s.msaa = ini.get_int(kGraphics, "MSAA", d.msaa);
    if (s.msaa != 0 && s.msaa != 2 && s.msaa != 4 && s.msaa != 8) {
        s.msaa = d.msaa;
    }
    s.smooth_cutouts = ini.get_bool(kGraphics, "SmoothCutouts", d.smooth_cutouts);
    s.supersample = ini.get_int(kGraphics, "Supersample", d.supersample);
    if (s.supersample > 200) {
        s.supersample = 200;   // 3x and 4x are gone (an old file, a saved preset): the most there is
    } else if (kSupersampleValues[static_cast<std::size_t>(supersample_option_index(s.supersample))] != s.supersample) {
        s.supersample = 100;   // not one of the options: off
    }
    s.scaling = std::clamp(ini.get_int(kGraphics, "Scaling", d.scaling), 0, static_cast<int>(kScalingOptions.size()) - 1);
    s.crt_curve = ini.get_bool(kGraphics, "CrtCurve", d.crt_curve);
    s.psx_dither = ini.get_bool(kGraphics, "PSXDither", d.psx_dither);
    s.haze = ini.get_bool(kGraphics, "Haze", d.haze);
    s.film_grain = ini.get_bool(kGraphics, "FilmGrain", d.film_grain);
    s.film_grain_strength = std::clamp(ini.get_int(kGraphics, "FilmGrainStrength", d.film_grain_strength), 1, 100);
    s.night_lights = ini.get_bool(kGraphics, "NightLights", d.night_lights);
    s.vignette_strength = std::clamp(ini.get_int(kGraphics, "VignetteStrength", d.vignette_strength), 1, 100);
    s.glow = ini.get_bool(kGraphics, "Glow", d.glow);
    s.glow_strength = std::clamp(ini.get_int(kGraphics, "GlowStrength", d.glow_strength), 1, 100);
    s.sun_shafts = ini.get_bool(kGraphics, "SunShafts", d.sun_shafts);
    s.sun_shafts_strength = std::clamp(ini.get_int(kGraphics, "SunShaftsStrength", d.sun_shafts_strength), 1, 100);
    s.ambient_effects = ini.get_bool(kGraphics, "AmbientEffects", d.ambient_effects);
    s.ambient_effects_amount = std::clamp(ini.get_int(kGraphics, "AmbientEffectsAmount", d.ambient_effects_amount), 1, 100);
    s.ground_mist = ini.get_bool(kGraphics, "GroundMist", d.ground_mist);
    s.ground_mist_strength = std::clamp(ini.get_int(kGraphics, "GroundMistStrength", d.ground_mist_strength), 1, 100);
    // the launcher's boxes drive pairs (Glow and sun rays; Mist and dust): a file with one of a pair on, as older launchers wrote it, has the pair on
    s.glow = s.sun_shafts = s.glow || s.sun_shafts;
    s.ground_mist = s.ambient_effects = s.ground_mist || s.ambient_effects;
    s.ambient_occlusion = std::clamp(ini.get_int(kGraphics, "AmbientOcclusion", chosen ? 0 : d.ambient_occlusion), 0, static_cast<int>(kAmbientOcclusionOptions.size()) - 1);
    s.use_psx_textures = chosen ? ini.get_bool(kGraphics, "UsePSXTextures", d.use_psx_textures) : d.use_psx_textures;
    s.fog_distance = ini.get_int(kGraphics, "FogDistance", d.fog_distance);
    // PARTYMOD's loadSettings falls back to 1 here, which its fog list shows as PSX (100); 150 is the value its defaults and partymod.ini use
    if (s.fog_distance <= 1) {
        s.fog_distance = 150;
    }
    // DetailDistance, a row of its own once, is not read: the fog sets object detail (detail_distance_for_fog)
    s.texture_filter = chosen ? ini.get_int(kGraphics, "TextureFilter", d.texture_filter) : d.texture_filter;
    if (s.texture_filter < 0 || s.texture_filter >= static_cast<int>(kTextureFilterOptions.size())) {
        s.texture_filter = 0;
    }
    // a file without the key (made before texture detail existed) gets the default too; a value that is not one of the options does
    s.anisotropy = ini.get_int(kGraphics, "Anisotropy", d.anisotropy);
    if (kAnisotropyValues[static_cast<std::size_t>(anisotropy_option_index(s.anisotropy))] != s.anisotropy) {
        s.anisotropy = d.anisotropy;
    }
    s.upscaled_textures = ini.get_bool(kGraphics, "UpscaledTextures", d.upscaled_textures);
    s.true_colour = ini.get_bool(kGraphics, "TrueColour", d.true_colour);   // a file without the key gets the default
    s.vector_fonts = ini.get_bool(kGraphics, "VectorFonts", d.vector_fonts);
    s.internal_resolution = chosen ? ini.get_int(kGraphics, "InternalResolution", d.internal_resolution) : d.internal_resolution;
    if (s.internal_resolution < 0 || s.internal_resolution >= static_cast<int>(kInternalResolutionOptions.size())) {
        s.internal_resolution = d.internal_resolution;
    }
    const int stick = ini.get_int(kGamepad, "MovementStick", static_cast<int>(d.movement_stick));
    s.movement_stick = stick == 1 ? MovementStick::Right : stick == -1 ? MovementStick::None : MovementStick::Left;
    s.directinput_pads = ini.get_bool(kGamepad, "DirectInput", d.directinput_pads);
    s.camera_stick = ini.get_bool(kGamepad, "CameraStick", d.camera_stick);
    s.camera_mode = std::clamp(ini.get_int(kGamepad, "CameraMode", d.camera_mode), 0, 1);
    s.camera_sensitivity = std::clamp(ini.get_int(kGamepad, "CameraSensitivity", d.camera_sensitivity), 1, 9);
    s.camera_invert_x = ini.get_bool(kGamepad, "CameraInvertX", d.camera_invert_x);
    s.camera_invert_y = ini.get_bool(kGamepad, "CameraInvertY", d.camera_invert_y);
    s.autokick = autokick_from_ini(ini.get_int(kGame, "Autokick", d.autokick == 2 ? 3 : d.autokick));
    s.vibration = std::clamp(ini.get_int(kGame, "Vibration", d.vibration), 0, 2);
    s.unlock_cheats = ini.get_bool(kGame, "UnlockCheats", d.unlock_cheats);
    s.unlock_movies = ini.get_bool(kGame, "UnlockMovies", d.unlock_movies);
    s.camera_views = std::clamp(ini.get_int(kGame, "CameraViews", d.camera_views), 0, 1);
    // (RememberCamera, a box until 2026-12-25, and DefaultCamera before it are not read: the last camera is always remembered)
    s.last_camera = std::clamp(ini.get_int(kGame, "LastCamera", 0), 0, 5);
    s.trick_tips = ini.get_bool(kGame, "TrickTips", d.trick_tips);
    s.new_gap_message = ini.get_bool(kGame, "NewGapMessage", d.new_gap_message);
    s.trophy_popups = ini.get_bool(kGame, "TrophyPopups", d.trophy_popups);
    s.trophy_sound = ini.get_bool(kGame, "TrophySound", d.trophy_sound);
    s.music_level = std::clamp(ini.get_int(kSound, "MusicLevel", d.music_level), 0, 10);
    s.sfx_level = std::clamp(ini.get_int(kSound, "SfxLevel", d.sfx_level), 0, 10);
    s.custom_music = ini.get_bool(kSound, "CustomMusic", d.custom_music);
    s.music_shuffle = ini.get_bool(kSound, "MusicShuffle", d.music_shuffle);
    s.music_include_default = ini.get_bool(kSound, "MusicIncludeDefault", d.music_include_default);
    s.music_now_playing = ini.get_bool(kSound, "MusicNowPlaying", d.music_now_playing);
    s.music_folders_off = ini.get(kSound, "MusicFoldersOff").value_or(d.music_folders_off);
    s.music_dirs = ini.get(kSound, "MusicDirs").value_or(d.music_dirs);
    s.disc_music_shuffle = ini.get_bool(kSound, "DiscMusicShuffle", d.disc_music_shuffle);
    s.disc_music_original = ini.get_bool(kSound, "DiscMusicOriginal", d.disc_music_original);
    s.music_by_level = ini.get_bool(kSound, "MusicByLevel", d.music_by_level);
    // quick_start is not stored: only the Quick Start page's buttons set it, for one launch
    s.quick_mode = std::clamp(ini.get_int(kGame, "QuickMode", d.quick_mode), 0, 3);
    s.quick_level = std::clamp(ini.get_int(kGame, "QuickLevel", d.quick_level), 0, static_cast<int>(kLevelNames.size()) - 1);
    s.quick_skater = std::clamp(ini.get_int(kGame, "QuickSkater", d.quick_skater), 0, static_cast<int>(kSkaterNames.size()) - 1);   // an old -1 (the game's choice) becomes Tony
    if (!quick_skater_offered(s.quick_skater)) {
        s.quick_skater = 0;
    }
    s.quick_look = std::clamp(ini.get_int(kGame, "QuickLook", d.quick_look), 0, skater_style_count(s.quick_skater) - 1);
    s.shuffle_level = ini.get_bool(kGame, "ShuffleLevel", d.shuffle_level);
    s.shuffle_skater = ini.get_bool(kGame, "ShuffleSkater", d.shuffle_skater);
    s.shuffle_time_of_day = ini.get_bool(kAtmosphere, "ShuffleTimeOfDay", d.shuffle_time_of_day);
    s.shuffle_weather = ini.get_bool(kAtmosphere, "ShuffleWeather", d.shuffle_weather);
    s.time_of_day = std::clamp(ini.get_int(kAtmosphere, "TimeOfDay", d.time_of_day), 0, static_cast<int>(kTimeOfDayNames.size()) - 1);
    s.weather = std::clamp(ini.get_int(kAtmosphere, "Weather", d.weather), 0, static_cast<int>(kWeatherNames.size()) - 1);
    s.quick_trick_set = ini.get_string(kGame, "QuickTrickSet", d.quick_trick_set);
    s.quick_trick_game = ini.get_int(kGame, "QuickTrickGame", d.quick_trick_game);
    s.quick_trick_game = s.quick_trick_game >= 0 && s.quick_trick_game <= 4 ? s.quick_trick_game : d.quick_trick_game;
    {
        namespace moves = opentony::runtime::moves;
        s.moves = moves::kChoiceKeys[static_cast<std::size_t>(moves::parse_choice(ini.get_string(kGame, "Moves", d.moves)))];
    }
    s.arcade_time_of_day = std::clamp(ini.get_int("Arcade", "TimeOfDay", d.arcade_time_of_day), 0, static_cast<int>(kArcadeTimeNames.size()) - 1);
    s.arcade_weather = std::clamp(ini.get_int("Arcade", "Weather", d.arcade_weather), 0, static_cast<int>(kWeatherNames.size()) - 1);
    s.arcade_shuffle_time_of_day = ini.get_bool("Arcade", "ShuffleTimeOfDay", d.arcade_shuffle_time_of_day);
    s.arcade_shuffle_weather = ini.get_bool("Arcade", "ShuffleWeather", d.arcade_shuffle_weather);
    s.arcade_decks = per_skater_values(ini.get_string("Arcade", "Decks"), 0, skater_deck_count);
    s.arcade_deck_refs = deck_refs_from(ini.get_string("Arcade", "ImportedDecks"));
    s.arcade_style_refs = style_refs_from(ini.get_string("Arcade", "ImportedStyles"));
    s.arcade_shuffle_deck = ini.get_bool("Arcade", "ShuffleDeck", false);
    s.arcade_shuffle_style = ini.get_bool("Arcade", "ShuffleStyle", false);
    s.film_volume = std::clamp(ini.get_int(kLauncher, "FilmVolume", 80), 0, 100);
    s.film_autoplay = ini.get_bool(kLauncher, "MoviesAutoplay", false);
    s.song_volume = std::clamp(ini.get_int(kLauncher, "SongVolume", 80), 0, 100);
    s.song_shuffle = ini.get_bool(kLauncher, "SongShuffle", false);
    s.song_repeat = std::clamp(ini.get_int(kLauncher, "SongRepeat", 0), 0, 2);
    s.deck_filter_game = std::clamp(ini.get_int("Arcade", "DeckGame", 0), 0, 4);
    s.deck_filter_skater = ini.get_string("Arcade", "DeckSkater", "");
    s.arcade_trucks = per_skater_values(ini.get_string("Arcade", "Trucks"), 1, truck_limit);
    s.arcade_ride = ini.get_string("Arcade", "Ride", d.arcade_ride);
    s.arcade_kart_paint = ini.get_string("Arcade", "KartPaint", d.arcade_kart_paint);
    s.arcade_stats = arcade_stats_values(ini.get_string("Arcade", "Stats"));
    s.arcade_vanilla_stats = per_skater_values(ini.get_string("Arcade", "VanillaStats"), 0, switch_limit);
    s.arcade_deck_premium = per_skater_values(ini.get_string("Arcade", "DeckPremium"), 1, switch_limit);
    read_new_skaters(s, ini);
    // the Split Screen page ([SplitScreen]) and the two players' devices
    s.split_mode = std::clamp(ini.get_int(kSplitScreen, "Mode", d.split_mode), 0, static_cast<int>(kSplitModeCount) - 1);
    s.split_level = split_level_id(ini.get_int(kSplitScreen, "Level", d.split_level));
    s.split_shuffle_level = ini.get_bool(kSplitScreen, "ShuffleLevel", d.split_shuffle_level);
    s.split_time_of_day = std::clamp(ini.get_int(kSplitScreen, "TimeOfDay", d.split_time_of_day), 0, static_cast<int>(kTimeOfDayNames.size()) - 1);
    s.split_weather = std::clamp(ini.get_int(kSplitScreen, "Weather", d.split_weather), 0, static_cast<int>(kWeatherNames.size()) - 1);
    s.split_shuffle_time_of_day = ini.get_bool(kSplitScreen, "ShuffleTimeOfDay", d.split_shuffle_time_of_day);
    s.split_shuffle_weather = ini.get_bool(kSplitScreen, "ShuffleWeather", d.split_shuffle_weather);
    s.split_time = std::clamp(ini.get_int(kSplitScreen, "Time", d.split_time), 0, static_cast<int>(kSplitTimeNames.size()) - 1);
    s.split_word = normalize_horse_word(ini.get_string(kSplitScreen, "Word", d.split_word));
    s.split_show_gaps = ini.get_bool(kSplitScreen, "ShowGaps", d.split_show_gaps);
    for (std::size_t p = 0; p < 2; ++p) {
        const std::string prefix = p == 0 ? "P1" : "P2";
        SplitPlayer& player = s.split_players[p];
        player.skater = std::clamp(ini.get_int(kSplitScreen, (prefix + "Skater").c_str(), d.split_players[p].skater), 0, static_cast<int>(kSkaterNames.size()) - 1);
        if (skater_is_custom(player.skater)) {
            player.skater = d.split_players[p].skater;
        }
        player.look = std::clamp(ini.get_int(kSplitScreen, (prefix + "Look").c_str(), d.split_players[p].look), 0, skater_style_count(player.skater) - 1);
        player.trick_set = ini.get_string(kSplitScreen, (prefix + "TrickSet").c_str(), d.split_players[p].trick_set);
        player.match_tricks = ini.get_bool(kSplitScreen, (prefix + "MatchTricks").c_str(), d.split_players[p].match_tricks);
        player.new_skater = new_skater_key(ini.get_string(kSplitScreen, (prefix + "NewSkater").c_str(), ""));
        const int named = opentony::runtime::new_skaters::number(player.new_skater);   // (his style is kept while his disc is gone)
        player.style = style_ref_for(named >= 0 ? named : player.skater, ini.get_string(kSplitScreen, (prefix + "ImportedStyle").c_str(), ""));
        player.deck = opentony::runtime::decks::format(opentony::runtime::decks::parse(ini.get_string(kSplitScreen, (prefix + "Deck").c_str(), "")));
        player.shuffle_deck = ini.get_bool(kSplitScreen, (prefix + "ShuffleDeck").c_str(), false);
        player.shuffle_style = ini.get_bool(kSplitScreen, (prefix + "ShuffleStyle").c_str(), false);
        player.handicap = std::clamp(ini.get_int(kSplitScreen, (prefix + "Handicap").c_str(), d.split_players[p].handicap), kHandicapMin, 0);
    }
    s.player_one_device = std::clamp(ini.get_int(kGamepad, "Player1Device", d.player_one_device), 0, static_cast<int>(kPlayerOneDevices.size()) - 1);
    s.player_two_device = std::clamp(ini.get_int(kPlayer2, "Device", d.player_two_device), 0, static_cast<int>(kPlayerTwoDevices.size()) - 1);
    s.player_two_keys = key_set_from_text(ini.get_string(kPlayer2, "Keys", ""), d.player_two_keys);
    s.show_fps = ini.get_bool(kGame, "ShowFPS", d.show_fps);
    s.hide_hud = ini.get_bool(kGame, "HideHUD", d.hide_hud);
    s.hud_score = ini.get_bool(kGame, "HudScore", d.hud_score);
    s.hud_clock = ini.get_bool(kGame, "HudClock", d.hud_clock);
    s.hud_switch_icon = ini.get_bool(kGame, "HudSwitchIcon", d.hud_switch_icon);
    s.hud_trick_string = ini.get_bool(kGame, "HudTrickString", d.hud_trick_string);
    s.hud_manual_meter = ini.get_bool(kGame, "HudManualMeter", d.hud_manual_meter);
    s.grind_meter = ini.get_bool(kGame, "GrindMeter", d.grind_meter);
    s.initials = normalize_initials(ini.get_string(kGame, "Initials", d.initials));
    for (std::size_t k = 0; k < kHotkeyCount; ++k) {
        const std::string name = kHotkeys[k].ini_name;
        const HotkeyBinding fallback = d.hotkeys[k];
        HotkeyBinding& binding = s.hotkeys[k];
        binding.key = static_cast<std::uint8_t>(std::clamp(ini.get_int(kHotkeysSection, (name + "Key").c_str(), fallback.key), 0, 255));
        binding.mods = static_cast<std::uint32_t>(std::clamp(ini.get_int(kHotkeysSection, (name + "Mods").c_str(), static_cast<int>(fallback.mods)), 0, 7));
        binding.pad = static_cast<std::uint32_t>(std::clamp(ini.get_int(kHotkeysSection, (name + "Pad").c_str(), static_cast<int>(fallback.pad)), 0, (1 << kHotkeyPadBits) - 1));
        binding.hold_ms = std::clamp(ini.get_int(kHotkeysSection, (name + "Hold").c_str(), fallback.hold_ms), 0, 10000);
        if (binding.key == 0) {
            binding.mods = 0;
        }
    }
    s.game_dir = ini.get_string(kLauncher, "GameDir", d.game_dir);
    s.play_movies = ini.get_bool(kLauncher, "PlayMovies", d.play_movies);
    s.debug_mode = ini.get_bool(kLauncher, "DebugMode", d.debug_mode);
    s.check_updates = ini.get_bool(kLauncher, "CheckForUpdates", d.check_updates);
    s.skipped_update = ini.get_string(kLauncher, "SkippedUpdate", d.skipped_update);
    s.last_version = ini.get_string(kLauncher, "LastVersion", d.last_version);
    s.trophies_seen = std::max(ini.get_int(kLauncher, "TrophiesSeen", d.trophies_seen), 0);
    s.show_reminders = ini.get_bool(kLauncher, "ShowReminders", d.show_reminders);
    s.discs_reminder_off = ini.get_string(kLauncher, "DiscsReminderOff", d.discs_reminder_off);
    s.upscale_reminder_off = ini.get_string(kLauncher, "UpscaleReminderOff", d.upscale_reminder_off);
    s.console_mode = ini.get_bool(kLauncher, "ConsoleMode", d.console_mode);
    s.start_in_console = ini.get_bool(kLauncher, "StartInConsole", d.start_in_console);
    s.stats_imperial = ini.get_string(kLauncher, "StatsUnits", d.stats_imperial ? "imperial" : "metric") == "imperial";
    const std::string theme = ini.get_string(kLauncher, "Theme", "system");
    s.theme = theme == "light" ? Theme::Light : theme == "dark" ? Theme::Dark : Theme::System;
    // SettingsVersion 3 (v1.2.0): Enhanced night lighting joined the Enhanced preset. A version 2 file wrote NightLights=0 while it was hidden, not chosen: one
    // still on Enhanced gets it on, once (the next save writes 3). Arcade's time of day is left alone: its old default (Sunset) cannot be told from a pick
    if (ini.get_int(kLauncher, "SettingsVersion", 0) == 2 && (preset_of(s, false) == 0 || preset_of(s, true) == 0)) {
        s.night_lights = true;
    }
    s.menu_back = ini.get_int(kGamepad, "MenuBack", d.menu_back) == 1 ? 1 : 0;
    s.classic_button_icons = ini.get_bool(kGamepad, "ClassicButtonIcons", d.classic_button_icons);
    if (ini.get(kGamepad, "ButtonIcons")) {
        s.button_icons = std::clamp(ini.get_int(kGamepad, "ButtonIcons", d.button_icons), 0, static_cast<int>(kButtonIconKeys.size()) - 1);
    } else {   // from before the option: as the built-in preset the rest is on has it, so the file stays on it
        for (int preset = 0; preset < kPresetCount; ++preset) {
            for (const bool upscaled : {false, true}) {
                Settings on = s;
                apply_preset(on, preset, upscaled);
                Settings with = s;
                with.button_icons = on.button_icons;
                if (same_preset_options(on, with)) {
                    s.button_icons = on.button_icons;
                }
            }
        }
    }
    // SettingsVersion 4: the vector fonts joined the Enhanced preset. An older file on Enhanced gets them on, once; any other keeps its value, and one without the key has them off
    if (ini.get_int(kLauncher, "SettingsVersion", 0) < 4) {
        if (preset_of(s, false) == 0 || preset_of(s, true) == 0) {
            s.vector_fonts = true;
        } else if (!ini.get(kGraphics, "VectorFonts")) {
            s.vector_fonts = false;
        }
    }
    return s;
}

bool reminder_hidden(const std::string& off, const std::string& today) {
    const auto said = opentony::stats::day_number(off), now = opentony::stats::day_number(today);
    return said && now && *now - *said < kReminderDays && *said - *now < kReminderDays;
}

void take_old_reminders(const IniFile& ini, Settings& settings, const std::string& today) {
    if (!ini.get(kLauncher, "DiscsReminderOff") && ini.get_bool(kLauncher, "DiscsPromptDismissed", false)) {
        settings.discs_reminder_off = today;
    }
    if (!ini.get(kLauncher, "UpscaleReminderOff") && ini.get_bool(kLauncher, "UpscalePromptDismissed", false)) {
        settings.upscale_reminder_off = today;
    }
}

std::string normalize_initials(std::string_view text) {
    if (text.size() == 5 && text.front() == '"' && text.back() == '"') {
        text = text.substr(1, 3);
    }
    if (text.size() != 3) {
        return {};
    }
    std::string out;
    for (const char c : text) {
        const char up = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        if (!((up >= 'A' && up <= 'Z') || up == ' ')) {
            return {};
        }
        out += up;
    }
    return out;
}

void clamp_resolution(Settings& s) {
    if (s.resolution_x != 0 && s.resolution_y != 0) {
        if (s.resolution_x < 640) {
            s.resolution_x = 640;
        }
        if (s.resolution_y < 480) {
            s.resolution_y = 480;
        }
    } else {
        s.resolution_x = 0;
        s.resolution_y = 0;
    }
}

void write_settings(IniFile& ini, const Settings& settings) {
    Settings s = settings;
    clamp_resolution(s);
    ini.set_int(kWindow, "ResolutionX", s.resolution_x);
    ini.set_int(kWindow, "ResolutionY", s.resolution_y);
    ini.set_bool(kWindow, "Windowed", s.windowed);
    ini.set_bool(kWindow, "Borderless", s.borderless);
    ini.set_int(kWindow, "VSync", s.vsync);
    ini.set_int(kWindow, "FrameRate", s.frame_rate);
    ini.set_int(kWindow, "Aspect", s.aspect);
    ini.set_int(kWindow, "HudSize", s.hud_size);
    ini.set_int(kWindow, "HudMargin", s.hud_margin);
    ini.set_bool(kWindow, "FovFixed", s.fov_fixed);
    ini.set_bool(kGraphics, "PSXColor", s.psx_colour);
    ini.set_int(kGraphics, "MSAA", s.msaa);
    ini.set_bool(kGraphics, "SmoothCutouts", s.smooth_cutouts);
    ini.set_int(kGraphics, "Supersample", s.supersample);
    ini.set_int(kGraphics, "Scaling", s.scaling);
    ini.set_bool(kGraphics, "CrtCurve", s.crt_curve);
    ini.set_bool(kGraphics, "UsePSXTextures", s.use_psx_textures);
    ini.set_int(kGraphics, "FogDistance", s.fog_distance);
    ini.set_int(kGraphics, "TextureFilter", s.texture_filter);
    ini.set_int(kGraphics, "Anisotropy", s.anisotropy);
    ini.set_bool(kGraphics, "UpscaledTextures", s.upscaled_textures);
    ini.set_bool(kGraphics, "TrueColour", s.true_colour);
    ini.set_bool(kGraphics, "VectorFonts", s.vector_fonts);
    ini.set_bool(kGraphics, "PSXDither", s.psx_dither);
    ini.set_bool(kGraphics, "Haze", s.haze);
    ini.set_bool(kGraphics, "FilmGrain", s.film_grain);
    ini.set_int(kGraphics, "FilmGrainStrength", s.film_grain_strength);
    ini.set_bool(kGraphics, "NightLights", s.night_lights);
    ini.set_int(kGraphics, "VignetteStrength", s.vignette_strength);
    ini.set_bool(kGraphics, "Glow", s.glow);
    ini.set_int(kGraphics, "GlowStrength", s.glow_strength);
    ini.set_bool(kGraphics, "SunShafts", s.sun_shafts);
    ini.set_int(kGraphics, "SunShaftsStrength", s.sun_shafts_strength);
    ini.set_bool(kGraphics, "AmbientEffects", s.ambient_effects);
    ini.set_int(kGraphics, "AmbientEffectsAmount", s.ambient_effects_amount);
    ini.set_bool(kGraphics, "GroundMist", s.ground_mist);
    ini.set_int(kGraphics, "GroundMistStrength", s.ground_mist_strength);
    ini.set_int(kGraphics, "AmbientOcclusion", s.ambient_occlusion);
    ini.set_int(kGraphics, "InternalResolution", s.internal_resolution);
    ini.set_int(kGamepad, "ButtonIcons", s.button_icons);
    ini.set_bool(kGamepad, "ClassicButtonIcons", s.classic_button_icons);
    ini.set_int(kGamepad, "MenuBack", s.menu_back);
    ini.set_int(kGamepad, "MovementStick", static_cast<int>(s.movement_stick));
    ini.set_bool(kGamepad, "DirectInput", s.directinput_pads);
    ini.set_bool(kGamepad, "CameraStick", s.camera_stick);
    ini.set_int(kGamepad, "CameraMode", s.camera_mode);
    ini.set_int(kGamepad, "CameraSensitivity", s.camera_sensitivity);
    ini.set_bool(kGamepad, "CameraInvertX", s.camera_invert_x);
    ini.set_bool(kGamepad, "CameraInvertY", s.camera_invert_y);
    ini.set_int(kGame, "Autokick", s.autokick == 2 ? 3 : s.autokick);   // the file keeps its old numbers (autokick_from_ini)
    ini.set_int(kGame, "Vibration", s.vibration);
    ini.set_bool(kGame, "UnlockCheats", s.unlock_cheats);
    ini.set_bool(kGame, "UnlockMovies", s.unlock_movies);
    ini.set_int(kGame, "CameraViews", s.camera_views);
    ini.set_int(kGame, "LastCamera", s.last_camera);
    ini.set_bool(kGame, "TrickTips", s.trick_tips);
    ini.set_bool(kGame, "NewGapMessage", s.new_gap_message);
    ini.set_bool(kGame, "TrophyPopups", s.trophy_popups);
    ini.set_bool(kGame, "TrophySound", s.trophy_sound);
    ini.set_int(kSound, "MusicLevel", s.music_level);
    ini.set_int(kSound, "SfxLevel", s.sfx_level);
    ini.set_bool(kSound, "CustomMusic", s.custom_music);
    ini.set_bool(kSound, "MusicShuffle", s.music_shuffle);
    ini.set_bool(kSound, "MusicIncludeDefault", s.music_include_default);
    ini.set_bool(kSound, "MusicNowPlaying", s.music_now_playing);
    ini.set(kSound, "MusicFoldersOff", s.music_folders_off);
    ini.set(kSound, "MusicDirs", s.music_dirs);
    ini.set_bool(kSound, "DiscMusicShuffle", s.disc_music_shuffle);
    ini.set_bool(kSound, "DiscMusicOriginal", s.disc_music_original);
    ini.set_bool(kSound, "MusicByLevel", s.music_by_level);
    ini.set_int(kGame, "QuickMode", s.quick_mode);
    ini.set_int(kGame, "QuickLevel", s.quick_level);
    ini.set_int(kGame, "QuickSkater", s.quick_skater);
    ini.set_int(kGame, "QuickLook", s.quick_look);
    ini.set(kGame, "NewSkater", s.new_skater);
    ini.set_bool(kGame, "ShuffleLevel", s.shuffle_level);
    ini.set_bool(kGame, "ShuffleSkater", s.shuffle_skater);
    ini.set_bool(kAtmosphere, "ShuffleTimeOfDay", s.shuffle_time_of_day);
    ini.set_bool(kAtmosphere, "ShuffleWeather", s.shuffle_weather);
    ini.set_int(kAtmosphere, "TimeOfDay", s.time_of_day);
    ini.set_int(kAtmosphere, "Weather", s.weather);
    ini.set(kGame, "QuickTrickSet", s.quick_trick_set);
    ini.set(kGame, "QuickTrickGame", std::to_string(s.quick_trick_game));
    ini.set(kGame, "Moves", s.moves);
    ini.set_int("Arcade", "TimeOfDay", s.arcade_time_of_day);
    ini.set_int("Arcade", "Weather", s.arcade_weather);
    ini.set_bool("Arcade", "ShuffleTimeOfDay", s.arcade_shuffle_time_of_day);
    ini.set_bool("Arcade", "ShuffleWeather", s.arcade_shuffle_weather);
    ini.set("Arcade", "Decks", per_skater_text(s.arcade_decks));
    ini.set("Arcade", "ImportedDecks", deck_refs_text(s.arcade_deck_refs));
    ini.set("Arcade", "ImportedStyles", style_refs_text(s.arcade_style_refs));
    ini.set_bool("Arcade", "ShuffleDeck", s.arcade_shuffle_deck);
    ini.set_bool("Arcade", "ShuffleStyle", s.arcade_shuffle_style);
    ini.set_int(kLauncher, "FilmVolume", s.film_volume);
    ini.set_bool(kLauncher, "MoviesAutoplay", s.film_autoplay);
    ini.set_int(kLauncher, "SongVolume", s.song_volume);
    ini.set_bool(kLauncher, "SongShuffle", s.song_shuffle);
    ini.set_int(kLauncher, "SongRepeat", s.song_repeat);
    ini.set_int("Arcade", "DeckGame", s.deck_filter_game);
    ini.set("Arcade", "DeckSkater", s.deck_filter_skater);
    ini.set("Arcade", "Trucks", per_skater_text(s.arcade_trucks));
    ini.set("Arcade", "Ride", s.arcade_ride);
    ini.set("Arcade", "KartPaint", s.arcade_kart_paint);
    ini.set("Arcade", "Stats", arcade_stats_text(s.arcade_stats));
    ini.set("Arcade", "VanillaStats", per_skater_text(s.arcade_vanilla_stats));
    ini.set("Arcade", "DeckPremium", per_skater_text(s.arcade_deck_premium));
    write_new_skaters(ini, s.arcade_decks, s.arcade_deck_refs, s.arcade_style_refs, s.arcade_trucks);
    ini.set_int(kSplitScreen, "Mode", s.split_mode);
    ini.set_int(kSplitScreen, "Level", s.split_level);
    ini.set_bool(kSplitScreen, "ShuffleLevel", s.split_shuffle_level);
    ini.set_int(kSplitScreen, "TimeOfDay", s.split_time_of_day);
    ini.set_int(kSplitScreen, "Weather", s.split_weather);
    ini.set_bool(kSplitScreen, "ShuffleTimeOfDay", s.split_shuffle_time_of_day);
    ini.set_bool(kSplitScreen, "ShuffleWeather", s.split_shuffle_weather);
    ini.set_int(kSplitScreen, "Time", s.split_time);
    ini.set(kSplitScreen, "Word", normalize_horse_word(s.split_word));
    ini.set_bool(kSplitScreen, "ShowGaps", s.split_show_gaps);
    for (std::size_t p = 0; p < 2; ++p) {
        const std::string prefix = p == 0 ? "P1" : "P2";
        ini.set_int(kSplitScreen, (prefix + "Skater").c_str(), s.split_players[p].skater);
        ini.set_int(kSplitScreen, (prefix + "Look").c_str(), s.split_players[p].look);
        ini.set(kSplitScreen, (prefix + "NewSkater").c_str(), s.split_players[p].new_skater);
        ini.set(kSplitScreen, (prefix + "TrickSet").c_str(), s.split_players[p].trick_set);
        ini.set_bool(kSplitScreen, (prefix + "MatchTricks").c_str(), s.split_players[p].match_tricks);
        ini.set(kSplitScreen, (prefix + "ImportedStyle").c_str(), s.split_players[p].style);
        ini.set(kSplitScreen, (prefix + "Deck").c_str(), s.split_players[p].deck);
        ini.set_bool(kSplitScreen, (prefix + "ShuffleDeck").c_str(), s.split_players[p].shuffle_deck);
        ini.set_bool(kSplitScreen, (prefix + "ShuffleStyle").c_str(), s.split_players[p].shuffle_style);
        ini.set_int(kSplitScreen, (prefix + "Handicap").c_str(), s.split_players[p].handicap);
    }
    ini.set_int(kGamepad, "Player1Device", s.player_one_device);
    ini.set_int(kPlayer2, "Device", s.player_two_device);
    ini.set(kPlayer2, "Keys", key_set_text(s.player_two_keys));
    ini.set_bool(kGame, "ShowFPS", s.show_fps);
    ini.set_bool(kGame, "HideHUD", s.hide_hud);
    ini.set_bool(kGame, "HudScore", s.hud_score);
    ini.set_bool(kGame, "HudClock", s.hud_clock);
    ini.set_bool(kGame, "HudSwitchIcon", s.hud_switch_icon);
    ini.set_bool(kGame, "HudTrickString", s.hud_trick_string);
    ini.set_bool(kGame, "HudManualMeter", s.hud_manual_meter);
    ini.set_bool(kGame, "GrindMeter", s.grind_meter);
    const std::string initials = normalize_initials(s.initials);
    ini.set(kGame, "Initials", initials.empty() ? "" : "\"" + initials + "\"");   // quoted: the file's reader trims a trailing space
    for (std::size_t k = 0; k < kHotkeyCount; ++k) {
        const std::string name = kHotkeys[k].ini_name;
        ini.set_int(kHotkeysSection, (name + "Key").c_str(), s.hotkeys[k].key);
        ini.set_int(kHotkeysSection, (name + "Mods").c_str(), static_cast<int>(s.hotkeys[k].mods));
        ini.set_int(kHotkeysSection, (name + "Pad").c_str(), static_cast<int>(s.hotkeys[k].pad));
        ini.set_int(kHotkeysSection, (name + "Hold").c_str(), s.hotkeys[k].hold_ms);
    }
    ini.set_int(kLauncher, "SettingsVersion", 4);   // 3 from v1.2.0 (read_settings: the night lights of a version 2 file on Enhanced), 4: the vector fonts of an older one
    ini.set(kLauncher, "GameDir", s.game_dir);
    ini.set_bool(kLauncher, "PlayMovies", s.play_movies);
    ini.set_bool(kLauncher, "DebugMode", s.debug_mode);
    ini.set_bool(kLauncher, "CheckForUpdates", s.check_updates);
    ini.set(kLauncher, "SkippedUpdate", s.skipped_update);
    ini.set(kLauncher, "LastVersion", s.last_version);
    ini.set_int(kLauncher, "TrophiesSeen", s.trophies_seen);
    ini.set_bool(kLauncher, "ShowReminders", s.show_reminders);
    ini.set(kLauncher, "DiscsReminderOff", s.discs_reminder_off);
    ini.set(kLauncher, "UpscaleReminderOff", s.upscale_reminder_off);
    ini.set(kLauncher, "StatsUnits", s.stats_imperial ? "imperial" : "metric");
    ini.set_bool(kLauncher, "ConsoleMode", s.console_mode);
    ini.set_bool(kLauncher, "StartInConsole", s.start_in_console);
    ini.set(kLauncher, "Theme", s.theme == Theme::Light ? "light" : s.theme == Theme::System ? "system" : "dark");
}

int auto_hud_size(int picture_height) {
    if (picture_height <= 1080) {
        return 100;
    }
    const int percent = static_cast<int>(std::lround(100.0 * std::sqrt(1080.0 / picture_height) / 5.0)) * 5;
    return std::clamp(percent, 70, 100);
}

int parse_camera_file(std::string_view text) {
    const std::string line = trim(text.substr(0, text.find_first_of("\r\n")));
    return line.size() == 1 && line[0] >= '0' && line[0] <= '4' ? line[0] - '0' : 0;
}

int start_camera(const Settings& s) {
    if (s.split_start) {
        return 0;
    }
    const int camera = std::clamp(s.last_camera, 0, 5);
    return s.camera_views == 1 || camera <= 1 ? camera : 0;   // Classic has the game's two only: any other is Default close
}

std::vector<std::pair<std::string, std::string>> launch_environment(const Settings& settings, const std::string& screenshots_dir, int display_height,
                                                                  const std::string& music_dir, const std::string& scores_file, const std::string& texture_pack_dir,
                                                                  const std::string& true_colour_dir, const std::string& lit_textures_file, const std::string& stats_file,
                                                                  const std::string& vector_fonts_dir, bool disc_music, const std::string& trophies_file, bool game_songs) {
    Settings s = settings;
    clamp_resolution(s);
    std::vector<std::pair<std::string, std::string>> env;
    // read by the game today (src/hooks/kits/standalone_video.cpp, standalone_platform.cpp)
    const WindowMode mode = s.window_mode();
    env.emplace_back("OT_WINDOW_MODE", mode == WindowMode::Fullscreen ? "fullscreen" : mode == WindowMode::Borderless ? "borderless" : "windowed");
    env.emplace_back("OT_WINDOW_SIZE", s.resolution_x != 0 ? std::to_string(s.resolution_x) + "x" + std::to_string(s.resolution_y) : "");
    env.emplace_back("OT_VSYNC", s.vsync != 0 ? "1" : "0");
    env.emplace_back("OT_FRAME_RATE", s.frame_rate != 30 && supported_frame_rate(s.frame_rate) ? std::to_string(s.frame_rate) : "");
    env.emplace_back("OT_WINDOW_TITLE", "THPSource2");
    const bool icons = (s.arcade_start && !s.split_start) || s.classic_button_icons;   // Arcade Mode, unless the file asks for them everywhere
    env.emplace_back("OT_BUTTON_ICONS", kButtonIconKeys[static_cast<std::size_t>(std::clamp(icons ? s.button_icons : 0, 0, static_cast<int>(kButtonIconKeys.size()) - 1))]);
    env.emplace_back("OT_MENU_BACK", s.menu_back == 1 ? "north" : "east");
    env.emplace_back("OT_PAD_STICK", s.movement_stick == MovementStick::Right ? "right" : s.movement_stick == MovementStick::None ? "none" : "left");
    // the free look (standalone_freelook.cpp): the stick that does not move the skater; empty variables are unset
    env.emplace_back("OT_FREELOOK", !s.camera_stick ? "" : s.camera_mode == 1 ? "stay" : "spring");
    env.emplace_back("OT_FREELOOK_STICK", s.movement_stick == MovementStick::Right ? "left" : "right");
    env.emplace_back("OT_FREELOOK_SENS", s.camera_stick ? std::to_string(std::clamp(s.camera_sensitivity, 1, 9)) : "");
    env.emplace_back("OT_FREELOOK_INVERT", !s.camera_stick ? "" : std::string(s.camera_invert_x ? "x" : "") + (s.camera_invert_y ? "y" : ""));
    env.emplace_back("SDL_JOYSTICK_DIRECTINPUT", s.directinput_pads ? "" : "0");   // SDL's own hint, read by the game's SDL input (settings.hpp directinput_pads)
    // the renderer (standalone_video.cpp, sdl_video_gl.cpp, draw_kit.cpp) and the game's own switches (standalone_options.cpp)
    static const char* const kAspects[] = {"window", "4:3", "16:9", "16:10", "21:9"};
    env.emplace_back("OT_ASPECT", kAspects[std::clamp(s.aspect, 0, 4)]);
    env.emplace_back("OT_HUD_ANCHOR", "1");   // a wide picture's HUD always goes to its edges (no 4:3 middle; the old [Window] HudAnchor is not read)
    env.emplace_back("OT_HUD_SCALE", std::to_string(s.hud_size == 0 ? auto_hud_size(s.resolution_y > 0 ? s.resolution_y : display_height) : std::clamp(s.hud_size, kHudSizeMin, kHudSizeMax)));
    env.emplace_back("OT_HUD_MARGIN", std::to_string(std::clamp(s.hud_margin, 0, kHudMarginMax)));
    env.emplace_back("OT_FOV", s.fov_fixed ? "fixed" : "adjust");
    env.emplace_back("OT_PSX_TEXTURES", s.use_psx_textures ? "1" : "0");
    env.emplace_back("OT_PSX_COLOR", s.psx_colour ? "1" : "0");
    env.emplace_back("OT_FOG_DISTANCE", s.fog_distance >= kFogOffDistance ? "off" : std::to_string(s.fog_distance));
    const int detail_distance = detail_distance_for_fog(s.fog_distance);
    env.emplace_back("OT_DETAIL_DISTANCE", detail_distance >= kDetailMaxDistance ? "max" : std::to_string(detail_distance));
    env.emplace_back("OT_TEXTURE_FILTER", s.texture_filter == 1 ? "smooth" : "sharp");
    // texture detail applies to smooth textures only: sharp ones are nearest, which no mip map or anisotropic filter changes
    env.emplace_back("OT_ANISOTROPY", s.texture_filter != 1 || s.anisotropy == 0 ? "0" : s.anisotropy == 1 ? "trilinear" : std::to_string(s.anisotropy));
    // the 2D layer's own filter only exists with smooth textures (sharp ones are nearest already)
    env.emplace_back("OT_HUD_FILTER", s.texture_filter == 1 && s.sharp_hud ? "sharp" : "smooth");
    env.emplace_back("OT_EXTENDED_FONT_CHARACTERS", "1");
    // the upscaled set: only with smooth textures and texture detail on (a replaced texture without mip maps shimmers when it is drawn smaller), and only once a set exists
    // and the true-colour bitmaps (no mip maps needed: they are the game's own size). The upscaled folder comes first, so its picture wins for a key both hold
    std::string pack = upscaled_textures_usable(s) && !texture_pack_dir.empty() ? texture_pack_dir : "";
    if (s.vector_fonts && !vector_fonts_dir.empty()) {   // the font glyphs first: no other folder holds their keys today, but theirs must win
        pack = vector_fonts_dir + (pack.empty() ? "" : "|") + pack;
    }
    if (true_colour_usable(s) && !true_colour_dir.empty()) {
        pack += (pack.empty() ? "" : "|") + true_colour_dir;
    }
    env.emplace_back("OT_TEXTURE_PACK", pack);
    static const char* const kInternal[] = {"psx", "pc", "window"};
    env.emplace_back("OT_INTERNAL_RESOLUTION", kInternal[std::clamp(s.internal_resolution, 0, 2)]);
    env.emplace_back("OT_MSAA", std::to_string(s.msaa));
    // supersampling multiplies the window's target; the PlayStation and PC sizes ignore it. Smooth cut-outs need multisampling
    static const char* const kSupersamples[] = {"1", "1.5", "2"};
    env.emplace_back("OT_SUPERSAMPLE", s.internal_resolution < 2 ? "1" : kSupersamples[supersample_option_index(s.supersample)]);
    env.emplace_back("OT_ALPHA_TO_COVERAGE", s.smooth_cutouts && s.msaa != 0 ? "1" : "0");
    static const char* const kScalings[] = {"smooth", "sharp", "nearest", "crt"};
    // the output looks (Sharp, Nearest, CRT) scale a picture smaller than the window: at Native the target is the window's own size (or a supersampled one that the box
    // filter brings down), so Native is always Clean. The stored Scaling is kept for the PlayStation and PC sizes
    env.emplace_back("OT_SCALING", kScalings[s.internal_resolution >= 2 ? 0 : std::clamp(s.scaling, 0, 3)]);
    env.emplace_back("OT_CRT_CURVE", s.crt_curve ? "1" : "0");
    env.emplace_back("OT_PSX_DITHER", s.psx_dither && s.internal_resolution == 0 ? "1" : "0");   // the dither is the PlayStation's 240 lines': only at that size
    static const char* const kOcclusion[] = {"off", "low", "high"};
    env.emplace_back("OT_AMBIENT_OCCLUSION", kOcclusion[std::clamp(s.ambient_occlusion, 0, 2)]);
    env.emplace_back("OT_HAZE", s.haze ? "70" : "");   // the Graphical Enhancements: unticked sends nothing
    env.emplace_back("OT_FILM_GRAIN", s.film_grain ? std::to_string(std::clamp(s.film_grain_strength, 1, 100)) : "");
    env.emplace_back("OT_VIGNETTE", s.film_grain ? std::to_string(std::clamp(s.vignette_strength, 1, 100)) : "");
    env.emplace_back("OT_GLOW", s.glow ? std::to_string(std::clamp(s.glow_strength, 1, 100)) : "");
    env.emplace_back("OT_SUN_SHAFTS", s.sun_shafts ? std::to_string(std::clamp(s.sun_shafts_strength, 1, 100)) : "");
    env.emplace_back("OT_AMBIENT_FX", s.ambient_effects ? std::to_string(std::clamp(s.ambient_effects_amount, 1, 100)) : "");
    env.emplace_back("OT_NIGHT_LIGHTS", s.night_lights ? "" : "0");
    env.emplace_back("OT_AUTOKICK", std::to_string(s.autokick));
    env.emplace_back("OT_VIBRATION", s.vibration == 2 ? "" : std::to_string(s.vibration));
    env.emplace_back("OT_VEHICLE_SOUND_FIX", "1");   // cars sharing a sound no longer restart it every frame (standalone_audio.cpp); no menu entry: there is no reason to want the stutter
    env.emplace_back("OT_RETAIL_FIXES", "1");        // the retail game's other mistakes corrected (runtime/host_options.hpp retail_fixes); no menu entry, for the same reason
    env.emplace_back("OT_PARK_UNLIMITED", "1");      // the park editor without its piece limit or budget bar (runtime/host_options.hpp park_unlimited); no menu entry
    env.emplace_back("OT_TRICK_TIPS", s.trick_tips ? "1" : "0");   // Display > HUD's Trick tips, every launch (standalone_options.cpp); the game's Display Options is greyed
    std::string unlock;
    const std::pair<bool, const char*> unlocks[] = {{s.unlock_cheats, "cheats"}, {s.unlock_movies, "movies"}};   // levels and skaters: a quick start opens them itself
    for (const auto& [on, name] : unlocks) {
        if (on) {
            unlock += (unlock.empty() ? "" : ",") + std::string(name);
        }
    }
    env.emplace_back("OT_UNLOCK", unlock);
    env.emplace_back("OT_CAMERA_VIEWS", s.camera_views == 1 ? "6" : "");   // the view button goes round the six cameras (runtime/core_display.cpp); unset: the game's two
    {
        // a single-screen launch (Classic Mode, a Quick Start, Arcade) starts on the camera the game last wrote and writes the player's choices; a Split Screen starts
        // on the game's first camera, nothing written
        const int start = start_camera(s);
        env.emplace_back("OT_CAMERA", start == 0 ? "" : std::to_string(start + 1));   // 2 the far camera, 3..6 the new ones
        env.emplace_back("OT_REMEMBER_CAMERA", !s.split_start ? "1" : "");   // the game writes [Game] LastCamera of OPENTONY_SETTINGS
    }
    // the game's own Options > Sound levels (0..10) start at these every launch (standalone_options.cpp); the movies follow the music
    env.emplace_back("OT_MUSIC_LEVEL", std::to_string(std::clamp(s.music_level, 0, 10)));
    env.emplace_back("OT_SFX_LEVEL", std::to_string(std::clamp(s.sfx_level, 0, 10)));
    // the custom soundtrack (standalone_music.cpp): every switch unset while it is off, so the game plays its own music as retail does
    const bool custom = s.custom_music && !music_dir.empty();
    env.emplace_back("OT_CUSTOM_MUSIC", custom ? "1" : "");
    env.emplace_back("OT_MUSIC_DIR", custom ? music_dir : "");
    std::vector<std::string> dirs = opentony::music::split_list(s.music_dirs);   // the added folders that are ticked
    std::erase_if(dirs, [off = opentony::music::split_list(s.music_folders_off)](const std::string& dir) { return opentony::music::is_off(off, opentony::music::kAddedPrefix + dir); });
    env.emplace_back("OT_MUSIC_DIRS", custom ? opentony::music::join_list(dirs) : "");
    // the imported discs' songs join whatever plays: the player's packs, or the game's own songs
    env.emplace_back("OT_DISC_MUSIC", disc_music ? "1" : "");
    // with neither, a song of the game's own switched off is a playlist too: the rest of them, in the game's order
    const bool picked = game_songs && opentony::music::any_game_song_off(opentony::music::split_list(s.music_folders_off));
    env.emplace_back("OT_MUSIC_FOLDERS_OFF", custom || disc_music || picked ? s.music_folders_off : "");
    env.emplace_back("OT_MUSIC_SHUFFLE", (custom ? s.music_shuffle : disc_music && s.disc_music_shuffle) ? "1" : "");
    env.emplace_back("OT_MUSIC_DEFAULT", game_songs && (custom ? s.music_include_default : (disc_music || picked) && s.disc_music_original) ? "1" : "");
    env.emplace_back("OT_MUSIC_BY_LEVEL", disc_music && s.music_by_level ? "1" : "");
    env.emplace_back("OT_SPEED_UNITS", s.stats_imperial ? "" : "metric");   // the golf cart's speed; unset: mph
    env.emplace_back("OT_MUSIC_NOW_PLAYING", s.music_now_playing ? "1" : "");   // not tied to the custom soundtrack: the game's own songs are named too
    // a Split Screen is a quick play too (the level, player one's skater, style and tricks through the quick start's variables), never with a Quick Start's mode, stats
    // or speed run (its time of day and weather are the page's own, below); OT_SPLIT_SCREEN names the mode, its rules and player two (standalone_split.hpp)
    const bool split = s.split_start;
    const bool arcade = s.arcade_start && !split;   // Arcade: the game picks the skater and the sky from the file ([Game], [Arcade]), the level in its menus
    if (split || arcade) {
        s.quick_start = false;
    }
    env.emplace_back("OT_ARCADE", arcade ? "1" : "");
    env.emplace_back("OT_DECK", arcade ? s.arcade_drawn_deck : "");   // Arcade's deck Shuffle: the launcher's draw (the settings file has the chosen decks)
    const SplitPlayer& one = s.split_players[0];
    // a Split Screen on THPS1's levels (plans thps1.md T4): the row in the THPS1 set for the run; every other launch sets the variable empty
    const int split_id = split_level_id(s.split_level);
    static constexpr const char* kSetNames[] = {"", "thps1", "thps3", "thps4"};   // THPS3 / THPS4: plans THPS3+4.md L5
    env.emplace_back("OT_LEVEL_SET", split ? kSetNames[split_level_set(split_id)] : "");
    env.emplace_back("OT_QUICK_START", split ? std::to_string(split_level_row(split_id)) + "," + std::to_string(chosen_skater(one))
                                       : s.quick_start ? std::to_string(s.quick_level) + (s.quick_skater >= 0 ? "," + std::to_string(chosen_skater(s)) : "") : "");
    static constexpr const char* kQuickModes[] = {"", "single", "speedrun", "competition"};
    env.emplace_back("OT_QUICK_MODE", s.quick_start && s.quick_mode >= 1 && s.quick_mode <= 3 ? kQuickModes[s.quick_mode] : "");
    env.emplace_back("OT_QUICK_LOOK", split ? std::to_string(one.look) : s.quick_start ? std::to_string(s.quick_look) : "");
    env.emplace_back("OT_MAX_STATS", s.quick_start ? "1" : "");   // a Quick Start always has every stat at 10 (two players' stats are the skaters' own and the handicaps)
    {
        std::string rules;
        if (split) {
            const int mode = std::clamp(s.split_mode, 0, static_cast<int>(kSplitModeCount) - 1);
            const SplitPlayer& two = s.split_players[1];
            rules = std::string("mode=") + kSplitModeWords[static_cast<std::size_t>(mode)] + ",layout=side,p2=" +
                    std::to_string(chosen_skater(two)) + ":" + std::to_string(two.look) + ",hcap=" + std::to_string(std::clamp(one.handicap, kHandicapMin, 0)) + ":" +
                    std::to_string(std::clamp(two.handicap, kHandicapMin, 0));
            if (split_mode_timed(mode)) {
                rules += ",time=" + std::to_string(kSplitTimeMinutes[static_cast<std::size_t>(std::clamp(s.split_time, 0, 3))]);
            }
            if (mode == kSplitHorse) {
                rules += ",word=" + normalize_horse_word(s.split_word);
            }
            if (mode == kSplitGapHunt && s.split_show_gaps) {
                rules += ",gates=1";
            }
            if (!one.style.empty()) {
                rules += ",style1=" + one.style;
            }
            if (!two.style.empty()) {
                rules += ",style2=" + two.style;
            }
            if (!one.deck.empty()) {
                rules += ",deck1=" + one.deck;
            }
            if (!two.deck.empty()) {
                rules += ",deck2=" + two.deck;
            }
            if (s.split_tricks.size() == 106) {
                rules += ",tricks=" + s.split_tricks;
            }
        }
        env.emplace_back("OT_SPLIT_SCREEN", rules);
        static constexpr const char* kOneDevices[] = {"keyboard+pad1", "keyboard", "pad1", "pad2"};
        env.emplace_back("OT_P1_INPUT", split ? kOneDevices[std::clamp(s.player_one_device, 0, 3)] : "");
        const int two_pad = player_two_pad(s.player_two_device);
        env.emplace_back("OT_P2_INPUT", !split ? "" : two_pad >= 0 ? "pad" + std::to_string(two_pad + 1) : "keys:" + key_set_text(s.player_two_keys));
    }
    // the home page's Time of day and Weather (docs/LAUNCHER.md, "Atmosphere"): every launch takes them, Career, Quick Start and Split Screen alike (from 2026-12-07),
    // Default and a clear sky are sent too (hour=own,weather=clear: the game's own picture), so the hour and weather hotkeys can move away from them in play
    // (2026-12-20); nothing is kept, the next launch is the launcher's again.
    {
        std::string atmosphere;
        const int time_of_day = s.time_of_day;
        const int weather = s.weather;
        {
            const float hour = time_of_day_hour(time_of_day);
            static constexpr const char* kWeatherKeys[] = {"clear", "overcast", "rain", "snow", "sunny"};
            // Arcade: the game sets the hour and weather from its own Settings ([Arcade]); the fixed weather values and the ground mist come from here (always sent)
            atmosphere = arcade ? std::string("hour=own,weather=clear")
                                : std::string("hour=") + (time_of_day == kRealTimeOfDay ? std::string("clock") : hour < 0.0f ? std::string("own") : std::to_string(hour).substr(0, std::to_string(hour).find('.') + 2)) +
                                      ",weather=" + kWeatherKeys[std::clamp(weather, 0, static_cast<int>(kWeatherNames.size()) - 1)];
            // Fast Cycle (Day to Night before 2026-12-20): the hour passes from Morning over the run (a countdown's own length), else a day in two minutes and round,
            // as Arcade's; Real Time (hour=clock) follows the PC's clock
            if (time_of_day == kDayToNight && !arcade) {
                atmosphere += ",pass=day,day=" + std::to_string(kFastCycleSeconds);
            }
            // the weather's fixed settings (the Advanced tab's sliders were taken out on 2026-12-06): moderate rain or snow, no wind, the ground wet or white at 60 %
            atmosphere += ",intensity=0.4,wind=0.0,wet=0.6,cover=0.6";
            // E9, ground mist (Graphical Enhancements): only when ticked, and not at Default with a clear sky (New York's own night would take it: that launch stays the game's)
            if (s.ground_mist && (time_of_day > 0 || weather > 0 || arcade)) {
                const int mist = std::clamp(s.ground_mist_strength, 1, 100);
                atmosphere += std::string(",mist=") + std::to_string(mist / 100) + "." + (mist % 100 < 10 ? "0" : "") + std::to_string(mist % 100);
            }
        }
        env.emplace_back("OT_ATMOSPHERE", atmosphere);
        env.emplace_back("OT_LIT_TEXTURES", !atmosphere.empty() || s.glow ? lit_textures_file : "");   // the lit textures' overrides (W4): read only with an atmosphere or the glow (E4)
    }
    // the quick start's trick set (trick_sets.hpp): the binding block every skater's career record gets before the level builds its trick table
    env.emplace_back("OT_QUICK_TRICKS", (s.quick_start || split || arcade) && s.quick_tricks.size() == 106 ? s.quick_tricks : "");
    env.emplace_back("OT_TRICK_LIST", (s.quick_start || split || arcade) && s.trick_list.size() == 8 ? s.trick_list : "");   // a set with a trick of THPS3's or THPS4's
    env.emplace_back("OT_NEW_SKATERS", split || arcade ? s.default_tricks : "");   // the skaters' own tricks past THPS2's (TrickCatalog::default_tricks_text)
    // the moves (standalone_moves.cpp): Arcade and the Split Screen only; unset, THPS2's
    env.emplace_back("OT_MOVES", (split || arcade) && s.moves != "thps2" ? s.moves : "");
    env.emplace_back("OT_QUICK_WAIT", s.quick_start && (s.quick_mode == 1 || s.quick_mode == 3) ? "1" : "");   // the rules screen waits for the player's PLAY (no Back)
    env.emplace_back("OT_FPS", s.show_fps && !s.hide_hud ? "1" : "");   // the HUD's master switch hides the counter too
    env.emplace_back("OT_HIDE_HUD", s.hide_hud ? "1" : "");
    env.emplace_back("OT_NEW_GAP", s.new_gap_message ? "1" : "");   // Display > HUD's New gap message (standalone_stats.cpp, gap_landed); unset (every gate) shows none
    env.emplace_back("OT_TROPHY_POPUPS", s.trophy_popups ? "1" : "");                     // the card for a trophy earned (Display > HUD); the trophy is logged either way
    env.emplace_back("OT_TROPHY_SOUND", s.trophy_popups && s.trophy_sound ? "1" : "");   // its chime, never without the card
    {
        std::string hidden;
        for (const auto& [shown, name] : {std::pair{s.hud_score, "score"}, std::pair{s.hud_clock, "clock"}, std::pair{s.hud_switch_icon, "switch"},
                                          std::pair{s.hud_trick_string, "tricks"}, std::pair{s.hud_manual_meter, "manual"}}) {
            if (!shown) {
                hidden += (hidden.empty() ? "" : ",") + std::string(name);
            }
        }
        env.emplace_back("OT_HUD_HIDE", hidden);   // the HUD's elements left out (standalone_options.cpp); empty: all drawn
    }
    env.emplace_back("OT_GRIND_METER", s.grind_meter ? "1" : "");
    env.emplace_back("OT_INITIALS", normalize_initials(s.initials));
    env.emplace_back("OT_SCORES_FILE", scores_file);   // every finished career level and single session appended (standalone_scores.cpp); not a setting: always kept
    env.emplace_back("OT_SCORES_IN_GAME", !scores_file.empty() ? "1" : "");   // the game's own tables merged with the file's runs; not a setting: always, with the file
    env.emplace_back("OT_STATS_FILE", stats_file);   // the collector (the Stats plan); not a setting: always on. Unset, nothing is read and nothing written
    env.emplace_back("OT_TROPHIES", trophies_file);   // the trophies earned in play (standalone_trophies.cpp); not a setting: always on. Unset, nothing is read and nothing written
    env.emplace_back("OT_SCREENSHOTS", screenshots_dir);   // always on: F8 always saves one
    // the hotkeys the game watches (standalone_platform.cpp), every one set so that an unbound one stays unbound; the pause on a lost focus (FrontScreens::update)
    for (std::size_t k = 0; k < kHotkeyCount; ++k) {
        env.emplace_back(std::string("OT_HOTKEY_") + kHotkeys[k].env_name, hotkey_env_value(s.hotkeys[k]));
    }
    env.emplace_back("OPENTONY_DEBUG", s.debug_mode ? "1" : "");   // opentony.exe: the full run history, the texture dump and census (docs/LAUNCHER.md, "Debug mode")
    return env;
}

}  // namespace thpsource2
