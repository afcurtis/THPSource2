#include "moves.hpp"
#include "skater_views.hpp"

#include <algorithm>
#include <array>

// The moves of other games on THPS2's skater (plans PSXAssets.md A7, A8; moves.hpp says what each is). Not retail: written from what THPS3's and THPS4's programs do, on THPS2's fields.
// Every member here is reached only with its switch on.

namespace opentony::runtime::skaterkit {

using namespace views;

namespace {

using Word = std::uint32_t;

constexpr Word kTakeOff = 0x0048f5f0;             // Trick_TakeOff (thiscall)
constexpr Word kTrickLand = 0x0048f8f0;           // Trick_Land (thiscall)
constexpr Word kRequestStart = 0x004903f0;        // Animation_RequestStart(animation, source line) (thiscall)
constexpr Word kStateTransition = 0x004900b0;     // CBruce__StateTransition(state, source line) (thiscall)
constexpr Word kRequestRange = 0x00490450;        // Animation_RequestRange(animation, from, to, source line) (thiscall)
constexpr Word kInitQuery = 0x004624d0;           // M3D_InitCollisionQuery(record)
constexpr Word kZoneQuery = 0x00466090;           // M3D_QueryZoneCollision(record, 1)
constexpr Word kQuery = pcplatform::kScratchBase + 0xf50;   // the query record do_ground_physics uses, which runs later in the frame
constexpr Word kLipsOff = 0x00567c7c;             // dword: set, a query passes the lips' faces
constexpr Word kFlagLip = 0x0056b768, kFlagSolidLip = 0x0056b7ac;   // of the face a query met: a lip; the part of one that is seen, not the unseen wall over it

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
constexpr std::int32_t kLevelFrames = 8, kSpineFrames = 16;
constexpr Word kSpineReach = 512;                 // world units behind the wall
constexpr Word kSpineDrop = 6000u << 12;          // below the far side
constexpr std::int32_t kKickWait = 0x8000;        // he still rises this fast (8 units a frame)
constexpr Word kKick = 0xc000;                    // upwards, at the start of either
constexpr std::int32_t kSpineSpeed = 64, kFall = 13000;   // over the spine, units a frame; what falling adds a frame
constexpr Word kManualAnimation = 0x28, kNoseManualAnimation = 0x29;   // held at their ends, frames 12 and 14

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
        moves::clear(self, clock);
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
    if (moves::on(moves::kLevelOut | moves::kSpine)) {
        moves_air_turn(self);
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

// Is there a spine under the skater: a line as THPS4's, from 512 units behind his wall back to him, meets the unseen wall that holds a skater over another ramp's lip.
// 1 with that wall in the state, 0 not, 2 not yet: it met the lip itself, seen, below where that wall starts
int SkaterKit::moves_find_spine(Word self) {
    moves::State& s = moves::of(self);
    Word at[3], up[3];
    for (Word k = 0; k < 3; ++k) {
        at[k] = word_at(m_, self + skater::kPosition + 4 * k);
        up[k] = k == 1 ? 0 : word_at(m_, self + kUp + 4 * k);
    }
    const auto query = [&](const Word* from, const Word* to) {
        for (Word k = 0; k < 3; ++k) {
            set_word_at(m_, kQuery + 4 * k, from[k]);
            set_word_at(m_, kQuery + 0xc + 4 * k, to[k]);
        }
        engine(kInitQuery, {kQuery});
        engine(kZoneQuery, {kQuery, 1}, query_line(kQuery));
        read_surface_flags(kQuery);
        return word_at(m_, kQuery + 0x68) != 0;
    };
    std::int32_t normal[3];
    const auto behind = [&](Word y) {   // THPS4's line at that height: 1 a spine, 2 the lip itself, 0 none
        const Word far[3] = {at[0] - up[0] * kSpineReach, y, at[2] - up[2] * kSpineReach}, near[3] = {at[0], y, at[2]};
        if (!query(far, near) || global_word(m_, kFlagLip) == 0) {
            return 0;
        }
        std::int32_t facing = 0;
        for (Word k = 0; k < 3; ++k) {
            normal[k] = static_cast<std::int16_t>(half_at(m_, kQuery + 0x78 + 2 * k));
            facing += normal[k] * static_cast<std::int32_t>(up[k]) >> 12;
        }
        if (facing > -0x800) {   // Not THPS4's: a wall across the skater's own is no other side
            return 0;
        }
        return global_word(m_, kFlagSolidLip) != 0 ? 2 : 1;
    };
    const std::int64_t speed = int_at(m_, self + trick::kMovement + 4);
    if (const int found = behind(at[1]); found == 0) {
        // Not THPS4's: the other lip may be the higher one; then he waits until he is over it, if he will be
        return speed < -kKickWait && behind(at[1] - u(static_cast<std::int32_t>(speed * speed / (2 * kFall)))) != 0 ? 2 : 0;
    } else if (found == 2) {
        return 2;
    }
    std::int64_t across = 0;   // to that wall, 20.12
    for (Word k = 0; k < 3; ++k) {
        s.target[k] = normal[k];
        s.wall[k] = int_at(m_, kQuery + 0x6c + 4 * k);
        across += std::int64_t{static_cast<std::int32_t>(u(s.wall[k]) - at[k])} * normal[k] >> 12;
    }
    // Not THPS4's: the way over is looked at too, in two lines along the arc he will fly, and with something solid on it there is no transfer
    const std::int64_t rise = speed - static_cast<std::int64_t>(kKick);
    const auto along = [&](std::int64_t way, Word* out) {   // that far over
        const std::int64_t t = way / kSpineSpeed;           // frames, 20.12
        out[0] = at[0] + u(static_cast<std::int32_t>(way * normal[0] >> 12));
        out[1] = at[1] + u(static_cast<std::int32_t>((rise * t >> 12) + (kFall * t / 2 * t >> 24)));
        out[2] = at[2] + u(static_cast<std::int32_t>(way * normal[2] >> 12));
    };
    Word middle[3], past[3];
    along(across / 2, middle);
    along(across + (30 << 12), past);
    const Word saved = global_word(m_, kLipsOff);
    set_global_word(m_, kLipsOff, 1);
    bool free = !query(at, middle) && !query(middle, past);
    if (free) {   // and what he comes down on: a ramp, not a flat roof or nothing at all
        const Word below[3] = {past[0], past[1] + kSpineDrop, past[2]};
        free = query(past, below) && static_cast<std::int16_t>(half_at(m_, kQuery + 0x7a)) > -0xe00;
    }
    set_global_word(m_, kLipsOff, saved);
    return free ? 1 : 0;
}

// THPS4's 0x80014678: the spine transfer, else the level out
void SkaterKit::moves_air_turn(Word self) {
    moves::State& s = moves::of(self);
    const Word state = word_at(m_, self + skater::kState);
    if (state < 1 || state > 3 || word_at(m_, self + kBailing) != 0) {
        s.leveling = s.leveled = s.spine = false;
        return;
    }
    if (s.leveling) {
        std::array<Word, kOrientationBytes / 4> saved{};
        for (Word k = 0; k < saved.size(); ++k) {
            saved[k] = word_at(m_, self + skater::kOrientation + 4 * k);
        }
        s.left = std::max(s.left - global_int(m_, globals::kAnimationTimeScale), 0);
        for (Word k = 0; k < 3; ++k) {
            std::int32_t up = s.target[k] - (s.step[k] * s.left >> 8);
            if (s.spine && k == 1) {   // over the top: straight up half way (THPS4's own numbers for this jump two thirds of the way there in the first frame)
                const std::int32_t half = kSpineFrames << 7, off = s.left > half ? s.left - half : half - s.left;
                up = -0x1000 + ((s.left > half ? s.from[1] : s.target[1]) + 0x1000) * off / half;
            }
            set_word_at(m_, self + kUp + 4 * k, u(up));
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
        if (s.spine) {
            std::int32_t over = 0;
            for (Word k = 0; k < 3; ++k) {
                over += static_cast<std::int32_t>(std::int64_t{static_cast<std::int32_t>(word_at(m_, self + skater::kPosition + 4 * k) - u(s.wall[k]))} * s.target[k] >> 12);
            }
            if (over >= 0) {   // past the wall: down along it
                set_word_at(m_, self + trick::kMovement, 0);
                set_word_at(m_, self + trick::kMovement + 8, 0);
            }
            if (s.left > 0) {
                return;
            }
            s.leveling = false;   // held to that wall from here, as to the one he left
            for (Word k = 0; k < 3; ++k) {
                set_half_at(m_, self + 0x3128 + 2 * k, static_cast<std::uint16_t>(s.target[k]));
                set_half_at(m_, self + 0x80 + 2 * k, static_cast<std::uint16_t>(s.target[k]));
                set_word_at(m_, self + 0x3134 + 4 * k, u(s.target[k]));
            }
            set_word_at(m_, self + 0x3130, 0x19000);
            set_word_at(m_, self + 0x2d9c, 0);
            thiscall(kStateTransition, self, {2, 0});
            // THPS2 turns a skater held to a wall to face down the slope he left it from, while the player does not spin him: the new wall's, or a transfer at an angle lands sideways
            set_word_at(m_, self + 0x2d90, 15);
            set_word_at(m_, self + 0x3118, 0);
            set_word_at(m_, self + 0x311c, 0x32c8);
            set_word_at(m_, self + 0x3120, 0);
            return;
        }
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
    const int over = state == 2 && moves::on(moves::kSpine) ? moves_find_spine(self) : 0;
    if (over == 2) {
        return;
    }
    const Word name = over == 1 && host_options().moves_text != nullptr ? host_options().moves_text("Spine Transfer") : 0;
    s.spine = name != 0;
    if (s.spine) {
        thiscall(kApplyGapDefinition, self, {name, 1000, 0, 0xffffffffu});
        ++s.spines;
        for (Word k = 0; k < 3; ++k) {
            s.from[k] = int_at(m_, self + kUp + 4 * k);
            s.step[k] = (s.target[k] - s.from[k]) / kSpineFrames;
            if (k != 1) {
                set_word_at(m_, self + trick::kMovement + 4 * k, word_at(m_, self + trick::kMovement + 4 * k) + u(s.target[k]) * u(kSpineSpeed));
            }
        }
    } else if (!moves::on(moves::kLevelOut)) {
        return;
    }
    constexpr std::int32_t kStraightUp[3] = {0, -0x1000, 0};
    for (Word k = 0; k < 3 && !s.spine; ++k) {
        const std::int32_t up = int_at(m_, self + kUp + 4 * k);
        s.target[k] = kStraightUp[k];
        s.step[k] = (kStraightUp[k] - up) >> 3;
        if (k != 1) {   // off the wall, over its top
            set_word_at(m_, self + trick::kMovement + 4 * k, word_at(m_, self + trick::kMovement + 4 * k) - 4 * u(up));
        }
    }
    s.left = (s.spine ? kSpineFrames : kLevelFrames) << 8;
    s.distance = 0xfde8;
    s.leveling = s.leveled = true;
    if (left) {
        consume_trick_record(self, kLeftCode, 1);
    }
    if (right) {
        consume_trick_record(self, kRightCode, 1);
    }
    set_word_at(m_, self + trick::kMovement + 4, word_at(m_, self + trick::kMovement + 4) - kKick);
    thiscall(kStateTransition, self, {1, 0});
    set_word_at(m_, self + kFromVert, 0);   // no revert after it; a spine transfer's own wall sets it again
}

// THPS4's 0x80017c70 up to its balance, which is THPS2's: in the manual's held pose the right trigger starts the turn, and at its end the skater faces the other way in the other manual
void SkaterKit::moves_pivot(Word self) {
    const Word mode = word_at(m_, self + kManualMode);
    const Word animation = half_at(m_, self + skater::kAnimationId);
    const std::uint16_t* const turns = host_options().extra_animations;
    // Not THPS4's: is a turn's animation in the bank the level was loaded with
    const auto there = [&](Word number) {
        const Word table = word_at(m_, 0x0056d444 + 0x44 * byte_at(m_, self + 0x1f));
        return number != 0 && table != 0 && number < word_at(m_, table) && word_at(m_, table + 8 + 8 * number) != 0;
    };
    if (mode != 1 && mode != 2) {
        return;
    }
    const bool turning = animation != 0 && (animation == turns[moves::kPivotAnimation] || animation == turns[moves::kNosePivotAnimation]);
    if (!turning) {
        if (byte_at(m_, skater_at(m_, self).action_record_bank().address + kRightTrigger) == 0 || byte_at(m_, self + 0xf8) != 3 || (animation != kManualAnimation && animation != kNoseManualAnimation)) {
            return;
        }
        const Word turn = turns[mode == 1 ? moves::kPivotAnimation : moves::kNosePivotAnimation];
        if (there(turn)) {
            thiscall(kRequestStart, self, {turn, 0});
            return;
        }
        // without it: at once, a tap a turn
        if (byte_at(m_, skater_at(m_, self).action_record_bank().address + kRightTrigger + 1) == 0) {
            return;
        }
    } else if (byte_at(m_, self + 0x107) == 0) {
        return;
    }
    moves::State& s = moves::of(self);
    set_word_at(m_, self + skater::kFlags, word_at(m_, self + skater::kFlags) ^ 2);
    const bool nose = mode == 2;
    if (const Word name = host_options().moves_text != nullptr ? host_options().moves_text(nose ? "Nose Pivot" : "Pivot") : 0; name != 0) {
        thiscall(kApplyGapDefinition, self, {name, nose ? 100u : 150u, 0, 0xffffffffu});
    }
    ++(nose ? s.nose_pivots : s.pivots);
    const Word held = nose ? 12 : 14;
    set_word_at(m_, self + kManualMode, nose ? 1 : 2);
    thiscall(kRequestRange, self, {nose ? kManualAnimation : kNoseManualAnimation, held, 0, 0});
    set_half_at(m_, self + 0xfa, static_cast<std::uint16_t>(held));   // swaying about that frame, as the manual's script leaves it (its command 0x18)
    set_half_at(m_, self + 0xfc, 5);
    set_half_at(m_, self + 0xfe, static_cast<std::uint16_t>(global_word(m_, globals::kAnimationClock)));
    set_byte_at(m_, self + 0xf8, 3);
}

}  // namespace opentony::runtime::skaterkit
