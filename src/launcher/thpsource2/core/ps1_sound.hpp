// THPSource2 launcher: a THPS3 / THPS4 PS1 disc's sound banks turned into what the PC game loads (plans THPS3+4.md L6; runtime/level_set.hpp "The levels'
// own sound"). A bank is <name>.vab (Sony's VAB: a 0x20-byte header "pBAV", 128 program records of 16 bytes, 16 tone records of 32 bytes for each of the
// header's programs, 256 u16 VAG sizes / 8, then the VAG bodies: SPU ADPCM, 16-byte blocks of 28 samples) and <name>.sfx (runtime parse_ps1_sfx).
// Each tone a .sfx names becomes a 16-bit mono WAV at 44100 Hz: the PC engine plays a record at tuning / 60 * 44100 Hz (standalone_audio.cpp frequency_of),
// so a tone sampled for note 60 at 44100 * 2^((60 - centre) / 12) Hz (11025 for the usual centre 84) is resampled to 44100. The tone's and its program's
// volumes (of 127) are folded into the samples.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace thpsource2 {

struct VabTone {
    int program = 0;
    int tone = 0;
    std::uint8_t volume = 127;           // the tone's, times its program's, of 127
    std::uint8_t centre = 60;            // the note the sample plays at its own rate
    std::uint8_t fine = 0;               // the centre's fine tune, 1/128 semitone
    std::uint16_t vag = 0;               // 1-based
};
struct Vab {
    std::vector<VabTone> tones;
    std::vector<std::pair<std::size_t, std::size_t>> vags;   // the bodies: (offset, size), VAG k at [k - 1]
};
// false with `error` when the bytes are not a VAB this reads
bool parse_vab(const std::vector<std::uint8_t>& bytes, Vab& vab, std::string& error);
// SPU ADPCM to 16-bit PCM, to the block flagged as the sample's end (or the bytes' end)
std::vector<std::int16_t> decode_vag(const std::uint8_t* data, std::size_t size);
// PCM at `from` Hz to `to` Hz (cubic Hermite)
std::vector<std::int16_t> resample(const std::vector<std::int16_t>& pcm, double from, double to);
// a RIFF WAV: PCM, one channel, 16 bits
std::vector<std::uint8_t> wav_mono16(const std::vector<std::int16_t>& pcm, std::uint32_t rate);
// The WAVs a bank's .sfx names: (runtime ps1_sound_name + ".wav", bytes), one per tone, and the .sfx with only the entries that have one (`kept`).
// A tone may name a VAG past the file's own (Rio's (0, 6) VAG 48 of 44, THPS4 sub's (4, 6) 33 of 32: the size table lists 58, the file holds the
// header's count; on the PS1 those play whatever is in sound RAM there): its entries are left out. False with `error` when the bytes are not a bank.
bool ps1_bank_wavs(const std::string& bank, const std::vector<std::uint8_t>& vab, const std::vector<std::uint8_t>& sfx,
                   std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& out, std::vector<std::uint8_t>& kept, std::string& error);

}  // namespace thpsource2
