// What the golf cart leaves on the level (plans golfcart.md C2): tyre marks, smoke and dust, its shadow, and the glow of its brake lights, as see-through triangles for the video. Engine-free;
// the cart's glue (kart_play.cpp) advances it in the game's time and DrawKit::ride_pass draws it. Nothing of the game's memory is read or written.
#pragma once

#include "../hal/video.h"
#include "kart_physics.hpp"
#include "weather.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace opentony::runtime::kart {

inline constexpr double kMarkSeconds = 10.0;      // a mark at its full strength
inline constexpr double kMarkFade = 2.5;          // then gone in this
inline constexpr std::size_t kMostMarks = 600;    // pieces of about 14 units, the oldest given up first
inline constexpr std::size_t kMostPuffs = 90;

// The level's kinds of surface that give dust and not smoke (the game's landing dust: bit_dust.cpp)
[[nodiscard]] inline bool loose_ground(std::uint32_t kind) { return kind == 3 || kind == 6 || kind == 0xe; }

struct ShadowPoint {
    Vec at;
    double dark = -1.0;       // below 0: no ground there
};
inline constexpr int kShadowAcross = 5, kShadowAlong = 5;
using Shadow = std::array<ShadowPoint, kShadowAcross * kShadowAlong>;

struct Look {
    weather::Camera camera;
    std::function<double(double)> clear;   // by the projection scale (focal / depth): 1 no fog .. 0 all fog
    double light = 1.0;                    // the day's and the place's light on the smoke
    double shadow = 1.0;                   // how strong shadows are now
};
struct Triangles {
    std::vector<OtHalVertex> blended;      // flat on the ground: the shadow, then the marks
    std::vector<OtHalVertex> soft;         // smoke
    std::vector<OtHalVertex> added;        // the lights' glow
};

class Marks {
public:
    void clear() { *this = Marks{}; }
    // `seconds` of the game's time after the cart was advanced by them
    void advance(double seconds, const Kart& cart);
    void set_shadow(const Shadow& shadow) { shadow_ = shadow; }
    void set_glow(const Vec& left, const Vec& right, const Vec& back, double strength);
    void build(const Look& look, Triangles& out) const;

    [[nodiscard]] std::size_t marks() const { return marks_.size(); }
    [[nodiscard]] std::size_t puffs() const { return puffs_.size(); }

private:
    struct Mark {
        Vec a0, a1, b0, b1;           // its start's and its end's two edges
        float dark0 = 0.0f, dark1 = 0.0f;
        double born = 0.0;
        bool loose = false;
    };
    struct Puff {
        Vec at, speed;
        double age = 0.0, life = 1.0, size = 10.0, thick = 0.3;
        bool loose = false;
    };
    struct Track {
        bool on = false;
        Vec at, e0, e1;
        bool edges = false;
        float dark = 0.0f;
    };
    double draw() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<double>(seed_ >> 8) / 16777216.0;
    }
    std::vector<Mark> marks_;
    std::size_t next_ = 0;
    std::vector<Puff> puffs_;
    std::array<Track, kWheels> tracks_{};
    std::array<double, kWheels> owed_{};
    Shadow shadow_{};
    Vec glow_[2], glow_back_{0, 0, 1};
    double glow_strength_ = 0.0;
    double now_ = 0.0;
    std::uint32_t seed_ = 0x2f6e2b1u;
};

}  // namespace opentony::runtime::kart
