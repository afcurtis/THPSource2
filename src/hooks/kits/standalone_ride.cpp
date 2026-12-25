// See standalone_ride.hpp.
#include "standalone_ride.hpp"

#include "kit_bridge.hpp"
#include "standalone_files.hpp"
#include "standalone_options.hpp"
#include "standalone_split.hpp"
#include "../../runtime/free_look.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/kart_model.hpp"
#include "../../runtime/ride.hpp"
#include "guest_arena.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace ride = runtime::ride;

constexpr std::uint32_t kPaused = 0x00561c04;       // the world is frozen (the pause and end menus)
constexpr const char* kKartFile = "ot_kart";        // a name of its own: School II's traffic cart is "c_kart" and has its own region

// The cart made from the disc's file, and in which paint
runtime::kart::model::Made g_cart;
runtime::kart::model::Paint g_paint = runtime::kart::model::Paint::kCream;

// The ride's model under its own name; null (the skater stays) when the game's data has none
const char* model_file(ride::Ride chosen) {
    const GameOptions& o = game_options();
    if (chosen != ride::Ride::kKart || o.quick_level < 0 || !ride::has_mode(chosen, static_cast<int>(o.quick_mode))) {
        return nullptr;   // (the original game's menus, or a mode the kart is not for: the skater)
    }
    static bool made = false;
    const auto paint = static_cast<runtime::kart::model::Paint>(ride::state().paint);
    if (!made || paint != g_paint) {
        std::vector<std::uint8_t> bytes;
        if (!read_data_file("data/c_kart.psx", bytes) && !read_data_file("c_kart.psx", bytes)) {
            std::printf("ride: the game's data has no c_kart.psx; the skater stays\n");
            std::fflush(stdout);
            return nullptr;
        }
        g_paint = paint;
        g_cart = runtime::kart::model::make(bytes, paint);
        if (g_cart.ok) {
            std::printf("ride: the cart made, %s, %u bytes\n", runtime::kart::model::kPaintNames[static_cast<int>(paint)], static_cast<unsigned>(g_cart.bytes.size()));
            bytes = g_cart.bytes;
        } else {
            std::printf("ride: c_kart.psx is drawn as it is (%s)\n", g_cart.why.c_str());   // a mod's own cart
        }
        std::fflush(stdout);
        provide_file(std::string(kKartFile) + ".psx", std::move(bytes));
        made = true;
    }
    return kKartFile;
}

// The texture pack: the paint over the upscaled picture of the original
int pack_original(std::int32_t width, std::int32_t height, const void* pixels, void* original) {
    if (g_cart.recoloured.empty()) {
        return -1;
    }
    return runtime::kart::model::original_texels(g_cart.recoloured, static_cast<const std::uint16_t*>(pixels), static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
                                                 static_cast<std::uint16_t*>(original));
}

void pack_recolour(int which, std::uint32_t* pixels, std::size_t count) {
    if (which >= 0 && static_cast<std::size_t>(which) < g_cart.recoloured.size()) {
        runtime::kart::model::recolour_picture(g_cart.recoloured[static_cast<std::size_t>(which)], g_paint, pixels, count);
    }
}

// A stick's axis as -1..1: a small dead zone, then finer near the middle
float stick(std::int16_t axis) {
    constexpr float kDead = 0.14f;
    const float v = std::clamp(static_cast<float>(axis) / 32767.0f, -1.0f, 1.0f);
    const float m = std::fabs(v);
    if (m <= kDead) {
        return 0.0f;
    }
    const float past = std::min((m - kDead) / (0.96f - kDead), 1.0f);
    const float curved = 0.55f * past + 0.45f * past * past;
    return v < 0.0f ? -curved : curved;
}
float trigger(std::int16_t axis) {
    constexpr float kDead = 0.06f;
    const float v = std::clamp(static_cast<float>(axis) / 32767.0f, 0.0f, 1.0f);
    return v <= kDead ? 0.0f : std::min((v - kDead) / (0.96f - kDead), 1.0f);
}

}  // namespace

void choose_ride(ride::Ride ride, int paint) {
    ride::State& state = ride::state();
    if (state.chosen == ride && state.paint == paint) {
        return;
    }
    state.chosen = ride;
    state.paint = static_cast<std::uint8_t>(paint);
    if (ride != ride::Ride::kSkater) {
        state.model_file = model_file;   // (stays: with the skater chosen again the next level has no model)
        state.pack_original = pack_original;
        state.pack_recolour = pack_recolour;
    }
    std::printf("options: ride %s%s%s\n", ride::kRideNames[static_cast<std::size_t>(ride)], ride == ride::Ride::kKart ? ", " : "",
                ride == ride::Ride::kKart ? runtime::kart::model::kPaintNames[paint] : "");
    std::fflush(stdout);
}

