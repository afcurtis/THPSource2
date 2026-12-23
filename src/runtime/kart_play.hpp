// The golf cart in the game (plans golfcart.md C1): kart_physics.hpp's cart over the level's own geometry, the skater carried by it and the model drawn. Only the 64-bit standalone's ride
// (ride.hpp) calls it, from one `if` in each ported function it replaces a part of.
#pragma once

#include "collision_kit.hpp"
#include "kart_marks.hpp"
#include "kart_model.hpp"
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
    // the vertical query's hit, still in the record: the ground's brightness onto the skater, whose light the cart is drawn in
    void shade(std::uint32_t self);
    void feel_shadow();
    void lean(double seconds);
    // The light on each of a model's faces, for a model turned by `turn` (the world's axes): `all` 0: as the skater is lit, else that brightness everywhere
    [[nodiscard]] Vec skater_light(const Vec& normal) const;
    void light(std::uint32_t model, const Axes& turn, double all);
    void draw_model(std::uint32_t model, const Vec& place, const Axes& turn, double all = 0.0);
    void place_at_skater(std::uint32_t self);
    void carry(std::uint32_t self);
    void trace(std::uint32_t self);
};

// A new level's model is loaded: the cart starts where the level puts the skater
void forget();
// The game wanted the skater to fall (a car, a trap): the cart takes the speed it gave him as a push instead
void bailed();

[[nodiscard]] const Kart& cart();
// The tyre marks, the smoke, the shadow and the brake lights' glow, for DrawKit::ride_pass
[[nodiscard]] const Marks& marks();
// The light where the cart stands, 0..1 (1: the level's full daylight), and the ground's shade under the smoke
[[nodiscard]] double place_light();
// Standing on Arcade's home (C4): still on its springs, the front wheels turned a little to its right, no driving
void pose_home(bool on);

}  // namespace opentony::runtime::kart
