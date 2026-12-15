// The THPSource2 park editor (host_options park_unlimited, plans leveleditor.md L2-L6): what differs from retail's editor, in one place. Off (every gate and
// scenario), each answer is retail's.
#pragma once

#include "host_options.hpp"
#include "park_format.hpp"

#include <cstdint>

namespace opentony::runtime::park_extended {

inline bool on() { return host_options().park_unlimited; }

// The bytes of a guest buffer that holds a park image: retail's 0x1e00, or room for the largest park in THPSource2's format
inline std::uint32_t image_bytes() { return on() ? park_format::kImageCapacity : 0x1e00u; }

// The editor's cell as the generator keeps it (retail: 0x10 bytes, five u16 piece slots at +0, five turns at +0xa, the layers used at +0xf)
struct CellLayout {
    std::uint32_t stride;
    std::uint32_t layers;
    std::uint32_t turns;
    std::uint32_t used;
};
inline CellLayout cell_layout() { return {0x10, 5, 0xa, 0xf}; }

}  // namespace opentony::runtime::park_extended
