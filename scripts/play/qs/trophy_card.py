"""The trophy card's pictures, headless: .tools/venv/bin/python scripts/play/qs/trophy_card.py NAME IDS [WIDTHxHEIGHT] [poll:key:hold ...] [VAR=value ...]

IDS: trophies as in src/launcher/trophy_table.hpp, joined by commas, queued at poll 60 of a Hangar single session (OT_TROPHY_PREVIEW: not logged; POLL=n for another poll).
The window is shown on an Xvfb of its own at that size (1920x1080). build/play/qs/NAME/card_<n>.png (_b, _c later) is the window with the n-th card in its place, card_<n>_slide.png on its way
in, run.txt the output; prints its trophy lines. DELIVERIES=n: how long (the default is about five seconds a card at 60 fps, and OT_PACING=realtime keeps it to that).
"""
from __future__ import annotations

import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw


def main() -> int:
    name, ids = sys.argv[1], sys.argv[2]
    size, keys, extra = "1920x1080", [], {}
    for arg in sys.argv[3:]:
        if "=" in arg:
            k, v = arg.split("=", 1)
            extra[k] = v
        elif ":" in arg:
            poll, key, hold = arg.split(":")
            keys.append({"poll": int(poll), "key": int(key, 0) if key[0].isdigit() else key, "hold": int(hold)})
        else:
            size = arg
    cards = min(len(ids.split(",")), 3)
    deliveries = int(extra.pop("DELIVERIES", 700 + 640 * cards))
    out = ROOT / "build/play/qs" / name
    shutil.rmtree(out, ignore_errors=True)
    (out / "saves").mkdir(parents=True)
    sb.set_arch("64")
    env = {"OT_QUICK_START": "0,0", "OT_QUICK_MODE": "single", "OPENTONY_SAVES_DIR": sw._wine_z_path(out / "saves"), "OT_STATS_FILE": sw._wine_z_path(out / "saves/stats.tsv"),
           "OT_TROPHIES": sw._wine_z_path(out / "saves/trophies.tsv"), "OT_TROPHY_POPUPS": "1", "OT_TROPHY_SOUND": "1", "OT_TROPHY_SHOTS": sw._wine_z_path(out),
           "OT_TROPHY_PREVIEW": f"{extra.pop('POLL', '60')}:{ids}", "OT_TROPHY_FONTS": sw._wine_z_path(Path("/mnt/c/Windows/Fonts")),
           "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\", "OT_VIDEO_SHOW": "1", "OT_WINDOW_MODE": "borderless", "OT_WINDOW_SIZE": size,
           "OT_ASPECT": "window", "OT_INTERNAL_RESOLUTION": "window", "OT_HUD_ANCHOR": "1", "OT_AUDIO": "dummy", "OT_VSYNC": "0", **extra}
    run = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: run(["xvfb-run", "-a", "-s", f"-screen 0 {size}x24", *cmd], **kw)
    finished, text = sb.run_standalone(f"card-{name}", {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}, extra=env)
    (out / "run.txt").write_text(text)
    for line in text.splitlines():
        if re.search(r"^trophies:|^video: (trophy|no font|picture|no overlay)|FATAL|CRASH", line):
            print(line[:200])
    print(f"finished={finished} pictures: {' '.join(sorted(p.name for p in out.glob('*.png')))}")
    return 0 if finished else 1


if __name__ == "__main__":
    raise SystemExit(main())
