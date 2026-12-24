// One film of the Films page (plans PSXAssets.md A13), whichever kind of file: a PSX disc's .str (core/psx_film.hpp) or the PC game's Bink .dat
// and THPS1's Dreamcast .sfd (FFmpeg through src/hal/ffmpeg/movie_source.h). Pictures as RGBA and sound as 16-bit samples, both in order from the start or from the last jump. No SDL.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace thpsource2 {

struct FilmPicture {
    double at = 0.0;   // seconds from the film's start
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};

class FilmReader {
public:
    virtual ~FilmReader() = default;
    static std::unique_ptr<FilmReader> open(const std::filesystem::path& path, bool psx, std::string& error);

    int width = 0, height = 0;
    double seconds = 0.0;
    std::size_t picture_count = 0;
    int rate = 0, channels = 0;   // 0: silent

    // The next picture; false at the end. A damaged one is left out
    virtual bool next_picture(FilmPicture& out) = 0;
    // Appends some of the sound that follows (about a tenth of a second); false at the end
    virtual bool next_sound(std::vector<std::int16_t>& out) = 0;

    // A jump: jump() names the moment, then jump_step() until it says true. A Bink film can only be read forward, so its jump takes several short steps
    virtual void jump(double to) = 0;
    virtual bool jump_step() = 0;
};

// The picture of a film's tile, at most 320 wide: of a few moments the one with the most to see. `stop` ends it early (false then)
bool film_tile(const std::filesystem::path& path, bool psx, const std::function<bool()>& stop, FilmPicture& out);

}  // namespace thpsource2
