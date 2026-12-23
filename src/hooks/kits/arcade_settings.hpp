// Arcade Mode's Settings (plans ArcadeMode.md, A4): skater, style, deck, trucks, time of day and weather. The deck and trucks (2026-12-18) are each skater's own
// ([Arcade] Decks, Trucks: a value per skater row; the deck one of the skater's own set, retail's Skate Shop scope); the stats do not follow the deck. The skater and style are the launcher's [Game] keys; the time and
// weather are Arcade's own [Arcade] keys (2026-12-11: the launcher's [Atmosphere] is Career's alone), with RANDOM in place of the launcher's Shuffle boxes. Host-side choices, no game state: the rows the menu shows,
// a step left or right, the INI round trip, and the values a level pick rolls (RANDOM drawn once per pick; a Retry keeps them).
// The menu (FrontScreens, status kStatusArcadeSettings) leaves the level on screen alone: the values apply from the next level that loads.
#pragma once

#include "../../launcher/thpsource2/core/ini.hpp"
#include "../../launcher/thpsource2/core/settings.hpp"
#include "../../runtime/kart_model.hpp"
#include "../../runtime/moves_presets.hpp"
#include "../../runtime/ride.hpp"
#include "../../runtime/style_models.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll::arcade {

[[nodiscard]] inline thpsource2::PerSkater<int> default_trucks() { return thpsource2::Settings{}.arcade_trucks; }

struct Choice {
    int skater = 0;          // THPS2's row or a new skater's number (runtime/new_skaters.hpp), one of thpsource2::offered_skaters
    std::string absent{};    // the new skater the file names while his disc is not here: kept in the file until another skater is chosen
    int look = 0;            // 0 .. skater_style_count - 1
    int picked_look = 0;     // the style last chosen: kept through a skater of fewer styles, shown greyed for one of one style (2026-12-12)
    int time_of_day = 6;     // kTimes: thpsource2::kTimeOfDayNames (6 Real Time, the PC's clock, the default from v1.2.0 as the launcher's; Sunset 2026-12-13..20, Dawn before; 5 the Fast Cycle)
    int weather = 4;         // thpsource2::kWeatherNames (4 Clear, the default since 2026-12-13; Snowy before)
    bool random_skater = false;
    bool random_style = false;   // [Arcade] ShuffleStyle: any of the skater's styles for each level picked
    bool random_time = false;
    bool random_weather = false;
    thpsource2::PerSkater<int> decks{};                    // by skater: 0 .. skater_deck_count - 1
    thpsource2::PerSkater<int> trucks = default_trucks();  // by skater: thpsource2::kTruckNames
    // the deck and trucks are the launcher's (Settings > Player): the game rides them and leaves their keys alone. refs: a deck of another skater or game by name
    // ("thps3:s2dbi01a", standalone_deck.hpp), ridden in place of decks' (plans PSXAssets.md A3); drawn: the launcher's deck Shuffle (OT_DECK), over every skater's
    thpsource2::PerSkater<std::string> refs{};
    // a style of another game by name ("thps3:hawk2", standalone_style.hpp), worn in place of `look` (plans PSXAssets.md A4): refs as [Arcade] ImportedStyles has
    // them; here the ones whose files are there, which the STYLE row steps to after THPS2's. A ref that is not there is kept and `look` is worn
    thpsource2::PerSkater<std::string> style_refs{};
    thpsource2::PerSkater<std::vector<std::string>> styles_here{};
    std::string drawn;
    // the moves ([Game] Moves, MovesCustom; plans PSXAssets.md A7): the launcher's Moveset row, the Split Screen's too
    runtime::moves::Choice moves = runtime::moves::Choice::thps2;
    std::uint32_t moves_custom = runtime::moves::kThps2;
    // what is ridden (plans golfcart.md C4), as the file's word: one this build does not know ("bmx") is the skater and stays in the file until RIDE is stepped.
    // Never drawn by RANDOM. The skater's rows keep their values under another ride
    std::string ride = runtime::ride::kRideNames[0];
    int paint = 0;   // the kart's: runtime::kart::model::kPaintNames
    bool operator==(const Choice&) const = default;
};

