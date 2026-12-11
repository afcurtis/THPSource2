"""PARTYMOD's THPS1 data (src/thps1/level.c, gap.c, vab.c; MIT, PARTYMANX) as C++: writes src/runtime/thps1_data.cpp (the tables runtime/level_set.cpp
writes into guest memory for the THPS1 level set). Run once when PARTYMOD's data changes; the output is tracked and reviewed like code.

    .tools/venv/bin/python scripts/play/thps1/convert.py [OUT.cpp]
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rows  # noqa: E402  (parse_partymod, ORDER)

ROOT = Path(__file__).resolve().parents[3]
SRC = rows.PARTYMOD.parent


def cstr(s: str | None) -> str:
    if s is None:
        return "nullptr"
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def gaps() -> list[tuple[int, int, int, str]]:
    text = (SRC / "gap.c").read_text()
    out = []
    for m in re.finditer(r"\{\s*\.maybe_type = (0x[0-9a-fA-F]+|\d+), \.id = (0x[0-9a-fA-F]+|\d+), \.score = (\d+), \.name = \"([^\"]*)\"\s*\}", text):
        out.append((int(m.group(1), 0), int(m.group(2), 0), int(m.group(3)), m.group(4)))
    return out


def banks() -> list[tuple[str, list[tuple]]]:
    text = (SRC / "vab.c").read_text()
    names = dict(re.findall(r"char \*(vab_\w+)_name = \"([^\"]*)\";", text))
    out = []
    for m in re.finditer(r"struct vab_bank (vab_\w+) = \{(.*?)\n\};", text, re.S):
        sounds = []
        for s in re.finditer(r"\{\s*\.index = (-?\d+), \.vol = ([0-9.]+)f, \.tuning = (0x[0-9a-fA-F]+), \.name = \"([^\"]*)\", \.loop = (\d+), \.unk4 = (0x[0-9a-fA-F]+)\s*\}", m.group(2)):
            sounds.append((int(s.group(1)), s.group(2), int(s.group(3), 16), s.group(4), int(s.group(5)), int(s.group(6), 16)))
        out.append((names[m.group(1)], sounds))
    return out


def main() -> int:
    out_path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "src/runtime/thps1_data.cpp"
    pm = rows.parse_partymod()
    L = []
    w = L.append
    w("// The THPS1 level set's data: PARTYMOD's src/thps1/level.c, gap.c and vab.c (MIT, Copyright (c) 2024 PARTYMANX; THIRD_PARTY_NOTICES.md), converted by")
    w("// scripts/play/thps1/convert.py. The level rows are PARTYMOD's SLevel (the Value build's 0x1ac-byte row), the gaps its list \"derived from SLUS_008.60\", the")
    w("// sound banks the eight it writes over VABLookup's banks 4..11. Regenerate rather than edit by hand.")
    w('#include "level_set.hpp"')
    w("")
    w("namespace opentony::runtime::level_set {")
    w("")
    w("const Thps1Row kThps1Rows[kThps1Levels] = {")
    for key in rows.ORDER:
        r = pm[key]
        ml, ep, tt = r.get("map_loc", [0, 0]), r.get("ExtraPolyBuffer", [0, 0]), r.get("TrickTipMask", [0, 0])
        w(f"    {{{cstr(r['levelName'])}, {cstr(r.get('pCityName'))}, {cstr(r.get('pVab'))}, {r.get('isCompetition', 0)}u, {cstr(r.get('pTRGName'))},")
        w("     {" + ", ".join(f"{r.get(k, 0)}u" for k in ("GoldScore", "SilverScore", "BronzeScore", "GoldCash", "SilverCash", "BronzeCash")) + "},")
        w(f"     {cstr(r.get('pImageName'))}, {r.get('STR', 0)}u, {{{ml[0] & 0xffffffff:#x}u, {ml[1] & 0xffffffff:#x}u}}, {cstr(r.get('pGoalsImage'))}, "
          f"{r.get('CashToUnlock', 0)}u, {r.get('MedalsToUnlock', 0)}u, {r.get('Crowd', 0)}u,")
        w(f"     {{{ep[0]:#x}u, {ep[1]:#x}u}}, {{{tt[0] & 0xffffffff:#x}u, {tt[1] & 0xffffffff:#x}u}}, {r.get('FMV', 0)}u,")
        w("     {" + ", ".join(str(r.get(k, 0)) for k in ("IntroStartPosX", "IntroStartPosY", "IntroStartPosZ")) + "}, {"
          + ", ".join(str(r.get(k, 0)) for k in ("IntroStartAngX", "IntroStartAngY", "IntroStartAngZ")) + "},")
        w(f"     {r['ActiveGapLower']:#x}u, {r['ActiveGapUpper']:#x}u,")
        w("     {")
        goals = r["goals"][:10]
        assert len(goals) == 10, key
        for g in goals:
            w(f"         {{{g.get('type', -1)}, {g.get('score', 0) & 0xffffffff}u, {cstr(g.get('unit'))}, {g.get('cash', 0)}u, {cstr(g.get('name'))}, {g.get('maybe_hidden', 0)}u}},")
        w("     }},")
    w("};")
    w("")
    gl = gaps()
    w(f"const Thps1Gap kThps1Gaps[{len(gl)}] = {{")
    for t, i, s, n in gl:
        w(f"    {{{t:#x}u, {i}u, {s}u, {cstr(n)}}},")
    w("};")
    w(f"const std::size_t kThps1GapCount = {len(gl)};")
    w("")
    bl = banks()
    assert len(bl) == 8, len(bl)
    for bi, (name, sounds) in enumerate(bl):
        w(f"static const Thps1Sound kBank{bi}[] = {{")
        for idx, vol, tun, nm, loop, unk in sounds:
            w(f"    {{{idx}, {vol}f, {tun:#x}u, {cstr(nm)}, {loop}u, {unk:#x}u}},")
        w("};")
    w("")
    w("const Thps1Bank kThps1Banks[kThps1BankCount] = {")
    for bi, (name, sounds) in enumerate(bl):
        w(f"    {{{cstr(name)}, kBank{bi}, {len(sounds)}}},")
    w("};")
    w("")
    w("}  // namespace opentony::runtime::level_set")
    out_path.write_text("\n".join(L) + "\n", newline="\n")
    print(f"{out_path}: {len(rows.ORDER)} rows, {len(gl)} gaps, {len(bl)} banks ({', '.join(f'{n} {len(s)}' for n, s in bl)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
