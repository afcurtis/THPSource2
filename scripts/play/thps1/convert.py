"""PARTYMOD's THPS1 data (src/thps1/level.c, gap.c, vab.c; MIT, PARTYMANX) as C++: writes src/runtime/thps1_data.cpp (the tables runtime/level_set.cpp
writes into guest memory for the THPS1 level set). Run once when PARTYMOD's data changes; the output is tracked and reviewed like code.

    .tools/venv/bin/python scripts/play/thps1/convert.py [OUT.cpp]
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rows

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
    for m in re.finditer(r"struct vab_bank (vab_\w+) = \{(.*?)\n\};", text, re.DOTALL):
        sounds = []
        for s in re.finditer(r"\{\s*\.index = (-?\d+), \.vol = ([0-9.]+)f, \.tuning = (0x[0-9a-fA-F]+), \.name = \"([^\"]*)\", \.loop = (\d+), \.unk4 = (0x[0-9a-fA-F]+)\s*\}", m.group(2)):
            sounds.append((int(s.group(1)), s.group(2), int(s.group(3), 16), s.group(4), int(s.group(5)), int(s.group(6), 16)))
        out.append((names[m.group(1)], sounds))
    return out


# The level names the game shows where PARTYMOD has the original's (the person, 2026-12-13: "Skatepark Chicago" everywhere, scores.hpp kThps1Names)
NAMES = {"Skate Park": "Skatepark Chicago"}

# The goals' cash. PARTYMOD's rows give each goal $1 (THPS1's own "cash" was its tape count); the level goals screen after an Arcade CAREER run
# shows the amount, so these are dollar amounts that continue past THPS2's scale (Hangar 100..250 up to Philadelphia 2000..4000, $57,500 in all),
# rising by career order: 4,000..11,000 a level, $42,500 in all, so the Arcade career (THPS2's five, THPS1's six) totals $100,000.
# Order: High, Pro, S-K-A-T-E, the five things, the tape, 100%, Sick (slot 6, added 2026-12-20; each level's total kept). The contests' rows (vans,
# burnside, roswell) no run shows; they copy their place's.
GOAL_CASH = {
    "warehouse": (400, 550, 500, 550, 800, 400, 800),
    "school": (500, 700, 650, 800, 950, 400, 1000),
    "mall": (600, 1000, 800, 1000, 1200, 400, 1250),
    "vans": (600, 1000, 800, 1000, 1200, 400, 1250),
    "downtown": (800, 1200, 1000, 1200, 1400, 400, 1500),
    "jam": (1000, 1400, 1200, 1400, 1600, 400, 1750),
    "burnside": (1000, 1400, 1200, 1400, 1600, 400, 1750),
    "sf": (1250, 2000, 1600, 1600, 2050, 500, 2000),
    "roswell": (1250, 2000, 1600, 1600, 2050, 500, 2000),
}

# The score goals (the person, 2026-12-20): High, Pro and a Sick score in slot 6 (an empty row in PARTYMOD's data), ramping up from THPS2's
# Philadelphia (50,000 / 125,000 / 250,000) in career order at a veteran's scale, ~27% a level. The contests copy their place's (no run shows them).
SCORES = {
    "warehouse": (55000, 140000, 275000),
    "school": (70000, 175000, 350000),
    "mall": (90000, 225000, 450000),
    "vans": (90000, 225000, 450000),
    "downtown": (115000, 285000, 575000),
    "jam": (140000, 350000, 700000),
    "burnside": (140000, 350000, 700000),
    "sf": (180000, 450000, 900000),
    "roswell": (180000, 450000, 900000),
}
SICK_SLOT = 6


def score_goal(name: str, score: int) -> dict:
    return {"type": 0, "score": score, "name": f"{name} - {score:,} Points"}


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
        w(f"    {{{cstr(NAMES.get(r['levelName'], r['levelName']))}, {cstr(r.get('pCityName'))}, {cstr(r.get('pVab'))}, {r.get('isCompetition', 0)}u, {cstr(r.get('pTRGName'))},")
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
        cash = GOAL_CASH[key]
        assert [g.get("type", -1) for g in goals[:6]] == [0, 0, 1, 4, 6, 7], key
        assert goals[SICK_SLOT].get("type", -1) == -1, key
        high, pro, sick = SCORES[key]
        goals = list(goals)
        goals[0], goals[1], goals[SICK_SLOT] = score_goal("High Score", high), score_goal("Pro Score", pro), score_goal("Sick Score", sick)
        for i, g in enumerate(goals):
            c = cash[i] if i < len(cash) else g.get("cash", 0)
            w(f"         {{{g.get('type', -1)}, {g.get('score', 0) & 0xffffffff}u, {cstr(g.get('unit'))}, {c}u, {cstr(g.get('name'))}, {g.get('maybe_hidden', 0)}u}},")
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
