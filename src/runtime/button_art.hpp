// The controller buttons' pictures (button_prompts.hpp): drawn in code at any size, as the trophies are (src/launcher/trophy_art.hpp), so they are sharp at 720p and at 4K. No
// asset files, no copied art, no maker's logo; every function is pure. The Original PSX set's art is the game's own: button_original.hpp.
//
// Shapes are signed distances (below 0 inside) in a box y -1..1, x -aspect..aspect, y down, painted back to front with an edge one pixel soft. A dark rim stands out on a
// light background, a light ring inside it on a dark one. Check a change by eye: scripts/play/shots/button_sheet.sh. Test: button_prompts_test.cpp.
#pragma once

#include "button_prompts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace opentony::runtime::prompts::art {

struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint32_t> argb;   // 0xAARRGGBB, the alpha not multiplied in, rows top first
};

namespace detail {

constexpr std::uint32_t kRim = 0x101216, kRing = 0xb9bec7, kPlate = 0x2c3038, kInk = 0xf4f5f7;
constexpr float kEdge = 0.97f, kBorder = 0.09f, kLine = 0.09f, kMark = 0.095f;

struct P {
    float x, y;
};
inline float disc(P p, float x, float y, float r) { return std::hypot(p.x - x, p.y - y) - r; }
inline float box(P p, float x, float y, float hx, float hy, float round) {
    const float dx = std::fabs(p.x - x) - hx + round, dy = std::fabs(p.y - y) - hy + round;
    return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - round;
}
inline float stroke(P p, P a, P b, float r) {
    const float dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
    const float t = length > 0.0f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length, 0.0f, 1.0f) : 0.0f;
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy) - r;
}
inline float path(P p, std::initializer_list<P> points, float r) {
    float d = 1e9f;
    for (const P* k = points.begin(); k + 1 != points.end(); ++k) {
        d = std::min(d, stroke(p, k[0], k[1], r));
    }
    return d;
}
// the letters and digits the buttons carry, in a box about 0.7 wide and 1 high about the middle
inline float letter(P p, char c, float r) {
    switch (c) {
    case 'A': return std::min(path(p, {{-0.38f, 0.5f}, {0.0f, -0.5f}, {0.38f, 0.5f}}, r), stroke(p, {-0.25f, 0.18f}, {0.25f, 0.18f}, r));
    case 'B':
        return std::min(path(p, {{0.02f, -0.02f}, {-0.3f, -0.02f}, {-0.3f, -0.5f}, {0.04f, -0.5f}, {0.2f, -0.43f}, {0.26f, -0.27f}, {0.2f, -0.1f}, {0.02f, -0.02f}}, r),
                        path(p, {{-0.3f, -0.02f}, {-0.3f, 0.5f}, {0.08f, 0.5f}, {0.26f, 0.42f}, {0.33f, 0.24f}, {0.26f, 0.06f}, {0.06f, -0.02f}}, r));
    case 'X': return std::min(stroke(p, {-0.35f, -0.5f}, {0.35f, 0.5f}, r), stroke(p, {-0.35f, 0.5f}, {0.35f, -0.5f}, r));
    case 'Y': return std::min(path(p, {{-0.36f, -0.5f}, {0.0f, 0.02f}, {0.36f, -0.5f}}, r), stroke(p, {0.0f, 0.02f}, {0.0f, 0.5f}, r));
    case 'L': return path(p, {{-0.24f, -0.5f}, {-0.24f, 0.5f}, {0.28f, 0.5f}}, r);
    case 'R':
        return std::min(path(p, {{-0.28f, 0.5f}, {-0.28f, -0.5f}, {0.06f, -0.5f}, {0.23f, -0.42f}, {0.29f, -0.24f}, {0.23f, -0.05f}, {0.06f, 0.03f}, {-0.28f, 0.03f}}, r),
                        stroke(p, {0.04f, 0.03f}, {0.3f, 0.5f}, r));
    case 'T': return std::min(stroke(p, {-0.32f, -0.5f}, {0.32f, -0.5f}, r), stroke(p, {0.0f, -0.5f}, {0.0f, 0.5f}, r));
    case 'Z': return path(p, {{-0.3f, -0.5f}, {0.3f, -0.5f}, {-0.3f, 0.5f}, {0.3f, 0.5f}}, r);
    case '1': return path(p, {{-0.17f, -0.32f}, {0.06f, -0.5f}, {0.06f, 0.5f}}, r);
    case '2': return path(p, {{-0.27f, -0.32f}, {-0.16f, -0.46f}, {0.02f, -0.5f}, {0.2f, -0.43f}, {0.26f, -0.26f}, {0.18f, -0.06f}, {-0.28f, 0.5f}, {0.29f, 0.5f}}, r);
    default: return 1e9f;
    }
}
inline float letter_at(P p, char c, float x, float y, float size, float r) { return letter({(p.x - x) / size, (p.y - y) / size}, c, r / size) * size; }

}  // namespace detail

