// --time-frames SECONDS FILE: how long the launcher's frames take, as a player's own PC draws them (docs/launcher/diagnostics.md "The launcher's own frames")
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "platform.hpp"

namespace thpsource2 {

class FrameTimes {
public:
    static constexpr double kSettle = 2.0;   // seconds left out of the summary: the window opening, the page's first pictures

    void start(double seconds, std::filesystem::path file) {
        seconds_ = seconds;
        file_ = std::move(file);
    }
    [[nodiscard]] bool on() const { return seconds_ > 0.0; }

    // --pace HZ: the frames come at this rate by the clock instead of the screen's (a locked PC or a dark screen shows about four a second)
    void pace(double hz) { step_ms_ = hz > 0.0 ? 1000.0 / hz : 0.0; }
    [[nodiscard]] bool paced() const { return step_ms_ > 0.0; }

    // A frame: begins, has everything handed to the renderer, is shown (the wait for the screen is between the last two). True once the time is up
    void begin() {
        const Clock::time_point now = Clock::now();
        if (frames_.empty()) {
            first_ = now;
        }
        frames_.push_back({ms(first_, now), 0.0, 0.0});
        if (!settled_ && frames_.back().at >= kSettle * 1000.0) {
            settled_ = true;
            cpu_from_ = process_cpu_seconds();
            settled_at_ = frames_.back().at;
        }
    }
    void drawn() { frames_.back().work = ms(first_, Clock::now()) - frames_.back().at; }
    bool shown() {
        if (paced()) {
            next_ = std::max(next_ + step_ms_, frames_.back().at);
            std::this_thread::sleep_until(first_ + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(next_)));
        }
        frames_.back().whole = ms(first_, Clock::now()) - frames_.back().at;
        return frames_.back().at >= (kSettle + seconds_) * 1000.0;
    }

    // --keys: which of its steps this frame is, `steps` a key (down on the first, up later) from each full second after the settling; -1 between keys
    int key_step(int steps) {
        if (!settled_) {
            return -1;
        }
        const int key = static_cast<int>((frames_.back().at - settled_at_) / 1000.0);
        if (key != key_) {
            key_ = key;
            key_frame_ = 0;
        }
        return key_frame_ < steps ? key * steps + key_frame_++ : -1;
    }

    // The summary, then a line a frame
    void write() const {
        std::vector<double> work, whole;
        for (const Frame& f : frames_) {
            if (f.at >= kSettle * 1000.0) {
                work.push_back(f.work);
                whole.push_back(f.whole);
            }
        }
        if (work.empty()) {
            return;
        }
        const double wall = frames_.back().at + frames_.back().whole - settled_at_, cpu = (process_cpu_seconds() - cpu_from_) * 1000.0;
        std::ofstream out(file_, std::ios::binary);
        char line[256];
        std::snprintf(line, sizeof line, "frames %zu\tfps %.1f\twork average %.2f worst %.2f ms\tframe average %.2f worst %.2f ms\tcpu %.1f %% of one core\n", work.size(),
                      static_cast<double>(work.size()) * 1000.0 / wall, average(work), *std::max_element(work.begin(), work.end()), average(whole),
                      *std::max_element(whole.begin(), whole.end()), cpu * 100.0 / wall);
        out << line << "at_ms\twork_ms\tframe_ms\n";
        for (const Frame& f : frames_) {
            std::snprintf(line, sizeof line, "%.1f\t%.2f\t%.2f\n", f.at, f.work, f.whole);
            out << line;
        }
    }

private:
    using Clock = std::chrono::steady_clock;
    struct Frame {
        double at, work, whole;
    };
    static double ms(Clock::time_point from, Clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); }
    static double average(const std::vector<double>& of) {
        double sum = 0.0;
        for (const double x : of) {
            sum += x;
        }
        return sum / static_cast<double>(of.size());
    }

    double seconds_ = 0.0, step_ms_ = 0.0, next_ = 0.0, cpu_from_ = 0.0, settled_at_ = 0.0;
    bool settled_ = false;
    int key_ = -1, key_frame_ = 0;
    std::filesystem::path file_;
    Clock::time_point first_;
    std::vector<Frame> frames_;
};

}  // namespace thpsource2
