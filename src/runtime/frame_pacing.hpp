// Frame pacing of the standalone (docs: THPS2 post_phase_5/framerate.md). The game limits a scene to one per two simulation ticks (1/60 s each), which is its 30 fps.
// `limiter_ticks` is that two. The default reproduces retail; the launcher's frame rate (OT_FRAME_RATE) sets it. No host state lives in guest memory.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace opentony::runtime::framepacing {

struct Pacing {
    std::uint32_t limiter_ticks = 2;   // PcSystem::begin_scene waits until this many ticks have passed since the last scene
    bool exact_clock = false;          // realtime delivery: the tick words follow the wall clock exactly, not 0.96 a timer call
    bool count_30hz = false;           // a counter the game keeps in frames adds the 30 Hz frames this frame is worth (0x0056a940: 1 at 30 fps, 0 or 1 at 60), not 1
    double period_ticks = 2.0;         // a scene in ticks (60 / the frame rate): 2 (30 fps), 1 (60), 0.5 (120), 0.4167 (144), 0.3636 (165), 0.25 (240)
    bool sub_tick = false;             // F2 (above 60 fps): a scene is shorter than a tick, so the limiter and the time step read the tick accumulators (doubles), not the whole tick words
    bool carry_fraction = false;       // F2B (120 fps and above): a small value times the frame scale keeps the part the shift drops for the next frame (scaled_carry)
};

inline Pacing& pacing() {
    static Pacing value;
    return value;
}

inline void set_pacing(const Pacing& value) { pacing() = value; }
inline std::uint32_t limiter_ticks() { return pacing().limiter_ticks; }

// F2A: the sub-tick clock. At 120 fps a scene is half a tick, and the whole tick words give frames of 0 and 1 ticks: a limiter that cannot wait half a tick and a frame scale that jumps
// between 42 and 85. With `sub_tick` the limiter (PcSystem::begin_scene) and the time step (CoreKit::animation_clock_update) work on the accumulators the tick words are the truncations
// of (0x006a0590 frame, 0x006a0598 game: doubles, in ticks). What they must remember is here, host-side: the exact time of the last scene, the exact game time of the last frame and
// the last three frame lengths (retail keeps three whole ones at 0x0056868c). A time that is behind the stored one (a new level or a restarted timer zeroes the accumulators) starts again.
struct SubTick {
    bool scene_known = false;
    double last_scene = 0.0;                 // the frame accumulator when the last scene began
    bool frame_known = false;
    double last_game = 0.0;                  // the game accumulator at the last time step
    double lengths[3] = {0.0, 0.0, 0.0};     // the last three frame lengths in ticks (not stored while paused, as retail)
    std::uint32_t index = 0;
    double scale_carry = 0.0;                // F2E: the part of the frame scale the rounding left out, given to the next frame (see sub_tick_scale)
    double step_carry = 0.0;                 // and of the frame step (sub_tick_step)
    bool held = false;                       // lockstep: a delivery since the last scene was already held (see lockstep_holds)
};

inline SubTick& sub_tick_state() {
    static SubTick value;
    return value;
}

// the limiter: true while the scene must still wait (retail: tick < last scene tick + 2)
inline bool scene_waits(double frame_time) {
    SubTick& state = sub_tick_state();
    if (!state.scene_known || frame_time < state.last_scene) {
        state.scene_known = true;
        state.last_scene = frame_time;
    }
    return frame_time < state.last_scene + pacing().period_ticks;
}

// F2D: the frame accumulator value at which the limiter lets the next scene begin, exactly (the last scene + the period), or 0 when no scene is known or the time went back.
// Realtime delivery waits for it (a precise wait) and sets the accumulator to it; the limiter's own deadline, so the two cannot disagree.
inline double scene_due(double frame_time) {
    const SubTick& state = sub_tick_state();
    if (!state.scene_known || frame_time < state.last_scene) {
        return 0.0;
    }
    return state.last_scene + pacing().period_ticks;
}

// The same on whole ticks (60 fps, PcSystem::begin_scene's retail test: tick < last scene tick + limiter): the frame accumulator value of the deadline, or 0 when it is not ahead
// by at most one period (a last scene tick that is ahead of the clock is a stale one: the accumulators were zeroed).
inline double whole_tick_due(double frame_time, std::uint32_t last_scene_tick, std::uint32_t limiter) {
    const double due = static_cast<double>(last_scene_tick) + static_cast<double>(limiter);
    return due > frame_time && due - frame_time <= static_cast<double>(limiter) ? due : 0.0;
}

