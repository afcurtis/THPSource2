// Faces with 16-bit texture coordinates (plans dreamcastTHPS1.md D3): what the launcher's converter (core/psx6_convert) writes and RenderKit draws. No file of the PC game, of THPS3
// or of THPS4 has the flag (psx6_convert_test.cpp looks at all of ALL.PKR), so nothing else changes. Header only: the launcher includes it too.
//
// A textured face of a version 4 .PSX is: +0 u16 flags, u16 length in bytes; +4 four vertices; +8 colours; +0xc the normal, the collision flags; +0x10 the texture; +0x14 four
// (u8 u, u8 v) in texels; +0x1c the texture window (a tiled face's). A wide one always has the window's word, then:
//   +0x20 four (u16 u, u16 v), 512 a repeat of the texture: the ones drawn
//   +0x30 the same again, only in a face a wibble list moves (its length is then kMovedBytes): where RenderKit::apply_texture_wib moves the first ones from
#pragma once

#include <cstdint>

namespace opentony::runtime::wide_face {

inline constexpr std::uint32_t kFlag = 0x8000;        // in a face's flags
inline constexpr std::uint32_t kPairs = 0x20;
inline constexpr std::uint32_t kBase = 0x30;
inline constexpr std::uint32_t kBytes = 0x30;         // the face's length
inline constexpr std::uint32_t kMovedBytes = 0x40;
inline constexpr std::uint32_t kRepeat = 512;
inline constexpr int kTexel = 8;                      // what a wibble list's texel is in these units (the disc's lists still count the PlayStation's texels)

}  // namespace opentony::runtime::wide_face
