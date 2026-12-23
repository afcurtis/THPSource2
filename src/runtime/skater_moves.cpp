#include "frame_pacing.hpp"
#include "moves.hpp"
#include "skater_views.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

// The moves of other games on THPS2's skater (plans PSXAssets.md A7 to A9; moves.hpp says what each is). Not retail: written from what THPS3's and THPS4's programs do, on THPS2's fields.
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
constexpr Word kGrindWait = 0x24, kLipWait = 0x51;  // ticks from a script to the next on the same rail, on the same lip
constexpr std::int64_t kFastest = 0x50000;   // ours: THPS2's fastest rides down a ramp
constexpr Word kRandom = 0x004c9340;              // Rnd(n) -> a number below n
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
                if (int_at(m_, self + trick::kMovement) != 0 || int_at(m_, self + trick::kMovement + 8) != 0) {   // just now, by up to a frame's way: back to it, or state 2 may not find it
                    for (const Word k : {0u, 2u}) {
                        const Word at = self + skater::kPosition + 4 * k;
                        set_word_at(m_, at, word_at(m_, at) - u(static_cast<std::int32_t>(std::int64_t{over} * s.target[k] >> 12)));
                    }
                }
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

// ---- the moves that go on from a trick script (THPS4's program; docs/MOVES.md) ----

// 0x00491b80's end: a script starts (0: none runs any more, another run)
void SkaterKit::moves_script_started(Word self, Word script) {
    moves::State& s = moves::of(self);
    s.script = script;
    s.script_clock = global_word(m_, globals::kAnimationClock);
    s.lip_held = false;
    s.lip_next = 0;
    s.spin = {};
    if (script != s.flip_script) {   // a grind, a bail: the flip that was to be doubled is over
        s.flips = 0;
    }
}

// Which of THPS4's four flips a script is by its name, in either stance (its table 0x800d536c), -1 none of them
int SkaterKit::moves_flip_of(Word script) {
    constexpr std::array<const char*, 4> kFlips{"kickflip", "heelflip", "impossible", "pop shove it"};
    for (int command = 0; command < 16; ++command, script = trick_script_command_size(script)) {
        const Word opcode = byte_at(m_, script);
        if (opcode == 0x07) {
            break;
        }
        if (opcode != 0x0b) {
            continue;
        }
        for (std::size_t k = 0; k < kFlips.size(); ++k) {
            const char* wanted = kFlips[k];
            Word at = script + 1;
            while (*wanted != 0 && (byte_at(m_, at) | (byte_at(m_, at) >= 'A' && byte_at(m_, at) <= 'Z' ? 0x20u : 0u)) == static_cast<Word>(static_cast<unsigned char>(*wanted))) {
                ++wanted;
                ++at;
            }
            if (*wanted == 0 && byte_at(m_, at) == 0) {
                return static_cast<int>(k);
            }
        }
        break;
    }
    return -1;
}

// THPS4 0x80013ac0, in front of the first queued script: off vert a flip waits 10 ticks for a second tap, and that 8 for a third. True: not yet
bool SkaterKit::moves_wait_flip(Word self) {
    constexpr Word kEntries = 0x2b38, kCount = 0x2bd8, kHead = 0x2bdc, kFlipButton = 0xa;
    moves::State& s = moves::of(self);
    const Word head = word_at(m_, self + kHead), entry = self + kEntries + 16 * head, script = word_at(m_, entry);
    if (s.flips != 0 && script != s.flip_script) {   // Not THPS4's: a wait another trick or a landing cut short
        s.flips = 0;
    }
    if (word_at(m_, entry + 8) != kFlipButton || word_at(m_, self + skater::kState) != 2 || moves_flip_of(script) < 0) {   // Not THPS4's: a flip that has no double starts at once
        return false;
    }
    if (age(global_word(m_, globals::kAnimationClock), word_at(m_, entry + 4)) < (s.flips == 0 ? 10u : 8u)) {
        return true;
    }
    const Word next = (head + 1) % 10, second = self + kEntries + 16 * next;
    if (int_at(m_, self + kCount) < 2 || word_at(m_, second + 8) != kFlipButton || word_at(m_, second) != script) {
        return false;
    }
    set_word_at(m_, self + kHead, next);
    set_word_at(m_, self + kCount, word_at(m_, self + kCount) - 1);
    s.flip_script = script;
    s.flips = s.flips == 0 ? 2 : 3;
    return s.flips == 2;
}

