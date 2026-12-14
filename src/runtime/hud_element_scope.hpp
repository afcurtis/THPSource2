#pragma once

#include "host_options.hpp"

#include <cstdint>

namespace opentony::runtime {

// One element of a laid-out HUD (host_options.hpp, hud_groups): the polygon arena range its draws write while this is alive, with where the game put it ((x, y) in the
// 512 x 240 units of the layout). Nothing is recorded, and nothing is read, unless `on`. `cursor` reads the arena's next free byte (0x00560fd0). Used by the level's HUD
// (Panel::display) and the park editor's interface (LevelEditor::ui_draw).
template <typename Cursor>
class HudElementScope {
public:
    HudElementScope(Cursor cursor, bool on, std::int32_t x, std::int32_t y, int half = 0, std::int32_t lay_x = -1, std::uint32_t object = 0)
        : cursor_(cursor), on_(on), x_(x), y_(y), half_(half), lay_x_(lay_x), object_(object), begin_(on ? cursor() : 0) {}
    HudElementScope(const HudElementScope&) = delete;
    HudElementScope& operator=(const HudElementScope&) = delete;
    ~HudElementScope() {
        if (!on_) {
            return;
        }
        const std::uint32_t end = cursor_();
        if (end > begin_) {
            HostOptions::HudGroup group;
            group.begin = begin_;
            group.end = end;
            group.fx = static_cast<float>(x_) / 512.0f;
            group.fy = static_cast<float>(y_) / 240.0f;
            group.half = half_;
            group.object = object_;
            group.lay_fx = lay_x_ >= 0 ? static_cast<float>(lay_x_) / 512.0f : -1.0f;
            host_options().hud_groups.push_back(group);
        }
    }

private:
    Cursor cursor_;
    bool on_;
    std::int32_t x_;
    std::int32_t y_;
    int half_;
    std::int32_t lay_x_;
    std::uint32_t object_;
    std::uint32_t begin_;
};

}  // namespace opentony::runtime
