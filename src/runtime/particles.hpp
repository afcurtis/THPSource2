// The particle layer (enhancedgraphics.md, E7): every host-side particle of a scene as one blended list and one additive list, drawn together before the 2D layer,
// depth-tested against the world and never written to the depth. The emitters: the weather's rain and snow (weather.hpp, unchanged: with the new options off the layer is
// exactly the old precipitation pass) and the dust in the indoor levels' light beams. Host-side and read-only: positions are a pure function of the game's own time (a pause
// holds it) and the camera, from a fixed hash (never the game's random numbers); nothing of the game's memory is written.
#pragma once

#include "../hal/video.h"
#include "weather.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace opentony::runtime::particles {

// A light beam as the scene drew it: one screen triangle of an additive world draw, with the depth (the game's reversed z: near / Z) and the colour at each corner. The beams
// are learnt from the draws of the scene (DrawKit sees them go by), so nothing has to know a level's data: the Warehouse's sunbeams are untextured additive world draws.
struct Beam {
    float x[3], y[3], z[3];
    float rgb[3][3];
    float min_x, max_x, min_y, max_y;
    float inv_area;   // 1 / (twice the signed area): the barycentric weights' scale
};

class Beams {
public:
    static constexpr std::size_t kMost = 256;   // triangles a view: the Warehouse draws a few dozen
    // An additive world draw: its triangles (a fan, a strip or a list) are kept when they are large enough on the screen to be a beam and not a spark: `least_area` pixels
    void add(const OtHalVertex* vertices, std::uint32_t topology, std::uint32_t count, float least_area);
    void clear() { beams_.clear(); }
    [[nodiscard]] const std::vector<Beam>& list() const { return beams_; }
    [[nodiscard]] bool empty() const { return beams_.empty(); }

private:
    void triangle(const OtHalVertex& a, const OtHalVertex& b, const OtHalVertex& c, float least_area);
    std::vector<Beam> beams_;
};

// Dust in sunbeams: motes that drift slowly through a box around the camera and show only inside a beam, lit by its colour. In the open (the outdoor levels, the person's
// ask 2026-12-07) there are no beams: fewer motes, nearer, in the open air, lit by the sun and brightest looking towards it (backlit pollen and dust); none at night.
struct Dust {
    bool open = false;      // the open air (sun-lit) instead of the beams
    float sun[3] = {0.0f, -1.0f, 0.0f};   // open: the sun's unit direction in the world (up is -y)
    float amount = 0.5f;    // 0..1, the launcher's slider: how many motes
    float light = 1.0f;     // 0..1: the day's light on the beams (faded out at night with a chosen hour)
    double seconds = 0.0;   // the game's own time: a pause holds it
};

// E9, ground mist (weather only): large, soft, slowly drifting wisps lying low over the open ground near the camera (the cover map gives the ground and keeps them from under a
// roof). The near, moving part of the air; the distance haze (E2) is the far, still part, so the wisps fade out before it takes over.
struct Mist {
    float amount = 0.0f;    // 0..1: the player's strength times how thick the hour and the weather make it (atmosphere::mist_density)
    float rgb[3] = {0.8f, 0.82f, 0.85f};   // the mist's colour in the scene's light
    float wind = 0.0f;      // the weather's wind, -1..1: the drift along x
    double seconds = 0.0;   // the game's own time: a pause holds it
};
constexpr float kMistCell = 600.0f;    // a wisp a cell at most, in world cells round the camera
constexpr float kMistReach = 3600.0f;  // how far from the camera wisps are made; they fade out from kMistFar
constexpr float kMistFar = 2400.0f;
constexpr float kMistNear = 300.0f;    // fully faded in by twice this: the skater never stands at a wisp's edge
constexpr int kMostWisps = 260;
constexpr int kWispVertices = 72;      // a core fan and a soft ring, eight sides each

// The wisps as alpha-blended triangles (SRC_ALPHA / INV_SRC_ALPHA, depth-tested, not written); appended to `out`. Nothing without a built cover map. DrawKit draws them
// alone, before the layer, with OT_HAL_DRAW_SOFT: the GL backend fades them where they meet the ground.
void build_mist(const Mist& mist, const weather::Camera& camera, const weather::Cover& cover, std::vector<OtHalVertex>& out);

// The box the motes fill and their number
struct DustBox {
    float half_width;    // x and z: [camera - half_width, camera + half_width]
    float half_height;   // y: the same about the camera
    int motes;
};
[[nodiscard]] DustBox dust_box(const Dust& dust);

// Under a roof: the dust is made up to kBeamReach units from the camera, in cells of at least kBeamCell units, at most kMostBeamMotes looked at a view
constexpr float kBeamReach = 7000.0f;
constexpr float kBeamCell = 200.0f;
constexpr float kMostBeamMotes = 24000.0f;

// The most a scene's layer may hand the video: rain at its heaviest (6,000 streaks and their splashes, about 36,000 vertices) and the dust's lit motes (kMostLitMotes x 12)
constexpr int kMostLitMotes = 1500;
// and the mist's wisps (E9)
constexpr std::size_t kVertexBudget = 36000 + static_cast<std::size_t>(kMostLitMotes) * 12 + static_cast<std::size_t>(kMostWisps) * kWispVertices;

// One scene's (or one Split Screen view's) emitters; a null emitter is off
struct Layer {
    const weather::Precipitation* precipitation = nullptr;
    const weather::Cover* cover = nullptr;
    const Dust* dust = nullptr;
    const Beams* beams = nullptr;
};

// The layer's triangles: `blended` (alpha, SRC_ALPHA / INV_SRC_ALPHA: rain, snow) and `additive` (SRC_ALPHA / ONE: dust). Both are appended to.
void build(const Layer& layer, const weather::Camera& camera, std::vector<OtHalVertex>& blended, std::vector<OtHalVertex>& additive);

// The dust alone (for the tests); in the open the beams are not read
void build_dust(const Dust& dust, const weather::Camera& camera, const Beams& beams, std::vector<OtHalVertex>& out);

}  // namespace opentony::runtime::particles
