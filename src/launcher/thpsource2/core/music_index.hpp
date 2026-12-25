// The player's own songs, listed in the background (docs/launcher/audio.md "Custom soundtrack"): the packs of Mods\Music and the folders the player added, each song's title, band and length
// from its tags. A library of thousands is listed at once by file name; the tags fill in as they are read and are kept in a cache file. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "launcher/music_library.hpp"

namespace thpsource2 {

struct SoundInfo {
    std::string title, artist;   // the tags as the file has them
    double seconds = 0.0;
    bool playable = true;
};
// Reads one sound file, on the index's thread; nothing when no file can be read now (the decoder is missing)
using SoundReader = std::function<std::optional<SoundInfo>(const std::filesystem::path&)>;

class MusicIndex {
public:
    struct Shown {
        std::vector<opentony::music::Folder> packs;   // Mods\Music's
        std::vector<opentony::music::Folder> added;   // the player's folders, in the order given
        bool listing = false;                         // the folders are still being walked
        bool reading = false;                         // or the tags read
    };
    MusicIndex() = default;
    MusicIndex(const MusicIndex&) = delete;
    MusicIndex& operator=(const MusicIndex&) = delete;
    ~MusicIndex() { stop(); }

    // Lists again from the start. `folders`: the added ones, UTF-8
    void start(std::filesystem::path root, std::vector<std::string> folders, std::filesystem::path cache, SoundReader reader);
    void stop();
    [[nodiscard]] bool started() const { return state_ != nullptr; }
    bool take(Shown& out);   // true with what is new since the last take
    void wait(double seconds, bool tags = true);   // until all is read (or only listed), at most that long

private:
    struct State;
    static void run(const std::shared_ptr<State>& state);
    std::shared_ptr<State> state_;
};

}  // namespace thpsource2