inline void scene_begins(double frame_time) {
    sub_tick_state().scene_known = true;
    sub_tick_state().last_scene = frame_time;
    sub_tick_state().held = false;
}

// Realtime with a frame rate set: count this delivery and return how many there have been since the last scene, this one included. `scene_mark` names the last scene (at 120 its
// exact time, at 60 the last scene tick word 0x0056e840: both change with every scene). A frame in a level has one delivery (Game_FrameTick) or two (the music update's message
// pump, every 32 frames). A loop that waits on the whole tick words and draws no scene (the menus' own two-tick limiters, a loading screen) delivers again and again: from the
// third delivery on, one that brought no whole tick waits for the next one (precisely) instead of spinning (measured: 75 % of a core in the menus at 120 after F2D).
struct IdleCount {
    double mark = -1.0;
    std::uint32_t since = 0;
};

inline IdleCount& idle_count() {
    static IdleCount value;
    return value;
}

inline std::uint32_t count_delivery(double scene_mark) {
    IdleCount& state = idle_count();
    if (scene_mark != state.mark) {
        state.mark = scene_mark;
        state.since = 0;
    }
    return ++state.since;
}
constexpr std::uint32_t kIdleDelivery = 3;

// Lockstep only. A delivery is one scene period of time, and a frame has one (Game_FrameTick). Some frames have a second: the music update pumps the window's messages through
// Game_FrameTick every 32 frames, which in retail takes no time. On whole ticks the limiter absorbs it at 30 fps (and 60 fps gets a two-tick frame every 32); here it would make
// that frame two periods long. So the first delivery that finds the scene's period already passed adds no time. Only the first: a loop that waits for ticks and draws no scene
// (a loading screen) still sees the clock move.
inline bool lockstep_holds(double frame_time) {
    SubTick& state = sub_tick_state();
    if (!state.scene_known || state.held || frame_time < state.last_scene + pacing().period_ticks) {
        return false;
    }
    state.held = true;
    return true;
}

// CoreKit::fps_init: retail stores three frames of two ticks and a last frame two ticks ago; here three periods and a last frame one period ago
inline void sub_tick_restart(double game_time) {
    SubTick& state = sub_tick_state();
    for (double& length : state.lengths) {
        length = pacing().period_ticks;
    }
    state.index = 0;
    state.frame_known = true;
    state.last_game = game_time - pacing().period_ticks;
    state.scale_carry = 0.0;
    state.step_carry = 0.0;
}

// F2E: a whole number for a quantity that is `exact` a frame, the rounding's remainder carried to the next frame, so the frames add up to the exact total. At 144 fps the frame
// scale is 53.33: rounded alone it is 53 every frame and the game runs 0.6 % slow (165: 46.55 rounds to 47, 1 % fast); carried it is 53, 53, 54, ... and averages 53.33.
// A value within a millionth of a whole number is taken as that number, so 60, 120 and 240 fps, whose values are whole, come out exactly as before and nothing is carried.
inline long carried_round(double exact, double& carry) {
    const double nearest = std::round(exact);
    if (std::fabs(exact - nearest) < 1e-6) {
        return static_cast<long>(nearest);
    }
    const long whole = std::lround(exact + carry);
    carry += exact - static_cast<double>(whole);
    if (carry > 1.0 || carry < -1.0) {   // (a jump in the frame lengths: start the remainder again rather than pay it back over many frames)
        carry = 0.0;
    }
    return whole;
}

// the length of this frame in ticks (the game time since the last call), stored as one of the three unless paused
inline double frame_length(double game_time, bool paused) {
    SubTick& state = sub_tick_state();
    double length = pacing().period_ticks;
    if (state.frame_known && game_time >= state.last_game) {
        length = game_time - state.last_game;
    }
    state.frame_known = true;
    state.last_game = game_time;
    if (!paused) {
        state.lengths[state.index] = length;
        state.index = (state.index + 1) % 3;
    }
    return length;
}

