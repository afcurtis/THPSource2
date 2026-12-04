#include "frame_pacing.hpp"
#include "skater_views.hpp"

#include <cmath>
#include <unordered_map>

// Phase 4.15a: the temporary transform of a skater (physics.cpp, 0x0048ec00): the orientation and position are saved, then the orientation is turned by the rotation the skater's pending tricks ask for (the
// matrix is multiplied by a rotation about the skater's own centre, 0x46000 units above the feet, and the position moved to keep the centre in place), and by a lean that follows the balance bar. The
// matrices are 3x3 shorts at +0x2e58 (nine shorts, the translation words follow at +0x14); the GTE multiplies a rotation by the columns of the skater's matrix one at a time.

namespace opentony::runtime::skaterkit {

using namespace views;

namespace {

using Word = std::uint32_t;

namespace gte = mathkit::gte;

constexpr Word kTemporaries = pcplatform::kScratchBase + 0x800;
constexpr Word kRotation = kTemporaries;                  // a rotation matrix (0x20 bytes)
constexpr Word kZero = kTemporaries + 0x20;               // a vector of zeros
constexpr Word kCentre = kTemporaries + 0x30;             // the vector from the feet to the centre
constexpr Word kBefore = kTemporaries + 0x40;             // the centre before and after the turn
constexpr Word kAfter = kTemporaries + 0x50;
constexpr Word kAngles = kTemporaries + 0x60;             // three shorts
constexpr Word kLean = kTemporaries + 0x70;               // the lean's rotation matrix (0x20 bytes)
constexpr Word kBuildTransform = 0x00461bf0;              // M3d_BuildTransform(skater)

}  // namespace

// the orientation matrix (nine shorts at +0x2e58) multiplied by a rotation (`source`, nine shorts) one column at a time: the GTE's rotation registers hold the orientation as it was, the columns of the
// rotation go through them (RTIR) and the results replace the columns of the orientation
void SkaterKit::rotate_orientation(Word self, Word source) {
    const Word matrix = self + 0x2e58;
    for (Word k = 0; k < 9; ++k) {
        set_half_at(m_, gte::kRotation + 2 * k, half_at(m_, matrix + 2 * k));
    }
    for (Word column = 0; column < 3; ++column) {
        set_global_half(m_, gte::kIr, half_at(m_, source + 2 * column));
        set_global_half(m_, gte::kIr + 2, half_at(m_, source + 2 * (column + 3)));
        set_global_half(m_, gte::kIr + 4, half_at(m_, source + 2 * (column + 6)));
        math_.rtir();
        set_half_at(m_, matrix + 2 * column, global_half(m_, gte::kIr));
        set_half_at(m_, matrix + 2 * (column + 3), global_half(m_, gte::kIr + 2));
        set_half_at(m_, matrix + 2 * (column + 6), global_half(m_, gte::kIr + 4));
    }
}

// 0x0048ec00 (fastcall)
void SkaterKit::temp_transform(Word self) {
    const Word matrix = self + 0x2e58;
    for (Word k = 0; k < 8; ++k) {
        set_word_at(m_, self + skater::kSavedOrientation + 4 * k, word_at(m_, matrix + 4 * k));
    }
    for (Word k = 0; k < 3; ++k) {
        set_word_at(m_, self + skater::kSavedPosition + 4 * k, word_at(m_, self + skater::kPosition + 4 * k));
    }
    const auto turn_columns = [this, self](Word source) { rotate_orientation(self, source); };
    if (skater_at(m_, self).field_2c88() != 0 || word_at(m_, self + 0x2cac) != 0 || word_at(m_, self + 0x2cb4) != 0) {
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, kZero + 4 * k, 0);
        }
        math_.matrix_set_translation(matrix, kZero);
        math_.matrix_set_translation(kRotation, kZero);
        set_global_word(m_, kCentre, 0);
        set_global_word(m_, kCentre + 4, 0x46000);
        set_global_word(m_, kCentre + 8, 0);
        math_.convert_vector(matrix, kCentre, kBefore);
        set_global_half(m_, kAngles, half_at(m_, self + 0x2cac));
        set_global_half(m_, kAngles + 2, 0);
        set_global_half(m_, kAngles + 4, half_at(m_, self + 0x2cb4) & 0xfff);
        if (skater_at(m_, self).field_2c88() != 0) {
            set_global_half(m_, kAngles, half_at(m_, self + 0x2c8c));
        }
        set_global_half(m_, kAngles, global_half(m_, kAngles) & 0xfff);
        math_.rotation_from_angles_zyx(kAngles, kRotation);
        turn_columns(kRotation);
        math_.convert_vector(matrix, kCentre, kAfter);
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, self + skater::kPosition + 4 * k, word_at(m_, self + skater::kPosition + 4 * k) + (word_at(m_, kBefore + 4 * k) - word_at(m_, kAfter + 4 * k)));
        }
    }
    if (skater_at(m_, self).field_2f14() != 0) {
        const std::int32_t lean = s(u(s(skater_at(m_, self).field_2f14()) / 10) * 0x50u);
        set_global_half(m_, kAngles, u(lean / 100) & 0xfff);
        set_global_half(m_, kAngles + 2, 0);
        set_global_half(m_, kAngles + 4, 0);
        math_.rotation_from_angles(kAngles, kLean);
        turn_columns(kLean);
        fru_from_rotation_matrix(self);
        engine(kBuildTransform, {self});
        return;
    }
    engine(kBuildTransform, {self});
}

