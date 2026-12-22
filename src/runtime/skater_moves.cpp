#include "moves.hpp"
#include "skater_views.hpp"

#include <algorithm>
#include <array>

// The moves of other games on THPS2's skater (plans PSXAssets.md A7; moves.hpp says what each is). Not retail: written from what THPS3's and THPS4's programs do, on THPS2's fields.
// Every member here is reached only with its switch on.

namespace opentony::runtime::skaterkit {

using namespace views;

namespace {

using Word = std::uint32_t;

constexpr Word kTakeOff = 0x0048f5f0;             // Trick_TakeOff (thiscall)
constexpr Word kTrickLand = 0x0048f8f0;           // Trick_Land (thiscall)
constexpr Word kRequestStart = 0x004903f0;        // Animation_RequestStart(animation, source line) (thiscall)
constexpr Word kStateTransition = 0x004900b0;     // CBruce__StateTransition(state, source line) (thiscall)

constexpr Word kPreviousState = 0x30c0, kFromVert = 0x30c4;
constexpr Word kInTrick = 0x3064, kHalfTurns = 0x306c, kTurned = 0x3068;
constexpr Word kManualMode = 0x2dd4, kQueuedManual = 0x29e0, kBailing = 0x2f64;
constexpr Word kUp = 0x310c, kForward = 0x30f4, kRight = 0x3100;
constexpr Word kOrientationBytes = 0x20;
constexpr Word kHalfTurn = 0x82;                  // the animation (0x7b in THPS3 and THPS4, the same 31 frames)
constexpr std::uint16_t kTurnFrame = 10;          // where it starts and how fast it goes: their trick script of the button 16
constexpr Word kTurnRate = (50u << 17) / 60;
constexpr Word kLeftTrigger = 0x50, kRightTrigger = 0x70;   // of the pad record; the byte after is the press
constexpr Word kLeftCode = 0xe, kRightCode = 0x10;          // the same in the pad history
constexpr Word kPressAge = 14;                    // ticks of 1/60 s, between the trigger and the landing
constexpr std::int32_t kLevelFrames = 8;

inline Word age(Word now, Word then) { return now - then; }

}  // namespace

// The landing block of pre_physics_ollie, in Trick_Land's place: true, the combo is held (off vert, the revert on)
bool SkaterKit::moves_hold_landing(Word self) {
    if (!moves::on(moves::kRevert) || word_at(m_, self + kFromVert) == 0) {
        return false;
    }
    moves::State& s = moves::of(self);
    s.window = true;
    s.reverting = s.carry = false;
    s.landed = global_word(m_, globals::kAnimationClock);
    // vert's own half turn is nothing by itself (Panel::land): it does not go to a revert after a plain air
    if (word_at(m_, self + 0x2858) == 0) {
        const std::int32_t rest = int_at(m_, self + kTurned);
        if (int_at(m_, self + kHalfTurns) + ((rest < 0 ? -rest : rest) > 0x5dc ? 1 : 0) <= 1) {
            set_word_at(m_, self + kHalfTurns, 0);
            set_word_at(m_, self + kTurned, 0);
        }
    }
    return true;
}

// The held combo ends. Trick_Land as at the landing itself: it treats a plain air off vert apart by the previous state
void SkaterKit::moves_land(Word self) {
    moves::State& s = moves::of(self);
    s.window = s.reverting = s.carry = false;
    s.count = 0;
    const Word previous = word_at(m_, self + kPreviousState);
    set_word_at(m_, self + kPreviousState, 2);
    engine(kTrickLand, {self});
    set_word_at(m_, self + kPreviousState, previous);
}

// Each frame, between the landing and the jump
void SkaterKit::moves_frame(Word self) {
    moves::State& s = moves::of(self);
    const Word clock = global_word(m_, globals::kAnimationClock);
    if (clock < s.clock || age(clock, s.clock) > 120) {   // a retry, another level
        s = moves::State{};
        s.skater = self;
    }
    s.clock = clock;
    if (word_at(m_, self + kInTrick) == 0) {
        s.count = 0;
    }
    if (!s.window && !s.reverting && !s.carry) {
        return;
    }
    const Word state = word_at(m_, self + skater::kState);
    if (state != 0 && state != 7) {   // off the ground again: the combo is the air's
        s.window = s.reverting = s.carry = false;
        return;
    }
    if (s.carry) {   // the manual has started, or never will
        s.carry = false;
        if (word_at(m_, self + kManualMode) == 0) {
            moves_land(self);
        }
        return;
    }
    if (s.reverting) {
        if (half_at(m_, self + skater::kAnimationId) != kHalfTurn) {   // the turn is over
            if (word_at(m_, self + kQueuedManual) != 0 && state == 0) {
                s.window = s.reverting = false;
                s.carry = true;
            } else {
                moves_land(self);
            }
            return;
        }
        moves_revert_drag(self);
        return;
    }
    if (age(clock, s.landed) >= (host_options().moves_game == 3 ? 10u : 30u)) {
        moves_land(self);
    }
}

// The speed a revert takes, a frame
void SkaterKit::moves_revert_drag(Word self) {
    const moves::State& s = moves::of(self);
    const Word velocity = self + trick::kMovement;
    const std::int32_t scale = global_int(m_, globals::kAnimationTimeScale);
    const auto slow = [&](auto&& part) {
        for (Word k = 0; k < 12; k += 4) {
            const std::int32_t v = int_at(m_, velocity + k);
            set_word_at(m_, velocity + k, u(v - (part(v) * scale >> 8)));
        }
    };
    if (host_options().moves_game == 3) {   // down to the speed the brake stops at (update_brake_mode)
        const std::int32_t tilt = std::max(-static_cast<std::int32_t>(static_cast<std::int16_t>(half_at(m_, self + 0x312a))), 0x300);
        const std::int32_t limit = std::max((0x1000 - tilt) * 3 * 0x800 / 208, 0xa000);
        if (integer_sqrt(math_.dot_q12(velocity, velocity)) * 0x40 > limit) {
            slow([&](std::int32_t v) { return v >> s.drag; });
        }
        return;
    }
    constexpr std::int32_t kShare[] = {0x29, 0x7b, 0x1ec, 0x334};   // of 0x1000, by the reverts of the combo
    if (math_.dot_q12(velocity, velocity) > 0x32000) {
        slow([&](std::int32_t v) { return static_cast<std::int32_t>(static_cast<std::int64_t>(v) * kShare[std::clamp(s.count, 1, 4) - 1] >> 12); });
    }
}

// In TrickScript_Update, after the pad history is up to date
void SkaterKit::moves_input(Word self) {
    if (moves::on(moves::kLevelOut)) {
        moves_level_out(self);
    }
    if (!moves::on(moves::kRevert)) {
        return;
    }
    moves::State& s = moves::of(self);
    const Word clock = global_word(m_, globals::kAnimationClock);
    for (Word k = 0; k < 0x20; ++k) {   // kept here: the landing empties the history
        const Word at = self + trick::kPadHistory + 8 * k;
        if (byte_at(m_, at) == kRightCode && byte_at(m_, at + 1) != 0 && word_at(m_, at + 4) == clock) {
            s.trigger = clock;
        }
    }
    if (!s.window || s.reverting || s.trigger == 0 || age(clock, s.trigger) > kPressAge || age(clock, s.landed) > kPressAge || word_at(m_, self + kBailing) != 0 ||
        word_at(m_, self + skater::kState) != 0 || word_at(m_, self + kManualMode) != 0) {
        return;
    }
    const Word name = host_options().moves_text != nullptr ? host_options().moves_text("Revert") : 0;
    if (name == 0) {
        return;
    }
    if (word_at(m_, self + kInTrick) == 0) {
        thiscall(kTakeOff, self);
    }
    thiscall(kApplyGapDefinition, self, {name, 100, 1, 0xffffffffu});
    set_word_at(m_, self + 0x2c70, 1);
    set_word_at(m_, self + kHalfTurns, 0);   // counted: the trick before it has them
    set_word_at(m_, self + kTurned, 0);
    engine(kSoundPlay, {(clock & 2) != 0 ? 0xafu : 0xaeu, 0x2000, 0});   // the ground half turn's two (ground_preparation)
    thiscall(kRequestStart, self, {kHalfTurn, 0});
    skater_at(m_, self).set_field_f4(kTurnFrame);
    set_word_at(m_, self + 0x108, kTurnRate);
    skater_at(m_, self).set_field_2dd0(1);
    skater_at(m_, self).set_field_31f0(0);
    set_byte_at(m_, skater_at(m_, self).action_record_bank().address + kRightTrigger + 1, 0);
    consume_trick_record(self, kRightCode, 1);
    ++s.count;
    const Word since = age(clock, s.last);
    s.drag = s.count == 1 ? 5 : 4 - static_cast<int>(std::clamp<Word>(500 / std::max<Word>(since, 1), 1, 4));
    s.last = clock;
    s.trigger = 0;
    s.reverting = true;
}

// A manual starts on the ground (maybe_manual, its script not run yet): in the window without a revert it is a new combo
void SkaterKit::moves_manual(Word self) {
    moves::State& s = moves::of(self);
    if (s.window && !s.reverting) {
        moves_land(self);
    }
    s.window = s.reverting = s.carry = false;
}

// THPS4's 0x80014678 without its spine transfer
void SkaterKit::moves_level_out(Word self) {
    moves::State& s = moves::of(self);
    const Word state = word_at(m_, self + skater::kState);
    if (state < 1 || state > 3 || word_at(m_, self + kBailing) != 0) {
        s.leveling = s.leveled = false;
        return;
    }
    if (s.leveling) {
        std::array<Word, kOrientationBytes / 4> saved{};
        for (Word k = 0; k < saved.size(); ++k) {
            saved[k] = word_at(m_, self + skater::kOrientation + 4 * k);
        }
        s.left = std::max(s.left - global_int(m_, globals::kAnimationTimeScale), 0);
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, self + kUp + 4 * k, u(s.target[k] - (s.step[k] * s.left >> 8)));
        }
        normalize_fixed12(self + kUp);
        remove_normal_component(self + kForward, (word_at(m_, self + kUp) & 0xffff) | word_at(m_, self + kUp + 4) << 16, word_at(m_, self + kUp + 8) & 0xffff);
        normalize_fixed12(self + kForward);
        for (Word k = 0; k < 3; ++k) {   // the right vector from the forward and the up (update_air_basis)
            set_global_half(m_, mathkit::gte::kRotation + 8 * k, half_at(m_, self + kForward + 4 * k));
            set_global_half(m_, mathkit::gte::kIr + 2 * k, half_at(m_, self + kUp + 4 * k));
        }
        math_.cross_sf12();
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, self + kRight + 4 * k, global_word(m_, mathkit::gte::kMac + 4 * k));
        }
        publish_orientation_basis(self);
        std::int32_t distance = 0;
        for (Word k = 0; k < 3; ++k) {
            const std::int32_t d = s.target[k] - int_at(m_, self + kUp + 4 * k);
            distance += d * d >> 12;
        }
        if (distance < s.distance) {
            s.distance = distance;
            return;
        }
        for (Word k = 0; k < saved.size(); ++k) {
            set_word_at(m_, self + skater::kOrientation + 4 * k, saved[k]);
        }
        fru_from_rotation_matrix(self);
        s.leveling = false;
        return;
    }
    const Word pad = skater_at(m_, self).action_record_bank().address;
    const bool left = byte_at(m_, pad + kLeftTrigger) != 0;
    const bool right = byte_at(m_, pad + kRightTrigger) != 0;
    if (s.leveled || (!left && !right) || (state == 2 && int_at(m_, self + trick::kMovement + 4) > 0)) {
        return;
    }
    normalize_fixed12(self + kUp);
    constexpr std::int32_t kStraightUp[3] = {0, -0x1000, 0};
    for (Word k = 0; k < 3; ++k) {
        const std::int32_t up = int_at(m_, self + kUp + 4 * k);
        s.target[k] = kStraightUp[k];
        s.step[k] = (kStraightUp[k] - up) >> 3;
        if (k != 1) {   // off the wall, over its top
            set_word_at(m_, self + trick::kMovement + 4 * k, word_at(m_, self + trick::kMovement + 4 * k) - 4 * u(up));
        }
    }
    s.left = kLevelFrames << 8;
    s.distance = 0xfde8;
    s.leveling = s.leveled = true;
    if (left) {
        consume_trick_record(self, kLeftCode, 1);
    }
    if (right) {
        consume_trick_record(self, kRightCode, 1);
    }
    set_word_at(m_, self + trick::kMovement + 4, word_at(m_, self + trick::kMovement + 4) - 0xc000u);
    thiscall(kStateTransition, self, {1, 0});
    set_word_at(m_, self + kFromVert, 0);   // no revert after it
}

}  // namespace opentony::runtime::skaterkit