// the frame scale (0x0056865c) from the three lengths: retail is sum x 256 / 6 with a sum above 15 counted as 15 and an empty sum as 1 tick; here rounded with the remainder
// carried (F2E), and at least 1. Called once a frame (not while paused).
inline std::uint32_t sub_tick_scale() {
    SubTick& state = sub_tick_state();
    double sum = state.lengths[0] + state.lengths[1] + state.lengths[2];
    if (sum > 15.0) {
        sum = 15.0;
    }
    const long scale = carried_round(sum * 256.0 / 6.0, state.scale_carry);
    return scale < 1 ? 1u : static_cast<std::uint32_t>(scale);
}

// the frame step (0x0056a93c): retail is whole ticks << 11; here the length x 2048, rounded with the remainder carried (F2E). Called once a frame.
inline std::uint32_t sub_tick_step(double length) {
    const long step = carried_round(length * 2048.0, sub_tick_state().step_carry);
    return step < 0 ? 0u : static_cast<std::uint32_t>(step);
}

// A replay frame's time step in ticks (Replay_ApplySkaterFrame): the 4-bit step the recorder wrote, read back. The recorder writes the time since the last recorded frame, at most 15, and
// carries the rest to the next frames (Replay_WriteFrame: a pause, the rules screen before a heat or a slow load is a backlog drained 15 ticks a frame), so the first frames after any pause
// are 15, 15, ..., then the rest; retail waits each one out (a quarter second a frame, 4 fps, measured: the replay behind the Competition standings). With `retail_fixes` a step above
// four ticks (a stall of the recorded game, never its 30 Hz cadence of two) is played as the two, so the replay starts smoothly and the clock goes on from there.
inline std::uint32_t replay_step_ticks(std::uint32_t recorded, bool retail_fixes) { return retail_fixes && recorded > 4 ? 2u : recorded; }

// The frame rates the standalone runs at (OT_FRAME_RATE): 30 is the game's own; the others draw a scene every 60 / rate ticks.
inline bool supported_frame_rate(int rate) { return rate == 30 || rate == 60 || rate == 120 || rate == 144 || rate == 165 || rate == 240; }

// The pacing for a frame rate. 60 keeps the whole-tick clock (F1); above it the scene is shorter than a tick and runs on the sub-tick clock (F2A), with the fractions of small
// scaled values carried (F2B) from 120 up.
inline Pacing pacing_for(int rate) {
    Pacing value;
    // Played in real time, 30 fps waits for its two ticks to the microsecond too: on the timer callback's 0.96 of a tick a call and Sleep(1) one frame in eight came out three ticks
    // long (50 ms). Everything counted stays retail's, and so does lockstep, which has no use for the flag.
    value.exact_clock = true;
    if (rate == 30 || !supported_frame_rate(rate)) {
        return value;
    }
    value.limiter_ticks = 1;
    value.count_30hz = true;
    value.period_ticks = 60.0 / static_cast<double>(rate);
    value.sub_tick = rate > 60;
    value.carry_fraction = rate >= 120;
    return value;
}

// What a frame counter adds each frame. Retail adds 1 (every frame is two ticks); with the flag, the whole 30 Hz frames this frame is worth, which the game's own clock
// (CoreKit::animation_clock_update) keeps in `frames_this_frame`, the odd tick carried to the next frame.
// The air move is explicit Euler: position += velocity x dt, and the pull is added to the velocity after it. Over time t that leaves the position A t²/2 - A dt t / 2
// (A the pull for one retail frame, dt the frame in retail frames = scale / 256), so a frame half as long has half the error and a jump at 60 fps comes out about 5.5 %
// lower than retail's. This is the displacement a frame of `scale` must add (A dt (dt - 1) / 2) to follow retail's own trajectory at every retail frame; 0 with the
// flag off or at scale 256 (retail).
inline std::int32_t retail_step_offset(std::int32_t pull, std::int32_t scale) {
    if (!pacing().count_30hz || scale >= 256 || scale <= 0) {
        return 0;
    }
    return static_cast<std::int32_t>(-(static_cast<std::int64_t>(pull) * scale * (256 - scale)) / (2 * 256 * 256));
}

template <typename Frames>
inline std::uint32_t frame_count_step(Frames&& frames_this_frame) {   // lazy: retail's path reads nothing new
    // (never below 0: loops count up to it, and a clock set back would make it four billion)
    return pacing().count_30hz ? static_cast<std::uint32_t>(std::max(static_cast<std::int32_t>(frames_this_frame()), 0)) : 1u;
}

