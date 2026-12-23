// The golf cart's cameras (plans golfcart.md C3), engine-free like its physics: close and far behind the way it travels, and the driver's seat. Its place and turn are its own, not the game's
// follow camera's; KartPlay::view puts them in the view's record.
#pragma once

#include "kart_physics.hpp"

namespace opentony::runtime::kart {

enum class View { kClose = 0, kFar = 1, kSeat = 2 };
inline constexpr int kViews = 3;

struct CameraInput {
    Pose pose;                 // the cart as this frame draws it
    Vec speed;
    Vec heading;               // Kart::heading: its front, level, kept while it is over
    int wheels_down = 4;
    bool boosting = false;
    double look_x = 0.0;       // the right stick, -1 left .. 1 right
    double look_y = 0.0;       // -1 up .. 1 down
};

class Camera {
public:
    // The next call to advance starts afresh, behind the cart: a start, a retry, a teleport, another view
    void cut() { cut_ = true; }
    void set_view(View view) {
        view_ = view;
        cut_ = true;
    }
    [[nodiscard]] View view() const { return view_; }
    void advance(double seconds, const CameraInput& in, const Line& line);

    [[nodiscard]] Vec place() const { return place_; }
    [[nodiscard]] Vec right() const { return right_; }
    [[nodiscard]] Vec down() const { return down_; }
    [[nodiscard]] Vec forward() const { return forward_; }
    [[nodiscard]] double wide() const { return wide_; }        // how much wider than the game's the view is, 1 for none

private:
    void chase(double seconds, const CameraInput& in, const Line& line);
    void seat(double seconds, const CameraInput& in);
    void aim(Vec forward, Vec down);

    View view_ = View::kClose;
    bool cut_ = true;
    Vec place_, right_{1, 0, 0}, down_{0, 1, 0}, forward_{0, 0, 1};
    double yaw_ = 0.0;         // the way it looks: atan2(x, z) of its forward
    double yaw_speed_ = 0.0;
    double height_ = 0.0;      // the cart's height as the camera follows it
    double slope_ = 0.0;       // the hill it is on: rise over run, up positive
    double back_ = 0.0;        // how far behind, after walls
    double lift_ = 0.0;        // 0..1: raised over the cart where there is no room behind it
    double look_x_ = 0.0, look_y_ = 0.0;
    double wide_ = 1.0;
    Quat head_;                // the seat view's turn, the cart's softened
};

}  // namespace opentony::runtime::kart
