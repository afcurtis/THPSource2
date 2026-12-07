#include "particles.hpp"

#include "tests/test_check.hpp"

#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

namespace particles = opentony::runtime::particles;
namespace weather = opentony::runtime::weather;

namespace {

OtHalVertex corner(float x, float y, float z, std::uint32_t colour) {
    OtHalVertex v{};
    v.x = x;
    v.y = y;
    v.z = z;
    v.rhw = 1.0f;
    v.color = colour;
    return v;
}

// a beam over the whole screen as one quad (a fan), at view depth `depth` for a camera with near 16
particles::Beams screen_beam(float depth, std::uint32_t colour = 0xff806040u) {
    const float z = 16.0f / depth;
    const OtHalVertex quad[4] = {corner(-10, -10, z, colour), corner(650, -10, z, colour), corner(650, 490, z, colour), corner(-10, 490, z, colour)};
    particles::Beams beams;
    beams.add(quad, OT_HAL_TRIANGLE_FAN, 4, 100.0f);
    return beams;
}

bool same(const std::vector<OtHalVertex>& a, const std::vector<OtHalVertex>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(OtHalVertex)) == 0);
}

}  // namespace

int main() {
    weather::Camera cam;   // at the origin, looking along +z
    cam.focal = 384.0f;
    cam.near_depth = 16.0f;

    // ---- the beams ----
    {
        const particles::Beams beams = screen_beam(800.0f);
        CHECK(beams.list().size() == 2);
        // a spark (a small triangle), the 2D layer (z 1) and a triangle with no depth are not beams
        particles::Beams other;
        const OtHalVertex spark[3] = {corner(10, 10, 0.1f, 0xffffffffu), corner(14, 10, 0.1f, 0xffffffffu), corner(10, 14, 0.1f, 0xffffffffu)};
        other.add(spark, OT_HAL_TRIANGLES, 3, 100.0f);
        const OtHalVertex flat[3] = {corner(0, 0, 1.0f, 0xffffffffu), corner(600, 0, 1.0f, 0xffffffffu), corner(0, 400, 1.0f, 0xffffffffu)};
        other.add(flat, OT_HAL_TRIANGLES, 3, 100.0f);
        const OtHalVertex none[3] = {corner(0, 0, 0.0f, 0xffffffffu), corner(600, 0, 0.0f, 0xffffffffu), corner(0, 400, 0.0f, 0xffffffffu)};
        other.add(none, OT_HAL_TRIANGLE_STRIP, 3, 100.0f);
        CHECK(other.empty());
        // at most kMost a view
        particles::Beams many;
        for (int k = 0; k < 400; ++k) {
            many.add(flat, OT_HAL_TRIANGLES, 3, 100.0f);
            const OtHalVertex big[3] = {corner(0, 0, 0.5f, 0xffffffffu), corner(600, 0, 0.5f, 0xffffffffu), corner(0, 400, 0.5f, 0xffffffffu)};
            many.add(big, OT_HAL_TRIANGLES, 3, 100.0f);
        }
        CHECK(many.list().size() == particles::Beams::kMost);
    }

    // ---- the dust ----
    particles::Dust dust;
    dust.amount = 1.0f;
    dust.seconds = 12.5;
    const particles::Beams beams = screen_beam(800.0f);
    std::vector<OtHalVertex> motes;
    particles::build_dust(dust, cam, beams, motes);
    CHECK(!motes.empty() && motes.size() % 12 == 0);
    CHECK(motes.size() <= static_cast<std::size_t>(particles::kMostLitMotes) * 12);
    for (std::size_t k = 0; k < motes.size(); k += 3) {
        // every mote is near the beam's depth: from a little before its face to some way behind it
        const float depth = cam.near_depth / motes[k].z;
        CHECK(depth > 580.0f && depth < 1620.0f);
        CHECK(motes[k].x > -10.0f && motes[k].x < 650.0f);
    }
    {
        // the same time and camera give the same motes (a pause holds them); later they have moved
        std::vector<OtHalVertex> again;
        particles::build_dust(dust, cam, beams, again);
        CHECK(same(motes, again));
        particles::Dust later = dust;
        later.seconds += 2.0;
        std::vector<OtHalVertex> moved;
        particles::build_dust(later, cam, beams, moved);
        CHECK(!moved.empty() && !same(motes, moved));
    }
    {
        // no beams, no light (night) or no motes: nothing
        std::vector<OtHalVertex> none;
        particles::build_dust(dust, cam, particles::Beams{}, none);
        particles::Dust night = dust;
        night.light = 0.0f;
        particles::build_dust(night, cam, beams, none);
        particles::Dust empty = dust;
        empty.amount = 0.0f;
        particles::build_dust(empty, cam, beams, none);
        CHECK(none.empty());
        // the slider: fewer motes at a lower amount
        particles::Dust half = dust;
        half.amount = 0.3f;
        particles::build_dust(half, cam, beams, none);
        CHECK(!none.empty() && none.size() < motes.size());
    }
    {
        // a beam far beyond the dust's box lights nothing
        std::vector<OtHalVertex> none;
        particles::build_dust(dust, cam, screen_beam(9000.0f), none);
        CHECK(none.empty());
    }
    {
        // the mote takes the beam's tint: a red beam gives red motes
        std::vector<OtHalVertex> red;
        particles::build_dust(dust, cam, screen_beam(800.0f, 0xffc00000u), red);
        CHECK(!red.empty());
        const std::uint32_t c = red[0].color;
        CHECK(((c >> 16) & 0xffu) > ((c >> 8) & 0xffu) && ((c >> 16) & 0xffu) > (c & 0xffu));
    }

    // ---- the open air (outdoor levels): no beams needed, brighter looking into the sun, none at night ----
    {
        particles::Dust open = dust;
        open.open = true;
        open.sun[0] = 0.0f; open.sun[1] = 0.0f; open.sun[2] = 1.0f;   // ahead of the camera
        std::vector<OtHalVertex> into, away, night;
        particles::build_dust(open, cam, particles::Beams{}, into);
        open.sun[2] = -1.0f;   // behind it
        particles::build_dust(open, cam, particles::Beams{}, away);
        CHECK(!into.empty() && !away.empty());
        const auto total_alpha = [](const std::vector<OtHalVertex>& v) { double a = 0; for (std::size_t k = 0; k < v.size(); k += 3) a += v[k].color >> 24; return a; };
        CHECK(total_alpha(into) > total_alpha(away) * 2.0);
        open.light = 0.0f;
        particles::build_dust(open, cam, particles::Beams{}, night);
        CHECK(night.empty());
    }

    // ---- the layer: the rain alone is the old precipitation pass, byte for byte ----
    {
        weather::Precipitation rain;
        rain.kind = weather::kRain;
        rain.seconds = 3.0;
        std::vector<OtHalVertex> old_way;
        weather::build_precipitation(rain, cam, nullptr, old_way);
        particles::Layer layer;
        layer.precipitation = &rain;
        std::vector<OtHalVertex> blended, additive;
        particles::build(layer, cam, blended, additive);
        CHECK(!old_way.empty() && same(old_way, blended) && additive.empty());
        // with the dust: the same blended list, the dust in the additive one
        layer.dust = &dust;
        layer.beams = &beams;
        blended.clear();
        particles::build(layer, cam, blended, additive);
        CHECK(same(old_way, blended) && same(additive, motes));
        CHECK(blended.size() + additive.size() <= particles::kVertexBudget);
    }
    // ---- E9, the ground mist: wisps on open ground, none under a roof, none near the camera, none without a cover map; the layer's drops unchanged with it ----
    {
        weather::Cover open_ground;
        open_ground.begin(-5000.0f, -5000.0f, 5000.0f, 5000.0f, 128.0f);
        const float g[4][3] = {{-5000, 200, -5000}, {5000, 200, -5000}, {5000, 200, 5000}, {-5000, 200, 5000}};
        open_ground.add_triangle(g[0], g[1], g[2]);
        open_ground.add_triangle(g[0], g[2], g[3]);
        open_ground.finish();
        particles::Mist mist;
        mist.amount = 0.8f;
        mist.seconds = 10.0;
        std::vector<OtHalVertex> wisps;
        particles::build_mist(mist, cam, open_ground, wisps);
        CHECK(!wisps.empty() && wisps.size() % particles::kWispVertices == 0);
        CHECK(wisps.size() <= static_cast<std::size_t>(particles::kMostWisps) * particles::kWispVertices);
        for (std::size_t k = 0; k < wisps.size(); k += 9) {
            const float depth = 16.0f / wisps[k].z;   // the core's centre: in front, not at the camera, below its eye (the ground is 200 under it)
            CHECK(depth > 80.0f && depth < particles::kMistReach * 1.5f && wisps[k].y > cam.cy);
        }
        std::vector<OtHalVertex> again, none, roofed, thin;
        particles::build_mist(mist, cam, open_ground, again);
        CHECK(same(wisps, again));
        particles::build_mist(mist, cam, weather::Cover{}, none);
        CHECK(none.empty());
        mist.amount = 0.0f;
        particles::build_mist(mist, cam, open_ground, none);
        CHECK(none.empty());
        mist.amount = 0.1f;
        particles::build_mist(mist, cam, open_ground, thin);
        CHECK(thin.size() < wisps.size());
        // a roof over the ground: no wisps
        weather::Cover roof = open_ground;
        const float r[4][3] = {{-5000, -600, -5000}, {5000, -600, -5000}, {5000, -600, 5000}, {-5000, -600, 5000}};
        roof.add_triangle(r[0], r[1], r[2]);
        roof.add_triangle(r[0], r[2], r[3]);
        roof.finish();
        mist.amount = 0.8f;
        particles::build_mist(mist, cam, roof, roofed);
        CHECK(roofed.empty());
        // in the layer: the mist goes first in the blended list, the drops after it as before
        weather::Precipitation rain;
        rain.kind = weather::kRain;
        rain.seconds = 3.0;
        std::vector<OtHalVertex> old_way, blended, additive;
        weather::build_precipitation(rain, cam, &open_ground, old_way);
        particles::Layer layer;
        layer.precipitation = &rain;
        layer.cover = &open_ground;
        layer.mist = &mist;
        particles::build(layer, cam, blended, additive);
        CHECK(blended.size() == wisps.size() + old_way.size());
        CHECK(std::memcmp(blended.data() + wisps.size(), old_way.data(), old_way.size() * sizeof(OtHalVertex)) == 0);
        CHECK(blended.size() + additive.size() <= particles::kVertexBudget);
    }
    std::cout << "particles_test passed\n";
    return 0;
}
