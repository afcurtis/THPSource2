// The moves of other games (moves.hpp, moves_presets.hpp, skater_moves.cpp; plans PSXAssets.md A7) on hand-built memory: the presets, the revert's window, its trigger
// and its end, the level out, and that nothing of it runs with THPS2's moves.
#include "moves.hpp"
#include "skater_kit.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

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

constexpr std::uint32_t kSkater = 0x10000000, kPad = 0x10010000, kClock = 0x005685f4, kScale = 0x0056865c;

// The game's side with one call that does something
struct Game final : ServiceHost {
    std::string acts;
    std::function<void()> act;
    std::vector<std::string> made;
    std::uint32_t call(const std::string& name, const std::vector<std::uint32_t>&, const std::string&) override {
        made.push_back(name);
        if (name == acts) {
            act();
        }
        return 0;
    }
};

struct World {
    Game game;
    RetailMemory mem;
    RetailServices svc;
    skaterkit::SkaterKit kit{mem, svc};
    World() {
        mem.add_region(0x00400000, 0x002c0000);
        mem.add_region(pcplatform::kScratchBase, 0x10000);
        mem.add_region(kSkater, 0x20000);
        mem.set32(kSkater + 0x2ccc, kPad);
        mem.set32(kClock, 1000);
        mem.set32(kScale, 0x100);
        moves::of(kSkater) = {.skater = kSkater, .clock = 1000};
    }
    void tick(std::uint32_t n = 2) { mem.set32(kClock, mem.u32(kClock) + n); }
    void press_right() {   // a record of the pad history, this frame's
        mem.set8(kSkater + 0x2a14, 0x10);
        mem.set8(kSkater + 0x2a15, 1);
        mem.set32(kSkater + 0x2a18, mem.u32(kClock));
    }
    void land_from_vert() {
        mem.set32(kSkater + 0x30b8, 0);
        mem.set32(kSkater + 0x30c4, 1);
    }
    int calls(std::uint32_t address) const {
        const std::string name = pcplatform::engine_name(address);
        return static_cast<int>(std::count_if(svc.calls().begin(), svc.calls().end(), [&](const auto& c) { return c.name == name; }) + std::count(game.made.begin(), game.made.end(), name));
    }
};

std::uint32_t text_at(const char*) { return 0x00500000; }

std::int32_t sword(const World& w, std::uint32_t offset) { return static_cast<std::int32_t>(w.mem.u32(kSkater + offset)); }

void rules(std::uint32_t bits, int game) {
    host_options().move_bits = bits;
    host_options().moves_game = game;
    host_options().moves_text = text_at;
}

constexpr std::uint32_t kLand = 0x0048f8f0, kGap = 0x0048f690, kAnimation = 0x004903f0, kRange = 0x00490450, kQueryZone = 0x00466090, kLeaveTo = 0x004900b0;

void test_presets() {
    using namespace moves;
    CHECK(preset(1) == 0 && preset(2) == kManual && preset(3) == (kManual | kRevert) && preset(4) == (kManual | kRevert | kLevelOut | kSpine | kPivot));
    CHECK(HostOptions{}.move_bits == preset(2));
    CHECK(resolve(Choice::thps2, 0, 4) == Rules{} && resolve(Choice::match, 0, 2) == Rules{});
    CHECK(resolve(Choice::match, 0, 3).tag == "thps3" && resolve(Choice::match, 0, 3).bits == preset(3));
    CHECK(resolve(Choice::thps1, 0, 4).tag == "thps1" && resolve(Choice::thps1, 0, 4).bits == 0);
    CHECK(resolve(Choice::custom, kThps2, 4) == Rules{});   // a mix that is THPS2's is not another
    CHECK(resolve(Choice::custom, kRevert, 1).tag == "custom" && resolve(Choice::custom, kRevert, 1).game == 4);
    CHECK(resolve(Choice::custom, kRevert, 1, 4).tag == "thps4" && resolve(Choice::thps2, 0, 1, 4).bits == preset(4));   // forced
    CHECK(parse_switches("manual,junk,level_out") == (kManual | kLevelOut) && format_switches(kManual | kLevelOut) == "manual,level_out");
    CHECK(parse_choice("match") == Choice::match && parse_choice("junk") == Choice::thps2 && tag_name("") == "THPS2 moves" && tag_name("thps3") == "THPS3 moves");
}

void test_off() {
    rules(moves::kThps2, 2);
    World w;
    w.land_from_vert();
    CHECK(!w.kit.moves_hold_landing(kSkater) && !moves::combo_open(kSkater) && !moves::air_triggers() && !moves::leveling(kSkater));
}

