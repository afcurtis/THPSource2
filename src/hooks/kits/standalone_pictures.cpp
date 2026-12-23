// See standalone_pictures.hpp. A picture or an items file is read from the import and handed to the file backend under a name of its own; the medals keep the game's
// name ("skmedals.psx"), as the game asks for them by it, and are taken back at the next level that has none of its own.
#include "standalone_pictures.hpp"

#include "standalone_files.hpp"
#include "standalone_options.hpp"
#include "standalone_userdata.hpp"
#include "guest_arena.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace ls = runtime::level_set;

std::vector<std::uint8_t> import_bytes(int game, const char* folder, const std::string& file) {
    std::string root = level_set_import_dir(ls::kThps3);   // ".../Imported/THPS3"
    root.resize(root.find_last_of('/') + 1);
    std::vector<std::uint8_t> bytes;
    if (std::FILE* f = host_fopen(root + "THPS" + std::to_string(game) + "/" + folder + "/" + file, "rb")) {
        std::uint8_t block[4096];
        for (std::size_t got; (got = std::fread(block, 1, sizeof block, f)) != 0;) {
            bytes.insert(bytes.end(), block, block + got);
        }
        std::fclose(f);
    }
    return bytes;
}

// The disc whose level `level` is (1, 3, 4; 0: THPS2's) and its row in that game's own order. THPS2's table has three THPS1 levels of its own (rows 10..12).
int level_game(std::int32_t level, int& row) {
    const int set = runtime::host_options().level_set;
    row = level;
    if (set == ls::kThps2) {
        row = level == 10 ? 5 : level == 11 ? 3 : level == 12 ? 0 : -1;   // Downhill Jam, Skatepark Chicago, Warehouse
        return row >= 0 ? 1 : 0;
    }
    if (level < 0 || level >= ls::set_levels(set)) {
        return 0;
    }
    return set == ls::kThps1 ? 1 : set == ls::kThps3 ? 3 : 4;
}

// In the games' level orders (level_set.hpp, level_set.cpp). THPS1's three contests (rows 3, 6, 8) are loadcp1..3
constexpr const char* kThps1Pictures[] = {"load_war", "load_sch", "load_mal", "loadcp1", "load_dow", "load_dhj", "loadcp2", "load_san", "loadcp3"};
constexpr const char* kThps3Pictures[] = {"lev2foun", "lev2la", "lev2rio", "lev2burb", "lev2air", "lev2skil", "lev2cana", "lev2toky", "lev2down"};
constexpr const char* kThps4Pictures[] = {"a1ls1car", "a2ls1car", "a3ls1car", "a5ls1car", "a6ls1car", "a7ls1car", "a8ls1car", "a9ls1car"};

// Under the game's lines: the rules screens write light on dark, so THPS4's pale sepia prints are dimmed (THPS3's shots are dark enough); the goals checklist writes dark on
// paper, so they are washed out towards it. An 8-bit BMP's palette (B, G, R, 0); the picture's own words stay legible either way
void tone(std::vector<std::uint8_t>& bmp, bool paper) {
    constexpr std::size_t kPalette = 54;   // after the file and info headers
    if (bmp.size() < kPalette || bmp[0] != 'B' || bmp[1] != 'M' || bmp[28] != 8) {
        return;
    }
    constexpr int kPaper[3] = {185, 200, 205};
    const std::size_t pixels = bmp[10] | bmp[11] << 8 | static_cast<std::size_t>(bmp[12]) << 16;
    for (std::size_t at = kPalette; at + 4 <= pixels && at + 4 <= bmp.size(); at += 4) {
        for (std::size_t k = 0; k < 3; ++k) {
            bmp[at + k] = static_cast<std::uint8_t>(paper ? (bmp[at + k] * 35 + kPaper[k] * 65) / 100 : bmp[at + k] * 55 / 100);
        }
    }
}

}  // namespace

int game_in_play() {
    constexpr std::uint32_t kCurrentLevel = 0x0056a898, kCustomPark = 0x005614c4;   // (a park leaves the level's row as it was)
    int row = 0;
    const int game = *arena::host<const std::uint8_t>(kCustomPark) != 0 ? 0 : level_game(static_cast<std::int32_t>(*arena::host<const std::uint32_t>(kCurrentLevel)), row);
    return game == 0 ? 2 : game;
}

bool loading_picture(std::int32_t level, bool park, bool checklist, char (&name)[16], bool& own_text) {
    int row = 0;
    int game = level_game(level, row);
    std::string file;
    if (park) {   // a park under an imported set
        const int set = runtime::host_options().level_set;
        game = set == ls::kThps3 ? 3 : set == ls::kThps4 ? 4 : 0;
        file = "lev2park";
    } else if (game == 1) {
        file = kThps1Pictures[row];
    } else if (game == 3 && row < 9) {
        file = kThps3Pictures[row];
    } else if (game == 4 && row < 8) {
        file = kThps4Pictures[row];
    }
    if (game == 0 || file.empty()) {
        return false;
    }
    std::vector<std::uint8_t> bytes = import_bytes(game, "pictures", file + ".bmp");
    if (bytes.empty()) {
        return false;
    }
    if (game == 4 || (game == 3 && checklist)) {
        tone(bytes, checklist);
    }
    std::snprintf(name, sizeof name, "otl%d_%02d.bmp", game, (park ? 99 : row) + (checklist ? 50 : 0));
    provide_file(name, std::move(bytes));
    own_text = game == 1 && !park;   // THPS1's pictures carry their titles, goals and rules
    std::printf("pictures: level %d loads over THPS%d's %s\n", level, game, file.c_str());
    std::fflush(stdout);
    return true;
}

std::uint32_t level_items(std::int32_t level, char (&name)[16]) {
    name[0] = '\0';
    int row = 0;
    const int game = level_game(level, row);
    // the medals: THPS1's and THPS3's differ from the game's (THPS4's contests keep the game's)
    std::vector<std::uint8_t> medals;
    if (game == 1 || game == 3) {
        medals = import_bytes(game, "items", "skmedals.psx");
    }
    const bool own_medals = !medals.empty();
    provide_file("skmedals.psx", std::move(medals));
    // the power-up kinds whose models the disc's items.psx has, under THPS2's names: the letters K A T S E (4, 5, 6, 10, 0xf); THPS3's also the tape, the cash
    // and, as its stat points and decks, the money bags
    constexpr std::uint32_t kLetters = 1u << 4 | 1u << 5 | 1u << 6 | 1u << 10 | 1u << 0xf;
    std::uint32_t kinds = 0;
    if (game == 1) {
        if (std::vector<std::uint8_t> items = import_bytes(1, "items", "items.psx"); !items.empty()) {
            provide_file("sk1items.psx", std::move(items));
            std::snprintf(name, sizeof name, "sk1items");
            kinds = kLetters;
        }
    } else if (game == 3) {
        kinds = kLetters | 1u << 0x10 | 1u << 0x12 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1a;   // (the file is the set's own sk3items: standalone_level_set.cpp)
    }
    if (kinds != 0 || own_medals) {
        std::printf("pictures: level %d has THPS%d's%s%s\n", level, game, kinds != 0 ? " pick-ups" : "", own_medals ? " medals" : "");
        std::fflush(stdout);
    }
    return kinds;
}

}  // namespace opentony::kitdll
