#include "trick_list_thps1.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace opentony::runtime::trick_list {
namespace {

// A THPS1 skater's file: which of its parts is THPS2's part k (found by comparing the animations both games share, which turn every part alike: the names in the .PSH
// have Hawk's chest and stomach swapped), its parts' parents, by which the file is known, and where the pelvis hangs in the standing pose
struct Skater {
    std::string_view name;
    std::array<std::uint8_t, kParts> part;
    std::array<std::uint8_t, kParts> parents;
    int pelvis_y;
};
constexpr std::array<Skater, 3> kSkaters = {{
    {"hawk", {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 0, 1, 2}, {3, 0, 0, 3, 3, 6, 4, 3, 9, 7, 3, 10, 13, 14, 11, 16, 17, 11, 11}, -85},
    {"muska", {0, 2, 3, 1, 5, 6, 4, 7, 8, 14, 15, 16, 9, 10, 11, 13, 17, 18, 18}, {0, 2, 0, 1, 5, 0, 4, 0, 7, 10, 11, 8, 10, 8, 15, 16, 8, 0, 17}, -80},   // (his wheels are one part)
    {"steamr", {0, 6, 1, 2, 5, 3, 4, 7, 8, 12, 13, 14, 9, 10, 11, 15, 16, 17, 18}, {0, 2, 6, 4, 5, 0, 0, 0, 7, 10, 11, 8, 13, 14, 8, 8, 0, 16, 16}, -76},
}};
constexpr std::size_t kAnimations = 78;
constexpr int kPelvisY = -84, kPelvisZ = 2;   // THPS2's (style_models.hpp kJoints); THPS1's z is 0
constexpr std::size_t kPelvis = 0, kBoard = 16;
// THPS2's offsets of every part but those two from its parent, the same in all of SK2ANIM.PSX's animations of a whole body, in 1/16
constexpr std::array<std::array<std::int16_t, 3>, kParts> kOffsets = {{{0, 0, 0}, {-189, 130, -126}, {9, 760, -5}, {-8, 716, 89}, {190, 130, -126}, {-9, 759, -5}, {7, 716, 89},
    {0, -234, 39}, {0, -255, 12}, {-30, 565, 27}, {22, 581, -67}, {373, -412, 53}, {39, 559, 27}, {-23, 581, -67}, {-371, -412, 54}, {0, -662, -12}, {0, 0, 0}, {-14, 3, -485}, {-14, 3, 516}}};

bool parents_are(const Bytes& file, const std::array<std::uint8_t, kParts>& parents) {
    const auto u32 = [&](std::size_t at) { return at + 4 <= file.size() ? file[at] | file[at + 1] << 8 | file[at + 2] << 16 | static_cast<std::uint32_t>(file[at + 3]) << 24 : 0xffffffffU; };
    for (std::size_t at = u32(4), k = 0; k < 64 && at < file.size() && u32(at) != 0xffffffffU; ++k) {
        const std::size_t size = u32(at + 4);
        if (size > file.size() - at) {
            return false;
        }
        if (u32(at) == 0x52454948U &&   // "HIER"
            size >= 2 * kParts && at + 8 + 2 * kParts <= file.size()) {
            for (std::size_t p = 0; p < kParts; ++p) {
                if ((file[at + 8 + 2 * p] | file[at + 9 + 2 * p] << 8) != parents[p]) {
                    return false;
                }
            }
            return true;
        }
        at += 8 + size;
    }
    return false;
}

constexpr std::uint16_t kUp = 1, kDown = 2, kLeft = 3, kRight = 4, kUpLeft = 5, kUpRight = 6, kDownLeft = 7, kDownRight = 8, kGrab = 9, kFlip = 10, kGrind = 12;

}  // namespace

