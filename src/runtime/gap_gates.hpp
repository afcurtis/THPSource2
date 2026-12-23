// The gap gates (plans gapattack.md G1; HostOptions::gap_gates, OT_GAP_GATES=1): every gap of the level in play shown where the game's own invisible trigger faces stand. A
// gap's start is a see-through glowing curtain with bands rising, its end the same colour with a bright rim; the nearest open gap has an arc of moving dashes from start to end
// and its name and points over the start. A lip-trick gap has no end: a glowing band along its rail, or its one trigger. Only a picture: what counts as a gap stays the game's
// own code (world_trig_commands.cpp 0xc9, skater_events.cpp complete_rail_gap); nothing of the game's memory is written.
#pragma once

#include "../hal/video.h"
#include "retail_memory.hpp"
#include "weather.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace opentony::runtime::gap_gates {

using Point = std::array<float, 3>;   // world units, y down

// ---- the level's gaps --------------------------------------------------------------------------------------------------------------------------------------------------------

struct Face {
    std::array<Point, 4> corner;   // strip order (0 1 / 2 3); a triangle has its last corner twice
};

struct Entry {   // the active gap list's
    std::uint32_t kind = 0, id = 0;
    int points = 0;
    std::string name;
};

// What the level's memory says, before anything is worked out (gap_gates_guest.cpp reads it, the test makes it up)
struct Raw {
    struct Command {
        std::uint32_t key = 0;       // the command point's: the name checksum of the model whose crossing runs it
        std::uint32_t target = 0;    // the checksum its 0xc9 opens the gap for, 0 none (it only closes)
        std::uint32_t id = 0;
    };
    std::vector<Command> commands;
    std::vector<Entry> list;
    std::map<std::uint32_t, std::vector<Face>> models;                  // the trigger faces by the model's checksum
    std::map<std::uint32_t, std::vector<std::vector<Point>>> rails;     // the rails that link a trick object, by its checksum
    bool thps4 = false;                                                 // the level goes by THPS4's gap bits (thps4_hooks.hpp gap_rules)
};

struct Surface {
    std::vector<Face> faces;
    struct Edge { Point a, b, inward; };
    std::vector<Edge> rim;                          // the outer edges, with the unit direction into the face
    Point lo{}, hi{}, centre{};
    bool flat = false;
};

struct Gap {
    std::string name;     // as the game's list has it, "[...]"
    int points = 0;
    int colour = 0;       // in the palette
    std::vector<std::pair<int, int>> pairs;         // start and end surface, once each way round
    std::vector<int> lips;                          // the surfaces a lip trick completes it on (no end)
};

struct Level {
    std::vector<Surface> surfaces;
    std::vector<Gap> gaps;   // those that can be landed, one a name
    // for the log and the test: the ids opened, those left out (no closer, not in the list, no name, a goal's own, a surface not loaded), the surfaces asked for and not found
    int ids = 0, left_out = 0, missing = 0;
};

[[nodiscard]] Level build(const Raw& raw);
[[nodiscard]] Raw read_level(RetailMemory& memory, bool thps4);
[[nodiscard]] std::string plain_name(const std::string& name);   // without the brackets

// ---- the state a player's gaps are in (the host's: the mode's count) -------------------------------------------------------------------------------------------------------

enum class State { open, pending, done };                             // pending: in the combo now
void set_state(int player, const std::string& name, State state);     // by the name as the game shows it; case and brackets do not matter
void reset_states(int player);                                        // all open, as when nobody ever set one
[[nodiscard]] State state_of(int player, const std::string& name);

// ---- the picture -------------------------------------------------------------------------------------------------------------------------------------------------------------

constexpr float kReach = 4000.0f;      // a gap's arc and label come on with its start this near the skater
constexpr float kFar = 9000.0f;        // no gate is drawn beyond

struct View {
    weather::Camera camera;
    Point skater{};
    int player = 0;
    double seconds = 0.0;     // the game's own time: a pause holds it
};

// The gates of a view as alpha-blended triangles (SRC_ALPHA / INV_SRC_ALPHA, depth-tested, not written); appended to `out`
void draw(const Level& level, const View& view, std::vector<OtHalVertex>& out);

struct Label {
    std::string name, under;   // "500 POINTS", "LIP TRICK"
    float x = 0, y = 0;        // the first line's middle on the screen, in its pixels
    float size = 1.0f;         // 0..1, smaller far away
    std::uint8_t rgb[3] = {};
};
[[nodiscard]] std::vector<Label> labels(const Level& level, const View& view);

// ---- the level in play, shared by the drawing (DrawKit) and the labels (FrontScreens) ---------------------------------------------------------------------------------------

// The gates of the level in play, read again when a level (or its second region) was loaded; null with the switch off, in the menus' level or without a gap
[[nodiscard]] const Level* current(RetailMemory& memory);
[[nodiscard]] weather::Camera camera_of(RetailMemory& memory, std::uint32_t view, std::uint32_t edges);
[[nodiscard]] Point skater_at(RetailMemory& memory, int player, const weather::Camera& camera);   // the camera's place without that skater
double& seconds() noexcept;

}  // namespace opentony::runtime::gap_gates
