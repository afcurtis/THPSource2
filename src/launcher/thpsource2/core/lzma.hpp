// THPSource2 launcher: an LZMA decoder (LZMA1 and LZMA2), for the files inside an Inno Setup installer (core/inno_setup.hpp). Portable, no library: the
// algorithm as the LZMA specification (lzma-specification.txt, public domain) describes it. Streams are raw, as Inno stores them:
//   LZMA1: 5 property bytes (lc/lp/pb, dictionary size), then the range-coded data, with or without the end marker;
//   LZMA2: 1 dictionary-size byte, then LZMA2 chunks up to the 0x00 end byte.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace thpsource2 {

// Reads up to `size` compressed bytes into `out`; 0 at the end of the input
using LzmaRead = std::function<std::size_t(std::uint8_t* out, std::size_t size)>;
// Takes decompressed bytes; false stops the decoder (it then reports "stopped")
using LzmaWrite = std::function<bool(const std::uint8_t* data, std::size_t size)>;

// Decodes until `limit` bytes are out, the end marker, or (LZMA2) the end byte. False with `error` for damaged data ("the compressed data is damaged"), input
// that ran out first ("the compressed data is cut short": what was decoded is written), or a write that said stop ("stopped").
bool lzma1_decode(const LzmaRead& read, const LzmaWrite& write, std::uint64_t limit, std::string& error);
bool lzma2_decode(const LzmaRead& read, const LzmaWrite& write, std::uint64_t limit, std::string& error);

}  // namespace thpsource2
