// One trick list (plans PSXAssets.md A6; docs/launcher/trick-sets.md "Imported tricks"): THPS2's TRICKS.BIN and SK2ANIM.PSX with the tricks and animations it lacks
// behind its own: THPS1's (trick_list_thps1.hpp), and the THPS3 and THPS4 discs'. Made in memory from what is imported at that moment, by the launcher (its editor) and the game (its files), so that
// nothing on disk can be stale; both get the same list from the same files, and `hash` says whether they did. Not retail: without an imported trick in the player's
// set the game reads its own two files.
//
// THPS2's part is kept byte for byte: every record keeps its index, every script and animation its place. Behind it: a header, the list of all tricks (section 5
// moved there) and the new scripts, whose addresses are above 0x7fff: retail reads offsets as signed words, so a merged file is read with unsigned ones
// (trick_image_merged, trick_database.hpp).
//
// The discs' files are untrusted: every script is walked command by command within the file, its branches, its animation and sound numbers and its loops checked,
// every animation's packed frames read to their end. A file with anything wrong in it gives no trick at all.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace opentony::runtime::trick_list {

using Bytes = std::vector<std::uint8_t>;

// ---- animations: SK2ANIM.PSX's packed form (re/evidence/functions/animation.md) ----
constexpr std::size_t kParts = 19;
constexpr std::size_t kBaseAnimations = 218;   // THPS2's; an added animation's number is this or above
// frames[frame][part]: three angles (4096 a turn), three offsets from the parent part
using Frame = std::array<std::array<std::int16_t, 6>, kParts>;
struct Animation {
    int frames = 0;
    Bytes data;   // the 19 x 6 packed channels
    friend bool operator==(const Animation&, const Animation&) = default;
};
struct Bank {
    std::vector<Animation> animations;
};
// Reads a bank, each animation cut to the bytes its frames take. False with a reason when anything in it does not fit
bool read_bank(std::span<const std::uint8_t> file, Bank& bank, std::string& error);
// The file with `added` behind its own animations; empty when the file has no animation table
Bytes append_animations(std::span<const std::uint8_t> file, const std::vector<Animation>& added);
// Decodes to frames (empty: damaged), and packs frames (THPS1's animations, once their parts and joints are THPS2's)
std::vector<Frame> decode(const Animation& animation);
Animation encode(const std::vector<Frame>& frames);

// ---- the list ----
struct Source {
    int game = 0;   // 3, 4
    Bytes tricks;   // tricks\tricks.bin
    Bytes bank;     // tricks\sk2anim.psx
};
// A trick on no disc in this form (THPS1's, trick_list_thps1.hpp): THPS2's own trick `model` copied under another name, with its points, and with its animations and
// frames swapped. Left out without a word when a trick of that name is in the list already
struct Extra {
    int game = 1;
    std::string name;    // as the game shows it
    std::string model;   // THPS2's trick, by the database's name
    int points = 0;      // of every score command, in the proportion of the model's (0: the model's own)
    std::vector<std::pair<int, Animation>> swap;   // THPS2's animation number, what plays instead
    struct Number {
        std::uint8_t command = 0;   // 0x01: an animation; 0x09, 0x0d, 0x18: a frame
        int was = 0, now = 0;       // the command's first operand
    };
    std::vector<Number> numbers;         // commands of the script with another number of THPS2's own
    std::vector<std::string> also;       // other names it may be in the list under (the database's)
};
struct Added {
    std::string name;   // the database's
    int game = 0;
};
struct Merged {
    Bytes tricks;                   // empty: no list
    Bytes bank;
    std::size_t base_count = 0;     // THPS2's tricks, before the added ones
    std::vector<int> games;         // the sources that are in it, one with something wrong is not
    std::vector<Added> added;       // in the records' order: record base_count + k
    std::uint32_t hash = 0;
    std::vector<std::array<int, 3>> animations;   // {game, its number, the merged number} of every animation added from a disc
    // The number a disc's animation has in the merged bank: THPS2's own where it is the same one, -1 when it was not brought (kMoveAnimations)
    [[nodiscard]] int animation(int game, int number) const;
};
// Animations brought though no trick plays them: the moves' (THPS4's nose pivot and pivot, in the order of moves.hpp's Animation; registered through
// HostOptions::extra_animations). Without THPS4's disc the two are made of THPS2's own manual poses, turned round, under the same numbers
constexpr std::array<std::array<int, 2>, 2> kMoveAnimations = {{{4, 0xe3}, {4, 0xe4}}};

// Empty `tricks` with a reason in `error` when the base files are not the PC game's or no source gives anything; a source with something wrong is left out, also said
Merged merge(const Bytes& base_tricks, const Bytes& base_bank, const std::vector<Source>& sources, const std::vector<Extra>& extras, std::string& error);
// The sources of an import folder ("Data/Imported"), in the order both sides use; `read` gives a file's bytes ("THPS3/tricks/tricks.bin"), empty for none
std::vector<Source> read_sources(const std::function<Bytes(const std::string&)>& read);

// The database's name in the merged list of a trick a disc calls `name` (lower case): THPS3 and THPS4 renamed three of THPS2's and pad some names
[[nodiscard]] std::string merged_name(std::string_view name);
// The tricks a disc's skaters start with (section 0 of its TRICKS.BIN: a stream a character, in the order of the roster in its exe), by the merged list's names.
// Characters a file does not have are empty; a damaged file gives none at all
struct Binding {
    std::vector<std::uint16_t> buttons;   // the recogniser's codes, as in the combination tables (trick_combo_tables.cpp)
    std::string trick;
    bool special = false;
};
[[nodiscard]] std::vector<std::vector<Binding>> key_streams(const Bytes& tricks, std::size_t characters);
// THPS2's number of a THPS3 or THPS4 animation (their first 226 are the same), -1 for none
[[nodiscard]] int base_animation(int number) noexcept;

}  // namespace opentony::runtime::trick_list
