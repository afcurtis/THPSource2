// See kart_camera.hpp.
#include "kart_camera.hpp"

#include <algorithm>

namespace opentony::runtime::kart {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kWallGap = 18.0;                 // kept from what stands behind it
constexpr Vec kEye{32.0, -45.0, 24.0};            // the driver's eyes, in the model's axes

struct Framing {
    double back, height, aim;                     // behind the cart's middle, above it, and how far above it the camera looks
};
// (the far one 5 degrees lower round the cart than at first, the person's ask: what a little of the right stick upwards gave)
constexpr Framing kFramings[2] = {{350.0, 158.0, 56.0}, {510.0, 164.0, 64.0}};
constexpr double kBackAtSpeed = 70.0;             // further back at the top speed

double soft(double rate, double seconds) { return 1.0 - std::exp(-rate * seconds); }
double around(double angle) { return std::remainder(angle, 2.0 * kPi); }
double clamp(double v, double low, double high) { return std::min(std::max(v, low), high); }

Quat multiply(const Quat& a, const Quat& b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
Quat of_turn(Vec by) {
    const double angle = length(by);
    if (angle < 1e-12) {
        return {};
    }
    const double s = std::sin(angle / 2.0) / angle;
    return {std::cos(angle / 2.0), by.x * s, by.y * s, by.z * s};
}

}  // namespace

void Camera::aim(Vec forward, Vec down) {
    forward_ = unit(forward);
    right_ = unit(cross(down, forward_));
    down_ = cross(forward_, right_);
}

void Camera::advance(double seconds, const CameraInput& in, const Line& line) {
    look_x_ += (clamp(in.look_x, -1.0, 1.0) - look_x_) * soft(9.0, seconds);
    look_y_ += (clamp(in.look_y, -1.0, 1.0) - look_y_) * soft(9.0, seconds);
    if (cut_) {
        look_x_ = look_y_ = 0.0;
        wide_ = 1.0;
    }
    wide_ += ((in.boosting ? 1.13 : 1.0) - wide_) * soft(in.boosting ? 5.0 : 2.5, seconds);
    if (view_ == View::kSeat) {
        seat(seconds, in);
    } else {
        chase(seconds, in, line);
    }
    cut_ = false;
}

void Camera::chase(double seconds, const CameraInput& in, const Line& line) {
    const Framing& f = kFramings[view_ == View::kFar ? 1 : 0];
    const Vec along{in.speed.x, 0.0, in.speed.z};
    const double pace = length(along);
    // Which way: where it goes. Slow, or backwards on its wheels, the way it faces, so a short reverse does not swing the view round; in the air only where it goes, so a spin is seen.
    Vec way = in.heading;
    bool still = false;
    if (in.wheels_down == 0) {
        still = pace < 500.0;                     // (up a quarter pipe and back: it does not turn round for that)
        way = along;
    } else {
        const double with = pace > 1.0 ? dot(along, in.heading) / pace : 1.0;
        const double share = clamp((pace - 150.0) / 450.0, 0.0, 1.0) * clamp((with + 0.35) / 0.35, 0.0, 1.0);
        way = in.heading * (1.0 - share) + along * (pace > 1.0 ? share / pace : 0.0);
        still = length(way) < 0.1;
    }
    const double wanted = std::atan2(way.x, way.z);
    // a spring without a swing: it starts to turn softly and arrives softly
    constexpr double kSpring = 5.2;
    if (cut_) {
        yaw_ = std::atan2(in.heading.x, in.heading.z);
        yaw_speed_ = 0.0;
        height_ = in.pose.place.y;
        slope_ = 0.0;
        lift_ = 0.0;
        back_ = f.back;
    } else {
        const double gap = still ? 0.0 : around(wanted - yaw_);
        const double e = std::exp(-kSpring * seconds);
        // (critically damped, exact for any step: the same at 30 and 240 fps)
        const double c = -yaw_speed_ + kSpring * gap;
        const double left = (gap + c * seconds) * e;
        yaw_speed_ = clamp((c * kSpring * seconds + yaw_speed_) * e, -3.2, 3.2);
        yaw_ = around(yaw_ + gap - left);
        const double hill = in.wheels_down >= 3 && pace > 120.0 ? clamp(-in.speed.y / pace, -0.7, 0.7) : in.wheels_down == 0 ? slope_ : 0.0;
        slope_ += (hill - slope_) * soft(3.0, seconds);
        // its height softly, so a kerb is not a jolt, but never far off
        height_ += (in.pose.place.y - height_) * soft(11.0, seconds);
        height_ = clamp(height_, in.pose.place.y - 90.0, in.pose.place.y + 90.0);
    }
    const Vec middle{in.pose.place.x, height_, in.pose.place.z};
    const double yaw = yaw_ + look_x_ * 2.5;      // (the stick right looks right: from the cart's left)
    const Vec ahead{std::sin(yaw), 0.0, std::cos(yaw)};
    const double level = f.back + kBackAtSpeed * clamp(pace / 2200.0, 0.0, 1.3);
    // up and round the cart by the hill and the stick: the angle its line to the cart makes
    const double hill = std::cos(look_x_ * 2.5) * std::atan(slope_ * 0.75);
    const double rise = clamp(std::atan2(f.height, f.back) - hill + look_y_ * 0.65, -0.15, 1.35);
    const Vec from = middle + Vec{0.0, -f.aim, 0.0};
    const auto spot = [&](double up) { return Vec{-ahead.x * std::cos(up), -std::sin(up), -ahead.z * std::cos(up)}; };
    const auto room = [&](double up) {
        const Vec out = spot(up);
        Hit hit;
        double free = level;
        // (a thick line: the picture's edges must not look into a wall either)
        const Vec side{ahead.z, 0.0, -ahead.x};
        for (const Vec& by : {Vec{}, side * 26.0, side * -26.0}) {
            if (line(from, from + out * (level + kWallGap) + by, hit)) {
                free = std::min(free, std::max(0.0, dot(hit.point - from, out) - kWallGap));
            }
        }
        return free;
    };
    // no room behind: over it instead, looking down, and down again when there is
    double free = room(rise);
    const double lift = free < (lift_ > 0.01 ? 230.0 : 200.0) ? 1.0 : 0.0;
    lift_ = cut_ ? lift : lift_ + (lift - lift_) * soft(4.0, seconds);
    if (lift_ < 0.002) {
        lift_ = 0.0;
    }
    const double up = rise + lift_ * (1.2 - std::min(rise, 1.2));
    if (lift_ > 0.0) {
        free = room(up);
    }
    // in at once, out again slowly
    back_ = cut_ || free < back_ ? free : back_ + (free - back_) * soft(2.6, seconds);
    const Vec out = spot(up);
    place_ = from + out * back_;
    // never under the floor beside it
    Hit floor;
    if (line(place_ + Vec{0.0, -40.0, 0.0}, place_ + Vec{0.0, 22.0, 0.0}, floor)) {
        place_.y = std::min(place_.y, floor.point.y - 22.0);
    }
    aim(from - place_, {0.0, 1.0, 0.0});
    if (back_ < 1.0) {
        aim(out * -1.0, {0.0, 1.0, 0.0});
    }
}

void Camera::seat(double seconds, const CameraInput& in) {
    const Axes body = axes_of(in.pose.turn);
    if (cut_) {
        head_ = in.pose.turn;
    } else {
        // what is left between the head and the cart, about the cart's own axes: turning closes at once, tilt and lean softly
        const Quat inverse{in.pose.turn.w, -in.pose.turn.x, -in.pose.turn.y, -in.pose.turn.z};
        Quat gap = multiply(inverse, head_);
        const double sign = gap.w < 0.0 ? -1.0 : 1.0;
        const double sine = std::sqrt(gap.x * gap.x + gap.y * gap.y + gap.z * gap.z);
        const double angle = 2.0 * std::atan2(sine, sign * gap.w);
        const double scale = sine > 1e-9 ? sign * angle / sine : 0.0;
        const Vec left{gap.x * scale * std::exp(-13.0 * seconds), gap.y * scale * std::exp(-45.0 * seconds), gap.z * scale * std::exp(-10.0 * seconds)};
        head_ = multiply(in.pose.turn, of_turn(left));
    }
    const Axes head = axes_of(head_);
    place_ = in.pose.place + body.to_world(kEye);
    // the stick turns his head
    const double yaw = look_x_ * 2.2, pitch = look_y_ * 0.6 + 0.20;
    const Vec forward = head.front() * std::cos(yaw) + head.right() * std::sin(yaw);
    aim(forward * std::cos(pitch) + head.down * std::sin(pitch), head.down);
}

}  // namespace opentony::runtime::kart