// A count of 30 Hz frames that runs down to 0 and is tested for 0 (or for not 0). A frame of a slow PC is worth two (24 to 28 fps with a frame rate of 60 or more set), and a count of 1
// less 2 passed 0 and never ended: the push went on, the camera flew off (the person's Bullring, 2026-12-25). The last step stops on 0; a step of 1, retail's, is the plain subtraction.
template <typename Frames>
inline std::uint32_t count_down(std::uint32_t left, Frames&& frames_this_frame) {
    const std::uint32_t step = frame_count_step(frames_this_frame);
    return static_cast<std::int32_t>(left) > 0 && left < step ? 0u : left - step;
}

// F1.5B: the point timer. TrickScore_AdvancePointTimer credits (step x share) >> 12 points a call, step being this frame's ticks << 11 (0x1000 at 30 fps, 0x800 at 60) and share the points
// the caller worked out for a retail frame. A frame half as long credits half of it, and the shift throws the half point away (a share of 1 earned nothing at 60). With the flag the part
// below a point is carried to the next call, per skater and host-side; a step of 0x1000 adds no fraction, so a whole 30 Hz frame credits what retail does. `product` is retail's step x share.
inline std::int32_t point_credit(std::uint32_t skater, std::int32_t product) {
    if (!pacing().count_30hz) {
        return product >> 12;
    }
    static std::unordered_map<std::uint32_t, std::int32_t> carry;
    const std::int64_t total = static_cast<std::int64_t>(product) + carry[skater];
    carry[skater] = static_cast<std::int32_t>(total & 0xfff);
    return static_cast<std::int32_t>(total >> 12);
}

// F1.5B: a trick script's rate points (command 0x17, a manual's 1 a frame) are scaled by the frame (scale x a >> 8: 256 is a 30 fps frame) and then again by the point timer's step, so at
// 60 fps a point was halved twice and a = 1 became 0. With the flag the first factor is left out: the step alone carries the time.
inline std::int32_t script_rate_points(std::int32_t scale, std::int32_t a) {
    return pacing().count_30hz ? a : static_cast<std::int32_t>(static_cast<std::uint32_t>(scale) * static_cast<std::uint32_t>(a)) >> 8;
}

// F1.5C. The game's accelerations are in units of a retail frame (the move and the speed update scale them once: v += a x scale >> 8, x += a x scale^2 >> 17). A brake that multiplies its
// own acceleration by the scale as well (`brake` in the ground physics: the autokick's drag, the stops) is scaled twice, which is invisible at scale 256 and halves the brake at 60.
// With the flag the term is left as it is (the step scales it once).
inline std::int32_t acceleration_term(std::int32_t value, std::int32_t scale) {
    return pacing().count_30hz ? value : static_cast<std::int32_t>(static_cast<std::uint32_t>(value) * static_cast<std::uint32_t>(scale)) >> 8;
}

// A threshold on the frame clock written `scale x n >> 8` (retail: a window of n clock units, the clock itself advancing scale x 2 / 256 a frame). The clock already counts real time,
// so the scale in the threshold halves the window at 60 fps. With the flag the window is n clock units whatever the frame length.
inline std::int32_t clock_threshold(std::int32_t scale, std::int32_t n) {
    return pacing().count_30hz ? n : static_cast<std::int32_t>(static_cast<std::uint32_t>(scale) * static_cast<std::uint32_t>(n)) >> 8;
}

// A smoothing written "take a 2^-shift of the value away each frame" (a decay by 1 - r in a retail frame). A frame of `scale` / 256 retail frames takes q = 1 - (1 - r)^(scale / 256),
// so the decay a second keeps retail's rate. Returns the amount to take away; retail's `value >> shift` with the flag off and for a whole retail frame (scale 256 or more).
template <typename Scale>
inline std::int32_t decay_amount(std::int32_t value, int shift, Scale&& scale_of) {      // lazy: retail's path reads no scale
    const std::int32_t scale = pacing().count_30hz ? static_cast<std::int32_t>(scale_of()) : 256;
    if (scale >= 256 || scale <= 0) {
        return value >> shift;
    }
    const double share = 1.0 - std::pow(1.0 - std::ldexp(1.0, -shift), scale / 256.0);
    return static_cast<std::int32_t>(value * share);
}

