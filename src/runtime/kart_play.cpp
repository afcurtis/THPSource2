#include "kart_play.hpp"

#include "atmosphere.hpp"
#include "core_views.hpp"
#include "level_set.hpp"
#include "model_subunit.hpp"
#include "host_options.hpp"
#include "ride.hpp"
#include "thps4_hooks.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace opentony::runtime::kart {

using namespace core::views;

namespace {

constexpr Word kTimeScale = 0x0056865c;           // 256: a 30 Hz frame
constexpr Word kFrames30 = 0x0056a940;            // the 30 Hz frames this frame is worth
constexpr Word kPhysicsActive = 0x00567c78;       // set: the lines of the player's own physics (faces with 0x200000 count)
constexpr Word kQueryOwner = 0x00567c7c;          // set: a line passes the lips' faces
constexpr Word kCheckTriggers = 0x0049d740;       // CBruce__CheckForTriggers
constexpr Word kSetGeometryState = 0x00461b10;    // M3D_SetGeometryState(model, flags)
constexpr Word kSkaterShade = 0x0046d2e0;         // Skater_Shade(face, object, x, z) (thiscall)
constexpr Word kLights = 0x0057e888;              // a colour for each of the model's normals (M3D_SubmitGeometryPackets)
constexpr Word kPlayerOne = 0x0056a858;
constexpr Word kVibrate = 0x0048ffc0;             // CBruce__Vibrate (thiscall)
constexpr Word kFreeCamera = 0x0056a8e0;
constexpr Word kCurrentLevel = 0x0056a898;
constexpr Word kBaddies = 0x0055f6bc;               // the list the traffic is in
constexpr double kQ12 = 4096.0;

// the skater's words
constexpr Word kPosition = 0x08;
constexpr Word kSpeed = 0x4c;                     // Q12, a 30 Hz frame
constexpr Word kResponse = 0x58;
constexpr Word kLastPosition = 0xbc;
constexpr Word kFacing = 0x2e58;                  // nine Q12 shorts; the columns his left, up and back
constexpr Word kLastFacing = 0x2e38;
constexpr Word kLastGood = 0x2e0c;
constexpr Word kHitCar = 0x29b8;                  // the car that hit him last: not hit by it again while it is set
constexpr double kSkaterHeight = 30.0;            // his position above the ground he stands on
constexpr Word kLipFace = 0x40;                   // a face's surface flags: over a lip (the skater's own physics turns him back into the pipe there, or lets him over)
constexpr Word kDrawnFace = 0x80;                 // a face's first flags in memory (the file has the opposite, psx_env_kit.cpp): drawn
constexpr double kPastLip = 330.0;                // the room the cart needs past a lip: its length and some
constexpr double kDropPastLip = 1500.0;

struct Playing {
    Kart cart;
    bool placed = false;
    std::int32_t wrote[3] = {};                   // the position the cart gave the skater, to see that the level moved him
    std::int32_t wrote_speed[3] = {};
    bool bailed = false;
    double car_wait = 0.0;                        // seconds until a car may hit again
    bool flung = false;                           // a car threw it and it has not come down
    double swerve = 0.0;                          // to which side the last one turned it: by turns
    // how it feels (C3)
    Camera camera;
    bool looked = false;                          // the camera has a place
    double hush = 0.0;                            // seconds until the next crash is heard
    double engine = 0.0, engine_rate = 1.0, skid = 0.0, dirt = 0.0;
    bool horn_held = false, boosted = false;
    double shown_wait = 0.0;
    int shown = 0;
    // how it looks (C2)
    Marks marks;
    model::Lean lean;
    double braking = 0.0;                         // the brake lights, 0..1
    Vec speed_before;
    std::vector<Vec> driver;                      // the driver's vertices as the file has them
    double light = 1.0;
    bool shaded = false;
    bool home = false;                            // placed on Arcade's home: turned to the camera, the front wheels turned a little, no driving
    // OT_RIDE_TRACE
    unsigned frames = 0;
    long lines = 0;
    double micros = 0.0;
    double cost = 0.0, worst = 0.0, played = 0.0;
    long cost_frames = 0;
};
Playing& playing() {
    static Playing value;
    return value;
}

View& chosen_view() {   // (outside Playing: a level's load keeps it)
    static View value = View::kFar;
    return value;
}

std::int32_t q12(double v) { return static_cast<std::int32_t>(std::lround(std::clamp(v, -500000.0, 500000.0) * kQ12)); }

// On Arcade's home the cart stands turned to the camera, as the skater is drawn there; the skater's own facing, which the camera follows, stays the level's
Vec home_turned(const Vec& v, double sign) {
    const double a = sign * HostOptions::kArcadeTurn * (2.0 * 3.14159265358979323846 / 4096.0);
    return {v.x * std::cos(a) + v.z * std::sin(a), v.y, -v.x * std::sin(a) + v.z * std::cos(a)};
}

Vec vec_at(const RetailMemory& m, Word at) { return {int_at(m, at) / kQ12, int_at(m, at + 4) / kQ12, int_at(m, at + 8) / kQ12}; }

}  // namespace

const Kart& cart() { return playing().cart; }
const Marks& marks() { return playing().marks; }
double place_light() { return playing().light; }

void forget() { playing() = Playing{}; }

void bailed() { playing().bailed = true; }

void next_view() {
    chosen_view() = static_cast<View>((static_cast<int>(chosen_view()) + 1) % kViews);
    playing().camera.set_view(chosen_view());
}
int shown_speed() { return playing().shown; }
double shown_boost() { return playing().cart.boost_left(); }