// F2J (above 30 fps): the orientation (nine Q12 shorts at +0x2e58: the right, up and forward axes as columns) made orthonormal again. Every turn multiplies it by a rotation
// through the GTE: the rotation's cosine is truncated (4095 for a small angle, not 4096) and each product rounded down, so the axes lose length with every turn and nothing on
// flat ground puts it back. At 30 fps a skater riding circles for half a minute shrinks by a tenth; the turns above 30 fps are smaller and many more, and at 165 fps the
// skater lost almost half its size (a wall or a ramp rebuilds the axes from the surface, which is when it came back). The up axis keeps its direction, the forward axis is
// made square to it, the right axis is their cross product (with the matrix's own handedness), each at length 0x1000, rounded to nearest. At 30 fps nothing is done.
void SkaterKit::keep_orientation_unit(Word self) {
    if (!framepacing::pacing().count_30hz) {
        return;
    }
    const Word matrix = self + 0x2e58;
    const auto at = [&](int row, int column) { return matrix + static_cast<Word>(2 * (3 * row + column)); };
    double right[3];
    double up[3];
    double forward[3];
    for (int r = 0; r < 3; ++r) {
        right[r] = static_cast<std::int16_t>(half_at(m_, at(r, 0)));
        up[r] = static_cast<std::int16_t>(half_at(m_, at(r, 1)));
        forward[r] = static_cast<std::int16_t>(half_at(m_, at(r, 2)));
    }
    const auto length = [](const double (&v)[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
    const double lu = length(up);
    if (lu < 1.0) {
        return;
    }
    for (double& c : up) {
        c /= lu;
    }
    const double along = forward[0] * up[0] + forward[1] * up[1] + forward[2] * up[2];
    for (int k = 0; k < 3; ++k) {
        forward[k] -= along * up[k];
    }
    const double lf = length(forward);
    if (lf < 1.0) {
        return;
    }
    for (double& c : forward) {
        c /= lf;
    }
    double side[3] = {forward[1] * up[2] - forward[2] * up[1], forward[2] * up[0] - forward[0] * up[2], forward[0] * up[1] - forward[1] * up[0]};   // forward x up, the game's right
    if (side[0] * right[0] + side[1] * right[1] + side[2] * right[2] < 0.0) {
        for (double& c : side) {
            c = -c;
        }
    }
    for (int r = 0; r < 3; ++r) {
        set_half_at(m_, at(r, 0), static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(side[r] * 4096.0))));
        set_half_at(m_, at(r, 1), static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(up[r] * 4096.0))));
        set_half_at(m_, at(r, 2), static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(forward[r] * 4096.0))));
    }
}

