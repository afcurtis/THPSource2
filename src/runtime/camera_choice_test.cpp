// camera_choice.hpp: the camera a level starts on (a camera the views lack is Default close) and Remember last used camera (the choice becomes the next level's
// camera and goes to the host only with the host's callback set).

#include "camera_choice.hpp"

#include <cstdio>

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

namespace cc = opentony::runtime::camera_choice;

static int g_written = -1;
static int g_writes = 0;
static void record(int camera) {
    g_written = camera;
    ++g_writes;
}

int main() {
    {   // Extended (six views): every camera starts as it is
        for (int camera = 0; camera < 6; ++camera) {
            CHECK(cc::start(camera, 6) == camera);
        }
    }
    {   // Classic (the game's two): close and far as they are, High, Low, Wide and First person are Default close
        CHECK(cc::start(0, 2) == 0 && cc::start(1, 2) == 1);
        CHECK(cc::start(2, 2) == 0 && cc::start(3, 2) == 0 && cc::start(4, 2) == 0 && cc::start(5, 2) == 0);
    }
    {   // out of range (no OT_CAMERA: -1, a bad file): Default close
        CHECK(cc::start(-1, 6) == 0 && cc::start(6, 6) == 0 && cc::start(-1, 2) == 0 && cc::start(99, 2) == 0);
    }
    {   // remember off (no callback, the game's own): the choice changes nothing, every level starts on the default
        opentony::runtime::HostOptions host;
        host.camera_views = 6;
        host.default_camera = 1;
        cc::chosen(host, 4);
        CHECK(host.default_camera == 1 && g_writes == 0);
    }
    {   // remember on: the choice is the next level's camera and the host is told it
        opentony::runtime::HostOptions host;
        host.camera_views = 6;
        host.camera_chosen = record;
        cc::chosen(host, 5);
        CHECK(host.default_camera == 5 && g_written == 5 && g_writes == 1);
        cc::chosen(host, 0);
        CHECK(host.default_camera == 0 && g_written == 0 && g_writes == 2);
    }
    {   // remember on with Classic: the game's two, as the word gives them
        opentony::runtime::HostOptions host;
        host.camera_views = 2;
        host.camera_chosen = record;
        cc::chosen(host, 1);
        CHECK(host.default_camera == 1 && g_written == 1 && g_writes == 3);
    }

    if (g_failures == 0) {
        std::printf("camera_choice_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