// The game tests a line whose ends are cut to whole units, so the line asked is on whole units already and the surface it finds is then cut with the exact line: a cart at rest does not
// feel the rounding
bool KartPlay::first_face(const Vec& from, const Vec& to, bool lips, Hit& hit, Word& met) {
    set_global_word(m_, kQueryOwner, lips ? 0 : 1);
    const Vec ends[2] = {from, to};
    for (Word e = 0; e < 2; ++e) {
        const double c[3] = {ends[e].x, ends[e].y, ends[e].z};
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, collision::kInfoScratch + 12 * e + 4 * k, static_cast<Word>(static_cast<std::int32_t>(std::lround(std::clamp(c[k], -500000.0, 500000.0))) * 4096));
        }
    }
    ++playing().lines;
    init_collision_query(collision::kInfoScratch);
    zone_collision_broadphase(collision::kInfoScratch, 1);
    set_global_word(m_, kQueryOwner, 0);
    if (word_at(m_, collision::kInfoScratch + collision::line::kHitBody) == 0) {
        return false;
    }
    const Vec normal = unit({static_cast<double>(short_at(m_, collision::kInfoScratch + 0x78)), static_cast<double>(short_at(m_, collision::kInfoScratch + 0x7a)),
                             static_cast<double>(short_at(m_, collision::kInfoScratch + 0x7c))});
    const Vec on = vec_at(m_, collision::kInfoScratch + 0x6c);
    const Vec along = to - from;
    const double rate = dot(along, normal);
    if (rate > -1e-9) {
        return false;
    }
    const double at = std::clamp(dot(on - from, normal) / rate, 0.0, 1.0);
    hit.point = from + along * at;
    hit.point += normal * dot(on - hit.point, normal);   // (on the surface, where the end was cut)
    hit.normal = normal;
    const Word face = word_at(m_, collision::kInfoScratch + 0x80);
    hit.surface = face != 0 ? (word_at(m_, face + 0xc) >> 25) & 0xf : 0;   // the kind of ground (read_surface_flags)
    met = face;
    return true;
}

// The levels stand an invisible, one-sided wall on the lip of every pipe. A half pipe in the open has one on each side facing in: the cart came over the first from behind and hit the second
// (Hangar's middle, z -4178 and -2805). The skater in the air goes through every one of them (a second line with the lips' faces off, skater_air_physics.cpp). The cart passes one where it has
// room and ground past it (qs/lip_walls.py lists them from the level files); at the edge of a level, where there is none, it holds
bool KartPlay::query(const Vec& from, const Vec& to, Hit& hit) {
    Vec start = from;
    for (int passed = 0;; ++passed) {
        Word face = 0;
        if (!first_face(start, to, true, hit, face)) {
            return false;
        }
        if (passed == 3 || face == 0 || ((word_at(m_, face + 0xc) >> 16) & kLipFace) == 0 || (half_at(m_, face) & kDrawnFace) != 0 || !open_beyond(hit)) {
            return true;
        }
        // on from behind it: whole units are what the game tests, so two past
        const Vec way = unit(to - start);
        const Vec on = hit.point + way * (2.0 / std::max(-dot(way, hit.normal), 0.05));
        if (dot(to - on, way) <= 0.0) {
            return false;
        }
        start = on;
    }
}

bool KartPlay::open_beyond(const Hit& lip) {
    const Vec out = unit({-lip.normal.x, 0.0, -lip.normal.z});
    if (dot(out, out) < 0.5) {
        return false;
    }
    Hit hit;
    Word face = 0;
    // no wall within the cart's length, neither at the lip itself nor another lip past it
    if (first_face(lip.point - out * 4.0, lip.point + out * kPastLip, false, hit, face) || first_face(lip.point + out * 4.0, lip.point + out * kPastLip, true, hit, face)) {
        return false;
    }
    for (const double at : {0.4 * kPastLip, kPastLip}) {
        const Vec above = lip.point + out * at;
        if (!first_face(above, above + Vec{0, kDropPastLip, 0}, true, hit, face) || hit.normal.y > -0.5) {
            return false;
        }
    }
    return true;
}

// Where the level put the skater (its start, a retry, a teleport, out of the water): upright there, at rest
void KartPlay::place_at_skater(Word self) {
    Playing& p = playing();
    const Vec at = vec_at(m_, self + kPosition);
    Vec front{-static_cast<double>(short_at(m_, self + kFacing + 4)), 0.0, -static_cast<double>(short_at(m_, self + kFacing + 16))};
    p.home = host_options().arcade && host_options().arcade_home;
    if (p.home) {
        front = home_turned(front, 1.0);
    }
    Hit hit;
    const Vec above = at - Vec{0, 20, 0};
    const double ground = query(above, above + Vec{0, 4000, 0}, hit) ? hit.point.y : at.y + kSkaterHeight;
    const Vec there{at.x, ground - kRestHeight - 2.0, at.z};
    if (p.placed && length(at - p.cart.pose().place) > 1000.0) {
        p.marks.clear();   // a retry
    }
    p.cart.place(there, dot(front, front) > 1.0 ? front : Vec{0, 0, -1});
    p.placed = true;
    p.camera.set_view(chosen_view());
    p.bailed = false;
}

