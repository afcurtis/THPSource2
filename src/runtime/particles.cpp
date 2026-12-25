#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace opentony::runtime::particles {
namespace {

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float smooth(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// The mote's fixed numbers: the same every run, the host's own hash (as the weather's drops)
std::uint32_t hash(std::uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}
float draw_of(std::uint32_t mote, std::uint32_t which) { return static_cast<float>(hash(mote * 8u + which + 0x6a09e667u) >> 8) * (1.0f / 16777216.0f); }

float positive_mod(float a, float m) {
    const float r = std::fmod(a, m);
    return r < 0.0f ? r + m : r;
}

float channel(std::uint32_t argb, int shift) { return static_cast<float>((argb >> shift) & 0xffu) / 255.0f; }

std::uint32_t colour(float r, float g, float b, float a) {
    const auto byte = [](float v) { return static_cast<std::uint32_t>(clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return (byte(a) << 24) | (byte(r) << 16) | (byte(g) << 8) | byte(b);
}

}  // namespace

// ---- the beams ---------------------------------------------------------------------------------------------------------------------------------------------------------------

void Beams::triangle(const OtHalVertex& a, const OtHalVertex& b, const OtHalVertex& c, float least_area) {
    if (beams_.size() >= kMost) {
        return;
    }
    const float twice = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (!(std::fabs(twice) * 0.5f >= least_area)) {
        return;
    }
    Beam beam{};
    const OtHalVertex* v[3] = {&a, &b, &c};
    for (int k = 0; k < 3; ++k) {
        beam.x[k] = v[k]->x;
        beam.y[k] = v[k]->y;
        beam.z[k] = v[k]->z;
        beam.rgb[k][0] = channel(v[k]->color, 16);
        beam.rgb[k][1] = channel(v[k]->color, 8);
        beam.rgb[k][2] = channel(v[k]->color, 0);
        if (!(v[k]->z > 0.0f) || v[k]->z >= 1.0f) {
            return;   // the 2D layer (z 1) or a vertex with no depth: not a world beam
        }
    }
    beam.min_x = std::min({a.x, b.x, c.x});
    beam.max_x = std::max({a.x, b.x, c.x});
    beam.min_y = std::min({a.y, b.y, c.y});
    beam.max_y = std::max({a.y, b.y, c.y});
    beam.inv_area = 1.0f / twice;
    beams_.push_back(beam);
}

void Beams::add(const OtHalVertex* v, std::uint32_t topology, std::uint32_t count, float least_area) {
    if (v == nullptr || count < 3) {
        return;
    }
    if (topology == OT_HAL_TRIANGLE_FAN) {
        for (std::uint32_t k = 1; k + 1 < count; ++k) {
            triangle(v[0], v[k], v[k + 1], least_area);
        }
    } else if (topology == OT_HAL_TRIANGLE_STRIP) {
        for (std::uint32_t k = 0; k + 2 < count; ++k) {
            triangle(v[k], v[k + 1], v[k + 2], least_area);
        }
    } else if (topology == OT_HAL_TRIANGLES) {
        for (std::uint32_t k = 0; k + 2 < count; k += 3) {
            triangle(v[k], v[k + 1], v[k + 2], least_area);
        }
    }
}

// ---- the dust ----------------------------------------------------------------------------------------------------------------------------------------------------------------

// In the open: 100 is 2,400 motes in a box round the camera, all lit by the sun. Under a roof the motes live in a grid of world cells over the beams' bounds (kBeamCell units,
// up to 3 a cell at 100), so a beam far down a hall has its dust too, and a mote stays where it is in the world as the camera moves.
DustBox dust_box(const Dust& dust) {
    const float a = clampf(dust.amount, 0.0f, 1.0f);
    if (dust.open) {
        return {900.0f, 450.0f, static_cast<int>(2400.0f * a)};
    }
    return {kBeamReach, kBeamReach, static_cast<int>(kMostBeamMotes * a)};
}

namespace {

// The view's camera from the world (`d` the offset from the camera): the view depth, and the screen place; false behind the camera or off the screen
bool to_screen(const weather::Camera& cam, float dx, float dy, float dz, float& sx, float& sy, float& depth) {
    depth = cam.rot[6] * dx + cam.rot[7] * dy + cam.rot[8] * dz;
    if (!(depth > 40.0f)) {
        return false;
    }
    sx = cam.cx + cam.focal * (cam.rot[0] * dx + cam.rot[1] * dy + cam.rot[2] * dz) / depth + cam.shift;
    sy = cam.cy + cam.focal * (cam.rot[3] * dx + cam.rot[4] * dy + cam.rot[5] * dz) / depth;
    return sx >= -8.0f && sx <= cam.width + 8.0f && sy >= -8.0f && sy <= cam.height + 8.0f;
}

// True only when `to_screen` is false for every offset within `slack` units of (dx, dy, dz) (the rotation is orthonormal, so the view's numbers move by no more than that)
bool surely_off_screen(const weather::Camera& cam, float dx, float dy, float dz, float slack) {
    const float depth = cam.rot[6] * dx + cam.rot[7] * dy + cam.rot[8] * dz;
    const float near_end = depth - slack;
    const float far_end = depth + slack;
    if (far_end <= 40.0f) {
        return true;
    }
    // past an edge at `edge` pixels from the centre: focal * across / depth beyond it, at both ends of the depth (linear between them)
    const auto beyond = [&](float across, float low, float high) {
        const float right = across - slack;
        const float left = across + slack;
        return (cam.focal * right > high * near_end && cam.focal * right > high * far_end) || (cam.focal * left < low * near_end && cam.focal * left < low * far_end);
    };
    return beyond(cam.rot[0] * dx + cam.rot[1] * dy + cam.rot[2] * dz, -9.0f - cam.cx - cam.shift, cam.width + 9.0f - cam.cx - cam.shift) ||
           beyond(cam.rot[3] * dx + cam.rot[4] * dy + cam.rot[5] * dz, -9.0f - cam.cy, cam.height + 9.0f - cam.cy);
}

// The brightest beam a mote at (sx, sy, depth) is inside: on the screen inside its triangle, and in depth from a little before its face to some way behind it (a card or a
// volume's front face alike). Its colour goes to `rgb`.
float beam_light(const weather::Camera& cam, const Beams& beams, float sx, float sy, float depth, float rgb[3]) {
    float best = 0.0f;
    for (const Beam& beam : beams.list()) {
        if (sx < beam.min_x || sx > beam.max_x || sy < beam.min_y || sy > beam.max_y) {
            continue;
        }
        const float w1 = ((sx - beam.x[0]) * (beam.y[2] - beam.y[0]) - (beam.x[2] - beam.x[0]) * (sy - beam.y[0])) * beam.inv_area;
        const float w2 = ((beam.x[1] - beam.x[0]) * (sy - beam.y[0]) - (sx - beam.x[0]) * (beam.y[1] - beam.y[0])) * beam.inv_area;
        const float w0 = 1.0f - w1 - w2;
        if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) {
            continue;
        }
        const float z = w0 * beam.z[0] + w1 * beam.z[1] + w2 * beam.z[2];   // near / Z is linear on the screen
        if (!(z > 0.0f)) {
            continue;
        }
        const float behind = depth - cam.near_depth / z;
        const float inside = smooth((behind + 200.0f) / 160.0f) * (1.0f - smooth((behind - 400.0f) / 400.0f));
        float c[3];
        for (int k = 0; k < 3; ++k) {
            c[k] = w0 * beam.rgb[0][k] + w1 * beam.rgb[1][k] + w2 * beam.rgb[2][k];
        }
        const float light = std::max({c[0], c[1], c[2]}) * inside;
        if (light > best) {
            best = light;
            rgb[0] = c[0];
            rgb[1] = c[1];
            rgb[2] = c[2];
        }
    }
    return best;
}

// One mote: a soft round dot (four triangles, the colour fading to the rim), at least about a pixel; a mote smaller than that is dimmed by how much of the pixel it covers
void put_mote(const weather::Camera& cam, float sx, float sy, float depth, float units, const float rgb[3], float a, std::vector<OtHalVertex>& out) {
    const float scale = cam.height / 480.0f;
    const float size = units * cam.focal / depth;
    const float least = 0.9f * scale;
    if (size < least) {
        a *= 0.35f + 0.65f * size / least;
    }
    const float radius = std::max(least, size);
    // the light's colour, brought up to a mote's: its brightest channel to 1, a little whiter
    const float top = std::max({rgb[0], rgb[1], rgb[2], 0.001f});
    const float r = 0.7f * rgb[0] / top + 0.3f;
    const float g = 0.7f * rgb[1] / top + 0.3f;
    const float b = 0.7f * rgb[2] / top + 0.3f;
    OtHalVertex centre{};
    centre.x = sx;
    centre.y = sy;
    centre.z = std::min(0.99f, cam.near_depth / depth);
    centre.rhw = cam.focal / depth;
    centre.color = colour(r, g, b, a);
    centre.specular = 0xff000000u;
    OtHalVertex rim[4];
    for (OtHalVertex& v : rim) {
        v = centre;
        v.color = colour(r, g, b, 0.0f);
    }
    rim[0].x += radius;   // east, south, west, north
    rim[1].y += radius;
    rim[2].x -= radius;
    rim[3].y -= radius;
    for (int k = 0; k < 4; ++k) {
        out.push_back(centre);
        out.push_back(rim[k]);
        out.push_back(rim[(k + 1) % 4]);
    }
}

float twinkle(float t, std::uint32_t n) { return 0.65f + 0.35f * std::sin(6.2831853f * (t * (0.3f + 0.5f * draw_of(n, 6)) + draw_of(n, 1))); }

// The open air: motes drifting through a box round the camera, wrapped into it, lit by the sun
void open_dust(const Dust& dust, const weather::Camera& cam, std::vector<OtHalVertex>& out) {
    const DustBox box = dust_box(dust);
    const float width = box.half_width * 2.0f;
    const float height = box.half_height * 2.0f;
    const float t = static_cast<float>(dust.seconds);
    const float rgb[3] = {1.0f, 0.9f, 0.72f};
    int lit = 0;
    for (int m = 0; m < box.motes && lit < kMostLitMotes; ++m) {
        const auto n = static_cast<std::uint32_t>(m);
        // a slow drift (a few units a second, mostly sinking) and a lazy swirl
        const float vx = (draw_of(n, 3) - 0.5f) * 16.0f;
        const float vy = 2.0f + 6.0f * draw_of(n, 4);   // down is +y: dust settles
        const float vz = (draw_of(n, 5) - 0.5f) * 16.0f;
        // Most motes of the box are behind the camera or beside the picture, and the swirl moves one 22, 10 and 22 units at most (33 in all): one that is out by more than that is
        // left before the swirl's sines are worked out. Not where the swirl could carry it over the box's edge to the other side.
        {
            const auto wrapped = [](float a, float m) { return a - m * std::floor(a / m); };   // positive_mod to well within a unit, without fmod
            const float px = wrapped(draw_of(n, 0) * width + vx * t - cam.position[0] + box.half_width, width);
            const float py = wrapped(draw_of(n, 1) * height + vy * t - cam.position[1] + box.half_height, height);
            const float pz = wrapped(draw_of(n, 2) * width + vz * t - cam.position[2] + box.half_width, width);
            constexpr float kEdge = 26.0f;
            if (px > kEdge && px < width - kEdge && py > kEdge && py < height - kEdge && pz > kEdge && pz < width - kEdge &&
                surely_off_screen(cam, px - box.half_width, py - box.half_height, pz - box.half_width, 40.0f)) {
                continue;
            }
        }
        const float swirl = 6.2831853f * (t * (0.05f + 0.08f * draw_of(n, 6)) + draw_of(n, 7));
        const float bx = draw_of(n, 0) * width + vx * t + 22.0f * std::sin(swirl);
        const float by = draw_of(n, 1) * height + vy * t + 10.0f * std::sin(swirl * 1.7f);
        const float bz = draw_of(n, 2) * width + vz * t + 22.0f * std::cos(swirl * 0.9f);
        const float dx = positive_mod(bx - cam.position[0] + box.half_width, width) - box.half_width;
        const float dy = positive_mod(by - cam.position[1] + box.half_height, height) - box.half_height;
        const float dz = positive_mod(bz - cam.position[2] + box.half_width, width) - box.half_width;
        float sx, sy, depth;
        if (!to_screen(cam, dx, dy, dz, sx, sy, depth)) {
            continue;
        }
        // forward scattering: faint across the sun, bright looking into it
        const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float towards = (dx * dust.sun[0] + dy * dust.sun[1] + dz * dust.sun[2]) / std::max(length, 1.0f);
        const float scatter = towards > 0.0f ? towards * towards * towards * towards * towards * towards : 0.0f;
        const float distance = std::sqrt(dx * dx + dz * dz);
        const float fade = (1.0f - smooth((distance / box.half_width - 0.65f) / 0.35f)) * (1.0f - smooth((std::fabs(dy) / box.half_height - 0.7f) / 0.3f)) *
                           smooth((depth - 60.0f) / 160.0f);
        const float a = clampf((0.06f + 0.5f * scatter) * 1.6f, 0.0f, 1.0f) * fade * twinkle(t, n) * dust.light;
        if (a < 0.02f) {
            continue;
        }
        put_mote(cam, sx, sy, depth, 1.6f + 2.4f * draw_of(n, 5), rgb, a, out);
        ++lit;
    }
}

// Under a roof: the beams' corners back in the world give the bounds the dust is made in, cell by cell
void beam_dust(const Dust& dust, const weather::Camera& cam, const Beams& beams, std::vector<OtHalVertex>& out) {
    float lo[3] = {1.0e30f, 1.0e30f, 1.0e30f};
    float hi[3] = {-1.0e30f, -1.0e30f, -1.0e30f};
    for (const Beam& beam : beams.list()) {
        for (int k = 0; k < 3; ++k) {
            const float depth = cam.near_depth / beam.z[k];
            const float vx = (beam.x[k] - cam.cx - cam.shift) * depth / cam.focal;
            const float vy = (beam.y[k] - cam.cy) * depth / cam.focal;
            // the rotation is orthonormal: the world offset is its transpose times the view's
            const float d[3] = {cam.rot[0] * vx + cam.rot[3] * vy + cam.rot[6] * depth, cam.rot[1] * vx + cam.rot[4] * vy + cam.rot[7] * depth,
                                cam.rot[2] * vx + cam.rot[5] * vy + cam.rot[8] * depth};
            for (int axis = 0; axis < 3; ++axis) {
                const float v = clampf(d[axis], -kBeamReach, kBeamReach);
                lo[axis] = std::min(lo[axis], v - 200.0f);
                hi[axis] = std::max(hi[axis], v + 200.0f);
            }
        }
    }
    // the cell grows when the bounds would hold too many
    const float volume = (hi[0] - lo[0]) * (hi[1] - lo[1]) * (hi[2] - lo[2]);
    const float cell = std::max(kBeamCell, std::cbrt(volume / (kMostBeamMotes / 3.0f)));
    const float a = clampf(dust.amount, 0.0f, 1.0f);
    const float t = static_cast<float>(dust.seconds);
    int first[3], last[3];
    for (int axis = 0; axis < 3; ++axis) {
        first[axis] = static_cast<int>(std::floor((cam.position[axis] + lo[axis]) / cell));
        last[axis] = static_cast<int>(std::floor((cam.position[axis] + hi[axis]) / cell));
    }
    int lit = 0;
    for (int ix = first[0]; ix <= last[0]; ++ix) {
        for (int iy = first[1]; iy <= last[1]; ++iy) {
            for (int iz = first[2]; iz <= last[2]; ++iz) {
                const std::uint32_t key = hash(static_cast<std::uint32_t>(ix) * 73856093u ^ static_cast<std::uint32_t>(iy) * 19349663u ^ static_cast<std::uint32_t>(iz) * 83492791u);
                for (std::uint32_t k = 0; k < 3; ++k) {
                    const std::uint32_t n = key * 4u + k;
                    if (draw_of(n, 7) >= a) {
                        continue;
                    }
                    if (lit >= kMostLitMotes) {
                        return;
                    }
                    // a slow drift wrapped inside its own cell, and a lazy swirl
                    const float vx = (draw_of(n, 3) - 0.5f) * 12.0f;
                    const float vy = 2.0f + 5.0f * draw_of(n, 4);
                    const float vz = (draw_of(n, 5) - 0.5f) * 12.0f;
                    const float swirl = 6.2831853f * (t * (0.05f + 0.08f * draw_of(n, 6)) + draw_of(n, 2));
                    const float wx = static_cast<float>(ix) * cell + positive_mod(draw_of(n, 0) * cell + vx * t, cell) + 18.0f * std::sin(swirl);
                    const float wy = static_cast<float>(iy) * cell + positive_mod(draw_of(n, 1) * cell + vy * t, cell) + 8.0f * std::sin(swirl * 1.7f);
                    const float wz = static_cast<float>(iz) * cell + positive_mod(draw_of(n, 2) * cell + vz * t, cell) + 18.0f * std::cos(swirl * 0.9f);
                    float sx, sy, depth;
                    if (!to_screen(cam, wx - cam.position[0], wy - cam.position[1], wz - cam.position[2], sx, sy, depth)) {
                        continue;
                    }
                    float rgb[3] = {0.0f, 0.0f, 0.0f};
                    const float light = beam_light(cam, beams, sx, sy, depth, rgb);
                    if (light < 0.02f) {
                        continue;
                    }
                    const float alpha = clampf(light * 1.6f, 0.0f, 1.0f) * smooth((depth - 60.0f) / 160.0f) * twinkle(t, n) * dust.light;
                    if (alpha < 0.02f) {
                        continue;
                    }
                    put_mote(cam, sx, sy, depth, 2.0f + 3.0f * draw_of(n, 5), rgb, alpha, out);
                    ++lit;
                }
            }
        }
    }
}

}  // namespace

// ---- the ground mist (E9) ----------------------------------------------------------------------------------------------------------------------------------------------------

// A wisp a cell (by a hash of the cell, more of them the thicker the mist), its place in the cell fixed, swaying slowly about it and drifting with the wind inside a span that
// fades it out at the ends (so it never jumps). It stands on the ground under it (the cover map), its middle a third of its height above it, and is drawn as a soft ellipse
// facing the camera: a core at full alpha to half its size, then a ring to nothing at the rim, so where the ground cuts it the edge is already faint.
void build_mist(const Mist& mist, const weather::Camera& cam, const weather::Cover& cover, std::vector<OtHalVertex>& out) {
    const float amount = clampf(mist.amount, 0.0f, 1.0f);
    if (!(amount > 0.005f) || !cover.built() || !(cam.focal > 0.0f) || !(cam.near_depth > 0.0f)) {
        return;
    }
    const float t = static_cast<float>(mist.seconds);
    const float scale = cam.height / 480.0f;
    const int first_x = static_cast<int>(std::floor((cam.position[0] - kMistReach) / kMistCell));
    const int last_x = static_cast<int>(std::floor((cam.position[0] + kMistReach) / kMistCell));
    const int first_z = static_cast<int>(std::floor((cam.position[2] - kMistReach) / kMistCell));
    const int last_z = static_cast<int>(std::floor((cam.position[2] + kMistReach) / kMistCell));
    const float share = 0.25f + 0.6f * amount;   // the cells with a wisp
    const float most_alpha = 0.10f + 0.22f * amount;
    int wisps = 0;
    for (int ix = first_x; ix <= last_x; ++ix) {
        for (int iz = first_z; iz <= last_z; ++iz) {
            const std::uint32_t n = hash(static_cast<std::uint32_t>(ix) * 73856093u ^ static_cast<std::uint32_t>(iz) * 83492791u ^ 0x2545f491u);
            if (draw_of(n, 0) >= share) {
                continue;
            }
            if (wisps >= kMostWisps) {
                return;
            }
            // the drift: along the wind (and a little without one) over a span of 1.5 cells, faded in and out at its ends; the next pass starts again at the far end, unseen
            const float speed = 6.0f + 10.0f * draw_of(n, 1) + 60.0f * std::fabs(mist.wind);
            const float span = 1.5f * kMistCell;
            const float travel = positive_mod(draw_of(n, 2) * span + speed * t, span);
            const float life = smooth(travel / (0.25f * span)) * (1.0f - smooth((travel - 0.75f * span) / (0.25f * span)));
            const float way = mist.wind < 0.0f ? -1.0f : 1.0f;
            const float sway = 6.2831853f * (t * (0.01f + 0.02f * draw_of(n, 3)) + draw_of(n, 4));
            const float wx = (static_cast<float>(ix) + draw_of(n, 5)) * kMistCell + way * (travel - 0.5f * span) + 60.0f * std::sin(sway);
            const float wz = (static_cast<float>(iz) + draw_of(n, 6)) * kMistCell + 60.0f * std::cos(sway * 0.8f);
            const float dx = wx - cam.position[0];
            const float dz = wz - cam.position[2];
            const float distance = std::sqrt(dx * dx + dz * dz);
            const float fade = smooth((distance - kMistNear) / kMistNear) * (1.0f - smooth((distance - kMistFar) / (kMistReach - kMistFar))) * life;
            if (fade < 0.02f) {
                continue;
            }
            // the ground under it, from a little above the camera down (up is -y); none, too far below, or under a roof: no wisp
            const float ground = cover.surface_below(wx, cam.position[1] - 300.0f, wz);
            if (ground >= weather::Cover::kNone * 0.5f || ground - cam.position[1] > 2000.0f || cover.covered(wx, ground, wz, 150.0f)) {
                continue;
            }
            const float width = 420.0f + 380.0f * draw_of(n, 7);
            const float height = 90.0f + 90.0f * draw_of(n, 3);
            const float wy = ground - height * 0.33f;
            float sx, sy, depth;
            const float dy = wy - cam.position[1];
            depth = cam.rot[6] * dx + cam.rot[7] * dy + cam.rot[8] * dz;
            if (!(depth > 80.0f)) {
                continue;
            }
            sx = cam.cx + cam.focal * (cam.rot[0] * dx + cam.rot[1] * dy + cam.rot[2] * dz) / depth + cam.shift;
            sy = cam.cy + cam.focal * (cam.rot[3] * dx + cam.rot[4] * dy + cam.rot[5] * dz) / depth;
            const float rx = 0.5f * width * cam.focal / depth;
            const float ry = 0.5f * height * cam.focal / depth;
            if (sx + rx < 0.0f || sx - rx > cam.width || sy + ry < 0.0f || sy - ry > cam.height || rx < 2.0f * scale) {
                continue;
            }
            const float a = most_alpha * fade * (0.6f + 0.4f * draw_of(n, 5));
            OtHalVertex centre{};
            centre.x = sx;
            centre.y = sy;
            centre.z = std::min(0.99f, cam.near_depth / depth);
            centre.rhw = cam.focal / depth;
            centre.color = colour(mist.rgb[0], mist.rgb[1], mist.rgb[2], a);
            centre.specular = 0xff000000u;
            OtHalVertex inner[8], rim[8];
            for (int k = 0; k < 8; ++k) {
                const float angle = 0.78539816f * static_cast<float>(k);
                const float c = std::cos(angle);
                const float s = std::sin(angle);
                inner[k] = centre;
                inner[k].x = sx + 0.5f * rx * c;
                inner[k].y = sy + 0.5f * ry * s;
                inner[k].color = colour(mist.rgb[0], mist.rgb[1], mist.rgb[2], a * 0.7f);
                rim[k] = centre;
                rim[k].x = sx + rx * c;
                rim[k].y = sy + ry * s;
                rim[k].color = colour(mist.rgb[0], mist.rgb[1], mist.rgb[2], 0.0f);
            }
            for (int k = 0; k < 8; ++k) {
                const int j = (k + 1) % 8;
                out.push_back(centre);
                out.push_back(inner[k]);
                out.push_back(inner[j]);
                out.push_back(inner[k]);
                out.push_back(rim[k]);
                out.push_back(rim[j]);
                out.push_back(inner[k]);
                out.push_back(rim[j]);
                out.push_back(inner[j]);
            }
            ++wisps;
        }
    }
}

void build_dust(const Dust& dust, const weather::Camera& cam, const Beams& beams, std::vector<OtHalVertex>& out) {
    if (!(cam.focal > 0.0f) || !(cam.near_depth > 0.0f) || !(dust.light > 0.01f) || !(dust.amount > 0.0f)) {
        return;
    }
    if (dust.open) {
        open_dust(dust, cam, out);
    } else if (!beams.empty()) {
        beam_dust(dust, cam, beams, out);
    }
}

void build(const Layer& layer, const weather::Camera& camera, std::vector<OtHalVertex>& blended, std::vector<OtHalVertex>& additive) {
    if (layer.precipitation != nullptr) {
        weather::build_precipitation(*layer.precipitation, camera, layer.cover, blended);
    }
    if (layer.dust != nullptr && layer.beams != nullptr) {
        build_dust(*layer.dust, camera, *layer.beams, additive);
    }
}

}  // namespace opentony::runtime::particles
