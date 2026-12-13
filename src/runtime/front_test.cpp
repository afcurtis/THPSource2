// Unit tests of the front end (Phase 4.10i) on a synthetic memory image. The retail forced calls (front_retail_calls_test.cpp) are the main evidence; these cover
// the paths a forced call cannot reach.
#include "front.hpp"
#include "host_options.hpp"

#include <iostream>

using namespace opentony::runtime;

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAILED: " << what << '\n';
        ++failures;
    }
}

struct Fixture {
    RetailMemory mem;
    RetailServices svc;
    frontend::FontTools fonts;
    frontend::WindowBase window;
    frontend::MenuToolkit menu;
    skater::SkaterManager skaters;
    frontend::FrontScreens front;
    Fixture() : fonts(mem, svc), window(mem, svc, fonts), menu(mem, svc, fonts, window), skaters(mem, svc), front(mem, svc, fonts, window, menu, skaters) {
        mem.add_region(0x00100000, 0x1000);       // the menu
        mem.add_region(0x00561b00, 0x200);
        mem.add_region(0x005616d0, 0x20);
        mem.add_region(0x00560000, 0x100);
        mem.add_region(0x00527000, 0x100);
        mem.add_region(0x0056e300, 0x40);
    }
};

void test_menu_entries_and_selection() {
    Fixture f;
    const std::uint32_t menu = 0x00100000;
    const char* first = "abc";
    const char* second = "def";
    for (int i = 0; i < 4; ++i) {
        f.mem.set8(0x00527010 + i, static_cast<std::uint8_t>(first[i]));
        f.mem.set8(0x00527020 + i, static_cast<std::uint8_t>(second[i]));
    }
    f.front.cmenu_new(menu, 0x100, 0, 0, 0x14f, 0x100, 0x16);
    f.front.cmenu_add_entry(menu, 0x00527010);
    f.front.cmenu_add_entry(menu, 0x00527020);
    expect(f.mem.u8(menu + 9) == 2, "two entries");
    expect(f.front.cmenu_find_entry(menu, 0x00527020) == 1, "find the second entry");
    f.front.cmenu_set_line(menu, 1);
    expect(f.front.cmenu_choice_is(menu, 0x00527020), "the current line is the second entry");
    expect(!f.front.cmenu_choice_is(menu, 0x00527010), "and not the first");
    f.front.cmenu_entry_off(menu, 0x00527010);
    expect(!f.front.cmenu_is_entry_on(menu, 0x00527010), "the first entry is hidden");
}

void test_status_change_is_logged_once() {
    Fixture f;
    f.mem.set32(0x00561bfc, 3);
    f.front.set_status(1, 3);
    expect(f.svc.calls().empty(), "no log for the same status");
    f.front.set_status(1, 4);
    expect(f.svc.calls().size() == 1 && f.svc.calls()[0].name == "printf_log", "a change is logged");
    expect(f.mem.u32(0x00561bfc) == 4, "the status is set");
}

// The pause menu's SOUND LEVELS screen (status 0x2f): the TRACK line's text. Retail: "SKIP TRACK: 3", or "SKIP TRACK: ---" with no disc tracks or the
// music level at 0. With the custom soundtrack on the line is just "SKIP TRACK" (the number would name the disc track a song replaced)
std::string sound_track_line(bool custom, std::int32_t tracks, std::int32_t music_level) {
    RetailMemory mem;
    RetailServices svc;
    frontend::FontTools fonts(mem, svc);
    frontend::WindowBase window(mem, svc, fonts);
    frontend::MenuToolkit menus(mem, svc, fonts, window);
    skater::SkaterManager skaters(mem, svc);
    frontend::FrontScreens front(mem, svc, fonts, window, menus, skaters);
    mem.add_region(0x00100000, 0x1000);    // the menu and the texts
    mem.add_region(0x00525000, 0xa000);    // the formats and the pointer cells of the texts
    mem.add_region(0x00533f00, 0x100);
    mem.add_region(0x00561600, 0x700);
    mem.add_region(0x0056a000, 0x1000);
    auto put = [&](std::uint32_t at, const char* text) {
        for (std::uint32_t i = 0; text[i] != 0; ++i) {
            mem.set8(at + i, static_cast<std::uint8_t>(text[i]));
        }
    };
    put(0x005256dc, "%s");
    put(0x0052a56c, "%s: %d");
    put(0x0052c6bc, "%s: ---");
    put(0x00100800, "SFX LEVEL");
    put(0x00100840, "MUSIC LEVEL");
    put(0x00100880, "SKIP TRACK");
    put(0x001008c0, "SELECT");
    mem.set32(0x0052e5cc, 0x00100800);
    mem.set32(0x0052e5d0, 0x00100840);
    mem.set32(0x0052e5d4, 0x00100880);
    mem.set32(0x0052e980, 0x001008c0);
    front.cmenu_new(0x00100000, 0x100, 0, 0, 0x14f, 0x100, 0x16);
    mem.set32(0x00561c3c, 0x00100000);     // the sound menu (no lines: only the buffers are read here)
    mem.set32(0x00561bfc, 0x2f);
    mem.set32(0x0056a2ec, static_cast<std::uint32_t>(music_level));
    svc.script("engine_004ac010", tracks);
    svc.script("engine_004ac010", tracks);
    host_options().custom_soundtrack = custom;
    front.display();
    host_options().custom_soundtrack = false;
    return mem.cstring(0x00561734, 0x40);
}

void test_sound_levels_track_line() {
    expect(sound_track_line(false, 3, 5) == "SKIP TRACK: 3", "the game's music: the track number");
    expect(sound_track_line(false, 0, 5) == "SKIP TRACK: ---", "no disc tracks: dashes");
    expect(sound_track_line(false, 3, 0) == "SKIP TRACK: ---", "music level 0: dashes");
    expect(sound_track_line(true, 3, 5) == "SKIP TRACK", "the custom soundtrack: the label alone");
    expect(sound_track_line(true, 0, 0) == "SKIP TRACK", "the custom soundtrack, music level 0: the label alone");
}

}  // namespace

int main() {
    test_menu_entries_and_selection();
    test_status_change_is_logged_once();
    test_sound_levels_track_line();
    if (failures == 0) {
        std::cout << "front tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}