void KartPlay::carry(Word self) {
    Playing& p = playing();
    const Pose pose = p.cart.pose();
    // he is at his own height over the ground under the cart, not at the middle of it: the camera and the triggers expect him there
    Vec at = pose.place;
    Hit hit;
    const double below = kRestHeight - kSkaterHeight;
    const bool ground = query(at, at + Vec{0, below + kSkaterHeight, 0}, hit);
    if (ground) {
        shade(self);
    }
    at.y = ground ? std::max(at.y, hit.point.y - kSkaterHeight) : at.y + below;
    const double place[3] = {at.x, at.y, at.z};
    const Vec v = p.cart.body().speed * (1.0 / 30.0);
    const double speed[3] = {v.x, v.y, v.z};
    const bool put = length(at - vec_at(m_, self + kPosition)) > 330.0;   // the cart took itself somewhere (its button, the safety net): the triggers between are not passed
    if (put) {
        p.camera.cut();
    }
    for (Word k = 0; k < 3; ++k) {
        set_word_at(m_, self + kLastPosition + 4 * k, put ? static_cast<Word>(q12(place[k])) : word_at(m_, self + kPosition + 4 * k));
        p.wrote[k] = q12(place[k]);
        p.wrote_speed[k] = q12(speed[k]);
        set_word_at(m_, self + kPosition + 4 * k, static_cast<Word>(p.wrote[k]));
        set_word_at(m_, self + kSpeed + 4 * k, static_cast<Word>(p.wrote_speed[k]));
        set_word_at(m_, self + kResponse + 4 * k, 0);
        set_word_at(m_, self + kLastGood + 4 * k, static_cast<Word>(p.wrote[k]));
    }
    for (Word k = 0; k < 0x20; k += 4) {
        set_word_at(m_, self + kLastFacing + k, word_at(m_, self + kFacing + k));
    }
    // upright, his front where the cart's is: the matrix (its third column is his back) and the physics' copies of its columns
    const Vec back = p.home ? home_turned(-p.cart.heading(), -1.0) : -p.cart.heading();
    const Vec up{0, -1, 0};
    const Vec columns[3] = {cross(back, up), up, back};
    constexpr Word kBasis[3] = {0x3100, 0x310c, 0x30f4};
    for (Word c = 0; c < 3; ++c) {
        const double rows[3] = {columns[c].x, columns[c].y, columns[c].z};
        for (Word r = 0; r < 3; ++r) {
            const std::int32_t value = static_cast<std::int32_t>(std::lround(rows[r] * kQ12));
            set_half_at(m_, self + kFacing + 2 * (3 * r + c), static_cast<Word>(value));
            set_word_at(m_, self + kBasis[c] + 4 * r, static_cast<Word>(value));
        }
    }
    skater_at(m_, self).set_physics_state(0);
}

// Skater_Shade for the ground the last query met: its brightness, followed a step a 30 Hz frame, into the skater's light (+0x31ac) and his shade by channel (+0x3184, 0x100 the level as painted)
void KartPlay::shade(Word self) {
    if (global_word(m_, kFrames30) == 0) {
        return;
    }
    const Word record = collision::kInfoScratch;
    for (int k = playing().shaded ? 1 : 8; k > 0; --k) {   // (at a level's start at once)
        engine(kSkaterShade, {self, word_at(m_, record + 0x80), word_at(m_, record + collision::line::kHitBody), static_cast<Word>(int_at(m_, record + 0x6c) >> 12),
                              static_cast<Word>(int_at(m_, record + 0x74) >> 12)});
    }
    playing().shaded = true;
}

// The ground under the cart, a net of points a little wider than it: the shadow lies on it, darkest in the middle, fainter as the cart leaves the ground
void KartPlay::feel_shadow() {
    Playing& p = playing();
    const Pose pose = p.cart.pose();
    const Vec front = p.cart.heading();
    const Vec side = unit(cross(front, Vec{0, 1, 0}));
    static constexpr double kAcross[kShadowAcross] = {-98, -62, 0, 62, 98};
    static constexpr double kAlong[kShadowAlong] = {-146, -100, 0, 100, 146};
    Shadow net;
    for (int r = 0; r < kShadowAlong; ++r) {
        for (int c = 0; c < kShadowAcross; ++c) {
            if ((r == 0 || r == kShadowAlong - 1) && (c == 0 || c == kShadowAcross - 1)) {
                continue;   // a corner, below
            }
            const Vec above = pose.place + side * kAcross[c] + front * kAlong[r];
            Hit hit;
            ShadowPoint& point = net[static_cast<std::size_t>(r * kShadowAcross + c)];
            if (!query(above, above + Vec{0, 700, 0}, hit)) {
                continue;
            }
            const double height = std::max(0.0, hit.point.y - pose.place.y - kRestHeight);
            const bool rim = r == 0 || r == kShadowAlong - 1 || c == 0 || c == kShadowAcross - 1;
            point.at = hit.point + hit.normal;
            point.dark = rim ? 0.0 : 0.62 * std::clamp(1.0 - height / 420.0, 0.0, 1.0);
        }
    }
    // the corners, which show nothing themselves, from the points beside them: four lines less
    for (const int r : {0, kShadowAlong - 1}) {
        for (const int c : {0, kShadowAcross - 1}) {
            const auto node = [&](int row, int column) -> ShadowPoint& { return net[static_cast<std::size_t>(row * kShadowAcross + column)]; };
            const int in_r = r == 0 ? 1 : r - 1, in_c = c == 0 ? 1 : c - 1;
            const ShadowPoint &a = node(r, in_c), &b = node(in_r, c), &in = node(in_r, in_c);
            if (a.dark >= 0.0 && b.dark >= 0.0 && in.dark >= 0.0) {
                node(r, c) = {a.at + b.at - in.at, 0.0};
            }
        }
    }
    p.marks.set_shadow(net);
}

