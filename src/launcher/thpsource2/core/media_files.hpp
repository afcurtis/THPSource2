// Settings > System, Storage: how much the movies and the songs take, and their deletion. A disc's go whole (Data\Imported\<set>\films, \music), its manifest then says "deleted";
// of the PC game's only what the Movies page and the music player list: its level clips and the menus' and levels' sounds (LTIX00 to 09) stay. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace thpsource2 {

enum class Media : int { Movies, Music, Count };

// `own_game`: the game folder when it is the install's own (Data\Game), else empty: an installed game elsewhere is never touched. `imported`: Data\Imported
std::vector<std::filesystem::path> media_files(Media media, const std::filesystem::path& own_game, const std::filesystem::path& imported);
std::uint64_t files_bytes(const std::vector<std::filesystem::path>& files);
std::uint64_t folder_bytes(const std::filesystem::path& folder);   // with all under it; links are not followed

// Storage's rows: game + movies + music is the whole; the player's own songs (`own_songs`, Mods\Music) are in none of them
struct StorageSizes {
    std::uint64_t game = 0, movies = 0, music = 0;
    [[nodiscard]] std::uint64_t whole() const { return game + movies + music; }
};
StorageSizes storage_sizes(const std::filesystem::path& install, const std::filesystem::path& own_game, const std::filesystem::path& imported, const std::filesystem::path& own_songs);

// False with the first reason when a file could not be deleted (the others are)
bool delete_media(Media media, const std::filesystem::path& own_game, const std::filesystem::path& imported, std::string& error);

}  // namespace thpsource2
