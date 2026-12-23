"""A gap really landed in Arcade's GAP ATTACK, and one bailed, headless (plans gapattack.md, G2): .tools/venv/bin/python scripts/play/qs/gap_landed.py

THPS2's School II, the skater put through a gap's two trigger boxes in the air by pokes of his place (as trophy_kinds.py's `gaps`): the game opens and closes the gap
itself. `land`: he is let down, the count goes up and the gate fades; `bail`: he is thrown at the ground, the count stays and the gate is open again.
Output: build/play/qs/gap-landed/CASE.txt. How a landed gate looks: OT_GAP_TEST=99 (qs/arcade_gaps.sh)."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/qs")]
from trophy_kinds import DATA, gap_places, quick, run, skater_at, sweeps

OUT = ROOT / "build/play/qs/gap-landed"
GAP = 3302   # (DROP OUT ROOF GAP)


def case(name: str, start: int, skater: int, pair: tuple) -> bool:
    OUT.mkdir(parents=True, exist_ok=True)
    pokes, at = sweeps(skater, start + 60, [pair], 0.1, 0, 0x10000)
    if name == "bail":
        pokes.pop()   # (the fall is not taken off)
        pokes += [f"{poll}:{skater + 0x50:08x}=0x60000" for poll in range(at, at + 40)]
    text = run(f"gap-{name}", at + 500, [], {**quick(1, 12), "OT_QUICK_MODE": "gaps", "OT_POKE_AT_POLL": ",".join(pokes)})
    (OUT / f"{name}.txt").write_text(text)
    lines = re.findall(r"^gap attack: (.*)", text, re.MULTILINE)
    print(name, lines)
    pending = any(re.match(r"[1-9]\d* in the combo", line) for line in lines)
    counted = any(re.match(r"[1-9]\d* of \d+ at", line) for line in lines)
    closed = "0 in the combo" in lines
    right = pending and closed and counted == (name == "land") and not re.search(r"CRASH|FATAL", text)
    print(f"{'ok  ' if right else 'FAIL'} {name}: " + ("the gap counts" if name == "land" else "the gap does not count"))
    return right


def main() -> int:
    start, skater = skater_at("gap-attack", {**quick(1, 12), "OT_QUICK_MODE": "gaps"})
    pair = gap_places(DATA / "SKSL2_T.TRG", DATA / "SKSL2.PSX")[GAP]
    print(f"skater {skater:08x} at poll {start}, boxes {pair}")
    results = [case(name, start, skater, pair) for name in ("land", "bail")]   # (both run, also after a failure)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
