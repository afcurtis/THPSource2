"""Arcade CAREER's cash table: writes src/hooks/kits/arcade_career_cash_generated.hpp, what each goal and each cash pickup of the career's levels pays, for the
CASH line under the CAREER list and the goals screen's CAREER TOTAL (arcade_career.hpp). Rerun when the goal cash (THPS2: the Value exe's level table; THPS1:
scripts/play/thps1/convert.py GOAL_CASH) or a level's TRG changes.

    .tools/venv/bin/python scripts/play/qs/career_cash.py [OUT.hpp]

Pickups: a TRG power-up node (type 5) of kind 24 ($250), 25 ($50) or 26 ($100) (world_extra.cpp powerup_take_effect); the level's load numbers them in node
order (retail 0x00415510..0x0041553c writes the count, 0x0055fe08, into the node's byte +3), and that number is the bit of the career record's two cash words.
Needs the canonical exe (build/hooks/selftest/canonical/THawk2.exe) and the extracted ALL.PKR (build/assets/all-pkr).
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/thps1"))
import convert  # noqa: E402  (GOAL_CASH)
import rows  # noqa: E402  (value_rows, ORDER)
from tony.assets import TrgArchive  # noqa: E402

DATA = ROOT / "build/assets/all-pkr/files/data"
PICKUP = {24: 250, 25: 50, 26: 100}
THPS2_CHAIN = [0, 1, 3, 4, 6]            # arcade_career.hpp kThps2Chain
THPS1_CHAIN = [0, 1, 2, 4, 5, 7]         # kThps1Chain less 14
THPS1_TRG = {0: "SKWARE", 1: "SKSCHL", 2: "SKMALL", 4: "SKDOWN", 5: "SKJAM", 7: "SKSF"}


def pickups(trg: str) -> list[int]:
    path = DATA / f"{trg}_T.TRG"
    archive, data = TrgArchive.read(path), path.read_bytes()
    return [PICKUP[data[n.offset + 2]] for n in archive.nodes if n.node_type == 5 and data[n.offset + 2] in PICKUP]


def main() -> int:
    out_path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "src/hooks/kits/arcade_career_cash_generated.hpp"
    value = rows.value_rows()
    levels = []
    for row in THPS2_CHAIN:
        r = value[row]
        goals = [g[3] for g in r["goals"]]
        assert len(goals) == 10, row
        levels.append((row, r["name"], goals, pickups(r["trg"].upper().removesuffix("_T"))))
    for row in THPS1_CHAIN:
        key = rows.ORDER[row]
        goals = list(convert.GOAL_CASH[key]) + [0] * 4
        levels.append((14 + row, key, goals, pickups(THPS1_TRG[row])))
    L = []
    w = L.append
    w("// Written by scripts/play/qs/career_cash.py: what each goal (by the bit of the career record's goal word) and each cash pickup (by the bit of its two cash")
    w("// words) of Arcade CAREER's levels pays. THPS2's goals from the Value exe's level table, THPS1's from scripts/play/thps1/convert.py GOAL_CASH, the pickups from")
    w("// the levels' TRGs. Regenerate rather than edit by hand.")
    w("#pragma once")
    w("")
    w("#include <array>")
    w("")
    w("namespace opentony::kitdll::arcade_career {")
    w("")
    w("struct LevelCash {")
    w("    int id;")
    w("    std::array<int, 10> goals;")
    w("    int pickup_count;")
    w("    std::array<int, 64> pickups;")
    w("};")
    w("")
    w(f"inline constexpr std::array<LevelCash, {len(levels)}> kLevelCash = {{{{")
    for lid, name, goals, picks in levels:
        assert len(picks) <= 64, name
        w(f"    // {name}: goals ${sum(goals)}, {len(picks)} pickups ${sum(picks)}")
        w(f"    {{{lid}, {{{', '.join(map(str, goals))}}}, {len(picks)}, {{{', '.join(map(str, picks))}}}}},")
    w("}};")
    w("")
    w("}  // namespace opentony::kitdll::arcade_career")
    out_path.write_text("\n".join(L) + "\n", newline="\n")
    total = sum(sum(g) + sum(p) for _, _, g, p in levels)
    print(f"{out_path}: {len(levels)} levels, ${total} in all")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