void test_revert() {
    rules(moves::preset(4), 4);
    {   // not off vert: the landing ends the combo as ever
        World w;
        CHECK(!w.kit.moves_hold_landing(kSkater));
    }
    {   // off vert with no trigger: held for 30 ticks, then landed once
        World w;
        w.land_from_vert();
        CHECK(w.kit.moves_hold_landing(kSkater) && moves::combo_open(kSkater));
        w.tick(28);
        w.kit.moves_frame(kSkater);
        CHECK(moves::combo_open(kSkater) && w.calls(kLand) == 0);
        w.tick();
        w.kit.moves_frame(kSkater);
        CHECK(!moves::combo_open(kSkater) && w.calls(kLand) == 1);
    }
    {   // THPS3's window is 10
        rules(moves::preset(3), 3);
        World w;
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.tick(10);
        w.kit.moves_frame(kSkater);
        CHECK(!moves::combo_open(kSkater));
        rules(moves::preset(4), 4);
    }
    {   // the trigger 8 ticks before the landing: 100 points, the half turn, the combo held until it ends; then landed
        World w;
        w.mem.set32(kSkater + 0x30b8, 2);
        w.press_right();
        w.kit.moves_input(kSkater);
        CHECK(!moves::reverting(kSkater));   // (in the air only the level out may answer it)
        moves::of(kSkater).leveling = moves::of(kSkater).leveled = false;
        w.tick(8);
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.kit.moves_input(kSkater);
        CHECK(moves::reverting(kSkater) && w.calls(kGap) == 1 && w.calls(kAnimation) == 1 && w.calls(kLand) == 0);
        const auto gap = std::find_if(w.svc.calls().begin(), w.svc.calls().end(), [](const auto& c) { return c.name == pcplatform::engine_name(kGap); });
        CHECK(gap != w.svc.calls().end() && gap->args.size() == 5 && gap->args[1] == 0x00500000 && gap->args[2] == 100 && gap->args[3] == 1);
        w.mem.set16(kSkater + 0xf6, 0x82);
        w.tick(40);
        w.kit.moves_frame(kSkater);
        CHECK(moves::reverting(kSkater) && w.calls(kLand) == 0);   // past the window: the turn holds it
        w.mem.set16(kSkater + 0xf6, 0);
        w.tick();
        w.kit.moves_frame(kSkater);
        CHECK(!moves::combo_open(kSkater) && w.calls(kLand) == 1);
    }
    {   // the trigger too long before the landing, and too long after it: none
        World w;
        w.press_right();
        w.kit.moves_input(kSkater);
        w.tick(16);
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.kit.moves_input(kSkater);
        CHECK(!moves::reverting(kSkater));
        w.tick(16);
        w.press_right();
        w.kit.moves_input(kSkater);
        CHECK(!moves::reverting(kSkater) && moves::combo_open(kSkater));
    }
    {   // a manual queued in the turn takes the combo on: never landed
        World w;
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.press_right();
        w.kit.moves_input(kSkater);
        w.mem.set32(kSkater + 0x29e0, 0x1234);
        w.tick();
        w.kit.moves_frame(kSkater);   // the animation is not 0x82: over
        CHECK(moves::combo_open(kSkater) && moves::of(kSkater).carry);
        w.kit.moves_manual(kSkater);
        w.mem.set32(kSkater + 0x2dd4, 1);
        w.tick();
        w.kit.moves_frame(kSkater);
        CHECK(!moves::combo_open(kSkater) && w.calls(kLand) == 0);
    }
    {   // a manual in the window without a revert is a new combo
        World w;
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.kit.moves_manual(kSkater);
        CHECK(!moves::combo_open(kSkater) && w.calls(kLand) == 1);
    }
    {   // the clock went back: another run
        World w;
        w.land_from_vert();
        (void)w.kit.moves_hold_landing(kSkater);
        w.mem.set32(kClock, 10);
        w.kit.moves_frame(kSkater);
        CHECK(!moves::combo_open(kSkater) && w.calls(kLand) == 0);
    }
}