Animation thps1_animation(const Bytes& skater_file, std::string_view skater, int number) {
    const auto known = std::find_if(kSkaters.begin(), kSkaters.end(), [&](const Skater& s) { return s.name == skater; });
    Bank bank;
    std::string error;
    if (known == kSkaters.end() || !parents_are(skater_file, known->parents) || !read_bank(skater_file, bank, error) || bank.animations.size() != kAnimations || number < 0 ||
        number >= static_cast<int>(kAnimations)) {
        return {};
    }
    // Each part's turn is its own, not on top of its parent's, so the angles go over as they are and THPS2's body gives the lengths between the joints. Only the
    // pelvis is placed: moved from THPS1's point to THPS2's, which turns with it; the board, whose place is counted from the pelvis, stays where it was
    std::vector<Frame> theirs = decode(bank.animations[static_cast<std::size_t>(number)]), out(theirs.size());
    const int down = (kPelvisY - known->pelvis_y) * 16, back = kPelvisZ * 16;
    for (std::size_t f = 0; f < theirs.size(); ++f) {
        for (std::size_t k = 0; k < kParts; ++k) {
            const auto& from = theirs[f][known->part[k]];
            const bool placed = k == kPelvis || k == kBoard;
            for (std::size_t c = 0; c < 3; ++c) {
                out[f][k][c] = from[c];
                out[f][k][3 + c] = placed ? from[3 + c] : kOffsets[k][c];
            }
        }
        out[f][kBoard][4] = static_cast<std::int16_t>(out[f][kBoard][4] - down);
        out[f][kBoard][5] = static_cast<std::int16_t>(out[f][kBoard][5] - back);
        auto& pelvis = out[f][kPelvis];
        std::array<double, 3> s{}, c{};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            s[axis] = std::sin(pelvis[axis] * std::numbers::pi / 2048);
            c[axis] = std::cos(pelvis[axis] * std::numbers::pi / 2048);
        }
        const double x = -s[2] * down, y = c[2] * down;   // turned by Z, then X, then Y (MathKit::rotation_from_angles)
        const double y2 = c[0] * y - s[0] * back, z2 = s[0] * y + c[0] * back;
        const std::array<double, 3> moved = {c[1] * x + s[1] * z2, y2, c[1] * z2 - s[1] * x};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            pelvis[3 + axis] = static_cast<std::int16_t>(pelvis[3 + axis] + std::lround(moved[axis]));
        }
    }
    return encode(out);
}

