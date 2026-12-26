// Arcade Mode's Settings (arcade_settings.hpp, plans ArcadeMode.md A4): the rows, the steps round through RANDOM, the INI round trip that leaves every other line
// alone, and the rolls of a level pick.
#include "arcade_settings.hpp"
#include "standalone_userdata.hpp"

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
    CHECK(rows(c).size() == 5 && rows(c)[2] == kStyle && !off(c, kStyle));
    c.skater = 13;   // Custom Skater A: one, STYLE stays in place greyed
    CHECK(rows(c).size() == 5 && rows(c)[2] == kStyle && off(c, kStyle));
    c.skater = 1;
    c.random_skater = true;
    CHECK(rows(c).size() == 5 && off(c, kStyle));
    CHECK(text(c, kSkater) == "SKATER  RANDOM");
    // the deck and trucks (the launcher's): each skater rides its own, or the deck named or drawn
    c = Choice{};
    c.decks[1] = 1;
    c.trucks[0] = 2;
    {
        Choice d;
        d.refs[0] = "thps3:s2dbi01a";
        d.decks[0] = 2;
        CHECK(roll(d, 1).deck_ref == "thps3:s2dbi01a" && roll(d, 1).deck == 2);
        d.drawn = "thps1:b1hawk01";   // the launcher's Shuffle: over every skater's
        d.random_skater = true;
        CHECK(roll(d, 7).deck_ref == "thps1:b1hawk01");
    }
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
    c.skater = 19;   // the custom ones after the secret ones
    step(c, kSkater, 1);
    CHECK(c.skater == 13 && !c.random_skater);
    c.skater = 19;
    c.look = 3;
    c.picked_look = 3;
    CHECK(text(c, kSkater) == "SKATER  SPIDER-MAN" && text(c, kStyle) == "STYLE  D");
    for (int k = 0; k < 4; ++k) {   // the three custom ones, then round
        step(c, kSkater, 1);
    }
    CHECK(!c.random_skater && c.skater == 0 && c.look == thpsource2::skater_style_count(0) - 1 && c.look <= 3);   // Tony Hawk, the first of THPS2's order
    for (int k = 0; k < 4; ++k) {
        step(c, kSkater, -1);
    }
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
    changed.random_style = true;
    to_ini(ini, changed);
    CHECK(ini.text().find("Decks=") == std::string::npos && ini.text().find("Trucks=") == std::string::npos);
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

    {   // the deck, trucks and moves are the launcher's: the game reads them and writes none of their keys (2026-12-23)
        IniFile ini = IniFile::parse("[Game]\nMoves=match\n[Arcade]\nDecks=3\nTrucks=2\n[Skater thps3:bam]\nDeck=4\nTrucks=0\n");
        Choice d = from_ini(ini);
        CHECK(d.moves == opentony::runtime::moves::Choice::match && d.decks[0] == 3 && d.trucks[0] == 2 && d.decks[20] == 4);
        d.moves = opentony::runtime::moves::Choice::thps1;
        d.decks.fill(1);
        d.trucks.fill(1);
        to_ini(ini, d);
        CHECK(ini.get_string("Game", "Moves") == "match" && ini.get_string("Arcade", "Decks") == "3" &&
              ini.get_string("Arcade", "Trucks") == "2" && ini.get_int("Skater thps3:bam", "Deck", -1) == 4 && ini.get_int("Skater thps3:bam", "Trucks", -1) == 0);
        CHECK(from_ini(IniFile::parse("")).moves == opentony::runtime::moves::Choice::match);
    }

    {   // a level pick: another level changes the Shuffle skater and style, the same one keeps them (2026-12-23)
        for (int mode = 0; mode < 4; ++mode) {
            Choice d;
            d.random_skater = (mode & 1) != 0;
            d.random_style = (mode & 2) != 0;
            d.styles_here[0] = {"thps1:hawk", "thps3:hawk2"};
            d.style_refs[0] = "thps3:hawk2";
            const auto style = [](const Run& r) { return r.style_ref.empty() ? std::to_string(r.look) : r.style_ref; };
            Run at = roll(d, 3);
            for (std::uint32_t k = 0; k < 2000; ++k) {
                const Run same = pick(d, at, false, k * 7919u);
                CHECK(same.skater == at.skater && style(same) == style(at) && same.deck == at.deck && same.truck == at.truck);
                const Run moved = pick(d, at, true, k * 104729u);
                CHECK((moved.skater != at.skater) == d.random_skater);
                if (!d.random_style) {
                    CHECK(style(moved) == (moved.skater == 0 ? "thps3:hawk2" : "0"));
                } else if (!d.random_skater) {
                    CHECK(style(moved) != style(at));
                }
                at = moved;
            }
        }
        Choice one;   // a skater with one style keeps it
        one.skater = 13;
        one.random_style = true;
        CHECK(pick(one, roll(one, 1), true, 5).look == 0);
    }

    {   // the launcher's style Shuffle: RANDOM, any of the skater's styles each pick, kept over a skater step; a step of the row leaves it on the file's style
        Choice d = from_ini(IniFile::parse("[Arcade]\nShuffleStyle=1\n"));
        d.styles_here[0] = {"thps1:hawk", "thps3:hawk2"};
        CHECK(d.random_style && text(d, kStyle) == "STYLE  RANDOM");
        std::set<std::string> seen;
        for (std::uint32_t k = 0; k < 500; ++k) {
            const Run r = roll(d, k * 7919u);
            CHECK(r.skater == 0);
            seen.insert(r.style_ref.empty() ? std::to_string(r.look) : r.style_ref);
        }
        CHECK(seen.size() == 5);
        step(d, kSkater, 1);
        CHECK(d.random_style);
        step(d, kSkater, -1);
        IniFile ini;
        to_ini(ini, d);
        CHECK(from_ini(ini).random_style);
        step(d, kStyle, 1);
        CHECK(!d.random_style && text(d, kStyle) == "STYLE  THPS2 A" && roll(d, 3).look == 0 && roll(d, 3).style_ref.empty());
    }

    {   // the styles of other games (plans PSXAssets.md A4): after THPS2's, the skater's own only, remembered by skater
        Choice d;
        d.styles_here[0] = {"thps1:hawk", "thps3:hawk2"};
        d.styles_here[2] = {"thps3:cab"};
        CHECK(text(d, kStyle) == "STYLE  THPS2 A" && styles(d) == 5);
        d.look = 2;
        step(d, kStyle, 1);   // by game: THPS1 A, THPS2 A B C, THPS3 A
        CHECK(text(d, kStyle) == "STYLE  THPS3 A");
        step(d, kStyle, 1);
        CHECK(text(d, kStyle) == "STYLE  THPS1 A" && roll(d, 1).style_ref == "thps1:hawk" && roll(d, 1).look == 2);
        step(d, kStyle, 1);
        CHECK(text(d, kStyle) == "STYLE  THPS2 A" && d.look == 0);
        step(d, kStyle, -1);
        step(d, kStyle, -1);
        CHECK(text(d, kStyle) == "STYLE  THPS3 A" && d.style_refs[0] == "thps3:hawk2");
        step(d, kSkater, 1);
        step(d, kSkater, 1);   // Steve Caballero, the third
        CHECK(d.skater == 2 && text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0 && roll(d, 1).style_ref.empty() && styles(d) == thpsource2::skater_style_count(2) + 1);
        d.style_refs[2] = "thps3:hawk2";   // another skater's model: Steve's own is worn
        CHECK(roll(d, 1).style_ref.empty() && text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0);
        step(d, kSkater, -1);
        step(d, kSkater, -1);
        CHECK(text(d, kStyle) == "STYLE  THPS3 A");
        d.styles_here[0] = {"thps1:hawk"};   // the disc removed: his own worn, the choice kept
        CHECK(text(d, kStyle).rfind("STYLE  THPS2 ", 0) == 0 && roll(d, 1).style_ref.empty() && d.style_refs[0] == "thps3:hawk2");
        d.random_skater = d.random_style = true;   // RANDOM draws only the drawn skater's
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
        CHECK(c.skater == 20 && c.absent.empty() && text(c, kSkater) == "SKATER  MADE UP");
        CHECK(styles(c) == 2 && text(c, kStyle) == "STYLE  THPS3 A" && !off(c, kStyle) && roll(c, 1).look == 0);
        step(c, kStyle, 1);
        CHECK(text(c, kStyle) == "STYLE  THPS4 A" && roll(c, 1).style_ref == "thps4:bam");
        to_ini(ini, c);
        CHECK(ini.get_int("Game", "QuickSkater", -1) == 2 && from_ini(ini).style_refs[20] == "thps4:bam");
        step(c, kStyle, 1);
        CHECK(text(c, kStyle) == "STYLE  THPS3 A" && c.style_refs[20].empty());
        step(c, kSkater, 1);   // the bonus skaters after Bam
        CHECK(c.skater == 17);
        to_ini(ini, c);
        CHECK(ini.get_string("Game", "NewSkater") == "" && ini.get_int("Game", "QuickSkater", -1) == 17);
        step(c, kSkater, -1);
        CHECK(c.skater == 20);
        c.styles_here[20] = {"thps3:bam"};
        CHECK(off(c, kStyle) && text(c, kStyle) == "STYLE  THPS3 A");
        bam = {};
        CHECK(thpsource2::offered_skaters().back() == 15);
    }

    {   // RIDE and PAINT (plans golfcart.md C4)
        using opentony::runtime::ride::Ride;
        thpsource2::IniFile ini;   // an old file: the skater, a cream kart when it is chosen
        ini.set("Game", "QuickSkater", "3");
        ini.set("Arcade", "Trucks", "0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");
        Choice c = from_ini(ini);
        const Choice before = c;
        CHECK(ride_of(c) == Ride::kSkater && c.paint == 0 && text(c, kRide) == "RIDE  SKATER");
        CHECK((rows(c) == std::vector<Row>{kRide, kSkater, kStyle, kTime, kWeather}));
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
            CHECK(ride_of(n) == Ride::kSkater && rows(n).size() == 5 && text(n, kRide) == "RIDE  SKATER");
            step(n, kTime, 1);
            to_ini(ini, n);
            CHECK(ini.get_string("Arcade", "Ride") == word);
        }
        namespace rd = opentony::runtime::ride;
        CHECK(rd::has_mode(Ride::kKart, 0) && !rd::has_mode(Ride::kKart, 1) && !rd::has_mode(Ride::kKart, 5) && rd::has_mode(Ride::kSkater, 1));
    }

#ifndef _WIN32
    {   // the player's saves are read-only in Arcade too, which the launcher starts with OT_QUICK_START empty; Classic Mode writes them
        const auto locked = [](const char* quick, const char* mode, const char* path) {
            setenv("OT_QUICK_START", quick, 1);
            setenv("OT_ARCADE", mode, 1);
            return opentony::kitdll::user_file_locked(path);
        };
        CHECK(locked("", "1", "/x/A.SAV") && locked("", "1", "/x/A.PRK") && locked("3,0", "", "/x/A.SAV") && locked("3,0", "1", "/x/A.SAV"));
        CHECK(!locked("", "", "/x/A.SAV") && !locked("", "0", "/x/A.SAV") && !locked("", "1", "/x/TH2_OPT.CFG"));
    }
#endif

    if (failures == 0) {
        std::printf("arcade_settings_test: ok\n");
    }
    return failures == 0 ? 0 : 1;
}
