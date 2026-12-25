// The custom soundtrack's formats through src/hal/ffmpeg/movie_source.cpp (scripts/play/songs/files.sh builds and runs it, Linux and Windows): files.cpp FILE... of samples.py.
// Each file read whole: its length, the pitch of each second, then a jump to 5.5 s and one back to 2.5 s (the pitch there), and back to the start.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "hal/ffmpeg/movie_source.h"

using opentony::hal::MovieSource;

static constexpr double kPi = 3.14159265358979;
static double pitch(const std::vector<float>& left, std::size_t from, std::size_t count, int rate) {   // the strongest of 300 .. 2000 Hz, to 2 Hz
    double best = 0, strongest = 0;
    for (double hz = 300; hz <= 2000; hz += 2) {
        double re = 0, im = 0;
        for (std::size_t k = 0; k < count && from + k < left.size(); k += 2) {
            const double window = 0.5 - 0.5 * std::cos(2 * kPi * double(k) / double(count)), angle = 2 * kPi * hz * double(k) / rate;
            re += left[from + k] * window * std::cos(angle);
            im += left[from + k] * window * std::sin(angle);
        }
        if (re * re + im * im > strongest) {
            strongest = re * re + im * im;
            best = hz;
        }
    }
    return best;
}

static int check(int argc, const char* const* argv) {
    int wrong = 0;
    for (int k = 1; k < argc; ++k) {
        std::string error;
        auto source = MovieSource::open(argv[k], false, true, error);
        if (!source) {
            std::printf("NONE %s: %s\n", argv[k], error.c_str());
            continue;
        }
        const auto info = source->info();
        const double measured = source->measure_seconds();
        const auto read = [&](double seconds) {
            std::vector<float> left, block(1024u * std::size_t(info.audio_channels));
            for (std::size_t got; double(left.size()) < seconds * info.audio_rate && (got = source->read_audio_float(block.data(), 1024)) != 0;) {
                for (std::size_t n = 0; n < got; ++n) left.push_back(block[n * std::size_t(info.audio_channels)]);
            }
            return left;
        };
        const auto whole = read(60.0);
        float peak = 0;
        for (float v : whole) peak = std::max(peak, std::fabs(v));
        const double heard = double(whole.size()) / info.audio_rate;
        const auto rate = std::size_t(info.audio_rate);
        bool ok = std::fabs(heard - 8.0) < 0.12 && std::fabs(measured - heard) < 0.12;
        double worst = 0;
        for (std::size_t s = 0; s < 8; ++s) worst = std::max(worst, std::fabs(pitch(whole, s * rate + rate / 5, rate / 2, info.audio_rate) - (400.0 + 100.0 * double(s))));
        const bool there = source->seek(5.5);
        const double at5 = pitch(read(0.4), 0, rate * 2 / 5, info.audio_rate);
        source->seek(2.5);
        const double at2 = pitch(read(0.4), 0, rate * 2 / 5, info.audio_rate);
        source->rewind();
        const auto again = read(60.0);
        ok = ok && worst < 3 && there && std::fabs(at5 - 900) < 4 && std::fabs(at2 - 600) < 4 && std::fabs(double(again.size()) - double(whole.size())) < 0.05 * info.audio_rate;
        wrong += ok ? 0 : 1;
        std::printf("%s %s: %d Hz x%d, says %.2f%s, measured %.2f, heard %.2f and %.2f, peak %.3f, pitch off %.1f, at 5.5 %.0f, at 2.5 %.0f, '%s' / '%s'\n", ok ? "ok  " : "LOOK", argv[k], info.audio_rate, info.audio_channels,
                    info.seconds, info.seconds_estimated ? "?" : "", measured, heard, double(again.size()) / info.audio_rate, double(peak), worst, at5, at2, info.artist.c_str(), info.title.c_str());
    }
    return wrong;
}

#ifdef OT_WMAIN
int wmain(int argc, wchar_t** argv) {   // UTF-8 whatever the code page
    std::vector<std::string> texts;
    std::vector<const char*> args;
    for (int k = 0; k < argc; ++k) {
        const std::u8string text = std::filesystem::path(argv[k]).u8string();
        texts.emplace_back(text.begin(), text.end());
    }
    for (const std::string& text : texts) args.push_back(text.c_str());
    return check(argc, args.data());
}
#else
int main(int argc, char** argv) { return check(argc, argv); }
#endif
