// THPSource2 launcher: the Quick Start's trick sets (docs/LAUNCHER.md, "Trick sets"). The game's Edit Tricks screen is not reachable from a quick start (it is a
// career and skater-select screen), so the launcher keeps named sets of its own: the trick on every button combination and the five specials, as the game's
// binding block holds them (re/evidence/functions/trick-database-runtime.md). A quick start with a set chosen hands the block to the game (OT_QUICK_TRICKS), which
// writes it into every skater's career record before the level builds its trick table; PLAY never passes it.
//
// The tricks, the combinations and each skater's own set come from the player's TRICKS.BIN through the runtime's trick database (src/runtime/trick_database.hpp),
// so the launcher and the game agree on every index.
#pragma once

#include "ini.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace opentony::runtime::trick_list {
struct Binding;
}

namespace thpsource2 {

// The pages, in the editor's order. The game's own menu has Flip tricks, Grab tricks, Lip tricks and Specials; Grinds (its page 8: Up, Up and Down, Down with Grind)
// is in the game's tables and its menu's labels but not in its category list, so every skater keeps the two it starts with there unless a set changes them.
enum class TrickPage { Flip = 0, Grab, Lip, Grind, Special };
constexpr std::size_t kTrickPageCount = 5;
extern const std::array<const char*, kTrickPageCount> kTrickPageNames;   // "Flip tricks", "Grab tricks", "Lip tricks", "Grinds", "Specials"

constexpr std::size_t kTrickCombos = 30;       // the ordinary combinations (the executable's table at 0x00540cb8)
constexpr std::size_t kSpecialCombos = 36;     // the special combinations (0x00540e30)
constexpr std::size_t kSpecialSlots = 5;       // a skater holds at most five specials
constexpr std::size_t kTrickBlockSize = 0x35;  // the binding block: 43 ordinary slots (30 used), 5 special records, 5 special combinations

// The kinds a trick is listed under (a special's kind is the kind of trick it is)
enum class TrickKind { Flip = 0, Grab, Lip, Grind, Manual };
constexpr std::size_t kTrickKindCount = 5;
extern const std::array<const char*, kTrickKindCount> kTrickKindNames;   // "Flip tricks", "Grab tricks", "Lip tricks", "Grinds", "Manuals"

struct TrickInfo {
    std::string name;      // the database's (lower case, as the game keeps it): the name a set stores
    std::string label;     // for the screen: "Kickflip to Indy", "The 900"
    std::uint16_t flags = 0;
    TrickKind kind = TrickKind::Flip;
    bool special = false;
    int game = 2;          // the game it is from: 1, 3 or 4 for one THPS2 lacks (runtime/trick_list.hpp)
    int points = 0;        // the trick's base score: its script's first score command (0x0a, the word the trick goes on the stack with); 0 when it has none
};

struct TrickCombo {
    std::string key;       // the name a set stores: "Up+Flip", "Up,Up+Grind", "Right,Down+Grab"
    std::string label;     // "Up + Flip", "Up, Up + Grind", "Right, Down + Grab"
    TrickPage page = TrickPage::Flip;   // the ordinary combination's page (Special for a special combination)
    int button = 0;        // the last button: 9 Grab, 10 Flip, 12 Grind
};

// The combinations, from the executable's two tables (src/runtime/trick_combo_tables.cpp), in the tables' order: the index is the game's
const std::array<TrickCombo, kTrickCombos>& trick_combos();
const std::array<TrickCombo, kSpecialCombos>& special_trick_combos();
int find_trick_combo(std::string_view key);     // an ordinary combination, -1 if none (the key without regard to case)
int find_special_combo(std::string_view key);   // -1 if none

// One set: a trick name (or "") for each ordinary combination, in the table's order, and up to five specials, each a special combination and a trick
struct TrickSet {
    std::string name;
    std::array<std::string, kTrickCombos> combos;
    struct Special {
        std::string combo;   // TrickCombo::key of a special combination, "" an empty slot
        std::string trick;
        bool operator==(const Special&) const = default;
    };
    std::array<Special, kSpecialSlots> specials;
    // the editor's locks: a locked row or special slot is kept by Shuffle, Clear and "Use their tricks", and its dropdowns are greyed until it is unlocked
    std::array<bool, kTrickCombos> combo_locked{};
    std::array<bool, kSpecialSlots> special_locked{};
    bool operator==(const TrickSet&) const = default;
};

// The tricks edited in Classic Mode, read from its career saves (Edit Tricks' "Load from career...")
struct CareerTricks {
    std::string skater;   // "Bob Burnquist", a created skater's own name, "Tony Hawk (Style C)": his third style has tricks of its own
    TrickSet set;         // named after the skater, by a name a set can have
};
struct CareerTrickFile {
    std::string name;     // the save's, as the player typed it: "MY CAREER"
    std::vector<CareerTricks> skaters;
};

class TrickCatalog {
public:
    // TRICKS.BIN as the game reads it (Data\Unpacked\data\data\TRICKS.BIN once the game files are unpacked)
    static std::optional<TrickCatalog> load(const std::filesystem::path& tricks_bin, std::string& error);
    static std::optional<TrickCatalog> from_image(std::vector<std::uint8_t> image, std::string& error);
    // The same with THPS1's (from the skaters' files beside sk2anim) and the discs' in `imported` ("Data\Imported") behind THPS2's own: the list the game makes from the same files. A disc or an animation
    // bank with something wrong in it leaves THPS2's list, with the reason in import_error()
    static std::optional<TrickCatalog> load(const std::filesystem::path& tricks_bin, const std::filesystem::path& sk2anim, const std::filesystem::path& imported,
                                            std::string& error);
    const std::string& import_error() const { return import_error_; }

