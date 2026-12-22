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

#include <cstdio>
#include <cstdlib>
#include <string>

namespace opentony::kitdll {
namespace {

namespace tl = runtime::trick_list;

int g_records = 105;   // THPS2's own; the list in play has this many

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

}  // namespace

bool trick_list_named() {
    const char* text = std::getenv("OT_TRICK_LIST");
    return text != nullptr && *text != '\0';
}

void install_trick_list() {
    if (!trick_list_named() || !(game_options().has_quick_tricks || split_options().has_p2_tricks)) {
        return;
    }
    tl::Bytes tricks, bank;
    if (!read_data_file("data/tricks.bin", tricks) || !read_data_file("data/sk2anim.psx", bank)) {
        std::printf("tricks: the game's own trick files are not there; no imported tricks\n");
        std::fflush(stdout);
        return;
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
    const auto wanted = static_cast<std::uint32_t>(std::strtoul(std::getenv("OT_TRICK_LIST"), nullptr, 16));
    if (list.tricks.empty() || list.hash != wanted) {   // (a mod's own TRICKS.BIN or SK2ANIM.PSX, a disc taken away since: another list than the set's numbers are of)
        std::printf("tricks: %s; the imported tricks are left out\n", list.tricks.empty() ? "no merged list" : "the merged list is not the launcher's");
        std::fflush(stdout);
        return;
    }
    runtime::HostOptions& host = runtime::host_options();
    host.tricks_image = static_cast<std::uint32_t>(list.tricks.size());
    host.wide_animations = true;
    g_records = static_cast<int>(list.base_count + list.added.size());
    std::printf("tricks: one list of %d (THPS2's %d), %d animations from discs, %u + %u bytes\n", g_records, static_cast<int>(list.base_count), static_cast<int>(list.animations.size()),
                static_cast<unsigned>(list.tricks.size()), static_cast<unsigned>(list.bank.size()));
    std::fflush(stdout);
    provide_file("tricks.bin", std::move(list.tricks));
    provide_file("sk2anim.psx", std::move(list.bank));
}

void usable_tricks(std::uint8_t (&block)[0x35]) {
    if (!trick_list_named()) {
        return;
    }
    for (int k = 0; k < 0x30; ++k) {
        if (block[k] != runtime::kBindingEmpty && block[k] >= g_records) {
            block[k] = runtime::kBindingEmpty;
            if (k >= static_cast<int>(runtime::kBindingSpecialRecords)) {
                block[k + 5] = runtime::kBindingEmpty;
            }
        }
    }
}

std::uint32_t tricks_image_size() {
    return static_cast<std::uint32_t>(runtime::tricks_image_bytes());
}

}  // namespace opentony::kitdll
