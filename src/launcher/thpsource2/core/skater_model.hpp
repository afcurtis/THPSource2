// A skater's in-game model as a still picture (Settings > Player; docs/launcher/home.md, docs/PSX_ASSETS.md "Skater models as pictures"): the .psx of THPS2's, THPS1's (both in
// the unpacked game data), THPS3's and THPS4's skaters, in the standing pose the file is in. Drawn on the CPU. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace thpsource2 {

struct ModelPicture {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;   // straight alpha, 0 outside the skater
};

// The model file `skater` wears: the imported style `ref` when it is his and here, else THPS2's style `look`, a new skater's first. Empty: none (a created skater, no game data).
// `dreamcast`: a THPS1 style is the import's of its Dreamcast disc when it is there (as the game chooses: kits/dreamcast_files.hpp)
std::filesystem::path skater_model_file(const std::filesystem::path& data, const std::filesystem::path& imported, int skater, int look, const std::string& ref,
                                        bool dreamcast = false);

// `file` (a skater's .psx) drawn `height` pixels tall, as wide as he is, without his skateboard (its art is under it: the launcher shows the deck beside him); false for anything that is not such a file
[[nodiscard]] bool draw_skater_model(const std::vector<std::uint8_t>& file, int height, ModelPicture& out);

}  // namespace thpsource2
