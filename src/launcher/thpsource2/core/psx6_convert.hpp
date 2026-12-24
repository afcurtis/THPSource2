// THPS1's Dreamcast model and level files (.PSX version 6) made into the version 4 files the game reads (plans dreamcastTHPS1.md D3; the format: docs/PSX_ASSETS.md
// "Version 6"). Portable, no file access; the input is untrusted: every size, offset and count is checked.
//
// Objects, models, vertices, normals, colours, checksums and tags are copied unchanged, so object places (the blockmap, the wibble lists) stay right. What changes:
//  - a texture (PowerVR: twiddled, VQ or plain rows; 1555, 565, 4444) becomes 8-bit texels with a palette of its own (named by the texture's checksum), at full size;
//  - a textured face is written with 8-bit coordinates in retail's place (what shatter reads) and with its 16-bit ones behind them, marked with runtime/wide_face.hpp's flag;
//  - a face a wibble list moves carries its coordinates twice: the ones drawn, which the game rewrites, and the ones they are moved from.
// `pictures` holds each texture in its own colours and 8-bit alpha, named by the key the game's upload of the converted one gets: a folder of them is an OT_TEXTURE_PACK.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "png.hpp"

namespace thpsource2::psx6 {

constexpr int kVersion = 1;   // of what convert() writes: raise it with any change (the pictures' keys, an upscaled set and its class table hang on it)

struct TexturePicture {
    std::uint64_t key = 0;        // src/hal/texture_key_hash.h
    std::uint32_t checksum = 0;   // the texture's name in the file
    png::Image picture;
    bool alpha = false;           // some texel is not opaque
    bool tiled = false;           // some face of the file repeats it (the upscaler's border goes round it then)
};

struct Converted {
    std::vector<std::uint8_t> file;
    std::vector<TexturePicture> pictures;
};

[[nodiscard]] bool is_version6(const std::vector<std::uint8_t>& file);
// False, with `error`, for a file that is not version 6 or does not hold together; `out` is then not to be used
[[nodiscard]] bool convert(const std::vector<std::uint8_t>& file, Converted& out, std::string& error);

}  // namespace thpsource2::psx6
