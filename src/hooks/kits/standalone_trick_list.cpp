#include "standalone_trick_list.hpp"

#include "standalone_files.hpp"
#include "standalone_options.hpp"
#include "standalone_split.hpp"
#include "standalone_userdata.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/trick_database.hpp"
#include "../../runtime/trick_list.hpp"
#include "../../runtime/trick_list_thps1.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace opentony::kitdll {
namespace {

namespace tl = runtime::trick_list;

bool g_career = false;   // the merged list is served for a THPS4 CAREER run
bool g_new_skater = false;   // ... for a new skater's own tricks
bool g_set = false;          // ... for a trick set, the whole run
bool g_served = false;
int g_records = 105;   // THPS2's own; the list in play has this many
std::uint16_t g_pivots[tl::kMoveAnimations.size()] = {};   // their numbers in the merged bank, once it was made
bool g_pivot_bank = false;                                 // it is served for them alone

tl::Bytes read_imported(const std::string& name) {
    const std::string any = level_set_import_dir(runtime::level_set::kThps3);   // ".../Imported/THPS3"
    tl::Bytes bytes;
    if (std::FILE* f = host_fopen(any.substr(0, any.find_last_of('/')) + "/" + name, "rb")) {
        std::uint8_t block[16384];
        for (std::size_t got; (got = std::fread(block, 1, sizeof block, f)) != 0;) {
            bytes.insert(bytes.end(), block, block + got);
        }
        std::fclose(f);
    }
    return bytes;
}

tl::Merged make_list() {
    tl::Bytes tricks, bank;
    if (!read_data_file("data/tricks.bin", tricks) || !read_data_file("data/sk2anim.psx", bank)) {
        std::printf("tricks: the game's own trick files are not there; no imported tricks\n");
        std::fflush(stdout);
        return {};
    }
    const auto game_file = [](const std::string& name) {
        tl::Bytes bytes;
        return read_data_file("data/" + name, bytes) ? bytes : tl::Bytes{};
    };
    std::string error;
    tl::Merged list = tl::merge(tricks, bank, tl::read_sources(read_imported), tl::thps1_tricks(game_file), error);
    if (!error.empty()) {
        std::printf("tricks: %s\n", error.c_str());
    }
    for (std::size_t k = 0; k < std::size(g_pivots); ++k) {
        const int number = list.tricks.empty() ? -1 : list.animation(tl::kMoveAnimations[k][0], tl::kMoveAnimations[k][1]);
        g_pivots[k] = static_cast<std::uint16_t>(number < 0 ? 0 : number);
    }
    return list;
}

// THPS2's tricks and animations with the discs' behind them; empty when the game's own two files are not there. Made once: later the files served are its own
const tl::Merged& merged_list() {
    static const tl::Merged list = make_list();
    return list;
}

void serve(const tl::Merged& list) {
    runtime::HostOptions& host = runtime::host_options();
    host.tricks_image = static_cast<std::uint32_t>(list.tricks.size());
    host.wide_animations = !list.tricks.empty();
    provide_file("tricks.bin", list.tricks);   // (empty: the game's own again)
    provide_file("sk2anim.psx", list.bank);
}

// The list for the level about to load, or the game's own files again (a set with an imported trick has the list anyway)
void serve_for_level(const char* why) {
    const bool on = g_career || g_new_skater;
    if (g_set || on == g_served) {
        return;
    }
    g_served = on;
    g_pivot_bank = false;
    serve(on ? merged_list() : tl::Merged{});
    std::printf("tricks: the merged list %s\n", on ? why : "put away");
    std::fflush(stdout);
}

void keep_below(std::uint8_t (&block)[0x35], int records) {
    for (int k = 0; k < 0x30; ++k) {
        if (block[k] != runtime::kBindingEmpty && block[k] >= records) {
            block[k] = runtime::kBindingEmpty;
            if (k >= static_cast<int>(runtime::kBindingSpecialRecords)) {
                block[k + 5] = runtime::kBindingEmpty;
            }
        }
    }
}

}  // namespace

