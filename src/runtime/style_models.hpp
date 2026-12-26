// The styles of the other games on THPS2's skaters (plans PSXAssets.md A4): a style named by game and model ("thps3:hawk2"), which skater has which, and the part
// list's rewriting. Header only: the launcher lists the styles, the game serves the chosen model in place of the row's (hooks/kits/standalone_style.cpp).
//
// A model is "<model>.psx" with its parts' names in "<model>.psh". THPS1's are in THPS2's own ALL.PKR; THPS3's and THPS4's are the disc's (Data\Imported\THPS<n>\skaters).
// All have THPS2's 19 parts in an order of their own; the engine lines them up with the animation bank by the names in the .psh.
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "wide_face.hpp"

namespace opentony::runtime::styles {

struct Ref {
    int game = 0;        // 0: none; 1, 3, 4
    std::string model;   // the file's name without ".psx", lower case
    explicit operator bool() const { return game != 0; }
    bool operator==(const Ref&) const = default;
};

// "thps3:hawk2"; anything else is no ref
[[nodiscard]] inline Ref parse(std::string_view text) {
    if (text.size() < 7 || text.size() > 14 || text.substr(0, 4) != "thps" || text[5] != ':' || (text[4] != '1' && text[4] != '3' && text[4] != '4')) {
        return {};
    }
    const std::string_view model = text.substr(6);
    if (!std::all_of(model.begin(), model.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; })) {
        return {};
    }
    return {text[4] - '0', std::string(model)};
}
[[nodiscard]] inline std::string format(const Ref& ref) { return ref ? "thps" + std::to_string(ref.game) + ":" + ref.model : std::string(); }

// The styles THPS2 does not have, by skater row, in the lists' order. A style is its own skater's only (the person, 2026-12-22): every reader asks find(row, ref), and
// another skater's model is no style. The discs' other B styles are THPS2's B files again, or THPS3's on THPS4's disc; Steamer's
// THPS3 B is her A; Tony's differs from his A in the board's picture alone, which the deck replaces. (THPS1's RASTA, whom no game lists, has no hierarchy and is left out.)
struct Entry {
    int row;             // the skater's number: THPS2's row (thpsource2::kSkaterNames), or a new skater's (new_skaters.hpp)
    int game;
    const char* model;
    char letter;         // the style's letter in its own game
};
inline constexpr std::array<Entry, 46> kStyles{{
    {0, 1, "hawk", 'A'},     {0, 3, "hawk2", 'A'},   {0, 4, "hawk2", 'A'},
    {1, 1, "burnq", 'A'},    {1, 4, "burnq2", 'A'},
    {2, 3, "cab", 'A'},      {2, 4, "cab", 'A'},
    {3, 1, "campb", 'A'},    {3, 3, "campb2", 'A'},  {3, 3, "campb2b", 'B'}, {3, 4, "campb2", 'A'},
    {4, 1, "glif", 'A'},     {4, 3, "glif2", 'A'},   {4, 3, "glif2b", 'B'},  {4, 4, "glif2", 'A'},
    {5, 3, "koston", 'A'},   {5, 4, "koston", 'A'},
    {6, 1, "lasek", 'A'},    {6, 3, "lasek2", 'A'},  {6, 4, "lasek2", 'A'},
    {7, 3, "mullen", 'A'},   {7, 4, "mullen", 'A'},
    {8, 1, "muska", 'A'},    {8, 3, "muska2", 'A'},  {8, 4, "muska2", 'A'},
    {9, 1, "rynld", 'A'},    {9, 3, "rynld2", 'A'},  {9, 4, "rynld2", 'A'},
    {10, 1, "rowley", 'A'},  {10, 3, "rowley2", 'A'}, {10, 4, "rowley2", 'A'},
    {11, 1, "steamr", 'A'},  {11, 3, "steam2", 'A'}, {11, 4, "steam2", 'A'},
    {12, 1, "thomas", 'A'},  {12, 3, "thomas2", 'A'}, {12, 4, "thomas2", 'A'},
    {17, 1, "fatcop", 'A'},  {17, 3, "secret1", 'A'}, {18, 1, "skater", 'A'},
    // the new skaters (new_skaters.hpp), who have no THPS2 style: the first there is the one worn when none is named. Left out: THPS3's Officer Dick B, his A again
    // but for a few bytes, and "secret2b" on both discs, THPS2's Private Carrera
    {20, 3, "bam", 'A'},     {20, 4, "bam", 'A'},
    {21, 3, "secret2", 'A'},
    {22, 4, "secret1", 'A'}, {22, 4, "secret1b", 'B'},
    {23, 4, "secret2", 'A'},
}};

