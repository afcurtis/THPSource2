#include "film_reader.hpp"

#include <algorithm>
#include <cmath>

#include "hal/ffmpeg/movie_source.h"
#include "hal/video.h"
#include "platform.hpp"
#include "psx_film.hpp"
#include "sfd_film.hpp"

namespace fs = std::filesystem;

namespace thpsource2 {
namespace {

class PsxReader final : public FilmReader {
public:
    bool init(const fs::path& path, std::string& error) {
        if (!film_.open(path, error)) {
            return false;
        }
        width = film_.width;
        height = film_.height;
        seconds = film_.seconds();
        picture_count = film_.pictures();
        rate = film_.sound.rate;
        channels = film_.sound.channels;
        return true;
    }
    bool next_picture(FilmPicture& out) override {
        while (picture_ < film_.pictures()) {
            const std::size_t k = picture_++;
            if (film_.picture(k, planes_)) {
                out.at = film_.starts(k);
                out.width = planes_.width;
                out.height = planes_.height;
                psx::to_rgba(planes_, out.rgba);
                return true;
            }
        }
        return false;
    }
    bool next_sound(std::vector<std::int16_t>& out) override {
        while (sector_ < film_.sound_sectors()) {
            const std::size_t before = out.size();
            const std::size_t skip = std::exchange(skip_, 0) * static_cast<std::size_t>(channels);
            if (film_.sound_sector(sector_++, out)) {
                out.erase(out.begin() + static_cast<std::ptrdiff_t>(before), out.begin() + static_cast<std::ptrdiff_t>(std::min(before + skip, out.size())));
                return true;
            }
        }
        return false;
    }
    void jump(double to) override {
        picture_ = 0;   // the one showing at that moment
        for (std::size_t low = 0, high = film_.pictures(); low < high;) {
            const std::size_t middle = (low + high) / 2;
            if (film_.starts(middle) <= to) {
                picture_ = middle;
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        film_.reset_sound();
        if (rate != 0) {
            const std::size_t each = film_.sound.frames_per_sector();
            const auto sample = static_cast<std::size_t>(std::max(0.0, to) * rate);
            sector_ = sample / each;
            skip_ = sample % each;
        }
    }
    bool jump_step() override { return true; }

private:
    psx::Film film_;
    psx::Picture planes_;
    std::size_t picture_ = 0, sector_ = 0, skip_ = 0;
};

// Bink, and THPS1's Dreamcast films (.sfd): both through FFmpeg, which reads forward only
class BinkReader final : public FilmReader {
public:
    bool init(const fs::path& path, std::string& error) {
        path_ = path;
        source_ = opentony::hal::MovieSource::open(utf8_of(path), true, true, error);
        if (!source_) {
            return false;
        }
        opentony::hal::MovieInfo info = source_->info();
        const auto extension = path.extension().native();
        sofdec_ = extension.size() == 4 && (extension[1] | 0x20) == 's' && (extension[2] | 0x20) == 'f' && (extension[3] | 0x20) == 'd';
        if (sofdec_) {   // FFmpeg only estimates its length
            SfdInfo film;
            if (!sfd_info(path, film)) {
                error = "there is no picture in the movie's file";
                return false;
            }
            info.frames = static_cast<std::int32_t>(std::min<std::size_t>(film.pictures, 1u << 24));
            info.fps_num = film.rate_num;
            info.fps_den = film.rate_den;
        }
        if (!info.has_video || info.width <= 0 || info.height <= 0 || info.width > 4096 || info.height > 4096 || info.fps_num <= 0 || info.fps_den <= 0) {
            error = "there is no picture in the movie's file";
            return false;
        }
        width = info.width;
        height = info.height;
        each_ = static_cast<double>(info.fps_den) / info.fps_num;
        picture_count = static_cast<std::size_t>(std::max(info.frames, 0));
        seconds = static_cast<double>(picture_count) * each_;
        if (info.has_audio && info.audio_rate > 0 && info.audio_channels > 0) {
            rate = info.audio_rate;
            channels = info.audio_channels;
        }
        return true;
    }
    bool next_picture(FilmPicture& out) override {
        opentony::hal::VideoFrame frame;
        if (!source_->next_video(frame)) {
            return false;
        }
        out.at = static_cast<double>(picture_++) * each_;
        out.width = frame.width;
        out.height = frame.height;
        out.rgba.resize(static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(frame.height) * 4);
        opentony::hal::convert_to_pixels(frame, OT_HAL_PIXEL_ARGB8888, out.rgba.data(), frame.width * 4);
        for (std::size_t k = 0; k + 3 < out.rgba.size(); k += 4) {   // B, G, R, A in memory
            std::swap(out.rgba[k], out.rgba[k + 2]);
            out.rgba[k + 3] = 255;
        }
        return true;
    }
    bool next_sound(std::vector<std::int16_t>& out) override {
        const std::size_t frames = rate != 0 ? static_cast<std::size_t>(rate / 10) : 0;
        const std::size_t before = out.size();
        out.resize(before + frames * static_cast<std::size_t>(channels));
        const std::size_t got = frames != 0 ? source_->read_audio(out.data() + before, frames) : 0;
        out.resize(before + got * static_cast<std::size_t>(channels));
        sample_ += got;
        return got != 0;
    }
    void jump(double to) override {
        picture_to_ = static_cast<std::size_t>(std::max(0.0, to) / each_ + 1e-6);
        if (picture_count != 0) {
            picture_to_ = std::min(picture_to_, picture_count - 1);
        }
        sample_to_ = rate != 0 ? static_cast<std::size_t>(std::max(0.0, to) * rate) : 0;
        if (picture_to_ < picture_ || sample_to_ < sample_) {
            if (sofdec_) {   // (its packets cannot be sought to the first one: opened again)
                std::string error;
                if (auto again = opentony::hal::MovieSource::open(utf8_of(path_), true, true, error)) {
                    source_ = std::move(again);
                }
            } else {
                source_->rewind();
            }
            picture_ = 0;
            sample_ = 0;
        }
    }
    bool jump_step() override {
        for (int k = 0; k < 4; ++k) {   // the pictures and the sound go forward together, or the one left behind would pile up in memory
            bool more = false;
            opentony::hal::VideoFrame frame;
            if (picture_ < picture_to_ && source_->next_video(frame)) {
                ++picture_;
                more = true;
            }
            const double reached = picture_ < picture_to_ ? static_cast<double>(picture_) * each_ * rate : static_cast<double>(sample_to_);
            while (sample_ < sample_to_ && static_cast<double>(sample_) < reached) {
                scratch_.resize(static_cast<std::size_t>(rate / 10 * channels));
                const std::size_t got = source_->read_audio(scratch_.data(), std::min(sample_to_ - sample_, static_cast<std::size_t>(rate / 10)));
                if (got == 0) {
                    sample_ = sample_to_;
                }
                sample_ += got;
                more = more || got != 0;
            }
            if (!more) {
                return true;
            }
        }
        return false;
    }

private:
    std::unique_ptr<opentony::hal::MovieSource> source_;
    fs::path path_;
    bool sofdec_ = false;
    double each_ = 1.0;
    std::size_t picture_ = 0, sample_ = 0, picture_to_ = 0, sample_to_ = 0;
    std::vector<std::int16_t> scratch_;
};

// How much there is to see: the spread of the brightness
double detail(const FilmPicture& picture) {
    double sum = 0.0, squares = 0.0;
    std::size_t n = 0;
    for (std::size_t k = 0; k + 3 < picture.rgba.size(); k += 4 * 7, ++n) {
        const double l = picture.rgba[k] * 0.299 + picture.rgba[k + 1] * 0.587 + picture.rgba[k + 2] * 0.114;
        sum += l;
        squares += l * l;
    }
    return n == 0 ? 0.0 : squares / static_cast<double>(n) - sum / static_cast<double>(n) * (sum / static_cast<double>(n));
}

void shrink(FilmPicture& picture) {   // to at most 320 wide, by whole steps
    const int step = (picture.width + 319) / 320;
    if (step <= 1) {
        return;
    }
    const int w = picture.width / step, h = picture.height / step;
    std::vector<std::uint8_t> small(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int j = 0; j < step; ++j) {
                    for (int i = 0; i < step; ++i) {
                        sum += picture.rgba[static_cast<std::size_t>(((y * step + j) * picture.width + x * step + i) * 4 + c)];
                    }
                }
                small[static_cast<std::size_t>((y * w + x) * 4 + c)] = static_cast<std::uint8_t>(sum / (step * step));
            }
        }
    }
    picture.width = w;
    picture.height = h;
    picture.rgba = std::move(small);
}

}  // namespace

