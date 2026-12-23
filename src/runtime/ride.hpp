// What the player rides in Arcade's Free Skate (plans golfcart.md, Hoffman.md): one value, and in one place what each ride changes. The runtime asks these questions, not "is it the kart".
// Off (the skater, or no model loaded) every answer is retail's.
#pragma once

#include <cstddef>
#include <cstdint>

namespace opentony::runtime::ride {

enum class Ride : std::uint8_t { kSkater = 0, kKart = 1 };   // (BMX to come)

// One poll of the controls as a ride reads them (standalone_ride.cpp): analog from the HAL's pad, the rest from the game's own bindings
struct Controls {
    float throttle = 0.0f, brake = 0.0f;   // 0..1
    float steer = 0.0f;                    // -1 left .. 1 right
    float pitch = 0.0f;                    // -1 up .. 1 down
    bool cross = false, square = false, circle = false, triangle = false, r1 = false;
};

struct State {
    Ride chosen = Ride::kSkater;                 // OT_RIDE
    const char* (*model_file)(Ride) = nullptr;   // the ride's model, made ready under a name of its own (no extension), or null: the skater stays
    std::uint32_t region = 0xff;                 // the model's region in this level, 0xff for none (front_load.cpp)
    Controls controls;
    // the texture pack's questions about the ride's recoloured textures (OtHalSdlVideoOptions pack_original, pack_recolour)
    int (*pack_original)(std::int32_t width, std::int32_t height, const void* pixels, void* original) = nullptr;
    void (*pack_recolour)(int which, std::uint32_t* pixels, std::size_t count) = nullptr;
    std::uint8_t paint = 0;                      // OT_KART_PAINT: kart_model.hpp's Paint
    bool start_given = false;                    // OT_RIDE_AT=x,y,z,degrees, for tests: a level's start is there (0 degrees: towards -z)
    float start[4] = {};
    int trace = 0;                               // OT_RIDE_TRACE: 1 the ride's place and speed, a line each 30 Hz frame; 2 also where each frame draws it
};
inline State& state() {
    static State value;
    return value;
}

// A host simulation moves the player: the skater is carried along hidden, and his physics, tricks, bails and pick-ups are off
[[nodiscard]] inline bool drives() { return state().chosen == Ride::kKart && state().region != 0xff; }

}  // namespace opentony::runtime::ride
