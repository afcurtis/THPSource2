// What the player rides in Arcade's Free Skate (plans golfcart.md, Hoffman.md): one value, and in one place what each ride changes. The runtime asks these questions, not "is it the kart".
// Off (the skater, or no model loaded) every answer is retail's.
#pragma once

#include <cstddef>
#include <cstdint>

namespace opentony::runtime::ride {

enum class Ride : std::uint8_t { kSkater = 0, kKart = 1 };   // (BMX to come)
inline constexpr int kRides = 2;
inline constexpr const char* kRideNames[kRides] = {"skater", "kart"};   // OT_RIDE, [Arcade] Ride; any other word there is the skater

// Which of Arcade's modes (arcade_lists.hpp: 0 the free skate) a ride is for; the menu greys the others
[[nodiscard]] constexpr bool has_mode(Ride ride, int mode) { return ride != Ride::kKart || mode == 0; }


// One poll of the controls as a ride reads them (standalone_ride.cpp): analog from the HAL's pad, the rest from the game's own bindings
struct Controls {
    float throttle = 0.0f, brake = 0.0f;   // 0..1
    float steer = 0.0f;                    // -1 left .. 1 right
    float pitch = 0.0f;                    // -1 up .. 1 down
    float look_x = 0.0f, look_y = 0.0f;    // the right stick, -1 left and up .. 1 right and down
    bool cross = false, square = false, circle = false, triangle = false, r1 = false;
};

// What a ride sounds like now, written each frame it moves and played by the host on every level, whatever that level's own sound bank holds (standalone_audio.cpp ride_sounds). A frame
// that does not come (a pause, a menu, a level's end) is silence.
struct Sounds {
    std::uint32_t frame = 0;               // counts up each time it is written
    float engine = 0.0f;                   // the loop's volume, 0..1
    float engine_rate = 1.0f;              // and its speed, 1 as recorded
    float skid = 0.0f, skid_rate = 1.0f;   // tyres on hard ground
    float dirt = 0.0f;                     // and on loose ground
    std::uint32_t beeps = 0;               // how often the horn was pressed: its two beeps in turn
    std::uint32_t crashes = 0;             // how often it hit something, and how hard the last time, 0..1
    float crash = 0.0f;
};

struct State {
    Ride chosen = Ride::kSkater;                 // Arcade's Settings ([Arcade] Ride), or OT_RIDE: for the levels loaded from now on
    const char* (*model_file)(Ride) = nullptr;   // the ride's model, made ready under a name of its own (no extension), or null: the skater stays
    std::uint32_t region = 0xff;                 // the model's region in this level, 0xff for none (front_load.cpp)
    Controls controls;
    bool menu_came = false;                // a menu took the buttons: what was held is not let go of by the player (the ride clears it)
    Sounds sounds;
    // the texture pack's questions about the ride's recoloured textures (OtHalSdlVideoOptions pack_original, pack_recolour)
    int (*pack_original)(std::int32_t width, std::int32_t height, const void* pixels, void* original) = nullptr;
    void (*pack_recolour)(int which, std::uint32_t* pixels, std::size_t count) = nullptr;
    std::uint8_t paint = 0;                      // [Arcade] KartPaint, or OT_KART_PAINT: kart_model.hpp's Paint
    bool start_given = false;                    // OT_RIDE_AT=x,y,z,degrees, for tests: a level's start is there (0 degrees: towards -z)
    float start[4] = {};
    bool metric = false;                         // OT_SPEED_UNITS=metric: the speedometer in km/h, else mph
    int trace = 0;                               // OT_RIDE_TRACE: -1 what it costs, a line each 10 s of play; 1 the ride's place and speed, a line each 30 Hz frame; 2 also where each frame draws it
};
inline State& state() {
    static State value;
    return value;
}

// A host simulation moves the player: the skater is carried along hidden, and his physics, tricks, bails and pick-ups are off
[[nodiscard]] inline bool drives() { return state().chosen == Ride::kKart && state().region != 0xff; }

// The parts of a skater's HUD (HostOptions::HudPart) a ride has no use for: the score, the clock, the switch icon, the tricks, the balance. Its speedometer is drawn where the score is
[[nodiscard]] inline bool own_hud() { return drives(); }

// What is done on the ride counts: scores, the free skate's card, stats, gaps. Not with the kart
[[nodiscard]] inline bool records() { return !drives(); }

}  // namespace opentony::runtime::ride