void read_ride_options() {
    const char* trace = std::getenv("OT_RIDE_TRACE");
    ride::state().trace = trace != nullptr ? std::atoi(trace) : 0;
    const char* units = std::getenv("OT_SPEED_UNITS");
    ride::state().metric = units != nullptr && std::strcmp(units, "metric") == 0;
    const char* chosen = std::getenv("OT_RIDE");
    if (chosen == nullptr || *chosen == '\0' || std::strcmp(chosen, "skater") == 0) {
        return;
    }
    if (std::strcmp(chosen, "kart") != 0) {
        std::printf("options: OT_RIDE '%s' is not skater or kart; the skater\n", chosen);
        std::fflush(stdout);
        return;
    }
    if (split_options().active) {
        return;   // one player's ride only
    }
    ride::State& state = ride::state();
    const char* at = std::getenv("OT_RIDE_AT");
    state.start_given = at != nullptr && std::sscanf(at, "%f,%f,%f,%f", &state.start[0], &state.start[1], &state.start[2], &state.start[3]) == 4;
    choose_ride(ride::Ride::kKart, static_cast<int>(runtime::kart::model::paint_named(std::getenv("OT_KART_PAINT"))));
}

void ride_each_poll(std::uint32_t mask, const OtHalGamepadState& pad) {
    ride::State& state = ride::state();
    if (state.chosen == ride::Ride::kSkater) {
        return;
    }
    // Under a menu, and until what was pressed there is let go, the ride sees nothing: the press that chose Continue is no hop
    static bool wait_release = true;
    const runtime::HostOptions& host = runtime::host_options();
    constexpr std::uint32_t kActs = OT_PAD_TRIANGLE | OT_PAD_CIRCLE | OT_PAD_CROSS | OT_PAD_SQUARE | OT_PAD_R1;
    if (*arena::host<const volatile std::uint32_t>(kPaused) != 0 || host.arcade_pad_kept) {
        wait_release = true;
        state.controls = {};
        state.menu_came = true;
        ride_sounds(true);
        return;
    }
    wait_release = wait_release && (mask & kActs) != 0;
    const std::uint32_t acts = wait_release ? 0 : mask;

    ride::Controls c;
    const bool connected = pad.connected != 0;
    const float x = connected ? stick(pad.axes[OT_GAMEPAD_LEFT_X]) : 0.0f;
    const float y = connected ? stick(pad.axes[OT_GAMEPAD_LEFT_Y]) : 0.0f;
    const auto held = [&](std::uint32_t bit) { return (mask & bit) != 0 ? 1.0f : 0.0f; };
    // the stick as far as it is pushed; the d-pad and the keys all the way (a stick past the game's own dead zone sets the same bits: it goes first)
    c.steer = x != 0.0f ? x : held(OT_PAD_RIGHT) - held(OT_PAD_LEFT);
    c.pitch = y != 0.0f ? y : held(OT_PAD_DOWN) - held(OT_PAD_UP);
    c.throttle = connected ? trigger(pad.axes[OT_GAMEPAD_RIGHT_TRIGGER]) : 0.0f;
    c.brake = connected ? trigger(pad.axes[OT_GAMEPAD_LEFT_TRIGGER]) : 0.0f;
    // up and down drive on the keyboard; on a pad they only tip the ride in the air
    const bool pad_up = connected && ((pad.buttons & OT_GAMEPAD_DPAD_UP) != 0 || pad.axes[OT_GAMEPAD_LEFT_Y] < -4000);
    const bool pad_down = connected && ((pad.buttons & OT_GAMEPAD_DPAD_DOWN) != 0 || pad.axes[OT_GAMEPAD_LEFT_Y] > 4000);
    if (((mask & OT_PAD_UP) != 0 && !pad_up) || (c.throttle == 0.0f && (mask & OT_PAD_R2) != 0)) {
        c.throttle = 1.0f;
    }
    if (((mask & OT_PAD_DOWN) != 0 && !pad_down) || (c.brake == 0.0f && (mask & OT_PAD_L2) != 0)) {
        c.brake = 1.0f;
    }
    c.cross = (acts & OT_PAD_CROSS) != 0;
    c.square = (acts & OT_PAD_SQUARE) != 0;
    c.circle = (acts & OT_PAD_CIRCLE) != 0;
    c.triangle = (acts & OT_PAD_TRIANGLE) != 0;
    c.r1 = (acts & OT_PAD_R1) != 0;
    if (connected) {
        const runtime::freelook::Config& look = runtime::freelook::state().config;   // (the launcher's Camera stick: its inverted axes count, its switch does not)
        c.look_x = stick(pad.axes[OT_GAMEPAD_RIGHT_X]) * (look.invert_x ? -1.0f : 1.0f);
        c.look_y = stick(pad.axes[OT_GAMEPAD_RIGHT_Y]) * (look.invert_y ? -1.0f : 1.0f);
    }
    state.controls = c;
    ride_sounds(false);
}

}  // namespace opentony::kitdll
