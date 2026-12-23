// The goals of THPS4 that ask for what this game does not have, put as the nearest thing it has, texts and all (plans THPS4career.md F4b; the list is there too).
// Every word here is this project's own. A row is changed only if it is of the type it is known to be.
#include "thps4_goals.hpp"

#include <span>

namespace opentony::runtime::thps4 {
namespace {

struct StandIn {
    int level, row;
    std::int32_t type;
    std::int32_t argument;          // 0: the disc's
    const char* noun;               // these: null, the disc's ("" too for hud). '|' between tricks that will do
    const char* name;
    const char* hud;                // "%n" the argument; "" the disc's
    const char* briefing;
    bool crossed = false;
    Goal::Move moves[3] = {};
    std::uint32_t seconds = 0;      // 0: the disc's
    std::uint32_t kind_off = 0;
    bool touches = false;
};

// a manual from line to line is a manual at each: what lies between them may be ground or air
constexpr std::uint32_t kLoose = 0x1 | 0x100;

constexpr StandIn kStandIns[] = {
    // College: a revert, the fingerflip (a special here), a pivot, lip extensions
    {0, 8, kTrickGap, 0, "", "QUARTERPIPE TRICK", "ANY TRICK\nOUT OF THE QUARTERPIPE",
     "RIDE UP THE QUARTERPIPE\nAT THE END OF THE STREET\nAND LAND ANY TRICK ABOVE IT", true},
    {0, 9, kTrickGap, 0, "VARIAL HEELFLIP|FINGERFLIP", "GRASS FLIP", "VARIAL HEELFLIP\nTHE GRASS", "DO A VARIAL HEELFLIP OVER THE GRASS\nFROM ONE WOODEN KICKER TO THE OTHER"},
    {0, 10, kTrickGap, 0, "MANUAL", "BRIDGE MANUAL", "MANUAL\nACROSS THE BRIDGE", "HOLD A MANUAL\nFROM ONE END OF THE BRIDGE TO THE OTHER"},
    {0, 17, kLipExtensions, 0, "LIP TRICKS", "LIP TRICKS", "%n LIP TRICKS", "LAND %n LIP TRICKS\nBEFORE THE TIME IS UP", false, {}, 0, 0, true},
    // The pros' own goals ask for their specials: here a trick anyone has will do as well
    {0, 21, kTrickGap, 0, "THE 900|540|720", nullptr, "540 OR THE 900\nALONG THE ROOF", "TAKE OFF FROM THIS ROOF'S QUARTERPIPE\nAND TRAVEL ALONG IT TO ITS OTHER HALF\nWITH A 540 TRICK, OR THE 900", true,
     {{0, 0, {-1100, 0, 0}}}},
    // San Francisco, Alcatraz: grind extensions (Koston's among them)
    {1, 8, kGrindExtensions, 0, "GRINDS", "GRIND COMBO", "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER", false, {}, 0, 0, true},
    // (17400 units at their shortest: 12 seconds at a push's top speed here)
    {1, 16, kCollect, 0, nullptr, nullptr, "", "TEN SARDINES LIE ALONG THE PIERS\nGET THEM ALL IN 25 SECONDS\nA COMBO THAT GOES ON KEEPS YOU IN THE GAME", false, {}, 25},
    // (7000 units with a ramp down: a manual here stops short of it, or flies off the ramp)
    {1, 19, kTrickGap, 0, "NOSE MAN", nullptr, "NOSE MANUAL\nFIRST AND LAST CONES", "NOSE MANUAL THROUGH THE FIRST CONES\nFOLLOW THE CONES DOWN THE STREET\nAND NOSE MANUAL THROUGH THE LAST", false, {}, 0, kLoose},
    // (the line over the other pier is past the longest jump at a push's speed: brought to its near edge)
    {1, 20, kTrickGap, 0, "360 KICKFLIP|540 KICKFLIP|KICKFLIP MCTWIST|KICKFLIP TO INDY", nullptr, "360 KICKFLIP\nTO THE OTHER PIER",
     "FROM THE WALKWAY, OVER THE WATER\nTO THE OTHER PIER WITH A 360 KICKFLIP", false, {{0, 0, {-800, 0, -700}}}},
    // (8800 units away: seven seconds at a push's top speed here)
    {1, 22, kCollect, 0, nullptr, nullptr, "", "SKATE TO THE HUGE BASKET OF FRIES\nYOU HAVE 12 SECONDS: DO NOT STOP", false, {}, 12},
    {2, 10, kGrindExtensions, 0, "GRINDS", "GRIND COMBO", "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER", false, {}, 0, 0, true},
    {2, 20, kGrindExtensions, 6, "GRINDS", nullptr, "%n GRINDS\nIN ONE COMBO", "LAND %n GRINDS IN ONE COMBO\nHOP OFF THE RAIL AND BACK ON IT\nOR MANUAL TO ANOTHER", false, {}, 0, 0, true},
    // (the path's crest throws a manual into the air)
    {2, 21, kTrickGap, 0, "CASPER|NOSE MAN", nullptr, "CASPER OR NOSE MANUAL\nFIRST AND LAST LINE", "CASPER OR NOSE MANUAL\nOVER THE PATH'S FIRST LINE\nFOLLOW IT DOWN, AND AGAIN OVER THE LAST", false, {}, 0, kLoose},
    // The Sewers: a spine transfer; the light over the spine hangs higher than this game's skaters jump, so the spine itself takes its three triggers
    {3, 4, kTrickGap, 0, nullptr, "KICKFLIP THE SPINE", "KICKFLIP\nOVER THE WALL SPINE", "KICKFLIP IN THE AIR ABOVE THE SPINE\nON THE RAISED AREA"},
    // (26800 units with the ways between the halls: 19 seconds at a push's top speed)
    {3, 8, kGapSet, 0, nullptr, nullptr, "", "GRIND EACH OF THE THREE HALLS\nFROM ONE END TO THE OTHER\nYOU HAVE 40 SECONDS", false, {}, 40},
    // (the rail ends over a drop of 2000 units that throws this game's skaters: its second line stands earlier and may be crossed in the hop off the rail)
    {3, 9, kTrickGap, 0, nullptr, nullptr, "", "BLUNTSLIDE DOWN THE RAIL\nIN THE HIDDEN PASSAGE UNDER THE CEILING\nHOP OFF BEFORE THE PASSAGE ENDS", false, {{0, 1, {-150, 0, 600}}}, 0, 0x8},
    {3, 15, kGapSet, 0, nullptr, nullptr, "LIP TRICK, GRIND, AIR\nTHE SPINE", "ON THE SPINE IN THIS ROOM, IN ANY ORDER\nLAND A LIP TRICK, A GRIND OFF ITS END\nAND A TRICK IN THE AIR ABOVE IT", false,
     {{0, -1, {0, 1250, 0}}, {1, -1, {0, 1040, 0}}, {2, -1, {0, 1177, 0}}}},
    // (the line at the pool is past the longest transfer here: the first one, a little past the wall's end)
    {3, 20, kTrickGap, 0, "CHRIST|MELON", nullptr, "CHRIST AIR OR MELON\nTOWARDS THE POOL", "FLY OFF THE END OF THIS QUARTERPIPE\nTOWARDS THE POOL IN THE CENTER OF THE ROOM\nWITH A CHRIST AIR OR A MELON", true, {{0, 0, {0, 0, 500}}}},
    {3, 22, kCollect, 0, nullptr, nullptr, "", "A WRENCH LIES IN THE CENTER\nOF EACH SECTION OF THE SEWERS\nGET ALL THREE IN 40 SECONDS", false, {}, 40},
    // Shipyard
    {4, 5, kTrickGap, 0, "540|720|900", nullptr, "540 OR MORE\nOVER THE SPINE", "SPIN 540 OR MORE\nIN THE AIR ABOVE THE SPINE AND LAND IT"},
    {4, 8, kTrickGap, 0, "360 ROCKET AIR|540 ROCKET AIR", nullptr, "360 ROCKET AIR\nBETWEEN THE KICKERS", "DO A ROCKET AIR WITH A 360 SPIN\nOVER THE WATER, FROM KICKER TO KICKER"},
    {4, 9, kLipExtensions, 3, "LIP TRICKS", nullptr, "%n LIP TRICKS", "LAND %n LIP TRICKS\nBEFORE THE TIME IS UP", false, {}, 0, 0, true},
    {4, 19, kTrickGap, 0, "FEEBLE|SMITH|LAYBACK", nullptr, "FEEBLE OR SMITH\nON A BAR", "FROM THE CEMENT RAFTERS IN THE MIDDLE\nJUMP TO A BAR ON EITHER SIDE\nAND GRIND IT, FEEBLE OR SMITH"},
    // Kona: spines, the triple (a special here), and a bar higher than this game's skaters jump
    {5, 4, kTrickGap, 0, nullptr, nullptr, "NOSEGRAB\nOVER THE SPINE", "DO A NOSEGRAB\nIN THE AIR ABOVE THE SPINE"},
    {5, 7, kTrickGap, 0, "ROCKET AIR", "ROCKET SNAKE", "ROCKET AIR\nOVER THE SNAKE'S HEAD", "DO A ROCKET AIR IN THE AIR ABOVE THE SPINE\nBETWEEN THE SNAKE'S HEAD AND THE POOL"},
    {5, 15, kTrickGap, 0, "360 FLIP|TRIPLE", "360 FLIP HALF GAP", "360 FLIP\nTHE HALFPIPE GAP", "JUMP THE HALFPIPE GAP\nWITH A 360 FLIP"},
    {5, 16, kGap, 0, nullptr, nullptr, "VERT TRICK\n40FT", "THE BAR IS HIGHER NOW\nDO A VERT TRICK 40FT UP", false, {{0, -1, {0, 672, 0}}}},
    {5, 20, kTrickGap, 0, "360 HARDFLIP|540 HARDFLIP|720 HARDFLIP|HARDFLIP LATE", nullptr, "360 HARDFLIP\nIN THE HALFPIPE", "DO A 360 HARDFLIP\nOR A HARDFLIP LATE FLIP\nIN THE HALFPIPE"},
    {5, 21, kTrickGap, 0, "360 VARIAL HEELFLIP|540 VARIAL HEELFLIP|FLIP CASPER", nullptr, "360 VARIAL HEELFLIP\nIN THE HALFPIPE",
     "DO A 360 VARIAL HEELFLIP\nOR A HALF FLIP CASPER\nIN THE HALFPIPE"},
    // London: a 720 takes the whole of the longest air here, so a 540 will do; the fountain is wider than a slow skater's jump, so its far edge is brought in
    {6, 4, kTrickGap, 0, "ROCKET AIR", nullptr, "ROCKET AIR\nOVER THE FOUNTAIN", "DO A ROCKET AIR\nOVER THE FOUNTAIN", false, {{0, 1, {-400, 0, 0}}}},
    {6, 6, kTrickGap, 0, "540|720|900", "540 SPINE", "540 OR MORE\nOVER THE SPINE", "SPIN 540 OR MORE\nIN THE AIR ABOVE THE SPINE AND LAND IT"},
    {6, 21, kTrickGap, 0, "NOSEGRIND", nullptr, "NOSEGRIND\nTHE RED WIRE", "GET UP TO THE RED WIRE ON THE RAILS\nNOSEGRIND IT FROM ITS START\nA COMBO THAT GOES ON KEEPS YOU IN THE GAME", false, {}, 15},
};

std::string with_number(std::string text, std::int32_t number) {
    for (std::size_t at = text.find("%n"); at != std::string::npos; at = text.find("%n")) {
        text.replace(at, 2, std::to_string(number));
    }
    return text;
}

// The disc's own goals, where this game's skater does not get with its trick: the trick and the count are the disc's, the line, the spin or the time is easier (each ridden
// first as it is on the disc, or too far for its time at a push's top speed, 1400 units a second by the shortest way: docs/THPS4_CAREER.md "Its own goals")
constexpr StandIn kReach[] = {
    {0, 21, kTrickGap, 0, nullptr, nullptr, "THE 900\nALONG THE ROOF", "TAKE OFF FROM THIS ROOF'S QUARTERPIPE\nAND TRAVEL ALONG IT TO ITS OTHER HALF\nWITH THE 900", true, {{0, 0, {-1100, 0, 0}}}},
    {1, 16, kCollect, 0, nullptr, nullptr, "", "TEN SARDINES LIE ALONG THE PIERS\nGET THEM ALL IN 25 SECONDS\nA COMBO THAT GOES ON KEEPS YOU IN THE GAME", false, {}, 25},
    {1, 19, kTrickGap, 0, nullptr, nullptr, "ONE FOOT NOSE MANUAL\nTHE LAST CONES", "NOSE MANUAL THROUGH THE FIRST CONES\nFOLLOW THE CONES DOWN THE STREET\nAND ONE FOOT NOSE MANUAL THROUGH THE LAST", false, {}, 0, kLoose},
    {1, 22, kCollect, 0, nullptr, nullptr, "", "SKATE TO THE HUGE BASKET OF FRIES\nYOU HAVE 12 SECONDS: DO NOT STOP", false, {}, 12},
    {3, 15, kGapSet, 0, nullptr, nullptr, "LIP TRICK, GRIND, TRANSFER\nTHE SPINE", "ON THE SPINE IN THIS ROOM, IN ANY ORDER\nLAND A LIP TRICK, A GRIND OFF ITS END\nAND A SPINE TRANSFER", false,
     {{0, -1, {0, 1250, 0}}, {1, -1, {0, 1040, 0}}, {2, -1, {0, 1177, 0}}}},
    {3, 20, kTrickGap, 0, nullptr, nullptr, "CHRIST AIR\nTOWARDS THE POOL", "FLY OFF THE END OF THIS QUARTERPIPE\nTOWARDS THE POOL IN THE CENTER OF THE ROOM\nWITH A CHRIST AIR", true, {{0, 0, {0, 0, 500}}}},
    {3, 22, kCollect, 0, nullptr, nullptr, "", "A WRENCH LIES IN THE CENTER\nOF EACH SECTION OF THE SEWERS\nGET ALL THREE IN 40 SECONDS", false, {}, 40},
    {5, 16, kGap, 0, nullptr, nullptr, "VERT TRICK\n40FT", "THE BAR IS HIGHER NOW\nDO A VERT TRICK 40FT UP", false, {{0, -1, {0, 672, 0}}}},
    {5, 20, kTrickGap, 0, "540 HARDFLIP LATE|720 HARDFLIP LATE|900 HARDFLIP LATE", nullptr, "540 HARDFLIP LATE FLIP\nIN THE HALFPIPE", "SPIN A HARDFLIP LATE FLIP\n540 OR MORE IN THE HALFPIPE"},
    {5, 21, kTrickGap, 0, "540 AIR C|720 AIR C|900 AIR C", nullptr, "540 AIR CASPER FLIP\nIN THE HALFPIPE", "SPIN AN AIR CASPER FLIP\n540 OR MORE IN THE HALFPIPE"},
    {6, 4, kTrickGap, 0, nullptr, nullptr, "", nullptr, false, {{0, 1, {-400, 0, 0}}}},
    {6, 21, kTrickGap, 0, nullptr, nullptr, "", "GET UP TO THE RED WIRE ON THE RAILS\nHANDSTAND NOSEGRIND IT FROM ITS START\nA COMBO THAT GOES ON KEEPS YOU IN THE GAME", false, {}, 15},
};

void put_in(Goals& goals, std::span<const StandIn> rows) {
    for (const StandIn& s : rows) {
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
        g.hud = s.hud != nullptr && *s.hud != '\0' ? with_number(s.hud, g.argument) : g.hud;
        g.seconds = s.seconds != 0 ? s.seconds : g.seconds;
        g.briefing = s.briefing != nullptr ? with_number(s.briefing, g.argument) : g.briefing;
        g.crossed = s.crossed;
        g.touches = s.touches;
        g.kind_off = s.kind_off;
        g.moves.clear();
        for (const Goal::Move& m : s.moves) {
            if (m.by[0] != 0 || m.by[1] != 0 || m.by[2] != 0) {
                g.moves.push_back(m);
            }
        }
    }
}

}  // namespace

void apply_stand_ins(Goals& goals) { put_in(goals, kStandIns); }

void apply_reach(Goals& goals) {
    put_in(goals, kReach);
    if (goals.levels.size() > 1 && goals.levels[1].goals[19].type == kTrickGap) {   // the same trick; the merged list has it under THPS2's name
        goals.levels[1].goals[19].noun += "|ONE FOOT NOSE MAN.|ONE FOOT NOSE MANUAL";
    }
    if (goals.levels.size() > 4 && goals.levels[4].goals[5].type == kTrickGap) {    // the spin the transfer over its gap needs: "540 SPINE" is THPS4's name of the two
        goals.levels[4].goals[5].noun = "540";
    }
}

}  // namespace opentony::runtime::thps4
