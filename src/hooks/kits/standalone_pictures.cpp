// See standalone_pictures.hpp. A picture or an items file is read from the import and handed to the file backend under a name of its own; the medals keep the game's
// name ("skmedals.psx"), as the game asks for them by it, and are taken back at the next level that has none of its own.
#include "standalone_pictures.hpp"

#include "standalone_files.hpp"
#include "standalone_options.hpp"
#include "standalone_userdata.hpp"
#include "guest_arena.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace ls = runtime::level_set;

constexpr std::uint32_t kGameMode = 0x00533f38;   // 1 a career, a speed run or a contest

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

// Under the rules screens' light lines THPS4's pale sepia prints are dimmed (THPS3's shots are dark enough). An 8-bit BMP's palette (B, G, R, 0)
void tone(std::vector<std::uint8_t>& bmp) {
    constexpr std::size_t kPalette = 54;   // after the file and info headers
    if (bmp.size() < kPalette || bmp[0] != 'B' || bmp[1] != 'M' || bmp[28] != 8) {
        return;
    }
    const std::size_t pixels = bmp[10] | bmp[11] << 8 | static_cast<std::size_t>(bmp[12]) << 16;
    for (std::size_t at = kPalette; at + 4 <= pixels && at + 4 <= bmp.size(); at += 4) {
        for (std::size_t k = 0; k < 3; ++k) {
            bmp[at + k] = static_cast<std::uint8_t>(bmp[at + k] * 55 / 100);
        }
    }
}

// The goals checklist in light (HostOptions::checklist_light): the goal font (a count, 16 bytes a glyph, then 16 colours of 5 bits, red lowest) with its dark ink made
// a warm white and its soft edges a little darker, and the strike-out's dark red (an 8-bit BMP, magenta clear) a bright one. Made from the game's own files
bool light_checklist_files() {
    static bool made = false;
    if (made) {
        return true;
    }
    std::vector<std::uint8_t> font, strike;
    if (!(read_data_file("data/s2goal.fnt", font) || read_data_file("s2goal.fnt", font)) || !(read_data_file("data/s2_scrib.bmp", strike) || read_data_file("s2_scrib.bmp", strike))) {
        return false;
    }
    const std::size_t glyphs = font.size() < 4 ? 0 : font[0] | static_cast<std::size_t>(font[1]) << 8;
    const std::size_t palette = 4 + 16 * glyphs;
    if (glyphs == 0 || font.size() < palette + 32 || strike.size() < 54 || strike[0] != 'B' || strike[1] != 'M' || strike[28] != 8) {
        return false;
    }
    for (std::size_t k = 1; k < 16; ++k) {
        const std::size_t at = palette + 2 * k;
        const int colour = font[at] | font[at + 1] << 8;
        if (colour == 0xffff) {
            continue;   // (unused)
        }
        const int ink = 31 - ((colour & 31) + (colour >> 5 & 31) + (colour >> 10 & 31)) / 3;   // 26 the pen's middle .. 19 its edge, most of a thin stroke
        const int light = std::clamp(31 - (26 - ink) * 6 / 7, 20, 31);
        const int made_colour = (colour & 0x8000) | light * 26 / 31 << 10 | light * 30 / 31 << 5 | light;
        font[at] = static_cast<std::uint8_t>(made_colour);
        font[at + 1] = static_cast<std::uint8_t>(made_colour >> 8);
    }
    const std::size_t pixels = strike[10] | static_cast<std::size_t>(strike[11]) << 8;
    for (std::size_t at = 54; at + 4 <= pixels && at + 4 <= strike.size(); at += 4) {
        if (strike[at + 2] > 60 && strike[at] < 60) {   // B, G, R: the reds
            strike[at] = 40, strike[at + 1] = 48, strike[at + 2] = 232;
        }
    }
    provide_file(runtime::HostOptions::kLightGoalFont, std::move(font));
    provide_file(runtime::HostOptions::kLightStrike, std::move(strike));
    made = true;
    return true;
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
    // THPS1's own pictures are its career's tapes and its contests' rules: a run that is neither (no career game mode underneath) loads over its photo wall
    std::vector<std::uint8_t> bytes;
    const bool wall = game == 1 && !park && !checklist && *arena::host<const std::uint32_t>(kGameMode) != 1 && !(bytes = import_bytes(1, "pictures", "loadingv.bmp")).empty();
    if (wall) {
        file = "loadingv";
    } else {
        bytes = import_bytes(game, "pictures", file + ".bmp");
    }
    if (bytes.empty()) {
        return false;
    }
    // THPS4's career has no goals to list: its picture alone
    const bool bare = game == 4 && thps4_active();
    if (checklist) {
        runtime::host_options().checklist_light = game != 1 && !bare && light_checklist_files();
    } else if (game == 4 && !bare) {
        tone(bytes);
    }
    std::snprintf(name, sizeof name, "otl%d_%02d.bmp", game, (park ? 99 : wall ? 98 : row) + (checklist ? 50 : 0));
    provide_file(name, std::move(bytes));
    own_text = bare || (game == 1 && !park);   // THPS1's pictures carry their titles, goals and rules; the wall stands alone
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
