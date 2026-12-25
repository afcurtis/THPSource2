#include "song_player.hpp"

#include <algorithm>

#include "hal/ffmpeg/movie_source.h"
#include "platform.hpp"
#include "song_library.hpp"
#include "runtime/adx_audio.hpp"
#include "xa_song.hpp"

namespace fs = std::filesystem;

namespace thpsource2 {
namespace {

// Sound kept ahead: a window being dragged holds the main loop on Windows, and the song should go on
constexpr double kAhead = 8.0;

template <typename DiscSong>
class DiscReader final : public SongReader {
public:
    bool init(const fs::path& path, std::string& error) {
        if (!song_.open(path, error)) {
            return false;
        }
        seconds = song_.seconds();
        rate = song_.rate();
        channels = song_.channels();
        return true;
    }
    bool next(std::vector<std::int16_t>& out) override { return song_.next(out); }
    void jump(double to) override { song_.jump(to); }
    bool jump_step() override { return true; }

private:
    DiscSong song_;
};

class FileSongReader final : public SongReader {
public:
    bool init(const fs::path& path, std::string& error) {
        source_ = opentony::hal::MovieSource::open(utf8_of(path), false, true, error);
        if (!source_) {
            return false;
        }
        const opentony::hal::MovieInfo& info = source_->info();
        if (!info.has_audio || info.audio_rate <= 0 || info.audio_channels <= 0) {
            error = "there is no sound in the song's file";
            return false;
        }
        rate = info.audio_rate;
        channels = info.audio_channels;
        seconds = info.fps_num > 0 ? static_cast<double>(std::max(info.frames, 0)) * info.fps_den / info.fps_num : source_->measure_seconds();
        return true;
    }
    bool next(std::vector<std::int16_t>& out) override { return read(out, static_cast<std::size_t>(std::max(rate / 10, 1))) != 0; }
    void jump(double to) override {
        to_ = static_cast<std::size_t>(std::max(0.0, to) * rate);
        if (source_->seek(to)) {
            at_ = to_;
            return;
        }
        if (to_ < at_) {
            source_->rewind();
            at_ = 0;
        }
    }
    bool jump_step() override {
        scratch_.clear();
        return at_ >= to_ || read(scratch_, std::min(to_ - at_, static_cast<std::size_t>(std::max(rate / 10, 1)))) == 0;
    }

private:
    std::size_t read(std::vector<std::int16_t>& out, std::size_t frames) {
        const std::size_t before = out.size(), each = static_cast<std::size_t>(channels);
        out.resize(before + frames * each);
        const std::size_t got = source_->read_audio(out.data() + before, frames);
        out.resize(before + got * each);
        at_ += got;
        return got;
    }
    std::unique_ptr<opentony::hal::MovieSource> source_;
    std::size_t at_ = 0, to_ = 0;
    std::vector<std::int16_t> scratch_;
};

}  // namespace

std::optional<SoundInfo> read_sound(const fs::path& path) {
    std::string error;
    if (!opentony::hal::MovieSource::available(error)) {
        return std::nullopt;
    }
    const auto source = opentony::hal::MovieSource::open(utf8_of(path), false, true, error);
    if (!source) {
        return SoundInfo{"", "", 0.0, false};
    }
    const double seconds = source->measure_seconds();
    return SoundInfo{source->info().title, source->info().artist, seconds, true};
}

std::unique_ptr<SongReader> SongReader::open(const fs::path& path, bool xa, std::string& error) {
    const auto disc = [&](auto reader) -> std::unique_ptr<SongReader> { return reader->init(path, error) ? std::move(reader) : nullptr; };
    if (xa) {
        return is_adx(path) ? disc(std::make_unique<DiscReader<opentony::runtime::adx::Song>>()) : disc(std::make_unique<DiscReader<XaSong>>());
    }
    auto reader = std::make_unique<FileSongReader>();
    return reader->init(path, error) ? std::move(reader) : nullptr;
}

bool SongPlayer::open(const fs::path& path, bool xa, std::string& error) {
    close();
    auto reader = SongReader::open(path, xa, error);
    if (!reader) {
        return false;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        error = "there is no sound device";
        return false;
    }
    const SDL_AudioSpec spec = {SDL_AUDIO_S16, reader->channels, reader->rate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream_ == nullptr) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        error = "there is no sound device";
        return false;
    }
    reader_ = std::move(reader);
    kept_.assign(static_cast<std::size_t>((kAhead + 2.0) * reader_->rate), 0);
    set_volume(volume_);
    feed();
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void SongPlayer::close() {
    if (stream_ != nullptr) {
        SDL_DestroyAudioStream(stream_);   // and its device
        stream_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    reader_.reset();
    sound_done_ = paused_ = jumping_ = false;
    sound_end_ = jump_to_ = 0.0;
    kept_count_ = 0;
}

double SongPlayer::queued() const {
    const int bytes = stream_ != nullptr ? SDL_GetAudioStreamQueued(stream_) : 0;
    return bytes <= 0 ? 0.0 : static_cast<double>(bytes) / (2.0 * reader_->channels * reader_->rate);
}

double SongPlayer::position() const { return !reader_ ? 0.0 : jumping_ ? jump_to_ : std::clamp(sound_end_ - queued(), 0.0, std::max(reader_->seconds, sound_end_)); }

bool SongPlayer::ended() const { return reader_ != nullptr && !jumping_ && sound_done_ && queued() <= 0.0; }

void SongPlayer::keep() {
    const auto each = static_cast<std::size_t>(reader_->channels);
    for (std::size_t k = 0; k + each <= samples_.size(); k += each) {
        int sum = 0;
        for (std::size_t c = 0; c < each; ++c) {
            sum += samples_[k + c];
        }
        kept_[kept_count_++ % kept_.size()] = static_cast<std::int16_t>(sum / static_cast<int>(each));
    }
}

bool SongPlayer::heard(std::int16_t* out, std::size_t count) const {
    if (!reader_ || jumping_ || kept_.empty()) {
        return false;
    }
    const auto ahead = static_cast<std::size_t>(queued() * reader_->rate);
    if (ahead + count > std::min(kept_count_, kept_.size())) {
        return false;
    }
    const std::size_t from = kept_count_ - ahead - count;
    for (std::size_t k = 0; k < count; ++k) {
        out[k] = kept_[(from + k) % kept_.size()];
    }
    return true;
}

void SongPlayer::feed() {
    const std::uint64_t from = SDL_GetTicksNS();
    while (!sound_done_ && queued() < kAhead && SDL_GetTicksNS() - from < 5'000'000) {   // a little each time: the page goes on being drawn
        samples_.clear();
        if (!reader_->next(samples_) || !SDL_PutAudioStreamData(stream_, samples_.data(), static_cast<int>(samples_.size() * sizeof(std::int16_t)))) {
            sound_done_ = true;
            SDL_FlushAudioStream(stream_);   // or the resampler keeps the last samples and the queue never runs empty
            return;
        }
        keep();
        sound_end_ += static_cast<double>(samples_.size()) / (static_cast<double>(reader_->channels) * reader_->rate);
    }
}

void SongPlayer::tick() {
    if (!reader_) {
        return;
    }
    if (jumping_) {
        const std::uint64_t from = SDL_GetTicksNS();
        bool there = false;
        while (!there && SDL_GetTicksNS() - from < 10'000'000) {
            there = reader_->jump_step();
        }
        if (!there) {
            return;
        }
        jumping_ = false;
        sound_end_ = jump_to_;
        feed();
        if (!paused_) {
            SDL_ResumeAudioStreamDevice(stream_);
        }
        return;
    }
    feed();
}

void SongPlayer::pause(bool on) {
    if (!reader_ || on == paused_) {
        return;
    }
    paused_ = on;
    if (on) {
        SDL_PauseAudioStreamDevice(stream_);
    } else if (!jumping_) {
        SDL_ResumeAudioStreamDevice(stream_);
    }
}

void SongPlayer::jump(double to) {
    if (!reader_) {
        return;
    }
    jump_to_ = std::clamp(to, 0.0, std::max(0.0, reader_->seconds - 0.05));
    jumping_ = true;
    kept_count_ = 0;
    sound_done_ = false;
    SDL_PauseAudioStreamDevice(stream_);
    SDL_ClearAudioStream(stream_);
    reader_->jump(jump_to_);
}

void SongPlayer::set_volume(int percent) {
    volume_ = std::clamp(percent, 0, 100);
    if (stream_ != nullptr) {
        const float part = static_cast<float>(volume_) / 100.0f;
        SDL_SetAudioStreamGain(stream_, part * part);   // squared: even steps to the ear
    }
}

}  // namespace thpsource2
