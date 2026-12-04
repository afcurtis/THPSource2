// Sub-frame animation poses above 30 fps (count_30hz only).
//
// The game's animations are authored at 30 frames a second: a rate of 0x10000 at a frame scale of 256 moves the cursor one frame per 30 Hz frame. Above 30 fps the cursor
// (AnimationCursor: the frame at +0xf4, the fraction at +0x104) does move by a part of a frame each frame (a half at 60, a quarter at 120, an eighth at 240), but the
// pose was built from the whole frame alone, so a skater's limbs stepped at 30 Hz while the body, the board's path and the camera moved every frame. Here the renderer is
// told how far between the frame and the next one the cursor stands, and blends the two. With count_30hz off (30 fps, the retail replay) every answer is "no blend" and
// nothing new is read.
#pragma once

#include "frame_pacing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>

namespace opentony::runtime::animsubframe {

// A bone's offset from its parent is the bone's length: in a skeleton it hardly changes from frame to frame. One that moves by more than a quarter of itself (and by more
// than 8 units) in one 30 Hz frame is the animation moving or tucking the part away on purpose, a cut the old 30 Hz pose showed as a pop: blending it would slide the part
// through the body or off to one side. The root is left out (its offset is the whole body's motion).
inline bool offset_jumps(const std::int16_t (&a)[3], const std::int16_t (&b)[3]) {
    std::int32_t jump = 0;
    std::int32_t size = 0;
    for (int k = 0; k < 3; ++k) {
        const std::int32_t d = std::abs(static_cast<std::int32_t>(b[k]) - static_cast<std::int32_t>(a[k]));
        jump = std::max(jump, d);
        size = std::max({size, std::abs(static_cast<std::int32_t>(a[k])), std::abs(static_cast<std::int32_t>(b[k]))});
    }
    return jump > 8 && jump * 4 > size;
}

// A pose position set from outside the cursor: the skater's lean (Skater_UpdateHeading) restarts its animation on one frame each frame (a range request from the frame to itself,
// which leaves the fraction 0 and the cursor at its endpoint), so the part of a frame it has moved is kept here, by the model's address. Valid only while the model still shows that
// animation and frame with a zero cursor fraction; the heading update clears it each time it runs.
struct PoseOverride {
    std::uint16_t anim = 0;
    std::int16_t frame = 0;
    std::uint16_t fraction = 0;   // Q16
};

inline std::unordered_map<std::uint32_t, PoseOverride>& pose_overrides() {
    static std::unordered_map<std::uint32_t, PoseOverride> value;
    return value;
}

inline void set_override(std::uint32_t model, std::uint16_t anim, std::int16_t frame, std::uint16_t fraction) {
    if (fraction == 0) {
        pose_overrides().erase(model);
        return;
    }
    pose_overrides()[model] = PoseOverride{anim, frame, fraction};
}

inline void clear_override(std::uint32_t model) {
    if (!pose_overrides().empty()) {
        pose_overrides().erase(model);
    }
}

struct SubFrame {
    std::uint32_t weight = 0;   // Q16 share of the next frame; 0: draw `frame` as it is
    std::int32_t next = 0;      // the frame to blend toward
};

// The cursor fields: frame (+0xf4), anim (+0xf6), mode (+0xf8), endpoint (+0x101), fraction (+0x104); `frames` is the animation's frame count.
// The cursor's true position is frame + fraction / 65536 whichever way it plays (a reverse step subtracts from the packed 16.16 value), so the next frame is always frame + 1.
inline SubFrame sub_frame(std::uint32_t model, std::int32_t frame, std::uint16_t anim, std::uint8_t mode, std::int8_t endpoint, std::uint16_t fraction, std::int32_t frames) {
    SubFrame none{};
    if (!framepacing::pacing().count_30hz || frame < 0 || frame >= frames) {
        return none;
    }
    std::uint32_t weight = fraction;
    bool from_override = false;
    if (fraction == 0 && !pose_overrides().empty()) {
        const auto found = pose_overrides().find(model);
        if (found != pose_overrides().end() && found->second.anim == anim && found->second.frame == frame) {
            weight = found->second.fraction;
            from_override = true;
        }
    }
    if (weight == 0) {
        return none;
    }
    if (!from_override) {
        // Hold (2) and the clock ping-pong (3) place the frame themselves and leave a stale fraction; Stop (0) and Reverse (4) clamp the frame to the endpoint and keep the low half
        if (mode == 2 || mode == 3) {
            return none;
        }
        if ((mode == 0 || mode == 4) && frame == static_cast<std::int32_t>(endpoint)) {
            return none;
        }
    }
    std::int32_t next = frame + 1;
    if (next >= frames) {
        if (mode != 1) {   // only a looping animation goes on from its last frame to its first
            return none;
        }
        next = 0;
    }
    return SubFrame{weight, next};
}

// A bone's rotation between two frames. The frames store Euler angles (Y, X, Z), and two very different triples can be the same orientation (y + 2048, 2048 - x, z + 2048 is
// the same turn as y, x, z): an animation that switches between them from one frame to the next is still smooth at 30 fps, but blending the three angles one by one swings
// the bone through orientations it never has (up to a half turn: a hand drawn inside out, and culled). So the two rotation matrices (Q12, nine shorts, built by the game's own
// routine) are blended as quaternions along the shortest turn. A turn of more than 90 degrees in one 30 Hz frame is a cut in the animation, not motion: `false`, draw frame a.
inline bool blend_rotation(const std::int16_t (&a)[9], const std::int16_t (&b)[9], std::uint32_t weight, std::int16_t (&out)[9]) {
    struct Quat {
        double w, x, y, z;
    };
    const auto to_quat = [](const std::int16_t (&m)[9]) {
        double r[9];
        for (int k = 0; k < 9; ++k) {
            r[k] = m[k] / 4096.0;
        }
        Quat q{};
        const double trace = r[0] + r[4] + r[8];
        if (trace > 0.0) {
            const double s = std::sqrt(trace + 1.0) * 2.0;
            q = {0.25 * s, (r[7] - r[5]) / s, (r[2] - r[6]) / s, (r[3] - r[1]) / s};
        } else if (r[0] > r[4] && r[0] > r[8]) {
            const double s = std::sqrt(std::max(1.0 + r[0] - r[4] - r[8], 1e-12)) * 2.0;
            q = {(r[7] - r[5]) / s, 0.25 * s, (r[1] + r[3]) / s, (r[2] + r[6]) / s};
        } else if (r[4] > r[8]) {
            const double s = std::sqrt(std::max(1.0 + r[4] - r[0] - r[8], 1e-12)) * 2.0;
            q = {(r[2] - r[6]) / s, (r[1] + r[3]) / s, 0.25 * s, (r[5] + r[7]) / s};
        } else {
            const double s = std::sqrt(std::max(1.0 + r[8] - r[0] - r[4], 1e-12)) * 2.0;
            q = {(r[3] - r[1]) / s, (r[2] + r[6]) / s, (r[5] + r[7]) / s, 0.25 * s};
        }
        const double n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
        if (n > 0.0) {
            q = {q.w / n, q.x / n, q.y / n, q.z / n};
        }
        return q;
    };
    const Quat qa = to_quat(a);
    Quat qb = to_quat(b);
    double dot = qa.w * qb.w + qa.x * qb.x + qa.y * qb.y + qa.z * qb.z;
    if (dot < 0.0) {   // the same turn the other way round the sphere: take the short one
        qb = {-qb.w, -qb.x, -qb.y, -qb.z};
        dot = -dot;
    }
    if (dot < 0.70710678) {   // more than 90 degrees apart
        return false;
    }
    const double t = weight / 65536.0;
    double ka = 1.0 - t;
    double kb = t;
    if (dot < 0.9995) {
        const double theta = std::acos(dot);
        const double sine = std::sin(theta);
        ka = std::sin((1.0 - t) * theta) / sine;
        kb = std::sin(t * theta) / sine;
    }
    Quat q{ka * qa.w + kb * qb.w, ka * qa.x + kb * qb.x, ka * qa.y + kb * qb.y, ka * qa.z + kb * qb.z};
    const double n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    q = {q.w / n, q.x / n, q.y / n, q.z / n};
    const double r[9] = {1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w),     2 * (q.x * q.z + q.y * q.w),
                         2 * (q.x * q.y + q.z * q.w),     1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w),
                         2 * (q.x * q.z - q.y * q.w),     2 * (q.y * q.z + q.x * q.w),     1 - 2 * (q.x * q.x + q.y * q.y)};
    for (int k = 0; k < 9; ++k) {
        const long v = std::lround(r[k] * 4096.0);
        out[k] = static_cast<std::int16_t>(v > 0x7fff ? 0x7fff : (v < -0x8000 ? -0x8000 : v));
    }
    return true;
}

// a + (b - a) x weight, rounded toward a
inline std::int16_t blend_linear(std::int16_t a, std::int16_t b, std::uint32_t weight) {
    const std::int64_t delta = static_cast<std::int64_t>(b) - static_cast<std::int64_t>(a);
    return static_cast<std::int16_t>(a + static_cast<std::int32_t>((delta * weight) / 0x10000));
}

}  // namespace opentony::runtime::animsubframe
