// The launcher's music player (plans LauncherMusic.md M2; docs/launcher/home.md "Music"): one song at a time, a disc's .xa (core/xa_song.hpp) or a file FFmpeg reads (Bink, or the player's own MP3 and the like),
// on SDL's sound. On the window's thread: tick() each time round the main loop, also while the window is minimised. What plays next is main.cpp's (SongQueue).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "music_index.hpp"

namespace thpsource2 {

std::optional<SoundInfo> read_sound(const std::filesystem::path& path);   // a sound file's tags and length (MusicIndex's reader, on its thread)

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
    [[nodiscard]] int rate() const { return reader_ ? reader_->rate : 0; }
    // The last `count` samples heard up to now, its channels as one (the level bars); false when there are none (a jump, the start)
    bool heard(std::int16_t* out, std::size_t count) const;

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
    void keep();
    std::vector<std::int16_t> kept_;   // a ring of the newest sound given to the stream, one channel: what is queued and a little of what was heard
    std::size_t kept_count_ = 0;       // samples put in it since the start or the last jump
};

}  // namespace thpsource2
