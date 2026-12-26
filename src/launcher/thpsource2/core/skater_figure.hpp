// A skater standing in the launcher, moving (Arcade's card, Settings > Player): read and drawn on a thread of his own, his idle's first picture first; the others once he is
// really looked at, kept, then played round.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

#include "skater_model.hpp"

namespace thpsource2 {

// Which picture of a loop to show, by the clock and evenly: each step falls on the screen's frame nearest to its time, and the times lean towards the frames they fell on, so
// that at 60 frames a second every picture has two of them (a plain now * rate has one or three where a step's time lies between two frames)
class EvenLoop {
public:
    explicit EvenLoop(double rate) : step_(1000.0 / rate) {}
    [[nodiscard]] std::size_t at(double now, std::size_t count) {
        const double since = now - last_;
        last_ = now;
        if (!began_ || since < 0.0 || since > 250.0) {   // the start, or not shown for a while: on from the same picture
            began_ = true;
            next_ = now + step_;
            return shown_ % count;
        }
        const double half = std::min(since, step_) * 0.5;
        while (now + half >= next_) {
            ++shown_;
            next_ += step_;
            if (now + half < next_) {
                next_ += (now - (next_ - step_)) * 0.1;
            }
        }
        return shown_ % count;
    }

private:
    double step_, next_ = 0.0, last_ = 0.0;
    std::size_t shown_ = 0;
    bool began_ = false;
};

class SkaterFigure {
public:
    // `load` reads his model, on the figure's thread
    SkaterFigure(std::function<bool(SkaterModel&)> load, int height) : load_(std::move(load)), height_(height) { work(false); }
    ~SkaterFigure() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();   // (a picture's time at most)
        }
    }
    SkaterFigure(const SkaterFigure&) = delete;
    SkaterFigure& operator=(const SkaterFigure&) = delete;

    [[nodiscard]] bool good() const { return drawn_ > 0; }   // his first picture is there
    [[nodiscard]] bool failed() const { return failed_; }    // no such skater: none will come
    [[nodiscard]] bool busy() const { return running_; }     // (letting go of him would wait)
    // The first picture (or failed), waited for
    void wait() {
        while (!good() && !failed()) {
            work(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // Asked for again after a rest: his first picture still has to come
    void want() {
        if (!good()) {
            work(false);
        }
    }
    // Not looked at now: no more pictures until he is
    void rest() { stop_ = true; }

    // Of a good one:
    [[nodiscard]] bool hanging() const { return model_.hanging(); }
    [[nodiscard]] const ModelPicture& picture(int frame) const { return pictures_[static_cast<std::size_t>(frame)]; }

    // The picture to show at `now` (milliseconds), asked each frame; the first until all are there. The first call starts the drawing: ask only once he is really looked at
    [[nodiscard]] int frame_at(std::uint64_t now) {
        if (!good() || pictures_.size() < 2) {
            return 0;
        }
        if (drawn_ < pictures_.size()) {
            work(true);
            return 0;
        }
        return static_cast<int>(loop_.at(static_cast<double>(now), pictures_.size()));
    }

private:
    void work(bool all) {
        stop_ = false;
        if (all) {
            all_ = true;
        }
        if (running_ || failed_) {
            return;
        }
        if (thread_.joinable()) {
            thread_.join();   // (over)
        }
        running_ = true;
        thread_ = std::thread([this] {
            draw();
            running_ = false;
        });
    }
    void draw() {
        if (stop_) {
            return;
        }
        if (pictures_.empty()) {
            if (!load_(model_) || model_.frames() < 1) {
                failed_ = true;
                return;
            }
            pictures_.resize(static_cast<std::size_t>(model_.frames()));
        }
        for (std::size_t k = drawn_; k < pictures_.size() && !stop_ && (k == 0 || all_); ++k) {
            if (!model_.draw(static_cast<int>(k), height_, pictures_[k])) {
                failed_ = true;   // (the first stays, still, when a later one cannot be drawn)
                return;
            }
            drawn_ = k + 1;
        }
    }

    std::function<bool(SkaterModel&)> load_;
    SkaterModel model_;   // (the thread's until the first picture is there; read only from then on)
    int height_;
    std::vector<ModelPicture> pictures_;
    std::atomic<std::size_t> drawn_ = 0;
    std::atomic<bool> stop_ = false, all_ = false, running_ = false, failed_ = false;
    std::thread thread_;
    EvenLoop loop_{SkaterModel::kFrameRate};
};

}  // namespace thpsource2