// The script's name command (its text at +0x29c4) in a double or triple: the name it goes by, and how the board turns until the script's end of the trick
void SkaterKit::moves_flip_named(Word self) {
    static constexpr std::array<std::array<const char*, 4>, 2> kNames{{{"Double Kickflip", "Double Heelflip", "Double Impossible", "Double Pop Shove It"},
                                                                       {"Triple Kickflip", "Triple Heelflip", "Triple Impossible", "Triple Pop Shove It"}}};
    moves::State& s = moves::of(self);
    const Word command = word_at(m_, self + 0x29c4) - 1;
    const int flip = moves_flip_of(command);
    const Word name = flip >= 0 && host_options().moves_text != nullptr ? host_options().moves_text(kNames[s.flips - 2][static_cast<std::size_t>(flip)]) : 0;
    if (name == 0) {
        s.flips = 0;
        set_word_at(m_, self + 0x108, 0x10000);
        return;
    }
    set_word_at(m_, self + 0x29c4, name);
    moves::Spin spin{.count = s.flips};
    Word at = command;
    for (int k = 0; k < 40 && byte_at(m_, at) != 0x07; ++k, at = trick_script_command_size(at)) {
        const auto operand = [&] { return static_cast<std::int16_t>(half_at(m_, at + 1)); };
        if (byte_at(m_, at) == 0x01) {
            spin.animation = static_cast<std::uint16_t>(operand());
        } else if (byte_at(m_, at) == 0x0d) {
            spin.end = operand();
        } else if (byte_at(m_, at) == 0x20) {
            s.spin = spin;
            break;
        }
    }
}

// May a grind or (`lip`) a lip trick be selected now, on a rail or on a lip
bool SkaterKit::moves_extends(Word self, bool lip) {
    const moves::State& s = moves::of(self);
    const Word since = age(global_word(m_, globals::kAnimationClock), s.script_clock);
    return word_at(m_, self + skater::kState) == 4 ? moves::on(moves::kGrindExtend) && !lip && since >= kGrindWait : moves::on(moves::kLipExtend) && lip && s.lip_held && since >= kLipWait;
}

// THPS4 0x800137f0, states 4 and 8: another special grind on the rail, or another lip trick once this one has come down
void SkaterKit::moves_extend_grind(Word self, Word script) {
    moves::State& s = moves::of(self);
    if (script == s.script) {
        return;
    }
    if (word_at(m_, self + skater::kState) == 8) {
        s.lip_next = script;
        return;
    }
    trick_script_start(self, script);
    set_word_at(m_, self + 0x2c70, 1);
    ++s.grind_extensions;
    std::int64_t speed = 0;
    for (Word k = 0; k < 12; k += 4) {
        const std::int64_t v = int_at(m_, self + trick::kMovement + k);
        speed += v * v;
    }
    for (Word k = 0; k < 12 && speed < kFastest * kFastest; k += 4) {   // and a quarter faster; not THPS4's: up to a speed, or a rail without an end has none either
        const std::int32_t v = int_at(m_, self + trick::kMovement + k);
        set_word_at(m_, self + trick::kMovement + k, u(v + (v >> 2)));
    }
}

// THPS4 0x80017330, on the rail: Grind pressed again, the ordinary grind of the direction held
void SkaterKit::moves_rail_frame(Word self) {
    if (word_at(m_, self + skater::kState) != 4 || word_at(m_, self + 0x2e90) == 0 || !moves_extends(self, false) || byte_at(m_, skater_at(m_, self).action_record_bank().address + 1) == 0) {
        return;
    }
    const Word pattern = derive_trick_pattern(self);
    if (word_at(m_, self + 0x2c08) != 0) {
        set_word_at(m_, self + 0x2bec, word_at(m_, self + 0x2bec) ^ 1);
        set_word_at(m_, self + 0x2bf8, word_at(m_, self + 0x2bf8) ^ 1);
    }
    const Word index = word_at(m_, self + 0x2bf0) + 2 * word_at(m_, self + 0x2be8) + 4 * word_at(m_, self + 0x2bec) + 8 * word_at(m_, self + 0x2bf8) + 16 * pattern;
    const auto offset = static_cast<std::int16_t>(half_at(m_, global_word(m_, globals::kGrindScriptOffsets) + 2 * index));
    moves_extend_grind(self, u(offset) + global_word(m_, globals::kTricksBinary));
}