// A step that retail makes every frame and that has no scale in it (an eased vector, a random kick): with the flag, the part of it a frame of `scale` / 256 retail frames owes. Whole numbers only:
// `amount x scale >> 8` for scale under 256, retail's amount otherwise and with the flag off.
template <typename Scale>
inline std::int32_t scaled_step(std::int32_t amount, Scale&& scale_of) {      // lazy: retail's path reads no scale
    const std::int32_t scale = pacing().count_30hz ? static_cast<std::int32_t>(scale_of()) : 256;
    if (scale >= 256 || scale <= 0) {
        return amount;
    }
    return static_cast<std::int32_t>((static_cast<std::int64_t>(amount) * scale) >> 8);
}

// F2B (120 fps). Retail's `value x scale >> 8` on a small value. At scale 64 the shift drops up to three quarters of a unit every frame and floors a negative value a whole unit down:
// a turn of 45 a retail frame became 4 x 11 = 44 to the right and 4 x 12 = 48 to the left, and a balance bar's small terms vanished one way and quadrupled the other. With
// `carry_fraction` (set from 120 up: 30 and 60 keep retail's expression) the low 8 bits are kept for the next call, per site and object, host-side, so the frames of a retail frame
// add up to retail's value. `product` is retail's value x scale.
// F2E: the spin of a 180 and the air lean / balance shove (150 and 20 a retail frame) are carried too: the spin is 37.5 a frame at 120 (37 lost 1.3 %), 18.75 at 240; the lean
// and the shove 2.5 at 240 (2 lost a fifth). At 120 the lean and the shove are whole (5), so carrying changes nothing for them there.
enum class CarrySite : std::uint32_t { ground_turn, air_spin, rail_swing, rail_push, manual_lean, manual_push, spin_turn, air_lean, balance_shove };

inline std::int32_t scaled_carry(CarrySite site, std::uint32_t object, std::int32_t product) {
    if (!pacing().carry_fraction) {
        return product >> 8;
    }
    static std::unordered_map<std::uint64_t, std::int32_t> carry;
    std::int32_t& kept = carry[(static_cast<std::uint64_t>(site) << 32) | object];
    const std::int64_t total = static_cast<std::int64_t>(product) + kept;
    kept = static_cast<std::int32_t>(total & 0xff);
    return static_cast<std::int32_t>(total >> 8);
}

// F1.5F: the 30 Hz gate. Effects and world objects were written for one update per retail frame, with rates and lifetimes counted in updates and no scale. Instead of editing each one, the
// update runs only on frames worth a whole 30 Hz frame (0x0056a940 > 0: every other frame at 60 fps) and, on the frames it skips, the time it missed is kept (`GateTime`) and handed to
// the next run in the frame scale and step words (0x0056865c, 0x0056a93c), so what is scaled by them moves as at 30 fps. The flag off: always runs, nothing read, nothing kept.
template <typename Frames>
inline bool runs_30hz_frame(Frames&& frames_this_frame) { return !pacing().count_30hz || frames_this_frame() != 0; }   // lazy: retail's path reads nothing new

// The trick input's pad history (SkaterKit::refresh_trick_history) records every change of the stick's direction (1..4 the four ways, 5..8 the diagonals), and a special such as
// Right, Down + button fails when a Down-Right sits between Right and Down. Retail looks at the stick once per 30 Hz frame, so a roll through the diagonal shorter than a frame is
// mostly not seen; at 60 and above it is seen every time. So, with the flag: a diagonal's press that is still the newest record when the stick moves on to another direction, under
// two clock units (1/30 s) later, is taken back. The clock moves two a frame at 30 fps, so retail's path never drops one.
inline bool drops_passing_diagonal(std::uint32_t newest_action, std::uint32_t newest_down, std::uint32_t newest_clock, std::uint32_t clock, std::uint32_t pattern) {
    return pacing().count_30hz && newest_action >= 5 && newest_action <= 8 && newest_down != 0 && pattern != 0 && pattern != newest_action && clock - newest_clock < 2;
}

struct GateTime {
    std::uint32_t scale = 0;   // the frame scales (0x0056865c) of the frames since the gated update last ran, this one included
    std::uint32_t step = 0;    // and their frame steps (0x0056a93c)
};