// The driver against the forces on him, softly; the steering wheel with the front wheels; the brake lights
void KartPlay::lean(double seconds) {
    Playing& p = playing();
    if (!(seconds > 0.0)) {
        return;
    }
    const Vec pushed = (p.cart.body().speed - p.speed_before) * (1.0 / seconds);
    p.speed_before = p.cart.body().speed;
    const Axes a = p.cart.axes();
    const bool down = p.cart.wheels_down() >= 2;
    const double ahead = down ? std::clamp(dot(pushed, a.front()), -1700.0, 1700.0) : 0.0;
    const double right = down ? std::clamp(dot(pushed, a.right()), -1700.0, 1700.0) : 0.0;
    const double soft = 1.0 - std::exp(-7.0 * seconds);
    p.lean.pitch += (-ahead / 1700.0 * 0.13 - p.lean.pitch) * soft;
    p.lean.roll += (right / 1700.0 * 0.20 - p.lean.roll) * soft;   // (into the corner)
    p.lean.wheel = p.cart.steer_angle() * 3.2;
    const bool lit = ride::state().controls.brake > 0.02 || ride::state().controls.cross;
    p.braking += ((lit ? 1.0 : 0.0) - p.braking) * (1.0 - std::exp(-(lit ? 30.0 : 14.0) * seconds));
}

void KartPlay::frame(Word self) {
    Playing& p = playing();
    const auto began = std::chrono::steady_clock::now();
    set_global_word(m_, kPhysicsActive, 1);
    set_global_word(m_, kQueryOwner, 0);
    const auto moved = [&] {
        for (Word k = 0; k < 3; ++k) {
            if (int_at(m_, self + kPosition + 4 * k) != p.wrote[k]) {
                return true;
            }
        }
        return false;
    };
    if (!p.placed || moved()) {
        const ride::State& ride = ride::state();
        if (!p.placed && ride.start_given) {
            const double turn = ride.start[3] * 3.14159265358979323846 / 180.0;
            const double at[3] = {ride.start[0], ride.start[1], ride.start[2]}, back[3] = {std::sin(turn), 0.0, std::cos(turn)};
            for (Word k = 0; k < 3; ++k) {
                set_word_at(m_, self + kPosition + 4 * k, static_cast<Word>(q12(at[k])));
                set_half_at(m_, self + kFacing + 4 + 6 * k, static_cast<Word>(static_cast<std::int32_t>(std::lround(back[k] * kQ12))));
            }
        }
        place_at_skater(self);
    }
    const double steps = global_word(m_, kTimeScale) / 64.0;   // (120 Hz: four to a 30 Hz frame)
    // hit: the game made the skater fall, or took the cart for a skater on the car's roof (no fall)
    if (p.bailed || (word_at(m_, self + kHitCar) != 0 && p.car_wait <= 0.0)) {
        p.bailed = false;
        const Vec given = vec_at(m_, self + kSpeed) * 30.0;
        const Vec pushed = given - p.cart.body().speed;
        const Word car = word_at(m_, self + kHitCar);
        if (ride::state().trace > 0 && car != 0) {
            const Vec v = vec_at(m_, car + kSpeed) * 30.0, own = p.cart.body().speed;
            std::fprintf(stderr, "ride hit: car %08x type %x speed %.0f %.0f %.0f given %.0f %.0f %.0f own %.0f %.0f %.0f\n", car, half_at(m_, car + 0x3c), v.x, v.y, v.z, given.x, given.y, given.z, own.x, own.y, own.z);
        }
        const double hard = length(pushed);
        if (car != 0) {   // a car, by its own speed: what the game gave the skater is a fall's
            p.swerve = p.swerve > 0.0 ? -0.55 - 0.45 * std::fabs(given.x - std::floor(given.x)) : 0.55 + 0.45 * std::fabs(given.x - std::floor(given.x));
            p.flung = p.cart.smash(vec_at(m_, car + kSpeed) * 30.0, p.swerve);
        } else if (hard > 1.0) {
            p.cart.shove(pushed * (std::min(hard * 0.6, 1600.0) / hard), p.cart.body().centre + Vec{0, 15, 0});
        }
        p.car_wait = 0.7;
    }
    if (p.car_wait > 0.0) {
        // (thrown into the air: not by the same car again before it has been down for as long)
        p.flung = p.flung && (p.cart.wheels_down() == 0 || p.car_wait > 0.65);
        if (!p.flung) {
            p.car_wait -= steps / kStepsPerSecond;
        }
    } else {
        set_word_at(m_, self + kHitCar, 0);
    }
    const ride::Controls& c = ride::state().controls;
    Input input;
    input.throttle = c.throttle;
    input.brake = c.brake;
    input.steer = c.steer;
    input.pitch = c.pitch;
    input.handbrake = c.cross;
    input.boost = c.r1;
    input.hop = c.circle;
    input.reset = c.triangle;
    if (ride::state().menu_came) {
        ride::state().menu_came = false;
        p.cart.drop_hop();
    }
    p.cart.advance(steps, input, [this](const Vec& from, const Vec& to, Hit& hit) { return query(from, to, hit); });
    carry(self);
    engine(kCheckTriggers, {self});
    const thps4::Teleports* const teleports = thps4::teleports();
    const bool teleported = teleports != nullptr && teleports->frame(self);
    if (teleported || moved()) {   // a trigger took him somewhere
        place_at_skater(self);
        if (teleported) {   // (THPS4's keep the speed, turned the way he now faces)
            const Vec speed = vec_at(m_, self + kSpeed) * 30.0;
            p.cart.shove({speed.x, 0.0, speed.z}, p.cart.body().centre);
        }
        carry(self);
    }
    const double seconds = steps / kStepsPerSecond;
    lean(seconds);
    feel_shadow();
    const Axes a = axes_of(p.cart.pose().turn);
    const Vec at = p.cart.pose().place;
    p.marks.set_glow(at + a.to_world(model::kTailLight[0]), at + a.to_world(model::kTailLight[1]), a.back, p.braking);
    p.marks.advance(seconds, p.cart);
    p.light = 0.45 + 0.55 * std::clamp((static_cast<double>(int_at(m_, self + 0x3184)) + int_at(m_, self + 0x3188) + int_at(m_, self + 0x318c)) / (3.0 * 256.0), 0.0, 1.0);
    // the camera's lines are not the player's own: what only stops a skater does not stop it
    set_global_word(m_, kPhysicsActive, 0);
    CameraInput look;
    look.pose = p.cart.pose();
    look.speed = p.cart.body().speed;
    look.heading = p.cart.heading();
    look.wheels_down = p.cart.wheels_down();
    look.boosting = p.cart.boosting();
    look.look_x = c.look_x;
    look.look_y = c.look_y;
    p.camera.advance(seconds, look, [this](const Vec& from, const Vec& to, Hit& hit) { return query(from, to, hit); });
    p.looked = true;
    set_global_word(m_, kPhysicsActive, 1);
    sounds_and_rumble(self, seconds);
    p.shown_wait -= seconds;
    if (p.shown_wait <= 0.0) {
        p.shown_wait += 0.1;
        p.shown_wait = std::max(p.shown_wait, 0.0);
        p.shown = static_cast<int>(std::lround(length(p.cart.body().speed) * kMphPerUnit * (ride::state().metric ? 1.609344 : 1.0)));
    }
    if (ride::state().trace != 0) {
        const double took = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
        if (ride::state().trace < 0) {
            p.cost += took;
            p.worst = std::max(p.worst, took);
            p.played += seconds;
            ++p.cost_frames;
            if (p.played >= 10.0) {
                std::fprintf(stderr, "ride cost: %ld frames, %.0f us a frame, the worst %.0f, %.0f lines a frame\n", p.cost_frames, p.cost / static_cast<double>(p.cost_frames), p.worst,
                             static_cast<double>(p.lines) / static_cast<double>(p.cost_frames));
                p.cost = p.worst = p.played = 0.0;
                p.cost_frames = p.lines = 0;
            }
            return;
        }
        p.micros += took;
        trace(self);
    }
}

