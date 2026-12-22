// The goals of THPS4 that ask for what this game does not have, put as the nearest thing it has, texts and all (plans THPS4career.md F4b; the list is there too).
// Every word here is this project's own. A row is changed only if it is of the type it is known to be.
#include "thps4_goals.hpp"

namespace opentony::runtime::thps4 {
namespace {

struct StandIn {
    int level, row;
    std::int32_t type;
    std::int32_t argument;          // 0: the disc's
    const char* noun;               // these: null, the disc's. '|' between tricks that will do
    const char* name;
    const char* hud;                // "%n" the argument
    const char* briefing;
    bool crossed = false;
    Goal::Move moves[3] = {};
};

constexpr StandIn kStandIns[] = {
    // College: a revert, the fingerflip (a special here), a pivot, lip extensions
    {0, 8, kTrickGap, 0, "", "QUARTERPIPE TRICK", "ANY TRICK\nOUT OF THE QUARTERPIPE",
     "RIDE UP THE QUARTERPIPE\nAT THE END OF THE STREET\nAND LAND ANY TRICK ABOVE IT", true},
    {0, 9, kTrickGap, 0, "VARIAL HEELFLIP|FINGERFLIP", "GRASS FLIP", "VARIAL HEELFLIP\nTHE GRASS", "DO A VARIAL HEELFLIP OVER THE GRASS\nFROM ONE WOODEN KICKER TO THE OTHER"},
    {0, 10, kTrickGap, 0, "MANUAL", "BRIDGE MANUAL", "MANUAL\nACROSS THE BRIDGE", "HOLD A MANUAL\nFROM ONE END OF THE BRIDGE TO THE OTHER"},
    {0, 17, kLipExtensions, 0, "LIP TRICKS", "LIP TRICKS", "%n LIP TRICKS", "LAND %n LIP TRICKS\nBEFORE THE TIME IS UP"},
    // San Francisco, Alcatraz: grind extensions (Koston's goal is F5's to open)
    {1, 8, kGrindExtensions, 0, "GRINDS", "GRIND COMBO", "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER"},
    {2, 10, kGrindExtensions, 0, "GRINDS", "GRIND COMBO", "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER"},
    {2, 20, kGrindExtensions, 6, "GRINDS", nullptr, "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER"},
    // The Sewers: a spine transfer; the light over the spine hangs higher than this game's skaters jump, so the spine itself takes its three triggers
    {3, 4, kTrickGap, 0, nullptr, "KICKFLIP THE SPINE", "KICKFLIP\nOVER THE WALL SPINE", "KICKFLIP IN THE AIR ABOVE THE SPINE\nON THE RAISED AREA"},
    {3, 15, kGapSet, 0, nullptr, nullptr, "LIP TRICK, GRIND, AIR\nTHE SPINE", "ON THE SPINE IN THIS ROOM, IN ANY ORDER\nLAND A LIP TRICK, A GRIND OFF ITS END\nAND A TRICK IN THE AIR ABOVE IT", false,
     {{0, -1, {0, 1250, 0}}, {1, -1, {0, 1040, 0}}, {2, -1, {0, 1177, 0}}}},
    // Shipyard
    {4, 5, kTrickGap, 0, "540|720|900", nullptr, "540 OR MORE\nOVER THE SPINE", "SPIN 540 OR MORE\nIN THE AIR ABOVE THE SPINE AND LAND IT"},
    {4, 8, kTrickGap, 0, "360 ROCKET AIR|540 ROCKET AIR", nullptr, "360 ROCKET AIR\nBETWEEN THE KICKERS", "DO A ROCKET AIR WITH A 360 SPIN\nOVER THE WATER, FROM KICKER TO KICKER"},
    {4, 9, kLipExtensions, 3, "LIP TRICKS", nullptr, "%n LIP TRICKS", "LAND %n LIP TRICKS\nBEFORE THE TIME IS UP"},
    // Kona: spines, the triple (a special here), and a bar higher than this game's skaters jump
    {5, 4, kTrickGap, 0, nullptr, nullptr, "NOSEGRAB\nOVER THE SPINE", "DO A NOSEGRAB\nIN THE AIR ABOVE THE SPINE"},
    {5, 7, kTrickGap, 0, "ROCKET AIR", "ROCKET SNAKE", "ROCKET AIR\nOVER THE SNAKE'S HEAD", "DO A ROCKET AIR IN THE AIR ABOVE THE SPINE\nBETWEEN THE SNAKE'S HEAD AND THE POOL"},
    {5, 15, kTrickGap, 0, "360 FLIP|TRIPLE", "360 FLIP HALF GAP", "360 FLIP\nTHE HALFPIPE GAP", "DO A 360 FLIP\nOVER THE GAP IN THE HALFPIPE"},
    {5, 16, kGap, 0, nullptr, nullptr, "VERT TRICK\n40FT", "THE BAR IS HIGHER NOW\nDO A VERT TRICK 40FT UP", false, {{0, -1, {0, 672, 0}}}},
    // London: a 720 takes the whole of the longest air here, so a 540 will do; the fountain is wider than a slow skater's jump, so its far edge is brought in
    {6, 4, kTrickGap, 0, "ROCKET AIR", nullptr, "ROCKET AIR\nOVER THE FOUNTAIN", "DO A ROCKET AIR\nOVER THE FOUNTAIN", false, {{0, 1, {-400, 0, 0}}}},
    {6, 6, kTrickGap, 0, "540|720|900", "540 SPINE", "540 OR MORE\nOVER THE SPINE", "SPIN 540 OR MORE\nIN THE AIR ABOVE THE SPINE AND LAND IT"},
};

std::string with_number(std::string text, std::int32_t number) {
    for (std::size_t at = text.find("%n"); at != std::string::npos; at = text.find("%n")) {
        text.replace(at, 2, std::to_string(number));
    }
    return text;
}

}  // namespace

void apply_stand_ins(Goals& goals) {
    for (const StandIn& s : kStandIns) {
        if (static_cast<std::size_t>(s.level) >= goals.levels.size()) {
            continue;
        }
        Goal& g = goals.levels[static_cast<std::size_t>(s.level)].goals[s.row];
        if (g.type != s.type) {
            continue;
        }
        g.argument = s.argument != 0 ? s.argument : g.argument;
        g.noun = s.noun != nullptr ? s.noun : g.noun;
        g.name = s.name != nullptr ? s.name : g.name;
        g.hud = with_number(s.hud, g.argument);
        g.briefing = with_number(s.briefing, g.argument);
        g.crossed = s.crossed;
        g.moves.clear();
        for (const Goal::Move& m : s.moves) {
            if (m.by[0] != 0 || m.by[1] != 0 || m.by[2] != 0) {
                g.moves.push_back(m);
            }
        }
    }
}

}  // namespace opentony::runtime::thps4
