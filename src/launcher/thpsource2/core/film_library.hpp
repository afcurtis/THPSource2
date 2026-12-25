// The Films page's list (plans PSXAssets.md A13): THPS2's films (the PC game's med\Movies, Bink) and those of the imported discs (THPS1's Dreamcast
// one: films\*.sfd, sfd_film.hpp; THPS3's and THPS4's: films\*.str, psx_film.hpp), with their names and kinds. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace thpsource2 {

enum class FilmKind : int { Skaters, Bails, Music, Intros, Count };   // Intros: with the logos, and what is none of the others
extern const char* const kFilmKindNames[static_cast<int>(FilmKind::Count)];

struct FilmEntry {
    int game = 0;                 // 1..4
    FilmKind kind = FilmKind::Intros;
    std::string name;             // "Tony Hawk", "Goldfinger - Superman"
    std::filesystem::path path;
    [[nodiscard]] bool psx() const { return game == 3 || game == 4; }   // a .str; the others are FFmpeg's
};

// What is there, by game, each game's intro first and its publisher's and studios' logos last. `game_folder`: the PC game's; `imported`: Data\Imported
std::vector<FilmEntry> list_films(const std::filesystem::path& game_folder, const std::filesystem::path& imported);

// A file of the PC game's movies folder (its name without the extension, any case) that the list has: not its levels' clips
bool is_game_film(std::string stem);

// The places in `all` for the filters: `game` 0 All or 1..4, `kind` 0 All or a FilmKind + 1
std::vector<int> filter_films(const std::vector<FilmEntry>& all, int game, int kind);

}  // namespace thpsource2