std::unique_ptr<FilmReader> FilmReader::open(const fs::path& path, bool psx, std::string& error) {
    if (psx) {
        auto reader = std::make_unique<PsxReader>();
        return reader->init(path, error) ? std::move(reader) : nullptr;
    }
    auto reader = std::make_unique<BinkReader>();
    return reader->init(path, error) ? std::move(reader) : nullptr;
}

bool film_tile(const fs::path& path, bool psx, const std::function<bool()>& stop, FilmPicture& out) {
    double best = -1.0;
    const auto take = [&](FilmPicture& picture) {
        if (const double seen = detail(picture); seen > best) {
            best = seen;
            out = std::move(picture);
        }
    };
    if (psx) {
        for (const double part : {0.15, 0.3, 0.45, 0.6}) {
            psx::Picture planes;
            if (stop()) {
                return false;
            }
            if (psx::Film::peek(path, part, planes)) {
                FilmPicture picture;
                picture.width = planes.width;
                picture.height = planes.height;
                psx::to_rgba(planes, picture.rgba);
                take(picture);
            }
        }
    } else {
        std::string error;
        BinkReader reader;
        if (!reader.init(path, error)) {
            return false;
        }
        for (const double at : {1.0, 3.0, 5.0, 7.0}) {   // read forward only, so near the start
            if (best >= 0.0 && at >= reader.seconds) {
                break;
            }
            reader.jump(at);
            while (!reader.jump_step()) {
                if (stop()) {
                    return false;
                }
            }
            FilmPicture picture;
            if (reader.next_picture(picture)) {
                take(picture);
            }
        }
    }
    if (best < 0.0) {
        return false;
    }
    shrink(out);
    return true;
}

}  // namespace thpsource2
