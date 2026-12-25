// The golf cart's own model file (plans golfcart.md C2), made at run time from the bytes of the player's C_KART.PSX: the same cart in parts that move, with round wheels, wheel wells, a closed
// underside, brake lights and a paint. Engine-free: bytes in, bytes out; kart_play.cpp draws the parts, standalone_ride.cpp reads the disc's file and serves the made one.
#pragma once

#include "kart_physics.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace opentony::runtime::kart::model {

enum class Paint : std::uint8_t { kCream = 0, kRed, kBlue, kGreen, kYellow, kOrange, kPink, kBlack };
inline constexpr int kPaints = 8;
inline constexpr const char* kPaintNames[kPaints] = {"cream", "red", "blue", "green", "yellow", "orange", "pink", "black"};

// The made file's models, in this order; a file with fewer than kBody + 1 models is the plain cart (one model: everything)
enum Part : int {
    kWheel = 0,       // about its own centre, the axle along x, the hubcap towards +x
    kSteering,        // about its own centre
    kDriver,          // in the cart's axes; its vertices are moved each frame (driver_vertex)
    kBrakeLights,     // drawn while braking, at full brightness
    kBody             // the first of one or more
};

inline constexpr double kWheelX = 60.0;                       // where a wheel is drawn (to its middle)
inline constexpr double kWheelY = 84.4;                       // standing
inline constexpr double kWheelRadius = 25.5;
inline constexpr double kWheelFront = -93.5, kWheelRear = 80.5;
inline constexpr Vec kSteeringCentre{32.4, -5.8, -35.05};
inline constexpr Vec kSteeringAxis{0.0, -0.7071, 0.7071};     // towards the driver
inline constexpr Vec kTailLight[2] = {{62.6, 68.3, 120.2}, {-63.7, 68.3, 120.2}};

// One 4-bit texture whose palette was changed: `made[k]` of the new file stands for `original[k]` (PlayStation colours, 15 bits). For the texture pack (the launcher's upscaled pictures are
// found by the original's texels): the original's picture is looked up and recoloured.
struct Recoloured {
    std::uint16_t made[16];
    std::uint16_t original[16];
    bool paint = false;           // the bodywork's paint; otherwise the hubcap's see-through corners filled
};

struct Made {
    bool ok = false;              // false: the file is not the disc's cart; use it as it is
    std::string why;
    std::vector<std::uint8_t> bytes;
    std::vector<Recoloured> recoloured;
};
[[nodiscard]] Made make(const std::vector<std::uint8_t>& disc, Paint paint);

// The paint on one colour (0..255): the cream is recoloured with its shading kept, everything else stays
struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
};
[[nodiscard]] Rgb painted(Rgb colour, Paint paint);
[[nodiscard]] Paint paint_named(const char* name);            // cream when there is no such paint

// The upload of a recoloured texture (ARGB1555, any size) as the original's texels: the index in `recoloured`, or -1 when it is none of them
[[nodiscard]] int original_texels(const std::vector<Recoloured>& recoloured, const std::uint16_t* pixels, std::size_t count, std::uint16_t* original);
// The original's picture (ARGB8888) as the recoloured texture's
void recolour_picture(const Recoloured& how, Paint paint, std::uint32_t* pixels, std::size_t count);

// How the driver sits: radians; the hands follow the steering wheel's turn as far as a hand goes round without letting go
struct Lean {
    double roll = 0.0;            // his head to the right
    double pitch = 0.0;           // his head forward
    double wheel = 0.0;           // the steering wheel, clockwise as he sees it
};
// Where a corner of the disc's driver goes in the made cart: his head and cap less long from front to back
[[nodiscard]] Vec head_vertex(const Vec& disc);
[[nodiscard]] Vec driver_vertex(const Vec& rest, const Lean& lean);

}  // namespace opentony::runtime::kart::model