std::vector<Extra> thps1_tricks(const std::function<Bytes(const std::string&)>& read) {
    struct Row {
        const char* name;
        const char* model;
        int points;
        int was;                // the model's animation
        int now;                // THPS2's number of THPS1's, or the number in `skater`'s file
        const char* skater;
        std::vector<Extra::Number> numbers;
    };
    // a grind's frames: held between two (0x18 back to the first, 0x0d and 0x09 the last)
    const auto held = [](int from, int to) { return std::vector<Extra::Number>{{0x0d, 29, to}, {0x18, 23, from}, {0x09, 29, to}}; };           // The Big Hitter: sparks
    const auto slid = [](int from, int to) { return std::vector<Extra::Number>{{0x0d, 24, to}, {0x18, 22, from}, {0x09, 24, to}}; };           // Darkslide: none
    const std::vector<Row> rows = {
        {"Finger Flip", "inward heelflip", 500, 0x6f, 0x3e, nullptr, {}},
        {"540 Board Varial", "triple kickflip", 2000, 0x56, 63, "hawk", {}},
        {"Varial Heelflip Judo", "kickflip mctwist", 2500, 0x5c, 0x5b, nullptr, {}},
        {"Burntwist", "ho ho handplant", 5000, 0xb5, 0x54, nullptr, {{0x0d, 35, 17}, {0x18, 29, 14}}},
        {"Front-Back Kickflip", "triple kickflip", 1500, 0x56, 0x57, nullptr, {}},
        {"One Foot 5-0 Thumpin", "the big hitter", 750, 0xc9, 63, "muska", held(6, 18)},
        {"Casper Slide", "darkslide", 750, 0x51, 0x50, nullptr, slid(14, 16)},
        {"Heelflip to Bluntslide", "darkslide", 750, 0x51, 0x52, nullptr, slid(22, 24)},
        {"One Footed Nosegrind", "the big hitter", 750, 0xc9, 0x53, nullptr, held(10, 12)},
        {"Primo Grind", "the big hitter", 750, 0xc9, 63, "steamr", held(14, 20)},
        {"Judo Madonna", "fingerflip airwalk", 1500, 0x4a, 0xb3, nullptr, {}},
        {"Yeeeehaw Frontflip", "indy frontflip", 4000, 0xd5, 0x60, nullptr, {{0x0d, 19, 22}}},
        {"Neckbreak Grind", "the big hitter", 750, 0xc9, 0x62, nullptr, held(14, 18)},
        {"Somi Spin", "fingerflip airwalk", 5500, 0x4a, 0x2b, nullptr, {}},
        {"The Well Hardflip", "triple kickflip", 5500, 0x56, 0xb4, nullptr, {}},
    };
    std::vector<Extra> out;
    for (const Row& row : rows) {
        Extra extra;
        extra.game = 1;
        extra.name = row.name;
        extra.model = row.model;
        extra.points = row.points;
        extra.numbers = row.numbers;
        if (row.skater == nullptr) {
            extra.numbers.push_back({0x01, row.was, row.now});
        } else {
            Animation own = thps1_animation(read(std::string(row.skater) + ".psx"), row.skater, row.now);
            if (own.frames == 0) {
                continue;
            }
            extra.swap.emplace_back(row.was, std::move(own));
        }
        const std::string own_name = merged_name(extra.name);
        for (const Thps1Name& other : thps1_names(own_name)) {
            if (!other.stand_in && other.name != own_name) {
                extra.also.emplace_back(other.name);
            }
        }
        out.push_back(std::move(extra));
    }
    return out;
}

std::vector<Thps1Name> thps1_names(std::string_view trick) {
    struct Row {
        std::string_view name, other;
        bool stand_in = false, told = false;
    };
    static constexpr std::array<Row, 12> kOther = {{
        // the same animation (and for the flips the same points) under another name
        {"sex change", "body varial", false, true}, {"front foot impossible", "front foot impos."}, {"backflip", "indy backflip", false, true}, {"frontflip", "indy frontflip", false, true},
        {"one footed smith", "one foot smith"}, {"360 shove it rewind", "shove it rewind"}, {"kickflip underflip", "hardflip late flip", false, true}, {"ho-ho ho", "ho ho handplant"},
        {"finger flip", "fingerflip"},   // (THPS3's, with a new animation)
        // when it could not be made
        {"540 board varial", "shove it rewind", true}, {"one foot 5-0 thumpin", "the fandangle", true}, {"primo grind", "darkslide", true},
    }};
    std::vector<Thps1Name> out{{trick}};
    for (const Row& row : kOther) {
        if (row.name == trick) {
            out.push_back({row.other, row.stand_in, row.told});
        }
    }
    return out;
}

