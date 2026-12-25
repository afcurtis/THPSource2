// Not retail: First person, the sixth of the launcher's camera views (core_display.cpp kCameraCycle, OT_CAMERA_VIEWS): the picture from the skater's eyes. The game's follow camera runs on
// under it, unseen (the steering and the sounds ask it); CoreKit::render_stage puts this one in the view's record, as a ride does its own. In each skater's model the head is the bone of the
// bank's place 15, its joint the neck, the face towards -z, the crown -y: the eyes are at one place in it for all of them.
//
// The person's choice (2026-12-25): the view goes with the skater, tipping and rolling with the head through flips, spins and bails, softened so small bumps do not shake it. A crouch
// looks 40 to 60 degrees down and a push swings the head, so what little the head does by itself counts for a third; what a trick turns him over by counts whole, and so does all of a bail.
#pragma once

#include "kart_physics.hpp"
#include "pc_platform.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace opentony::runtime::first_person {

using kart::Axes;
using kart::Hit;
using kart::Line;
using kart::Quat;
using kart::Vec;

inline constexpr int kView = 5;                   // the camera's id (camera_choice.hpp)
inline constexpr std::uint32_t kHeadBone = 15;    // sk2anim's order
inline constexpr Vec kEyes{0.0, -10.0, -15.0};    // from the neck, in the head's axes, world units

struct Input {
    Axes body;                 // the skater as drawn: left, down, back, unit columns
    Axes head;                 // his head's bone in the world
    Vec neck;                  // its joint
    Vec middle;                // his own place: always on the open side of what he stands on or rides by
    bool limp = false;         // he has bailed: the view is his head's own
    double yaw = 0.0;          // the free look, radians: right
    double pitch = 0.0;        // and down
};

// A turn from its three columns (unit, square to each other, right-handed)
[[nodiscard]] Quat quat_of(const Axes& a);

class Eyes {
public:
    // The next call to advance starts afresh: a start, a retry, a teleport, the view chosen
    void cut() { cut_ = true; }
    void advance(double seconds, const Input& in, const Line& line);

    [[nodiscard]] Vec place() const { return place_; }
    [[nodiscard]] Vec right() const { return right_; }
    [[nodiscard]] Vec down() const { return down_; }
    [[nodiscard]] Vec forward() const { return forward_; }

private:
    bool cut_ = true;
    Quat turn_;                // the view's, softened
    double limp_ = 0.0;        // 0..1: how far the view is his head's own
    double reach_ = 1.0;       // how much of the way from his middle to his eyes is free
    Vec offset_;               // the eyes from the skater's place, in his axes, softened
    Vec place_, right_{1, 0, 0}, down_{0, 1, 0}, forward_{0, 0, 1};
};

// Whether the picture of viewport `index` is First person's this frame; then the view's record is set and the head's part marked as not drawn until end_view
class Play : public pcplatform::PcKit {
public:
    using PcKit::PcKit;

    [[nodiscard]] bool begin_view(std::uint32_t view, std::uint32_t index);
    void end_view(std::uint32_t index);
};
// Another camera, or a level's start
void forget();

}  // namespace opentony::runtime::first_person
