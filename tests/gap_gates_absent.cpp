// Gap Attack's gates (src/runtime/gap_gates*.cpp) left out of the front end's replay tools (as kart_absent.cpp): the retail calls they replay never have them on, and
// the real files would bring the collision query, the draw kit and the atmosphere with them.
#include "draw_kit.hpp"
#include "gap_gates.hpp"

namespace opentony::runtime {

namespace gap_gates {
const Level* current(RetailMemory&) { return nullptr; }
weather::Camera camera_of(RetailMemory&, std::uint32_t, std::uint32_t) { return {}; }
Point skater_at(RetailMemory&, int, const weather::Camera&) { return {}; }
std::vector<Label> labels(const Level&, const View&) { return {}; }
}  // namespace gap_gates

const drawkit::Presentation& drawkit::presentation() {
    static const Presentation none{};
    return none;
}

}  // namespace opentony::runtime