[[nodiscard]] inline const Entry* find(int row, const Ref& ref) {
    for (const Entry& e : kStyles) {
        if (e.row == row && e.game == ref.game && ref.model == e.model) {
            return &e;
        }
    }
    return nullptr;
}
[[nodiscard]] inline Ref ref_of(const Entry& e) { return {e.game, e.model}; }
[[nodiscard]] inline std::string label(const Entry& e) { return "THPS" + std::to_string(e.game) + " " + e.letter; }

// The parts' names of a .psh, in the file's order (part k is model k): the text after "PART_" without the skater's name, lower case ("right_thigh")
[[nodiscard]] inline std::vector<std::string> part_names(std::string_view psh) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < psh.size();) {
        const std::size_t end = std::min(psh.find('\n', at), psh.size());
        const std::string_view line = psh.substr(at, end - at);
        at = end + 1;
        const std::size_t part = line.find("PART_");
        if (line.substr(0, 8) != "#define " || part == std::string_view::npos) {
            continue;
        }
        std::string name(line.substr(part + 5, line.find_first_of(" \t", part) - part - 5));
        for (char& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        const std::size_t skater = name.find('_');
        out.push_back(skater == std::string::npos ? name : name.substr(skater + 1));
    }
    return out;
}

// A .psh for `model` with those parts: the engine takes the lines that have "<model>part_<any>_<part>" (0x004b4940)
[[nodiscard]] inline std::string write_parts(std::string_view model, const std::vector<std::string>& parts) {
    std::string upper(model), out;
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    for (std::size_t k = 0; k < parts.size(); ++k) {
        out += "#define " + upper + "PART_X_" + parts[k] + "\t\t\t" + std::to_string(k) + "\n";
    }
    return out + "\n";
}

// ---- THPS1's models on THPS2's animations ----
// Every THPS2, THPS3 and THPS4 skater stands on one skeleton (kJoints: the animation bank's, in the standing pose the files are in). THPS1's stand in the same pose,
// but most of their parts hang from another point (all of a leg from the shoulder's height), which THPS1's own animations allow for. So each part's vertices are moved to hang
// from the joint; the few parts whose point is a joint already (within kNear) stay. Also the .psh names of some are wrong (Hawk's chest and stomach, Glifberg's and Rowley's
// legs), so limbs and trunk are named by where they are. Muska: his boombox goes with the right hand, and both his wheel pairs are one part (no front_wheel).
struct Joint {
    const char* part;
    int x, y, z;
};
inline constexpr std::array<Joint, 19> kJoints{{
    {"pelvis", 0, -84, 2},       {"right_thigh", -12, -76, -6}, {"right_shoe", -12, 17, 0},    {"right_shin", -13, -31, 0},  {"left_thigh", 12, -76, -6},
    {"left_shoe", 12, 17, 0},    {"left_shin", 12, -31, 0},     {"stomach", 0, -99, 5},        {"chest", 0, -115, 5},        {"left_hand", 23, -69, 6},
    {"left_forearm", 24, -104, 5}, {"left_bicep", 23, -140, 9}, {"right_hand", -23, -69, 6},   {"right_forearm", -25, -104, 5}, {"right_bicep", -24, -140, 9},
    {"head", 0, -156, 5},        {"board", 0, 21, 0},           {"front_wheel", -1, 21, -30},  {"back_wheel", -1, 21, 33},
}};
// Steamer's and Private Carrera's THPS1 bodies are shorter: their joints' heights where they are not kJoints' (from their meshes)
inline constexpr std::array<Joint, 12> kShortJoints{{
    {"right_thigh", -12, -70, -6}, {"left_thigh", 12, -70, -6}, {"right_shin", -13, -26, 0},   {"left_shin", 12, -26, 0},    {"right_shoe", -12, 22, 0},
    {"left_shoe", 12, 22, 0},      {"chest", 0, -97, 5},        {"left_forearm", 24, -92, 5},  {"right_forearm", -25, -92, 5}, {"left_bicep", 23, -127, 9},
    {"right_bicep", -24, -127, 9}, {"head", 0, -128, 3},
}};