// What is heard (ride.hpp Sounds) and felt: the engine by speed and pedal, the tyres by how they slide and on what, crashes by their force
void KartPlay::sounds_and_rumble(Word self, double seconds) {
    Playing& p = playing();
    const ride::Controls& c = ride::state().controls;
    ride::Sounds& s = ride::state().sounds;
    const double pace = std::fabs(p.cart.forward_speed());
    const double share = std::clamp(pace / p.cart.tuning().top_speed, 0.0, 1.4);
    const bool boosting = p.cart.boosting();
    const double pedal = std::max(static_cast<double>(c.throttle), pace < 700.0 ? static_cast<double>(c.brake) * 0.6 : 0.0);
    // off the ground it runs free
    const double free = p.cart.wheels_down() == 0 ? 0.18 * pedal : 0.0;
    p.engine += (0.34 + 0.30 * share + 0.36 * pedal + (boosting ? 0.15 : 0.0) - p.engine) * (1.0 - std::exp(-7.0 * seconds));
    p.engine_rate += (0.70 + 0.62 * share + 0.13 * pedal + free + (boosting ? 0.22 : 0.0) - p.engine_rate) * (1.0 - std::exp(-6.0 * seconds));
    double slide = 0.0, loose = 0.0;
    for (const Wheel& w : p.cart.wheels()) {
        if (w.load > 0.0 && w.slide > 160.0) {
            const double part = std::clamp((w.slide - 160.0) / 900.0, 0.0, 1.0);
            double& at = w.surface == 3 || w.surface == 6 || w.surface == 14 ? loose : slide;
            at = std::max(at, part);
        }
    }
    const double quick = 1.0 - std::exp(-(slide > p.skid ? 22.0 : 9.0) * seconds);
    p.skid += (slide - p.skid) * quick;
    p.dirt += (loose - p.dirt) * quick;
    s.engine = static_cast<float>(std::min(p.engine, 1.0));
    s.engine_rate = static_cast<float>(p.engine_rate);
    s.skid = p.skid > 0.01 ? static_cast<float>(0.25 + 0.65 * p.skid) : 0.0f;
    s.skid_rate = static_cast<float>(0.85 + 0.35 * p.skid);
    s.dirt = p.dirt > 0.01 ? static_cast<float>(0.3 + 0.6 * p.dirt) : 0.0f;
    s.beeps += c.square && !p.horn_held ? 1 : 0;
    p.horn_held = c.square;
    // CBruce__Vibrate(length, motor, strength): the game's own way to the pad, with its setting; a length is 66 ms
    const auto rumble = [&](Word length, double strength) { engine(kVibrate, {self, length, 1, static_cast<Word>(std::lround(std::clamp(strength, 0.0, 1.0) * 255.0))}); };
    p.hush = std::max(0.0, p.hush - seconds);
    const Knocks knocks = p.cart.take_knocks();
    const double crash = std::clamp((knocks.crash - 280.0) / 1500.0, 0.0, 1.0);
    const double landing = std::clamp((knocks.landing - 650.0) / 1300.0, 0.0, 1.0);
    const bool heard = p.hush == 0.0 && (crash > 0.0 || landing > 0.45);
    if (heard) {
        s.crash = static_cast<float>(std::max(0.3 + 0.7 * crash, 0.5 * landing));
        ++s.crashes;
        p.hush = 0.22;
    }
    if (heard && crash > 0.0) {
        rumble(2 + static_cast<Word>(4.0 * crash), 0.35 + 0.65 * crash);
    } else if (landing > 0.0) {
        rumble(2 + static_cast<Word>(2.0 * landing), 0.25 + 0.55 * landing);
    } else if (boosting && !p.boosted) {
        rumble(3, 0.5);
    } else if (std::max(p.skid, p.dirt) > 0.2 && global_word(m_, kFrames30) != 0 && p.hush == 0.0) {
        rumble(1, 0.0);
    }
    p.boosted = boosting;
    ++s.frame;
}

