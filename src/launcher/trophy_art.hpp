// The trophies' pictures (plans trophies.md T4): a cup by grade with the trophy's emblem on its plate, drawn in code at any size. The launcher's Trophies page and
// the game's card draw from this one file, so a trophy looks the same in both. No asset files, no SDL, no Windows; every function is pure (any thread).
//
// Everything is a signed distance (below 0 inside) painted back to front, its edge one pixel soft: sharp at 32 px and at 600. A cup is drawn in a 0..1 square, y
// down; an emblem in -1..1. The grades differ in outline, not only in colour: bronze a plain cup, silver has two handles, gold is tall and has wings, platinum
// stands on a plinth with a star on top. Below about 28 px an emblem is mud: ask for the cup without one.
//
// Check a change by eye: scripts/play/shots/trophy_sheet.sh. Test: trophy_art_test.cpp.
#pragma once

#include "launcher/trophy_table.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

namespace opentony::trophies::art {

struct Colour {
    float r = 0.0f, g = 0.0f, b = 0.0f;   // 0..1
};
struct Look {
    bool locked = false;        // not earned yet: the same drawing in grey
    bool light_theme = false;   // on a light page
};
// size x size pixels, 4 bytes each (R, G, B, A; the alpha not multiplied in), rows top first
struct Picture {
    int size = 0;
    std::vector<std::uint8_t> rgba;
    const std::uint8_t* at(int x, int y) const { return rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)) * 4u; }
};

namespace detail {

inline constexpr float kPi = 3.14159265f;
struct P {
    float x, y;
};
constexpr Colour rgb(int r, int g, int b) { return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f}; }
constexpr Colour mix(Colour a, Colour b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

// ---- distances ----
inline float circle(P p, float x, float y, float r) { return std::hypot(p.x - x, p.y - y) - r; }
inline float box(P p, float x, float y, float hx, float hy, float round = 0.0f) {   // centre, half sizes
    const float dx = std::fabs(p.x - x) - hx + round, dy = std::fabs(p.y - y) - hy + round;
    return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - round;
}
inline float ellipse(P p, float x, float y, float rx, float ry) {   // close to true near its edge; far off a flat one, no nearer than its box
    const float u = (p.x - x) / rx, v = (p.y - y) / ry;
    const float k = std::hypot(u, v), g = std::hypot(u / rx, v / ry);
    return g < 1e-5f ? -std::min(rx, ry) : std::max(k * (k - 1.0f) / g, k > 1.0f ? box(p, x, y, rx, ry) : -1.0f);
}
// a stroke from a to b, r0 thick (half) at a and r1 at b
inline float stroke(P p, P a, P b, float r0, float r1) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy) - (r0 + (r1 - r0) * t);
}
inline float stroke(P p, P a, P b, float r) { return stroke(p, a, b, r, r); }
inline float path(P p, std::initializer_list<P> points, float r) {
    float d = 1e9f;
    for (const P* k = points.begin(); k + 1 != points.end(); ++k) {
        d = std::min(d, stroke(p, k[0], k[1], r));
    }
    return d;
}
// part of a ring, half thick `r`: from angle `from` to `to` in degrees, clockwise as seen (0 right, 90 down), round ends
inline float arc(P p, float x, float y, float radius, float from, float to, float r) {
    const float half = (to - from) * kPi / 360.0f, mid = (from + to) * kPi / 360.0f;
    const float dx = p.x - x, dy = p.y - y;
    const float u = dx * std::cos(mid) + dy * std::sin(mid), v = std::fabs(dy * std::cos(mid) - dx * std::sin(mid));
    if (std::atan2(v, u) <= half) {
        return std::fabs(std::hypot(dx, dy) - radius) - r;
    }
    return std::hypot(u - radius * std::cos(half), v - radius * std::sin(half)) - r;
}
inline float polygon(P p, const P* v, std::size_t n) {
    float d = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const float ex = v[j].x - v[i].x, ey = v[j].y - v[i].y, wx = p.x - v[i].x, wy = p.y - v[i].y;
        const float t = std::clamp((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
        const float bx = wx - ex * t, by = wy - ey * t;
        d = std::min(d, bx * bx + by * by);
        if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < v[i].x + ex * (p.y - v[i].y) / ey) {
            in = !in;
        }
    }
    return in ? -std::sqrt(d) : std::sqrt(d);
}
inline float polygon(P p, std::initializer_list<P> v) { return polygon(p, v.begin(), v.size()); }
inline float star(P p, float x, float y, float r, float inner = 0.42f) {
    std::array<P, 10> v{};
    for (int k = 0; k < 10; ++k) {
        const float a = (-90.0f + 36.0f * static_cast<float>(k)) * kPi / 180.0f, l = k % 2 == 0 ? r : r * inner;
        v[static_cast<std::size_t>(k)] = {x + l * std::cos(a), y + l * std::sin(a)};
    }
    return polygon(p, v.data(), v.size());
}
inline P turned(P p, float degrees) {   // the point as a shape turned clockwise by `degrees` about the middle sees it
    const float a = degrees * kPi / 180.0f, c = std::cos(a), s = std::sin(a);
    return {p.x * c + p.y * s, p.y * c - p.x * s};
}
inline float both(float a, float b) { return std::max(a, b); }
inline float without(float a, float b) { return std::max(a, -b); }
template <typename... F>
float any(float a, F... rest) {
    ((a = std::min(a, static_cast<float>(rest))), ...);
    return a;
}

