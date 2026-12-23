// The music player's level bars (plans LauncherMusic.md M3; docs/launcher/home.md "Music"): how loud the sound being heard is in each of a few bands, low to high, with a fall of their own and a
// peak that stays a moment. Header only, tested in launcher_core_test.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>

namespace thpsource2 {

class LevelBars {
public:
    static constexpr std::size_t kBands = 14, kWindow = 2048;
    static constexpr double kLowest = 60.0, kHighest = 14000.0;   // Hz

    // The band a frequency is in
    static std::size_t band_of(double hz) {
        const double at = std::log(std::max(hz, kLowest) / kLowest) / std::log(kHighest / kLowest) * static_cast<double>(kBands);
        return std::min(static_cast<std::size_t>(at), kBands - 1);
    }

    // `sound`: the last kWindow samples heard, one channel, or null (paused, stopped): the bars fall
    void step(const std::int16_t* sound, int rate, float seconds) {
        std::array<float, kBands> now{};
        if (sound != nullptr && rate > 0) {
            now = measure(sound, rate);
        }
        for (std::size_t k = 0; k < kBands; ++k) {
            level_[k] = std::max(now[k], level_[k] - seconds * 2.2f);
            if (level_[k] >= peak_[k]) {
                peak_[k] = level_[k];
                held_[k] = 0.35f;
            } else if ((held_[k] -= seconds) < 0.0f) {
                peak_[k] = std::max(level_[k], peak_[k] - seconds * 0.8f);
            }
        }
    }
    [[nodiscard]] const std::array<float, kBands>& levels() const { return level_; }   // 0..1
    [[nodiscard]] const std::array<float, kBands>& peaks() const { return peak_; }

private:
    static std::array<float, kBands> measure(const std::int16_t* sound, int rate) {
        constexpr double kPi = 3.14159265358979;
        static const std::array<std::complex<float>, kWindow / 2> turn = [] {
            std::array<std::complex<float>, kWindow / 2> t;
            for (std::size_t k = 0; k < t.size(); ++k) {
                const double a = -2.0 * kPi * static_cast<double>(k) / static_cast<double>(kWindow);
                t[k] = {static_cast<float>(std::cos(a)), static_cast<float>(std::sin(a))};
            }
            return t;
        }();
        std::array<std::complex<float>, kWindow> x;
        for (std::size_t k = 0, r = 0; k < kWindow; ++k) {   // r: k with its bits the other way round
            const double hann = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(k) / static_cast<double>(kWindow));
            x[r] = static_cast<float>(sound[k] / 32768.0 * hann);
            std::size_t bit = kWindow / 2;
            for (; bit != 0 && (r & bit) != 0; bit /= 2) {
                r ^= bit;
            }
            r |= bit;
        }
        for (std::size_t half = 1; half < kWindow; half *= 2) {
            for (std::size_t from = 0; from < kWindow; from += half * 2) {
                for (std::size_t k = 0; k < half; ++k) {
                    const std::complex<float> b = x[from + k + half] * turn[k * (kWindow / 2 / half)];
                    x[from + k + half] = x[from + k] - b;
                    x[from + k] += b;
                }
            }
        }
        std::array<float, kBands> out{};
        const double bin = static_cast<double>(rate) / static_cast<double>(kWindow);
        for (std::size_t k = 0; k < kBands; ++k) {
            const auto edge = [](std::size_t band) { return kLowest * std::pow(kHighest / kLowest, static_cast<double>(band) / static_cast<double>(kBands)); };
            const auto lo = static_cast<std::size_t>(std::max(1.0, std::round(edge(k) / bin)));
            const auto hi = std::max(lo + 1, static_cast<std::size_t>(std::round(edge(k + 1) / bin)));
            float most = 0.0f;
            for (std::size_t n = lo; n < std::min(hi, kWindow / 2); ++n) {
                most = std::max(most, std::abs(x[n]));
            }
            const double db = 20.0 * std::log10(std::max(1e-6, most * 4.0 / static_cast<double>(kWindow)));   // 0: a full-scale tone
            out[k] = static_cast<float>(std::clamp((db + 46.0 + 1.6 * static_cast<double>(k)) / 48.0, 0.0, 1.0));   // the highs lifted, as music has less of them
        }
        return out;
    }
    std::array<float, kBands> level_{}, peak_{}, held_{};
};

}  // namespace thpsource2