const std::vector<Thps1Set>& thps1_sets() {
    static const std::vector<Thps1Set> kSets = [] {
        struct Special {
            std::uint16_t first, second, button;
            const char* trick;
        };
        struct Row {
            std::string_view skater;
            int flips;   // which three flips are on Up Right, Down Right and Down Left
            std::vector<Special> specials;
        };
        const std::vector<Row> rows = {
            {"Tony Hawk", 0, {{kRight, kDown, kGrab, "the 900"}, {kRight, kRight, kGrab, "kickflip mctwist"}, {kLeft, kLeft, kFlip, "540 board varial"}, {kDown, kRight, kFlip, "360 flip to mute"}}},
            {"Bob Burnquist", 3, {{kUp, kDown, kGrab, "backflip"}, {kRight, kRight, kGrind, "one footed smith"}, {kLeft, kUp, kGrind, "burntwist"}}},
            {"Kareem Campbell", 1, {{kDown, kUp, kGrab, "frontflip"}, {kUp, kDown, kGrind, "casper slide"}, {kLeft, kRight, kFlip, "kickflip underflip"}}},
            {"Rune Glifberg", 3, {{kRight, kRight, kGrab, "kickflip mctwist"}, {kLeft, kRight, kGrab, "christ air"}, {kUp, kDown, kFlip, "front-back kickflip"}}},
            {"Bucky Lasek", 0, {{kRight, kRight, kGrab, "kickflip mctwist"}, {kLeft, kRight, kGrab, "fingerflip airwalk"}, {kDown, kUp, kFlip, "varial heelflip judo"}}},
            {"Chad Muska", 1, {{kDown, kUp, kGrab, "frontflip"}, {kRight, kDown, kGrind, "one foot 5-0 thumpin"}, {kRight, kRight, kFlip, "360 shove it rewind"}}},
            {"Andrew Reynolds", 1, {{kUp, kDown, kGrab, "backflip"}, {kDown, kDown, kGrind, "heelflip to bluntslide"}, {kLeft, kLeft, kFlip, "triple kickflip"}}},
            {"Geoff Rowley", 1, {{kUp, kDown, kGrab, "backflip"}, {kRight, kDown, kFlip, "double hardflip"}, {kLeft, kRight, kGrind, "darkslide"}}},
            {"Elissa Steamer", 1, {{kUp, kDown, kGrab, "backflip"}, {kLeft, kLeft, kGrind, "primo grind"}, {kLeft, kDown, kGrab, "judo madonna"}}},
            {"Jamie Thomas", 1, {{kDown, kUp, kGrab, "frontflip"}, {kUp, kUp, kGrind, "one footed nosegrind"}, {kLeft, kDown, kFlip, "540 flip"}}},
            {"Officer Dick", 2, {{kDown, kUp, kGrab, "yeeeehaw frontflip"}, {kLeft, kLeft, kGrab, "assume the position"}, {kLeft, kRight, kGrind, "neckbreak grind"}}},
            {"Private Carrera", 2, {{kLeft, kDown, kGrab, "somi spin"}, {kLeft, kUp, kGrind, "ho-ho ho"}, {kRight, kLeft, kFlip, "the well hardflip"}}},
        };
        static constexpr std::array<std::array<const char*, 3>, 4> kFlips = {{{"finger flip", "front foot impossible", "varial"}, {"hardflip", "360 flip", "sex change"},
                                                                              {"varial", "front foot impossible", "sex change"}, {"finger flip", "360 flip", "varial"}}};
        std::vector<Thps1Set> out;
        for (const Row& row : rows) {
            Thps1Set set{row.skater, {}};
            const auto put = [&](std::uint16_t direction, std::uint16_t button, const char* trick) { set.stream.push_back({{direction, button}, trick, false}); };
            put(kUp, kFlip, "360 shove it");
            put(kDown, kFlip, "impossible");
            put(kLeft, kFlip, "kickflip");
            put(kRight, kFlip, "heelflip");
            put(kUpLeft, kFlip, "kickflip to indy");
            const auto& flips = kFlips[static_cast<std::size_t>(row.flips)];
            put(kUpRight, kFlip, flips[0]);
            put(kDownRight, kFlip, flips[1]);
            put(kDownLeft, kFlip, flips[2]);
            put(kUp, kGrab, "japan air");
            put(kDown, kGrab, "tailgrab");
            put(kLeft, kGrab, "method");
            put(kRight, kGrab, "indy nosebone");
            put(kUpLeft, kGrab, "madonna");
            put(kDownLeft, kGrab, "stalefish");
            put(kUpRight, kGrab, "rocket air");
            put(kDownRight, kGrab, "benihana");
            for (const Special& s : row.specials) {
                set.stream.push_back({{s.first, s.second, s.button}, s.trick, true});
            }
            out.push_back(std::move(set));
        }
        return out;
    }();
    return kSets;
}

}  // namespace opentony::runtime::trick_list