    const std::vector<TrickInfo>& tricks() const { return tricks_; }   // in the database's order: the index is the record's
    int find_trick(std::string_view name) const;          // -1 if none (the name without regard to case)
    // The tricks the game's menu lists for an ordinary combination: on the flip and grab pages every flip and grab trick, on the lip page the lip tricks, on the grind
    // page the grinds; never a special
    bool fits(int combo, int trick) const;
    // A special combination ending in Grind takes the grind and lip specials, one ending in Flip or Grab the air and manual specials (TrickMenu_BuildPageList,
    // 0x004c21a0): a manual special on Grind never starts, the game keeps a sequence ending in Grind for a rail or lip (TrickScript_QueueStart, 0x00492290)
    bool fits_special(int special_combo, int trick) const;

    // The skater's own set, as a new career starts it (TrickConfig_InitializeCharacter: the skater's key stream in TRICKS.BIN); named after the skater
    // A new skater (runtime/new_skaters.hpp) has none here: the THPS2 skater's he is made of
    TrickSet skater_set(int skater) const;
    // The games whose own tricks for this skater can be had, in order: 2, 1 for a skater of THPS1, and 3 and 4 when their disc is imported and has the skater.
    // A new skater's are his discs' alone, the first his own
    std::vector<int> skater_games(int skater) const;
    // The skater's tricks in that game, from the disc's key stream. What THPS2's buttons cannot hold goes to the nearest free ones, a line in `notes` for each
    TrickSet skater_set(int skater, int game, std::vector<std::string>* notes = nullptr) const;
    // The skaters of a career save (a .SAV's bytes) whose tricks are not the ones a new career gives them; none for a replay, a park or a damaged file
    std::vector<CareerTricks> career_tricks(std::span<const std::uint8_t> save) const;
    // The binding block the game takes (OT_QUICK_TRICKS, as 106 hex digits): what does not fit, an unknown name, a special used twice and a special combination
    // used twice are left out, each with a line in `problems`
    std::array<std::uint8_t, kTrickBlockSize> block(const TrickSet& set, std::vector<std::string>* problems = nullptr) const;
    // What the game needs to know of a block to play it (OT_TRICK_LIST): "" with THPS2's own tricks alone, else the merged list's hash
    std::string list_id(const std::array<std::uint8_t, kTrickBlockSize>& block) const;
    // The game whose tricks a skater plays when `chosen` is asked of everyone: that one if it has the skater, else THPS2, else (a new skater) their first
    int tricks_game(int skater, int chosen) const;
    // OT_NEW_SKATERS (standalone_new_skaters.cpp): the merged list's hash, then the tricks of each of `skaters` in tricks_game(skater, chosen); a THPS2 skater with
    // THPS2's is left out (the game has those). kMatchLevel: also each game's of the skater, as `skater@game`, for that game's levels. Empty for none
    static constexpr int kMatchLevel = 0;   // `chosen`: the tricks of the level's game
    std::string default_tricks_text(const std::vector<int>& skaters, int chosen) const;
    // The editor's Shuffle, one page at a time. An ordinary page: each row that has a trick gets another of the page's own kind (a flip trick on the Flip page, a grab
    // on the Grab page, a lip trick, a grind), none twice on the page and, where the list allows, not the one it had. The Specials: each slot keeps its buttons and
    // gets another special of its kind (an air special, flip or grab, stays air; a grind, a lip trick and a manual stay one), none on two slots. An empty row gets a
    // trick and an empty slot buttons and a special: a Shuffle leaves no None. The same seed gives the same set.
    // A trick held anywhere else in the set (another row or another special) is not chosen, and locked rows and slots are kept.
    void shuffle(TrickSet& set, TrickPage page, std::uint32_t seed) const;

private:
    std::vector<TrickInfo> tricks_;
    std::vector<TrickSet> skater_sets_;   // 20, from the key streams
    TrickSet third_style_set_;            // Tony Hawk's third style's (section 6)
    TrickSet set_of_block(std::span<const std::uint8_t> block) const;   // a binding block of THPS2's as a set
    struct GameSet {
        int skater = 0, game = 0;
        TrickSet set;
        std::vector<std::string> notes;
    };
    std::vector<GameSet> game_sets_;   // the discs'
    std::size_t base_count_ = 0;       // THPS2's own tricks
    std::uint32_t list_hash_ = 0;
    std::string import_error_;
    void add_game_sets(int game, const std::vector<std::uint8_t>& tricks, const std::vector<std::uint8_t>& exe);
    void add_thps1_sets();
    void add_game_set(int skater, int game, const std::vector<opentony::runtime::trick_list::Binding>& stream, std::vector<std::string> notes);
};

// Every career save of the folder that has edited tricks, the newest file first. Read only
std::vector<CareerTrickFile> load_career_tricks(const std::filesystem::path& saves, const TrickCatalog& catalog);

// The Grinds page is not offered: every set has Up, Up + Grind Nosebluntslide and Down, Down + Grind Bluntslide (the read, a skater's set and the block all apply it)
constexpr std::string_view kFixedUpUpGrind = "nosebluntslide";
constexpr std::string_view kFixedDownDownGrind = "bluntslide";
void apply_fixed_grinds(TrickSet& set);

std::string trick_label(std::string_view name);   // "kickflip to indy" -> "Kickflip to Indy", "fs shove it" -> "FS Shove It"
std::string trick_block_hex(const std::array<std::uint8_t, kTrickBlockSize>& block);
// A name a set can have: not empty, at most 40 characters, no brackets, no ';' or '#' first, no space at either end
bool trick_set_name_valid(std::string_view name);

// Config\TrickSets.ini: one section a set; the ordinary combinations' keys name their tricks, Special1..Special5 are "<combination>: <trick>"
std::vector<TrickSet> read_trick_sets(const IniFile& ini);
IniFile write_trick_sets(const std::vector<TrickSet>& sets);

}  // namespace thpsource2
