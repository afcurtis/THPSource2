"""Arcade's DECK row: writes src/launcher/thpsource2/core/deck_names_generated.hpp, the name of each deck a skater can ride, as the Skate Shop shows it.

    .tools/venv/bin/python scripts/play/qs/deck_names.py [OUT.hpp]

From the Value exe (build/hooks/selftest/canonical/THawk2.exe): each character's set of eight deck records at 0x0053a3fc (0x170 bytes a set, 0x20 a deck:
+0 the picture's file, +4 the name, +0xc/+0x10/+0x14 the three stat levels), and the twelve extra decks at 0x0053c078 that a set with bit 1 of its flag byte
(+0x118: the created skaters, 13..16) also offers (SkaterKit::deck_record, 0x0048f090).
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[3]
EXE = ROOT / "build/hooks/selftest/canonical/THawk2.exe"
SETS = 0x0053A3FC
EXTRA = 0x0053C078


def main() -> int:
    out_path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "src/launcher/thpsource2/core/deck_names_generated.hpp"
    pe = pefile.PE(str(EXE))

    def read(va: int, n: int) -> bytes:
        return pe.get_data(va - pe.OPTIONAL_HEADER.ImageBase, n)

    def name(record: int) -> str:
        at = struct.unpack("<I", read(record + 4, 4))[0]
        return read(at, 48).split(b"\0")[0].decode("latin-1")

    sets = [[name(SETS + c * 0x170 + d * 0x20) for d in range(8)] for c in range(20)]
    flags = [read(SETS + c * 0x170 + 0x118, 1)[0] for c in range(20)]
    extra = [name(EXTRA + d * 0x20) for d in range(12)]

    def file(record: int) -> str:
        at = struct.unpack("<I", read(record, 4))[0]
        return read(at, 16).split(b"\0")[0].decode("latin-1").lower().removesuffix(".bmp")

    files = [[file(SETS + c * 0x170 + d * 0x20) for d in range(8)] for c in range(20)]
    extra_files = [file(EXTRA + d * 0x20) for d in range(12)]
    created = [c for c in range(20) if flags[c] & 2]
    assert created == [13, 14, 15, 16], created

    def quoted(text: str) -> str:
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'

    L = []
    w = L.append
    w("// Written by scripts/play/qs/deck_names.py from the Value exe's deck records: each character's eight decks (0x0053a3fc), then the twelve more a created")
    w("// skater's set offers (0x0053c078). Regenerate rather than edit by hand.")
    w("#pragma once")
    w("")
    w("#include <array>")
    w("")
    w("namespace thpsource2 {")
    w("")
    w("inline constexpr std::array<std::array<const char*, 8>, 20> kDeckSetNames = {{")
    for c in range(20):
        w(f"    {{{', '.join(quoted(n) for n in sets[c])}}},")
    w("}};")
    w("")
    w("inline constexpr std::array<const char*, 12> kExtraDeckNames = {")
    for k in range(0, 12, 4):
        w(f"    {', '.join(quoted(n) for n in extra[k:k + 4])},")
    w("};")
    w("")
    w("// the pictures' files (without .bmp; the board in play is the same name with 'g' for its third letter)")
    w("inline constexpr std::array<std::array<const char*, 8>, 20> kDeckSetFiles = {{")
    for c in range(20):
        w(f"    {{{', '.join(quoted(n) for n in files[c])}}},")
    w("}};")
    w("")
    w("inline constexpr std::array<const char*, 12> kExtraDeckFiles = {")
    for k in range(0, 12, 4):
        w(f"    {', '.join(quoted(n) for n in extra_files[k:k + 4])},")
    w("};")
    w("")
    w("}  // namespace thpsource2")
    out_path.write_text("\n".join(L) + "\n", newline="\n")
    print(f"{out_path}: 20 sets, 12 extra decks")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
