// THPSource2 launcher: a PS1 disc's sound banks as WAVs (ps1_sound.hpp)
#include "ps1_sound.hpp"

#include "runtime/level_set.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace thpsource2 {
namespace {

namespace ls = opentony::runtime::level_set;

std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    put16(b, static_cast<std::uint16_t>(v));
    put16(b, static_cast<std::uint16_t>(v >> 16));
}

constexpr std::size_t kHeader = 0x20;
constexpr std::size_t kProgram = 16;
constexpr std::size_t kTone = 32;
constexpr double kRate = 44100.0;

}  // namespace

bool parse_vab(const std::vector<std::uint8_t>& bytes, Vab& vab, std::string& error) {
    vab = {};
    if (bytes.size() < kHeader + 128 * kProgram || std::string(bytes.begin(), bytes.begin() + 4) != "pBAV") {
        error = "not a VAB";
        return false;
    }
    const std::size_t programs = u16(bytes, 0x12);
    const std::size_t vags = u16(bytes, 0x16);
    const std::size_t tones_at = kHeader + 128 * kProgram;
    const std::size_t sizes_at = tones_at + programs * 16 * kTone;
    if (programs > 128 || vags > 255 || sizes_at + 512 > bytes.size()) {
        error = "a VAB's tables run past its end";
        return false;
    }
    for (std::size_t p = 0; p < programs; ++p) {
        const std::size_t count = std::min<std::size_t>(bytes[kHeader + p * kProgram], 16);
        const std::uint32_t program_volume = bytes[kHeader + p * kProgram + 1];
        for (std::size_t t = 0; t < count; ++t) {
            const std::size_t at = tones_at + (p * 16 + t) * kTone;
            VabTone tone;
            tone.program = static_cast<int>(p);
            tone.tone = static_cast<int>(t);
            tone.volume = static_cast<std::uint8_t>(bytes[at + 2] * program_volume / 127);
            tone.centre = bytes[at + 4];
            tone.fine = bytes[at + 5];
            tone.vag = u16(bytes, at + 22);
            vab.tones.push_back(tone);
        }
    }
    std::size_t body = sizes_at + 512;
    for (std::size_t k = 1; k <= vags; ++k) {
        const std::size_t size = static_cast<std::size_t>(u16(bytes, sizes_at + 2 * k)) * 8;
        if (body + size > bytes.size()) {
            error = "a VAB's samples run past its end";
            return false;
        }
        vab.vags.emplace_back(body, size);
        body += size;
    }
    return true;
}

std::vector<std::int16_t> decode_vag(const std::uint8_t* data, std::size_t size) {
    static constexpr int kFilters[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    std::vector<std::int16_t> pcm;
    int s1 = 0;
    int s2 = 0;
    for (std::size_t at = 0; at + 16 <= size; at += 16) {
        const int shift = data[at] & 0x0f;
        const int filter = std::min(data[at] >> 4, 4);
        const std::uint8_t flags = data[at + 1];
        for (int k = 0; k < 28; ++k) {
            const int nibble = (data[at + 2 + k / 2] >> ((k & 1) * 4)) & 0x0f;
            int sample = static_cast<std::int16_t>(static_cast<std::uint16_t>(nibble << 12)) >> shift;   // sign-extended, then the block's shift
            sample += (s1 * kFilters[filter][0] + s2 * kFilters[filter][1] + 32) / 64;
            sample = std::clamp(sample, -32768, 32767);
            s2 = s1;
            s1 = sample;
            pcm.push_back(static_cast<std::int16_t>(sample));
        }
        if ((flags & 1) != 0) {
            break;   // the sample's last block (a loop's end too: the PC loops the whole sound)
        }
    }
    return pcm;
}

std::vector<std::int16_t> resample(const std::vector<std::int16_t>& pcm, double from, double to) {
    if (pcm.empty() || from <= 0 || to <= 0) {
        return pcm;
    }
    const std::size_t count = static_cast<std::size_t>(std::llround(static_cast<double>(pcm.size()) * to / from));
    std::vector<std::int16_t> out(count);
    const auto at = [&](std::ptrdiff_t k) { return static_cast<double>(pcm[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(k, 0, static_cast<std::ptrdiff_t>(pcm.size()) - 1))]); };
    for (std::size_t n = 0; n < count; ++n) {
        const double x = static_cast<double>(n) * from / to;
        const auto k = static_cast<std::ptrdiff_t>(std::floor(x));
        const double t = x - static_cast<double>(k);
        const double p0 = at(k - 1), p1 = at(k), p2 = at(k + 1), p3 = at(k + 2);
        const double c1 = 0.5 * (p2 - p0);
        const double c2 = p0 - 2.5 * p1 + 2 * p2 - 0.5 * p3;
        const double c3 = 0.5 * (p3 - p0) + 1.5 * (p1 - p2);
        const double y = ((c3 * t + c2) * t + c1) * t + p1;
        out[n] = static_cast<std::int16_t>(std::clamp(std::lround(y), -32768L, 32767L));
    }
    return out;
}