// `model` (a THPS1 skater's .psx) and its part names, made to fit; false and untouched when it is not such a file
[[nodiscard]] inline bool fit_thps1(std::vector<std::uint8_t>& model, std::vector<std::string>& parts) {
    constexpr std::size_t kParts = 19, kObjects = 12, kObjectSize = 36, kNear = 9;
    const auto u16 = [&](std::size_t at) { return static_cast<std::uint32_t>(model[at] | model[at + 1] << 8); };
    const auto s16 = [&](std::size_t at) { return static_cast<int>(static_cast<std::int16_t>(u16(at))); };
    const auto s32 = [&](std::size_t at) { return static_cast<std::int32_t>(u16(at) | u16(at + 2) << 16); };
    const std::size_t table = kObjects + kParts * kObjectSize;   // the model count, then an offset a model
    if (parts.size() != kParts || model.size() < table + 4 + 4 * kParts || u16(0) != 4 || s32(8) != static_cast<int>(kParts) || s32(table) != static_cast<int>(kParts)) {
        return false;
    }
    struct Part {
        std::size_t vertices = 0, count = 0, bounds = 0;
        int at[3] = {};             // where it hangs, 1/16 of the joints' unit as the vertices
        int low = 0, high = 0, side = 0;   // its own vertices in the pose: y range, the sum of x
    };
    std::array<Part, kParts> found{};
    for (std::size_t k = 0; k < kParts; ++k) {
        Part& p = found[k];
        const std::size_t at = static_cast<std::uint32_t>(s32(table + 4 + 4 * k));
        if (at > model.size() - 28 || model.size() - 28 - at < 8 * static_cast<std::size_t>(u16(at + 2))) {
            return false;
        }
        p.count = u16(at + 2);
        p.bounds = at + 12;
        p.vertices = at + 28;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            p.at[axis] = s32(kObjects + k * kObjectSize + 4 + 4 * axis) / 256;
        }
        bool any = false;
        for (std::size_t v = p.vertices; v < p.vertices + 8 * p.count; v += 8) {
            if ((model[v + 6] & 2) == 0) {   // (2: a vertex of a neighbour, by its number)
                const int y = p.at[1] + s16(v + 2);
                p.low = any ? std::min(p.low, y) : y;
                p.high = any ? std::max(p.high, y) : y;
                p.side += p.at[0] + s16(v);
                any = true;
            }
        }
    }
    // limbs by side (left is +x) and height, the trunk by height, from the top down
    const auto name_by_height = [&](const std::vector<std::string>& group, const std::vector<const char*>& names) {
        std::vector<std::size_t> ks;
        for (std::size_t k = 0; k < kParts; ++k) {
            if (std::find(group.begin(), group.end(), parts[k]) != group.end()) {
                ks.push_back(k);
            }
        }
        std::stable_sort(ks.begin(), ks.end(), [&](std::size_t a, std::size_t b) { return found[a].low + found[a].high < found[b].low + found[b].high; });
        if (names.size() == ks.size()) {
            for (std::size_t n = 0; n < ks.size(); ++n) {
                parts[ks[n]] = names[n];
            }
        }
    };
    for (const auto& limb : {std::array<const char*, 3>{"thigh", "shin", "shoe"}, std::array<const char*, 3>{"bicep", "forearm", "hand"}}) {
        for (std::size_t k = 0; k < kParts; ++k) {   // the side first
            for (const char* piece : limb) {
                if (parts[k] == std::string("left_") + piece || parts[k] == std::string("right_") + piece) {
                    parts[k] = std::string(found[k].side > 0 ? "left_" : "right_") + piece;
                    break;
                }
            }
        }
        for (const char* side : {"left_", "right_"}) {
            std::vector<std::string> names;
            std::vector<const char*> order;
            for (const char* piece : limb) {
                names.push_back(side + std::string(piece));
            }
            for (const std::string& name : names) {
                order.push_back(name.c_str());
            }
            const std::vector<std::string> group = names;
            name_by_height(group, order);
        }
    }
    name_by_height({"chest", "stomach"}, {"chest", "stomach"});
    std::size_t hand = kParts, head = kParts;
    for (std::size_t k = 0; k < kParts; ++k) {
        hand = parts[k] == "right_hand" ? k : hand;
        head = parts[k] == "head" ? k : head;
    }
    if (hand == kParts || head == kParts) {
        return false;
    }
    const bool is_short = found[head].at[1] > -140 * 16;
    for (std::size_t k = 0; k < kParts; ++k) {
        const Part& p = found[k];
        int move[3] = {};
        if (parts[k] == "boombox") {
            parts[k] = "right_hand";
            for (int axis = 0; axis < 3; ++axis) {
                move[axis] = p.at[axis] - found[hand].at[axis];
            }
        } else {
            const auto named = [&](const Joint& j) { return parts[k] == j.part; };
            const auto usual = std::find_if(kJoints.begin(), kJoints.end(), named);
            if (usual == kJoints.end()) {
                return false;
            }
            const auto own = std::find_if(kShortJoints.begin(), kShortJoints.end(), named);
            const Joint& joint = is_short && own != kShortJoints.end() ? *own : *usual;
            const int to[3] = {joint.x * 16, joint.y * 16, joint.z * 16};
            bool near = is_short && parts[k] != "back_wheel" && own == kShortJoints.end();
            near = near || (std::abs(p.at[0] - to[0]) <= static_cast<int>(kNear) * 16 && std::abs(p.at[1] - to[1]) <= static_cast<int>(kNear) * 16 &&
                            std::abs(p.at[2] - to[2]) <= static_cast<int>(kNear) * 16);
            for (int axis = 0; axis < 3 && !near; ++axis) {
                move[axis] = p.at[axis] - to[axis];
            }
        }
        const auto shift = [&](std::size_t at, int by) {
            const auto v = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::clamp(s16(at) + by, -32768, 32767)));
            model[at] = static_cast<std::uint8_t>(v & 0xff);
            model[at + 1] = static_cast<std::uint8_t>(v >> 8);
        };
        for (std::size_t v = p.vertices; v < p.vertices + 8 * p.count; v += 8) {
            for (std::size_t axis = 0; axis < 3 && (model[v + 6] & 2) == 0; ++axis) {
                shift(v + 2 * axis, move[axis]);
            }
        }
        for (std::size_t axis = 0; axis < 3; ++axis) {   // the box: the largest and smallest of each axis
            shift(p.bounds + 4 * axis, move[axis] / 16);
            shift(p.bounds + 4 * axis + 2, move[axis] / 16);
        }
    }
    return true;
}

