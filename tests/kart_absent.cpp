// The golf cart (src/runtime/kart_play.cpp) and First person (first_person.cpp) left out of the replay tools that pytest links from a few runtime sources: the retail calls they replay never have one, and
// the real file would bring the collision query, the atmosphere and the kart's model with it.
#include "first_person.hpp"
#include "kart_play.hpp"

namespace opentony::runtime::kart {

void KartPlay::frame(std::uint32_t) {}
void KartPlay::draw() {}
void KartPlay::begin_view(std::uint32_t, std::uint32_t) {}
void KartPlay::end_view(std::uint32_t) {}
void KartPlay::wait_for_shot(std::uint32_t) {}
void forget() {}
void bailed() {}
void next_view() {}
int shown_speed() { return 0; }
double shown_boost() { return 0.0; }

}  // namespace opentony::runtime::kart

namespace opentony::runtime::first_person {
void forget() {}
bool Play::begin_view(std::uint32_t, std::uint32_t) { return false; }
void Play::end_view(std::uint32_t) {}
}  // namespace opentony::runtime::first_person