void KartPlay::trace(Word self) {
    Playing& p = playing();
    if (ride::state().trace > 1) {
        const Pose drawn = p.cart.pose();
        if (global_word(m_, kFrames30) != 0) {
            for (const Vec& n : {Vec{0, -1, 0}, Vec{0, 1, 0}, Vec{1, 0, 0}, Vec{-1, 0, 0}, Vec{0, 0, 1}, Vec{0, 0, -1}}) {
                const Vec l = skater_lights().on(n);
                std::fprintf(stderr, "%s%.2f %.2f %.2f", n.y < 0 ? "ride light: " : " | ", l.x, l.y, l.z);
            }
            std::fprintf(stderr, " shade %d\n", int_at(m_, self + 0x317c));
        }
        for (Word other = global_word(m_, kBaddies), k = 0; other != 0 && k < 400; other = word_at(m_, other + 0x20), ++k) {   // the traffic near
            const Word type = half_at(m_, other + 0x3c);
            if (global_word(m_, kFrames30) != 0 && type >= 0xd5 && type <= 0xdb && p.frames % 15 == 0) {
                const Vec at = vec_at(m_, other + kPosition), v = vec_at(m_, other + kSpeed) * 30.0;
                std::fprintf(stderr, "traffic: %08x type %x at %.0f %.0f %.0f speed %.0f %.0f %.0f\n", other, type, at.x, at.y, at.z, v.x, v.y, v.z);
            }
        }
        for (Word other = global_word(m_, kBaddies), k = 0; other != 0 && k < 400; other = word_at(m_, other + 0x20), ++k) {   // School II's own cart
            if (global_word(m_, kFrames30) != 0 && half_at(m_, other + 0x3c) == 0xd9) {
                const Vec at = vec_at(m_, other + kPosition);
                std::fprintf(stderr, "school cart: %.0f %.0f %.0f turn %d\n", at.x, at.y, at.z, short_at(m_, other + 0x16));
            }
        }
        std::fprintf(stderr, "ridden: %.3f %.3f %.3f scale %u\n", drawn.place.x, drawn.place.y, drawn.place.z, global_word(m_, kTimeScale));
    }
    if (global_word(m_, kFrames30) == 0) {
        return;
    }
    const Pose pose = p.cart.now();
    const Axes a = p.cart.axes();
    std::fprintf(stderr, "ride: %u at %.1f %.1f %.1f mph %.1f forward %.1f front %.2f %.2f %.2f up %.2f wheels %d steer %.2f boost %.2f air %.2f right %d rescue %d skater %.0f %.0f %.0f lines %ld us %.0f ground %u slide %.0f camera %.1f %.1f %.1f\n",
                 p.frames, pose.place.x, pose.place.y, pose.place.z, length(p.cart.body().speed) * kMphPerUnit, p.cart.forward_speed() * kMphPerUnit, a.front().x, a.front().y, a.front().z,
                 -a.up().y, p.cart.wheels_down(), p.cart.steer_angle(), p.cart.boost_left(), p.cart.air_seconds(), p.cart.rightings(), p.cart.rescues(), int_at(m_, self + 8) / kQ12,
                 int_at(m_, self + 12) / kQ12, int_at(m_, self + 16) / kQ12, p.lines, p.micros, p.cart.wheels()[2].surface, std::max(p.cart.wheels()[2].slide, p.cart.wheels()[3].slide),
                 p.camera.place().x, p.camera.place().y, p.camera.place().z);
    ++p.frames;
    p.lines = 0;
    p.micros = 0.0;
}

// The skater's own light on a face turned to `n` (M3D_SubmitGeometryPackets 0x004d11d0): his three lights, their colours scaled by the ground's shade, and the light from all around
KartPlay::Lights KartPlay::skater_lights() const {
    const Word at = global_word(m_, kPlayerOne) + 0x31ac;
    Lights l;
    for (Word k = 0; k < 3; ++k) {
        const Word row = at + 6 * k, colours = at + 0x14 + 6 * k;
        l.from[k] = {short_at(m_, row) / kQ12, short_at(m_, row + 2) / kQ12, short_at(m_, row + 4) / kQ12};
        for (Word c = 0; c < 3; ++c) {
            l.colour[k][c] = short_at(m_, colours + 2 * c) / kQ12;
        }
        l.around[k] = int_at(m_, at + 0x28 + 4 * k) / kQ12;
    }
    return l;
}
Vec KartPlay::Lights::on(const Vec& n) const {
    const double share[3] = {std::max(0.0, dot(n, from[0])), std::max(0.0, dot(n, from[1])), std::max(0.0, dot(n, from[2]))};
    const auto sum = [&](int c) { return share[0] * colour[c][0] + share[1] * colour[c][1] + share[2] * colour[c][2] + around[c]; };
    return {sum(0), sum(1), sum(2)};
}

// The faces are drawn with the light of their normals (the selector's bit 2, as the skater's are), worked out here
void KartPlay::light(Word model, const Axes& turn, double all) {
    const Word count = half_at(m_, model + 4);
    const Word normals = model + 0x1c + 8 * static_cast<Word>(half_at(m_, model + 2));
    // the video's night is milder on what is lit so than on the painted world (the skater must be seen): the cart, larger and paler, takes some of the difference itself
    const atmosphere::State& sky = atmosphere::state();
    const double day = sky.on && sky.hour >= 0.0f ? atmosphere::daylight(sky, level_set::atmosphere_row(static_cast<int>(global_word(m_, kCurrentLevel)))) : 1.0;
    const double place = place_light() * (0.68 + 0.32 * day);
    for (Word k = 0; k < count; ++k) {
        const Word at = normals + 8 * k;
        Vec bright{all, all, all};
        if (all <= 0.0) {
            // his light is hard (a side can be a third of the top): the cart takes half of it, and the place's brightness evenly
            const Vec hard = lights_.on(turn.to_world({short_at(m_, at) / kQ12, short_at(m_, at + 2) / kQ12, short_at(m_, at + 4) / kQ12}));
            const auto soft = [place](double v) { return place * (0.55 + 0.45 * std::min(v, 1.1)); };
            bright = {soft(hard.x), soft(hard.y), soft(hard.z)};
        }
        Word colour = 0xff000000u;
        const double parts[3] = {bright.x, bright.y, bright.z};
        for (Word c = 0; c < 3; ++c) {
            colour |= static_cast<Word>(std::lround(std::clamp(parts[c], 0.0, 1.0) * 255.0)) << (16 - 8 * c);
        }
        set_word_at(m_, kLights + 4 * k, colour);
    }
}