// ---- the same skaters from THPS1's Dreamcast disc (plans dreamcastTHPS1.md D5) ----
// Their parts hang from the joints already (the lower skaters' from their own, as in THPS1), so nothing is moved but Muska's boombox, which goes to his right hand. The board's underside shows
// its picture the other way up from THPS2's models and so mirrored, though the pictures are the same way up (b_*.pvr, s2g*.bmp): it is turned, for the deck put on it. The disc has no
// .psh and the parts have an order of their own: `parts` is made from where each hangs. False, with nothing changed, for a model that does not stand like a skater
[[nodiscard]] inline bool fit_dreamcast(std::vector<std::uint8_t>& model, std::vector<std::string>& parts) {
    constexpr std::size_t kParts = 19, kObjects = 12, kObjectSize = 36, kTable = kObjects + kParts * kObjectSize;
    const auto u16 = [&](std::size_t at) { return static_cast<std::uint32_t>(model[at] | model[at + 1] << 8); };
    const auto s32 = [&](std::size_t at) { return static_cast<std::int32_t>(u16(at) | u16(at + 2) << 16); };
    if (model.size() < kTable + 4 + 4 * kParts || u16(0) != 4 || s32(8) != static_cast<int>(kParts) || s32(kTable) != static_cast<int>(kParts)) {
        return false;
    }
    struct Place {
        std::size_t part = 0;
        int x = 0, y = 0, z = 0;
    };
    std::vector<Place> middle, left, right;
    std::vector<std::string> names(kParts);
    int boards = 0, wheels = 0;
    for (std::size_t k = 0; k < kParts; ++k) {
        const std::size_t at = kObjects + k * kObjectSize + 4;
        const Place p{k, s32(at) / 4096, s32(at + 4) / 4096, s32(at + 8) / 4096};
        if (std::abs(p.x) > 5) {
            (p.x > 0 ? left : right).push_back(p);   // (left is +x)
        } else if (p.y < 0) {
            middle.push_back(p);
        } else if (std::abs(p.z) < 10) {
            names[k] = "board";
            ++boards;
        } else {
            names[k] = p.z < 0 ? "front_wheel" : "back_wheel";
            ++wheels;
        }
    }
    const auto higher = [](const Place& a, const Place& b) { return a.y < b.y; };
    std::sort(middle.begin(), middle.end(), higher);
    std::size_t boombox = kParts;
    if (right.size() == 7) {   // it hangs beside the hand, behind it
        const auto it = std::min_element(right.begin(), right.end(), [](const Place& a, const Place& b) { return (a.x > -20 ? 1000 : a.z) < (b.x > -20 ? 1000 : b.z); });
        boombox = it->part;
        right.erase(it);
    }
    if (middle.size() != 4 || left.size() != 6 || right.size() != 6 || boards != 1 || wheels != (boombox == kParts ? 2 : 1)) {
        return false;
    }
    constexpr std::array<const char*, 4> kTrunk{"head", "chest", "stomach", "pelvis"};
    for (std::size_t n = 0; n < kTrunk.size(); ++n) {
        names[middle[n].part] = kTrunk[n];
    }
    std::size_t hand = kParts;
    for (auto* side : {&left, &right}) {
        std::sort(side->begin(), side->end(), higher);
        if (std::abs((*side)[2].x) > std::abs((*side)[3].x)) {   // the hand and the thigh hang about as high; the hand further out
            std::swap((*side)[2], (*side)[3]);
        }
        constexpr std::array<const char*, 6> kLimbs{"bicep", "forearm", "thigh", "hand", "shin", "shoe"};
        for (std::size_t n = 0; n < kLimbs.size(); ++n) {
            names[(*side)[n].part] = std::string(side == &left ? "left_" : "right_") + kLimbs[n];
        }
        hand = (*side)[3].part;
    }
    // the board's own texture is its first face's (what the game puts the deck in: PsxSpool::select_material_for_model); the grip's is another
    std::vector<std::size_t> underside;
    for (std::size_t k = 0; k < kParts; ++k) {
        const std::size_t at = static_cast<std::uint32_t>(s32(kTable + 4 + 4 * k));
        if (names[k] != "board") {
            continue;
        }
        if (at > model.size() - 28) {
            return false;
        }
        std::size_t face = at + 28 + 8 * (static_cast<std::size_t>(u16(at + 2)) + u16(at + 4));
        std::int32_t picture = -1;
        for (std::size_t n = u16(at + 6); n != 0; --n) {
            if (face + 16 > model.size() || u16(face + 2) < 16 || u16(face + 2) > model.size() - face) {
                return false;
            }
            if ((u16(face) & wide_face::kFlag) != 0 && u16(face + 2) >= wide_face::kBytes) {
                picture = picture < 0 ? s32(face + 16) : picture;
                if (s32(face + 16) == picture) {
                    underside.push_back(face);
                }
            }
            face += u16(face + 2);
        }
    }
    if (boombox != kParts) {
        const std::size_t from = kObjects + boombox * kObjectSize + 4, to = kObjects + hand * kObjectSize + 4;
        const std::size_t at = static_cast<std::uint32_t>(s32(kTable + 4 + 4 * boombox));
        if (at > model.size() - 28 || model.size() - 28 - at < 8 * static_cast<std::size_t>(u16(at + 2))) {
            return false;
        }
        const std::size_t count = u16(at + 2);
        const auto shift = [&](std::size_t place, int by) {
            const auto v = static_cast<std::uint16_t>(std::clamp(static_cast<int>(static_cast<std::int16_t>(u16(place))) + by, -32768, 32767));
            model[place] = static_cast<std::uint8_t>(v & 0xff);
            model[place + 1] = static_cast<std::uint8_t>(v >> 8);
        };
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const int move = s32(from + 4 * axis) / 256 - s32(to + 4 * axis) / 256;   // 1/16 of the joints' unit
            for (std::size_t v = at + 28; v < at + 28 + 8 * count; v += 8) {
                if ((model[v + 6] & 2) == 0) {
                    shift(v + 2 * axis, move);
                }
            }
            shift(at + 12 + 4 * axis, move / 16);
            shift(at + 14 + 4 * axis, move / 16);
        }
        std::copy_n(model.begin() + static_cast<std::ptrdiff_t>(to), 12, model.begin() + static_cast<std::ptrdiff_t>(from));
        names[boombox] = "right_hand";
    }
    for (const std::size_t face : underside) {
        for (std::size_t c = 0; c < 4; ++c) {
            const std::size_t at = face + wide_face::kPairs + 2 + 4 * c;
            const std::uint32_t v = wide_face::kRepeat - std::min(u16(at), wide_face::kRepeat);
            model[at] = static_cast<std::uint8_t>(v & 0xff);
            model[at + 1] = static_cast<std::uint8_t>(v >> 8);
            model[face + 0x15 + 2 * c] = static_cast<std::uint8_t>(255 - model[face + 0x15 + 2 * c]);   // (the disc's is 256 tall)
        }
    }
    parts = std::move(names);
    return true;
}