// What one level load takes: a Choice with its RANDOM rows drawn
struct Run {
    int skater = 0;
    int look = 0;
    int time_of_day = 0;
    int weather = 0;
    int deck = 0;    // the skater's deck and trucks (equip): a new deck reloads the home as a new skater does; trucks wait for the next level
    int truck = 1;
    std::string deck_ref{};   // Choice::refs' or drawn
    std::string style_ref{};  // Choice::style_refs' when it is there; `look` stays the THPS2 style chosen
    runtime::ride::Ride ride = runtime::ride::Ride::kSkater;
    int paint = 0;   // the kart's; 0 for another ride
    bool operator==(const Run&) const = default;
};

enum Row : int { kSkater, kStyle, kTime, kWeather, kRide, kPaint };

// A name's place in a list of them, or `other`
template <std::size_t N>
[[nodiscard]] int name_at(const char* const (&names)[N], const std::string& name, int other = 0) {
    for (std::size_t k = 0; k < N; ++k) {
        if (name == names[k]) {
            return static_cast<int>(k);
        }
    }
    return other;
}
[[nodiscard]] inline runtime::ride::Ride ride_of(const Choice& c) { return static_cast<runtime::ride::Ride>(name_at(runtime::ride::kRideNames, c.ride)); }

constexpr int kFastCycle = thpsource2::kDayToNight;   // the day passes, morning to night, in kFastCycleSeconds
constexpr int kRealTime = 6;                          // the hour is the PC's local clock
constexpr int kTimes = 7;
constexpr float kFastCycleSeconds = 120.0f;

[[nodiscard]] inline std::size_t row_of(int skater) { return static_cast<std::size_t>(std::clamp(skater, 0, static_cast<int>(thpsource2::kSkaterSlots) - 1)); }
// THPS2's styles of the skater, which the lists have first: a new skater has none (his are all in styles_here)
[[nodiscard]] inline int own_styles(int skater) { return runtime::new_skaters::is_new(skater) ? 0 : thpsource2::skater_style_count(skater); }

[[nodiscard]] inline int styles_of(const Choice& c, int skater) { return own_styles(skater) + static_cast<int>(c.styles_here[row_of(skater)].size()); }
[[nodiscard]] inline int styles(const Choice& c) { return c.random_skater ? 1 : styles_of(c, c.skater); }

// The skater's imported style chosen and there: its place in styles_here, else -1 (a new skater: his first, as standalone_style.cpp dresses him)
[[nodiscard]] inline int style_worn(const Choice& c, int skater) {
    const std::vector<std::string>& here = c.styles_here[row_of(skater)];
    const auto at = std::find(here.begin(), here.end(), c.style_refs[row_of(skater)]);
    return at != here.end() ? static_cast<int>(at - here.begin()) : runtime::new_skaters::is_new(skater) && !here.empty() ? 0 : -1;
}

// How many of the skater's imported styles are THPS1's, listed before THPS2's own
[[nodiscard]] inline int styles_before(const Choice& c, int skater) {
    const std::vector<std::string>& here = c.styles_here[row_of(skater)];
    return static_cast<int>(std::count_if(here.begin(), here.end(), [](const std::string& ref) { return ref.rfind("thps1:", 0) == 0; }));
}

// RIDE, then the ride's own rows, then the sky's. A skater: every row always (2026-12-12: the lines do not move); STYLE is greyed (off) for a skater with one style (and for a RANDOM skater).
// Deck, trucks and moves are the launcher's alone (the person, 2026-12-23)
[[nodiscard]] inline std::vector<Row> rows(const Choice& c) {
    if (ride_of(c) == runtime::ride::Ride::kKart) {
        return {kRide, kPaint, kTime, kWeather};
    }
    return {kRide, kSkater, kStyle, kTime, kWeather};
}

[[nodiscard]] inline bool off(const Choice& c, Row row) { return row == kStyle && styles(c) < 2; }

[[nodiscard]] inline int& deck_of(Choice& c) { return c.decks[row_of(c.skater)]; }
[[nodiscard]] inline int& truck_of(Choice& c) { return c.trucks[row_of(c.skater)]; }

// A Run's ride and its paint
inline void mount(Run& run, const Choice& c) {
    run.ride = ride_of(c);
    run.paint = run.ride == runtime::ride::Ride::kKart ? c.paint : 0;
}

// A Run's deck and trucks: its skater's own
inline void equip(Run& run, const Choice& c) {
    const std::size_t k = row_of(run.skater);
    run.deck = std::clamp(c.decks[k], 0, thpsource2::skater_deck_count(run.skater) - 1);
    run.truck = std::clamp(c.trucks[k], 0, static_cast<int>(thpsource2::kTruckNames.size()) - 1);
    run.deck_ref = c.drawn.empty() ? c.refs[k] : c.drawn;
    run.style_ref = style_worn(c, run.skater) >= 0 ? c.style_refs[k] : std::string();
}