bool trick_list_named() {
    const char* text = std::getenv("OT_TRICK_LIST");
    return text != nullptr && *text != '\0';
}

void install_trick_list() {
    if (!trick_list_named() || !(game_options().has_quick_tricks || split_options().has_p2_tricks)) {
        return;
    }
    const tl::Merged& list = merged_list();
    const auto wanted = static_cast<std::uint32_t>(std::strtoul(std::getenv("OT_TRICK_LIST"), nullptr, 16));
    if (list.tricks.empty() || list.hash != wanted) {   // (a mod's own TRICKS.BIN or SK2ANIM.PSX, a disc taken away since: another list than the set's numbers are of)
        std::printf("tricks: %s; the imported tricks are left out\n", list.tricks.empty() ? "no merged list" : "the merged list is not the launcher's");
        std::fflush(stdout);
        return;
    }
    g_records = static_cast<int>(list.base_count + list.added.size());
    std::printf("tricks: one list of %d (THPS2's %d), %d animations from discs, %u + %u bytes\n", g_records, static_cast<int>(list.base_count), static_cast<int>(list.animations.size()),
                static_cast<unsigned>(list.tricks.size()), static_cast<unsigned>(list.bank.size()));
    std::fflush(stdout);
    g_set = true;
    serve(list);
}

bool trick_list_has(std::span<const char* const> names) {
    const tl::Merged& list = merged_list();
    return !list.tricks.empty() && std::all_of(names.begin(), names.end(), [&](const char* name) {
        return std::any_of(list.added.begin(), list.added.end(), [&](const tl::Added& trick) { return trick.name == name; });
    });
}

void career_trick_list(bool on) {
    g_career = on;
    serve_for_level("for THPS4's career");
}

bool new_skater_trick_list(std::uint32_t hash) {
    g_new_skater = hash != 0 && !merged_list().tricks.empty() && merged_list().hash == hash;
    if (hash != 0 && !g_new_skater) {
        std::printf("tricks: the merged list is not the launcher's; a new skater's imported tricks are left out\n");
        std::fflush(stdout);
    }
    serve_for_level("for a new skater's tricks");
    return g_new_skater;
}

bool past_thps2(const std::uint8_t (&block)[0x35]) {
    return std::any_of(block, block + 0x30, [](std::uint8_t record) { return record != runtime::kBindingEmpty && record >= 105; });
}

void own_tricks(std::uint8_t (&block)[0x35], bool list) { keep_below(block, list ? static_cast<int>(merged_list().base_count + merged_list().added.size()) : 105); }

void pivot_animations(bool on) {
    runtime::HostOptions& host = runtime::host_options();
    if (host.tricks_image == 0 && on != g_pivot_bank) {   // no imported trick in the set: the bank is served for the pivots alone, the tricks stay THPS2's file
        tl::Bytes bank;
        if (on) {
            bank = merged_list().bank;
            std::printf("moves: the pivots' animations %d and %d, a bank of %u bytes\n", g_pivots[0], g_pivots[1], static_cast<unsigned>(bank.size()));
            std::fflush(stdout);
        }
        g_pivot_bank = on;
        host.wide_animations = !bank.empty();
        provide_file("sk2anim.psx", std::move(bank));   // (empty: the game's own again)
    }
    for (std::size_t k = 0; k < std::size(g_pivots); ++k) {
        host.extra_animations[k] = on ? g_pivots[k] : std::uint16_t{0};
    }
}

void usable_tricks(std::uint8_t (&block)[0x35]) {
    if (trick_list_named()) {
        keep_below(block, g_records);
    }
}

std::uint32_t tricks_image_size() {
    return static_cast<std::uint32_t>(runtime::tricks_image_bytes());
}

}  // namespace opentony::kitdll
