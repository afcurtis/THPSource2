// The Extras page's player and its tiles' pictures (plans PSXAssets.md A13; docs/launcher/home.md "Extras"), on SDL's renderer and sound. The page itself is
// main.cpp's extras_page. Everything but the tiles' decoding runs on the window's thread, a little each frame.
#pragma once

#include <SDL3/SDL.h>

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "film_reader.hpp"

namespace thpsource2 {

class FilmPlayer {
public:
    ~FilmPlayer() { close(); }
    bool open(SDL_Renderer* renderer, const std::filesystem::path& path, bool psx, std::string& error);
    void close();
    [[nodiscard]] bool active() const { return reader_ != nullptr; }

    void tick();   // once a frame
    void pause(bool on);
    [[nodiscard]] bool paused() const { return paused_; }
    void jump(double to);
    void set_volume(int percent);   // 0..100

    [[nodiscard]] double position() const { return jumping_ ? jump_to_ : position_; }
    [[nodiscard]] double seconds() const { return reader_ ? reader_->seconds : 0.0; }
    [[nodiscard]] bool ended() const { return ended_; }
    [[nodiscard]] bool jumping() const { return jumping_; }
    [[nodiscard]] SDL_Texture* texture() const { return shown_ ? texture_ : nullptr; }
    [[nodiscard]] int width() const { return reader_ ? reader_->width : 0; }
    [[nodiscard]] int height() const { return reader_ ? reader_->height : 0; }
    [[nodiscard]] bool sounding() const { return stream_ != nullptr; }

private:
    void feed();
    void show(const FilmPicture& picture);
    void drop_sound();
    [[nodiscard]] double queued() const;   // seconds of sound not yet taken by the device

    std::unique_ptr<FilmReader> reader_;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    int texture_w_ = 0, texture_h_ = 0;
    bool shown_ = false;
    FilmPicture next_;
    bool have_next_ = false, pictures_done_ = false;
    SDL_AudioStream* stream_ = nullptr;
    bool sound_done_ = false;     // all of it is in the stream
    double sound_end_ = 0.0;      // the film's moment the stream's end is at
    double last_queued_ = 0.0, stuck_ = 0.0;
    int volume_ = 80;
    bool paused_ = false, ended_ = false, jumping_ = false;
    double position_ = 0.0, jump_to_ = 0.0;
    std::uint64_t last_tick_ = 0;
    std::vector<std::int16_t> samples_;
};

// The tiles' pictures, read by a thread of their own in the order the page asks for them
class FilmTiles {
public:
    ~FilmTiles() { stop(); }
    // The picture, or null while it is not read yet (then it is asked for) or when the film has none
    SDL_Texture* texture(SDL_Renderer* renderer, const std::filesystem::path& path, bool psx, int& width, int& height);
    void next_frame() { made_ = 0; }
    [[nodiscard]] bool busy();
    void forget();   // the textures and what was asked for (the thread stays)
    void stop();

private:
    struct Tile {
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0;
        bool asked = false, done = false;
    };
    struct Job {
        std::filesystem::path path;
        bool psx = false;
        unsigned round = 0;
        bool ok = false;
        FilmPicture picture;
    };
    void work();
    std::map<std::filesystem::path, Tile> tiles_;
    int made_ = 0;   // textures this frame
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> asked_, done_;
    bool working_ = false, stopping_ = false;
    unsigned round_ = 0;   // forget() raises it: what is still on the way is thrown away
};

}  // namespace thpsource2