// THPS4 0x80013d68, state 8: a lip trick is held until another is to come or the skater jumps
bool SkaterKit::moves_lip_leaves(Word self) {
    constexpr Word kJump = 0xb;
    moves::State& s = moves::of(self);
    bool leaves = s.lip_next != 0;
    for (Word k = 0; k < 0x20 && !leaves; ++k) {
        const Word at = self + trick::kPadHistory + 8 * k;
        leaves = byte_at(m_, at) == kJump && byte_at(m_, at + 1) != 0 && word_at(m_, at + 4) > word_at(m_, self + 0x2a10);
    }
    s.lip_held = !leaves;
    return leaves;
}

// THPS4's changes to a lip trick's end (0x800235a0): turned round into the next one, or down the ramp as off vert
void SkaterKit::moves_lip_next(Word self) {
    moves::State& s = moves::of(self);
    set_word_at(m_, self + 0x2c70, 1);
    if (const Word script = s.lip_next; script != 0) {
        for (Word row = 0; row < 3; ++row) {   // right and forward turned
            for (const Word at : {self + skater::kOrientation + 6 * row, self + skater::kOrientation + 6 * row + 4}) {
                set_half_at(m_, at, static_cast<std::uint16_t>(0u - half_at(m_, at)));
            }
        }
        fru_from_rotation_matrix(self);
        set_word_at(m_, self + skater::kFlags, word_at(m_, self + skater::kFlags) ^ 2);
        trick_script_start(self, script);
        ++s.lip_extensions;
        thiscall(kStateTransition, self, {4, 0});
        return;
    }
    thiscall(kStateTransition, self, {2, 0});
    set_word_at(m_, self + kFromVert, 1);
    set_word_at(m_, self + trick::kMovement + 4, u((int_at(m_, self + 0x2f54) >> 12) * 3 / 2 + 0x28) << 12);
}

// THPS4 0x800125d8: a grind or lip trick starts, and the lip's balance is carried from the one before as the rail's is
void SkaterKit::moves_lip_grind(Word self, bool same_rail) {
    moves::State& s = moves::of(self);
    if (same_rail) {
        s.lip_time += 0x28000;
    } else {
        s.lip_swing = 0;
    }
    s.lip_ready = 0;
    const std::int32_t stat = profile_value(self, 8);
    s.lip_swing = s.lip_swing * ((5000 - 30 * stat) * 60 / 10000) / 100 * ((s.lip_time >> 12) + 0x3c) / ((stat + 350) / 5);
}

// THPS4 0x8001bae4: a lip trick's balance, the numbers of the rail's (update_rail_physics) with the lip stat
void SkaterKit::moves_lip_balance(Word self) {
    moves::State& s = moves::of(self);
    if (!s.lip_held) {
        return;
    }
    const std::int32_t scale = global_int(m_, globals::kAnimationTimeScale), stat = profile_value(self, 8);
    const auto frames = [&] { return global_word(m_, 0x0056a940); };
    s.lip_time += global_int(m_, 0x0056a93c);
    const std::int32_t longer = (s.lip_time >> 12) + 0x3c, heavy = (stat + 350) / 5;
    s.lip_bar += framepacing::scaled_carry(framepacing::CarrySite::rail_swing, self, s.lip_bar / ((21 * stat + 4000) / 100) * longer / heavy * scale);
    s.lip_bar += framepacing::scaled_carry(framepacing::CarrySite::rail_push, self, s.lip_swing * longer / heavy * scale);
    if (framepacing::frame_count_step(frames) != 0) {
        const std::int32_t size = std::abs(s.lip_swing);
        s.lip_swing += (static_cast<std::int32_t>(engine_value(kRandom, {u(size)})) - size / 2) / 10;
    }
    if ((engine_value(kGetCheat, {5}) & 0xff) != 0) {
        s.lip_bar = 0;
    }
    const Word pad = skater_at(m_, self).action_record_bank().address;
    const std::int32_t stick = static_cast<std::int8_t>(skater_at(m_, self).field_31a1());
    const bool left = byte_at(m_, pad + 0x80) != 0 || stick < -0x28, right = byte_at(m_, pad + 0x90) != 0 || stick > 0x28;
    if (!left && !right) {
        s.lip_ready = 1;
    }
    if (s.lip_ready != 0 && (left || right)) {
        s.lip_swing += (left ? -1 : 1) * (scale * 20 >> 8);
    } else if (std::abs(s.lip_swing) < (2000 - 10 * stat) / 100 && framepacing::runs_30hz_frame(frames)) {
        const std::int32_t low = (8000 - 33 * stat) / 100;
        s.lip_swing = static_cast<std::int32_t>(engine_value(kRandom, {u(low)})) - low / 2;
    }
}

}  // namespace opentony::runtime::skaterkit
