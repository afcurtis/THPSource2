// The golf cart's physics (docs: plans golfcart.md C1): a rigid body on four sprung wheels, engine-free and in floating point. Nothing here reads the game; the world is one callback, a line
// in and the first surface it meets out (kart_play.cpp gives the game's line query, kart_physics_test.cpp made-up worlds).
//
// Units and axes are the game's: world units (120 to a metre, mph = units a second x 0.0186), y points down. The body's axes are the model's: the front is -z, the roof -y, the driver (the left
// side) +x, the origin 110 above the ground on its springs at rest.
//
// The simulation is stepped at a fixed 120 Hz whatever the frame rate: Kart::advance takes the time in steps, keeps the part of a step left over, and pose() is the point between the last two
// steps, so the drive is the same at 30, 60 and 120 fps and drawn smoothly at any.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace opentony::runtime::kart {

struct Vec {
    double x = 0.0, y = 0.0, z = 0.0;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator-(Vec a) { return {-a.x, -a.y, -a.z}; }
inline Vec operator*(Vec a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline Vec& operator+=(Vec& a, Vec b) { return a = a + b; }
inline double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a) {
    const double l = length(a);
    return l > 1e-9 ? a * (1.0 / l) : Vec{};
}

struct Quat {
    double w = 1.0, x = 0.0, y = 0.0, z = 0.0;
};

// A turn as its three columns: where the body's x (left), y (down) and z (back) point in the world
struct Axes {
    Vec left{1, 0, 0}, down{0, 1, 0}, back{0, 0, 1};
    [[nodiscard]] Vec front() const { return -back; }
    [[nodiscard]] Vec up() const { return -down; }
    [[nodiscard]] Vec right() const { return -left; }
    [[nodiscard]] Vec to_world(Vec v) const { return left * v.x + down * v.y + back * v.z; }
    [[nodiscard]] Vec to_body(Vec v) const { return {dot(left, v), dot(down, v), dot(back, v)}; }
};
Axes axes_of(const Quat& q);
Quat heading_turn(Vec front);   // upright, the front towards `front` (its level part)

inline constexpr double kStepsPerSecond = 120.0;
inline constexpr double kMphPerUnit = 0.0186;            // units a second to mph
inline constexpr double kRestHeight = 110.0;             // the origin above the ground, standing

struct Input {
    double throttle = 0.0;     // 0..1
    double brake = 0.0;        // 0..1: brakes, and from near standstill reverses
    double steer = 0.0;        // -1 left .. 1 right; in the air spins (with the handbrake held rolls)
    double pitch = 0.0;        // -1 the stick up (nose down) .. 1 the stick down (nose up); the air only
    bool handbrake = false;
    bool boost = false;
    bool hop = false;          // acts as it is let go: a tap hops, held it crouches and hops higher
    bool reset = false;        // acts on the press: back on its wheels
};

struct Hit {
    Vec point;
    Vec normal;                // towards the line's start
    std::uint32_t surface = 0; // the world's own kind of surface (the physics only passes it on)
};
// The first surface on the line from `from` to `to`; surfaces are one-sided, met from the side their normal is on
using Line = std::function<bool(const Vec& from, const Vec& to, Hit& hit)>;

// Every number the feel depends on. Accelerations are units/s² for the whole cart (its mass is 1).
struct Tuning {
    double gravity = 1700.0;            // a skater falls at 1978; real gravity is 1180
    // the body
    Vec centre_of_mass{0.0, 46.0, 0.0}; // in the model's axes: 64 above the ground. Lower and it never rolls, higher and it rolls in corners
    Vec inertia{6200.0, 6600.0, 3600.0};// about the model's x (pitch), y (yaw), z (roll), a unit of mass
    // the wheels and springs
    double wheel_x = 60.5;              // half the track, to the middle of a tyre
    double wheel_front = -93.5;         // the axles
    double wheel_rear = 80.5;
    double wheel_radius = 25.5;
    double droop = 14.0;                // how far a wheel hangs below where it stands
    double bump = 22.0;                 // how far it can be pushed up from there before the stop
    double damping_in = 2.6;            // a wheel's damper as it is pushed up and as it comes back, 1/s
    double damping_out = 3.4;
    double anti_roll = 22.0;            // the bar between the two wheels of an axle, 1/s²
    double roll_centre = 6.0;          // how high above the ground the tyres' force acts: higher leans and rolls less
    double lean_free = 0.07;            // on two wheels: past this lean (its sine)...
    double lean_ease = 4.0;             // ...the tyres give way by this much of it, so a hard corner lifts wheels and does not always end on the roof
    // the tyres
    double grip = 1.05;                 // the most force a tyre has, in its load
    double grip_sliding = 0.80;         // the share of it left in a full slide
    double slip_peak = 0.13;            // the slip angle (radians) with the most sideways grip
    double handbrake_side_grip = 0.40;  // the rear's sideways grip with the handbrake on
    double handbrake_force = 650.0;
    double slide_yaw_damping = 2.2;     // 1/s: a slide's turning dies down by itself, so it can be caught
    // the drive
    double top_speed = 2170.0;          // 40 mph
    double drive = 1000.0;              // from rest, falling to nothing at the top speed
    double engine_drag = 150.0;         // with no pedal
    double engine_drag_speed = 0.10;    // and this much of the speed a second
    double over_speed_drag = 0.9;       // above the top speed without boost: this much of the excess a second
    double brake = 1500.0;
    double reverse = 620.0;
    double reverse_speed = 645.0;       // 12 mph
    double reverse_below = 45.0;        // the brake turns into reverse under this speed
    double hold_below = 160.0;          // with no pedal it holds itself still under this speed
    double hold_steepest = 0.86;        // ... where the ground is no steeper than this cosine (30 degrees): in a pipe it rolls to the bottom
    // the steering
    double steer_most = 0.56;           // radians, at walking pace
    double steer_slip = 0.12;           // at speed: this much beyond what the grip can turn
    double steer_in = 5.0;              // full travels a second towards the stick, and back to the middle
    double steer_back = 8.0;
    // the boost
    double boost_speed = 2960.0;        // 55 mph
    double boost_push = 2700.0;         // tapering to nothing at boost_speed...
    double boost_push_most = 1300.0;    // ...and never more than this
    double boost_seconds = 1.5;
    double boost_recharge = 5.0;        // seconds from empty to full
    double boost_start = 0.2;           // the charge a new boost needs
    // the air
    double air_delay = 0.12;            // seconds off the ground before the stick turns the cart: a kerb is not a jump
    double air_pitch = 7.2;             // radians a second with the stick held
    double air_spin = 5.0;
    double air_roll = 7.0;
    double air_quick = 24.0;            // how fast the spin gets there, radians/s²
    double air_stop = 5.0;              // 1/s: how fast it dies with the stick let go
    double air_level = 14.0;            // the help towards the way the ground it will land on lies (level over nothing) with no stick, 1/s²
    double air_ahead = 0.5;             // seconds along its way it looks for that ground
    // the helps on the ground (C3)
    double climb = 46.0;                // a ledge no higher than this is driven over, not hit: the levels' kerbs and low ledges are 16 to 44
    double pipe_steep = 0.88;           // on ground steeper than this cosine, with an axle in the air, the cart is turned...
    double pipe_hold = 70.0;            // ... towards lying on it (1/s²): met slowly, a quarter pipe rolled it over backwards, and a steep drop-in over its nose
    double pipe_calm = 7.0;             // 1/s
    // the hop, and putting it back on its wheels
    double hop_speed = 537.0;            // a tap's (about 85 high)
    double hop_recharge = 0.7;
    double hop_tap = 0.12;              // held no longer than this it is a tap; from there it grows...
    double hop_full = 0.6;              // ...to its most, held this long on the wheels
    double hop_most = 1.6;              // the most, in a tap's speed (about 2.5 times as high)
    double hop_late = 0.1;              // let go on fewer than three wheels it still hops if they are down again within this
    double crouch = 4.0;                // how far it sinks on its springs as the button goes down, and held to the most
    double crouch_full = 12.0;
    double crouch_in = 90.0;            // units a second down, and up again
    double crouch_out = 30.0;
    double right_after = 2.0;           // seconds at rest off its wheels
    double right_lift = 25.0;           // how far above its standing height it is put
    double nook_seconds = 4.0;          // driven this long and no further than nook_size from one spot: the button takes it back to the way it came, out of a niche it cannot turn in
    double nook_size = 320.0;
    // hit by traffic (smash)
    double smash_least = 420.0;         // met slower than this it is only pushed
    double smash_away = 300.0;          // thrown along the way they met with this, ...
    double smash_away_share = 0.32;     // ...this much of the speed they met at...
    double smash_car_share = 0.2;       // ...and this much of the car's own
    double smash_away_most = 2900.0;
    double smash_up = 500.0;            // upwards with this and this much of the speed they met at
    double smash_up_share = 0.38;
    double smash_up_most = 1700.0;
    double smash_free = 0.62;           // the share of the flight it tumbles freely in; then the air's help brings it round
    double smash_over = 1100.0;         // met faster than this it goes over once, and faster than that twice; slower it only rears
    double smash_twice = 2000.0;
    double smash_landing = 0.5;         // what is left of its way when it is down again
    // the bodywork
    double body_friction = 0.30;
    double body_friction_over = 0.65;   // on its side or roof
    double bounce = 0.18;
    // limits
    double most_speed = 4600.0;
    double most_spin = 14.0;
};

inline constexpr int kWheels = 4;       // 0 front left, 1 front right, 2 rear left, 3 rear right

struct Wheel {
    bool grounded = false;
    double travel = 0.0;       // 0 hanging .. droop standing .. droop + bump on the stop
    double load = 0.0;
    double slide = 0.0;        // the speed the tyre slides over the ground (sideways, or locked), units a second
    double turned = 0.0;       // radians rolled, forwards positive (for drawing)
    double turn_speed = 0.0;
    Vec point, normal{0, -1, 0};
    std::uint32_t surface = 0;
};

struct Body {
    Vec centre;                // of mass, in the world
    Quat turn;
    Vec speed;
    Vec spin;                  // world axes, radians a second
};

struct Pose {
    Vec place;                 // the model's origin
    Quat turn;
};

// What happened since they were last taken (for sounds and rumble): the hardest of each, units a second
struct Knocks {
    double landing = 0.0;      // onto its wheels
    double crash = 0.0;        // bodywork against something
};

class Kart {
public:
    Kart() = default;
    explicit Kart(const Tuning& tuning) : t_(tuning) {}