class Painter {
public:
    Painter(int width, int height, float aspect) : aspect_(aspect), out_{width, height, std::vector<std::uint32_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0)} {}
    template <typename Shape>
    void fill(std::uint32_t rgb, const Shape& shape) {
        const float unit = static_cast<float>(out_.height) * 0.5f;   // pixels to 1.0 of the shapes
        for (int y = 0; y < out_.height; ++y) {
            for (int x = 0; x < out_.width; ++x) {
                const detail::P p{((static_cast<float>(x) + 0.5f) / static_cast<float>(out_.width) * 2.0f - 1.0f) * aspect_, (static_cast<float>(y) + 0.5f) / unit - 1.0f};
                const float cover = std::clamp(0.5f - shape(p) * unit, 0.0f, 1.0f);
                if (cover > 0.0f) {
                    over(out_.argb[static_cast<std::size_t>(y) * static_cast<std::size_t>(out_.width) + static_cast<std::size_t>(x)], rgb, cover);
                }
            }
        }
    }
    [[nodiscard]] Picture take() {
        // the clear pixels take the rim's colour, so a scaled edge has no bright fringe
        for (std::uint32_t& texel : out_.argb) {
            texel = (texel >> 24) == 0 ? 0x00101216u : texel;
        }
        return std::move(out_);
    }

private:
    static void over(std::uint32_t& texel, std::uint32_t rgb, float cover) {
        const float under = static_cast<float>(texel >> 24) / 255.0f, alpha = cover + under * (1.0f - cover);
        std::uint32_t out = static_cast<std::uint32_t>(alpha * 255.0f + 0.5f) << 24;
        for (int shift = 0; shift < 24; shift += 8) {
            const float top = static_cast<float>((rgb >> shift) & 0xffu), below = static_cast<float>((texel >> shift) & 0xffu);
            out |= static_cast<std::uint32_t>((top * cover + below * under * (1.0f - cover)) / alpha + 0.5f) << shift;
        }
        texel = out;
    }
    float aspect_;
    Picture out_;
};

