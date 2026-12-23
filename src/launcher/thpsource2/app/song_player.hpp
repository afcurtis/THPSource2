// The launcher's music player (plans LauncherMusic.md M2; docs/launcher/home.md "Music"): one song at a time, a disc's .xa (core/xa_song.hpp) or a Bink file (FFmpeg, its sound alone),
// on SDL's sound. On the window's thread: tick() each time round the main loop, also while the window is minimised. What plays next is main.cpp's (SongQueue).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace thpsource2 {

class SongReader {
public:
    virtual ~SongReader() = default;
    static std::unique_ptr<SongReader> open(const std::filesystem::path& path, bool xa, std::string& error);
    double seconds = 0.0;
    int rate = 0, channels = 0;
    virtual bool next(std::vector<std::int16_t>& out) = 0;   // appends about a tenth of a second or less; false at the end
    // A jump: jump() names the moment, then jump_step() until it says true (a Bink file is only read forward)
    virtual void jump(double to) = 0;
    virtual bool jump_step() = 0;
};

class SongPlayer {
public:
    ~SongPlayer() { close(); }
    bool open(const std::filesystem::path& path, bool xa, std::string& error);
    void close();
    [[nodiscard]] bool active() const { return reader_ != nullptr; }
    void tick();
    void pause(bool on);
    [[nodiscard]] bool paused() const { return paused_; }
    void jump(double to);
    [[nodiscard]] bool jumping() const { return jumping_; }
    void set_volume(int percent);   // 0..100
    [[nodiscard]] double position() const;
    [[nodiscard]] double seconds() const { return reader_ ? reader_->seconds : 0.0; }
    [[nodiscard]] bool ended() const;

private:
    void feed();
    [[nodiscard]] double queued() const;   // seconds of sound not yet taken by the device

    std::unique_ptr<SongReader> reader_;
    SDL_AudioStream* stream_ = nullptr;
    bool sound_done_ = false;   // all of it is in the stream
    double sound_end_ = 0.0;    // the song's moment the stream's end is at
    double jump_to_ = 0.0;
    bool paused_ = false, jumping_ = false;
    int volume_ = 80;
    std::vector<std::int16_t> samples_;
};

}  // namespace thpsource2