void test_level_out() {
    rules(moves::preset(4), 4);
    // the board's up to the side (off a wall), rising
    const auto tilted = [](World& w, std::uint32_t scale) {
        w.mem.set32(kScale, scale);
        w.mem.set32(kSkater + 0x30b8, 2);
        w.mem.set32(kSkater + 0x30c4, 1);
        w.mem.set32(kSkater + 0x50, static_cast<std::uint32_t>(-0x10000));
        w.mem.set32(kSkater + 0x30f4 + 4, static_cast<std::uint32_t>(-0x1000));   // forward: up the wall
        w.mem.set32(kSkater + 0x310c, 0x1000);
        w.mem.set8(kPad + 0x50, 1);
    };
    for (const std::uint32_t scale : {0x100u, 0x40u}) {   // 30 and 120 frames a second
        World w;
        tilted(w, scale);
        w.kit.moves_input(kSkater);
        CHECK(moves::leveling(kSkater) && w.mem.u32(kSkater + 0x30c4) == 0);
        CHECK(static_cast<std::int32_t>(w.mem.u32(kSkater + 0x4c)) == -0x4000 && static_cast<std::int32_t>(w.mem.u32(kSkater + 0x50)) == -0x10000 - 0xc000);
        w.mem.set32(kSkater + 0x30b8, 1);
        int frames = 0;
        while (moves::leveling(kSkater) && frames < 100) {
            w.kit.moves_input(kSkater);
            ++frames;
        }
        CHECK(frames >= 8 * 0x100 / static_cast<int>(scale) && frames <= 8 * 0x100 / static_cast<int>(scale) + 1);
        const auto up_y = static_cast<std::int32_t>(w.mem.u32(kSkater + 0x3110));
        CHECK(up_y <= -0xff0 && up_y >= -0x1010);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater));   // once an air, held or not
        w.mem.set32(kSkater + 0x30b8, 0);
        w.kit.moves_input(kSkater);
        w.mem.set32(kSkater + 0x30b8, 1);
        w.kit.moves_input(kSkater);
        CHECK(moves::leveling(kSkater));
    }
    {   // coming down the wall, or on the ground: not
        World w;
        tilted(w, 0x100);
        w.mem.set32(kSkater + 0x50, 0x1000);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater));
        w.mem.set32(kSkater + 0x30b8, 0);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater));
    }
    {   // THPS3 has none
        rules(moves::preset(3), 3);
        World w;
        tilted(w, 0x100);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater) && w.mem.u32(kSkater + 0x30c4) == 1);
    }
}

// The far wall 40 units behind the skater's own, both upright and face to face away
void test_spine() {
    constexpr std::uint32_t kQuery = pcplatform::kScratchBase + 0xf50, kFace = 0x10018000, kBody = 0x10019000;
    const auto over_spine = [&](World& w, std::uint32_t scale, bool seen, std::int32_t normal_x, std::int32_t floor_y = -0x400) {
        w.mem.set32(kScale, scale);
        w.mem.set32(kSkater + 0x30b8, 2);
        w.mem.set32(kSkater + 0x30c4, 1);
        w.mem.set32(kSkater + 0x08, 70u << 12);
        w.mem.set32(kSkater + 0x50, static_cast<std::uint32_t>(-0x10000));
        w.mem.set32(kSkater + 0x30f8, static_cast<std::uint32_t>(-0x1000));
        w.mem.set32(kSkater + 0x310c, 0x1000);
        w.mem.set8(kPad + 0x70, 1);
        w.mem.set32(kFace, seen ? 0x80 : 0);
        w.mem.set32(kFace + 0xc, 0x01500000);
        w.game.acts = pcplatform::engine_name(kQueryZone);
        w.game.act = [&w, normal_x, floor_y] {
            const bool back = static_cast<std::int32_t>(w.mem.u32(kQuery)) < 0;   // the line from behind; the way over is free
            w.mem.set32(kQuery + 0x68, back ? kBody : 0);
            w.mem.set32(kQuery + 0x6c, 0);
            const bool down = w.mem.u32(kQuery) == w.mem.u32(kQuery + 0xc);   // what is under the far side
            w.mem.set32(kQuery + 0x78, down ? static_cast<std::uint32_t>(floor_y) << 16 : static_cast<std::uint16_t>(normal_x));
            w.mem.set32(kQuery + 0x7c, 0);
            w.mem.set32(kQuery + 0x80, kFace);
        };
        w.svc.attach(&w.game);
    };
    rules(moves::preset(4), 4);
    for (const std::uint32_t scale : {0x100u, 0x40u}) {
        World w;
        const std::uint32_t before = moves::of(kSkater).spines;
        over_spine(w, scale, false, -0x1000);
        w.kit.moves_input(kSkater);
        CHECK(moves::leveling(kSkater) && moves::of(kSkater).spine && moves::of(kSkater).spines == before + 1 && w.calls(kGap) == 1);
        CHECK(sword(w, 0x4c) == -0x40000 && sword(w, 0x50) == -0x10000 - 0xc000);
        w.mem.set32(kSkater + 0x30b8, 1);
        int frames = 0;
        std::int32_t last = 0x1000, widest = 0;
        while (moves::leveling(kSkater) && frames < 100) {
            w.mem.set32(kSkater + 0x08, w.mem.u32(kSkater + 0x08) + static_cast<std::uint32_t>(sword(w, 0x4c) * static_cast<std::int32_t>(scale) / 256));
            w.kit.moves_input(kSkater);
            widest = std::max(widest, last - sword(w, 0x310c));
            CHECK(sword(w, 0x310c) <= last && sword(w, 0x3110) <= 0x10);
            last = sword(w, 0x310c);
            ++frames;
        }
        CHECK(frames == 16 * 0x100 / static_cast<int>(scale) && widest < 0x500);   // no jump on the way over
        CHECK(sword(w, 0x310c) <= -0xff0 && sword(w, 0x4c) == 0 && sword(w, 0x3134) == -0x1000 && w.calls(kLeaveTo) == 2);
        CHECK(sword(w, 0x08) < 0 && moves::of(kSkater).spine);   // on the other side, until the landing
        w.mem.set32(kSkater + 0x30b8, 0);
        w.kit.moves_input(kSkater);
        CHECK(!moves::of(kSkater).spine);
    }
    {   // the lip itself: not yet; a wall across his own: the level out
        World w;
        over_spine(w, 0x100, true, -0x1000);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater));
        w.mem.set32(kFace, 0);
        over_spine(w, 0x100, false, 0x100);
        w.kit.moves_input(kSkater);
        CHECK(moves::leveling(kSkater) && !moves::of(kSkater).spine);
    }
    {   // a flat roof on the other side: the level out
        World w;
        over_spine(w, 0x100, false, -0x1000, -0x1000);
        w.kit.moves_input(kSkater);
        CHECK(moves::leveling(kSkater) && !moves::of(kSkater).spine);
    }
    {   // its switch alone: no level out without a spine
        rules(moves::kManual | moves::kSpine, 4);
        World w;
        over_spine(w, 0x100, false, 0x100);
        w.kit.moves_input(kSkater);
        CHECK(!moves::leveling(kSkater) && sword(w, 0x4c) == 0);
    }
}