// a turned shape standing upright about x = .5: its half widths going down, joined smoothly
struct Turned {
    struct Ring {
        float y, half;
    };
    std::initializer_list<Ring> rings;
    float operator()(P p) const {
        const Ring* r = rings.begin();
        const Ring* last = rings.end() - 1;
        const float top = r->y, bottom = last->y, y = std::clamp(p.y, top, bottom);
        while (r + 1 != last && y > r[1].y) {
            ++r;
        }
        const auto lean = [&](const Ring* k) {   // the curve's slope at a ring: that of its two neighbours
            const Ring* a = k == rings.begin() ? k : k - 1;
            const Ring* b = k == last ? k : k + 1;
            return (b->half - a->half) / (b->y - a->y);
        };
        const float h = r[1].y - r[0].y, t = (y - r[0].y) / h, m0 = lean(r) * h, m1 = lean(r + 1) * h, turn = r[1].half - r[0].half;
        const float c2 = 3.0f * turn - 2.0f * m0 - m1, c3 = m0 + m1 - 2.0f * turn;
        const float w = r[0].half + t * (m0 + t * (c2 + t * c3)), slope = (m0 + t * (2.0f * c2 + 3.0f * t * c3)) / h;
        return std::max((std::fabs(p.x - 0.5f) - w) / std::sqrt(1.0f + slope * slope), std::max(top - p.y, p.y - bottom));
    }
};

// ---- the picture being painted ----
class Canvas {
public:
    explicit Canvas(int size) : size_(size), px_(static_cast<std::size_t>(size) * static_cast<std::size_t>(size)) {}

    // the shape filled: `paint(p)` its colour at a point, `alpha` how solid; `soft` how wide its edge is (0: one pixel)
    template <typename Shape, typename Paint>
    void fill(P low, P high, Shape&& shape, Paint&& paint, float alpha = 1.0f, float soft = 0.0f) {
        const float n = static_cast<float>(size_), pixel = 1.0f / n, edge = std::max(pixel, soft);
        const int x0 = std::max(0, static_cast<int>((low.x - edge) * n)), x1 = std::min(size_ - 1, static_cast<int>((high.x + edge) * n));
        const int y0 = std::max(0, static_cast<int>((low.y - edge) * n)), y1 = std::min(size_ - 1, static_cast<int>((high.y + edge) * n));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const P p{(static_cast<float>(x) + 0.5f) * pixel, (static_cast<float>(y) + 0.5f) * pixel};
                const float in = std::clamp(0.5f - shape(p) / edge, 0.0f, 1.0f) * alpha;
                if (in > 0.0f) {
                    Pixel& to = px_[static_cast<std::size_t>(y) * static_cast<std::size_t>(size_) + static_cast<std::size_t>(x)];
                    const Colour c = paint(p);
                    to.r = c.r * in + to.r * (1.0f - in);
                    to.g = c.g * in + to.g * (1.0f - in);
                    to.b = c.b * in + to.b * (1.0f - in);
                    to.a = in + to.a * (1.0f - in);
                }
            }
        }
    }

    Picture picture() const {
        Picture out;
        out.size = size_;
        out.rgba.reserve(px_.size() * 4u);
        const auto byte = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        for (const Pixel& p : px_) {
            const float k = p.a > 0.0f ? 1.0f / p.a : 0.0f;
            const std::uint8_t a = byte(p.a);
            out.rgba.insert(out.rgba.end(), {a ? byte(p.r * k) : std::uint8_t{0}, a ? byte(p.g * k) : std::uint8_t{0}, a ? byte(p.b * k) : std::uint8_t{0}, a});
        }
        return out;
    }

