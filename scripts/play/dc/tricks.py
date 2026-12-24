"""Two skaters doing one trick of each kind in Split Screen on THPS1's Warehouse (plans dreamcastTHPS1.md D9): flips, grabs, specials, grinds, manuals and a fall, both at once,
to hold a skater from the Dreamcast disc against THPS2's own, or to look at two of the disc's.

    .tools/venv/bin/python scripts/play/dc/tricks.py TAG ROW[:STYLE] ROW[:STYLE] [VAR=value ...]      e.g.  hawk 0:hawk 0      (no style: THPS2's own model)
      -> build/play/dc/tricks/TAG.png (a row a trick; player one, player two, at six moments), frames and output.txt in build/play/shots/split/dct-TAG/

Both wear the same deck. A run finds the skaters' addresses first when build/play/dc/tricks/skaters.txt has not got them (they move with the build and the models); one more when they were wrong.
The skaters are placed and set riding by pokes (moves/moves.py `placed`), the keys are both controllers'.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/moves")]
import moves
import tricks

from tony.hooks import _wine_z_path

IMPORTED = ROOT / "build/dc/imported/America"
OUT = ROOT / "build/play/dc/tricks"
PLAYERS = (0x0056A858, 0x0056A85C)
OLLIE, UP, DOWN, LEFT, RIGHT = 0, 11, 12, 13, 14           # SDL's button numbers
PADS = {1: (UP,), 2: (DOWN,), 3: (LEFT,), 4: (RIGHT,), 5: (UP, LEFT), 6: (UP, RIGHT), 7: (DOWN, LEFT), 8: (DOWN, RIGHT)}
BUTTON = {9: 1, 10: 2, 12: 3}
FLOOR = ((4500, -60, 8300), (5400, -60, 8300))             # beside the low rail
RAIL = ((4932, -215, 8450), (4932, -215, 9150))            # over it: it runs along z at x 4932, y -150, from 8243 to 10793
HANG, GAP, LEAD = 60, 230, 280
MOMENTS = (4, 10, 16, 24, 36, 64)                             # polls after the trick's button
LATE = -50                                                 # the frame that shows a poll has a number about this much lower
# the trick, where, polls held up in the air, polls its button is held
PLAN = (("kickflip", "floor", HANG, 8), ("indy", "floor", HANG, 40), ("triple kickflip", "floor", HANG + 20, 8), ("indy backflip", "floor", HANG + 20, 40), ("50-50", "rail", 14, 90),
        ("darkslide", "rail", 24, 90), ("manual", "ground", 0, 4), ("casper", "ground", 0, 8), ("fall", "floor", 20, 120))


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    tag, who = sys.argv[1], [a.partition(":") for a in sys.argv[2:4]]
    OUT.mkdir(parents=True, exist_ok=True)
    ident, known = tricks.catalog(str(IMPORTED))
    ordinary, special = tricks.tables()
    block, keys_of, used = [0xFF] * 0x35, {"50-50": [12], "manual": [1, 2], "fall": [2, 9]}, set()
    for name, *_ in PLAN:
        if name in keys_of:
            continue
        index, flags = known[name]
        if flags & 0x8000:
            slot = sum(1 for k in range(5) if block[0x2B + k] != 0xFF)
            combo = next(k for k, c in enumerate(special) if k not in used and (c[-1] == 12) == bool(flags & 0x4800) and {c[0], c[1]} != {1, 2})
            used.add(combo)
            block[0x2B + slot], block[0x30 + slot], keys_of[name] = index, combo, special[combo]
        else:
            slot = next(k for k in range(6, 22) if block[k] == 0xFF)
            block[slot], keys_of[name] = index, ordinary[slot]
    block[18] = known["indy"][0]                          # the fall's grab, held to the ground: down + Grab
    tricks_hex = bytes(block).hex()

    pads: list[tuple[int, str]] = []
    timeline = []

    def press(poll: int, buttons: tuple[int, ...], hold: int) -> None:
        for pad in ("pad", "pad2"):
            for b in buttons:
                pads.extend([(poll, f"{poll} {pad} down {b}"), (poll + hold, f"{poll + hold} {pad} up {b}")])

    at = LEAD
    for name, where, hang, hold in PLAN:
        begin = at
        poll = at + 14                                    # on the floor by then
        lift = 0
        if where == "floor":
            press(poll, (OLLIE,), 6)
            poll += 14
            lift = poll
        elif where == "rail":
            poll = at + 4
            lift = at + 2
        *directions, button = keys_of[name] if name != "manual" else [*keys_of[name], 0]
        for k, d in enumerate(directions):
            last = k + 1 == len(directions)
            press(poll, PADS[d], (hold if name == "fall" else 12) if last and button else 4)
            poll += 4 if last else 8
        if button:
            press(poll, (BUTTON[button],), hold)
        timeline.append((name, where, begin, lift, hang, poll))
        at += GAP
    end = at + 20
    keys = OUT / f"{tag}.txt"
    keys.write_text("\n".join(text for _, text in sorted(pads, key=lambda p: p[0])) + "\n")
    frames = [poll + m + LATE for *_, poll in timeline for m in MOMENTS]

    split = f"mode=5,layout=side,p2={who[1][0]}:0,hcap=0:0,time=2,tricks={tricks_hex},deck1=thps1:b1hawk05,deck2=thps1:b1hawk05"
    split += "".join(f",style{i + 1}=thps1:{w[2]}" for i, w in enumerate(who) if w[2])
    env = [f"OT_QUICK_START=0,{who[0][0]}", "OT_LEVEL_SET=thps1", "OT_PARK_UNLIMITED=1", "OT_RETAIL_FIXES=1", "OT_ANISOTROPY=16", "OT_INTERNAL_RESOLUTION=1280x960",
           f"OT_IMPORT_DIR={_wine_z_path(IMPORTED)}", f"OT_SPLIT_SCREEN={split}", f"OT_QUICK_TRICKS={tricks_hex}", f"OT_TRICK_LIST={ident}", "OT_P1_INPUT=pad1", "OT_P2_INPUT=pad2", f"OT_INPUT_LOG={_wine_z_path(keys)}",
           *(a for a in sys.argv[4:] if "=" in a)]
    folder = ROOT / "build/play/shots/split" / f"dct-{tag}"

    def play(polls: int, shots: list[int], extra: list[str]) -> tuple[str, list[int]]:
        subprocess.run([str(ROOT / ".tools/venv/bin/python"), str(ROOT / "scripts/play/shots/split_screen.py"), f"dct-{tag}", "0", str(polls), ",".join(map(str, shots)), *env, *extra],
                       cwd=ROOT, timeout=1500, check=False, capture_output=True)
        text = (folder / "output.txt").read_text(errors="replace")
        return text, [int((re.findall(rf"watch poll \d+: {p:08x} \w+ -> (\w+)", text) or ["0"])[-1], 16) for p in PLAYERS]

    pointers = ",".join(f"{p:08x}" for p in PLAYERS)
    store = OUT / "skaters.txt"
    skaters = [int(v, 16) for v in store.read_text().split()] if store.exists() else play(200, [199], [f"OT_WATCH_WORDS={pointers}"])[1]
    for _ in range(2):
        print("skaters", [f"{s:08x}" for s in skaters])
        store.write_text(" ".join(f"{s:x}" for s in skaters))
        pokes: list[str] = []
        for _, where, begin, lift, hang, _ in timeline:
            for s, place in zip(skaters, RAIL if where == "rail" else FLOOR, strict=True):
                pokes += moves.placed(f"to:{','.join(map(str, place))}", begin, s) + moves.placed(f"ride:0,1:{45000 if where == 'rail' else 15000}", begin + 1, s)
                pokes += [f"{poll}:{s + 0x2F70:08x}={tricks.FULL:#x}" for poll in (begin, lift or begin + 10)]
                pokes += [f"{poll}:{s + 0x50:08x}=0" for poll in range(lift, lift + hang)]
        watch = ",".join(f"{s + k:08x}" for s in skaters for k in (0x30B8, 0x2DD4, 0xF4, 0x2F64, 0xC, 0x10))
        text, seen = play(end, frames, [f"OT_WATCH_WORDS={pointers},{watch}", f"OT_POKE_AT_POLL={','.join(pokes)}"])
        if seen == skaters:
            break
        skaters = seen
    print("\n".join(dict.fromkeys(line[:200] for line in text.splitlines() if re.match(r"style:|deck:|split: round|options: quick start|game: ASSERT|CRASH|FATAL", line))))
    for name, _, begin, _, _, poll in timeline:
        for i, s in enumerate(skaters):
            seen_here = {offset: list(dict.fromkeys(int(v, 16) for p, v in re.findall(rf"watch poll (\d+): {s + offset:08x} \w+ -> (\w+)", text) if begin <= int(p) < begin + GAP))
                         for offset in (0x30B8, 0x2DD4, 0xF4, 0x2F64)}
            print(f"{name} (button {poll}) player {i + 1}: states {seen_here[0x30B8]} manual {seen_here[0x2DD4][:4]} animations {list(dict.fromkeys(v >> 16 for v in seen_here[0xF4]))} bail {seen_here[0x2F64][:4]}")
    sheet = None
    for row, (*_, poll) in enumerate(timeline):
        for column, moment in enumerate(MOMENTS):
            path = folder / f"frame_{poll + moment + LATE:05d}.png"
            if not path.exists():
                continue
            picture = Image.open(path).convert("RGB")
            wide, high = picture.size
            for i, x in enumerate((wide // 4, 3 * wide // 4)):
                cell = picture.crop((x - wide * 13 // 100, high * 32 // 100, x + wide * 13 // 100, high * 97 // 100)).resize((190, 330))
                sheet = sheet or Image.new("RGB", (190 * 2 * len(MOMENTS), 330 * len(timeline)))
                sheet.paste(cell, (190 * (column + i * len(MOMENTS)), 330 * row))
    if sheet:
        sheet.save(OUT / f"{tag}.png")
        print(OUT / f"{tag}.png", Image.open(path).size)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
