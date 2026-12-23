// The ride of Arcade's Free Skate (plans golfcart.md, runtime/ride.hpp): the choice, its model file and its controls. Nothing unless OT_RIDE names one.
#pragma once

#include "../../hal/input.h"

#include <cstdint>

namespace opentony::kitdll {

// OT_RIDE=kart (skater, or unset: none), OT_KART_PAINT=<kart_model.hpp's kPaintNames>, OT_RIDE_TRACE=1; read once with the other options
void read_ride_options();
// Every input poll, after the game's bindings have run: `mask` player one's pad word (OtHalPadButton), `pad` their controller
void ride_each_poll(std::uint32_t mask, const OtHalGamepadState& pad);

}  // namespace opentony::kitdll
