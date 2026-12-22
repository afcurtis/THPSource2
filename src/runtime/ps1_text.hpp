// The French and German PSX discs' texts (Latin-1, with Windows-1252's OE) in the letters the game's fonts have: a letter without its accent, a German umlaut
// as two. Used where the THPS3 / THPS4 import reads a disc's goal texts (thps4_goals.cpp, the launcher's core/neversoft_wad.cpp).
#pragma once

#include <cstdint>
#include <string>

namespace opentony::runtime {

// Adds byte `c` to `out` (`next`, the byte after it, says how a capital's second letter is written: "Oeffne", "KOENNEN"); false when it is no letter known here
inline bool append_plain_letter(std::string& out, std::uint8_t c, std::uint8_t next) {
    static constexpr struct {
        std::uint8_t first, last;
        const char* plain;
    } kLetters[] = {{0xc0, 0xc3, "A"},  {0xc7, 0xc7, "C"},  {0xc8, 0xcb, "E"},  {0xcc, 0xcf, "I"},  {0xd1, 0xd1, "N"},  {0xd2, 0xd5, "O"},
                    {0xd9, 0xdb, "U"},  {0xe0, 0xe3, "a"},  {0xe7, 0xe7, "c"},  {0xe8, 0xeb, "e"},  {0xec, 0xef, "i"},  {0xf1, 0xf1, "n"},
                    {0xf2, 0xf5, "o"},  {0xf9, 0xfb, "u"},  {0xc4, 0xc4, "AE"}, {0xd6, 0xd6, "OE"}, {0xdc, 0xdc, "UE"}, {0x8c, 0x8c, "OE"},
                    {0xe4, 0xe4, "ae"}, {0xf6, 0xf6, "oe"}, {0xfc, 0xfc, "ue"}, {0x9c, 0x9c, "oe"}, {0xdf, 0xdf, "ss"}};
    for (const auto& letter : kLetters) {
        if (c >= letter.first && c <= letter.last) {
            out += letter.plain;
            if (letter.plain[1] == 'E' && ((next >= 'a' && next <= 'z') || next >= 0xdf)) {
                out.back() = 'e';
            }
            return true;
        }
    }
    return false;
}

}  // namespace opentony::runtime
