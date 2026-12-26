// A skater's in-game model as pictures (Arcade's card, Settings > Player; docs/launcher/home.md, docs/PSX_ASSETS.md "Skater models as pictures"): the .psx of THPS2's, THPS1's (both
// in the unpacked game data), THPS3's and THPS4's skaters, in the idle of the game's player select. Drawn on the CPU. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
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

struct ModelPoint {
    float x = 0, y = 0, z = 0;
};
struct ModelTexture {
    int width = 0, height = 0;
    std::vector<std::uint16_t> pixels;
};

// A skater's model with its idle, without his skateboard (its art is under it: the launcher shows the deck beside him)
class SkaterModel {
public:
    static constexpr int kFrameRate = 30;   // the idle's, as the game plays it

    // `file` with the idle the player select gives `skater` (ANIMS_FE.PSX in `data`, the unpacked game's; his parts by the .psh beside `file`); without one of them, or with parts
    // the idle does not know, one frame in the pose the file stands in. False for anything that is not a skater
    [[nodiscard]] bool load(const std::filesystem::path& file, const std::filesystem::path& data, int skater);
    [[nodiscard]] bool load(const std::vector<std::uint8_t>& file);   // as the file stands
    // Gives the loaded model the idle: `parts` are its parts' names in order (styles::part_names). False with the model as it was
    [[nodiscard]] bool pose(const std::vector<std::string>& parts, const std::vector<std::uint8_t>& bank, int skater);

    [[nodiscard]] int frames() const { return static_cast<int>(frames_.size()); }
    [[nodiscard]] bool hanging() const { return hanging_; }   // from the top of the picture (Spider-Man), not standing on its lower edge
    [[nodiscard]] int width(int height) const;                // of a picture that tall, the same for every frame; 0: cannot be drawn
    [[nodiscard]] bool draw(int frame, int height, ModelPicture& out) const;

private:
    struct Vertex {
        std::size_t part = 0;
        ModelPoint own, stands;   // from its part's joint; where the file has it
    };
    struct Corner {
        std::size_t point = 0;
        float u = 0, v = 0;
    };
    struct Triangle {
        std::array<Corner, 3> corners;
        std::uint32_t texture = 0;
        std::size_t part = 0;
        bool repeats = false;   // the texture goes on past its edges
    };
    bool read(const std::vector<std::uint8_t>& file);
    void stand();
    void measure();

    std::size_t parts_ = 0;
    std::vector<Vertex> points_;
    std::vector<Triangle> triangles_;
    std::map<std::uint32_t, ModelTexture> textures_;
    std::vector<std::vector<ModelPoint>> frames_;   // every vertex's place, turned to the viewer
    ModelPoint low_, high_;                         // around all frames, so that he does not shift in his picture
    bool hanging_ = false;
};

// `file` (a skater's .psx) as it stands, drawn `height` pixels tall, as wide as he is, without his skateboard (its art is under it: the launcher shows the deck beside him); false for anything that is not such a file
[[nodiscard]] bool draw_skater_model(const std::vector<std::uint8_t>& file, int height, ModelPicture& out);

}  // namespace thpsource2
