// A song of an imported PSX disc (Data\Imported\<game>\music\*.xa: 2336-byte CD sectors of XA ADPCM, runtime/xa_audio.hpp) for the launcher's music player: its length, its sound
// in order, and a jump. The game has a reader of its own (hooks/kits/xa_source.cpp: no length, no jump). Header only, tested in launcher_core_test.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "runtime/xa_audio.hpp"

namespace thpsource2 {

class XaSong {
public:
    bool open(const std::filesystem::path& path, std::string& error) {
        namespace xa = opentony::runtime::xa;
        std::error_code ec;
        const std::uintmax_t bytes = std::filesystem::file_size(path, ec);
        file_.open(path, std::ios::binary);
        if (ec || !file_) {
            error = "the song's file can't be read";
            return false;
        }
        sectors_ = static_cast<std::size_t>(bytes / xa::kSectorBytes);
        for (std::size_t k = 0; k < std::min<std::size_t>(sectors_, 64) && format_.rate == 0; ++k) {
            if (!read(k) || !xa::sector_format(sector_.data(), format_)) {
                format_ = {};
            }
        }
        if (format_.rate == 0) {
            error = "there is no sound in the song's file";
            return false;
        }
        return true;
    }
    [[nodiscard]] int rate() const { return format_.rate; }
    [[nodiscard]] int channels() const { return format_.channels; }
    [[nodiscard]] double seconds() const { return format_.rate == 0 ? 0.0 : static_cast<double>(sectors_ * format_.frames_per_sector()) / format_.rate; }

    // Appends the sound of the next sector; false at the end. One that is not this song's sound is stepped over
    bool next(std::vector<std::int16_t>& out) {
        namespace xa = opentony::runtime::xa;
        while (at_ < sectors_) {
            xa::Format format;
            if (!read(at_++)) {
                at_ = sectors_;
                return false;
            }
            const std::size_t before = out.size();
            if (!xa::sector_format(sector_.data(), format) || !(format == format_) || !decoder_.decode(sector_.data(), out)) {
                continue;
            }
            const std::size_t drop = std::min(skip_ * static_cast<std::size_t>(format_.channels), out.size() - before);
            out.erase(out.begin() + static_cast<std::ptrdiff_t>(before), out.begin() + static_cast<std::ptrdiff_t>(before + drop));
            skip_ -= drop / static_cast<std::size_t>(format_.channels);
            if (out.size() != before) {
                return true;
            }
        }
        return false;
    }
    void jump(double to) {
        const std::size_t each = format_.frames_per_sector();
        const auto frame = static_cast<std::size_t>(std::llround(std::clamp(to, 0.0, seconds()) * format_.rate));
        at_ = frame / each;
        skip_ = frame % each;
        if (at_ > 0) {   // from the sector before, so that the filters' memory is right when the sound starts
            --at_;
            skip_ += each;
        }
        decoder_.reset();
    }

private:
    bool read(std::size_t k) {
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(k * sector_.size()));
        return static_cast<bool>(file_.read(reinterpret_cast<char*>(sector_.data()), static_cast<std::streamsize>(sector_.size())));
    }
    std::ifstream file_;
    std::array<std::uint8_t, opentony::runtime::xa::kSectorBytes> sector_{};
    opentony::runtime::xa::Format format_;
    opentony::runtime::xa::Decoder decoder_;
    std::size_t sectors_ = 0, at_ = 0, skip_ = 0;
};

}  // namespace thpsource2
