// frame_pacing.hpp: the default is retail's, 60 fps adds up to retail's per-frame counts and positions.
#include "frame_pacing.hpp"

#include <cstdint>
#include <cstdio>
#include <initializer_list>

namespace fp = opentony::runtime::framepacing;

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c);    \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

int main() {
    // a replay's recorded step: retail plays it as written; retail_fixes plays a stall (a backlog drained 15 ticks a frame) as the two-tick cadence
    CHECK(fp::replay_step_ticks(15, false) == 15u && fp::replay_step_ticks(2, false) == 2u);
    CHECK(fp::replay_step_ticks(15, true) == 2u && fp::replay_step_ticks(5, true) == 2u);
    CHECK(fp::replay_step_ticks(4, true) == 4u && fp::replay_step_ticks(2, true) == 2u && fp::replay_step_ticks(0, true) == 0u);

    // the default is retail: two ticks a scene, one count a frame, no position offset, and the lazy read never runs
    CHECK(fp::limiter_ticks() == 2);
    bool read = false;
    CHECK(fp::frame_count_step([&] { read = true; return 0u; }) == 1u && !read);
    CHECK(fp::retail_step_offset(13000, 128) == 0);
    CHECK(!fp::drops_passing_diagonal(8, 1, 100, 101, 2));   // retail: a diagonal is never taken back

    fp::Pacing sixty;
    sixty.limiter_ticks = 1;
    sixty.exact_clock = true;
    sixty.count_30hz = true;
    fp::set_pacing(sixty);
    CHECK(fp::limiter_ticks() == 1);
    // the trick history: a diagonal press seen under 1/30 s before the stick moved on is taken back; held longer, released to neutral, a release, a cardinal or the same direction: kept
    CHECK(fp::drops_passing_diagonal(8, 1, 100, 101, 2) && fp::drops_passing_diagonal(5, 1, 100, 100, 4));
    CHECK(!fp::drops_passing_diagonal(8, 1, 100, 102, 2) && !fp::drops_passing_diagonal(8, 1, 100, 101, 0) && !fp::drops_passing_diagonal(8, 0, 100, 101, 2));
    CHECK(!fp::drops_passing_diagonal(4, 1, 100, 101, 2) && !fp::drops_passing_diagonal(8, 1, 100, 101, 8) && !fp::drops_passing_diagonal(9, 1, 100, 101, 2));
    // the 30 Hz frames of a 60 fps frame alternate 0 and 1 (the game's carry): the sum over two frames is the retail 1
    CHECK(fp::frame_count_step([] { return 1u; }) == 1u && fp::frame_count_step([] { return 0u; }) == 0u);
    CHECK(fp::frame_count_step([] { return 0xfffffff4u; }) == 0u);   // a clock set back: no four billion frames
    // retail's scale (256) and anything above it: no offset; at 60 fps (128) the offset is -A / 8, and for two such frames the Euler error of one retail frame, -A / 4 in all
    CHECK(fp::retail_step_offset(13000, 256) == 0);
    CHECK(fp::retail_step_offset(13000, 128) == -13000 / 8);
    CHECK(fp::retail_step_offset(0, 128) == 0);
    // the trajectory: explicit Euler at 60 fps with the offset against retail's 30 fps, from the same launch speed, at every retail frame
    for (const std::int64_t v0 : {-114390, -60000}) {
        const std::int64_t pull = 13000;
        std::int64_t retail_y = 0, retail_v = v0;
        std::int64_t y = 0, v = v0;
        for (int frame = 1; frame <= 30; ++frame) {
            retail_y += retail_v;
            retail_v += pull;
            for (int half = 0; half < 2; ++half) {
                y += v / 2 + fp::retail_step_offset(static_cast<std::int32_t>(pull), 128);
                v += pull / 2;
            }
            const std::int64_t gap = y - retail_y;
            CHECK((gap < 0 ? -gap : gap) <= 2 * frame);   // a few units of rounding, not the 5 % of the uncorrected step
        }
    }
    // F1.5B, the point timer. At 60 fps the step is 0x800: a share of 1 credits a point every second call instead of never, and a whole 30 Hz frame (0x1000) credits exactly its share
    const std::uint32_t skater = 0x01234560;
    std::int32_t credited = 0;
    for (int call = 0; call < 60; ++call) {
        credited += fp::point_credit(skater, 0x800 * 1);
    }
    CHECK(credited == 30);                                                        // 1 point a 30 Hz frame, 60 calls = 30 frames
    CHECK(fp::point_credit(skater, 0x1000 * 7) == 7);                              // a retail frame: the whole share, the carry untouched
    credited = 0;
    for (int call = 0; call < 40; ++call) {
        credited += fp::point_credit(skater, 0x800 * 15);                          // an odd share: 15 a 30 Hz frame, not 14
    }
    CHECK(credited == 300);
    CHECK(fp::point_credit(skater + 4, 0x800 * 1) == 0 && fp::point_credit(skater + 4, 0x800 * 1) == 1);   // the carry is per skater
    CHECK(fp::point_credit(skater, -0x800 * 3) + fp::point_credit(skater, -0x800 * 3) == -3);              // negative shares floor like the shift
    CHECK(fp::script_rate_points(128, 1) == 1 && fp::script_rate_points(256, 28) == 28);   // the scale is left out: the step carries the time
    // F1.5C. An acceleration term is not scaled twice (the step scales it), a clock window keeps its length, a decay keeps its rate a second, a per-frame step is owed in proportion.
    CHECK(fp::acceleration_term(547, 128) == 547 && fp::acceleration_term(547, 256) == 547);
    CHECK(fp::clock_threshold(128, 20) == 20 && fp::clock_threshold(256, 20) == 20);
    CHECK(fp::decay_amount(184320, 2, [] { return 256; }) == 184320 >> 2);                                 // a whole retail frame: retail's shift
    {
        // a quarter taken off each retail frame: two frames of 128 leave the same as one of 256 (within the truncation)
        std::int32_t two = 184320, one = 184320;
        for (int half = 0; half < 2; ++half) {
            two -= fp::decay_amount(two, 2, [] { return 128; });
        }
        one -= fp::decay_amount(one, 2, [] { return 256; });
        CHECK(two >= one - 2 && two <= one + 2);
        std::int32_t half_rate = 184320, whole = 184320;
        for (int frame = 0; frame < 20; ++frame) {
            half_rate -= fp::decay_amount(half_rate, 1, [] { return 128; });
        }
        for (int frame = 0; frame < 10; ++frame) {
            whole -= fp::decay_amount(whole, 1, [] { return 256; });
        }
        CHECK(half_rate >= whole - 8 && half_rate <= whole + 8);
    }
    CHECK(fp::scaled_step(500, [] { return 256; }) == 500 && fp::scaled_step(500, [] { return 128; }) == 250 && fp::scaled_step(500, [] { return 384; }) == 500);
    fp::set_pacing(fp::Pacing{});
    // the flag off is retail's expressions, bit for bit
    CHECK(fp::acceleration_term(547, 128) == 273 && fp::acceleration_term(547, 256) == 547);
    CHECK(fp::clock_threshold(128, 20) == 10 && fp::clock_threshold(256, 20) == 20 && fp::clock_threshold(341, 6) == 7);
    CHECK(fp::decay_amount(184320, 2, [] { return 128; }) == 184320 >> 2 && fp::decay_amount(-5, 2, [] { return 128; }) == (-5 >> 2));
    CHECK(fp::scaled_step(500, [] { return 128; }) == 500);
    CHECK(fp::point_credit(skater, 0x800 * 1) == 0 && fp::point_credit(skater, 0x1000 * 7) == 7 && fp::point_credit(skater, -0x800 * 3) == -2);
    CHECK(fp::script_rate_points(128, 1) == 0 && fp::script_rate_points(256, 28) == 28 && fp::script_rate_points(384, 3) == 4);
    // F1.5F: the 30 Hz gate. Off: always runs and the frame word is never read. On: runs when the frame is worth a 30 Hz frame; the time of the skipped frames is kept for the run
    {
        bool read = false;
        CHECK(fp::runs_30hz_frame([&] { read = true; return 0; }) && !read);
        fp::Pacing gated;
        gated.count_30hz = true;
        fp::set_pacing(gated);
        CHECK(!fp::runs_30hz_frame([] { return 0; }) && fp::runs_30hz_frame([] { return 1; }) && fp::runs_30hz_frame([] { return 2; }));
        fp::set_pacing(fp::Pacing{});
        fp::gate_time() = {};
        fp::gate_time().scale += 128;
        fp::gate_time().scale += 128;
        CHECK(fp::gate_time().scale == 256);
        fp::gate_time() = {};
        CHECK(fp::gate_time().scale == 0 && fp::gate_time().step == 0);
    }
    // cars: the blend between the state before the update and after it, by the share of the step passed; a jump is not blended; angles take the short way round
    CHECK(fp::blend_position(1000, 3000, 128, 256) == 2000 && fp::blend_position(1000, 3000, 0, 256) == 1000 && fp::blend_position(1000, 3000, 256, 256) == 3000);
    CHECK(fp::blend_position(static_cast<std::uint32_t>(-2000), 2000, 128, 256) == 0);
    CHECK(fp::blend_position(0, 0x300000, 128, 256) == 0x300000);
    CHECK(fp::blend_angle(0x10, 0x30, 1, 2) == 0x20 && fp::blend_angle(0xff0, 0x010, 1, 2) == 0 && fp::blend_angle(0x010, 0xff0, 1, 2) == 0);
    // the Bullring helicopter's rotor (a platform): yaw 0x3c7 to 0x077 in one 30 Hz step (-0x350), a quarter of it at 120, across 0 the short way
    CHECK(fp::blend_angle(0x3c7, 0x077, 64, 256) == 0x2f3 && fp::blend_angle(0x077, 0xd27, 64, 256) == 0xfa3);
    // cars: at 144 fps the 30 Hz steps are 4 or 5 frames long; a car of 1000 a frame scale unit is drawn as far on every frame, its turn of 100 made at once is an even one over the window
    {
        fp::MotionTrack track{};
        std::uint64_t clock = 4096;
        double carry = 0.0;
        double ticks = 0.0;
        track.add(fp::MotionSnap{}, clock);
        std::int64_t last = 0;
        std::uint32_t last_yaw = 0;
        bool even = true;
        for (int frame = 0; frame < 144; ++frame) {
            const long scale = fp::carried_round(256.0 * 30.0 / 144.0, carry);
            clock += static_cast<std::uint64_t>(scale);
            const double before = ticks;
            ticks += 60.0 / 144.0;
            if (static_cast<int>(ticks / 2.0) != static_cast<int>(before / 2.0)) {
                fp::MotionSnap now;
                now.pos[0] = static_cast<std::uint32_t>((clock - 4096) * 1000);
                now.yaw = ticks > 30.0 ? 50 : 4046;   // (across 0)
                track.add(now, clock);
            }
            const fp::MotionSnap drawn = fp::drawn_motion(track, clock);
            if (frame > 30) {
                even = even && std::abs(static_cast<std::int64_t>(drawn.pos[0]) - last - scale * 1000) <= 2;
                const std::uint32_t turned = (drawn.yaw - last_yaw) & 0xfff;
                even = even && turned <= 7;
            }
            last = drawn.pos[0];
            last_yaw = drawn.yaw;
        }
        CHECK(even && last_yaw == 50);
        // a platform's steps are as long whatever the frames: updates 4 or 5 frames apart (213, 267) are taken 256 apart once the beat has settled
        std::uint64_t beat = 4096;
        std::uint64_t now = 4096;
        for (int step = 0; step < 40; ++step) {
            now = 4096 + (static_cast<std::uint64_t>(step) * 256 + 53) / 54 * 54;   // the first frame past each 30 Hz beat
            const std::uint64_t next = fp::even_beat(beat, now, 54);
            CHECK(next <= now && next + 54 >= now && (step < 30 || next == beat + 256));
            beat = next;
        }
        // the same platform drawn at 144 fps after a slow start (a beat 64 behind, as Roswell's begins): the same way every frame, never a stop short of the next update
        fp::MotionTrack level;
        std::uint64_t time = 4096;
        beat = 4096 - 256 - 64;
        std::uint32_t place = 0;
        std::int64_t before = 0;
        double due = 0.0;
        bool steady = true;
        for (int frame = 0; frame < 300; ++frame) {
            const std::uint64_t scale = frame % 3 == 2 ? 54 : 53;
            time += scale;
            due += 60.0 / 144.0;
            if (due >= 2.0) {   // (whole ticks: the update comes on the first frame past them)
                due -= 2.0;
                beat = fp::even_beat(beat, time, scale);
                fp::MotionSnap now_at;
                now_at.pos[0] = place += 256 * 100;
                now_at.platform = true;
                level.add(now_at, beat);
            }
            if (level.count > 0) {
                const auto at = static_cast<std::int64_t>(fp::drawn_motion(level, time).pos[0]);
                steady = steady && (frame < 60 || std::abs(at - before - static_cast<std::int64_t>(scale) * 100) <= 200);
                before = at;
            }
        }
        CHECK(steady);
        // put back at the start of its road: there at once, neither slid along any axis nor turned on the way; and the clock standing still draws the same point
        fp::MotionSnap start;
        start.pos[0] = track.snap[track.count - 1].pos[0] - 0x1000;
        start.pos[2] = 0x7000000;
        start.yaw = 0x800;
        track.add(start, clock + 256);
        CHECK(fp::drawn_motion(track, clock + 300) == start && fp::drawn_motion(track, clock + 300) == fp::drawn_motion(track, clock + 300));
        CHECK(track.count == fp::MotionTrack::kKept && track.stands_at(start));
    }
    // F1.5G: the music fade: off, 3 a call and the tick never read; on, 3 per two ticks with the half carried, a long gap counted as two ticks
    {
        bool read = false;
        CHECK(fp::per_call_amount(3, [&] { read = true; return 0u; }) == 3 && !read);
        fp::Pacing on;
        on.count_30hz = true;
        fp::set_pacing(on);
        std::int32_t total = 0;
        fp::per_call_amount(3, [] { return 99u; }); fp::per_call_amount(3, [] { return 99u; });   // prime the last tick (the first call has a long gap), and clear the carry
        for (std::uint32_t tick = 100; tick < 100 + 60; ++tick) total += fp::per_call_amount(3, [&] { return tick; });   // 60 one-tick calls = 30 retail frames
        if (total != 90) std::printf("total %d\n", total);
        CHECK(total == 90);
        CHECK(fp::per_call_amount(3, [] { return 200u; }) == 3 && fp::per_call_amount(3, [] { return 202u; }) == 3);
        // F2C: at 120 fps two calls share a tick (gaps 0, 1, 0, 1): 120 calls are 60 ticks = 30 retail frames, the same 90, and no call returns more than 3
        fp::per_call_amount(3, [] { return 299u; }); fp::per_call_amount(3, [] { return 299u; });
        std::int32_t total120 = 0, largest = 0;
        for (std::uint32_t call = 0; call < 120; ++call) {
            const std::int32_t amount = fp::per_call_amount(3, [&] { return 300u + call / 2; });
            total120 += amount;
            largest = amount > largest ? amount : largest;
        }
        CHECK(total120 == 90 && largest <= 3);
        fp::set_pacing(fp::Pacing{});
    }
    // F2A: the sub-tick clock. Off by default; at 120 fps (half a tick a scene) the limiter waits on the exact time, and the scale and step are 64 and 0x400 on every frame
    {
        CHECK(!fp::pacing().sub_tick && fp::pacing().period_ticks == 2.0);
        fp::Pacing fast;
        fast.limiter_ticks = 1;
        fast.count_30hz = true;
        fast.sub_tick = true;
        fast.period_ticks = 0.5;
        fp::set_pacing(fast);
        fp::sub_tick_state() = {};
        // the limiter: the first scene waits a period from where it starts; then one scene per half tick, whatever the whole tick does
        CHECK(fp::scene_waits(10.0) && fp::scene_waits(10.25) && !fp::scene_waits(10.5));
        fp::scene_begins(10.5);
        CHECK(fp::scene_waits(10.5) && !fp::scene_waits(11.0));
        fp::scene_begins(11.0);
        // lockstep: the delivery that reaches the period counts, the first one past it is held, the next ones count again, and a new scene starts the rule again
        CHECK(!fp::lockstep_holds(11.0) && fp::lockstep_holds(11.5) && !fp::lockstep_holds(11.5) && !fp::lockstep_holds(12.0));
        fp::scene_begins(12.0);
        CHECK(!fp::lockstep_holds(12.25) && fp::lockstep_holds(12.5));
        // realtime: the deadline is exactly the last scene + the period; none before a scene is known or when the time went back
        fp::scene_begins(12.5);
        CHECK(fp::scene_due(12.6) == 13.0 && fp::scene_due(13.4) == 13.0 && fp::scene_due(12.0) == 0.0);
        // at 60 on whole ticks: the last scene tick + the limiter, only when ahead by at most one limiter (a stale tick ahead of a zeroed clock gives none)
        CHECK(fp::whole_tick_due(40.3, 40, 1) == 41.0 && fp::whole_tick_due(41.0, 40, 1) == 0.0 && fp::whole_tick_due(41.7, 40, 1) == 0.0 && fp::whole_tick_due(0.2, 40, 1) == 0.0);
        // deliveries are counted from the last scene mark; a level frame's one or two stay under the idle count, a loop that draws nothing reaches it; a new mark starts again
        CHECK(fp::count_delivery(12.5) == 1 && fp::count_delivery(12.5) < fp::kIdleDelivery && fp::count_delivery(12.5) >= fp::kIdleDelivery);
        CHECK(fp::count_delivery(13.0) == 1 && fp::count_delivery(41.0) == 1);
        fp::scene_begins(11.0);
        CHECK(fp::scene_waits(0.0) && fp::scene_waits(0.25) && !fp::scene_waits(0.5));   // the accumulator was zeroed (a new level): start again from it
        // the time step: after fps_init, every frame of half a tick gives scale 64 and step 0x400
        fp::sub_tick_restart(100.0);
        for (int frame = 1; frame <= 8; ++frame) {
            const double length = fp::frame_length(100.0 + 0.5 * frame - 0.5, false);
            CHECK(length == 0.5 && fp::sub_tick_step(length) == 0x400 && fp::sub_tick_scale() == 64);
        }
        // a paused frame has no length and is not stored (the scale holds); a long frame counts, a sum above 15 ticks is 15 (retail: scale 640)
        CHECK(fp::frame_length(103.5, true) == 0.0 && fp::sub_tick_step(0.0) == 0 && fp::sub_tick_scale() == 64);
        CHECK(fp::frame_length(105.5, false) == 2.0 && fp::sub_tick_scale() == 128);   // (0.5 + 0.5 + 2) x 256 / 6
        CHECK(fp::frame_length(205.5, false) == 100.0 && fp::sub_tick_scale() == 640);
        // the game time went back (a new level without fps_init): one period, not a negative length
        CHECK(fp::frame_length(3.0, false) == 0.5);
        // three frames with no time: the scale is at least 1
        fp::frame_length(3.0, false);
        fp::frame_length(3.0, false);
        fp::frame_length(3.0, false);
        CHECK(fp::sub_tick_scale() == 1);
        // 60 fps on the sub-tick clock (OT_SUB_TICK=1) is what whole ticks give: 128 and 0x800
        fast.period_ticks = 1.0;
        fp::set_pacing(fast);
        fp::sub_tick_restart(0.0);
        for (int frame = 0; frame < 5; ++frame) {
            const double length = fp::frame_length(1.0 * frame, false);
            CHECK(fp::sub_tick_step(length) == 0x800 && fp::sub_tick_scale() == 128);
        }
        fp::set_pacing(fp::Pacing{});
        fp::sub_tick_state() = {};
    }
    // F2B: scaled_carry. Off (the default, 30, 60): retail's `product >> 8`, which floors, and nothing is kept. On (120): four frames of scale 64 add up to one retail frame's value, whatever its sign
    {
        using Site = fp::CarrySite;
        CHECK(fp::scaled_carry(Site::ground_turn, 1, 45 * 64) == (45 * 64) >> 8 && fp::scaled_carry(Site::ground_turn, 1, -45 * 64) == (-45 * 64) >> 8);
        fp::Pacing carry;
        carry.count_30hz = true;
        carry.carry_fraction = true;
        fp::set_pacing(carry);
        for (const std::int32_t value : {45, -45, 7, -7, 1, -1, 0x2d000}) {
            for (const Site site : {Site::ground_turn, Site::rail_push}) {
                std::int32_t sum = 0;
                for (int frame = 0; frame < 400; ++frame) {      // 100 retail frames
                    sum += fp::scaled_carry(site, 0x1000 + static_cast<std::uint32_t>(value & 0xff), value * 64);
                }
                CHECK(sum == value * 100 || sum == value * 100 - 1 || sum == value * 100 + 0);   // the last carry (under one unit) is still held back
                CHECK(sum >= value * 100 - 1 && sum <= value * 100);
            }
        }
        // a site and an object keep their own fraction
        fp::scaled_carry(Site::air_spin, 5, 100);                        // keeps 100
        CHECK(fp::scaled_carry(Site::air_spin, 6, 100) == 0 && fp::scaled_carry(Site::air_spin, 5, 156) == 1 && fp::scaled_carry(Site::air_spin, 6, 156) == 1 && fp::scaled_carry(Site::rail_swing, 5, 100) == 0);
        // the grind's 30 units: a frame of scale 64 owes 7 (whole numbers)
        CHECK(fp::scaled_step(0x1e, [] { return 64; }) == 7 && fp::scaled_step(0x1e, [] { return 256; }) == 0x1e);
        fp::set_pacing(fp::Pacing{});
    }
    // a menu's held direction (CMenu_Update, Pad_RepeatDirection): off, one count a call and the tick never read; on, the first call counts one and then one per two ticks,
    // so at 120 (half a tick a call) a hold of 64 calls makes 16 counts, the 16 calls of 30 fps in the same time; at 30 (two ticks a call) every call counts one
    {
        fp::HoldClock clock;
        bool read = false;
        CHECK(fp::hold_steps(clock, true, [&] { read = true; return 0u; }) == 1u && fp::hold_steps(clock, false, [&] { read = true; return 0u; }) == 1u && !read);
        fp::Pacing fast;
        fast.count_30hz = true;
        fast.period_ticks = 0.5;
        fp::set_pacing(fast);
        std::uint32_t counts = fp::hold_steps(clock, true, [] { return 1000u; });
        for (std::uint32_t call = 1; call < 64; ++call) {
            counts += fp::hold_steps(clock, false, [&] { return 1000u + call / 2; });
        }
        CHECK(counts == 16);
        std::uint32_t thirty = fp::hold_steps(clock, true, [] { return 2000u; });
        for (std::uint32_t call = 1; call < 16; ++call) {
            thirty += fp::hold_steps(clock, false, [&] { return 2000u + 2 * call; });
        }
        CHECK(thirty == 16 && fp::hold_steps(clock, false, [] { return 2100u; }) == 1u);   // a long gap counts as one frame
        fp::set_pacing(fp::Pacing{});
    }
    {
        // F2E: at every frame rate above 60 the frame scale (256 a 30 Hz frame) and the frame step (2048 a tick) of ten seconds of frames (after the start) add up to ten
        // seconds of game time (600 ticks: 76800 and 1228800) to within one unit; 120 and 240, whose values are whole, give the same value every frame (nothing carried)
        for (const int rate : {120, 144, 165, 240}) {
            const fp::Pacing pacing = fp::pacing_for(rate);
            CHECK(pacing.sub_tick && pacing.count_30hz && pacing.carry_fraction && pacing.limiter_ticks == 1);
            fp::set_pacing(pacing);
            fp::sub_tick_state() = fp::SubTick{};
            double game = 0.0;
            fp::sub_tick_restart(game);
            std::int64_t scales = 0;
            std::int64_t steps = 0;
            std::uint32_t lowest = 0xffffffffu;
            std::uint32_t highest = 0;
            for (int frame = 0; frame < 3; ++frame) {   // the start (sub_tick_restart: the last frame a period before the restart, as retail's two ticks), not measured
                game += pacing.period_ticks;
                const double length = fp::frame_length(game, false);
                (void)fp::sub_tick_scale();
                (void)fp::sub_tick_step(length);
            }
            for (int frame = 0; frame < rate * 10; ++frame) {
                game += pacing.period_ticks;
                const double length = fp::frame_length(game, false);
                const std::uint32_t scale = fp::sub_tick_scale();
                scales += scale;
                steps += fp::sub_tick_step(length);
                lowest = scale < lowest ? scale : lowest;
                highest = scale > highest ? scale : highest;
            }
            const std::int64_t scale_error = scales - 76800;
            const std::int64_t step_error = steps - 1228800;
            CHECK(scale_error >= -1 && scale_error <= 1);
            CHECK(step_error >= -1 && step_error <= 1);
            if (rate == 120 || rate == 240) {
                CHECK(lowest == highest && lowest == static_cast<std::uint32_t>(7680 / rate));
            } else {
                CHECK(highest - lowest == 1);   // two neighbouring whole numbers, alternating to the exact average
            }
            std::printf("frame_pacing: %d fps: scale %u..%u, ten seconds = %lld scale (%+lld) and %lld step (%+lld)\n", rate, lowest, highest, static_cast<long long>(scales),
                        static_cast<long long>(scale_error), static_cast<long long>(steps), static_cast<long long>(step_error));
        }
        // F2E: the spin (150 a 30 Hz frame) and the air lean and balance shove (20) add up per second to what 30 fps gives (4500 and 600) at 120 fps and above, with the
        // frame scale each rate really has (120 lost 1.3 % of the spin to the shift before: 37 a frame, not 37.5)
        for (const int rate : {120, 144, 165, 240}) {
            fp::set_pacing(fp::pacing_for(rate));
            fp::sub_tick_state() = fp::SubTick{};
            double game = 0.0;
            fp::sub_tick_restart(game);
            for (int frame = 0; frame < 3; ++frame) {
                game += fp::pacing().period_ticks;
                (void)fp::frame_length(game, false);
                (void)fp::sub_tick_scale();
            }
            std::int64_t spin = 0;
            std::int64_t lean = 0;
            for (int frame = 0; frame < rate * 10; ++frame) {
                game += fp::pacing().period_ticks;
                (void)fp::frame_length(game, false);
                const std::int32_t scale = static_cast<std::int32_t>(fp::sub_tick_scale());
                spin += fp::scaled_carry(fp::CarrySite::spin_turn, 0x1234, 150 * scale);
                lean += fp::scaled_carry(fp::CarrySite::air_lean, 0x1234, 20 * scale);
            }
            CHECK(spin >= 44999 && spin <= 45000 && lean >= 5999 && lean <= 6000);
            std::printf("frame_pacing: %d fps: ten seconds of spin %lld (30 fps: 45000), of lean %lld (6000)\n", rate, static_cast<long long>(spin), static_cast<long long>(lean));
        }
        // the pacing of each rate: 30 is retail's; 60 the whole-tick clock; unknown rates are 30
        CHECK(fp::pacing_for(30).limiter_ticks == 2 && !fp::pacing_for(30).count_30hz);
        CHECK(fp::pacing_for(30).exact_clock && !fp::pacing_for(30).sub_tick && !fp::pacing_for(30).carry_fraction && fp::pacing_for(30).period_ticks == 2.0);
        CHECK(fp::whole_tick_due(40.3, 40, 2) == 42.0 && fp::whole_tick_due(42.0, 40, 2) == 0.0);   // its deadline: two ticks after the last scene
        CHECK(fp::pacing_for(60).period_ticks == 1.0 && !fp::pacing_for(60).sub_tick && !fp::pacing_for(60).carry_fraction);
        CHECK(fp::pacing_for(100).limiter_ticks == 2 && !fp::supported_frame_rate(100));
        // a count that runs down to 0 stops on it when the frame is worth two (24 to 28 fps with 60 set); past it, and at 30, it is retail's subtraction
        fp::set_pacing(fp::pacing_for(60));
        const auto worth = [](std::int32_t frames) { return [frames] { return frames; }; };
        CHECK(fp::count_down(1, worth(2)) == 0 && fp::count_down(2, worth(2)) == 0 && fp::count_down(3, worth(2)) == 1);
        CHECK(fp::count_down(1, worth(1)) == 0 && fp::count_down(5, worth(0)) == 5 && fp::count_down(0, worth(0)) == 0);
        CHECK(fp::count_down(0, worth(2)) == 0xfffffffeu);
        fp::set_pacing(fp::pacing_for(30));
        CHECK(fp::count_down(1, worth(2)) == 0 && fp::count_down(0, worth(2)) == 0xffffffffu && fp::count_down(9, worth(2)) == 8);
        // a value within a millionth of a whole number carries nothing
        double carry = 0.0;
        CHECK(fp::carried_round(64.0000000001, carry) == 64 && carry == 0.0);
        fp::set_pacing(fp::Pacing{});
    }
    if (g_failures == 0) {
        std::printf("frame_pacing: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