    // Upright at `place` (the model's origin), at rest; everything it remembers is forgotten
    void place(Vec place, Vec front);
    // `steps` of 1/120 s (a fraction is kept for the next call)
    void advance(double steps, const Input& input, const Line& line);
    // A push from outside (traffic): the speed added, a unit of mass, at a point
    void shove(Vec speed, Vec at);
    // Hit by a car going at `car`: thrown up and along the car's way, tumbling, the harder the faster they met; slowly met, only pushed (false). `swerve` -1..1: how it spins and drifts
    // sideways. The stick turns it in the air as ever
    bool smash(Vec car, double swerve);

    // The button that was held is no longer the player's (a menu): no hop comes of it
    void drop_hop() { hop_hold_ = -1.0; }
    [[nodiscard]] Pose pose() const;                      // between the last two steps
    [[nodiscard]] Pose now() const { return pose_of(b_); }
    [[nodiscard]] const Body& body() const { return b_; }
    [[nodiscard]] Axes axes() const { return axes_of(b_.turn); }
    [[nodiscard]] double forward_speed() const { return dot(b_.speed, axes().front()); }
    [[nodiscard]] const std::array<Wheel, kWheels>& wheels() const { return wheels_; }
    [[nodiscard]] int wheels_down() const { return down_; }
    [[nodiscard]] double steer_angle() const { return steer_ * steer_limit_; }   // radians, right positive
    [[nodiscard]] double boost_left() const { return charge_; }                  // 0..1
    [[nodiscard]] bool boosting() const { return boosting_; }
    [[nodiscard]] double air_seconds() const { return air_; }
    [[nodiscard]] bool asleep() const { return asleep_; }
    // Which way a follower should look: the front, level; kept while the cart is on end or over
    [[nodiscard]] Vec heading() const { return heading_; }
    Knocks take_knocks() {
        const Knocks k = knocks_;
        knocks_ = {};
        return k;
    }
    [[nodiscard]] int rightings() const { return rightings_; }
    [[nodiscard]] int rescues() const { return rescues_; }                       // by the safety net
    [[nodiscard]] const Tuning& tuning() const { return t_; }
    Tuning& tuning() { return t_; }

private:
    struct Contact {
        Vec arm;               // from the centre of mass
        Vec normal;
        double gap = 0.0;      // negative: inside
        double friction = 0.0;
        double push = 0.0, drag_a = 0.0, drag_b = 0.0;
        double wanted = 0.0;   // the speed along the normal to leave with
        bool wheel = false;
    };
    static constexpr int kGood = 8;

