// The music player's albums (plans LauncherMusic.md M2; docs/launcher/home.md "Music") and the order their songs play in. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace opentony::music {
struct Folder;
}

namespace thpsource2 {

struct Song {
    std::string title, band;   // the band may be empty (a pack without a pack.ini)
    std::filesystem::path path;
    bool xa = false;           // a disc's .xa (xa_song.hpp) or .adx (runtime/adx_audio.hpp), else a file FFmpeg reads (Bink, or the player's MP3 and the like)
    double seconds = 0.0;      // 0: not known
};
struct Album {
    std::string name;
    std::vector<Song> songs;
};

// Audio > Custom soundtrack > Add folder: `chosen` onto the list of added folders (`dirs`; `off`: the folders not ticked). One that is there, or inside one that is or inside
// Mods\Music, is not added; those on the list that it holds go
enum class FolderAdded { Yes, Already, BadName };
FolderAdded add_song_folder(const std::filesystem::path& chosen, const std::filesystem::path& music_root, std::vector<std::string>& dirs, std::vector<std::string>& off);

// THPS1 to THPS4 as far as they are there. The songs switched off in Audio > Soundtracks too: those ticks are the game's. `game_folder`: the PC game's; `imported`: Data\Imported
// (empty: no discs)
std::vector<Album> game_albums(const std::filesystem::path& game_folder, const std::filesystem::path& imported);
// The PC game's songs that are there, by track (16 to 30)
std::vector<int> game_song_tracks(const std::filesystem::path& game_folder);
// `games`, then the player's own folders with songs in them (music_index.hpp), and in front of them "All songs" when there are several
std::vector<Album> with_packs(std::vector<Album> games, const std::vector<opentony::music::Folder>& packs);

[[nodiscard]] bool is_adx(const std::filesystem::path& path);   // which of the two a disc's song is
// A song's length without decoding it; 0 when the file does not say
double song_seconds(const std::filesystem::path& path, bool xa);

enum class SongRepeat : int { Off, All, One, Count };

// The order an album is played in: places 0..size-1
class SongQueue {
public:
    void start(std::size_t size, std::size_t at, bool shuffle, std::uint32_t seed);
    void clear() { order_.clear(); place_ = 0; }
    void shuffle(bool on, std::uint32_t seed);   // the song playing stays; with it on, every other one is still to come
    // One on (1) or back (-1), round at the ends. By itself (a song ended) it stops at the last one unless `repeat` is All; One stays on the song. False: stop
    bool step(int by, bool by_itself, SongRepeat repeat);
    [[nodiscard]] bool empty() const { return order_.empty(); }
    [[nodiscard]] std::size_t size() const { return order_.size(); }
    [[nodiscard]] std::size_t current() const { return order_.empty() ? 0 : order_[place_]; }

private:
    std::vector<std::size_t> order_;
    std::size_t place_ = 0;
};

}  // namespace thpsource2
