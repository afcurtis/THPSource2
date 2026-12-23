#pragma once

// Not retail: what the goals checklist's two halves (createobj_screen.cpp career_loading_screen, then goals_loading.cpp goals_run) share when it is written in light over a
// see-through dark panel (HostOptions::checklist_light): the panel, and the scratch texts of the files the backend serves for it.
#include <cstdint>
#include <initializer_list>

namespace opentony::runtime::checklist {

constexpr std::uint32_t kFlatRectangle = 0x00456600;     // (x, y, width, height, red, green, blue): half the colour, half what is behind
constexpr std::uint32_t kLightFontName = 0x7ff0e910;     // the scratch window
constexpr std::uint32_t kLightStrikeName = 0x7ff0e920;
constexpr std::uint32_t kLightInk = 0xc0;                // the font's three colour words (0x80: as it is, and too dim on the panel)

// Behind the lines, in front of the picture: after the lines, before the background. Twice, a quarter of the picture is left
template <typename Rectangle>
void draw_panel(Rectangle rectangle) {
    for (int pass = 0; pass < 2; ++pass) {
        rectangle({0x68, 0x1e, 0x150, 0xb8, 8, 8, 10});
    }
}

}  // namespace opentony::runtime::checklist
