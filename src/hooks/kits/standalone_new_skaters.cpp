// See standalone_new_skaters.hpp. The table has 20 rows and no room for more (the created skaters' extra decks follow it), and everything that asks for "a created
// skater" asks the row's flag 0x02, not its number. So player one's new skater is played on row 16, the fourth created skater's, and player two's on row 15: no
// launch offers the first and the Split Screen offers neither. A row is laid over anew at each level select and never put back: nothing else plays it.
#include "standalone_new_skaters.hpp"

#include "guest_arena.hpp"
#include "standalone_deck.hpp"
#include "standalone_files.hpp"
#include "standalone_options.hpp"
#include "standalone_style.hpp"
#include "standalone_trick_list.hpp"
#include "standalone_userdata.hpp"
#include "../../launcher/thpsource2/core/deck_names_generated.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/new_skaters_import.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace opentony::kitdll {
namespace {

namespace ns = runtime::new_skaters;

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kSkaterRows = 0x0053a3b8;      // 0x170 bytes each: four models with their two-player ones, the name, the short name, eight decks, stats, face, flags
constexpr std::uint32_t kSkaterRowStride = 0x170;
constexpr std::uint32_t kName = 0x20, kNameSize = 0x20, kShortName = 0x40, kFace = 0x150, kUnlocked = 0x158, kFlags = 0x15c;
constexpr std::uint32_t kRecordBindings = 0x00568a6c + 0xcc, kRecordStride = 0x104;   // a character's career record: its trick binding block
constexpr std::uint32_t kBlock = 0x35;
constexpr std::uint32_t kAlternate = 0x0056a690;       // the block Tony Hawk's third style reads in place of his record's
constexpr int kHostRow = 16;    // player one's; player two's the one before
constexpr int kDeckRow = 13;    // the created skaters' decks, for a skater whose disc gives him none

int g_hosted[2] = {0, 0};       // the new skater on each player's row, 0 none
std::uint32_t g_strings[2] = {0, 0};   // each row's short name (16 bytes) and face file (16)

std::string import_file(int game, const std::string& file) {
    std::string bytes;
    if (std::FILE* f = host_fopen(level_set_import_dir(game == 3 ? runtime::level_set::kThps3 : runtime::level_set::kThps4) + "/" + file, "rb")) {
        char block[16384];
        for (std::size_t got; (got = std::fread(block, 1, sizeof block, f)) != 0;) {
            bytes.append(block, got);
        }
        std::fclose(f);
    }
    return bytes;
}

// OT_NEW_SKATERS=<the merged list's hash or nothing>;<number>[@<game>]:<106 hex digits>,... : the tricks each starts with, as the launcher's trick page has them; with
// a game, on that game's levels only and before the plain one (Tricks: Match the level's game). A THPS2 skater
// is there only when Settings > Player asks for his tricks of another game
struct Tricks {
    bool given = false;
    std::uint32_t list = 0;
    std::uint8_t block[kBlock] = {};
};
Tricks tricks_named(const std::string& key) {
    Tricks out;
    const char* text = std::getenv("OT_NEW_SKATERS");
    const char* at = text != nullptr ? std::strchr(text, ';') : nullptr;
    if (at == nullptr) {
        return out;
    }
    out.list = static_cast<std::uint32_t>(std::strtoul(text, nullptr, 16));
    for (++at; *at != '\0';) {
        const char* end = std::strchr(at, ',');
        const std::string item(at, end != nullptr ? static_cast<std::size_t>(end - at) : std::strlen(at));
        if (item.rfind(key, 0) == 0 && item.size() == key.size() + 2 * kBlock && item.find_first_not_of("0123456789abcdefABCDEF", key.size()) == std::string::npos) {
            out.given = true;
            for (std::uint32_t k = 0; k < kBlock; ++k) {
                out.block[k] = static_cast<std::uint8_t>(std::strtoul(item.substr(key.size() + 2 * k, 2).c_str(), nullptr, 16));
            }
            return out;
        }
        at = end != nullptr ? end + 1 : at + item.size();
    }
    return out;
}
Tricks tricks_of(int skater, int game) {
    const std::string number = std::to_string(skater);
    const Tricks matched = tricks_named(number + "@" + std::to_string(game) + ":");
    return matched.given ? matched : tricks_named(number + ":");
}

// Player one's THPS2 skater with his own tricks of another game: written over his record's, whose own come back at the next level select
struct Lent {
    int row = -1;
    std::uint8_t record[kBlock] = {}, alternate[kBlock] = {};   // what was there
    std::uint8_t block[kBlock] = {};
} g_lent;

void take_back() {
    if (g_lent.row >= 0) {
        std::memcpy(arena::host<std::uint8_t>(kRecordBindings + static_cast<std::uint32_t>(g_lent.row) * kRecordStride), g_lent.record, kBlock);
        std::memcpy(arena::host<std::uint8_t>(kAlternate), g_lent.alternate, kBlock);
        g_lent.row = -1;
    }
}

void lend(int row, const Tricks& tricks, bool list) {
    const auto record = kRecordBindings + static_cast<std::uint32_t>(row) * kRecordStride;
    std::memcpy(g_lent.record, arena::host<const std::uint8_t>(record), kBlock);
    std::memcpy(g_lent.alternate, arena::host<const std::uint8_t>(kAlternate), kBlock);
    std::memcpy(g_lent.block, tricks.block, kBlock);
    own_tricks(g_lent.block, list);
    std::memcpy(arena::host<std::uint8_t>(record), g_lent.block, kBlock);
    if (row == 0) {
        std::memcpy(arena::host<std::uint8_t>(kAlternate), g_lent.block, kBlock);
    }
    g_lent.row = row;
}

void lay_over(int skater, int player) {
    const ns::Found& f = ns::found(skater);
    const ns::Skater& own = ns::of(skater);
    const auto row = kSkaterRows + static_cast<std::uint32_t>(kHostRow - player) * kSkaterRowStride;
    const auto like = kSkaterRows + static_cast<std::uint32_t>(own.like) * kSkaterRowStride;
    std::memcpy(arena::host<std::uint8_t>(row), arena::host<const std::uint8_t>(like), kSkaterRowStride);
    for (std::uint32_t look = 1; look < 4; ++look) {   // one look: his models come through HostOptions::style_model, the row's stand in for a file that will not read
        for (std::uint32_t half = 0; half < 2; ++half) {
            retail<std::uint32_t>(row + look * 8 + half * 4) = look == 1 ? retail<std::uint32_t>(row + half * 4) : 0;
        }
    }
    char name[kNameSize] = {};
    std::snprintf(name, sizeof name, "%s", ns::name(skater));
    std::memcpy(arena::host<char>(row + kName), name, sizeof name);
    std::uint32_t& strings = g_strings[player];
    if (strings == 0) {
        strings = arena::heap_allocate(32);
    }
    const std::string face = f.face.empty() ? std::string() : import_file(f.face[4] - '0', "skaters/" + f.face.substr(6));
    if (strings != 0) {
        std::snprintf(arena::host<char>(strings), 16, "%s", f.short_name);
        retail<std::uint32_t>(row + kShortName) = strings;
        if (!face.empty()) {
            std::snprintf(arena::host<char>(strings + 16), 16, "otface%02d.bmp", skater);
            provide_file(arena::host<const char>(strings + 16), std::vector<std::uint8_t>(face.begin(), face.end()));
            retail<std::uint32_t>(row + kFace) = strings + 16;
        }
    }
    retail<std::uint32_t>(row + kUnlocked) = 1;
    retail<std::uint32_t>(row + kFlags) = own.flags | (retail<std::uint32_t>(like + kFlags) & 0x01u);
}

void write_tricks(int skater, int player, const Tricks& tricks, bool list) {
    std::uint8_t block[kBlock];
    if (tricks.given) {
        std::memcpy(block, tricks.block, sizeof block);
        own_tricks(block, list);
    } else {   // no launcher, or one that does not know him
        std::memcpy(block, arena::host<const std::uint8_t>(kRecordBindings + static_cast<std::uint32_t>(ns::of(skater).like) * kRecordStride), sizeof block);
    }
    std::memcpy(arena::host<std::uint8_t>(kRecordBindings + static_cast<std::uint32_t>(kHostRow - player) * kRecordStride), block, sizeof block);
}

}  // namespace

