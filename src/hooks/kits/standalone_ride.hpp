// The ride of Arcade's Free Skate (plans golfcart.md, runtime/ride.hpp): the choice, its model file and its controls. Nothing unless Arcade's Settings or OT_RIDE name one.
#pragma once

#include "../../hal/input.h"
#include "../../runtime/ride.hpp"

#include <cstdint>

namespace opentony::kitdll {

// OT_RIDE=kart (skater, or unset: none), OT_KART_PAINT=<kart_model.hpp's kPaintNames>, OT_RIDE_TRACE=1; read once with the other options. For tests and tools: a quick start's free skate,
// or in Arcade the RIDE its Settings start on. The launcher never sends them
void read_ride_options();
// Arcade: the ride of the levels loaded from now on, and the kart's paint
void choose_ride(runtime::ride::Ride ride, int paint);
// Every input poll, after the game's bindings have run: `mask` player one's pad word (OtHalPadButton), `pad` their controller
void ride_each_poll(std::uint32_t mask, const OtHalGamepadState& pad);

}  // namespace opentony::kitdll
