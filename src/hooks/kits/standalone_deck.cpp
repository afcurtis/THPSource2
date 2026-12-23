// See standalone_deck.hpp. The board's picture is made as the level asks for the stand-in's and handed to the file backend under a name of its own
// ("otd" + 5 hex of the deck and the stand-in + ".bmp"), so two players with different decks over one stand-in each get their own.
#include "standalone_deck.hpp"

#include "standalone_files.hpp"
#include "standalone_new_skaters.hpp"
#include "standalone_options.hpp"
#include "standalone_split.hpp"
#include "standalone_userdata.hpp"
#include "../../launcher/thpsource2/core/deck_names_generated.hpp"
#include "../../runtime/deck_pictures.hpp"
#include "../../runtime/imported_assets.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/new_skaters.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace decks = runtime::decks;
namespace im = runtime::imported;

std::string set_folder_of(int game) {
    const std::string any = level_set_import_dir(runtime::level_set::kThps3);   // ".../Imported/THPS3"
    return any.substr(0, any.find_last_of('/') + 1) + "THPS" + std::to_string(game);
}

// A picture of the game's own (ALL.PKR's data\ folder, unpacked under OPENTONY_DATA_DIR)
bool read_game_bmp(const std::string& name, std::vector<std::uint8_t>& bytes) { return read_data_file("data/" + name, bytes) || read_data_file(name, bytes); }

std::vector<std::uint8_t> imported_bytes(int game, const std::string& file) {
    std::vector<std::uint8_t> bytes;
    if (std::FILE* f = host_fopen(set_folder_of(game) + "/decks/" + file, "rb")) {
        std::uint8_t block[4096];
        for (std::size_t got; (got = std::fread(block, 1, sizeof block, f)) != 0;) {
            bytes.insert(bytes.end(), block, block + got);
        }
        std::fclose(f);
    }
    return bytes;
}

// The deck's 32x64 board; `stand_in` is the board the level was about to load
bool board_of(const decks::Ref& ref, const decks::Picture& stand_in, decks::Picture& out) {
    std::vector<std::uint8_t> bytes;
    const std::string board = decks::board_file(ref);
    if (ref.game == decks::kThps2) {
        return !board.empty() && read_game_bmp(board, bytes) && decks::decode(bytes, out) && out.width == 32 && out.height == 64;
    }
    // the art must be there: a removed disc leaves the stand-in
    decks::Picture art;
    if (!decks::decode(imported_bytes(ref.game, ref.file + ".bmp"), art)) {
        return false;
    }
    if (!board.empty() && decks::decode(imported_bytes(ref.game, board), out) && out.width == 32 && out.height == 64) {
        return true;
    }
    return decks::board_from_art(art, stand_in, out);
}

}  // namespace

std::string deck_ref_name(const std::string& text) {
    const decks::Ref ref = decks::parse(text);
    if (!ref) {
        return {};
    }
    if (ref.game == decks::kThps2) {
        for (std::size_t set = 0; set < thpsource2::kDeckSetFiles.size(); ++set) {
            for (std::size_t d = 0; d < 8; ++d) {
                if (ref.file == thpsource2::kDeckSetFiles[set][d]) {
                    return thpsource2::kDeckSetNames[set][d];
                }
            }
        }
        for (std::size_t d = 0; d < thpsource2::kExtraDeckFiles.size(); ++d) {
            if (ref.file == thpsource2::kExtraDeckFiles[d]) {
                return thpsource2::kExtraDeckNames[d];
            }
        }
        return {};
    }
    const std::string file = ref.file + ".bmp";
    if (imported_bytes(ref.game, file).empty()) {
        return {};
    }
    const std::vector<std::uint8_t> table = imported_bytes(ref.game, im::kDecksFile);
    for (const im::Deck& d : im::parse_decks(std::string(table.begin(), table.end()))) {
        if (d.file == file && !d.name.empty()) {
            return d.name;
        }
    }
    return "THPS" + std::to_string(ref.game) + " deck";
}

void deck_board_picture(std::uint32_t slot, std::uint32_t character, char (&name)[16]) {
    std::string text = split_options().active ? split_options().deck[slot < 2 ? slot : 0] : slot == 0 ? options_deck_ref(character) : std::string();
    if (const int skater = skater_of_row(static_cast<int>(character)); text.empty() && runtime::new_skaters::is_new(skater)) {   // (the row's decks are THPS2's)
        text = runtime::new_skaters::found(skater).decks[0];
    }
    const decks::Ref ref = decks::parse(text);
    if (!ref) {
        return;
    }
    std::string stand_in_name = name;
    std::transform(stand_in_name.begin(), stand_in_name.end(), stand_in_name.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    std::vector<std::uint8_t> bytes;
    decks::Picture stand_in, board;
    if (!read_game_bmp(stand_in_name, bytes) || !decks::decode(bytes, stand_in) || !board_of(ref, stand_in, board)) {
        std::printf("deck: player %u: %s not found, %s is ridden\n", slot + 1, text.c_str(), stand_in_name.c_str());
        std::fflush(stdout);
        return;
    }
    std::uint32_t hash = 2166136261u;
    for (const char c : text + "/" + stand_in_name) {
        hash = (hash ^ static_cast<std::uint8_t>(c)) * 16777619u;
    }
    char own[16];
    std::snprintf(own, sizeof own, "otd%05x.bmp", hash & 0xfffffu);
    provide_file(own, decks::encode(board));
    std::memcpy(name, own, sizeof own);
    std::printf("deck: player %u rides %s (%s in place of %s)\n", slot + 1, text.c_str(), own, stand_in_name.c_str());
    std::fflush(stdout);
}

}  // namespace opentony::kitdll