inline Picture picture(int number, int height) {
    using namespace detail;
    const float wide = number >= kPsxShared ? 1.0f : aspect(number);
    number = number >= kPsxShared ? number - kSharedCount : number;   // (the PSX set's d-pad and sticks: what stands in for a picture that is not there)
    height = std::max(height, 4);
    Painter paint(std::max(4, static_cast<int>(std::lround(static_cast<float>(height) * wide))), height, wide);
    // a plate: the dark rim, the light ring, the face
    const auto plate = [&](auto shape, std::uint32_t face, std::uint32_t ring = kRing) {
        paint.fill(kRim, shape);
        paint.fill(ring, [&](P p) { return shape(p) + kBorder; });
        paint.fill(face, [&](P p) { return shape(p) + 2.0f * kBorder; });
    };
    const auto round_plate = [&](std::uint32_t face, std::uint32_t ring = kRing) { plate([](P p) { return disc(p, 0.0f, 0.0f, kEdge); }, face, ring); };

    if (number >= kSetCount * kButtons) {   // the d-pad and the sticks
        const int shared = number - kSetCount * kButtons;
        if (shared == kMoveLeftStick || shared == kMoveRightStick) {
            round_plate(kPlate);
            paint.fill(kInk, [](P p) { return std::fabs(disc(p, 0.0f, 0.0f, 0.6f)) - 0.05f; });
            paint.fill(kInk, [&](P p) { return letter_at(p, shared == kMoveLeftStick ? 'L' : 'R', 0.0f, 0.0f, 0.62f, 0.085f); });
            return paint.take();
        }
        const auto arms = [](P p) { return std::min(box(p, 0.0f, 0.0f, 0.95f, 0.43f, 0.12f), box(p, 0.0f, 0.0f, 0.43f, 0.95f, 0.12f)); };
        plate(arms, 0x4a505b);
        const auto arm = [&](float x, float y) {   // an arm lit, as an arrow head
            paint.fill(0xffffff, [&](P p) {
                const float along = p.x * x + p.y * y, across = std::fabs(p.x * y - p.y * x);
                return std::max(0.38f - along, (across + (along - 0.76f) * 0.62f) * 0.85f);
            });
        };
        const bool up = shared == kDpad || shared == kDpadVertical || shared == kDpadUp, down = shared == kDpad || shared == kDpadVertical || shared == kDpadDown;
        const bool left = shared == kDpad || shared == kDpadHorizontal || shared == kDpadLeft, right = shared == kDpad || shared == kDpadHorizontal || shared == kDpadRight;
        if (up) { arm(0.0f, -1.0f); }
        if (down) { arm(0.0f, 1.0f); }
        if (left) { arm(-1.0f, 0.0f); }
        if (right) { arm(1.0f, 0.0f); }
        return paint.take();
    }

    const Set set = static_cast<Set>(number / kButtons);
    const int button = number % kButtons;
    const bool playstation = set == Set::kPlayStation || set == Set::kOriginalPsx;
    switch (button) {
    case kLeftShoulder:
    case kRightShoulder:
    case kLeftTrigger:
    case kRightTrigger: {
        const bool trigger = button == kLeftTrigger || button == kRightTrigger;
        plate([&](P p) {   // a trigger is rounder at its top
            return trigger && p.y < 0.0f ? box(p, 0.0f, 0.0f, wide * 0.97f, 0.86f, 0.75f) : box(p, 0.0f, 0.0f, wide * 0.97f, 0.86f, 0.32f);
        }, kPlate);
        const char* text = name(set, button);
        const bool one = text[1] == '\0';
        const float size = 0.86f, step = 0.38f;
        paint.fill(kInk, [&](P p) { return letter_at(p, text[0], one ? 0.0f : -step, 0.0f, size, kLine); });
        if (!one) {
            paint.fill(kInk, [&](P p) { return letter_at(p, text[1], step + 0.02f, 0.0f, size, kLine); });
        }
        return paint.take();
    }
    case kLeftStick:
    case kRightStick:   // a click: the stick from above, an arrow pressing on it
        round_plate(kPlate);
        paint.fill(kInk, [&](P p) { return letter_at(p, button == kLeftStick ? 'L' : 'R', 0.0f, 0.2f, 0.62f, 0.085f); });
        paint.fill(kInk, [](P p) { return std::max({-0.66f - p.y, p.y + 0.3f, (std::fabs(p.x) + (p.y + 0.3f) * 0.95f) * 0.72f}); });
        return paint.take();
    case kStart:
    case kBack:
        if (set == Set::kNintendo) {
            round_plate(kPlate);
            paint.fill(kInk, [&](P p) {
                const float across = box(p, 0.0f, 0.0f, 0.5f, 0.13f, 0.02f);
                return button == kStart ? std::min(across, box(p, 0.0f, 0.0f, 0.13f, 0.5f, 0.02f)) : across;
            });
        } else if (playstation) {   // a narrow upright button; three lines beside Options, three rays over Create
            round_plate(kPlate);
            if (button == kStart) {
                paint.fill(kInk, [](P p) { return std::min({stroke(p, {-0.38f, -0.32f}, {0.38f, -0.32f}, 0.075f), stroke(p, {-0.38f, 0.0f}, {0.38f, 0.0f}, 0.075f), stroke(p, {-0.38f, 0.32f}, {0.38f, 0.32f}, 0.075f)}); });
            } else {
                paint.fill(kInk, [](P p) { return std::min({stroke(p, {0.0f, -0.46f}, {0.0f, -0.12f}, 0.075f), stroke(p, {-0.44f, -0.3f}, {-0.2f, -0.04f}, 0.075f), stroke(p, {0.44f, -0.3f}, {0.2f, -0.04f}, 0.075f), stroke(p, {-0.3f, 0.36f}, {0.3f, 0.36f}, 0.09f)}); });
            }
        } else {   // Xbox: Menu's three lines, View's two windows
            round_plate(kPlate);
            if (button == kStart) {
                paint.fill(kInk, [](P p) { return std::min({stroke(p, {-0.4f, -0.3f}, {0.4f, -0.3f}, 0.08f), stroke(p, {-0.4f, 0.0f}, {0.4f, 0.0f}, 0.08f), stroke(p, {-0.4f, 0.3f}, {0.4f, 0.3f}, 0.08f)}); });
            } else {
                paint.fill(kInk, [](P p) { return std::fabs(box(p, -0.13f, -0.13f, 0.32f, 0.26f, 0.04f)) - 0.065f; });
                paint.fill(kPlate, [](P p) { return box(p, 0.15f, 0.15f, 0.44f, 0.38f, 0.04f); });
                paint.fill(kInk, [](P p) { return std::fabs(box(p, 0.15f, 0.15f, 0.32f, 0.26f, 0.04f)) - 0.065f; });
            }
        }
        return paint.take();
    default:
        break;
    }
    // the four face buttons
    if (playstation) {
        round_plate(0x22252c);
        switch (button) {
        case kSouth: paint.fill(0x8fc0f5, [](P p) { return std::min(stroke(p, {-0.38f, -0.38f}, {0.38f, 0.38f}, kMark), stroke(p, {-0.38f, 0.38f}, {0.38f, -0.38f}, kMark)); }); break;
        case kEast: paint.fill(0xff6f6f, [](P p) { return std::fabs(disc(p, 0.0f, 0.0f, 0.42f)) - kMark; }); break;
        case kWest: paint.fill(0xf28be0, [](P p) { return std::fabs(box(p, 0.0f, 0.0f, 0.37f, 0.37f, 0.02f)) - kMark; }); break;
        default: paint.fill(0x4fdcab, [](P p) { return path(p, {{0.0f, -0.5f}, {0.45f, 0.29f}, {-0.45f, 0.29f}, {0.0f, -0.5f}}, kMark); }); break;
        }
        return paint.take();
    }
    if (set == Set::kNintendo) {
        round_plate(kPlate);
    } else {
        round_plate(button == kSouth ? 0x2f9a35 : button == kEast ? 0xcf352f : button == kWest ? 0x2367d3 : 0xd79a0c, 0xe6e8ec);
    }
    paint.fill(0xffffff, [&](P p) { return letter_at(p, name(set, button)[0], 0.0f, 0.0f, 0.95f, 0.115f); });
    return paint.take();
}

}  // namespace opentony::runtime::prompts::art
