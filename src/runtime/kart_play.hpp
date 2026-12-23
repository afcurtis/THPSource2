// The golf cart in the game (plans golfcart.md C1): kart_physics.hpp's cart over the level's own geometry, the skater carried by it and the model drawn. Only the 64-bit standalone's ride
// (ride.hpp) calls it, from one `if` in each ported function it replaces a part of.
#pragma once

#include "collision_kit.hpp"
#include "kart_physics.hpp"

#include <cstdint>

namespace opentony::runtime::kart {

class KartPlay : public collision::CollisionKit {
public:
    using CollisionKit::CollisionKit;

    // The skater's physics frame's stand-in (WorldKit::skater_update): the cart driven, the skater `self` put where it is, the level's triggers passed
    void frame(std::uint32_t self);
    // The model, in the view being drawn (CoreKit::render_stage)
    void draw();

private:
    [[nodiscard]] bool query(const Vec& from, const Vec& to, Hit& hit);
    void place_at_skater(std::uint32_t self);
    void carry(std::uint32_t self);
    void trace(std::uint32_t self);
};

// A new level's model is loaded: the cart starts where the level puts the skater
void forget();
// The game wanted the skater to fall (a car, a trap): the cart takes the speed it gave him as a push instead
void bailed();

[[nodiscard]] const Kart& cart();

}  // namespace opentony::runtime::kart