[[nodiscard]] inline std::string upper(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return text;
}

// The row's line in the menu: "LABEL  VALUE" (the time of day's last name shortened to fit the 0x20-byte slot)
[[nodiscard]] inline std::string text(const Choice& c, Row row) {
    switch (row) {
    case kRide:
        return "RIDE  " + upper(runtime::ride::kRideNames[static_cast<std::size_t>(ride_of(c))]);
    case kPaint:
        return "PAINT  " + upper(runtime::kart::model::kPaintNames[static_cast<std::size_t>(std::clamp(c.paint, 0, runtime::kart::model::kPaints - 1))]);
    case kSkater:
        return "SKATER  " + (c.random_skater ? std::string("RANDOM") : upper(thpsource2::skater_label(c.skater)));
    case kStyle:
        if (c.random_style && (c.random_skater || !off(c, kStyle))) {
            return "STYLE  RANDOM";
        }
        if (c.random_skater) {
            return "STYLE  SKATER'S OWN";
        }
        if (const int worn = c.random_skater || styles(c) < 2 - (own_styles(c.skater) == 0) ? -1 : style_worn(c, c.skater); worn >= 0) {
            const auto* entry = runtime::styles::find(c.skater, runtime::styles::parse(c.styles_here[row_of(c.skater)][static_cast<std::size_t>(worn)]));
            return "STYLE  " + (entry != nullptr ? runtime::styles::label(*entry) : std::string("?"));
        }
        return std::string(!c.random_skater && !c.styles_here[row_of(c.skater)].empty() ? "STYLE  THPS2 " : "STYLE  ") + static_cast<char>('A' + std::clamp(off(c, kStyle) ? c.picked_look : c.look, 0, 3));
    case kTime:
        return "TIME  " + (c.random_time ? std::string("RANDOM")
                                         : c.time_of_day == kFastCycle              ? std::string("FAST CYCLE")
                                         : c.time_of_day == kRealTime               ? std::string("REAL TIME")
                                         : c.time_of_day == 0                       ? std::string("DEFAULT")
                                                                                    : upper(thpsource2::kTimeOfDayNames[static_cast<std::size_t>(c.time_of_day)]));
    case kWeather:
        return "WEATHER  " + (c.random_weather ? std::string("RANDOM") : c.weather == 0 ? std::string("DEFAULT")
                                                                                       : upper(thpsource2::kWeatherNames[static_cast<std::size_t>(c.weather)]));
    }
    return {};
}

// One step of a row (direction -1 or +1), round: the skaters the launcher offers (no RANDOM); the styles; the times, then RANDOM;
// the weathers, then RANDOM.
// A new skater keeps the style when it has it, else takes its last.
inline void step(Choice& c, Row row, int direction) {
    const auto cycle = [direction](int value, bool& random, int count) {
        // positions 0..count-1 the values, count RANDOM
        int at = random ? count : value;
        at = (at + direction + count + 1) % (count + 1);
        random = at == count;
        return random ? value : at;
    };
    const auto round = [direction](int value, int count) { return ((value + direction) % count + count) % count; };
    switch (row) {
    case kRide:
        c.ride = runtime::ride::kRideNames[static_cast<std::size_t>(round(static_cast<int>(ride_of(c)), runtime::ride::kRides))];
        break;
    case kPaint:
        c.paint = round(c.paint, runtime::kart::model::kPaints);
        break;
    case kSkater: {
        const std::vector<int> offered = thpsource2::offered_skaters();
        // no RANDOM in the game's menu (the person, 2026-12-12): the offered skaters, round; a RANDOM the launcher's Shuffle box set is left by any step
        const int count = static_cast<int>(offered.size());
        const int found = static_cast<int>(std::find(offered.begin(), offered.end(), c.skater) - offered.begin());
        int at = found == count ? 0 : found;
        if (!c.random_skater) {
            at = (at + direction + count) % count;
        }
        c.random_skater = false;
        c.absent.clear();
        c.skater = offered[static_cast<std::size_t>(at)];
        c.look = std::min(c.picked_look, thpsource2::skater_style_count(c.skater) - 1);
        break;
    }
    case kStyle: {
        const int count = styles(c);
        const int own = c.random_skater ? 1 : own_styles(c.skater);   // THPS2's, then the other games'
        const int worn = c.random_skater ? -1 : style_worn(c, c.skater);
        if (c.random_style && count >= 2) {   // the launcher's Shuffle: a step leaves it, on the style the file holds
            c.random_style = false;
            break;
        }
        const int before = c.random_skater ? 0 : styles_before(c, c.skater);
        const int at = worn < 0 ? before + c.look : worn < before ? worn : own + worn;   // by game: THPS1's, THPS2's own, THPS3's, THPS4's
        const int place = ((at + direction) % count + count) % count;
        std::string& ref = c.style_refs[row_of(c.skater)];
        if (place < before || place >= before + own) {
            const int other = place < before ? place : place - own;
            ref = own == 0 && other == 0 ? std::string() : c.styles_here[row_of(c.skater)][static_cast<std::size_t>(other)];   // (a new skater's first needs no name)
            break;
        }
        const int to = place - before;
        c.look = to;
        if (count >= 2) {
            ref.clear();
            c.picked_look = c.look;
        }
        break;
    }
    case kTime:
        c.time_of_day = cycle(c.time_of_day, c.random_time, kTimes);
        break;
    case kWeather:
        c.weather = cycle(c.weather, c.random_weather, static_cast<int>(thpsource2::kWeatherNames.size()));
        break;
    }
}