std::vector<std::uint8_t> wav_mono16(const std::vector<std::int16_t>& pcm, std::uint32_t rate) {
    std::vector<std::uint8_t> out;
    const auto data = static_cast<std::uint32_t>(pcm.size() * 2);
    out.insert(out.end(), {'R', 'I', 'F', 'F'});
    put32(out, 36 + data);
    out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(out, 16);
    put16(out, 1);
    put16(out, 1);
    put32(out, rate);
    put32(out, rate * 2);
    put16(out, 2);
    put16(out, 16);
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    put32(out, data);
    for (const std::int16_t s : pcm) {
        put16(out, static_cast<std::uint16_t>(s));
    }
    return out;
}

bool ps1_bank_wavs(const std::string& bank, const std::vector<std::uint8_t>& vab_bytes, const std::vector<std::uint8_t>& sfx,
                   std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& out, std::vector<std::uint8_t>& kept, std::string& error) {
    out.clear();
    kept.clear();
    const std::vector<ls::Ps1Sound> sounds = ls::parse_ps1_sfx(sfx);
    if (sounds.empty()) {
        error = bank + ".sfx is not a sound table";
        return false;
    }
    Vab vab;
    if (!parse_vab(vab_bytes, vab, error)) {
        error = bank + ".vab: " + error;
        return false;
    }
    std::set<std::pair<int, int>> made;
    for (std::size_t k = 0; k < sounds.size(); ++k) {
        const ls::Ps1Sound& sound = sounds[k];
        const auto tone = std::find_if(vab.tones.begin(), vab.tones.end(), [&](const VabTone& t) { return t.program == sound.program && t.tone == sound.tone; });
        if (tone == vab.tones.end() || tone->vag == 0 || tone->vag > vab.vags.size()) {
            continue;
        }
        kept.insert(kept.end(), sfx.begin() + static_cast<std::ptrdiff_t>(16 * k), sfx.begin() + static_cast<std::ptrdiff_t>(16 * k + 16));
        if (!made.insert({sound.program, sound.tone}).second) {
            continue;
        }
        const auto [offset, size] = vab.vags[tone->vag - 1];
        std::vector<std::int16_t> pcm = decode_vag(vab_bytes.data() + offset, size);
        for (std::int16_t& s : pcm) {
            s = static_cast<std::int16_t>(s * tone->volume / 127);
        }
        const double rate = kRate * std::pow(2.0, (60.0 - tone->centre - tone->fine / 128.0) / 12.0);
        out.emplace_back(ls::ps1_sound_name(bank.c_str(), sound.program, sound.tone) + ".wav", wav_mono16(resample(pcm, rate, kRate), 44100));
    }
    if (out.empty()) {
        error = bank + ".vab holds none of the samples " + bank + ".sfx names";
        return false;
    }
    kept.insert(kept.end(), 4, 0xff);
    return true;
}

}  // namespace thpsource2
