#include "film_player.hpp"

#include <algorithm>
#include <cmath>

#include "hal/ffmpeg/movie_source.h"

namespace thpsource2 {

// ---- the player ----

bool FilmPlayer::open(SDL_Renderer* renderer, const std::filesystem::path& path, bool psx, std::string& error) {
    close();
    reader_ = FilmReader::open(path, psx, error);
    if (!reader_) {
        return false;
    }
    renderer_ = renderer;
    if (reader_->rate != 0) {   // no sound device: the film plays by the clock, silent
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            const SDL_AudioSpec spec = {SDL_AUDIO_S16, reader_->channels, reader_->rate};
            stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (stream_ != nullptr) {
                set_volume(volume_);
                feed();
                SDL_ResumeAudioStreamDevice(stream_);
            } else {
                SDL_QuitSubSystem(SDL_INIT_AUDIO);
            }
        }
    }
    last_tick_ = SDL_GetTicksNS();
    return true;
}

void FilmPlayer::close() {
    drop_sound();
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    texture_w_ = texture_h_ = 0;
    reader_.reset();
    shown_ = have_next_ = pictures_done_ = sound_done_ = paused_ = ended_ = jumping_ = false;
    position_ = jump_to_ = sound_end_ = last_queued_ = stuck_ = 0.0;
}

void FilmPlayer::drop_sound() {
    if (stream_ != nullptr) {
        SDL_DestroyAudioStream(stream_);   // and its device
        stream_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

double FilmPlayer::queued() const {
    const int bytes = stream_ != nullptr ? SDL_GetAudioStreamQueued(stream_) : 0;
    return bytes <= 0 ? 0.0 : static_cast<double>(bytes) / (2.0 * reader_->channels * reader_->rate);
}

void FilmPlayer::feed() {
    if (stream_ == nullptr || sound_done_) {
        return;
    }
    while (queued() < 0.6) {
        samples_.clear();
        if (!reader_->next_sound(samples_)) {
            sound_done_ = true;
            SDL_FlushAudioStream(stream_);   // or the resampler keeps the last samples and the queue never runs empty
            return;
        }
        if (!SDL_PutAudioStreamData(stream_, samples_.data(), static_cast<int>(samples_.size() * sizeof(std::int16_t)))) {
            drop_sound();
            return;
        }
        sound_end_ += static_cast<double>(samples_.size()) / (static_cast<double>(reader_->channels) * reader_->rate);
    }
}

void FilmPlayer::show(const FilmPicture& picture) {
    if (texture_ == nullptr || picture.width != texture_w_ || picture.height != texture_h_) {
        if (texture_ != nullptr) {
            SDL_DestroyTexture(texture_);
        }
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, picture.width, picture.height);
        texture_w_ = picture.width;
        texture_h_ = picture.height;
        if (texture_ != nullptr) {
            SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_LINEAR);
        }
    }
    shown_ = texture_ != nullptr && SDL_UpdateTexture(texture_, nullptr, picture.rgba.data(), picture.width * 4);
}

void FilmPlayer::pause(bool on) {
    if (!reader_ || on == paused_) {
        return;
    }
    paused_ = on;
    stuck_ = 0.0;
    if (stream_ != nullptr) {
        on ? SDL_PauseAudioStreamDevice(stream_) : SDL_ResumeAudioStreamDevice(stream_);
    }
}

void FilmPlayer::jump(double to) {
    if (!reader_) {
        return;
    }
    jump_to_ = std::clamp(to, 0.0, std::max(0.0, reader_->seconds - 0.05));
    jumping_ = true;
    ended_ = false;
    have_next_ = pictures_done_ = sound_done_ = false;
    if (stream_ != nullptr) {
        SDL_PauseAudioStreamDevice(stream_);
        SDL_ClearAudioStream(stream_);
    }
    reader_->jump(jump_to_);
}

void FilmPlayer::set_volume(int percent) {
    volume_ = std::clamp(percent, 0, 100);
    if (stream_ != nullptr) {
        const float part = static_cast<float>(volume_) / 100.0f;
        SDL_SetAudioStreamGain(stream_, part * part);   // squared: even steps to the ear
    }
}

