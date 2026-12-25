// Unit tests of the goals, game-mode and competition screens (Phase 4.10h) on a synthetic memory image. The retail forced calls
// (goals_retail_calls_test.cpp) are the main evidence; these tests cover the paths a forced call cannot reach.
#include "goals.hpp"
#include "host_options.hpp"

#include <iostream>

using namespace opentony::runtime;

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAILED: " << what << '\n';
        ++failures;
    }
}

struct Fixture {
    RetailMemory mem;
    RetailServices svc;
    frontend::FontTools fonts;
    frontend::WindowBase window;
    frontend::MenuToolkit menu;
    skater::SkaterManager skaters;
    frontend::GoalScreens goals;
    Fixture() : fonts(mem, svc), window(mem, svc, fonts), menu(mem, svc, fonts, window), skaters(mem, svc), goals(mem, svc, fonts, window, menu, skaters) {
        mem.add_region(competition::kObject - 0x40, 0x200);
        mem.add_region(0x00560000, 0x100);
    }
};

void test_constructor_and_destructor() {
    Fixture f;
    f.mem.set32(competition::kObject + 0x108, 0x1234);
    const std::uint32_t result = f.goals.comp_construct(competition::kObject);
    expect(result == competition::kObject, "the constructor returns the object");
    expect(f.mem.u32(competition::kObject) == frontend::goals::kVtCompetition, "the constructor ends with the competition vtable");
    expect(f.mem.u32(competition::kObject + 0x108) == 0 && f.mem.u32(competition::kObject + 0x110) == 0, "no medal objects after construction");
    expect(f.svc.calls().size() == 2, "the two arrays are vector-constructed");
    f.goals.comp_destroy(competition::kObject);
    expect(f.mem.u32(competition::kObject) == frontend::kVtRoot, "the destructor ends with the root vtable");
}

void test_judge_deleting_destructor_sets_the_root_vtable() {
    Fixture f;
    f.mem.add_region(0x00561000, 0x20);
    const std::uint32_t judge = 0x00561000;
    expect(f.goals.comp_judge_delete(judge, 0) == judge, "the judge deleting destructor returns the judge");
    expect(f.mem.u32(judge) == frontend::kVtRoot, "and sets the root vtable");
    expect(f.svc.calls().empty(), "a flag of zero deletes nothing");
    f.goals.comp_judge_delete(judge, 1);
    expect(f.svc.calls().size() == 1 && f.svc.calls()[0].name == "operator_delete", "a flag of one deletes the block");
}

// Split Screen's Tag without a network game: the opening ten seconds start by themselves, the lower score is it, and the winner is the one with more time left
void test_local_tag_runs() {
    constexpr std::uint32_t kOne = 0x00710000, kTwo = 0x00720000, kState = 0x0056db64, kIt = 0x0056db5c, kClock = 0x005685f4, kWinner = 0x006a3d48;
    Fixture f;
    f.mem.add_region(0x00533000, 0x1000);
    f.mem.add_region(0x00561b00, 0x100);
    f.mem.add_region(0x0056a800, 0x100);
    f.mem.add_region(0x0056db00, 0x100);
    f.mem.add_region(0x00568600 - 0x20, 0x40);
    f.mem.add_region(0x0052e400, 0x100);
    f.mem.add_region(0x006a1800, 0x100);
    f.mem.add_region(0x006a3a00, 0x400);
    f.mem.add_region(kOne, 0x3000);
    f.mem.add_region(kTwo, 0x3000);
    f.mem.add_region(0x00730000, 0x10);
    for (const std::uint32_t text : {0x0052e470u, 0x0052e474u, 0x0052e478u}) {
        f.mem.set32(text, 0x00730000);
    }
    f.mem.set32(0x00533f38, 9);
    f.mem.set32(0x0056a858, kOne);
    f.mem.set32(0x0056a85c, kTwo);
    f.mem.set32(kIt, kOne);
    f.mem.set32(kIt + 4, kTwo);
    f.mem.set32(kOne + 0x2cc8, 7200);
    f.mem.set32(kTwo + 0x2cc8, 7200);
    f.goals.tag_versus_update();
    expect(f.mem.u32(kState) == 0, "retail's Tag waits for the other machine");
    host_options().split_screen = true;
    f.goals.tag_versus_update();
    expect(f.mem.u32(kState) == 1, "Split Screen's Tag starts its opening seconds");
    f.mem.set32(kOne + 0x16c, 900);
    f.mem.set32(kTwo + 0x16c, 400);
    f.mem.set32(kClock, 600);
    f.goals.tag_versus_update();
    expect(f.mem.u32(kState) == 1 && f.mem.u8(kWinner) == 0, "ten seconds are not over; the one ahead would win");
    f.mem.set32(kClock, 601);
    f.goals.tag_versus_update();
    expect(f.mem.u32(kState) == 2 && f.mem.u32(kIt) == kTwo && f.mem.u32(kIt + 4) == kOne, "the lower score is it");
    f.mem.set32(kOne + 0x2cc8, 7300);
    f.goals.tag_versus_update();
    expect(f.mem.u8(kWinner) == 0, "player one has more time left");
    f.mem.set32(kTwo + 0x2cc8, 7400);
    f.goals.tag_versus_update();
    expect(f.mem.u8(kWinner) == 1, "player two has more time left");
    f.mem.set32(kClock, 7301);
    f.mem.set32(kOne + 0x2cc8, 7500);
    f.mem.set32(kTwo + 0x2cc8, 7300);
    f.goals.tag_versus_update();
    expect(f.mem.u8(kWinner) == 1, "a clock that has run out keeps the winner");
    host_options().split_screen = false;
}

}  // namespace

int main() {
    test_local_tag_runs();
    test_constructor_and_destructor();
    test_judge_deleting_destructor_sets_the_root_vtable();
    if (failures == 0) {
        std::cout << "goals tests passed\n";
    }
    return failures == 0 ? 0 : 1;
}
