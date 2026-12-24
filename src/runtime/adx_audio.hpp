// CRI ADX to 16-bit PCM (plans dreamcastTHPS1.md D2): the songs of THPS1's Dreamcast disc (Data\Imported\THPS1\music\*.adx), read by the game (hooks/kits/xa_source.cpp) and the
// launcher's music player. Header only. Layout (big endian): u16 0x8000, u16 where the sound starts - 4, u8 encoding (3), u8 bytes a block (18), u8 bits (4), u8 channels, u32 rate,
// u32 samples a channel, u16 cutoff in Hz (the two filter weights come from it). The sound: blocks of one channel after the other, each a u16 scale and 32 samples of 4 bits,
// high half first; a scale with the top bit ends it. The files are data from a disc: every value is checked.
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

namespace opentony::runtime::adx {

constexpr std::size_t kHeadBytes = 20;
constexpr std::size_t kBlockBytes = 18;
constexpr std::size_t kBlockSamples = 32;

struct Format {
    int rate = 0;
    int channels = 0;           // 1 or 2
    std::uint32_t samples = 0;  // a channel
    std::size_t data = 0;       // where the blocks start
    int first = 0, second = 0;  // the filter's weights, of 4096
    [[nodiscard]] std::size_t frame_bytes() const { return kBlockBytes * static_cast<std::size_t>(channels); }   // a block of each channel
};

// `head`: kHeadBytes of the file's start
[[nodiscard]] inline bool parse(const std::uint8_t* head, Format& format) {
    const auto be16 = [&](std::size_t at) { return head[at] << 8 | head[at + 1]; };
    const auto be32 = [&](std::size_t at) { return static_cast<std::uint32_t>(be16(at)) << 16 | static_cast<std::uint32_t>(be16(at + 2)); };
    const std::uint32_t rate = be32(8);
    if (be16(0) != 0x8000 || be16(2) + 4 < static_cast<int>(kHeadBytes) || head[4] != 3 || head[5] != kBlockBytes || head[6] != 4 || head[7] < 1 || head[7] > 2 || rate < 4000 || rate > 96000 ||
        be32(12) == 0) {
        return false;
    }
    format = {static_cast<int>(rate), head[7], be32(12), static_cast<std::size_t>(be16(2)) + 4, 0, 0};
    const double root = std::sqrt(2.0), a = root - std::cos(2.0 * 3.14159265358979323846 * be16(16) / rate), b = root - 1.0;
    const double c = (a - std::sqrt(std::max(0.0, (a + b) * (a - b)))) / b;
    format.first = static_cast<int>(std::lround(c * 8192.0));
    format.second = static_cast<int>(std::lround(c * c * -4096.0));
    return true;
}

// The filters' memory goes from block to block
class Decoder {
public:
    // One block of each channel, as kBlockSamples interleaved frames behind `out`; false (nothing added) at the end mark
    bool decode(const Format& format, const std::uint8_t* blocks, std::vector<std::int16_t>& out) {
        const auto channels = static_cast<std::size_t>(format.channels);
        for (std::size_t c = 0; c < channels; ++c) {
            if ((blocks[c * kBlockBytes] & 0x80) != 0) {
                return false;
            }
        }
        const std::size_t at = out.size();
        out.resize(at + kBlockSamples * channels);
        for (std::size_t c = 0; c < channels; ++c) {
            const std::uint8_t* block = blocks + c * kBlockBytes;
            const int scale = (block[0] << 8 | block[1]) + 1;
            auto& past = past_[c];
            for (std::size_t k = 0; k < kBlockSamples; ++k) {
                const int half = block[2 + k / 2] >> (k % 2 == 0 ? 4 : 0) & 15;
                const int value = (half < 8 ? half : half - 16) * scale + ((format.first * past[0] + format.second * past[1]) >> 12);
                past[1] = past[0];
                past[0] = std::clamp(value, -32768, 32767);
                out[at + k * channels + c] = static_cast<std::int16_t>(past[0]);
            }
        }
        return true;
    }
    void reset() { past_ = {}; }

private:
    std::array<std::array<int, 2>, 2> past_{};
};

// A song's file: its length, its sound in order, and a jump
class Song {
public:
    bool open(const std::filesystem::path& path, std::string& error) {
        std::array<std::uint8_t, kHeadBytes> head{};
        file_.open(path, std::ios::binary);
        if (!file_.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()))) {
            error = "the song's file can't be read";
            return false;
        }
        std::error_code ec;
        const std::uintmax_t bytes = std::filesystem::file_size(path, ec);
        if (!parse(head.data(), format_) || ec || bytes < format_.data + format_.frame_bytes()) {
            error = "there is no sound in the song's file";
            return false;
        }
        const std::uintmax_t there = (bytes - format_.data) / format_.frame_bytes() * kBlockSamples;   // (a file cut off is as long as what is left of it)
        format_.samples = static_cast<std::uint32_t>(std::min<std::uintmax_t>(format_.samples, there));
        return true;
    }
    [[nodiscard]] int rate() const { return format_.rate; }
    [[nodiscard]] int channels() const { return format_.channels; }
    [[nodiscard]] double seconds() const { return format_.rate == 0 ? 0.0 : static_cast<double>(format_.samples) / format_.rate; }

    // Appends the next sound, about a twentieth of a second; false at the end
    bool next(std::vector<std::int16_t>& out) {
        const std::size_t before = out.size(), channels = static_cast<std::size_t>(format_.channels);
        while (out.size() == before && at_ < format_.samples) {
            std::vector<std::uint8_t> blocks(format_.frame_bytes() * kBatch);
            file_.clear();
            file_.seekg(static_cast<std::streamoff>(format_.data + at_ / kBlockSamples * format_.frame_bytes()));
            file_.read(reinterpret_cast<char*>(blocks.data()), static_cast<std::streamsize>(blocks.size()));
            const std::size_t whole = static_cast<std::size_t>(file_.gcount()) / format_.frame_bytes();
            std::size_t done = 0;
            while (done < whole && decoder_.decode(format_, blocks.data() + done * format_.frame_bytes(), out)) {
                ++done;
            }
            const std::size_t left = format_.samples - at_;
            at_ = done == 0 ? format_.samples : at_ + std::min(done * kBlockSamples, left);
            out.resize(std::min(out.size(), before + left * channels));
            const std::size_t skip = std::min(skip_, (out.size() - before) / channels);   // (after a jump)
            out.erase(out.begin() + static_cast<std::ptrdiff_t>(before), out.begin() + static_cast<std::ptrdiff_t>(before + skip * channels));
            skip_ -= skip;
        }
        return out.size() != before;
    }
    void jump(double to) {
        const auto frame = std::min(static_cast<std::size_t>(std::llround(std::clamp(to, 0.0, seconds()) * format_.rate)), static_cast<std::size_t>(format_.samples));
        const std::size_t block = frame / kBlockSamples, from = block - std::min(block, kBatch);   // from a little before, so that the filters' memory is right when the sound starts
        at_ = from * kBlockSamples;
        skip_ = frame - at_;
        decoder_.reset();
    }

private:
    static constexpr std::size_t kBatch = 64;
    std::ifstream file_;
    Format format_;
    Decoder decoder_;
    std::size_t at_ = 0, skip_ = 0;   // the next sample to read (a whole block's first), and how many of those to come are not wanted
};

}  // namespace opentony::runtime::adx
