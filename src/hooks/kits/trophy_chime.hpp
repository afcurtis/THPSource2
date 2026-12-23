// The trophy's chime (plans trophies.md T7), made in code: 16-bit mono PCM at 44,100 Hz. Bronze and silver: two soft bell notes. Gold and platinum: a rising run into a
// chord. Portable and pure (any thread); test: trophy_card_test.cpp, which also writes them as WAVs (--sounds DIR).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace opentony::kitdll::trophychime {

inline constexpr int kRate = 44100;

struct Note {
    double at;       // seconds
    double pitch;    // Hz
    double level;
    double ring;     // seconds to a third
};

// a bell: a few partials, the higher ones gone sooner, and a 4 ms rise so that it does not click
inline void strike(std::vector<double>& out, const Note& note) {
    struct Partial {
        double ratio, level, ring;
    };
    static constexpr Partial kPartials[] = {{1.0, 1.0, 1.0}, {2.0, 0.42, 0.62}, {3.01, 0.16, 0.36}, {5.43, 0.07, 0.16}};
    const auto from = static_cast<std::size_t>(note.at * kRate);
    for (const Partial& partial : kPartials) {
        const double step = 2.0 * 3.14159265358979 * note.pitch * partial.ratio / kRate, fall = 1.0 / (note.ring * partial.ring * kRate);
        for (std::size_t k = from; k < out.size(); ++k) {
            const double t = static_cast<double>(k - from);
            out[k] += note.level * partial.level * std::min(t / (0.004 * kRate), 1.0) * std::exp(-t * fall) * std::sin(step * t);
        }
    }
}

inline std::vector<std::int16_t> render(std::initializer_list<Note> notes, double seconds, double peak) {
    std::vector<double> mix(static_cast<std::size_t>(seconds * kRate));
    for (const Note& note : notes) {
        strike(mix, note);
    }
    const std::size_t tail = std::min<std::size_t>(mix.size(), kRate / 5);   // the last fifth of a second goes to nothing
    double loudest = 1e-9;
    for (std::size_t k = 0; k < mix.size(); ++k) {
        if (const std::size_t left = mix.size() - 1 - k; left < tail) {
            mix[k] *= static_cast<double>(left) / static_cast<double>(tail);
        }
        loudest = std::max(loudest, std::fabs(mix[k]));
    }
    std::vector<std::int16_t> out(mix.size());
    std::transform(mix.begin(), mix.end(), out.begin(), [&](double v) { return static_cast<std::int16_t>(std::lround(v / loudest * peak * 32767.0)); });
    return out;
}

inline std::vector<std::int16_t> small_chime() { return render({{0.0, 698.46, 0.8, 0.22}, {0.13, 1046.50, 1.0, 0.26}}, 0.95, 0.40); }   // F5, C6

inline std::vector<std::int16_t> big_chime() {   // F4 A4 C5 D5, then F major with the ninth on top
    return render({{0.00, 349.23, 0.7, 0.20}, {0.09, 440.00, 0.7, 0.20}, {0.18, 523.25, 0.75, 0.20}, {0.27, 587.33, 0.8, 0.22},
                   {0.42, 349.23, 0.6, 0.65}, {0.42, 698.46, 0.9, 0.60}, {0.44, 880.00, 0.7, 0.55}, {0.46, 1046.50, 0.7, 0.55}, {0.50, 1567.98, 0.35, 0.45}},
                  2.3, 0.50);
}

}  // namespace opentony::kitdll::trophychime