void test_pivot() {
    rules(moves::preset(4), 4);
    World w;
    const auto held = [&w](std::uint32_t mode, std::uint16_t animation) {
        w.mem.set32(kSkater + 0x2dd4, mode);
        w.mem.set16(kSkater + 0xf6, animation);
        w.mem.set8(kSkater + 0xf8, 3);
        w.mem.set8(kSkater + 0x107, 0);
    };
    held(1, 0x28);
    w.kit.moves_pivot(kSkater);
    CHECK(w.calls(kGap) == 0 && w.calls(kAnimation) == 0);
    // a bank without the turns: at once
    w.mem.set8(kPad + 0x70, 1);
    w.mem.set8(kPad + 0x71, 1);
    w.kit.moves_pivot(kSkater);
    CHECK(w.mem.u32(kSkater + 0x2dd4) == 2 && (w.mem.u32(kSkater + 0xd8) & 2) != 0 && w.calls(kGap) == 1 && w.calls(kRange) == 1 && w.mem.u16(kSkater + 0xfa) == 14);
    // with them: the turn, then the other manual at its end
    constexpr std::uint32_t kTable = 0x10018000;
    host_options().extra_animations[moves::kNosePivotAnimation] = 230;
    host_options().extra_animations[moves::kPivotAnimation] = 231;
    w.mem.set32(0x0056d444, kTable);
    w.mem.set32(kTable, 240);
    w.mem.set32(kTable + 8 + 8 * 230, 13);
    held(2, 0x29);
    w.kit.moves_pivot(kSkater);
    CHECK(w.calls(kAnimation) == 1 && w.mem.u32(kSkater + 0x2dd4) == 2);
    held(2, 230);
    w.kit.moves_pivot(kSkater);
    CHECK(w.calls(kGap) == 1);
    w.mem.set8(kSkater + 0x107, 1);
    w.kit.moves_pivot(kSkater);
    CHECK(w.calls(kGap) == 2 && w.mem.u32(kSkater + 0x2dd4) == 1 && (w.mem.u32(kSkater + 0xd8) & 2) == 0 && w.mem.u16(kSkater + 0xfa) == 12);
    CHECK(moves::of(kSkater).pivots == 1 && moves::of(kSkater).nose_pivots == 1);
    std::fill(std::begin(host_options().extra_animations), std::end(host_options().extra_animations), std::uint16_t{0});
}

}  // namespace

int main() {
    test_presets();
    test_off();
    test_revert();
    test_level_out();
    test_spine();
    test_pivot();
    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("moves: ok");
    return 0;
}
