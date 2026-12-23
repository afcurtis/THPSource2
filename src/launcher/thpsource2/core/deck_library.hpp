// The deck page's list (plans PSXAssets.md A3): THPS2's own decks (from the unpacked game data) and those of the imported THPS1, THPS3 and THPS4 discs, each
// picture once. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "runtime/deck_pictures.hpp"
#include "runtime/style_models.hpp"

namespace thpsource2 {

namespace decks = opentony::runtime::decks;

struct Deck {
    decks::Ref ref;                     // the picture kept: THPS2's before THPS1's, THPS3's, THPS4's
    std::vector<decks::Ref> also;       // the same picture's other names
    std::string name;                   // the exe's; "THPS3 deck 14" for a picture it does not list
    bool named = false;
    unsigned games = 0;                 // bit 1..4: the games that have the picture
    std::vector<std::string> skaters;   // whose deck it is (THPS2's skater names)
    std::filesystem::path art;          // the 64x256 picture; empty or missing: a tile with the name alone
    [[nodiscard]] bool is(const decks::Ref& other) const;
};

// `data`: the unpacked game data (Data\Unpacked\data\data); `imported`: Data\Imported
std::vector<Deck> load_decks(const std::filesystem::path& data, const std::filesystem::path& imported);

// The tiles for the filters (`game` 0 All, 1..4; `skater` "" All), `first`'s own decks first, then by game
std::vector<int> filter_decks(const std::vector<Deck>& all, int game, const std::string& skater, const std::string& first);

// One deck without reading the rest (the launcher's Deck rows): `art` empty when its picture is not there
Deck describe_deck(const std::filesystem::path& data, const std::filesystem::path& imported, const decks::Ref& ref);

// The entry a ref names, or -1
int find_deck(const std::vector<Deck>& all, const decks::Ref& ref);

// Two 64x256 pictures are one deck: of the board's inside, at most 1 pixel in 100 differs by more than 4 of 31 levels (3x3 mean of 15-bit colour, so a PSX disc's
// colours and its dither count as the PC's). Measured on the four games: the same art is at most 0.34 in 100, the nearest two different ones 2.2 (a label), a
// recolour 3 or more
[[nodiscard]] bool same_deck(const decks::Picture& a, const decks::Picture& b);

// The name `skater`'s decks are listed under (Deck::skaters)
std::string deck_owner(int skater);

// What the imports have of the new skaters, into runtime::new_skaters::table(): at the start, and after an import or Remove
void find_new_skaters(const std::filesystem::path& imported);

// The styles of the other games `skater` has here (his own only), in the lists' order: THPS1's in the unpacked game data, THPS3's and THPS4's in the imports
std::vector<const opentony::runtime::styles::Entry*> skater_styles(const std::filesystem::path& data, const std::filesystem::path& imported, int skater);

// Deck `deck` (0..7, a created skater's 0..19) of `skater`'s set: THPS2's, a new skater's from his disc
decks::Ref own_deck_ref(int skater, int deck);
// How many decks THPS2 has (pictures by file)
int thps2_deck_count();

}  // namespace thpsource2