private:
    struct Pixel {
        float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;   // multiplied by the alpha
    };
    int size_;
    std::vector<Pixel> px_;
};

// ---- the emblems: one distance each, in -1..1 ----
inline float emblem_shape(Emblem e, P p) {
    switch (e) {
        case Emblem::Board: {   // from the side, nose up: the deck, its ends bent, two wheels
            const P b = turned(p, -24.0f);
            return any(path(b, {{-0.9f, -0.28f}, {-0.58f, -0.1f}, {0.58f, -0.1f}, {0.9f, -0.28f}}, 0.14f), circle(b, -0.44f, 0.27f, 0.21f), circle(b, 0.44f, 0.27f, 0.21f));
        }
        case Emblem::Wheel:   // tyre, bearing, axle
            return any(without(circle(p, 0, 0, 0.92f), circle(p, 0, 0, 0.5f)), without(circle(p, 0, 0, 0.33f), circle(p, 0, 0, 0.13f)));
        case Emblem::Rail: {   // a rail on two posts, a board on it
            const P b = turned({p.x, p.y + 0.3f}, -10.0f);
            return any(stroke(p, {-0.9f, 0.36f}, {0.9f, 0.36f}, 0.12f), stroke(p, {-0.56f, 0.36f}, {-0.56f, 0.86f}, 0.1f), stroke(p, {0.56f, 0.36f}, {0.56f, 0.86f}, 0.1f),
                       path(b, {{-0.74f, -0.24f}, {-0.48f, -0.08f}, {0.48f, -0.08f}, {0.74f, -0.24f}}, 0.12f), circle(b, -0.34f, 0.2f, 0.16f), circle(b, 0.34f, 0.2f, 0.16f));
        }
        case Emblem::Ramp:   // a half pipe with its decks and copings
            return any(without(box(p, 0, 0.18f, 0.98f, 0.54f), ellipse(p, 0, -0.4f, 0.74f, 0.88f)), circle(p, -0.72f, -0.36f, 0.12f), circle(p, 0.72f, -0.36f, 0.12f), box(p, 0, 0.62f, 0.98f, 0.1f));
        case Emblem::Wing:   // three feathers from one shoulder
            return any(stroke(p, {-0.72f, 0.3f}, {0.82f, -0.66f}, 0.2f, 0.1f), stroke(p, {-0.62f, 0.42f}, {0.76f, -0.16f}, 0.18f, 0.1f), stroke(p, {-0.5f, 0.54f}, {0.56f, 0.3f}, 0.17f, 0.1f),
                       stroke(p, {-0.4f, 0.64f}, {0.24f, 0.7f}, 0.15f, 0.09f));
        case Emblem::Wall: {   // bricks
            float d = 1e9f;
            for (int row = 0; row < 3; ++row) {
                const float y = -0.58f + 0.58f * static_cast<float>(row);
                if (row == 1) {
                    d = any(d, box(p, -0.68f, y, 0.22f, 0.23f, 0.04f), box(p, 0, y, 0.38f, 0.23f, 0.04f), box(p, 0.68f, y, 0.22f, 0.23f, 0.04f));
                } else {
                    d = any(d, box(p, -0.47f, y, 0.42f, 0.23f, 0.04f), box(p, 0.47f, y, 0.42f, 0.23f, 0.04f));
                }
            }
            return d;
        }
        case Emblem::Lip: {   // a quarter pipe, a board standing on its lip
            const P b = turned({p.x + 0.02f, p.y + 0.34f}, -38.0f);
            return any(without(box(p, 0.16f, 0.45f, 0.8f, 0.47f), circle(p, -0.86f, -0.2f, 1.0f)), stroke(b, {-0.66f, -0.18f}, {0.66f, -0.18f}, 0.11f), circle(b, -0.38f, 0.07f, 0.15f), circle(b, 0.38f, 0.07f, 0.15f));
        }
        case Emblem::Flame: {
            const float outer = polygon(p, {{0.08f, -0.98f}, {0.2f, -0.72f}, {0.46f, -0.4f}, {0.66f, -0.02f}, {0.68f, 0.36f}, {0.5f, 0.7f}, {0.2f, 0.92f}, {-0.2f, 0.92f}, {-0.5f, 0.7f}, {-0.68f, 0.34f},
                                            {-0.64f, -0.04f}, {-0.46f, -0.38f}, {-0.36f, -0.1f}, {-0.22f, -0.12f}, {-0.1f, -0.42f}, {-0.02f, -0.72f}});
            return without(outer - 0.03f, polygon(p, {{0.06f, 0.02f}, {0.28f, 0.36f}, {0.3f, 0.58f}, {0.12f, 0.76f}, {-0.12f, 0.76f}, {-0.3f, 0.58f}, {-0.24f, 0.34f}, {-0.06f, 0.24f}}));
        }
        case Emblem::Star: return star(p, 0, 0.06f, 1.0f) - 0.02f;
        case Emblem::Chain: {   // two links, one through the other
            const P q = turned(p, -45.0f);
            const float a = std::fabs(box(q, -0.44f, 0, 0.44f, 0.3f, 0.3f)) - 0.11f, b = std::fabs(box(q, 0.44f, 0, 0.44f, 0.3f, 0.3f)) - 0.11f;
            const float over = both(b, -q.y) - 0.09f;   // the second passes over below, under above
            return any(without(a, over), both(b, -q.y), without(both(b, q.y), a - 0.09f));
        }
        case Emblem::Gap:   // an arrow from one block over to the other
            return any(box(p, -0.66f, 0.7f, 0.32f, 0.24f, 0.03f), box(p, 0.66f, 0.7f, 0.32f, 0.24f, 0.03f), arc(p, -0.06f, 0.06f, 0.6f, -178.0f, -48.0f, 0.12f),
                       polygon(p, {{0.76f, 0.24f}, {0.88f, -0.46f}, {0.16f, -0.16f}}));
        case Emblem::Stopwatch:
            return any(without(circle(p, 0, 0.16f, 0.78f), circle(p, 0, 0.16f, 0.56f)), box(p, 0, -0.76f, 0.13f, 0.18f), box(p, 0, -0.88f, 0.28f, 0.1f, 0.04f), stroke(p, {0.58f, -0.52f}, {0.72f, -0.66f}, 0.11f),
                       stroke(p, {0, 0.16f}, {0.26f, -0.12f}, 0.09f), circle(p, 0, 0.16f, 0.13f));
        case Emblem::Tape:   // a video tape: its window, two reels
            return any(without(box(p, 0, 0, 0.98f, 0.62f, 0.08f), box(p, 0, -0.02f, 0.78f, 0.3f, 0.28f)), without(circle(p, -0.44f, -0.02f, 0.2f), circle(p, -0.44f, -0.02f, 0.08f)),
                       without(circle(p, 0.44f, -0.02f, 0.2f), circle(p, 0.44f, -0.02f, 0.08f)));
        case Emblem::Letters: {   // a letter tile
            const float a = any(path(p, {{-0.4f, 0.52f}, {0, -0.52f}, {0.4f, 0.52f}}, 0.12f), stroke(p, {-0.24f, 0.2f}, {0.24f, 0.2f}, 0.1f));
            return without(box(p, 0, 0, 0.86f, 0.86f, 0.18f), a);
        }
        case Emblem::Medal: {   // on its ribbon, a 1 on it
            const float ribbon = any(polygon(p, {{-0.74f, -0.98f}, {-0.28f, -0.98f}, {0.12f, -0.2f}, {-0.3f, -0.1f}}), polygon(p, {{0.74f, -0.98f}, {0.28f, -0.98f}, {-0.12f, -0.2f}, {0.3f, -0.1f}}));
            return any(without(ribbon, circle(p, 0, 0.36f, 0.68f)), without(circle(p, 0, 0.36f, 0.58f), path(p, {{-0.12f, 0.16f}, {0.05f, 0.04f}, {0.05f, 0.68f}}, 0.09f)));
        }
        case Emblem::Cash:   // $
            return any(arc(p, 0, -0.34f, 0.36f, -270.0f, -20.0f, 0.13f), arc(p, 0, 0.38f, 0.36f, -90.0f, 160.0f, 0.13f), stroke(p, {0, -0.92f}, {0, 0.96f}, 0.08f));
        case Emblem::Pin: {
            const float drop = any(circle(p, 0, -0.32f, 0.62f), polygon(p, {{-0.58f, -0.1f}, {0.58f, -0.1f}, {0.05f, 0.96f}, {-0.05f, 0.96f}}));
            return without(drop, circle(p, 0, -0.32f, 0.26f));
        }
        case Emblem::Moon: return any(without(circle(p, -0.1f, 0, 0.88f), circle(p, 0.3f, -0.18f, 0.72f)), star(p, 0.5f, -0.26f, 0.34f));
        case Emblem::Bandage: {   // a plaster, its pad and holes
            const P q = turned(p, -45.0f);
            float holes = any(box(q, -0.38f, 0, 0.05f, 0.5f), box(q, 0.38f, 0, 0.05f, 0.5f));
            for (const float x : {-0.13f, 0.13f}) {
                holes = any(holes, circle(q, x, -0.13f, 0.075f), circle(q, x, 0.13f, 0.075f));
            }
            return without(box(q, 0, 0, 1.1f, 0.37f, 0.34f), holes);
        }
        case Emblem::Crown:
            return any(polygon(p, {{-0.88f, -0.42f}, {-0.42f, 0.02f}, {0, -0.66f}, {0.42f, 0.02f}, {0.88f, -0.42f}, {0.68f, 0.42f}, {-0.68f, 0.42f}}), box(p, 0, 0.68f, 0.68f, 0.12f, 0.03f), circle(p, -0.86f, -0.46f, 0.14f),
                       circle(p, 0, -0.72f, 0.16f), circle(p, 0.86f, -0.46f, 0.14f));
        case Emblem::Badge: {   // a shield with a star
            const float shield = polygon(p, {{0, -0.96f}, {0.3f, -0.78f}, {0.78f, -0.72f}, {0.76f, 0.06f}, {0.62f, 0.44f}, {0.36f, 0.74f}, {0, 0.96f}, {-0.36f, 0.74f}, {-0.62f, 0.44f}, {-0.76f, 0.06f}, {-0.78f, -0.72f}, {-0.3f, -0.78f}});
            return without(shield, star(p, 0, -0.06f, 0.52f));
        }
        case Emblem::Web: {   // the corner of one: four threads, three rounds hanging between them
            const float x = p.x + 0.84f, y = p.y + 0.84f, r = std::hypot(x, y);
            constexpr float kStep = kPi / 6.0f;
            const float a = std::clamp(std::atan2(y, x), 0.0f, kPi / 2.0f - 0.001f), side = a - (std::floor(a / kStep) + 0.5f) * kStep;   // from the middle between two threads
            float d = 1e9f;
            for (int k = 0; k < 4; ++k) {
                const float t = kStep * static_cast<float>(k);
                d = any(d, stroke(p, {-0.84f, -0.84f}, {-0.84f + 1.72f * std::cos(t), -0.84f + 1.72f * std::sin(t)}, 0.075f));
            }
            for (const float ring : {0.62f, 1.06f, 1.5f}) {
                d = any(d, both(std::fabs(r - ring * (0.88f + 1.75f * side * side)) - 0.07f, both(-x, -y)));
            }
            return d;
        }
        case Emblem::Bird:   // flying to the right, a wing up
            return any(polygon(p, {{-0.98f, 0.1f}, {-0.72f, 0.3f}, {-0.9f, 0.52f}, {-0.44f, 0.46f}, {-0.02f, 0.58f}, {0.38f, 0.4f}, {0.62f, 0.02f}, {0.98f, -0.04f}, {0.7f, -0.28f}, {0.44f, -0.28f}, {0.26f, -0.06f}, {0.08f, -0.5f},
                                   {-0.34f, -0.94f}, {-0.36f, -0.56f}, {-0.6f, -0.62f}, {-0.46f, -0.28f}, {-0.62f, -0.24f}, {-0.34f, 0.08f}}));
        case Emblem::Boombox: {
            const float body = without(box(p, 0, 0.22f, 0.98f, 0.56f, 0.1f), any(circle(p, -0.54f, 0.28f, 0.33f), circle(p, 0.54f, 0.28f, 0.33f), box(p, 0, 0.0f, 0.13f, 0.12f)));
            return any(body, circle(p, -0.54f, 0.28f, 0.17f), circle(p, 0.54f, 0.28f, 0.17f), path(p, {{-0.6f, -0.3f}, {-0.6f, -0.72f}, {0.6f, -0.72f}, {0.6f, -0.3f}}, 0.09f));
        }
        case Emblem::Pizza: {   // a slice
            const float slice = polygon(p, {{-0.76f, -0.38f}, {-0.4f, -0.5f}, {0, -0.54f}, {0.4f, -0.5f}, {0.76f, -0.38f}, {0, 0.96f}});
            const float toppings = any(circle(p, -0.3f, -0.18f, 0.17f), circle(p, 0.28f, -0.08f, 0.17f), circle(p, -0.04f, 0.36f, 0.15f));
            return any(without(slice, toppings), path(p, {{-0.84f, -0.62f}, {-0.44f, -0.76f}, {0, -0.81f}, {0.44f, -0.76f}, {0.84f, -0.62f}}, 0.13f));
        }
        case Emblem::Valve: {   // a hand wheel
            const float a = std::atan2(p.y, p.x), r = std::hypot(p.x, p.y), step = kPi / 3.0f, off = a - std::round(a / step) * step;
            const P q{r * std::cos(off), r * std::sin(off)};
            return any(std::fabs(r - 0.68f) - 0.12f, circle(p, 0, 0, 0.24f), stroke(q, {0, 0}, {0.7f, 0}, 0.075f), circle(q, 0.82f, 0, 0.15f));
        }
        case Emblem::Key: {
            const P q = turned(p, -45.0f);
            return any(without(circle(q, -0.6f, 0, 0.46f), circle(q, -0.68f, 0, 0.18f)), box(q, 0.42f, 0, 0.7f, 0.12f), box(q, 0.96f, 0.22f, 0.12f, 0.24f), box(q, 0.58f, 0.18f, 0.11f, 0.2f));
        }
        case Emblem::Plane: {   // an airliner from above, climbing to the right
            const P q = turned(p, 45.0f), m{std::fabs(q.x), q.y};
            return any(box(q, 0, 0, 0.15f, 1.0f, 0.15f), polygon(m, {{0, -0.32f}, {0.96f, 0.3f}, {0.96f, 0.52f}, {0, 0.2f}}), polygon(m, {{0, 0.58f}, {0.42f, 0.84f}, {0.42f, 1.0f}, {0, 0.86f}}));
        }
        case Emblem::Fish: {
            const float body = both(circle(p, 0.2f, 0.5f, 0.98f), circle(p, 0.2f, -0.5f, 0.98f));
            return without(any(body, polygon(p, {{-0.4f, 0}, {-0.98f, -0.5f}, {-0.8f, 0}, {-0.98f, 0.5f}})), any(circle(p, 0.62f, -0.1f, 0.1f), arc(p, 0.72f, 0, 0.5f, 145.0f, 215.0f, 0.045f)));
        }
    }
    return 1.0f;
}