void new_skaters_boot() {
    std::array<std::pair<std::string, const char*>, 8> spare{};
    for (std::size_t d = 0; d < spare.size(); ++d) {
        spare[d] = {std::string("thps2:") + thpsource2::kDeckSetFiles[kDeckRow][d], thpsource2::kDeckSetNames[kDeckRow][d]};
    }
    ns::table() = ns::find(import_file, spare);
}

int new_skater_or_tony(int skater) {
    if (ns::is_new(skater) && !ns::there(skater)) {
        std::printf("new skater: %s (%s) is not imported: Tony Hawk is played\n", ns::of(skater).name, ns::of(skater).key);
        std::fflush(stdout);
        return 0;
    }
    return skater < ns::kSlots ? skater : -1;
}

void new_skaters_host(int first, int second, const bool (&sets)[2], int game) {
    const int skaters[2] = {first, second};
    Tricks tricks[2];
    std::uint32_t wanted = 0;
    take_back();
    const Tricks other = second < 0 && !sets[0] && first >= 0 && first < ns::kFirst ? tricks_of(first, game) : Tricks{};
    if (other.given && past_thps2(other.block)) {
        wanted = other.list;
    }
    for (int p = 0; p < 2; ++p) {
        g_hosted[p] = ns::there(skaters[p]) ? skaters[p] : 0;
        if (g_hosted[p] != 0) {
            tricks[p] = sets[p] ? Tricks{} : tricks_of(g_hosted[p], game);
            wanted = tricks[p].given && past_thps2(tricks[p].block) ? tricks[p].list : wanted;
        }
    }
    const bool list = new_skater_trick_list(wanted);
    if (other.given) {
        lend(first, other, list);
        std::printf("tricks: skater %d has his own of another game\n", first);
    }
    for (int p = 0; p < 2; ++p) {
        if (g_hosted[p] != 0) {
            runtime::host_options().style_model = style_model;   // (a Quick Start that names one has neither yet)
            runtime::host_options().board_picture = deck_board_picture;
            lay_over(g_hosted[p], p);
            write_tricks(g_hosted[p], p, tricks[p], list);
            std::printf("new skater: player %d: %s (%s) on row %d, %s\n", p + 1, ns::name(g_hosted[p]), ns::of(g_hosted[p]).key, kHostRow - p,
                        sets[p] ? "the launcher's trick set" : tricks[p].given ? "his own tricks" : "a THPS2 skater's tricks (none of his own given)");
        }
    }
    std::fflush(stdout);
}

const std::uint8_t (*lent_tricks())[kBlock] { return g_lent.row >= 0 ? &g_lent.block : nullptr; }

int row_of_skater(int skater, int player) { return ns::is_new(skater) ? kHostRow - player : skater; }

int skater_of_row(int row) {
    for (int p = 0; p < 2; ++p) {
        if (row == kHostRow - p && g_hosted[p] != 0) {
            return g_hosted[p];
        }
    }
    return row;
}

}  // namespace opentony::kitdll
