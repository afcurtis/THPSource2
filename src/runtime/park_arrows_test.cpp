// The park editor's set and piece arrows are clicked where a laid-out interface draws them (NetGame::pointer_frame, HostOptions::hud_pick_places), and through retail's fixed bars
// when nothing is laid out. The numbers are a 3840 x 2158 picture with a 4:3 2D layer and the HUD at 60%.
#include "host_options.hpp"
#include "net_game.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace opentony::runtime;
using namespace opentony::runtime::pcplatform;
using namespace opentony::runtime::pcplatform::net;

namespace {

struct Host final : ServiceHost {
    NetGame* net = nullptr;
    std::uint32_t pressed = 0;
    std::uint32_t call(const std::string& name, const std::vector<std::uint32_t>& args, const std::string&) override {
        if (name == "engine_004dbf90") {
            return net->hit_rect(args[0], args[1], args[2], args[3]);
        }
        if (name == "engine_004e4190") {
            pressed = args[0];
        }
        return 0;
    }
};

int g_failures = 0;

// a click at (fx, fy) of the whole picture: the pad buttons it presses
void click(const char* what, float fx, float fy, std::uint32_t expected) {
    RetailMemory memory;
    memory.add_region(0x006a1000, 0x1000);
    RetailServices services;
    NetGame net(memory, services);
    Host host;
    host.net = &net;
    services.attach(&host);
    const float middle = (fx - 0.5f) * 3840.0f / 2877.0f + 0.5f;   // the game's own pointer: held to the 4:3 middle
    const float held = middle < 0.0f ? 0.0f : (middle > 0.999f ? 0.999f : middle);
    host_options().pointer_fx = fx;
    memory.set32(kMouseX, static_cast<std::uint32_t>(held * 512.0f));
    memory.set32(kMouseY, static_cast<std::uint32_t>(fy * 240.0f));
    memory.set8(kMouseReleased, 1);
    (void)net.pointer_frame();
    if (host.pressed != expected) {
        std::printf("FAILED %s: pressed %u, expected %u\n", what, host.pressed, expected);
        ++g_failures;
    }
}

}  // namespace

int main() {
    HostOptions& options = host_options();
    constexpr float kLeft = 62.0f / 2576.0f, kRight = 2512.0f / 2576.0f;   // the arrows' middles in the picture
    constexpr float kUp = 86.0f / 1448.0f, kDown = 143.0f / 1448.0f;
    constexpr float kx = 2877.0f / 3840.0f * 0.6f;
    options.hud_pick_places[HostOptions::kParkSetPanel] = {0.0f, 0.0f, kx, 0.0f, 0.0f, 0.6f, 3840.0f, 2158.0f};
    options.hud_pick_places[HostOptions::kParkPiecePanel] = {3840.0f, 3840.0f, kx, 0.0f, 0.0f, 0.6f, 3840.0f, 2158.0f};
    click("set up", kLeft, kUp, 4);
    click("set down", kLeft, kDown, 1);
    click("piece up", kRight, kUp, 8);
    click("piece down", kRight, kDown, 2);
    click("where the bars were", 0.35f, 0.15f, 0);
    options.hud_pick_places.clear();
    click("retail set up", 0.2f, 0.1f, 4);
    click("retail set down", 0.2f, 0.17f, 1);
    click("retail piece up", 0.8f, 0.1f, 8);
    click("retail piece down", 0.8f, 0.17f, 2);
    options.pointer_fx = -1.0f;
    if (options.hud_pick_object != 0) {
        std::printf("FAILED: the picked object is left set\n");
        ++g_failures;
    }
    if (g_failures == 0) {
        std::printf("park arrows: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
