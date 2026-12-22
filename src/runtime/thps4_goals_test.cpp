// thps4_goals.hpp: the disc's tables, goals4.bin and the TRG's power-ups, on made-up files (the real disc: launcher_core_test.cpp, OPENTONY_PS1_DISCS).
#include "thps4_goals.hpp"

#include "thps4_goals_fixture.hpp"

#include <cstdio>

using namespace opentony::runtime::thps4;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

void check_fields(const Goals& goals, const char* what) {
    expect(goals.levels.size() == kLevels, what);
    if (goals.levels.size() != kLevels) {
        return;
    }
    expect(goals.score[2][7] == 208 && goals.combo[6][2] == 604 && goals.horse[1][4] == 107 && goals.judges[1][0] == 95000 && goals.judges[1][2] == 85000 &&
               goals.bail[3][0] == 23 && goals.bail[3][1] == 4 && goals.free_roam == "GO\nPLAY",
           what);
    const Level& sf = goals.levels[1];
    expect(sf.name == "Place 1" && sf.world == "a2sfp_T" && sf.price == 3 && sf.group == 0 && sf.gap_low == 2000 && sf.gap_high == 2999 && sf.items == 2, what);
    const Goal& plain = sf.goals[7];
    expect(plain.type == kComplete && plain.argument == 7 && plain.noun == "NOUN" && plain.noun_count == 0 && plain.always == 1 && plain.hud == "HUD\n[%d,000]" &&
               plain.name == "A GOAL" && plain.stat_point == 1 && plain.briefing == "DO IT\nWITH ^^|A^^|" && plain.seconds == 37 && plain.skater == -1 && plain.needs == 0x40,
           what);
    expect(sf.goals[3].type == kGapSet && sf.goals[3].argument == 2100 && sf.goals[3].noun_count == 4 && sf.goals[3].noun.empty(), what);
    expect(sf.goals[4].type == kComboScore && sf.goals[4].skater == 6 && sf.goals[5].skater == -2, what);
    expect(goals.levels[7].items == 0 && goals.levels[7].goals[27].type == kEmpty && goals.levels[7].goals[27].name.empty(), what);
}

void test_disc_and_file() {
    const fixture::Disc made = fixture::disc();
    std::string why;
    const Goals goals = read_disc(made.overlay, made.exe, why);
    expect(why.empty(), "the disc's tables read");
    check_fields(goals, "the disc's fields");
    const std::vector<std::uint8_t> file = write_goals(goals);
    check_fields(parse_goals(file), "goals4.bin's fields");
    expect(write_goals(parse_goals(file)) == file, "goals4.bin comes back the same");
    expect(write_goals({}).empty() && parse_goals({}).empty(), "no goals, no file");

    // cut anywhere, of another version or damaged: no goals, never a read past the end
    bool cut = true;
    for (std::size_t n = 0; n < file.size(); n += n < 64 || n + 64 > file.size() ? 1 : 37) {
        cut = cut && parse_goals({file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n)}).empty();
    }
    expect(cut, "a cut file is refused");
    auto other = file;
    other[4] = kVersion + 1;
    expect(parse_goals(other).empty(), "another version is refused");
    for (std::size_t at = 0; at < file.size(); at += 3) {
        auto damaged = file;
        damaged[at] ^= 0xff;
        (void)parse_goals(damaged);
    }
}

void test_refusals() {
    const fixture::Disc made = fixture::disc();
    std::string why;
    const auto refused = [&](const char* what, auto&& change) {
        fixture::Disc d = made;
        change(d);
        why.clear();
        expect(read_disc(d.overlay, d.exe, why).empty() && !why.empty(), what);
    };
    refused("no overlay", [](fixture::Disc& d) { d.overlay.clear(); });
    refused("a short overlay", [](fixture::Disc& d) { d.overlay.resize(0xc1d0 + 100); });
    refused("no exe", [](fixture::Disc& d) { d.exe.clear(); });
    refused("a short exe", [](fixture::Disc& d) { d.exe.resize(d.exe.size() - 32); });
    refused("a text pointer off the overlay", [](fixture::Disc& d) { d.row(0, 0, 0x10, 0x7fffffff); });
    refused("a text pointer at the overlay's end", [](fixture::Disc& d) { d.row(0, 0, 0x10, 0xcfff); d.overlay.back() = 'A'; });
    refused("a type the disc has not", [](fixture::Disc& d) { d.row(6, 27, 0, 16); });
    refused("a combo target past the table", [](fixture::Disc& d) { d.row(1, 4, 4, 3); });
    refused("another level's world", [](fixture::Disc& d) { d.text(d.exe, 0x80020020 - fixture::kExeBase, "aafoun_T"); });
    refused("targets that fall", [](fixture::Disc& d) { d.exe_word(0x800bb468 + 4, 0); });
    refused("an exe of zeros", [](fixture::Disc& d) { d.exe.assign(d.exe.size(), 0); });
}

void test_powerups() {
    // three nodes: an icon with two links (row 5), a type-1 node, a letter with one link (padded to a word), then one cut off by the end
    std::vector<std::uint8_t> trg{'_', 'T', 'R', 'G', 2, 0, 0, 0, 4, 0, 0, 0};
    trg.resize(12 + 16);
    const auto u16 = [&](std::uint32_t v) { trg.push_back(static_cast<std::uint8_t>(v)); trg.push_back(static_cast<std::uint8_t>(v >> 8)); };
    const auto u32 = [&](std::uint32_t v) { u16(v & 0xffff); u16(v >> 16); };
    const auto node = [&](std::size_t k) { fixture::Disc::put(trg, 12 + 4 * k, static_cast<std::uint32_t>(trg.size())); };
    node(0);
    u16(5); u16(0x16); u16(2); u16(7); u16(9); u16(0);
    u32(100); u32(0xffffff38u); u32(300); u16(0); u16(1); u16(5); u16(0);
    node(1);
    u16(1); u16(5);
    node(2);
    u16(5); u16(1); u16(1); u16(3);
    u32(1); u32(2); u32(3); u16(0); u16(1); u16(0xffff); u16(0);
    node(3);
    u16(5); u16(0x21); u16(0xffff);
    const std::vector<Powerup> found = trg_powerups(trg);
    expect(found.size() == 2, "two whole power-ups");
    if (found.size() == 2) {
        expect(found[0].node == 0 && icon_kind(found[0].kind) && found[0].last == 5 && found[0].links == std::vector<std::uint16_t>{7, 9} && found[0].position[0] == 100 &&
                   found[0].position[1] == -200 && found[0].position[2] == 300,
               "the icon");
        expect(found[1].node == 2 && found[1].kind == 1 && !icon_kind(found[1].kind) && found[1].last == 0xffff && found[1].links.size() == 1 && found[1].position[2] == 3,
               "the letter");
    }
    expect(trg_powerups({}).empty() && trg_powerups({'_', 'T', 'R', 'G', 2, 0, 0, 0, 255, 255, 255, 255}).empty(), "no TRG");
}

}  // namespace

int main() {
    test_disc_and_file();
    test_refusals();
    test_powerups();
    std::printf("thps4_goals_test: %s\n", g_failures == 0 ? "ok" : "failed");
    return g_failures == 0 ? 0 : 1;
}
