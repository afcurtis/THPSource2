// The right face button as Back in the menus (menu_back.hpp): menu against play, both settings, a press held over the change.
#include "menu_back.hpp"

#include <cstdio>

static int g_failures = 0;
#define CHECK(c)                                                     \
    do {                                                             \
        if (!(c)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_failures;                                            \
        }                                                            \
    } while (0)

int main() {
    using namespace opentony::kitdll;
    const auto is = [](const MenuBackStep& step, bool hide, bool back) { return step.hide == hide && step.back == back; };
    // where it is a menu: every screen of the shell, a level's statuses but play, the editor's menus
    CHECK(in_menu({1, 0, false}) && in_menu({0, 1, false}) && in_menu({0, 0x41, false}) && in_menu({0, 0xe, false}) && in_menu({2, 0, true}));
    CHECK(!in_menu({0, 0, false}) && !in_menu({0, 0, true}) && !in_menu({2, 0, false}) && !in_menu({2, 1, false}));
    CHECK(east_free(std::array<std::int32_t, 3>{1, 4, -1}) && !east_free(std::array<std::int32_t, 3>{2, 4, -1}));
    {   // a menu: Back as long as it is held there; play: the button's own
        MenuBack b;
        CHECK(is(b.poll(true, false, true, false), false, false));
        CHECK(is(b.poll(true, true, true, false), true, true) && is(b.poll(true, true, true, false), true, true) && is(b.poll(true, false, true, false), false, false));
        CHECK(is(b.poll(true, true, false, false), false, false) && is(b.poll(true, false, false, false), false, false));
    }
    {   // the original setting (or the button bound to something the menus use): never anything
        MenuBack b;
        CHECK(is(b.poll(false, true, true, false), false, false) && is(b.poll(false, true, false, false), false, false));
    }
    {   // held from play into a menu: no Back there; the next press is
        MenuBack b;
        CHECK(is(b.poll(true, true, false, false), false, false) && is(b.poll(true, true, true, false), false, false));
        CHECK(is(b.poll(true, false, true, false), false, false) && is(b.poll(true, true, true, false), true, true));
    }
    {   // the press that closes a menu: no grab, no grind, and no second Back should a menu come up while it is held; the next press grabs
        MenuBack b;
        CHECK(is(b.poll(true, true, true, false), true, true) && is(b.poll(true, true, false, false), true, false));
        CHECK(is(b.poll(true, true, true, false), true, false) && is(b.poll(true, true, false, false), true, false));
        CHECK(is(b.poll(true, false, false, false), false, false) && is(b.poll(true, true, false, false), false, false));
    }
    {   // a screen with a job for the button: that, and a Back held into it stays Back
        MenuBack b;
        CHECK(is(b.poll(true, true, true, true), false, false) && is(b.poll(true, true, true, false), false, false) && is(b.poll(true, false, true, true), false, false));
        CHECK(is(b.poll(true, true, true, false), true, true) && is(b.poll(true, true, true, true), true, true));
    }
    if (g_failures == 0) {
        std::printf("menu_back_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
