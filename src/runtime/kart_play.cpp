#include "kart_play.hpp"

#include "core_views.hpp"
#include "model_subunit.hpp"
#include "ride.hpp"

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
constexpr Word kQueryOwner = 0x00567c7c;
constexpr Word kCheckTriggers = 0x0049d740;       // CBruce__CheckForTriggers
constexpr Word kSetGeometryState = 0x00461b10;    // M3D_SetGeometryState(model, flags)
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

struct Playing {
    Kart cart;
    bool placed = false;
    std::int32_t wrote[3] = {};                   // the position the cart gave the skater, to see that the level moved him
    std::int32_t wrote_speed[3] = {};
    bool bailed = false;
    double car_wait = 0.0;                        // seconds until a car may hit again
    // OT_RIDE_TRACE
    unsigned frames = 0;
    long lines = 0;
    double micros = 0.0;
};
Playing& playing() {
    static Playing value;
    return value;
}

std::int32_t q12(double v) { return static_cast<std::int32_t>(std::lround(std::clamp(v, -500000.0, 500000.0) * kQ12)); }

Vec vec_at(const RetailMemory& m, Word at) { return {int_at(m, at) / kQ12, int_at(m, at + 4) / kQ12, int_at(m, at + 8) / kQ12}; }

}  // namespace

const Kart& cart() { return playing().cart; }

void forget() { playing() = Playing{}; }

void bailed() { playing().bailed = true; }

// The game tests a line whose ends are cut to whole units, so the line asked is on whole units already and the surface it finds is then cut with the exact line: a cart at rest does not
// feel the rounding
bool KartPlay::query(const Vec& from, const Vec& to, Hit& hit) {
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
    hit.surface = word_at(m_, collision::kInfoScratch + 0x80);
    return true;
}

// Where the level put the skater (its start, a retry, a teleport, out of the water): upright there, at rest
void KartPlay::place_at_skater(Word self) {
    Playing& p = playing();
    const Vec at = vec_at(m_, self + kPosition);
    const Vec front{-static_cast<double>(short_at(m_, self + kFacing + 4)), 0.0, -static_cast<double>(short_at(m_, self + kFacing + 16))};
    Hit hit;
    const Vec above = at - Vec{0, 20, 0};
    const double ground = query(above, above + Vec{0, 4000, 0}, hit) ? hit.point.y : at.y + kSkaterHeight;
    p.cart.place({at.x, ground - kRestHeight - 2.0, at.z}, dot(front, front) > 1.0 ? front : Vec{0, 0, -1});
    p.placed = true;
    p.bailed = false;
}

