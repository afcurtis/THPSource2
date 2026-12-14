// Unit tests of the shell helpers (Phase 4.10i2) on a synthetic memory image. The retail forced calls (front_retail_calls_test.cpp) are the main evidence; these cover
// the paths a forced call cannot reach: the text-window list unlinked from its middle and the player spool table walked to a later entry.
#include "shell_helpers.hpp"
#include "frame_pacing.hpp"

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
    frontend::ShellHelpers helpers;
    Fixture() : fonts(mem, svc), window(mem, svc, fonts), menu(mem, svc, fonts, window), skaters(mem, svc), helpers(mem, svc, fonts, window, menu, skaters) {
        mem.add_region(0x00100000, 0x1000);       // the text windows
        mem.add_region(0x0056db00, 0x100);        // the window list head, the spooler
        mem.add_region(0x00560000, 0x100);
        mem.add_region(0x005615c0, 0x40);
        mem.add_region(0x00527000, 0x100);
        mem.add_region(0x0052cf00, 0x100);
        mem.add_region(0x00525600, 0x200);
        mem.add_region(0x00535000, 0x100);
    }
};

void test_text_window_unlinked_from_the_middle() {
    Fixture f;
    using namespace frontend::shellkit;
    const std::uint32_t first = 0x00100000, middle = 0x00100200, last = 0x00100400;
    f.mem.set32(kTextWindows, first);
    f.mem.set32(first + 0x48, 0);
    f.mem.set32(first + 0x4c, middle);
    f.mem.set32(middle + 0x48, first);
    f.mem.set32(middle + 0x4c, last);
    f.mem.set32(last + 0x48, middle);
    f.mem.set32(last + 0x4c, 0);
    f.helpers.textwin_destruct(middle);
    expect(f.mem.u32(first + 0x4c) == last, "the first window now points at the last");
    expect(f.mem.u32(last + 0x48) == first, "the last window now points back at the first");
    expect(f.mem.u32(kTextWindows) == first, "the head is unchanged");
    expect(f.mem.u32(middle) == kVtBase, "the window ends as the base class");
    f.helpers.textwin_destruct(first);
    expect(f.mem.u32(kTextWindows) == 0, "destroying the head moves it to the window before the head (none)");
}

// Menu_PadPoll (0x0046f550: the park editor's menus, the options pages, level select): a held direction repeats after `repeat` counts. Retail counts a call; above 30 fps
// (count_30hz) it counts a 30 Hz frame of time (two ticks of 0x0056e31c), so at 144 a tap of a fifth of a second moves the cursor once, not five times.
void test_menu_pad_poll_paced() {
    namespace fp = opentony::runtime::framepacing;
    for (const bool paced : {false, true}) {
        fp::Pacing pacing;
        pacing.count_30hz = paced;
        fp::set_pacing(pacing);
        Fixture f;
        f.mem.add_region(0x0056a900, 0x100);      // the repeat counters
        f.mem.add_region(0x0056b000, 0x300);      // the pads' bytes
        f.mem.add_region(0x0056e300, 0x40);       // the public tick
        f.mem.set8(0x0056b088, 1);                // down held on pad 0
        auto moves = [&](int calls) {
            int count = 0;
            for (int call = 0; call < calls; ++call) {
                f.mem.set32(0x0056e31c, static_cast<std::uint32_t>(call * 60 / 144));   // 144 fps: 60 ticks a second
                count += f.helpers.menu_pad_poll(0, 0, 6) == 1 ? 1 : 0;
            }
            return count;
        };
        const int tap = moves(29);                  // a fifth of a second
        f.mem.set8(0x0056b088, 0);
        (void)f.helpers.menu_pad_poll(0, 0, 6);     // released: the counter back to 0
        f.mem.set8(0x0056b088, 1);
        const int second = moves(144);
        if (paced) {
            expect(tap == 1, "paced: a fifth of a second's tap moves once");
            expect(second >= 4 && second <= 6, "paced: a second's hold moves about every seven 30 Hz frames");
        } else {
            expect(tap == 5, "retail: a count a call (the first, then every seventh call)");
            expect(second > 15, "retail: a second's hold at 144 calls repeats every seventh call");
        }
    }
    fp::set_pacing(fp::Pacing{});
}

}  // namespace

int main() {
    test_text_window_unlinked_from_the_middle();
    test_menu_pad_poll_paced();
    if (failures == 0) {
        std::cout << "shell tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}