void FilmPlayer::tick() {
    if (!reader_) {
        return;
    }
    const std::uint64_t now = SDL_GetTicksNS();
    const double passed = std::min(static_cast<double>(now - last_tick_) / 1e9, 0.1);   // a held window (dragged, minimised) does not run the film on
    last_tick_ = now;
    const auto spent = [now] { return static_cast<double>(SDL_GetTicksNS() - now) / 1e6; };
    if (jumping_) {
        bool there = false;
        while (!there && spent() < 10.0) {
            there = reader_->jump_step();
        }
        if (!there) {
            return;
        }
        jumping_ = false;
        position_ = sound_end_ = jump_to_;
        last_queued_ = stuck_ = 0.0;
        shown_ = false;   // the picture there, also while paused
        feed();
        if (stream_ != nullptr && !paused_) {
            SDL_ResumeAudioStreamDevice(stream_);
        }
    } else if (!paused_ && !ended_) {
        feed();
        position_ += passed;
        if (stream_ != nullptr) {
            const double waiting = queued();
            if (waiting > 0.0) {   // the sound leads; small differences (the device takes it in pieces) are evened out, not jumped
                stuck_ = waiting == last_queued_ ? stuck_ + passed : 0.0;
                last_queued_ = waiting;
                const double heard = sound_end_ - waiting;
                position_ = std::fabs(heard - position_) > 0.12 ? heard : position_ + (heard - position_) * 0.1;
                if (stuck_ > 2.0) {   // a device that takes nothing: on by the clock
                    drop_sound();
                }
            }
        }
        position_ = std::min(position_, reader_->seconds);
    }
    // the pictures due, the last of them shown
    FilmPicture due;
    bool any = false;
    while (!pictures_done_) {
        if (!have_next_) {
            have_next_ = reader_->next_picture(next_);
            pictures_done_ = !have_next_;
            continue;
        }
        if (next_.at > position_ + 1e-6 && (shown_ || any)) {
            break;
        }
        std::swap(due, next_);
        have_next_ = false;
        any = true;
        if (spent() > 30.0) {   // far behind: catch up over several frames
            break;
        }
    }
    if (any) {
        show(due);
    }
    if (!paused_ && position_ >= reader_->seconds - 1e-3 && !have_next_) {
        ended_ = true;
    }
}

// ---- the tiles ----

SDL_Texture* FilmTiles::texture(SDL_Renderer* renderer, const std::filesystem::path& path, bool psx, int& width, int& height) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        while (!done_.empty() && made_ < 8) {
            Job job = std::move(done_.front());
            done_.pop_front();
            if (job.round != round_) {
                continue;
            }
            Tile& tile = tiles_[job.path];
            tile.done = true;
            if (job.ok) {
                ++made_;
                tile.width = job.picture.width;
                tile.height = job.picture.height;
                tile.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, tile.width, tile.height);
                if (tile.texture != nullptr) {
                    SDL_UpdateTexture(tile.texture, nullptr, job.picture.rgba.data(), tile.width * 4);
                    SDL_SetTextureBlendMode(tile.texture, SDL_BLENDMODE_NONE);
                    SDL_SetTextureScaleMode(tile.texture, SDL_SCALEMODE_LINEAR);
                }
            }
        }
    }
    Tile& tile = tiles_[path];
    if (!tile.asked) {
        tile.asked = true;
        std::string detail;
        (void)opentony::hal::MovieSource::available(detail);   // the libraries load once, on this thread
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            asked_.push_back({path, psx, round_, false, {}});
        }
        if (!thread_.joinable()) {
            stopping_ = false;
            thread_ = std::thread([this] { work(); });
        }
        wake_.notify_one();
    }
    width = tile.width;
    height = tile.height;
    return tile.texture;
}

bool FilmTiles::busy() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return working_ || !asked_.empty() || !done_.empty();
}

void FilmTiles::work() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return stopping_ || !asked_.empty(); });
        if (stopping_) {
            return;
        }
        Job job = std::move(asked_.front());
        asked_.pop_front();
        working_ = true;
        lock.unlock();
        job.ok = film_tile(
            job.path, job.psx,
            [this, round = job.round] {
                const std::lock_guard<std::mutex> look(mutex_);
                return stopping_ || round != round_;
            },
            job.picture);
        lock.lock();
        working_ = false;
        done_.push_back(std::move(job));
    }
}

void FilmTiles::forget() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        asked_.clear();
        done_.clear();
        ++round_;
    }
    for (const auto& [path, tile] : tiles_) {
        if (tile.texture != nullptr) {
            SDL_DestroyTexture(tile.texture);
        }
    }
    tiles_.clear();
}

void FilmTiles::stop() {
    if (thread_.joinable()) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_all();
        thread_.join();
    }
    forget();
}

}  // namespace thpsource2