// The level's opening shot (Chopper Drop's plays at its first start and at every Retry) keeps the skater still, so frame() does not run: the cart stands at the start he was put on, as he does on
// foot, and the shot is the game's. The ride's own camera has no place until the cart moves: it would hold the view from before the Retry (2026-12-26)
void KartPlay::wait_for_shot(Word self) {
    Playing& p = playing();
    if ((ride::state().start_given && !p.placed) || (p.placed && !p.looked)) {
        return;
    }
    const Word active = global_word(m_, kPhysicsActive);
    set_global_word(m_, kPhysicsActive, 1);
    set_global_word(m_, kQueryOwner, 0);
    place_at_skater(self);
    set_global_word(m_, kPhysicsActive, active);
    p.marks.clear();
    p.looked = false;
    p.braking = 0.0;
    p.shown = 0;
}

// The game's free camera, a replay, a level's opening shot and Arcade's home keep the game's view
bool KartPlay::viewing() const {
    return playing().placed && playing().looked && !playing().home && global_word(m_, kFreeCamera) == 0 && !host_options().arcade_menu_view;
}

namespace {
int g_kept_width = -1;
}
void put_view(RetailMemory& m, Word view, const Vec& at, const Vec& right, const Vec& down, const Vec& forward) {
    const Vec towards = at + forward * 400.0;
    const double place[3] = {at.x, at.y, at.z}, target[3] = {towards.x, towards.y, towards.z};
    const Vec columns[3] = {right, down, forward};
    for (Word k = 0; k < 3; ++k) {
        const Word whole = static_cast<Word>(static_cast<std::int32_t>(std::lround(place[k])));
        set_word_at(m, view + 4 + 4 * k, whole);
        set_word_at(m, view + 0x14 + 4 * k, static_cast<Word>(static_cast<std::int32_t>(std::lround(target[k]))));
        set_word_at(m, view + 0x34 + 0x14 + 4 * k, whole);
        const double rows[3] = {columns[k].x, columns[k].y, columns[k].z};
        for (Word r = 0; r < 3; ++r) {
            set_half_at(m, view + 0x34 + 2 * (3 * r + k), static_cast<Word>(static_cast<std::int32_t>(std::lround(rows[r] * kQ12))));
        }
    }
}
void KartPlay::begin_view(Word view, Word edges) {
    if (!viewing()) {
        return;
    }
    const Camera& camera = playing().camera;
    put_view(m_, view, camera.place(), camera.right(), camera.down(), camera.forward());
    g_kept_width = half_at(m_, edges + 0xc);
    set_half_at(m_, edges + 0xc, static_cast<Word>(std::lround(g_kept_width * camera.wide())));
}
void KartPlay::end_view(Word edges) {
    if (g_kept_width >= 0) {
        set_half_at(m_, edges + 0xc, static_cast<Word>(g_kept_width));
        g_kept_width = -1;
    }
}

// As render_objects draws a car, but at its exact place and turn: the two-level transform of the models with bones (render_model.cpp), its matrix the model's times the view's and its bone the
// 1/16 such a model's units are of the world's. The turn is kept four times larger in the first matrix and four times smaller in the second, for two more bits of it.
void KartPlay::draw_model(Word model, const Vec& place, const Axes& turn, double all) {
    const Word view = global_word(m_, 0x005620e0);
    const Vec columns[3] = {turn.left, turn.down, turn.back};
    // (from the camera's exact place, not the whole units the view's record has: seen from the driver's seat a unit is a jump)
    const Vec from = place - (viewing() ? playing().camera.place() : Vec{static_cast<double>(int_at(m_, view + 4)), static_cast<double>(int_at(m_, view + 8)), static_cast<double>(int_at(m_, view + 12))});
    light(model, turn, all);
    renderkit::subunit::Offset& exact = renderkit::subunit::offset();
    for (Word r = 0; r < 3; ++r) {
        const Vec row{short_at(m_, view + 0x74 + 6 * r) / kQ12, short_at(m_, view + 0x76 + 6 * r) / kQ12, short_at(m_, view + 0x78 + 6 * r) / kQ12};
        for (Word c = 0; c < 3; ++c) {
            set_half_at(m_, 0x00563b10 + 2 * (3 * r + c), static_cast<Word>(static_cast<std::int32_t>(std::lround(dot(row, columns[c]) * 4.0 * 4096.0))));
            set_half_at(m_, 0x00564340 + 2 * (3 * r + c), r == c ? 0x400 : 0);
        }
        const double at = dot(row, from);
        const double whole = std::floor(at);
        set_global_word(m_, 0x00563b24 + 4 * r, static_cast<Word>(static_cast<std::int32_t>(whole)));
        exact.d[r] = at - whole;
        set_half_at(m_, 0x00564352 + 2 * r, 0);
    }
    exact.active = true;
    engine(kSetGeometryState, {model, 2});
    exact.active = false;
}

