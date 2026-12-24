// THPSource2 launcher: the free room a disc or the game's files need, asked before anything is written (use_level_disc, prepare_import and start_import in app/main.cpp).
// Header only. What each needs: ps1_import_room (neversoft_wad.hpp), import_room (game_files.hpp)
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>

namespace thpsource2 {

// The free room of the disk that holds `path`, which need not exist yet. The largest number when the system does not say: nothing is refused on a guess
inline std::uint64_t free_room(std::filesystem::path path) {
    for (std::error_code ec; !path.empty(); path = path.parent_path()) {
        if (std::filesystem::exists(path, ec)) {
            const std::filesystem::space_info space = std::filesystem::space(path, ec);
            return ec || space.available == static_cast<std::uintmax_t>(-1) ? (std::numeric_limits<std::uint64_t>::max)() : static_cast<std::uint64_t>(space.available);
        }
        if (path == path.parent_path()) {
            break;
        }
    }
    return (std::numeric_limits<std::uint64_t>::max)();
}

// "640 MB", "1.3 GB"; `up`: what is needed is never said too small, what is free never too large
inline std::string room_text(std::uint64_t bytes, bool up) {
    constexpr std::uint64_t kMb = 1u << 20;
    const std::uint64_t mb = (bytes + (up ? kMb - 1 : 0)) / kMb;
    if (mb < 1000) {
        return std::to_string(mb) + " MB";
    }
    const std::uint64_t tenths = (mb * 10 + (up ? 1023 : 0)) / 1024;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " GB";
}

// Why `what` ("THPS3", a file's name) cannot be added with `free` bytes left; empty when there is room
inline std::string room_problem(const std::string& what, std::uint64_t need, std::uint64_t free) {
    return free >= need ? std::string() : "Not enough free space to add " + what + ". It needs " + room_text(need, true) + " and " + room_text(free, false) + " is free.";
}

}  // namespace thpsource2