inline GateTime& gate_time() {
    static GateTime value;
    return value;
}

// F1.5G: an amount retail applies once a call, a call being a 30 fps frame (the music fade, 3 a call). The calls come at the scene rate (30 fps in a menu, 60 in a level), so with the flag the amount
// follows the public ticks since the previous call instead (2 ticks = retail's whole amount; a longer gap counts as 2), the part below a whole number carried, host-side. Flag off: `per_call`, and
// the tick is never read.
struct PerCall {
    std::uint32_t last = 0;    // the public tick of the previous call
    std::int64_t carry = 0;    // in units of a half call
};

inline PerCall& per_call_state() {
    static PerCall value;
    return value;
}

template <typename Tick>
inline std::int32_t per_call_amount(std::int32_t per_call, Tick&& tick_of) {   // lazy: retail's path reads nothing new
    if (!pacing().count_30hz) {
        return per_call;
    }
    PerCall& state = per_call_state();
    const std::uint32_t tick = static_cast<std::uint32_t>(tick_of());
    std::uint32_t gap = tick - state.last;
    state.last = tick;
    gap = gap > 2 ? 2 : gap;
    state.carry += static_cast<std::int64_t>(per_call) * gap;
    const std::int64_t whole = state.carry / 2;
    state.carry -= whole * 2;
    return static_cast<std::int32_t>(whole);
}

// A held direction's count in the menus a level runs (CMenu_Update 0x0044bbc0: the pause and end-of-run menus; Pad_RepeatDirection 0x004ac370: the high score letters).
// Retail adds 1 a call, moves at once on the first and then on every fourth count after sixteen; in a level these screens are called once a scene, so at 120 a hold repeated
// after 0.13 s and every 33 ms, and a slow tap moved twice. With count_30hz the count goes up once per two ticks of the public tick word (a 30 Hz frame of time) and the
// caller runs retail's test once per step: `first` (the count is 0) is one step, as retail's first call; at 30 fps every call is two ticks, one step, retail's count.
struct HoldClock {
    std::uint32_t last = 0;
    std::uint32_t carry = 0;
};
inline HoldClock& menu_hold_clock() {
    static HoldClock value;
    return value;
}
inline HoldClock& pad_repeat_clock() {
    static HoldClock value;
    return value;
}
template <typename Tick>
inline std::uint32_t hold_steps(HoldClock& clock, bool first, Tick&& tick_of) {   // lazy: retail's path reads nothing new
    if (!pacing().count_30hz) {
        return 1u;
    }
    const std::uint32_t tick = static_cast<std::uint32_t>(tick_of());
    if (first) {
        clock.last = tick;
        clock.carry = 0;
        return 1u;
    }
    const std::uint32_t gap = tick - clock.last;
    clock.last = tick;
    clock.carry += gap > 2 ? 2 : gap;
    const std::uint32_t whole = clock.carry / 2;
    clock.carry -= whole * 2;
    return whole;
}

// The HUD's text effects (ZoomTextEffect_Update 0x004ba450, FallingTextEffect_Update 0x004b9820): retail moves each one a step a call, a call being a 30 fps frame, and their
// lengths are counts of steps (the trick list grows over 10, holds for 30 and shrinks over 10; a bail's letters wait 15 to 44 and then fall). They are called once a scene, so
// at 120 the list was gone four times sooner. With count_30hz an effect moves a step per two ticks of the public tick word since its own last call (a 30 Hz frame of time;
// a longer gap, or the first call, counts as one step, as retail's one call), the odd tick carried; per effect, host-side, since several update in one frame. Flag off: 1.
struct ObjectClock {
    std::uint32_t last = 0;
    std::uint32_t carry = 0;
};

template <typename Tick>
inline std::uint32_t object_steps(std::uint32_t object, Tick&& tick_of) {   // lazy: retail's path reads nothing new
    if (!pacing().count_30hz) {
        return 1u;
    }
    static std::unordered_map<std::uint32_t, ObjectClock> clocks;
    const std::uint32_t tick = static_cast<std::uint32_t>(tick_of());
    const auto [found, fresh] = clocks.try_emplace(object);
    ObjectClock& clock = found->second;
    std::uint32_t gap = fresh ? 2u : tick - clock.last;
    clock.last = tick;
    if (gap > 2) {
        gap = 2;
    }
    clock.carry += gap;
    const std::uint32_t whole = clock.carry / 2;
    clock.carry -= whole * 2;
    return whole;
}

