// A song of an imported disc (Data\Imported\<game>\music\: a PSX disc's .xa, 2336-byte CD sectors of XA ADPCM, runtime/xa_audio.hpp; THPS1's Dreamcast disc's .adx,
// runtime/adx_audio.hpp) as a MovieSource, so the music seam
// (standalone_movie.cpp) plays it as it plays the game's Bink files. Read a few sectors at a time: a song is 3 to 11 MB.
#include "xa_source.hpp"

#include "../../launcher/music_library.hpp"
#include "../../runtime/adx_audio.hpp"
#include "../../runtime/xa_audio.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace xa = runtime::xa;

// Sound as a decoder gives it, a piece at a time
class SongSource : public hal::MovieSource {
public:
    const hal::MovieInfo& info() const override { return info_; }
    bool next_video(hal::VideoFrame&) override { return false; }

    std::size_t read_audio(std::int16_t* out, std::size_t frames) override {
        const auto channels = static_cast<std::size_t>(info_.audio_channels);
        std::size_t done = 0;
        while (done < frames && (at_ < pcm_.size() || refill())) {
            const std::size_t count = std::min(frames - done, (pcm_.size() - at_) / channels);
            std::copy_n(pcm_.data() + at_, count * channels, out + done * channels);
            at_ += count * channels;
            done += count;
        }
        return done;
    }
    std::size_t read_audio_float(float* out, std::size_t frames) override {
        const auto channels = static_cast<std::size_t>(info_.audio_channels);
        std::vector<std::int16_t> pcm(frames * channels);
        const std::size_t got = read_audio(pcm.data(), frames);
        std::transform(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(got * channels), out, [](std::int16_t s) { return static_cast<float>(s) / 32768.0f; });
        return got;
    }
    bool rewind() override {
        pcm_.clear();
        at_ = 0;
        return restart();
    }

protected:
    virtual bool fill(std::vector<std::int16_t>& pcm) = 0;   // the next piece behind `pcm`; false at the end of the file
    virtual bool restart() = 0;
    bool refill() {
        pcm_.clear();
        at_ = 0;
        return fill(pcm_);
    }
    void sound(int rate, int channels) {
        info_.has_audio = true;
        info_.audio_rate = rate;
        info_.audio_channels = channels;
    }

private:
    hal::MovieInfo info_;
    std::vector<std::int16_t> pcm_;
    std::size_t at_ = 0;
};

class XaSource final : public SongSource {
public:
    bool open(const std::string& path, std::string& error) {
        file_.open(music::path_of(path), std::ios::binary);
        if (!file_) {
            error = path + ": cannot be opened";
            return false;
        }
        if (!refill()) {
            error = path + ": no XA sound";
            return false;
        }
        sound(format_.rate, format_.channels);
        return true;
    }

private:
    // A few sectors' sound. A sector that is not sound, or of another format than the first, is stepped over
    bool fill(std::vector<std::int16_t>& pcm) override {
        std::array<std::uint8_t, xa::kSectorBytes> sector;
        for (int k = 0; k < 8 || pcm.empty(); ++k) {
            if (!file_.read(reinterpret_cast<char*>(sector.data()), static_cast<std::streamsize>(sector.size()))) {
                break;
            }
            xa::Format format;
            if (!xa::sector_format(sector.data(), format)) {
                continue;
            }
            if (format_.rate == 0) {
                format_ = format;
            }
            if (format == format_) {
                decoder_.decode(sector.data(), pcm);
            }
        }
        return !pcm.empty();
    }
    bool restart() override {
        file_.clear();
        file_.seekg(0);
        decoder_.reset();
        return static_cast<bool>(file_);
    }

    std::ifstream file_;
    xa::Format format_;
    xa::Decoder decoder_;
};

class AdxSource final : public SongSource {
public:
    bool open(const std::string& path, std::string& error) {
        if (!song_.open(music::path_of(path), error)) {
            error = path + ": " + error;
            return false;
        }
        sound(song_.rate(), song_.channels());
        return true;
    }

private:
    bool fill(std::vector<std::int16_t>& pcm) override { return song_.next(pcm); }
    bool restart() override {
        song_.jump(0.0);
        return true;
    }
    runtime::adx::Song song_;
};

bool ends_in(const std::string& path, const std::string& ending) { return path.size() > ending.size() && music::lower(path.substr(path.size() - ending.size())) == ending; }

template <typename Source>
std::unique_ptr<hal::MovieSource> open_as(const std::string& path, std::string& error) {
    auto source = std::make_unique<Source>();
    if (!source->open(path, error)) {
        return nullptr;
    }
    return source;
}

}  // namespace

bool is_disc_song(const std::string& path) { return ends_in(path, ".xa") || ends_in(path, ".adx"); }

std::unique_ptr<hal::MovieSource> open_disc_song(const std::string& path, std::string& error) {
    return ends_in(path, ".adx") ? open_as<AdxSource>(path, error) : open_as<XaSource>(path, error);
}

}  // namespace opentony::kitdll
