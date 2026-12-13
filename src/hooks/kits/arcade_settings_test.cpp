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
    CHECK(rows(c).size() == 4 && rows(c)[1] == kStyle && !off(c, kStyle));
    c.skater = 13;   // Custom Skater A: one, STYLE stays in place greyed
    CHECK(rows(c).size() == 4 && rows(c)[1] == kStyle && off(c, kStyle));
    c.skater = 1;
    c.random_skater = true;
    CHECK(rows(c).size() == 4 && off(c, kStyle));
    CHECK(text(c, kSkater) == "SKATER  RANDOM");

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

    // time: the seven (Sunset the default), then RANDOM; weather: the five (Clear the default), then RANDOM; both round
    c = Choice{};
    CHECK(c.time_of_day == 3 && c.weather == 4 && text(c, kTime) == "TIME  SUNSET" && text(c, kWeather) == "WEATHER  CLEAR");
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
    // the launcher's [Atmosphere] (Career's) is not Arcade's: no [Arcade] keys, Sunset and Clear
    CHECK(read.skater == 2 && read.look == 1 && read.time_of_day == 3 && read.weather == 4 && !read.random_skater && !read.random_time && !read.random_weather);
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
    to_ini(ini, changed);
    CHECK(from_ini(IniFile::parse(ini.text())) == changed);
    CHECK(ini.text().find("Autokick=3\r\n") != std::string::npos && ini.text().find("[Other]\r\nX=1\r\n") != std::string::npos);
    CHECK(from_ini(IniFile{}).skater == 0);   // a file with none: the launcher's defaults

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
        skaters.insert(r.skater);
        times.insert(r.time_of_day);
        weathers.insert(r.weather);
    }
    CHECK(skaters.size() == 19 && times.size() == 7 && weathers.size() == 4 && !weathers.count(0));

    if (failures == 0) {
        std::printf("arcade_settings_test: ok\n");
    }
    return failures == 0 ? 0 : 1;
}