void KartPlay::carry(Word self) {
    Playing& p = playing();
    const Pose pose = p.cart.pose();
    // he is at his own height over the ground under the cart, not at the middle of it: the camera and the triggers expect him there
    Vec at = pose.place;
    Hit hit;
    const double below = kRestHeight - kSkaterHeight;
    at.y = query(at, at + Vec{0, below + kSkaterHeight, 0}, hit) ? std::max(at.y, hit.point.y - kSkaterHeight) : at.y + below;
    const double place[3] = {at.x, at.y, at.z};
    const Vec v = p.cart.body().speed * (1.0 / 30.0);
    const double speed[3] = {v.x, v.y, v.z};
    for (Word k = 0; k < 3; ++k) {
        set_word_at(m_, self + kLastPosition + 4 * k, word_at(m_, self + kPosition + 4 * k));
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
    const Vec back = -p.cart.heading();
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
        place_at_skater(self);
    }
    const double steps = global_word(m_, kTimeScale) / 64.0;   // (120 Hz: four to a 30 Hz frame)
    if (p.bailed) {
        p.bailed = false;
        const Vec given = vec_at(m_, self + kSpeed) * 30.0;
        const Vec pushed = given - p.cart.body().speed;
        const double hard = length(pushed);
        if (hard > 1.0) {
            p.cart.shove(pushed * (std::min(hard * 0.6, 1600.0) / hard), p.cart.body().centre + Vec{0, 15, 0});
        }
        p.car_wait = 0.7;
    }
    if (p.car_wait > 0.0) {
        p.car_wait -= steps / kStepsPerSecond;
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
    p.cart.advance(steps, input, [this](const Vec& from, const Vec& to, Hit& hit) { return query(from, to, hit); });
    carry(self);
    engine(kCheckTriggers, {self});
    if (moved()) {   // a trigger took him somewhere
        place_at_skater(self);
        carry(self);
    }
    if (ride::state().trace != 0) {
        p.micros += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
        trace(self);
    }
}

void KartPlay::trace(Word self) {
    Playing& p = playing();
    if (ride::state().trace > 1) {
        const Pose drawn = p.cart.pose();
        std::fprintf(stderr, "ridden: %.3f %.3f %.3f scale %u\n", drawn.place.x, drawn.place.y, drawn.place.z, global_word(m_, kTimeScale));
    }
    if (global_word(m_, kFrames30) == 0) {
        return;
    }
    const Pose pose = p.cart.now();
    const Axes a = p.cart.axes();
    std::fprintf(stderr, "ride: %u at %.1f %.1f %.1f mph %.1f forward %.1f front %.2f %.2f %.2f up %.2f wheels %d steer %.2f boost %.2f air %.2f right %d rescue %d skater %.0f %.0f %.0f lines %ld us %.0f\n",
                 p.frames, pose.place.x, pose.place.y, pose.place.z, length(p.cart.body().speed) * kMphPerUnit, p.cart.forward_speed() * kMphPerUnit, a.front().x, a.front().y, a.front().z,
                 -a.up().y, p.cart.wheels_down(), p.cart.steer_angle(), p.cart.boost_left(), p.cart.air_seconds(), p.cart.rightings(), p.cart.rescues(), int_at(m_, self + 8) / kQ12,
                 int_at(m_, self + 12) / kQ12, int_at(m_, self + 16) / kQ12, p.lines, p.micros);
    ++p.frames;
    p.lines = 0;
    p.micros = 0.0;
}

// As render_objects draws a car, but at its exact place and turn: the two-level transform of the models with bones (render_model.cpp), its matrix the cart's times the view's and its bone the
// 1/16 such a model's units are of the world's. The turn is kept four times larger in the first matrix and four times smaller in the second, for two more bits of it.
void KartPlay::draw() {
    const Playing& p = playing();
    const Word region = ride::state().region;
    const Word record = kRegionSlots + region * kRegionStride;
    if (!p.placed || byte_at(m_, record + 0xa) == 0) {
        return;
    }
    const Word model = word_at(m_, word_at(m_, record + 0x14));
    const Word view = global_word(m_, 0x005620e0);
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
    set_global_word(m_, 0x00564358, 0xffff0000);
    set_global_word(m_, 0x00563a8c, 0);
    set_global_word(m_, 0x00563ae0, 0);
    set_global_word(m_, 0x00563af4, 0);
    set_global_word(m_, 0x00563a48, 0);
    const Word colours = word_at(m_, record + 0x28);
    set_global_word(m_, 0x00563a58, colours);
    set_global_word(m_, 0x00563a84, colours);

    const Pose pose = p.cart.pose();
    const Axes a = axes_of(pose.turn);
    const Vec columns[3] = {a.left, a.down, a.back};
    const Vec from = pose.place - Vec{static_cast<double>(int_at(m_, view + 4)), static_cast<double>(int_at(m_, view + 8)), static_cast<double>(int_at(m_, view + 12))};
    renderkit::subunit::Offset& exact = renderkit::subunit::offset();
    for (Word r = 0; r < 3; ++r) {
        const Vec row{short_at(m_, view + 0x74 + 6 * r) / kQ12, short_at(m_, view + 0x76 + 6 * r) / kQ12, short_at(m_, view + 0x78 + 6 * r) / kQ12};
        for (Word c = 0; c < 3; ++c) {
            set_half_at(m_, 0x00563b10 + 2 * (3 * r + c), static_cast<Word>(static_cast<std::int32_t>(std::lround(dot(row, columns[c]) * 4.0 * 4096.0))));
            set_half_at(m_, 0x00564340 + 2 * (3 * r + c), r == c ? 0x400 : 0);
        }
        const double place = dot(row, from);
        const double whole = std::floor(place);
        set_global_word(m_, 0x00563b24 + 4 * r, static_cast<Word>(static_cast<std::int32_t>(whole)));
        exact.d[r] = place - whole;
        set_half_at(m_, 0x00564352 + 2 * r, 0);
    }
    exact.active = true;
    engine(kSetGeometryState, {model, 2});
    exact.active = false;
}

}  // namespace opentony::runtime::kart
