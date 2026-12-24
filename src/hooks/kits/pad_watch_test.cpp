// A controller that goes away in play (pad_watch.hpp).
#include "pad_watch.hpp"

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
    using opentony::kitdll::PadWatch;
    {   // never a controller, and one that comes: nothing
        PadWatch w;
        CHECK(!w.poll(false, false, true) && !w.poll(false, true, true) && !w.poll(true, false, true) && !w.poll(true, false, true));
        CHECK(w.poll(false, false, true));                                      // it goes: once
        CHECK(!w.poll(false, false, true) && !w.poll(true, false, true));       // and coming back does nothing
        CHECK(w.poll(false, true, true));                                       // (what the keyboard says without a controller is not asked)
    }
    {   // gone in a menu, a replay or a load: not then, and not when play goes on
        PadWatch w;
        CHECK(!w.poll(true, false, false) && !w.poll(false, false, false) && !w.poll(false, false, true));
    }
    {   // the player is on the keyboard; then takes the controller up
        PadWatch w;
        CHECK(!w.poll(true, true, true) && !w.poll(false, true, true));
        CHECK(!w.poll(true, true, true) && !w.poll(true, false, true) && w.poll(false, false, true));
    }
    if (g_failures == 0) {
        std::printf("pad_watch_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
