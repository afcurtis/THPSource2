// F2H: a multi-part model (the skaters, the pedestrians) drawn at its exact place above 30 fps. Host-side only: nothing of the game's memory is read differently or written.
//
// RenderKit::render_model and render_super_item place the model relative to the view in whole world units: its position (1/4096 units) is shifted down by 12 before the
// view's position (whole units) is taken off, and the GTE's product drops its fraction too. The world is drawn from the same whole-unit view, so the view's own rounding
// moves everything together; the model's rounding is its alone, up to a unit a frame. At 30 fps a skater moves many units a frame and the error is lost in the motion; at
// 240 it moves an eighth as far and the error is a large part of each step, so the skater shook while the scene around it did not. Here the part the two roundings dropped
// is worked out and M3D_SubmitModelState adds it to the model's translation (render_model.cpp), so the model is drawn where it is, relative to the same view.
#pragma once

#include "frame_pacing.hpp"

namespace opentony::runtime::renderkit::subunit {

struct Offset {
    bool active = false;      // set while a model's bones are submitted (count_30hz only)
    double d[3] = {0, 0, 0};  // the exact translation less the one in 0x00563b24, in whole world units (the view's frame)
};

inline Offset& offset() {
    static Offset value;
    return value;
}

// `fine` the model's position words (1/4096 units), `whole` the IR the game made from them (16 bits each: (fine >> 12) - view), `rotation` the view's nine Q12 shorts (row-major),
// `product` the three MAC words the GTE gave (the translation the game keeps)
inline void set(const std::int32_t (&fine)[3], const std::int16_t (&whole)[3], const std::int16_t (&rotation)[9], const std::int32_t (&product)[3]) {
    Offset& o = offset();
    o.active = framepacing::pacing().count_30hz;
    if (!o.active) {
        return;
    }
    double v[3];
    for (int k = 0; k < 3; ++k) {
        v[k] = static_cast<double>(whole[k]) + static_cast<double>(fine[k] & 0xfff) / 4096.0;
    }
    for (int r = 0; r < 3; ++r) {
        const double exact = (rotation[3 * r] * v[0] + rotation[3 * r + 1] * v[1] + rotation[3 * r + 2] * v[2]) / 4096.0;
        o.d[r] = exact - static_cast<double>(product[r]);
    }
}

inline void clear() { offset().active = false; }

}  // namespace opentony::runtime::renderkit::subunit