    void step(const Input& input, const Line& line);
    void find_wheels(const Axes& a, const Line& line);
    void hop(const Axes& a, const Input& input);
    void tyres(const Axes& a, const Input& input);
    void air_control(const Axes& a, const Input& input, const Line& line);
    void steady(const Axes& a);
    [[nodiscard]] bool low_step(const Axes& a, const Vec& origin, const Vec& point, const Hit& hit, const Line& line) const;
    void bodywork(const Axes& a, const Line& line);
    void move(const Line& line);
    void rest_and_right(const Input& input, const Line& line);
    void safety(const Line& line);
    void upright(const Line& line);
    void rescue();
    [[nodiscard]] bool back_out();
    void leave_trail(const Input& input);
    void impulse(Vec j, Vec arm);
    [[nodiscard]] Vec turn_by_inertia(Vec torque) const;
    [[nodiscard]] double mass_at(Vec arm, Vec along) const;
    [[nodiscard]] Vec speed_at(Vec arm) const { return b_.speed + cross(b_.spin, arm); }
    [[nodiscard]] Pose pose_of(const Body& body) const;

    Tuning t_;
    Body b_, before_;
    Axes a_;                   // b_'s, in a step
    std::array<Wheel, kWheels> wheels_{};
    int down_ = 0;
    int touching_ = 0;         // bodywork contacts in the last step
    double left_over_ = 0.0;
    double steer_ = 0.0, steer_limit_ = 0.5;
    double charge_ = 1.0;
    bool boosting_ = false, boost_held_ = false, hop_held_ = false, reset_held_ = false;
    double hop_wait_ = 0.0;
    double hop_hold_ = -1.0;   // seconds the button has been held on the wheels; negative: not held, or held since before it was placed
    double hop_due_ = 0.0;     // the speed of a hop let go of, and how long it still waits for the wheels
    double hop_late_ = 0.0;
    double crouch_ = 0.0;
    double air_ = 0.0;
    double tumble_ = 0.0;      // seconds left of a smash's free tumble
    bool thrown_ = false;      // by a smash, not down yet
    double still_ = 0.0, off_wheels_ = 0.0;
    bool asleep_ = false;
    Vec heading_{0, 0, -1};
    Knocks knocks_;
    // the safety net: where it stood well, the oldest first
    std::array<Pose, kGood> good_{};
    int good_count_ = 0;
    double good_wait_ = 0.0, no_floor_ = 0.0, floor_wait_ = 0.0, inside_ = 0.0, since_rescue_ = 100.0;
    double deepest_ = 0.0;
    std::uint32_t met_ = 0;    // the hull's points that touched something, by bit
    unsigned turn_ = 0;
    // the way it came: places it drove through freely, the newest last; and how long it has been trying where it is
    std::array<Pose, kGood> trail_{};
    int trail_count_ = 0;
    Vec spot_;
    double trying_ = 0.0;
    Pose home_;
    int rightings_ = 0, rescues_ = 0;
};

}  // namespace opentony::runtime::kart
