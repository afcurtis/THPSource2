// Arcade Mode's Settings (arcade_settings.hpp, plans ArcadeMode.md A4): the rows, the steps round through RANDOM, the INI round trip that leaves every other line
// alone, and the rolls of a level pick.
#include "arcade_settings.hpp"

#include <cstdio>
#include <set>

namespace {
int failures = 0;
#define CHECK(x)                                                                \
    do {                                                                        \
        if (!(x)) {                                                             \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #x); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)
}  // namespace

opentony::kitdll::arcade::Choice fixed_choice() {
    opentony::kitdll::arcade::Choice c;
    c.skater = 4;
    c.look = 1;
    c.time_of_day = 2;
    c.weather = 3;
    return c;
}

int main() {
    using namespace opentony::kitdll::arcade;
    using thpsource2::IniFile;

    // the rows: STYLE only for a skater with two styles or more; a created skater has one; a RANDOM skater draws its style
    Choice c;
    c.skater = 0;   // Tony Hawk: three
    CHECK(rows(c).size() == 8 && rows(c)[2] == kStyle && !off(c, kStyle));
    c.skater = 13;   // Custom Skater A: one, STYLE stays in place greyed
    CHECK(rows(c).size() == 8 && rows(c)[2] == kStyle && off(c, kStyle));
    c.skater = 1;
    c.random_skater = true;
    CHECK(rows(c).size() == 8 && off(c, kStyle));
    CHECK(text(c, kSkater) == "SKATER  RANDOM");
    // a RANDOM skater rides each its own deck and trucks: both rows greyed
    CHECK(off(c, kDeck) && !off(c, kTrucks) && text(c, kDeck) == "DECK  RANDOM");

    // the deck and trucks: each skater's own, round through its own set (8; a created skater's 20), the trucks Tight, Medium, Loose (Medium the default)
    c = Choice{};
    CHECK(!off(c, kDeck) && !off(c, kTrucks) && text(c, kDeck) == "DECK  FULL SKULL 99" && text(c, kTrucks) == "TRUCKS  MEDIUM");
    step(c, kDeck, -1);
    CHECK(c.decks[0] == 7 && text(c, kDeck) == "DECK  BIRDMAN");
    step(c, kDeck, 1);
    CHECK(c.decks[0] == 0);
    step(c, kTrucks, -1);
    CHECK(c.trucks[0] == 0 && text(c, kTrucks) == "TRUCKS  TIGHT");
    step(c, kTrucks, -1);
    CHECK(c.trucks[0] == 2 && text(c, kTrucks) == "TRUCKS  LOOSE");
    step(c, kSkater, 1);   // Bob: his own, untouched
    CHECK(c.skater == 1 && c.decks[1] == 0 && c.trucks[1] == 1 && text(c, kTrucks) == "TRUCKS  MEDIUM");
    step(c, kDeck, 1);
    CHECK(c.decks[1] == 1 && c.decks[0] == 0 && text(c, kDeck) == "DECK  STENCIL ENFORCER");
    {   // a deck from elsewhere (plans PSXAssets.md A3): after the own eight, the stand-in kept; a skater without one has the eight
        Choice d;
        d.refs[0] = d.spare[0] = "thps3:s2dbi01a";
        d.spare_names[0] = "Elsewhere";
        d.decks[0] = 2;
        CHECK(text(d, kDeck) == "DECK  ELSEWHERE" && roll(d, 1).deck_ref == "thps3:s2dbi01a" && roll(d, 1).deck == 2);
        step(d, kDeck, 1);
        CHECK(d.refs[0].empty() && d.decks[0] == 0 && text(d, kDeck) == "DECK  FULL SKULL 99");
        step(d, kDeck, -1);
        CHECK(d.refs[0] == "thps3:s2dbi01a" && d.decks[0] == 0);
        step(d, kDeck, -1);
        CHECK(d.refs[0].empty() && d.decks[0] == 7);
        d.refs[0] = d.spare[0];
        d.spare_names[0].clear();   // its disc removed: the row shows the own deck, the ref stays in the file
        CHECK(text(d, kDeck) == "DECK  BIRDMAN" && d.refs[0] == "thps3:s2dbi01a");
        d.drawn = "thps1:b1hawk01";   // the launcher's Shuffle: over every skater's
        d.drawn_name = "Drawn";
        d.random_skater = true;
        CHECK(text(d, kDeck) == "DECK  DRAWN" && roll(d, 7).deck_ref == "thps1:b1hawk01");
    }
    c.skater = 13;
    step(c, kDeck, -1);
    CHECK(c.decks[13] == 19 && text(c, kDeck) == "DECK  BLOODY NOSE");
    {
        Run r;
        r.skater = 1;
        equip(r, c);
        CHECK(r.deck == 1 && r.truck == 1);
        r.skater = 0;
        equip(r, c);
        CHECK(r.deck == 0 && r.truck == 2);
    }

    // the skater steps over the ones the launcher offers (no Custom Skater D), round, no RANDOM
    c = Choice{};
    c.skater = 15;
    step(c, kSkater, 1);
    CHECK(c.skater == 17 && !c.random_skater);
    c.skater = 19;
    c.look = 3;
    c.picked_look = 3;
    CHECK(text(c, kSkater) == "SKATER  SPIDER-MAN" && text(c, kStyle) == "STYLE  D");
    step(c, kSkater, 1);
    CHECK(!c.random_skater && c.skater == 0 && c.look == 2);   // Tony has three styles: D became C
    step(c, kSkater, -1);
    CHECK(!c.random_skater && c.skater == 19);
    c.random_skater = true;   // the launcher's Shuffle box: a step leaves it, on the skater the file holds
    step(c, kSkater, 1);
    CHECK(!c.random_skater && c.skater == 19);
    c.skater = 1;
    c.look = 1;
    step(c, kStyle, 1);
    CHECK(c.look == 0);
    step(c, kStyle, -1);
    CHECK(c.look == 1);
    // a one-style skater: STYLE greyed shows the style last picked, a step does nothing to it; the next skater with styles takes it back
    c.skater = 0;
    c.look = 2;
    c.picked_look = 2;
    c.skater = 13;
    c.look = 0;
    CHECK(text(c, kStyle) == "STYLE  C");
    c.skater = 0;
    step(c, kSkater, 1);
    step(c, kSkater, -1);
    CHECK(c.skater == 0 && c.look == 2);

    // time: the seven (Real Time the default), then RANDOM; weather: the five (Clear the default), then RANDOM; both round
    c = Choice{};
    CHECK(c.time_of_day == kRealTime && c.weather == 4 && text(c, kTime) == "TIME  REAL TIME" && text(c, kWeather) == "WEATHER  CLEAR");
    c.time_of_day = kRealTime;
    c.weather = 0;
    CHECK(text(c, kTime) == "TIME  REAL TIME");
    step(c, kTime, 1);
    CHECK(c.random_time);
    step(c, kTime, -1);
    step(c, kTime, -1);
    CHECK(!c.random_time && c.time_of_day == 5 && text(c, kTime) == "TIME  FAST CYCLE");
    step(c, kTime, 1);
    step(c, kTime, 1);
    step(c, kTime, 1);
    CHECK(!c.random_time && c.time_of_day == 0 && text(c, kTime) == "TIME  DEFAULT");
    for (int k = 0; k < 4; ++k) {
        step(c, kWeather, 1);
    }
    CHECK(c.weather == 4 && text(c, kWeather) == "WEATHER  CLEAR");
    step(c, kWeather, 1);
    CHECK(c.random_weather && text(c, kWeather) == "WEATHER  RANDOM");
    step(c, kWeather, 1);
    CHECK(!c.random_weather && c.weather == 0);
    // every line fits its 0x20-byte slot
    for (int s = 0; s < 20; ++s) {
        Choice t;
        t.skater = s;
        for (int tod = 0; tod < kTimes; ++tod) {
            t.time_of_day = tod;
            for (int w = 0; w < 5; ++w) {
                t.weather = w;
                for (Row r : {kSkater, kStyle, kTime, kWeather}) {
                    CHECK(text(t, r).size() < 0x20);
                }
            }
        }
        for (int d = 0; d < thpsource2::skater_deck_count(s); ++d) {
            t.decks[static_cast<std::size_t>(s)] = d;
            CHECK(text(t, kDeck).size() < 0x20);
        }
        for (int k = 0; k < 3; ++k) {
            t.trucks[static_cast<std::size_t>(s)] = k;
            CHECK(text(t, kTrucks).size() < 0x20);
        }
    }

    // the INI round trip: only the seven keys change, every other line (a comment, another section, a key's spelling) stays byte for byte
    const std::string before = "; mine\r\n[Game]\r\nAutokick=3\r\nQuickSkater=2\r\nQuickLook=1\r\nShuffleSkater=0\r\n[Atmosphere]\r\nTimeOfDay=3\r\nWeather=2\r\nDayLength=8\r\n[Other]\r\nX=1\r\n";
    IniFile ini = IniFile::parse(before);
    Choice read = from_ini(ini);
    // the launcher's [Atmosphere] (Career's) is not Arcade's: no [Arcade] keys, Real Time and Clear
    CHECK(read.skater == 2 && read.look == 1 && read.time_of_day == kRealTime && read.weather == 4 && !read.random_skater && !read.random_time && !read.random_weather);
    read.time_of_day = 2;
    to_ini(ini, read);
    CHECK(from_ini(ini) == read);
    {
        const std::string after = ini.text();
        CHECK(after.find("; mine\r\n[Game]\r\nAutokick=3\r\nQuickSkater=2\r\nQuickLook=1\r\nShuffleSkater=0\r\n") == 0);
        CHECK(after.find("[Atmosphere]\r\nTimeOfDay=3\r\nWeather=2\r\nDayLength=8\r\n") != std::string::npos && after.find("[Arcade]") != std::string::npos && after.find("[Other]\r\nX=1\r\n") != std::string::npos);
    }
    Choice changed = read;
    changed.skater = 19;
    changed.look = 3;
    changed.picked_look = 3;
    changed.random_time = true;
    changed.weather = 2;
    changed.random_weather = true;
    changed.decks[19] = 5;
    changed.decks[13] = 17;
    changed.trucks[2] = 0;
    to_ini(ini, changed);
    CHECK(ini.text().find("Decks=0,0,0,0,0,0,0,0,0,0,0,0,0,17,0,0,0,0,0,5\r\n") != std::string::npos);
    CHECK(ini.text().find("Trucks=1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1\r\n") != std::string::npos);
    CHECK(from_ini(IniFile::parse(ini.text())) == changed);
    CHECK(ini.text().find("Autokick=3\r\n") != std::string::npos && ini.text().find("[Other]\r\nX=1\r\n") != std::string::npos);
    CHECK(from_ini(IniFile{}).skater == 0);   // a file with none: the launcher's defaults
    {
        // a bad or short list: each bad entry its default (deck 0, Medium), a pro's deck past its eight too
        const Choice odd = from_ini(IniFile::parse("[Arcade]\nDecks=3,x,9,,7,0,0,0,0,0,0,0,0,19\nTrucks=2,5,-1\n"));
        CHECK(odd.decks[0] == 3 && odd.decks[1] == 0 && odd.decks[2] == 0 && odd.decks[4] == 7 && odd.decks[13] == 19 && odd.decks[19] == 0);
        CHECK(odd.trucks[0] == 2 && odd.trucks[1] == 1 && odd.trucks[2] == 1 && odd.trucks[19] == 1);
    }

    // the rolls: no RANDOM, the choice itself; RANDOM draws every offered skater with its styles, every time, every weather but Level default
    // a step's reroll: only that row's value changes
    Run here{4, 1, 2, 3};
    Choice moved = fixed_choice();
    moved.weather = 1;
    reroll(here, moved, kWeather, 5);
    CHECK((here == Run{4, 1, 2, 1}));
    Choice fixed;
    fixed.skater = 4;
    fixed.look = 1;
    fixed.time_of_day = 2;
    fixed.weather = 3;
    for (std::uint32_t k = 0; k < 50; ++k) {
        CHECK((roll(fixed, k * 7919u) == Run{4, 1, 2, 3}));
    }
    Choice any;
    any.random_skater = any.random_time = any.random_weather = true;
    std::set<int> skaters, times, weathers;
    for (std::uint32_t k = 0; k < 4000; ++k) {
        const Run r = roll(any, k * 2654435761u);
        CHECK(thpsource2::quick_skater_offered(r.skater) && r.look >= 0 && r.look < thpsource2::skater_style_count(r.skater));
        CHECK(r.deck >= 0 && r.deck < thpsource2::skater_deck_count(r.skater) && r.truck == 1);
        skaters.insert(r.skater);
        times.insert(r.time_of_day);
        weathers.insert(r.weather);
    }
    CHECK(skaters.size() == 19 && times.size() == 7 && weathers.size() == 4 && !weathers.count(0));

    {   // the moves (plans PSXAssets.md A7): the launcher's setting, round through the presets, "match" and the launcher's custom mix, which the game leaves alone
        Choice d;
        CHECK(text(d, kMoves) == "MOVES  THPS2");
        step(d, kMoves, 1);
        CHECK(text(d, kMoves) == "MOVES  THPS3");
        step(d, kMoves, 1);
        step(d, kMoves, 1);
        CHECK(text(d, kMoves) == "MOVES  THE LEVEL'S GAME");
        IniFile ini = IniFile::parse("[Game]\nMoves=thps2\nMovesCustom=revert\n");
        to_ini(ini, d);
        CHECK(ini.get_string("Game", "Moves") == "match" && ini.get_string("Game", "MovesCustom") == "revert");
        CHECK(from_ini(ini).moves == opentony::runtime::moves::Choice::match && from_ini(ini).moves_custom == opentony::runtime::moves::kRevert);
        CHECK(from_ini(IniFile::parse("")).moves == opentony::runtime::moves::Choice::thps2);
        step(d, kMoves, 1);
        step(d, kMoves, 1);
        CHECK(text(d, kMoves) == "MOVES  THPS1");
    }

    {   // the styles of other games (plans PSXAssets.md A4): after THPS2's, the skater's own only, remembered by skater
        Choice d;
        d.styles_here[0] = {"thps1:hawk", "thps3:hawk2"};
        d.styles_here[1] = {"thps1:burnq"};
        CHECK(text(d, kStyle) == "STYLE  THPS2 A" && styles(d) == 5);
        d.look = 2;
        step(d, kStyle, 1);
        CHECK(text(d, kStyle) == "STYLE  THPS1 A" && roll(d, 1).style_ref == "thps1:hawk" && roll(d, 1).look == 2);
        step(d, kStyle, 1);
        CHECK(text(d, kStyle) == "STYLE  THPS3 A" && d.style_refs[0] == "thps3:hawk2");
        step(d, kSkater, 1);
        CHECK(d.skater == 1 && text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0 && roll(d, 1).style_ref.empty() && styles(d) == 3);
        d.style_refs[1] = "thps3:hawk2";   // another skater's model: Bob's own is worn
        CHECK(roll(d, 1).style_ref.empty() && text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0);
        step(d, kSkater, -1);
        CHECK(text(d, kStyle) == "STYLE  THPS3 A");
        d.styles_here[0] = {"thps1:hawk"};   // the disc removed: his own worn, the choice kept
        CHECK(text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0 && roll(d, 1).style_ref.empty() && d.style_refs[0] == "thps3:hawk2");
        d.random_skater = true;   // RANDOM draws only the drawn skater's
        int drawn = 0;
        for (std::uint32_t k = 0; k < 600; ++k) {
            const Run r = roll(d, k * 7919u);
            const auto& here = d.styles_here[static_cast<std::size_t>(r.skater)];
            CHECK(r.style_ref.empty() || std::find(here.begin(), here.end(), r.style_ref) != here.end());
            CHECK(r.look < thpsource2::skater_style_count(r.skater));
            drawn += !r.style_ref.empty();
        }
        CHECK(drawn > 0);
    }

    {   // a disc's skater (plans PSXAssets.md A5): in the list while he is there, his own styles and decks, by key in the file; without his disc THPS2's skater, the key kept
        namespace ns = opentony::runtime::new_skaters;
        thpsource2::IniFile ini;
        ini.set("Game", "QuickSkater", "2");
        ini.set("Game", "NewSkater", "thps3:bam");
        CHECK(from_ini(ini).skater == 2 && from_ini(ini).absent == "thps3:bam");
        to_ini(ini, from_ini(ini));
        CHECK(ini.get_string("Game", "NewSkater") == "thps3:bam" && !ini.get("Skater thps3:bam", "Deck"));
        ns::Found& bam = ns::table()[0];
        bam.there = true;
        bam.name = "Made Up";
        bam.deck_names.fill("Board");
        bam.styles = {"thps3:bam", "thps4:bam"};
        Choice c = from_ini(ini);
        c.styles_here[20] = bam.styles;
        CHECK(c.skater == 20 && c.absent.empty() && text(c, kSkater) == "SKATER  MADE UP" && text(c, kDeck) == "DECK  BOARD");
        CHECK(styles(c) == 2 && text(c, kStyle) == "STYLE  THPS3 A" && !off(c, kStyle) && roll(c, 1).look == 0);
        step(c, kStyle, 1);
        CHECK(text(c, kStyle) == "STYLE  THPS4 A" && roll(c, 1).style_ref == "thps4:bam");
        step(c, kDeck, -1);
        step(c, kTrucks, 1);
        to_ini(ini, c);
        CHECK(ini.get_int("Game", "QuickSkater", -1) == 2 && ini.get_int("Skater thps3:bam", "Deck", -1) == 7 && ini.get_int("Skater thps3:bam", "Trucks", -1) == 2 &&
              from_ini(ini).style_refs[20] == "thps4:bam" && ini.get_string("Arcade", "Decks") == thpsource2::per_skater_text(Choice{}.decks));
        step(c, kStyle, 1);
        CHECK(text(c, kStyle) == "STYLE  THPS3 A" && c.style_refs[20].empty());
        step(c, kSkater, 1);   // the last of the list: round to Tony Hawk
        CHECK(c.skater == 0);
        to_ini(ini, c);
        CHECK(ini.get_string("Game", "NewSkater") == "" && ini.get_int("Game", "QuickSkater", -1) == 0);
        step(c, kSkater, -1);
        CHECK(c.skater == 20);
        c.styles_here[20] = {"thps3:bam"};
        CHECK(off(c, kStyle) && text(c, kStyle) == "STYLE  THPS3 A");
        bam = {};
        CHECK(thpsource2::offered_skaters().back() == 19);
    }

    {   // RIDE and PAINT (plans golfcart.md C4)
        using opentony::runtime::ride::Ride;
        thpsource2::IniFile ini;   // an old file: the skater, a cream kart when it is chosen
        ini.set("Game", "QuickSkater", "3");
        ini.set("Arcade", "Trucks", "0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");
        Choice c = from_ini(ini);
        const Choice before = c;
        CHECK(ride_of(c) == Ride::kSkater && c.paint == 0 && text(c, kRide) == "RIDE  SKATER");
        CHECK((rows(c) == std::vector<Row>{kRide, kSkater, kStyle, kDeck, kTrucks, kMoves, kTime, kWeather}));
        step(c, kRide, 1);
        CHECK(ride_of(c) == Ride::kKart && text(c, kRide) == "RIDE  KART" && text(c, kPaint) == "PAINT  CREAM");
        CHECK((rows(c) == std::vector<Row>{kRide, kPaint, kTime, kWeather}));
        step(c, kPaint, 1);
        CHECK(text(c, kPaint) == "PAINT  RED");
        step(c, kPaint, -1);
        step(c, kPaint, -1);
        CHECK(text(c, kPaint) == "PAINT  BLACK");
        to_ini(ini, c);
        CHECK(ini.get_string("Arcade", "Ride") == "kart" && ini.get_string("Arcade", "KartPaint") == "black" && from_ini(ini) == c);
        CHECK(roll(c, 5).ride == Ride::kKart && roll(c, 5).paint == 7);
        Run run = roll(before, 5);   // a step waits in the run, the rest of it left alone
        run.time_of_day = 1;
        reroll(run, c, kRide, 9);
        CHECK(run.ride == Ride::kKart && run.paint == 7 && run.time_of_day == 1);
        step(c, kRide, -1);   // round either way; the skater and his things as they were
        CHECK(ride_of(c) == Ride::kSkater && c.skater == 3 && c.trucks == before.trucks && c.decks == before.decks && roll(c, 5) == roll(before, 5));
        for (const bool kart : {false, true}) {   // RANDOM leaves it alone
            Choice r;
            r.ride = kart ? "kart" : "skater";
            r.paint = 3;
            r.random_skater = r.random_time = r.random_weather = true;
            for (std::uint32_t k = 0; k < 500; ++k) {
                CHECK(roll(r, k * 7919u).ride == (kart ? Ride::kKart : Ride::kSkater) && roll(r, k * 7919u).paint == (kart ? 3 : 0));
            }
        }
        for (const char* word : {"bmx", "hovercraft"}) {   // a newer version's: the skater, the word kept
            ini.set("Arcade", "Ride", word);
            Choice n = from_ini(ini);
            CHECK(ride_of(n) == Ride::kSkater && rows(n).size() == 8 && text(n, kRide) == "RIDE  SKATER");
            step(n, kTime, 1);
            to_ini(ini, n);
            CHECK(ini.get_string("Arcade", "Ride") == word);
        }
        namespace rd = opentony::runtime::ride;
        CHECK(rd::has_mode(Ride::kKart, 0) && !rd::has_mode(Ride::kKart, 1) && !rd::has_mode(Ride::kKart, 5) && rd::has_mode(Ride::kSkater, 1));
    }

    if (failures == 0) {
        std::printf("arcade_settings_test: ok\n");
    }
    return failures == 0 ? 0 : 1;
}