// F2K (above 30 fps): the matrix of a turn about one axis (`angles`: three 12-bit angles, one of them set), as math_.rotation_from_angles makes it, but turning by the angle
// asked. Retail's cosine and sine are truncated to Q12, so a small turn turns a little less than asked (a step of 5 units turns 4.8): at 30 fps the steps are large and it
// hardly shows, above 30 fps there are many more, smaller ones, and the skater turned 1 % less at 120 and 2 % less at 240 (a wider circle on the ground, a 360 short of
// round in the air). Here the cosine and sine are rounded to nearest from the angle plus what the earlier turns of this slot left over, and what this one leaves over (the
// angle asked less the angle the rounded matrix turns) is kept for the next, per skater and slot (host-side). At 30 fps retail's matrix is all.
void SkaterKit::exact_turn(Word angles, Word out, Word self, std::uint32_t slot) {
    math_.rotation_from_angles(angles, out);
    if (!framepacing::pacing().count_30hz) {
        return;
    }
    int axis = -1;
    std::int32_t amount = 0;
    for (int k = 0; k < 3; ++k) {
        std::int32_t a = static_cast<std::int32_t>(half_at(m_, angles + 2 * static_cast<Word>(k)) & 0xfffu);
        if (a > 0x7ff) {
            a -= 0x1000;
        }
        if (a != 0) {
            if (axis >= 0) {
                return;   // (a turn about two axes: retail's matrix)
            }
            axis = k;
            amount = a;
        }
    }
    if (axis < 0) {
        return;
    }
    static std::unordered_map<std::uint64_t, double> left;
    double& rest = left[(static_cast<std::uint64_t>(slot) << 32) | self];
    constexpr double kUnit = 6.283185307179586 / 4096.0;
    const double wanted = amount + rest;
    const std::int32_t c = static_cast<std::int32_t>(std::lround(std::cos(wanted * kUnit) * 4096.0));
    const std::int32_t s = static_cast<std::int32_t>(std::lround(std::sin(wanted * kUnit) * 4096.0));
    // where math_.rotate_matrix_x / _y / _z put the cosine and sine (row-major nine shorts): x: (1,1) c (2,1) s (1,2) -s (2,2) c; y: (0,0) c (2,0) -s (0,2) s (2,2) c;
    // z: (0,0) c (1,0) s (0,1) -s (1,1) c
    static constexpr int kCos[3][2] = {{4, 8}, {0, 8}, {0, 4}};
    static constexpr int kSin[3] = {7, 2, 3};
    static constexpr int kMinusSin[3] = {5, 6, 1};
    const auto put = [&](int index, std::int32_t value) { set_half_at(m_, out + 2 * static_cast<Word>(index), static_cast<std::uint16_t>(static_cast<std::int16_t>(value))); };
    put(kCos[axis][0], c);
    put(kCos[axis][1], c);
    put(kSin[axis], s);
    put(kMinusSin[axis], -s);
    rest = wanted - std::atan2(static_cast<double>(s), static_cast<double>(c)) / kUnit;
    if (rest > 4.0 || rest < -4.0) {   // (never in a run of turns: start again rather than carry a jump)
        rest = 0.0;
    }
}

// 0x0049c330 (fastcall): the skater is turned upright a little: the cross product of its forward vector (+0x30f4) with the world's up vector (0x0056b7c0) gives a sideways vector and its dot product with the
// skater's up vector (+0x310c) says which way the skater leans; beyond +-41 (Q12) the orientation is turned by a fixed angle about z (0xb, or -0xb) through the GTE, then the basis is rebuilt from
// the matrix. Neither the state 2 nor the state 0 should get here (assertions)
void SkaterKit::upright_correction(Word self) {
    constexpr Word kMsgInvisible = 0x00536eb4;
    constexpr Word kMsgGround = 0x00536ea0;
    constexpr Word kWorldUp = 0x0056b7c0;
    constexpr Word kSideways = kTemporaries + 0x90;
    check(skater_at(m_, self).physics_state() != 2, kMsgInvisible);
    check(skater_at(m_, self).physics_state() != 0, kMsgGround);
    set_global_half(m_, gte::kRotation, half_at(m_, self + 0x30f4));
    set_global_half(m_, gte::kRotation + 8, half_at(m_, self + 0x30f8));
    set_global_half(m_, gte::kRotation + 16, half_at(m_, self + 0x30fc));
    set_global_half(m_, gte::kIr, global_half(m_, kWorldUp));
    set_global_half(m_, gte::kIr + 2, global_half(m_, kWorldUp + 4));
    set_global_half(m_, gte::kIr + 4, global_half(m_, kWorldUp + 8));
    math_.cross_sf12();
    set_global_word(m_, kSideways, global_word(m_, gte::kMac));
    set_global_word(m_, kSideways + 4, global_word(m_, gte::kMac + 4));
    set_global_word(m_, kSideways + 8, global_word(m_, gte::kMac + 8));
    const std::int32_t lean = math_.dot_q12(self + 0x310c, kSideways);
    // F2F: retail turns 0xb a call and calls once a 30 Hz frame. Above 30 fps it is called every frame, and a correction 2, 4 or 8 times as strong does not just level the
    // skater faster: with a spin it cancels the sideways lean every frame, so the lean backwards turns round with the spin instead of being worked off (at 240 fps a jump
    // off a ramp landed tilted 26 degrees back; at 120 the skater was upright far sooner than at 30). With count_30hz the turn is made once per 30 Hz frame of time.
    const bool due = framepacing::runs_30hz_frame([&] { return global_word(m_, 0x0056a940); });
    if (due && (lean > 0x29 || lean < -0x29)) {
        set_global_half(m_, kAngles, 0);
        set_global_half(m_, kAngles + 2, 0);
        set_global_half(m_, kAngles + 4, lean > 0x29 ? 0xb : 0xff5);
        math_.rotation_from_angles(kAngles, kRotation);
        rotate_orientation(self, kRotation);
        keep_orientation_unit(self);
    } else {
        math_.dot_q12(self + 0x310c, kWorldUp);       // (the answer is not used)
    }
    fru_from_rotation_matrix(self);
}

}  // namespace opentony::runtime::skaterkit
