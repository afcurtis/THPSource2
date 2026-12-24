// The pad records' counters (PadInput::advance_action_state) at every frame rate: a wall ride asks whether grind was let go under 20 frames ago (skater_air_physics.cpp), and that is
// the same time at 60 and above as in retail at 30 (plans LaunchFixes.md M4a: at 144 fps it was a fifth of it, and wall rides did not come).
#include "frame_pacing.hpp"
#include "pad_input.hpp"
#include "trick_trace.hpp"

#include <cstdio>

using namespace opentony::runtime;

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

constexpr std::uint32_t kRecord = 0x0056b038;       // player one's grind
constexpr std::uint32_t kFrameWorth = 0x0056a940;   // the 30 Hz frames this frame is worth

struct Quiet final : ServiceHost {
    std::uint32_t call(const std::string&, const std::vector<std::uint32_t>&, const std::string&) override { return 0; }
};

struct Pad {
    Quiet game;
    RetailMemory mem;
    RetailServices svc;
    pcplatform::PadInput pad{mem, svc};
    int rate;
    double ticks = 0;
    long whole = 0;
    explicit Pad(int fps) : rate(fps) {
        mem.add_region(0x00400000, 0x002c0000);
        mem.add_region(pcplatform::kScratchBase, 0x10000);
        svc.attach(&game);
        framepacing::set_pacing(framepacing::pacing_for(fps));
    }
    void frame(bool down) {
        ticks += 60.0 / rate;   // the game's clock, whole ticks, two to a 30 Hz frame
        const long now = static_cast<long>(ticks + 1e-6) / 2;
        mem.set32(kFrameWorth, static_cast<std::uint32_t>(now - whole));
        whole = now;
        pad.advance_action_state(kRecord, down ? 1 : 0);
    }
    // The milliseconds until a counter is at `count`
    double time_to(std::uint32_t counter, std::uint32_t count, bool down) {
        int frames = 0;
        while (mem.u32(kRecord + counter) < count && frames < 1000) {
            frame(down);
            ++frames;
        }
        return frames * 1000.0 / rate;
    }
};

// The log's lines for tricks that did not come (trick_trace.hpp)
void test_trace() {
    constexpr std::uint32_t kSkater = 0x10000000, kName = 0x00500000;
    RetailMemory m;
    m.add_region(kSkater, 0x4000);
    m.add_region(kName, 0x100);
    m.set8(kName, 'x');
    tricktrace::Trace t;
    std::uint32_t clock = 1000;
    const auto frames = [&](int n) {
        std::string all;
        while (n-- > 0) {
            clock += 2;
            all += tricktrace::ended(t, m, kSkater, clock);
        }
        return all;
    };
    const auto press = [&] {
        const std::uint32_t slot = m.u32(kSkater + 0x2b14);
        m.set8(kSkater + 0x2a14 + 8 * slot, 9);
        m.set8(kSkater + 0x2a15 + 8 * slot, 1);
        m.set32(kSkater + 0x2a18 + 8 * slot, clock);
        m.set32(kSkater + 0x2b14, slot + 1);
        tricktrace::pressed(t, m, kSkater, slot, 0, clock);
        return kSkater + 0x2a14 + 8 * slot;
    };
    press();   // on the ground: nothing to say
    CHECK(frames(40).empty());
    m.set32(kSkater + 0x30b8, 1);
    const std::uint32_t taken = press();
    m.set8(taken, 0);
    CHECK(frames(40).empty());
    press();
    CHECK(frames(40).find("trick input: grab pressed in the air") == 0);

    const auto script = [&](std::uint32_t on, std::uint32_t stack) {
        m.set32(kSkater + 0x2c68, on);
        m.set32(kSkater + 0x29c8, on);
        m.set32(kSkater + 0x29c4, on != 0 ? kName : tricktrace::kNoName);
        m.set32(kSkater + 0x2858, stack);
    };
    script(1, 2);   // pays in its first frame, then the combo is ended
    m.set32(kSkater + 0x2858, 0);
    CHECK(frames(1).empty());
    m.set32(kSkater + 0x2858, 1);
    CHECK(frames(3).empty());
    script(0, 0);
    CHECK(frames(3).empty());
    script(1, 0);
    CHECK(frames(10).empty());
    script(0, 0);
    CHECK(frames(3) == "trick: x over after 20 ticks without points, state 1");
    script(1, 0);   // too short to be seen
    CHECK(frames(2).empty());
    script(0, 0);
    CHECK(frames(3).empty());
    script(1, 0);
    CHECK(frames(10).empty());
    m.set32(kSkater + 0x2f64, 1);   // a bail says it itself
    CHECK(frames(3).empty());
}

}  // namespace

int main() {
    test_trace();
    for (const int rate : {30, 60, 120, 144, 165, 240}) {
        Pad pad(rate);
        const double held = pad.time_to(4, 20, true);
        CHECK(pad.mem.u8(kRecord) == 1 && pad.mem.u8(kRecord + 1) == 1 && pad.mem.u32(kRecord + 8) == 0);
        const double released = pad.time_to(8, 20, false);
        CHECK(pad.mem.u8(kRecord) == 0 && pad.mem.u32(kRecord + 4) == 0);
        std::printf("%d fps: 20 held after %.0f ms, 20 let go after %.0f ms\n", rate, held, released);
        CHECK(held > 630 && held < 701);
        CHECK(released > 630 && released < 701);
    }
    return failures == 0 ? 0 : 1;
}
