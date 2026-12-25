// See first_person.hpp.
#include "first_person.hpp"

#include "core_views.hpp"
#include "free_look.hpp"
#include "host_options.hpp"
#include "kart_play.hpp"

namespace opentony::runtime::first_person {

using namespace core::views;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kQ12 = 4096.0;
constexpr double kRoom = 13.0;                    // kept between the eyes and a surface (the near plane is 8 away, and wider than the middle at its corners)

Quat product(const Quat& a, const Quat& b) {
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

// the other way: about which axis and by how much, the short way round
Vec turn_of(const Quat& q) {
    const double sine = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (sine < 1e-9) {
        return {};
    }
    const double sign = q.w < 0.0 ? -1.0 : 1.0;
    const double scale = sign * 2.0 * std::atan2(sine, sign * q.w) / sine;
    return {q.x * scale, q.y * scale, q.z * scale};
}

}  // namespace

Quat quat_of(const Axes& a) {
    const double m[3][3] = {{a.left.x, a.down.x, a.back.x}, {a.left.y, a.down.y, a.back.y}, {a.left.z, a.down.z, a.back.z}};
    const double trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0.0) {
        const double s = std::sqrt(trace + 1.0) * 2.0;
        return {0.25 * s, (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s};
    }
    const int i = m[0][0] > m[1][1] && m[0][0] > m[2][2] ? 0 : m[1][1] > m[2][2] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
    const double s = std::sqrt(std::max(0.0, 1.0 + m[i][i] - m[j][j] - m[k][k])) * 2.0;
    if (s < 1e-9) {
        return {};
    }
    double v[3];
    v[i] = 0.25 * s;
    v[j] = (m[j][i] + m[i][j]) / s;
    v[k] = (m[k][i] + m[i][k]) / s;
    return {(m[k][j] - m[j][k]) / s, v[0], v[1], v[2]};
}

void Eyes::advance(double seconds, const Input& in, const Line& line) {
    limp_ = cut_ ? (in.limp ? 1.0 : 0.0) : limp_ + ((in.limp ? 1.0 : 0.0) - limp_) * (1.0 - std::exp(-(in.limp ? 9.0 : 5.0) * seconds));
    // the head's own turn on the body, a third of it when small, all of it from the angles only a trick or a fall gives
    const Quat body = quat_of(in.body);
    const Vec own = turn_of(product({body.w, -body.x, -body.y, -body.z}, quat_of(in.head)));
    const double over = std::clamp((length(own) - 1.15) / 0.85, 0.0, 1.0);
    const double share = std::max(limp_, 0.33 + 0.67 * over * over * (3.0 - 2.0 * over));
    const Quat wanted = product(body, of_turn(own * share));
    const Vec offset = in.body.to_body(in.neck + in.head.to_world(kEyes) - in.middle);
    if (cut_) {
        turn_ = wanted;
        offset_ = offset;
    } else {
        // what is left between the view and his head, about the head's own axes: turning closes at once, tipping and rolling softly
        const Quat inverse{wanted.w, -wanted.x, -wanted.y, -wanted.z};
        const Vec gap = turn_of(product(inverse, turn_));
        turn_ = product(wanted, of_turn({gap.x * std::exp(-14.0 * seconds), gap.y * std::exp(-18.0 * seconds), gap.z * std::exp(-11.0 * seconds)}));
        offset_ += (offset - offset_) * (1.0 - std::exp(-16.0 * seconds));
    }
    const Axes head = kart::axes_of(turn_);
    const Vec level = head.front() * std::cos(in.yaw) + head.right() * std::sin(in.yaw);
    forward_ = kart::unit(level * std::cos(in.pitch) + head.down * std::sin(in.pitch));
    right_ = kart::unit(kart::cross(head.down * std::cos(in.pitch) - level * std::sin(in.pitch), forward_));
    down_ = kart::cross(forward_, right_);
    // out of what he leans, falls or rides into: from his middle, which is on the open side, to the eyes; then off whatever stands close to them
    place_ = in.middle + in.body.to_world(offset_);
    Hit hit;
    const Vec out = place_ - in.middle;
    const double far = length(out);
    const double free = far > 1e-6 && line(in.middle, place_, hit) ? std::max(0.0, length(hit.point - in.middle) - 2.0) / far : 1.0;
    // (over a lip the line crosses an edge for a frame: in within a few frames, not at once)
    reach_ = cut_ ? free : reach_ + (free - reach_) * (1.0 - std::exp(-(free < reach_ ? 28.0 : 9.0) * seconds));
    place_ = in.middle + out * reach_;
    cut_ = false;
    for (const Vec& way : {forward_, Vec{} - right_, right_, down_, Vec{} - down_}) {
        if (line(place_, place_ + way * kRoom, hit)) {
            const double close = kRoom - length(hit.point - place_);
            place_ += hit.normal * (std::max(0.0, close) * std::fabs(dot(hit.normal, way)));
        }
    }
}

namespace {

constexpr Word kPlayer0 = 0x0056a960;               // the skaters
constexpr Word kViewportMode = 0x0056a928;
constexpr Word kFreeCamera = 0x0056a8e0;
constexpr Word kCameras = 0x0055fa38;             // the camera objects' list
constexpr Word kEndSwing = 0x00568658;
constexpr Word kPaused = 0x00561c04;
constexpr Word kTimeScale = 0x0056865c;           // 256: a 30 Hz frame
constexpr Word kPhysicsActive = 0x00567c78;
constexpr Word kTempTransform = 0x0048ec00;       // the skater as he is drawn: his flips and leans on top (thiscall)
constexpr Word kRestorePose = 0x0048f590;
constexpr Word kPoseOf = 0x00430920;              // Animation_GetDecompressedPose
constexpr Word kRegionSlots = 0x0056d428, kRegionStride = 0x44;
constexpr Word kPosition = 0x08, kMatrix = 0x118, kBailed = 0x2f64, kHiddenParts = 0x148, kPartOrderUsed = 0x14c, kPartOrder = 0x150;

struct Shown {
    Eyes eyes;
    int swung = 0;                                // the turn round him at a run's end was on: this many frames of play until his eyes again
    bool up = false;                              // the last frame's view was this one
    Vec middle;                                   // where the skater was then
    bool hiding = false;
    Word hidden = 0;                              // his mask of parts not drawn, as it was
};
Shown& shown() {
    static Shown value;
    return value;
}

Vec vec_at(const RetailMemory& m, Word at) { return {int_at(m, at) / kQ12, int_at(m, at + 4) / kQ12, int_at(m, at + 8) / kQ12}; }
// nine Q12 shorts, a row after another: their columns
Axes columns_at(const RetailMemory& m, Word at) {
    const auto column = [&](Word c) { return Vec{short_at(m, at + 2 * c) / kQ12, short_at(m, at + 6 + 2 * c) / kQ12, short_at(m, at + 12 + 2 * c) / kQ12}; };
    return {column(0), column(1), column(2)};
}
// unit and square: the front as it is, then the crown, and the left side by those two (a mirrored skater's too)
Axes squared(const Axes& a) {
    Axes out;
    out.back = kart::unit(a.back);
    out.left = kart::unit(kart::cross(a.down, out.back));
    out.down = kart::cross(out.back, out.left);
    return out;
}

}  // namespace

void forget() {
    shown().up = false;
    shown().swung = 0;
}

bool Play::begin_view(Word view, Word index) {
    Shown& now = shown();
    const Word skater = word_at(m_, kPlayer0 + 4 * index);
    const Word camera = global_word(m_, kCameras);
    const Word mode = camera != 0 ? word_at(m_, camera + 0x504) : 0;
    // (the results and the menu after that turn keep its view too)
    if (global_word(m_, kEndSwing) == 1) {
        now.swung = 10;
    } else if (now.swung > 0 && global_word(m_, kPaused) == 0) {
        --now.swung;
    }
    // The level's own shots (its start, a drowning), the turn round him at a run's end, the free camera and Arcade's menus keep the game's view
    if (global_word(m_, kViewportMode) != 0 || global_word(m_, kFreeCamera) != 0 || host_options().arcade_menu_view || skater == 0 || (mode != 1 && mode != 2 && mode != 0x19) ||
        now.swung > 0) {
        now.up = false;
        return false;
    }
    const Word record = kRegionSlots + byte_at(m_, skater + 0x1f) * kRegionStride;
    const Word parts = std::min<Word>(half_at(m_, record + 0x38), 32);
    Word head = kHeadBone;
    if (word_at(m_, skater + kPartOrderUsed) != 0) {
        for (head = 0; head < parts && byte_at(m_, skater + kPartOrder + head) != kHeadBone; ++head) {
        }
    }
    if (byte_at(m_, record + 0xa) == 0 || head >= parts) {
        now.up = false;
        return false;
    }
    engine(kTempTransform, {skater});
    const Word bone = ((half_at(m_, skater + 4) & 4) != 0 ? word_at(m_, skater + 0x138) : engine_value(kPoseOf, {skater})) + kHeadBone * 24;
    Axes whole = columns_at(m_, skater + kMatrix);
    if ((byte_at(m_, skater + 0xd8) & 2) != 0) {
        whole.left = -whole.left;                 // (mirrored, as render_model draws him)
    }
    const Axes in_him = columns_at(m_, bone);
    Input in;
    in.middle = vec_at(m_, skater + kPosition);
    in.neck = in.middle + whole.to_world({short_at(m_, bone + 0x12) / 16.0, short_at(m_, bone + 0x14) / 16.0, short_at(m_, bone + 0x16) / 16.0});
    in.head = squared({whole.to_world(in_him.left), whole.to_world(in_him.down), whole.to_world(in_him.back)});
    in.body = squared(whole);
    in.limp = word_at(m_, skater + kBailed) != 0;
    engine(kRestorePose, {skater});
    const freelook::Look look = freelook::look(static_cast<int>(index));
    in.yaw = std::clamp(-look.yaw * 2.0 * kPi / kQ12, -1.9, 1.9);
    in.pitch = std::clamp(look.pitch * 2.0 * kPi / kQ12, -1.0, 1.0);
    if (!now.up || length(in.middle - now.middle) > 330.0) {
        now.eyes.cut();
    }
    now.up = true;
    now.middle = in.middle;
    const Word active = global_word(m_, kPhysicsActive);
    set_global_word(m_, kPhysicsActive, 0);       // (what only stops a skater does not stop his eyes)
    kart::KartPlay world(m_, s_);
    now.eyes.advance(std::min(static_cast<double>(global_int(m_, kTimeScale)), 1024.0) / 256.0 / 30.0, in, [&](const Vec& from, const Vec& to, Hit& hit) { return world.query(from, to, hit); });
    set_global_word(m_, kPhysicsActive, active);
    kart::put_view(m_, view, now.eyes.place(), now.eyes.right(), now.eyes.down(), now.eyes.forward());
    now.hidden = word_at(m_, skater + kHiddenParts);
    now.hiding = true;
    set_word_at(m_, skater + kHiddenParts, now.hidden | 1u << head);
    return true;
}

void Play::end_view(Word index) {
    Shown& now = shown();
    if (now.hiding) {
        set_word_at(m_, word_at(m_, kPlayer0 + 4 * index) + kHiddenParts, now.hidden);
        now.hiding = false;
    }
}

}  // namespace opentony::runtime::first_person
