"""A gap really landed in Arcade's GAP ATTACK, and one bailed, headless (plans gapattack.md, G2): .tools/venv/bin/python scripts/play/qs/gap_landed.py

THPS2's School II, the skater put through a gap's two trigger boxes in the air by pokes of his place (as trophy_kinds.py's `gaps`): the game opens and closes the gap
itself. `land`: he is let down, the count goes up, the score by the gap's points, and the gate fades; `bail`: he is thrown at the ground, the count stays and the gate is open again. `hunt`: the same
landing by player one in a Split Screen's Gap Hunt on THPS1's School, whose gap names lie in the level set window (G3), and on THPS3's
Skater Island (`hunt3`, files from build/play/c3/imported).
Output: build/play/qs/gap-landed/CASE.txt. How a landed gate looks: OT_GAP_TEST=99 (qs/arcade_gaps.sh)."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/qs")]
from trophy_kinds import DATA, gap_places, quick, run, skater_at, sweeps

from tony.hooks import _wine_z_path

OUT = ROOT / "build/play/qs/gap-landed"
IMPORTED = ROOT / "build/play/c3/imported"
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
    counted = any(re.match(r"[1-9]\d* of \d+ at \S+, score [1-9]\d*$", line) for line in lines)
    closed = "0 in the combo" in lines
    right = pending and closed and counted == (name == "land") and not re.search(r"CRASH|FATAL", text)
    print(f"{'ok  ' if right else 'FAIL'} {name}: " + ("the gap counts" if name == "land" else "the gap does not count"))
    return right


def hunt(name: str, level: int, pair: tuple, up: float, **extra: str) -> bool:
    env = {**quick(level, 0), **extra, "OT_SPLIT_SCREEN": "mode=gaps,layout=side,p2=1:0,time=2,gates=1"}
    one = 0x0056A858   # player one's skater in a two-player game
    text = run(f"gap-{name}-a", 900, [], {**env, "OT_WATCH_WORDS": f"{one:08x}"})
    skater = [int(v, 16) for v in re.findall(rf"watch poll \d+: {one:08x} \w+ -> (\w+)", text) if int(v, 16)][-1]
    pokes, at = sweeps(skater, 400, [pair], up, 0, 0x10000)
    text = run(f"gap-{name}", at + 500, [], {**env, "OT_POKE_AT_POLL": ",".join(pokes)})
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{name}.txt").write_text(text)
    right = "split: player 1 has 1 gaps" in text and "split: player 2 has" not in text and not re.search(r"CRASH|FATAL", text)
    print(f"{'ok  ' if right else 'FAIL'} {name}: the gap counts for player one in Gap Hunt on a level of {extra['OT_LEVEL_SET']}")
    return right


def main() -> int:
    start, skater = skater_at("gap-attack", {**quick(1, 12), "OT_QUICK_MODE": "gaps"})
    pair = gap_places(DATA / "SKSL2_T.TRG", DATA / "SKSL2.PSX")[GAP]
    print(f"skater {skater:08x} at poll {start}, boxes {pair}")
    results = [case(name, start, skater, pair) for name in ("land", "bail")]   # (all run, also after a failure)
    results.append(hunt("hunt", 1, gap_places(DATA / "SKSCHL_T.TRG", DATA / "SKSCHL.PSX")[2010], 0.1, OT_LEVEL_SET="thps1"))
    island = gap_places(IMPORTED / "THPS3/aaskil_t.trg", IMPORTED / "THPS3/aaskil.psx")[2204]
    results.append(hunt("hunt3", 5, island, 0.9, OT_LEVEL_SET="thps3", OT_IMPORT_DIR=_wine_z_path(IMPORTED)))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
