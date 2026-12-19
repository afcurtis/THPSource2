// The cover map of the level the game has loaded (weather.hpp): the static collision faces are read out of the game's memory, which is never written.
#pragma once

#include "retail_memory.hpp"
#include "weather.hpp"

#include <cstdint>
#include <vector>

namespace opentony::runtime::weather {

// The head of the level's environment object list (0x0056db28): what a level load replaces, so a change of it is a new level
[[nodiscard]] std::uint32_t environment_head(RetailMemory& memory);

// Reads every static collision face of the environment list into `cover` (begin ... finish). A face is a triangle or the two triangles of a quad, in world units
// (a model's vertices in whole units about the object's position). False when the list is empty.
bool collect_cover(RetailMemory& memory, Cover& cover);

// enhancedlights.md L1: a textured face of the environment list, with the game surface its texture is drawn from (face + 0x10: the texture record, + 0x14: its
// descriptor, word 0: the surface), its centre, unit normal and radius in world units, its object's index on the list (the level of detail << 28) and whether that object is rotated
struct TexturedFace {
    std::uint32_t surface = 0;
    float centre[3] = {};
    float normal[3] = {};
    float radius = 0.0f;   // the farthest corner from the centre
    std::uint32_t object = 0;
    bool rotated = false;
};
// Every textured face of the environment list and of its objects' rougher levels of detail (zones included: a window collides nothing). Empty when the list is.
std::vector<TexturedFace> collect_textured_faces(RetailMemory& memory);

}  // namespace opentony::runtime::weather
