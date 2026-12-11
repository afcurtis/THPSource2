"""The THPS1 Career (plans thps1.md T5) headless in the 64-bit standalone, as the launcher's Classic Mode THPS1 button starts it (OT_LEVEL_SET=thps1-career):
PLAY's career through the real menus to the first level (THPS1 Warehouse, row 0), with four of its goals already got (every character's level-0 mask 0x000f:
High, Pro, S-K-A-T-E, the boxes), then the skater put on the hidden tape. The fifth goal makes the doubled count 10: the 100% goal (type 7, goal 5) must follow.
Career_GiveGoal and Career_GiveGoalType are watched; the record's cash total (the goal count the stats step by), decks and first stat are read at the end.

    .tools/venv/bin/python scripts/play/thps1/career.py [SHOTS]     # SHOTS: comma list of polls for frames (default: the loading screen and the level)

Prints the set lines, the award calls and a verdict; frames and run.txt in build/play/qs/thps1-career/.
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tony import sdl3  # noqa: E402
from tony import standalone_boot as sb  # noqa: E402
from tony import standalone_warehouse as sw  # noqa: E402
from tony.hal import video  # noqa: E402

import goals  # noqa: E402  (its items(), career_keys(); sets the 64-bit build)

RECORDS = 0x00568A6C
STRIDE = 0x104
SKATER = 0x0056A960


def run(name: str, deliveries: int, env: dict, shots: list[int]) -> str:
    out = ROOT / "build/play/qs" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("frame_*.png"):
        old.unlink()
    orig = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    try:
        document = {"name": name, "deliveries": deliveries, "every": 2, "keys": goals.career_keys(), "masks": []}
        shots_env = {"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\",
                 "OT_VIDEO_SHOTS": ",".join(str(s) for s in shots)}
        _, text = sb.run_standalone(name, document, extra={"OT_LEVEL_SET": "thps1-career", **shots_env, **env})
    finally:
        sb.subprocess.run = orig
    (out / "run.txt").write_text(text)
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    return text


def main() -> int:
    first = run("thps1-career-a", 2400, {"OT_WATCH_WORDS": f"{SKATER:08x},00561c74"}, [])
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    for line in first.splitlines():
        if line.startswith("level set:"):
            print(line)
    if not live:
        print("no skater\n" + "\n".join(l for l in first.splitlines() if "CRASH" in l or "FATAL" in l))
        return 1
    start, skater = live[-1]
    tape = [i for i in goals.items(0) if i[0] == "tape"][0]
    _, x, y, z = tape
    at = start + 200
    pokes = [f"{start + 20}:{RECORDS + c * STRIDE + 0xc:08x}=0xf" for c in range(0x14)]   # level 0's mask: four goals got, for every character
    pokes += [f"{at}:{skater + 8 + 4 * i:08x}={(v << 12) & 0xFFFFFFFF:#x}" for i, v in enumerate((x, y - 40, z))]
    shots = [int(s) for s in sys.argv[1].split(",")] if len(sys.argv) > 1 else [start - 300, start + 100, at + 60]
    end = at + 300
    words = ",".join(f"{RECORDS + c * STRIDE + o:08x}" for c in (0,) for o in (4, 0xc, 0x34, 0x38))
    text = run("thps1-career-b", 2 * end, {"OT_POKE_AT_POLL": ",".join(pokes), "OT_RESOLVER_WATCH": "004142e0,00414570", "OT_WATCH_WORDS": words}, shots)
    awards = []
    for line in text.splitlines():
        m = re.search(r"watch: (\w+)\((.*?)\).*\[poll (\d+)\]", line)
        if m:
            awards.append(f"{m.group(1)}({m.group(2)}) poll {m.group(3)}")
            print("   " + awards[-1])
        elif "CRASH" in line or "FATAL" in line or line.startswith("level set:") or "watch poll" in line:
            print("   " + line[:200])
    masks = re.findall(r"watch poll \d+: 00568a78 \w+ -> (\w+)", text)
    final = int(masks[-1], 16) if masks else 0
    print(f"verdict: Warehouse's mask {final:#x}: tape (goal 4) {'yes' if final & 0x10 else 'NO'}, 100% (goal 5) {'yes' if final & 0x20 else 'NO'}; "
          f"frames in build/play/qs/thps1-career-b/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