// The skater as the launcher reads it (its clamps and an old file's values included); the time and weather from [Arcade] (none: Sunset, Clear)
[[nodiscard]] inline Choice from_ini(const thpsource2::IniFile& ini) {
    const thpsource2::Settings s = thpsource2::read_settings(ini);
    Choice c;
    c.skater = thpsource2::chosen_skater(s);
    if (!runtime::new_skaters::is_new(c.skater)) {
        c.skater = thpsource2::quick_skater_offered(c.skater) ? c.skater : 0;
        c.absent = s.new_skater;
    }
    c.look = std::clamp(s.quick_look, 0, thpsource2::skater_style_count(c.skater) - 1);
    c.picked_look = std::clamp(s.quick_look, 0, 3);
    c.random_skater = s.shuffle_skater;
    c.random_style = s.arcade_shuffle_style;
    c.time_of_day = std::clamp(ini.get_int("Arcade", "TimeOfDay", Choice{}.time_of_day), 0, kTimes - 1);
    c.weather = std::clamp(ini.get_int("Arcade", "Weather", Choice{}.weather), 0, static_cast<int>(thpsource2::kWeatherNames.size()) - 1);
    c.random_time = ini.get_bool("Arcade", "ShuffleTimeOfDay", false);
    c.random_weather = ini.get_bool("Arcade", "ShuffleWeather", false);
    c.decks = s.arcade_decks;
    c.refs = s.arcade_deck_refs;
    c.style_refs = s.arcade_style_refs;
    c.trucks = s.arcade_trucks;
    c.moves = runtime::moves::parse_choice(s.moves);
    c.moves_custom = runtime::moves::parse_switches(s.moves_custom);
    c.ride = s.arcade_ride;
    c.paint = name_at(runtime::kart::model::kPaintNames, s.arcade_kart_paint);
    return c;
}

// Only Arcade's keys change; every other line of the file stays as it was (IniFile keeps them), so the launcher's writer and the game's agree
inline void to_ini(thpsource2::IniFile& ini, const Choice& c) {
    if (runtime::new_skaters::is_new(c.skater)) {   // (QuickSkater stays: who is played without his disc)
        ini.set("Game", "NewSkater", runtime::new_skaters::of(c.skater).key);
    } else {
        ini.set_int("Game", "QuickSkater", c.skater);
        ini.set("Game", "NewSkater", c.absent);
    }
    const thpsource2::Settings kept = thpsource2::read_settings(ini);   // (a new skater's deck and trucks are the launcher's: as the file has them)
    thpsource2::write_new_skaters(ini, kept.arcade_decks, kept.arcade_deck_refs, c.style_refs, kept.arcade_trucks);
    ini.set_int("Game", "QuickLook", c.look);
    ini.set_bool("Game", "ShuffleSkater", c.random_skater);
    ini.set_int("Arcade", "TimeOfDay", c.time_of_day);
    ini.set_int("Arcade", "Weather", c.weather);
    ini.set_bool("Arcade", "ShuffleTimeOfDay", c.random_time);
    ini.set_bool("Arcade", "ShuffleWeather", c.random_weather);
    ini.set_bool("Arcade", "ShuffleStyle", c.random_style);
    ini.set("Arcade", "ImportedStyles", thpsource2::style_refs_text(c.style_refs));
    ini.set("Arcade", "Ride", c.ride);
    ini.set("Arcade", "KartPaint", runtime::kart::model::kPaintNames[static_cast<std::size_t>(c.paint)]);
}