// Cars and platforms above 30 fps. The gate above makes them move in 30 Hz steps, which shows as choppiness. Their real state is left alone (so their speed is retail's); every frame draws the
// object where it stood one retail frame ago (kMotionDelay), a point between two of its last states (drawn_motion). The states are kept with the time they were reached in, the sum of the frame
// scales, because the gate's steps are not equally long: 30 does not divide 144 or 165 (4 or 5 frames a step), and at 60 a frame of no tick or of two shifts the gate. Blending each step over the
// length of the one before it, as this did at first, drew a frame twice or skipped one at every change.
struct MotionSnap {
    std::uint32_t pos[3] = {0, 0, 0};   // the object's position words (+8, +0xc, +0x10)
    std::uint32_t yaw = 0;              // +0x16, 12 bits
    std::uint32_t pitch = 0;            // +0x14, 12 bits
    std::uint32_t roll = 0;             // +0x18, 12 bits (platforms only: a car's is not blended)
    bool platform = false;              // a platform (vtable 0x005194f8, drawn from its own words) rather than a car (its transform rebuilt)
    bool operator==(const MotionSnap&) const = default;
};

// An object's last states, oldest first, and when (MotionState::clock) it reached each. Eight reach back past kMotionDelay + kTurnWindow at every rate.
struct MotionTrack {
    static constexpr int kKept = 8;
    MotionSnap snap[kKept];
    std::uint64_t at[kKept] = {};
    int count = 0;
    void add(const MotionSnap& now, std::uint64_t clock) {
        if (count == kKept) {
            for (int k = 1; k < kKept; ++k) {
                snap[k - 1] = snap[k];
                at[k - 1] = at[k];
            }
            --count;
        }
        snap[count] = now;
        at[count++] = clock;
    }
    [[nodiscard]] bool stands_at(const MotionSnap& now) const { return count > 0 && snap[count - 1] == now; }
};

struct MotionState {
    std::uint64_t clock = 4096;                              // the frame scales (0x0056865c) of every frame the objects had, 256 a retail frame
    std::uint64_t updated = 4096;                            // the clock at the last gated update
    std::uint64_t evened = 4096;                             // the same on an even beat (even_beat): a platform's time, for it moves as far in a short step as in a long one
    std::unordered_map<std::uint32_t, MotionTrack> tracks;   // by object address
    std::unordered_map<std::uint32_t, MotionSnap> real;      // the real state of an object whose drawn point is in its words, to put back at the start of the next frame
    std::unordered_map<std::uint32_t, MotionSnap> drawn;     // the point written for the draw: the real state goes back only while the words still hold it (nothing else moved the object)
};

// The time of a gated update on an even beat: a retail frame after the last one's, kept within this frame (`scale`) of the clock. (Above 30 fps an update comes on the first frame past a
// 30 Hz beat, at most a frame late: 53 at 144.) A beat further behind than the frame would run out before the next update came: the frame just before it, drawn a retail frame behind,
// would find nothing newer, stand still for the rest and hurry in the next one (Roswell's platforms at 144, with a limit of 64: 13 % slow, then 13 % fast, six times a second).
inline std::uint64_t even_beat(std::uint64_t last, std::uint64_t clock, std::uint64_t scale) {
    return std::clamp<std::uint64_t>(last + 256, clock - std::min<std::uint64_t>(scale, 64), clock);
}

inline MotionState& motion_state() {
    static MotionState value;
    return value;
}

// How far behind its real state an object is drawn: a retail frame, the least that always has a state on either side (the newest is a step less a frame old at most)
constexpr std::uint64_t kMotionDelay = 256;
// A car's own turn is uneven whatever the frame rate: a quarter of what is left a retail frame, then the last 11 degrees at once (WorldKit::update_traffic_object). It is drawn at the mean of
// its angles over the last four retail frames, which makes that last step a short even turn.
constexpr std::uint64_t kTurnWindow = 1024;

// a + (b - a) x num / den on position words (two's complement); a step too long to be motion (a car put back at the start of its road) is not blended: b is returned
inline std::uint32_t blend_position(std::uint32_t a, std::uint32_t b, std::uint32_t num, std::uint32_t den) {
    const std::int64_t delta = static_cast<std::int32_t>(b - a);
    if (den == 0 || delta > 0x200000 || delta < -0x200000) {
        return b;
    }
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(a) + static_cast<std::int32_t>(delta * num / den));
}

