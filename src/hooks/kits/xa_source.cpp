// A song of an imported PSX disc (Data\Imported\<game>\music\*.xa: 2336-byte CD sectors of XA ADPCM, runtime/xa_audio.hpp) as a MovieSource, so the music seam
// (standalone_movie.cpp) plays it as it plays the game's Bink files. Read a few sectors at a time: a song is 3 to 11 MB.
#include "xa_source.hpp"

#include "../../launcher/music_library.hpp"
#include "../../runtime/xa_audio.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace xa = runtime::xa;

class XaSource final : public hal::MovieSource {
public:
    bool open(const std::string& path, std::string& error) {
        file_.open(music::path_of(path), std::ios::binary);
        if (!file_) {
            error = path + ": cannot be opened";
            return false;
        }
        if (!fill()) {
            error = path + ": no XA sound";
            return false;
        }
        info_.has_audio = true;
        info_.audio_rate = format_.rate;
        info_.audio_channels = format_.channels;
        return true;
    }

    const hal::MovieInfo& info() const override { return info_; }
    bool next_video(hal::VideoFrame&) override { return false; }

    std::size_t read_audio(std::int16_t* out, std::size_t frames) override {
        const std::size_t channels = static_cast<std::size_t>(format_.channels);
        std::size_t done = 0;
        while (done < frames && (at_ < pcm_.size() || fill())) {
            const std::size_t count = std::min(frames - done, (pcm_.size() - at_) / channels);
            std::copy_n(pcm_.data() + at_, count * channels, out + done * channels);
            at_ += count * channels;
            done += count;
        }
        return done;
    }
    std::size_t read_audio_float(float* out, std::size_t frames) override {
        std::vector<std::int16_t> pcm(frames * static_cast<std::size_t>(format_.channels));
        const std::size_t got = read_audio(pcm.data(), frames);
        std::transform(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(got * static_cast<std::size_t>(format_.channels)), out, [](std::int16_t s) { return static_cast<float>(s) / 32768.0f; });
        return got;
    }
    bool rewind() override {
        file_.clear();
        file_.seekg(0);
        decoder_.reset();
        pcm_.clear();
        at_ = 0;
        return static_cast<bool>(file_);
    }

private:
    // The next sectors' sound; false at the end of the file. A sector that is not sound, or of another format than the first, is stepped over
    bool fill() {
        pcm_.clear();
        at_ = 0;
        std::array<std::uint8_t, xa::kSectorBytes> sector;
        for (int k = 0; k < 8 || pcm_.empty(); ++k) {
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
                decoder_.decode(sector.data(), pcm_);
            }
        }
        return !pcm_.empty();
    }

    std::ifstream file_;
    hal::MovieInfo info_;
    xa::Format format_;
    xa::Decoder decoder_;
    std::vector<std::int16_t> pcm_;
    std::size_t at_ = 0;
};

}  // namespace

bool is_xa_file(const std::string& path) { return path.size() > 3 && music::lower(path.substr(path.size() - 3)) == ".xa"; }

std::unique_ptr<hal::MovieSource> open_xa(const std::string& path, std::string& error) {
    auto source = std::make_unique<XaSource>();
    if (!source->open(path, error)) {
        return nullptr;
    }
    return source;
}

}  // namespace opentony::kitdll