// One row of a Run drawn again (a Settings step: the home shows it at once)
inline void reroll(Run& run, const Choice& c, Row row, std::uint32_t random);

// Any of the run's skater's styles, THPS2's and the other games' (`at` 0 .. styles_of - 1)
inline void wear(Run& run, const Choice& c, int at) {
    const int own = own_styles(run.skater);
    run.style_ref = at >= own ? c.styles_here[row_of(run.skater)][static_cast<std::size_t>(at - own)] : std::string();
    run.look = at >= own ? 0 : at;
}

// A level pick's values: each RANDOM row drawn as the launcher's Shuffle draws it (a skater the launcher offers in his normal look, any of his styles with the style's own Shuffle, any time, a weather that is
// not Level default). `random` is the caller's draw.
[[nodiscard]] inline Run roll(const Choice& c, std::uint32_t random) {
    const auto draw = [&random](int count) {
        random += 0x9e3779b9u;
        std::uint32_t z = random;
        z = (z ^ (z >> 16)) * 0x85ebca6bu;
        z = (z ^ (z >> 13)) * 0xc2b2ae35u;
        z ^= z >> 16;
        return static_cast<int>(z % static_cast<std::uint32_t>(count));
    };
    Run r{c.skater, c.look, c.time_of_day, c.weather};
    mount(r, c);
    if (c.random_skater) {
        const std::vector<int> offered = thpsource2::offered_skaters();
        r.skater = offered[static_cast<std::size_t>(draw(static_cast<int>(offered.size())))];
    }
    const int style = c.random_style ? draw(std::max(1, styles_of(c, r.skater))) : 0;
    if (c.random_time) {
        r.time_of_day = draw(kTimes);
    }
    if (c.random_weather) {
        r.weather = 1 + draw(static_cast<int>(thpsource2::kWeatherNames.size()) - 1);
    }
    equip(r, c);
    if (c.random_skater) {   // the deck drawn with the skater (2026-12-20)
        r.deck = draw(thpsource2::skater_deck_count(r.skater));
        r.deck_ref = c.drawn;
    }
    if (r.skater != c.skater) {   // a drawn skater's normal look: the imported style chosen for him (equip), else his first
        r.look = 0;
    }
    if (c.random_style && styles_of(c, r.skater) > 0) {
        wear(r, c, style);
    }
    return r;
}

// The values of a level pick over the run loaded (the person, 2026-12-23): on another level (`moved`) a Shuffle skater is never the same one again, a Shuffle style not
// the same when he has two; on the same level (a restart, another mode on it) both stay. The time and weather are drawn for every pick
[[nodiscard]] inline Run pick(const Choice& c, const Run& loaded, bool moved, std::uint32_t random) {
    Run next = roll(c, random);
    if (!moved) {
        if (c.random_skater) {
            next.skater = loaded.skater;
            equip(next, c);
            next.deck = loaded.deck;   // drawn with the skater, held with it
            next.deck_ref = loaded.deck_ref;
        }
        if (c.random_skater || (c.random_style && next.skater == loaded.skater)) {
            next.look = loaded.look;
            next.style_ref = loaded.style_ref;
        }
        return next;
    }
    const auto again = [&] {
        return next.skater == loaded.skater && (c.random_skater || (c.random_style && styles_of(c, next.skater) > 1 && next.look == loaded.look && next.style_ref == loaded.style_ref));
    };
    for (std::uint32_t k = 1; k <= 256 && again(); ++k) {
        next = roll(c, random + k * 2654435761u);
    }
    return next;
}

inline void reroll(Run& run, const Choice& c, Row row, std::uint32_t random) {
    if (row == kRide || row == kPaint) {
        mount(run, c);
        return;
    }
    const Run drawn = roll(c, random);
    if (row == kSkater || row == kStyle) {
        run.skater = drawn.skater;
        run.look = drawn.look;
        run.style_ref = drawn.style_ref;
        run.deck = drawn.deck;
        run.deck_ref = drawn.deck_ref;
        run.truck = drawn.truck;
    } else if (row == kTime) {
        run.time_of_day = drawn.time_of_day;
    } else {
        run.weather = drawn.weather;
    }
}

}  // namespace opentony::kitdll::arcade