// ---- the metals ----
struct Metal {
    Colour dark, mid, light, plate, ink;   // the plate the emblem lies on, the emblem
};
inline Metal metal(Grade grade, Look look) {
    if (look.locked) {
        return look.light_theme ? Metal{rgb(122, 125, 132), rgb(164, 167, 174), rgb(200, 203, 208), rgb(134, 137, 144), rgb(226, 228, 232)}
                                : Metal{rgb(44, 46, 52), rgb(82, 86, 94), rgb(122, 126, 136), rgb(36, 38, 44), rgb(164, 168, 178)};
    }
    switch (grade) {
        case Grade::Bronze: return {rgb(92, 44, 18), rgb(184, 108, 56), rgb(246, 184, 132), rgb(66, 31, 13), rgb(255, 214, 176)};
        case Grade::Silver: return {rgb(74, 80, 92), rgb(162, 169, 182), rgb(244, 247, 252), rgb(45, 50, 61), rgb(238, 242, 250)};
        case Grade::Gold: return {rgb(126, 78, 8), rgb(226, 168, 36), rgb(255, 238, 150), rgb(84, 50, 4), rgb(255, 236, 140)};
        case Grade::Platinum: break;
    }
    return {rgb(40, 84, 122), rgb(120, 186, 222), rgb(236, 252, 255), rgb(18, 48, 78), rgb(214, 246, 255)};
}

}  // namespace detail