namespace {
// `inner` within `outer`
Axes within(const Axes& outer, const Axes& inner) { return {outer.to_world(inner.left), outer.to_world(inner.down), outer.to_world(inner.back)}; }
// about the model's x: the top goes forward; about its y: the front goes right; about any axis, by the right hand
Axes turned(const Vec& axis, double angle) {
    const double c = std::cos(angle), s = std::sin(angle);
    const auto of = [&](const Vec& v) { return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c)); };
    return {of({1, 0, 0}), of({0, 1, 0}), of({0, 0, 1})};
}
}  // namespace

// The parts (kart_model.hpp), each at its place in the cart: the wheels by their springs, turn and steering, the driver's vertices moved, the lights while braking. A plain file is one model.
void KartPlay::draw() {
    Playing& p = playing();
    const Word region = ride::state().region;
    const Word record = kRegionSlots + region * kRegionStride;
    if (!p.placed || byte_at(m_, record + 0xa) == 0) {
        return;
    }
    struct Clock {   // (OT_RIDE_TRACE=-1: the drawing is part of what a frame costs)
        std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
        ~Clock() { playing().cost += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count(); }
    } clock;
    set_global_half(m_, 0x00563a54, global_half(m_, 0x00563a44));
    set_global_half(m_, 0x00563a10, global_half(m_, 0x0056209c));
    set_global_half(m_, 0x00563a64, global_half(m_, 0x00564368));
    set_global_half(m_, 0x00563a7c, global_half(m_, 0x0056436a));
    set_global_half(m_, 0x00563a88, global_half(m_, 0x0056436c));
    set_global_word(m_, 0x00563a80, global_word(m_, 0x00563ae4));
    set_global_half(m_, 0x00563b08, 0);
    set_global_word(m_, 0x00563a14, global_word(m_, 0x00563b34));
    set_global_word(m_, 0x00563ae8, global_word(m_, 0x00563a60));
    set_global_word(m_, 0x005620a4, 0);
    set_global_word(m_, 0x00563a78, 0);
    set_global_word(m_, 0x00564358, 0xffff0004);   // the faces' own bits, and the light of their normals: the video grades them as it does the skater
    set_global_word(m_, 0x00563a8c, 0);
    set_global_word(m_, 0x00563ae0, 0);
    set_global_word(m_, 0x00563af4, 0);
    set_global_word(m_, 0x00563a48, 0);
    const Word colours = word_at(m_, record + 0x28);
    set_global_word(m_, 0x00563a58, colours);
    set_global_word(m_, 0x00563a84, colours);

    lights_ = skater_lights();
    const Pose pose = p.cart.pose();
    const Axes a = axes_of(pose.turn);
    const Word models = word_at(m_, record + 0x14);
    const Word count = word_at(m_, models - 4);
    const auto model = [&](Word k) { return word_at(m_, models + 4 * k); };
    if (count <= model::kBody) {
        for (Word k = 0; k < count; ++k) {
            draw_model(model(k), pose.place, a);
        }
        return;
    }
    const auto part = [&](Word k, const Vec& at, const Axes& turn, double all = 0.0) { draw_model(model(k), pose.place + a.to_world(at), within(a, turn), all); };
    for (Word k = model::kBody; k < count; ++k) {
        part(k, {}, Axes{});
    }
    const double steer = p.home ? 0.30 : p.cart.steer_angle();
    for (std::size_t k = 0; k < kWheels; ++k) {
        const Wheel& w = p.cart.wheels()[k];
        const bool left = (k & 1) == 0;
        const double up = std::clamp(w.travel - p.cart.tuning().droop, -14.0, 9.0);   // (no higher than the arch)
        Axes turn = turned({1, 0, 0}, std::fmod(w.turned, 6.283185307179586));
        if (k < 2) {
            turn = within(turned({0, 1, 0}, steer), turn);
        }
        if (!left) {
            turn = within(turn, turned({0, 1, 0}, 3.14159265358979323846));
        }
        part(model::kWheel, {left ? model::kWheelX : -model::kWheelX, model::kWheelY - up, k < 2 ? model::kWheelFront : model::kWheelRear}, turn);
    }
    const double wheel = p.home ? steer * 3.2 : p.lean.wheel;
    part(model::kSteering, model::kSteeringCentre, turned(-model::kSteeringAxis, wheel));
    // the driver: his vertices, in the model's 1/16 units, from where the file has them
    const Word driver = model(model::kDriver);
    const Word vertices = half_at(m_, driver + 2);
    if (p.driver.size() != vertices) {
        p.driver.clear();
        for (Word k = 0; k < vertices; ++k) {
            const Word at = driver + 0x1c + 8 * k;
            p.driver.push_back({short_at(m_, at) / 16.0, short_at(m_, at + 2) / 16.0, short_at(m_, at + 4) / 16.0});
        }
    }
    model::Lean lean = p.lean;
    const bool seated = viewing() && p.camera.view() == View::kSeat;
    lean.wheel = wheel;
    for (Word k = 0; k < vertices; ++k) {
        Vec v = model::driver_vertex(p.driver[k], lean);
        if (seated && p.driver[k].y < -9.0) {
            v = {33.0, 10.0, 44.0};   // from his own eyes: his arms, not his head
        }
        const Word at = driver + 0x1c + 8 * k;
        set_half_at(m_, at, static_cast<Word>(static_cast<std::int32_t>(std::lround(v.x * 16.0))));
        set_half_at(m_, at + 2, static_cast<Word>(static_cast<std::int32_t>(std::lround(v.y * 16.0))));
        set_half_at(m_, at + 4, static_cast<Word>(static_cast<std::int32_t>(std::lround(v.z * 16.0))));
    }
    part(model::kDriver, {}, Axes{});
    if (p.braking > 0.1) {
        part(model::kBrakeLights, {}, Axes{}, p.braking);
    }
}

}  // namespace opentony::runtime::kart
