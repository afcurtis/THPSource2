// A skater standing in the launcher, moving (Arcade's card, Settings > Player): his idle's first picture at once, the others drawn on a thread of their own and kept, then played round.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <utility>
#include <vector>

#include "skater_model.hpp"

namespace thpsource2 {

class SkaterFigure {
public:
    SkaterFigure(SkaterModel model, int height) : model_(std::move(model)), height_(height), pictures_(static_cast<std::size_t>(model_.frames())) {
        good_ = !pictures_.empty() && model_.draw(0, height_, pictures_.front());
    }
    ~SkaterFigure() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();   // (a picture's time at most)
        }
    }
    SkaterFigure(const SkaterFigure&) = delete;
    SkaterFigure& operator=(const SkaterFigure&) = delete;

    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] bool hanging() const { return model_.hanging(); }
    [[nodiscard]] const ModelPicture& picture(int frame) const { return pictures_[static_cast<std::size_t>(frame)]; }

    // The picture to show at `now` (milliseconds); the first until all are there. The first call starts the drawing: ask only once he is really looked at
    [[nodiscard]] int frame_at(std::uint64_t now) {
        if (!good_ || pictures_.size() < 2) {
            return 0;
        }
        if (!asked_) {
            asked_ = true;
            thread_ = std::thread([this] {
                for (std::size_t k = 1; k < pictures_.size(); ++k) {
                    if (stop_ || !model_.draw(static_cast<int>(k), height_, pictures_[k])) {
                        return;
                    }
                }
                ready_ = true;
            });
        }
        if (!ready_) {
            return 0;
        }
        if (!moving_) {
            moving_ = true;
            began_ = now;
        }
        return static_cast<int>((now - began_) * SkaterModel::kFrameRate / 1000 % pictures_.size());
    }

private:
    SkaterModel model_;
    int height_;
    std::vector<ModelPicture> pictures_;
    std::thread thread_;
    std::atomic<bool> stop_ = false, ready_ = false;
    bool good_ = false, asked_ = false, moving_ = false;
    std::uint64_t began_ = 0;
};

}  // namespace thpsource2