// the grade's own colour, for a card's edge or its word
inline Colour colour(Grade grade, Look look = {}) {
    const detail::Metal m = detail::metal(grade, look);
    return look.light_theme && !look.locked ? detail::mix(m.dark, m.mid, 0.45f) : detail::mix(m.mid, m.light, 0.2f);
}

// the emblem alone, in one colour
inline Picture emblem(Emblem e, int size, Colour ink) {
    detail::Canvas canvas(std::max(size, 1));
    canvas.fill({0, 0}, {1, 1}, [&](detail::P p) { return detail::emblem_shape(e, {p.x * 2.24f - 1.12f, p.y * 2.24f - 1.12f}) / 2.24f; }, [&](detail::P) { return ink; });
    return canvas.picture();
}

// a cup of this grade; no emblem: the plate stays off too (the small cups beside a count)
inline Picture cup(Grade grade, std::optional<Emblem> emblem, int size, Look look = {}) {
    using namespace detail;
    const Metal m = metal(grade, look);
    Canvas canvas(std::max(size, 1));
    const float pixel = 1.0f / static_cast<float>(std::max(size, 1));
    const float line = std::max(0.011f, 0.35f * pixel);   // the dark outline's width

    // lit from the upper left: lighter to the top and left, a darker right side
    const auto shade = [&](float t) { return t < 0.5f ? mix(m.dark, m.mid, std::max(t, 0.0f) * 2.0f) : mix(m.mid, m.light, std::min(t, 1.0f) * 2.0f - 1.0f); };
    const auto lit = [&](float top, float bottom, float half) {
        return [=](P p) { return shade(0.80f - 0.42f * (p.y - top) / (bottom - top) - 0.24f * (p.x - 0.5f) / half); };
    };
    const auto dark = [&](P) { return m.dark; };
    const auto part = [&](P low, P high, auto&& shape, auto&& paint) {   // outline, then the metal
        canvas.fill({low.x - line, low.y - line}, {high.x + line, high.y + line}, [&](P p) { return shape(p) - line; }, dark);
        canvas.fill(low, high, shape, paint);
    };

    // where the grades differ: the rim, the bowl's foot, the stem, the base
    float rim = 0.09f, half = 0.335f, foot = 0.70f, plate_y = 0.355f, plate_r = 0.225f;
    if (grade == Grade::Silver) {
        half = 0.30f;
    } else if (grade == Grade::Gold) {
        rim = 0.062f, half = 0.275f, foot = 0.73f, plate_y = 0.325f;
    } else if (grade == Grade::Platinum) {
        rim = 0.235f, half = 0.29f, foot = 0.735f, plate_y = 0.465f, plate_r = 0.205f;
    }

    // the shadow it stands in
    if (size >= 24) {
        canvas.fill({0.1f, 0.88f}, {0.9f, 1.0f}, [](P p) { return (std::hypot((p.x - 0.5f) / 0.36f, (p.y - 0.942f) / 0.036f) - 0.8f) * 0.036f; }, [](P) { return Colour{}; }, look.light_theme ? 0.28f : 0.45f, 0.030f);
    }

    // what stands behind the bowl
    if (grade == Grade::Silver || grade == Grade::Platinum) {
        const float y = rim + 0.185f, r = 0.032f;
        const auto handles = [=](P p) {
            const P q{std::fabs(p.x - 0.5f), p.y};
            return std::fabs(ellipse(q, half - 0.01f, y, 0.165f, 0.145f)) - r;
        };
        part({0.0f, y - 0.19f}, {1.0f, y + 0.19f}, handles, lit(y - 0.17f, y + 0.2f, 0.6f));
    } else if (grade == Grade::Gold) {
        struct Feather {
            P from, to;
            float r0, r1;
        };
        static constexpr Feather kFeathers[] = {{{0.16f, 0.52f}, {0.31f, 0.485f}, 0.036f, 0.022f},
                                                {{0.18f, 0.43f}, {0.375f, 0.37f}, 0.042f, 0.024f},
                                                {{0.20f, 0.34f}, {0.425f, 0.245f}, 0.046f, 0.026f},
                                                {{0.22f, 0.25f}, {0.45f, 0.12f}, 0.048f, 0.026f}};
        for (const Feather& f : kFeathers) {
            const auto feather = [&](P p) { return stroke({std::fabs(p.x - 0.5f), p.y}, f.from, f.to, f.r0, f.r1); };
            part({0.0f, f.to.y - 0.06f}, {1.0f, f.from.y + 0.06f}, feather, lit(f.to.y - 0.04f, f.from.y + 0.10f, 0.7f));
        }
    }

    // the stem, the base
    if (grade == Grade::Platinum) {
        const Turned stem{{{foot - 0.03f, 0.085f}, {foot + 0.045f, 0.045f}, {foot + 0.085f, 0.13f}}};
        part({0.3f, foot - 0.04f}, {0.7f, foot + 0.09f}, stem, lit(foot - 0.05f, foot + 0.12f, 0.15f));
        const auto upper = [](P p) { return box(p, 0.5f, 0.845f, 0.225f, 0.032f, 0.008f); };
        const auto lower = [](P p) { return box(p, 0.5f, 0.915f, 0.315f, 0.040f, 0.008f); };
        part({0.15f, 0.87f}, {0.85f, 0.96f}, lower, lit(0.85f, 0.985f, 0.5f));
        part({0.25f, 0.81f}, {0.75f, 0.88f}, upper, lit(0.80f, 0.90f, 0.4f));
    } else {
        const Turned stem{{{foot - 0.03f, 0.08f}, {foot + 0.07f, 0.04f}, {0.87f, 0.10f}}};
        part({0.35f, foot - 0.04f}, {0.65f, 0.88f}, stem, lit(foot - 0.05f, 0.92f, 0.14f));
        const float wide = grade == Grade::Bronze ? 0.21f : 0.235f;
        const auto base = [=](P p) { return box(p, 0.5f, 0.905f, wide, 0.040f, 0.03f); };
        part({0.2f, 0.86f}, {0.8f, 0.95f}, base, lit(0.85f, 0.97f, 0.4f));
    }

    // the bowl: its side, one highlight, the rim round its mouth
    const Turned bowl{{{rim, half}, {rim + (foot - rim) * 0.35f, half * 0.96f}, {rim + (foot - rim) * 0.65f, half * 0.80f}, {rim + (foot - rim) * 0.87f, half * 0.47f}, {foot, 0.065f}}};
    part({0.5f - half, rim}, {0.5f + half, foot}, bowl, lit(rim, foot, half));
    const float shine = 0.5f - half * 0.80f;
    canvas.fill({shine - 0.05f, rim}, {shine + 0.1f, foot}, [&](P p) { return both(stroke(p, {shine, rim + 0.09f}, {shine + 0.035f, rim + (foot - rim) * 0.58f}, 0.018f), bowl(p) + 0.01f); }, [&](P) { return m.light; },
                look.locked ? 0.35f : 0.85f, 0.022f);
    const auto lip = [=](P p) { return ellipse(p, 0.5f, rim, half + 0.02f, 0.042f); };
    part({0.45f - half, rim - 0.05f}, {0.55f + half, rim + 0.05f}, lip, lit(rim - 0.09f, rim + 0.09f, half * 1.6f));
    canvas.fill({0.5f - half, rim - 0.03f}, {0.5f + half, rim + 0.03f}, [=](P p) { return ellipse(p, 0.5f, rim - 0.002f, half - 0.02f, 0.021f); }, [&](P p) { return mix(m.dark, m.mid, 0.2f + 0.5f * (p.x - 0.5f + half)); });

    if (grade == Grade::Platinum) {   // the star, standing in the mouth
        const auto top = [](P p) { return star(p, 0.5f, 0.138f, 0.115f, 0.46f) - 0.004f; };
        part({0.36f, 0.0f}, {0.64f, 0.25f}, top, lit(-0.02f, 0.26f, 0.2f));
    }

    if (emblem) {
        const auto ring = [&](P p) { return circle(p, 0.5f, plate_y, plate_r + 0.017f); };
        const P low{0.5f - plate_r - 0.02f, plate_y - plate_r - 0.02f}, high{0.5f + plate_r + 0.02f, plate_y + plate_r + 0.02f};
        canvas.fill(low, high, ring, [&](P p) { return shade(0.35f + 1.3f * (p.y - plate_y + plate_r) / (2.0f * plate_r) * 0.5f); });   // sunk in: lit from below
        canvas.fill(low, high, [&](P p) { return circle(p, 0.5f, plate_y, plate_r); }, [&](P) { return m.plate; });
        const float k = plate_r * 0.76f;   // the emblem's corners stay on the plate
        canvas.fill(low, high, [&](P p) { return emblem_shape(*emblem, {(p.x - 0.5f) / k, (p.y - plate_y) / k}) * k; }, [&](P) { return m.ink; });
    }
    return canvas.picture();
}

// a trophy's own picture (its place in kRows)
inline Picture cup(std::size_t trophy, int size, Look look = {}) { return cup(kRows[trophy].grade, kRows[trophy].emblem, size, look); }

}  // namespace opentony::trophies::art