// the same on a 12-bit angle, along the short way round
inline std::uint32_t blend_angle(std::uint32_t a, std::uint32_t b, std::uint32_t num, std::uint32_t den) {
    std::int32_t delta = static_cast<std::int32_t>((b - a) & 0xfff);
    if (delta > 0x7ff) {
        delta -= 0x1000;
    }
    if (den == 0) {
        return b & 0xfff;
    }
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(a) + static_cast<std::int32_t>(static_cast<std::int64_t>(delta) * num / den)) & 0xfff;
}

// a step too long to be motion (an object put back at the start of its road): not blended on any axis, nor any angle
inline bool motion_jumps(const MotionSnap& a, const MotionSnap& b) {
    for (int axis = 0; axis < 3; ++axis) {
        const std::int64_t delta = static_cast<std::int32_t>(b.pos[axis] - a.pos[axis]);
        if (delta > 0x200000 || delta < -0x200000) {
            return true;
        }
    }
    return false;
}

// the mean of an angle over the kTurnWindow before `when` (its first known value before the track's start or a jump), 12 bits
inline std::uint32_t mean_angle(const MotionTrack& track, std::uint32_t MotionSnap::*angle, std::uint64_t when) {
    double value[MotionTrack::kKept];   // unwrapped: each within half a turn of the next
    const int last = std::clamp(track.count, 1, MotionTrack::kKept) - 1;
    int first = last;
    value[first] = track.snap[first].*angle;
    while (first > 0 && !motion_jumps(track.snap[first - 1], track.snap[first])) {
        std::int32_t delta = static_cast<std::int32_t>((track.snap[first].*angle - track.snap[first - 1].*angle) & 0xfff);
        delta = delta > 0x7ff ? delta - 0x1000 : delta;
        value[first - 1] = value[first] - delta;
        --first;
    }
    const auto from = static_cast<double>(when - kTurnWindow);
    const auto to = static_cast<double>(when);
    const auto time = [&](int k) { return static_cast<double>(track.at[k]); };
    double area = value[first] * std::max(0.0, std::min(to, time(first)) - from);
    area += value[last] * std::max(0.0, to - std::max(from, time(last)));
    for (int k = first; k < last && k + 1 < MotionTrack::kKept; ++k) {
        const double left = std::max(from, time(k));
        const double right = std::min(to, time(k + 1));
        if (right > left) {
            const double slope = (value[k + 1] - value[k]) / (time(k + 1) - time(k));
            area += (value[k] + slope * ((left + right) / 2.0 - time(k))) * (right - left);
        }
    }
    return static_cast<std::uint32_t>(std::lround(area / static_cast<double>(kTurnWindow))) & 0xfff;
}

// the state to draw at `clock`: between the two states around clock - kMotionDelay
inline MotionSnap drawn_motion(const MotionTrack& track, std::uint64_t clock) {
    const std::uint64_t when = clock - kMotionDelay;
    int k = track.count - 1;
    while (k > 0 && track.at[k - 1] >= when) {
        --k;
    }
    MotionSnap to = track.snap[k];
    if (k > 0 && when < track.at[k] && !motion_jumps(track.snap[k - 1], to)) {
        const MotionSnap& from = track.snap[k - 1];
        const auto num = static_cast<std::uint32_t>(when - track.at[k - 1]);
        const auto den = static_cast<std::uint32_t>(track.at[k] - track.at[k - 1]);
        for (int axis = 0; axis < 3; ++axis) {
            to.pos[axis] = blend_position(from.pos[axis], to.pos[axis], num, den);
        }
        to.pitch = blend_angle(from.pitch, to.pitch, num, den);
        to.yaw = blend_angle(from.yaw, to.yaw, num, den);
        to.roll = to.platform ? blend_angle(from.roll, to.roll, num, den) : to.roll;
    }
    if (!to.platform) {
        to.yaw = mean_angle(track, &MotionSnap::yaw, when);
        to.pitch = mean_angle(track, &MotionSnap::pitch, when);
    }
    return to;
}

}  // namespace opentony::runtime::framepacing