// Hawk's and Reynolds's Dreamcast bodies are taller than kJoints: on THPS2's animations the head sank into the collar and the shoulders sat low and far back. Their head and arms are
// moved to where they are against the chest in the file. Done where a model is read, not at the import, so an import made before has it too; once a model only. The others are untouched
inline void raise_dreamcast(std::vector<std::uint8_t>& model, const std::vector<std::string>& parts) {
    constexpr std::size_t kParts = 19, kObjects = 12, kObjectSize = 36, kTable = kObjects + kParts * kObjectSize;
    const auto u16 = [&](std::size_t at) { return static_cast<std::uint32_t>(model[at] | model[at + 1] << 8); };
    const auto s32 = [&](std::size_t at) { return static_cast<std::int32_t>(u16(at) | u16(at + 2) << 16); };
    if (parts.size() != kParts || model.size() < kTable + 4 + 4 * kParts || u16(0) != 4 || s32(8) != static_cast<int>(kParts) || s32(kTable) != static_cast<int>(kParts)) {
        return;
    }
    const auto place = [&](std::size_t k, std::size_t axis) { return s32(kObjects + k * kObjectSize + 4 + 4 * axis) / 256; };   // 1/16 of the joints' unit
    const auto part_of = [&](std::string_view name) { return static_cast<std::size_t>(std::find(parts.begin(), parts.end(), name) - parts.begin()); };
    const auto joint_of = [](std::string_view name) { return std::find_if(kJoints.begin(), kJoints.end(), [&](const Joint& j) { return name == j.part; }); };
    const std::size_t chest = part_of("chest"), shoulder = part_of("left_bicep");
    if (chest == kParts || shoulder == kParts || place(shoulder, 1) > -146 * 16) {
        return;
    }
    const Joint& trunk = *joint_of("chest");
    for (const char* name : {"head", "left_bicep", "right_bicep", "left_forearm", "right_forearm", "left_hand", "right_hand"}) {
        const std::size_t k = part_of(name);
        if (k == kParts) {
            continue;
        }
        const std::size_t at = static_cast<std::uint32_t>(s32(kTable + 4 + 4 * k));
        if (at > model.size() - 28 || model.size() - 28 - at < 8 * static_cast<std::size_t>(u16(at + 2))) {
            continue;
        }
        const Joint& joint = *joint_of(name);
        const int usual[3] = {joint.x - trunk.x, joint.y - trunk.y, joint.z - trunk.z};
        const auto shift = [&](std::size_t to, int by) {
            const auto v = static_cast<std::uint16_t>(std::clamp(static_cast<int>(static_cast<std::int16_t>(u16(to))) + by, -32768, 32767));
            model[to] = static_cast<std::uint8_t>(v & 0xff);
            model[to + 1] = static_cast<std::uint8_t>(v >> 8);
        };
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const int move = place(k, axis) - place(chest, axis) - usual[axis] * 16;
            for (std::size_t v = at + 28; v < at + 28 + 8 * static_cast<std::size_t>(u16(at + 2)); v += 8) {
                if ((model[v + 6] & 2) == 0) {   // (2: a vertex of a neighbour, by its number)
                    shift(v + 2 * axis, move);
                }
            }
            shift(at + 12 + 4 * axis, move / 16);
            shift(at + 14 + 4 * axis, move / 16);
        }
    }
}

}  // namespace opentony::runtime::styles
