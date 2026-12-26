// The golf cart in the game (plans golfcart.md C1): kart_physics.hpp's cart over the level's own geometry, the skater carried by it and the model drawn. Only the 64-bit standalone's ride
// (ride.hpp) calls it, from one `if` in each ported function it replaces a part of.
#pragma once

#include "collision_kit.hpp"
#include "kart_camera.hpp"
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
    // In frame()'s place while the level's opening shot plays: the cart at the start, the view the shot's
    void wait_for_shot(std::uint32_t self);
    // The model, in the view being drawn (CoreKit::render_stage)
    void draw();
    // The camera, into the view's record before the view begins, and how wide it sees into the viewport's (CoreKit::render_stage). end_view puts the width back
    void begin_view(std::uint32_t view, std::uint32_t edges);
    void end_view(std::uint32_t edges);
    // The level's first surface on a line, one-sided (First person asks too)
    [[nodiscard]] bool query(const Vec& from, const Vec& to, Hit& hit);

private:
    [[nodiscard]] bool viewing() const;
    // query() for one line as the game has it; `face` the one it met. `lips` false: the invisible walls over the lips are passed
    [[nodiscard]] bool first_face(const Vec& from, const Vec& to, bool lips, Hit& hit, std::uint32_t& face);
    // Whether there is ground to land on past the invisible wall of a lip
    [[nodiscard]] bool open_beyond(const Hit& lip);
    // the vertical query's hit, still in the record: the ground's brightness onto the skater, whose light the cart is drawn in
    void shade(std::uint32_t self);
    void feel_shadow();
    void lean(double seconds);
    // The light on each of a model's faces, for a model turned by `turn` (the world's axes): `all` 0: as the skater is lit, else that brightness everywhere
    struct Lights {
        Vec from[3];
        double colour[3][3];
        double around[3];
        [[nodiscard]] Vec on(const Vec& normal) const;
    };
    [[nodiscard]] Lights skater_lights() const;
    void light(std::uint32_t model, const Axes& turn, double all);
    Lights lights_{};   // as this draw found them
    void draw_model(std::uint32_t model, const Vec& place, const Axes& turn, double all = 0.0);
    void place_at_skater(std::uint32_t self);
    void carry(std::uint32_t self);
    void sounds_and_rumble(std::uint32_t self, double seconds);
    void trace(std::uint32_t self);
};

// A camera of the host's own into the view's record: its place and its unit axes
void put_view(RetailMemory& memory, std::uint32_t view, const Vec& at, const Vec& right, const Vec& down, const Vec& forward);

// A new level's model is loaded: the cart starts where the level puts the skater
void forget();
// The game wanted the skater to fall (a car, a trap): the cart takes the speed it gave him as a push instead
void bailed();

[[nodiscard]] const Kart& cart();
// Select: close, far, the driver's seat. The one chosen stays for the session
void next_view();
// The speedometer's number, taken ten times a second, and the boost left, 0..1
[[nodiscard]] int shown_speed();
[[nodiscard]] double shown_boost();
// The tyre marks, the smoke, the shadow and the brake lights' glow, for DrawKit::ride_pass
[[nodiscard]] const Marks& marks();
// The light where the cart stands, 0..1 (1: the level's full daylight), and the ground's shade under the smoke
[[nodiscard]] double place_light();

}  // namespace opentony::runtime::kart
