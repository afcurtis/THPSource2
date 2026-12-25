// See kart_physics.hpp. A step: the wheels feel for the ground, the springs and tyres push, the bodywork's contacts are solved as impulses (nothing goes into a surface), the cart moves.
#include "kart_physics.hpp"

#include <algorithm>

namespace opentony::runtime::kart {

namespace {

constexpr double kDt = 1.0 / kStepsPerSecond;
constexpr Vec kUp{0.0, -1.0, 0.0};
constexpr double kWheelTop = 40.0;          // where a wheel's line starts, in the model's y: inside the body, well above any ground the wheel stands on

// The bodywork as points a line runs to from the middle of the cart (a wall between the two is a contact). The front has the most: a post meets it first.
constexpr Vec kHull[] = {
    {-62.0, 60.0, -114.0}, {-31.0, 58.0, -118.0}, {0.0, 58.0, -119.0}, {31.0, 58.0, -118.0}, {62.0, 60.0, -114.0},   // the front bumper
    {-64.0, 62.0, 115.0},  {0.0, 62.0, 118.0},    {64.0, 62.0, 115.0},                                                   // the rear
    {-73.0, 45.0, 0.0},    {73.0, 45.0, 0.0},                                                                             // the sides
    {-73.0, 80.0, -93.5},  {73.0, 80.0, -93.5},   {-73.0, 80.0, 80.5},   {73.0, 80.0, 80.5},                            // the wheels' outer sides
    {0.0, 76.0, -6.0},                                                                                                   // the floor
    {-70.0, -77.0, -84.0}, {70.0, -77.0, -84.0},  {-70.0, -77.0, 52.0},  {70.0, -77.0, 52.0},                           // the roof
};
constexpr int kHullPoints = static_cast<int>(sizeof kHull / sizeof kHull[0]);
constexpr Vec kMiddle{0.0, 10.0, 0.0};      // the hull lines' start

double clamp(double v, double low, double high) { return std::min(std::max(v, low), high); }
bool good(double v) { return std::isfinite(v) && std::fabs(v) < 1e7; }
bool good(Vec v) { return good(v.x) && good(v.y) && good(v.z); }

Quat multiply(const Quat& a, const Quat& b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
Quat normal(Quat q) {
    const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return l > 1e-9 ? Quat{q.w / l, q.x / l, q.y / l, q.z / l} : Quat{};
}
Quat turned(const Quat& q, Vec by) {   // by a rotation vector (radians)
    const double angle = length(by);
    if (angle < 1e-12) {
        return q;
    }
    const double s = std::sin(angle / 2.0) / angle;
    return normal(multiply({std::cos(angle / 2.0), by.x * s, by.y * s, by.z * s}, q));
}

// The share of a tyre's sideways grip at a slip angle: rising smoothly to 1 at the peak, then falling softly to `sliding`
double slip_curve(double slip, double peak, double sliding) {
    const double s = slip / peak;
    if (s < 1.0) {
        return 1.5 * s - 0.5 * s * s * s;
    }
    const double past = clamp((s - 1.0) / 4.0, 0.0, 1.0);
    return 1.0 - (1.0 - sliding) * past * past * (3.0 - 2.0 * past);
}

}  // namespace

Axes axes_of(const Quat& q) {
    const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Axes a;
    a.left = {1.0 - 2.0 * (yy + zz), 2.0 * (xy + wz), 2.0 * (xz - wy)};
    a.down = {2.0 * (xy - wz), 1.0 - 2.0 * (xx + zz), 2.0 * (yz + wx)};
    a.back = {2.0 * (xz + wy), 2.0 * (yz - wx), 1.0 - 2.0 * (xx + yy)};
    return a;
}

Quat heading_turn(Vec front) {
    // about y by the angle that takes -z to `front`
    const double angle = (front.x == 0.0 && front.z == 0.0) ? 0.0 : std::atan2(-front.x, -front.z);
    return {std::cos(angle / 2.0), 0.0, std::sin(angle / 2.0), 0.0};
}

Pose Kart::pose_of(const Body& body) const { return {body.centre - axes_of(body.turn).to_world(t_.centre_of_mass), body.turn}; }

Pose Kart::pose() const {
    const double k = clamp(left_over_, 0.0, 1.0);
    Body mid = b_;
    mid.centre = before_.centre + (b_.centre - before_.centre) * k;
    const Quat &p = before_.turn, &q = b_.turn;
    const double sign = p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z < 0.0 ? -1.0 : 1.0;
    mid.turn = normal({p.w + (sign * q.w - p.w) * k, p.x + (sign * q.x - p.x) * k, p.y + (sign * q.y - p.y) * k, p.z + (sign * q.z - p.z) * k});
    return pose_of(mid);
}

void Kart::place(Vec place, Vec front) {
    const Tuning tuning = t_;
    const int rightings = rightings_, rescues = rescues_;
    *this = Kart(tuning);
    rightings_ = rightings;
    rescues_ = rescues;
    b_.turn = heading_turn(front);
    a_ = axes_of(b_.turn);
    b_.centre = place + a_.to_world(t_.centre_of_mass);
    before_ = b_;
    heading_ = a_.front();
    home_ = pose_of(b_);
    // what is held at this moment is not a press
    boost_held_ = hop_held_ = reset_held_ = true;
}

void Kart::advance(double steps, const Input& input, const Line& line) {
    left_over_ += clamp(steps, 0.0, 24.0);   // (a stall is not caught up with)
    while (left_over_ >= 1.0 - 1e-9) {
        left_over_ = std::max(0.0, left_over_ - 1.0);
        step(input, line);
    }
}

void Kart::shove(Vec speed, Vec at) {
    asleep_ = false;
    still_ = 0.0;
    a_ = axes_of(b_.turn);
    impulse(speed, at - b_.centre);
}

bool Kart::smash(Vec car, double swerve) {
    const Vec met{car.x - b_.speed.x, 0.0, car.z - b_.speed.z};
    const double hard = length(met);
    if (!(hard >= t_.smash_least)) {
        shove(met * 0.6, b_.centre);
        return false;
    }
    asleep_ = false;
    still_ = 0.0;
    a_ = axes_of(b_.turn);
    const Vec way = met * (1.0 / hard);
    const Vec side = cross(kUp, way);
    // never slower than the push alone makes it: run into from behind it goes on faster
    const Vec own{b_.speed.x, 0.0, b_.speed.z};
    const double along = dot(own, way);
    const double away = std::max(t_.smash_away + t_.smash_away_share * hard + t_.smash_car_share * std::max(0.0, dot(car, way)), along + 0.5 * hard);
    Vec speed = own + way * (away - along) + side * (away * 0.14 * swerve);
    if (const double pace = length(speed); pace > t_.smash_away_most) {
        speed = speed * (t_.smash_away_most / pace);
    }
    const double up = std::min(t_.smash_up + t_.smash_up_share * hard, t_.smash_up_most);
    speed.y = std::min(b_.speed.y, 0.0) * 0.5 - up;
    b_.speed = speed;
    // over the way it is thrown, its top first, and round
    // (angles that the help in the air then ends on four wheels)
    tumble_ = t_.smash_free * 2.0 * up / t_.gravity;
    b_.spin = side * ((hard < t_.smash_over ? 0.9 : hard < t_.smash_twice ? 4.7 : 10.2) / tumble_) + kUp * (swerve * std::min(hard * 0.0016, 3.5));
    thrown_ = true;
    return true;
}

Vec Kart::turn_by_inertia(Vec torque) const {
    const Vec body = a_.to_body(torque);
    return a_.to_world({body.x / t_.inertia.x, body.y / t_.inertia.y, body.z / t_.inertia.z});
}

void Kart::impulse(Vec j, Vec arm) {
    b_.speed += j;
    b_.spin += turn_by_inertia(cross(arm, j));
}

double Kart::mass_at(Vec arm, Vec along) const {
    const Vec turning = cross(arm, along);
    return 1.0 / (1.0 + dot(turning, turn_by_inertia(turning)));
}

// The wheels' lines: down from inside the body, one through the axle and one at the tyre's leading edge (so a kerb lifts the wheel before the axle is over it)
void Kart::find_wheels(const Axes& a, const Line& line) {
    const Vec origin = b_.centre - a.to_world(t_.centre_of_mass);
    const double hanging = kRestHeight + t_.droop;
    const double way = dot(b_.speed, a.front()) >= 0.0 ? -1.0 : 1.0;
    const double reach = 0.75 * t_.wheel_radius;
    const double lift = t_.wheel_radius - std::sqrt(t_.wheel_radius * t_.wheel_radius - reach * reach);
    down_ = 0;
    for (int i = 0; i < kWheels; ++i) {
        Wheel& w = wheels_[static_cast<std::size_t>(i)];
        const double x = (i & 1) == 0 ? t_.wheel_x : -t_.wheel_x;
        const double z = i < 2 ? t_.wheel_front : t_.wheel_rear;
        w.grounded = false;
        double travel = 0.0;
        for (int k = 0; k < 2; ++k) {
            const double at = k == 0 ? z : z + way * reach;
            const double end = k == 0 ? hanging : hanging - lift;
            const Vec from = origin + a.to_world({x, kWheelTop, at});
            const Vec to = origin + a.to_world({x, end, at});
            Hit hit;
            if (!line(from, to, hit) || dot(hit.normal, a.up()) < 0.35) {
                continue;
            }
            const double pushed = end - kWheelTop - dot(hit.point - from, a.down);
            if (pushed > travel) {
                travel = pushed;
                w.grounded = true;
                w.point = hit.point;
                w.normal = hit.normal;
                w.surface = hit.surface;
            }
        }
        w.travel = travel;
        down_ += w.grounded ? 1 : 0;
    }
}

// The button held: it sinks on its springs at once, and the hop comes as it is let go, the higher the longer it was held on its wheels (in the air the hold does not grow)
void Kart::hop(const Axes& a, const Input& input) {
    if (input.hop && !hop_held_) {
        hop_hold_ = 0.0;
        hop_due_ = 0.0;
    }
    const bool standing = down_ >= 3;
    double sink = 0.0;
    if (hop_hold_ >= 0.0) {
        const double grown = clamp((hop_hold_ - t_.hop_tap) / (t_.hop_full - t_.hop_tap), 0.0, 1.0);
        if (!input.hop) {
            hop_due_ = t_.hop_speed * (1.0 + grown * (t_.hop_most - 1.0));
            hop_late_ = hop_hold_ > 0.0 ? t_.hop_late : 0.0;   // (never on its wheels since the press: only where it stands now)
            hop_hold_ = -1.0;
        } else if (standing) {
            hop_hold_ += kDt;
            sink = t_.crouch + grown * (t_.crouch_full - t_.crouch);
        }
    }
    hop_held_ = input.hop;
    crouch_ += clamp(sink - crouch_, -t_.crouch_out * kDt, t_.crouch_in * kDt);
    if (hop_due_ > 0.0) {
        if (standing && hop_wait_ == 0.0) {
            const double sinking = clamp(-dot(b_.speed, a.up()), 0.0, 60.0);   // (into its springs: not taken from the hop)
            b_.speed += a.up() * (hop_due_ + sinking);
            hop_wait_ = t_.hop_recharge;
            hop_due_ = 0.0;
        } else if ((hop_late_ -= kDt) <= 0.0) {
            hop_due_ = 0.0;
        }
    }
}

void Kart::tyres(const Axes& a, const Input& input) {
    const double forward = dot(b_.speed, a.front());
    const double pace = std::fabs(forward);
    // the springs: a wheel standing at `droop` carries a quarter of the cart (more or less by where the centre of mass is)
    const double wheelbase = t_.wheel_rear - t_.wheel_front;
    const double front_share = (t_.wheel_rear - t_.centre_of_mass.z) / wheelbase;
    double total = 0.0;
    std::array<Vec, kWheels> arms{};
    for (int i = 0; i < kWheels; ++i) {
        Wheel& w = wheels_[static_cast<std::size_t>(i)];
        w.load = 0.0;
        w.slide = 0.0;
        if (!w.grounded) {
            continue;
        }
        const Wheel& other = wheels_[static_cast<std::size_t>(i ^ 1)];
        const double stiffness = t_.gravity * (i < 2 ? front_share : 1.0 - front_share) / 2.0 / t_.droop;
        arms[static_cast<std::size_t>(i)] = w.point - b_.centre;
        const double closing = -dot(speed_at(arms[static_cast<std::size_t>(i)]), w.normal);   // (all four before any pushes)
        const double past = std::max(0.0, w.travel - t_.droop - 0.5 * t_.bump);
        double load = stiffness * (w.travel - crouch_ + past * past * 0.12) + (closing > 0.0 ? t_.damping_in : t_.damping_out) * closing + t_.anti_roll * (w.travel - other.travel);
        load = clamp(load, 0.0, 2.2 * t_.gravity);
        w.load = load;
        total += load;
    }
    for (int i = 0; i < kWheels; ++i) {
        const Wheel& w = wheels_[static_cast<std::size_t>(i)];
        if (w.load > 0.0) {
            impulse(w.normal * (w.load * kDt), arms[static_cast<std::size_t>(i)]);
        }
    }
    if (total <= 0.0) {
        return;
    }
    // what the pedals ask for, along the cart (negative: backwards)
    double drive = 0.0;
    double braking = 0.0;
    if (input.brake > 0.0 && input.brake >= input.throttle) {
        if (forward > t_.reverse_below) {
            braking = t_.brake * input.brake;
        } else {
            drive = -t_.reverse * input.brake * clamp(1.0 + forward / t_.reverse_speed, 0.0, 1.0);
        }
    } else if (input.throttle > 0.0) {
        if (forward < -t_.reverse_below) {
            braking = t_.brake * input.throttle;
        } else {
            const double share = clamp(forward / t_.top_speed, 0.0, 1.0);
            drive = t_.drive * input.throttle * (1.0 - share * share);
        }
    } else {
        braking = pace < t_.hold_below && -a.up().y > t_.hold_steepest ? 0.8 * t_.gravity : t_.engine_drag + t_.engine_drag_speed * pace;
    }
    if (pace > t_.top_speed && !boosting_) {
        braking += t_.over_speed_drag * (pace - t_.top_speed);
    }
    const double angle = steer_ * steer_limit_;
    const double grounded = static_cast<double>(down_) / kWheels;
    double easing = 1.0;
    if (wheels_[0].load + wheels_[2].load <= 0.0 || wheels_[1].load + wheels_[3].load <= 0.0) {
        const double lean = std::fabs(dot(a.right(), (wheels_[0].grounded ? wheels_[0] : wheels_[1].grounded ? wheels_[1] : wheels_[2].grounded ? wheels_[2] : wheels_[3]).normal));
        easing = clamp(1.0 - t_.lean_ease * (lean - t_.lean_free), 0.15, 1.0);
    }
    // every tyre answers the same moment: one after the other would pull the cart to a side
    Vec speed_change{}, spin_change{};
    for (int i = 0; i < kWheels; ++i) {
        Wheel& w = wheels_[static_cast<std::size_t>(i)];
        if (w.load <= 0.0) {
            continue;
        }
        const bool rear = i >= 2;
        Vec along = a.front();
        if (!rear) {
            along = along * std::cos(angle) + a.right() * std::sin(angle);
        }
        along = unit(along - w.normal * dot(along, w.normal));
        const Vec across = cross(w.normal, along);
        const Vec arm = arms[static_cast<std::size_t>(i)] + w.normal * t_.roll_centre;
        const Vec v = speed_at(arms[static_cast<std::size_t>(i)]);
        const double v_along = dot(v, along);
        const double v_across = dot(v, across);
        const bool locked = rear && input.handbrake;
        const double most = t_.grip * w.load;
        // sideways: by the slip angle, and never more than takes the slide away in two steps (which is what holds it still)
        const double slip = std::atan2(std::fabs(v_across), std::fabs(v_along) + 60.0);
        double side = most * slip_curve(slip, t_.slip_peak, t_.grip_sliding) * (locked ? t_.handbrake_side_grip : 1.0) * easing;
        side = std::min(side, 0.5 * std::fabs(v_across) * mass_at(arm, across) / kDt);
        side = v_across > 0.0 ? -side : side;
        const double share = w.load / total * grounded;
        double push = drive * share;
        double stop = braking * share;
        if (locked) {
            push = 0.0;
            stop += t_.handbrake_force * 0.5;
        }
        stop = std::min(stop, 0.5 * std::fabs(v_along) * mass_at(arm, along) / kDt);
        push += v_along > 0.0 ? -stop : stop;
        const double both = std::sqrt(push * push + side * side);
        if (both > most) {
            push *= most / both;
            side *= most / both;
        }
        const Vec j = (along * push + across * side) * kDt;
        speed_change += j;
        spin_change += turn_by_inertia(cross(arm, j));
        w.turn_speed = locked ? 0.0 : v_along / t_.wheel_radius;
        w.slide = slip > t_.slip_peak ? std::fabs(v_across) : 0.0;
        if (locked) {
            w.slide = std::max(w.slide, std::fabs(v_along));
        }
    }
    b_.speed += speed_change;
    b_.spin += spin_change;
    // a slide's turning dies down
    const double yaw = dot(b_.spin, a.up());
    const double sideways = std::fabs(dot(b_.speed, a.right()));
    if (!input.handbrake && sideways > 0.12 * pace) {
        b_.spin += a.up() * (-yaw * t_.slide_yaw_damping * grounded * kDt);
    }
    if (boosting_ && down_ >= 2) {
        Vec ground{};
        for (const Wheel& w : wheels_) {
            if (w.grounded) {
                ground += w.normal;
            }
        }
        ground = unit(ground);
        const Vec along = unit(a.front() - ground * dot(a.front(), ground));
        const double v = dot(b_.speed, along);
        const double share = clamp(v / t_.boost_speed, 0.0, 1.0);
        b_.speed += along * (std::min(t_.boost_push * (1.0 - share * share), t_.boost_push_most) * kDt);   // (at the centre of mass: it does not lift the nose)
    }
}

void Kart::air_control(const Axes& a, const Input& input, const Line& line) {
    if (air_ < t_.air_delay) {
        return;
    }
    const auto turn = [&](Vec axis, double wanted) {
        const double has = dot(b_.spin, axis);
        const double change = clamp(wanted - has, -t_.air_quick * kDt, t_.air_quick * kDt);
        b_.spin += axis * change;
    };
    const bool free = tumble_ > 0.0;   // thrown by a car: it turns as it was thrown until it is on its way down, but for what the stick does
    const auto die = [&](Vec axis) {
        if (free) {
            return;
        }
        b_.spin += axis * (-dot(b_.spin, axis) * t_.air_stop * kDt);
    };
    const Vec nose_up = cross(a.front(), a.up());
    const Vec turn_right = cross(a.front(), a.right());
    const Vec roll_right = cross(a.up(), a.right());
    const bool rolls = input.handbrake;
    input.pitch != 0.0 ? turn(nose_up, input.pitch * t_.air_pitch) : die(nose_up);
    input.steer != 0.0 && !rolls ? turn(turn_right, input.steer * t_.air_spin) : die(turn_right);
    input.steer != 0.0 && rolls ? turn(roll_right, input.steer * t_.air_roll) : die(roll_right);
    if (input.pitch == 0.0 && input.steer == 0.0 && !free) {
        // towards the ground it falls to, so a landing on a slope is on four wheels
        Vec wanted = kUp;
        const double t = t_.air_ahead;
        Hit hit;
        if (line(b_.centre, b_.centre + b_.speed * t + Vec{0.0, 0.5 * t_.gravity * t * t, 0.0}, hit) && dot(hit.normal, kUp) > 0.2) {
            wanted = hit.normal;
        }
        const Vec over = cross(a.up(), wanted);
        // (from its side or its back with all of it: a flip let go of too early still comes round if there is height)
        b_.spin += (dot(a.up(), wanted) > 0.0 ? over : unit(over)) * (t_.air_level * kDt);
    }
}

// On a steep slope with one axle in the air the cart is turned back onto the slope, about its axles only: it can still roll over sideways
void Kart::steady(const Axes& a) {
    const bool front = wheels_[0].grounded || wheels_[1].grounded, rear = wheels_[2].grounded || wheels_[3].grounded;
    if (front == rear) {
        return;
    }
    Vec ground{};
    for (const Wheel& w : wheels_) {
        if (w.grounded) {
            ground += w.normal;
        }
    }
    ground = unit(ground);
    const double steep = clamp((t_.pipe_steep - dot(ground, kUp)) / 0.2, 0.0, 1.0);
    const double error = dot(cross(a.up(), ground), a.left);
    b_.spin += a.left * (steep * (error * t_.pipe_hold - dot(b_.spin, a.left) * t_.pipe_calm) * kDt);
}

// The wall a low point of the bodywork met is the side of a kerb or a low ledge: its top is within `climb` of the wheels' feet and nothing stands on it. The wheels take it.
bool Kart::low_step(const Axes& a, const Vec& origin, const Vec& point, const Hit& hit, const Line& line) const {
    if (point.y < 40.0 || std::fabs(hit.normal.y) > 0.4 || dot(a.up(), kUp) < 0.7) {
        return false;
    }
    const Vec in = unit({-hit.normal.x, 0.0, -hit.normal.z});
    if (std::fabs(dot(in, a.back)) < 0.45) {
        return false;   // met sideways it trips the cart, or guides it along
    }
    const double feet = (origin + a.to_world({point.x, kRestHeight, point.z})).y;
    const Vec over{hit.point.x + in.x * 16.0, feet - t_.climb, hit.point.z + in.z * 16.0};
    Hit top;
    return !line(over - in * 40.0, over, top) && line(over, over + Vec{0.0, t_.climb - 3.0, 0.0}, top) && dot(top.normal, kUp) > 0.75;
}

// The bodywork and the wheels' stops: contacts that let nothing in, solved together as impulses
void Kart::bodywork(const Axes& a, const Line& line) {
    std::array<Contact, kHullPoints + kWheels> contacts;
    int count = 0;
    const Vec origin = b_.centre - a.to_world(t_.centre_of_mass);
    const Vec middle = origin + a.to_world(kMiddle);
    const double friction = dot(a.up(), kUp) > 0.5 ? t_.body_friction : t_.body_friction_over;
    deepest_ = 0.0;
    touching_ = 0;
    ++turn_;
    for (int i = 0; i < kHullPoints; ++i) {
        const Vec& point = kHull[i];
        const Vec at = origin + a.to_world(point);
        const Vec arm = at - b_.centre;
        const Vec out = unit(at - middle);
        // a point that met nothing and hardly moves outwards (in four steps less than the 2 units it looks ahead) is looked at every fourth step: half of the lines a drive costs
        const std::uint32_t bit = 1u << i;
        if ((met_ & bit) == 0 && ((turn_ + static_cast<unsigned>(i)) & 3u) != 0 && dot(speed_at(arm), out) < 45.0) {
            continue;
        }
        met_ &= ~bit;
        // as far as the point will be after the step, and a little on
        const Vec ahead = at + speed_at(arm) * kDt + out * 2.0;
        Hit hit;
        if (!line(middle, ahead, hit)) {
            continue;
        }
        if (low_step(a, origin, point, hit, line)) {
            continue;
        }
        met_ |= bit;
        Contact& c = contacts[static_cast<std::size_t>(count++)];
        c = {};
        c.arm = arm;
        c.normal = hit.normal;
        c.gap = dot(at - hit.point, hit.normal);
        c.friction = friction;
        deepest_ = std::max(deepest_, -c.gap);
        touching_ += c.gap < 1.0 ? 1 : 0;
    }
    for (const Wheel& w : wheels_) {
        const double room = t_.droop + t_.bump - w.travel;
        if (w.grounded && room < 40.0) {
            Contact& c = contacts[static_cast<std::size_t>(count++)];
            c = {};
            c.arm = w.point - b_.centre;
            c.normal = w.normal;
            c.gap = room * dot(w.normal, a.up());
            c.wheel = true;
        }
    }
    if (count == 0) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        Contact& c = contacts[static_cast<std::size_t>(i)];
        const double closing = -dot(speed_at(c.arm), c.normal);
        if (c.gap >= 0.0) {
            c.wanted = -c.gap / kDt;                                   // free to close the gap, no more
        } else {
            c.wanted = std::min(-c.gap * 0.15 / kDt, 350.0);           // out again, not at once
        }
        if (!c.wheel && closing > 250.0 && c.gap < closing * kDt) {
            c.wanted = std::max(c.wanted, closing * t_.bounce);
            knocks_.crash = std::max(knocks_.crash, closing);
        }
    }
    for (int round = 0; round < 10; ++round) {
        for (int i = 0; i < count; ++i) {
            Contact& c = contacts[static_cast<std::size_t>(i)];
            const double along = dot(speed_at(c.arm), c.normal);
            const double before = c.push;
            c.push = std::max(0.0, before + (c.wanted - along) * mass_at(c.arm, c.normal));
            if (c.push != before) {
                impulse(c.normal * (c.push - before), c.arm);
            }
            if (c.friction <= 0.0 || c.push <= 0.0) {
                continue;
            }
            const Vec first = unit(std::fabs(c.normal.y) < 0.9 ? cross(c.normal, Vec{0, 1, 0}) : cross(c.normal, Vec{1, 0, 0}));
            const Vec second = cross(c.normal, first);
            const double most = c.friction * c.push;
            const auto rub = [&](Vec way, double& kept) {
                const double was = kept;
                kept = clamp(was - dot(speed_at(c.arm), way) * mass_at(c.arm, way), -most, most);
                impulse(way * (kept - was), c.arm);
            };
            rub(first, c.drag_a);
            rub(second, c.drag_b);
        }
    }
}

void Kart::move(const Line& line) {
    const double pace = length(b_.speed);
    if (pace > t_.most_speed) {
        b_.speed = b_.speed * (t_.most_speed / pace);
    }
    const double spin = length(b_.spin);
    if (spin > t_.most_spin) {
        b_.spin = b_.spin * (t_.most_spin / spin);
    }
    // the middle of the cart never crosses a surface, whatever the points around it met
    const Vec offset = a_.to_world(kMiddle - t_.centre_of_mass);
    const Vec from = b_.centre + offset;
    const Vec by = b_.speed * kDt;
    const double far = length(by);
    if (far > 0.01) {
        const Vec way = by * (1.0 / far);
        Hit hit;
        if (line(from, from + by + way * 12.0, hit)) {
            const double room = std::max(0.0, dot(hit.point - from, way) - 12.0);
            const double into = -dot(b_.speed, hit.normal);
            b_.centre += way * std::min(room, far);
            if (into > 0.0) {
                b_.speed += hit.normal * into;
                knocks_.crash = std::max(knocks_.crash, into);
            }
        } else {
            b_.centre += by;
        }
    }
    b_.turn = turned(b_.turn, b_.spin * kDt);
}

// Upright where it is, facing the same way, a little up (less under a low roof), at rest
void Kart::upright(const Line& line) {
    const Vec middle = pose_of(b_).place;
    Hit hit;
    double y = middle.y;
    if (line(middle, middle + Vec{0, 400, 0}, hit)) {
        y = hit.point.y - kRestHeight - t_.right_lift;
    } else {
        y -= t_.right_lift;
    }
    if (y < middle.y && line(middle, Vec{middle.x, y - 80.0, middle.z}, hit)) {
        y = std::max(y, hit.point.y + 80.0);
    }
    Body b;
    b.turn = heading_turn(heading_);
    a_ = axes_of(b.turn);
    b.centre = Vec{middle.x, y, middle.z} + a_.to_world(t_.centre_of_mass);
    b_ = b;
    before_ = b;
    still_ = off_wheels_ = air_ = 0.0;
    asleep_ = false;
    boosting_ = false;
    ++rightings_;
}

// The last place it stood well, or, straight after another rescue, where it started
void Kart::rescue() {
    const Pose to = good_count_ > 0 && since_rescue_ > 4.0 ? good_[0] : home_;
    const int rescues = rescues_ + 1;
    const Pose home = home_;
    place(to.place + Vec{0, -t_.right_lift, 0}, axes_of(to.turn).front());
    home_ = home;
    rescues_ = rescues;
    since_rescue_ = 0.0;
}

void Kart::leave_trail(const Input& input) {
    const Vec at = pose_of(b_).place;
    if (length(at - spot_) > t_.nook_size) {
        spot_ = at;
        trying_ = 0.0;
    } else if (input.throttle > 0.0 || input.brake > 0.0) {
        trying_ += kDt;
    }
    if (down_ == kWheels && touching_ == 0 && dot(a_.up(), kUp) > 0.9 && length(b_.speed) > 450.0 && (trail_count_ == 0 || length(at - trail_[static_cast<std::size_t>(trail_count_ - 1)].place) > 400.0)) {
        if (trail_count_ == kGood) {
            std::move(trail_.begin() + 1, trail_.end(), trail_.begin());
            --trail_count_;
        }
        trail_[static_cast<std::size_t>(trail_count_++)] = pose_of(b_);
    }
}

// To the newest place on the way it came that is out of where it is caught. False: it has none
bool Kart::back_out() {
    const Vec at = pose_of(b_).place;
    for (int k = trail_count_ - 1; k >= 0; --k) {
        const Pose to = trail_[static_cast<std::size_t>(k)];
        if (length(to.place - at) < 1.5 * t_.nook_size) {
            continue;
        }
        const Pose home = home_;
        const std::array<Pose, kGood> trail = trail_;
        const int rightings = rightings_ + 1;
        place(to.place + Vec{0, -t_.right_lift, 0}, axes_of(to.turn).front());
        home_ = home;
        trail_ = trail;
        trail_count_ = k;                         // (pressed again, further back)
        rightings_ = rightings;
        return true;
    }
    return false;
}

void Kart::rest_and_right(const Input& input, const Line& line) {
    const Vec up = a_.up();
    const double pace = length(b_.speed);
    const double spin = length(b_.spin);
    int standing = 0;
    for (const Wheel& w : wheels_) {
        standing += w.grounded && dot(w.normal, kUp) > 0.2 ? 1 : 0;
    }
    const bool on_wheels = standing >= 3 && dot(up, kUp) > 0.3;
    if (!on_wheels && pace < 60.0 && spin < 0.8) {
        off_wheels_ += kDt;
    } else if (on_wheels || pace > 120.0) {
        off_wheels_ = 0.0;
    }
    const bool pressed = input.reset && !reset_held_;
    reset_held_ = input.reset;
    if (off_wheels_ >= t_.right_after || (pressed && (!on_wheels || pace < 150.0))) {
        if (!(pressed && trying_ > t_.nook_seconds && back_out())) {
            upright(line);
        }
        return;
    }
    const bool idle = input.throttle == 0.0 && input.brake == 0.0 && !input.hop && !boosting_;
    if (standing == kWheels && idle && pace < 14.0 && spin < 0.05) {
        still_ += kDt;
        asleep_ = still_ > 0.25;
    } else {
        still_ = 0.0;
        asleep_ = false;
    }
}

void Kart::safety(const Line& line) {
    since_rescue_ += kDt;
    if (!good(b_.centre) || !good(b_.speed) || !good(b_.spin) || !good(b_.turn.w) || !good(b_.turn.x) || !good(b_.turn.y) || !good(b_.turn.z)) {
        rescue();
        return;
    }
    // inside something: a contact this deep that stays
    inside_ = deepest_ > 45.0 ? inside_ + kDt : 0.0;
    // over nothing at all
    floor_wait_ += kDt;
    if (floor_wait_ >= 0.25) {
        Hit hit;
        const Vec at = pose_of(b_).place;
        no_floor_ = down_ == 0 && !line(at, at + Vec{0, 24000.0, 0}, hit) ? no_floor_ + floor_wait_ : 0.0;
        floor_wait_ = 0.0;
    }
    if (inside_ > 0.75 || no_floor_ > 1.2) {
        rescue();
        return;
    }
    good_wait_ = down_ == kWheels && dot(a_.up(), kUp) > 0.85 && touching_ == 0 ? good_wait_ + kDt : 0.0;
    if (good_wait_ >= 0.25) {
        good_wait_ = 0.0;
        if (good_count_ == kGood) {
            std::move(good_.begin() + 1, good_.end(), good_.begin());
            --good_count_;
        }
        good_[static_cast<std::size_t>(good_count_++)] = pose_of(b_);
    }
}

void Kart::step(const Input& raw, const Line& line) {
    Input input = raw;
    input.throttle = std::isfinite(raw.throttle) ? clamp(raw.throttle, 0.0, 1.0) : 0.0;
    input.brake = std::isfinite(raw.brake) ? clamp(raw.brake, 0.0, 1.0) : 0.0;
    input.steer = std::isfinite(raw.steer) ? clamp(raw.steer, -1.0, 1.0) : 0.0;
    input.pitch = std::isfinite(raw.pitch) ? clamp(raw.pitch, -1.0, 1.0) : 0.0;
    before_ = b_;
    a_ = axes_of(b_.turn);
    const double pace = std::fabs(dot(b_.speed, a_.front()));

    // the steering: quicker back to the middle than out; the lock at speed is what the grip can turn and a little more
    const double rate = (std::fabs(input.steer) < std::fabs(steer_) || input.steer * steer_ < 0.0 ? t_.steer_back : t_.steer_in) * kDt;
    steer_ += clamp(input.steer - steer_, -rate, rate);
    const double wheelbase = t_.wheel_rear - t_.wheel_front;
    steer_limit_ = std::min(t_.steer_most, std::atan(wheelbase * t_.grip * t_.gravity / std::max(pace * pace, 1.0)) + t_.steer_slip);

    // the boost
    const bool boost_pressed = input.boost && !boost_held_;
    boost_held_ = input.boost;
    if (boost_pressed && charge_ >= t_.boost_start) {
        boosting_ = true;
    }
    if (!input.boost || charge_ <= 0.0) {
        boosting_ = false;
    }
    charge_ = clamp(charge_ + (boosting_ ? -kDt / t_.boost_seconds : kDt / t_.boost_recharge), 0.0, 1.0);

    const double travel_before[kWheels] = {wheels_[0].travel, wheels_[1].travel, wheels_[2].travel, wheels_[3].travel};
    const bool was_down = down_ > 0;
    const double falling = b_.speed.y;
    find_wheels(a_, line);
    if (asleep_) {
        // at rest: nothing moves until something is pressed or the ground does
        bool same = input.throttle == 0.0 && input.brake == 0.0 && !input.boost && !(input.hop && !hop_held_) && !(input.reset && !reset_held_);
        for (int i = 0; i < kWheels; ++i) {
            same = same && wheels_[static_cast<std::size_t>(i)].grounded && std::fabs(wheels_[static_cast<std::size_t>(i)].travel - travel_before[i]) < 1.0;
        }
        if (same) {
            b_.speed = {};
            b_.spin = {};
            hop_held_ = input.hop;
            reset_held_ = input.reset;
            hop_wait_ = std::max(0.0, hop_wait_ - kDt);
            return;
        }
        asleep_ = false;
        still_ = 0.0;
    }
    if (down_ > 0) {
        if (!was_down && air_ > t_.air_delay) {
            knocks_.landing = std::max(knocks_.landing, falling);
        }
        if (thrown_ && air_ > t_.air_delay) {
            b_.speed = {b_.speed.x * t_.smash_landing, b_.speed.y, b_.speed.z * t_.smash_landing};
            thrown_ = false;
        }
        air_ = 0.0;
    } else {
        air_ = touching_ == 0 ? air_ + kDt : 0.0;
    }

    hop_wait_ = std::max(0.0, hop_wait_ - kDt);
    b_.speed.y += t_.gravity * kDt;
    tumble_ = std::max(0.0, tumble_ - kDt);
    if (down_ > 0) {
        tyres(a_, input);
        steady(a_);
    } else {
        air_control(a_, input, line);
    }
    hop(a_, input);
    bodywork(a_, line);
    move(line);
    a_ = axes_of(b_.turn);
    for (Wheel& w : wheels_) {
        if (!w.grounded) {
            w.turn_speed *= 1.0 - 0.6 * kDt;
        }
        w.turned = std::remainder(w.turned + w.turn_speed * kDt, 2.0 * 3.14159265358979323846);
    }
    leave_trail(input);
    rest_and_right(input, line);
    safety(line);
    a_ = axes_of(b_.turn);
    // the way a follower looks: held while the front points up or down or the cart is over
    const Vec front = a_.front();
    if (std::fabs(front.y) < 0.75 && dot(a_.up(), kUp) > 0.25) {
        heading_ = unit({front.x, 0.0, front.z});
    }
}

}  // namespace opentony::runtime::kart
