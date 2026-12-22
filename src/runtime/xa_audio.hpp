// CD-ROM XA ADPCM to 16-bit PCM (plans PSXAssets.md A2): the songs and films of the imported PSX discs (Data\Imported\<game>\music\*.xa, films\*.str). Header only:
// the game plays the songs with it (hooks/kits/xa_source.cpp), the launcher the films' sound. Sectors are imported_assets.hpp's 2336 bytes: the subheader
// (file, channel, submode, coding) twice, then 18 sound groups of 128 bytes in an audio sector. Layout: docs/PSX_ASSETS.md.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace opentony::runtime::xa {

constexpr std::size_t kSectorBytes = 2336;
constexpr std::size_t kGroupsAt = 8;
constexpr std::size_t kGroups = 18;
constexpr std::size_t kGroupBytes = 128;
constexpr std::size_t kUnitSamples = 28;

struct Format {
    int rate = 0;       // 37800 or 18900
    int channels = 0;   // 1 or 2
    int bits = 0;       // 4 or 8 a sample
    bool operator==(const Format&) const = default;
    [[nodiscard]] std::size_t frames_per_sector() const { return kGroups * kUnitSamples * (bits == 8 ? 4u : 8u) / static_cast<std::size_t>(channels); }
};

// An audio sector (submode bit 0x04) with a coding this reads: a film's picture sectors, padding and reserved codings are not
[[nodiscard]] inline bool sector_format(const std::uint8_t* sector, Format& format) noexcept {
    const std::uint8_t coding = sector[3];
    if ((sector[2] & 0x04) == 0 || (coding & 0x03) > 1 || (coding & 0x0c) > 0x04 || (coding & 0x30) > 0x10) {
        return false;
    }
    format = {(coding & 0x0c) != 0 ? 18900 : 37800, (coding & 0x03) + 1, (coding & 0x30) != 0 ? 8 : 4};
    return true;
}

// One stream (one file and channel number): the filters' memory goes from sector to sector
class Decoder {
public:
    // Appends the sector's interleaved samples to `out`; false (nothing appended) when it is not an audio sector. A damaged group header plays as noise at most, never out of bounds
    bool decode(const std::uint8_t* sector, std::vector<std::int16_t>& out) {
        Format format;
        if (!sector_format(sector, format)) {
            return false;
        }
        const std::size_t units = format.bits == 8 ? 4 : 8;
        const std::size_t channels = static_cast<std::size_t>(format.channels);
        std::size_t at = out.size();
        out.resize(at + format.frames_per_sector() * channels);
        for (std::size_t g = 0; g < kGroups; ++g) {
            const std::uint8_t* group = sector + kGroupsAt + g * kGroupBytes;
            for (std::size_t unit = 0; unit < units; ++unit) {
                const std::size_t channel = unit % channels;
                const std::size_t start = at + unit / channels * kUnitSamples * channels + channel;
                unit_samples(group, unit, format.bits, past_[channel], out.data() + start, channels);
            }
            at += units * kUnitSamples;
        }
        return true;
    }
    void reset() { past_ = {}; }

private:
    using Past = std::array<int, 2>;
    static void unit_samples(const std::uint8_t* group, std::size_t unit, int bits, Past& past, std::int16_t* out, std::size_t step) {
        static constexpr int kFirst[4] = {0, 60, 115, 98};   // of 64
        static constexpr int kSecond[4] = {0, 0, -52, -55};
        const std::uint8_t header = group[4 + unit];         // (bytes 0..3 and 12..15 repeat 4..7 and 8..11)
        const int filter = header >> 4 & 3;
        const int range = (header & 15) > 12 ? 9 : header & 15;   // as the PSX takes 13..15
        for (std::size_t k = 0; k < kUnitSamples; ++k) {
            const std::uint8_t byte = group[16 + k * 4 + (bits == 8 ? unit : unit / 2)];
            const int raw = bits == 8 ? byte << 8 : (unit % 2 != 0 ? byte & 0xf0 : (byte & 0x0f) << 4) << 8;
            const int value = (static_cast<std::int16_t>(raw) >> range) + ((past[0] * kFirst[filter] + past[1] * kSecond[filter] + 32) >> 6);
            past[1] = past[0];
            past[0] = std::clamp(value, -32768, 32767);
            *out = static_cast<std::int16_t>(past[0]);
            out += step;
        }
    }
    std::array<Past, 2> past_{};
};

}  // namespace opentony::runtime::xa
