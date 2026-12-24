"""One THPS1 level twice, with the PC game's files and with the Dreamcast's converted ones, from the same places: pictures side by side, memory and load time.

    OPENTONY_PSX6="<folder of the disc's files>|build/dc/psx6" build/native/opentony_launcher_core_test build/assets/all-pkr/files/data/TRICKS.BIN   # converts them, once a change
    .tools/venv/bin/python scripts/play/dc/places.py ride pc|dc [K] [VAR=value ...]     # two minutes of thps1/boot.py's seeded riding; says where the skater is in memory
    .tools/venv/bin/python scripts/play/dc/places.py look pc|dc [K] [VAR=value ...]     # the skater put on up to ten places of the level's TRG (after `ride` of the same files)
                                                                                        # (or --at X,Y,Z ..., and --settle N[,N] polls after each)
    .tools/venv/bin/python scripts/play/dc/places.py sheet [K]                          # build/play/dc/K/sheet_*.png: PC left, Dreamcast right

K: 0..8, thps1/boot.py's order (default 0, Warehouse). The Dreamcast files are served as a mod made from build/dc/psx6/files, their pictures as the texture pack. The options are the
launcher's that matter here: OT_PARK_UNLIMITED (the 64 MB heap), OT_RETAIL_FIXES, multisampling, anisotropy. A minute or two a run.
"""
from __future__ import annotations

import json
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/thps1"))
from boot import NAMES, keys_for  # thps1/boot.py
from goals import SKATER, TRG, items  # thps1/goals.py
from sheet import read_png  # thps1/sheet.py

from tony.assets import TrgArchive
from tony.hal import video
from tony.hooks import _wine_z_path

PY = str(ROOT / ".tools/venv/bin/python")
CONVERTED = ROOT / "build/dc/psx6"
HEAP_USED = 0x0056A970     # the bytes in use of the game's heap (runtime/heap.cpp)
FIRST, EVERY, SETTLE = 200, 60, 24


def places(k: int) -> list[tuple[int, int, int]]:
    """The restart points and what the goals are on, ten spread over the list."""
    path = ROOT / f"build/assets/all-pkr/files/data/{TRG[k]}_T.TRG"
    data = path.read_bytes()
    found = [(x, y - 40, z) for _, x, y, z in items(k)]
    for node in TrgArchive.read(path).nodes:
        if node.node_type == 8:   # a restart: the place follows its links, aligned
            at = (node.offset + 2 * struct.unpack_from("<H", data, node.offset + 2)[0] + 4 + 3) & ~3
            x, y, z = struct.unpack_from("<iii", data, at)
            if max(abs(x), abs(y), abs(z)) < 40000:
                found.append((x, y - 40, z))
    step = max(1.0, len(found) / 10)
    return [found[int(i * step)] for i in range(min(10, len(found)))]


def environment(files: str, k: int) -> list[str]:
    env = ["OT_LEVEL_SET=thps1", "OT_PARK_UNLIMITED=1", "OT_RETAIL_FIXES=1", "OT_ANISOTROPY=16", "OT_MSAA=4", "OT_ALPHA_TO_COVERAGE=1", "OT_DIAG=1"]
    if files == "dc":
        mod = ROOT / "build/play/dc/mod"
        shutil.rmtree(mod, ignore_errors=True)
        (mod / "Data").mkdir(parents=True)
        (mod / "mod.ini").write_text("[Mod]\nName = dc\n")
        for path in (CONVERTED / "files").glob(f"{TRG[k].lower()}*.psx"):
            shutil.copy2(path, mod / "Data" / path.name)
        env += [f"OPENTONY_MODS={_wine_z_path(mod)}", "OPENTONY_MOD_TRACE=all", f"OT_TEXTURE_PACK={_wine_z_path(CONVERTED / 'textures')}", "OT_TEXTURE_PACK_LOG=1"]
    return env


def run(what: str, files: str, k: int, deliveries: int, shots: list[int], keys: list[str], extra: list[str]) -> Path:
    name = f"dc-{what}-{files}-{k}"
    began = time.time()
    subprocess.run([PY, str(ROOT / "scripts/play/qs/shots.py"), name, str(k), "free", str(deliveries), ",".join(map(str, shots)), *keys, *environment(files, k), *extra],
                   cwd=ROOT, timeout=1500, check=False)
    source, target = ROOT / "build/play/qs" / name, ROOT / f"build/play/dc/{k}/{what}-{files}"
    shutil.rmtree(target, ignore_errors=True)
    target.mkdir(parents=True)
    for path in [source / "run.txt", *sorted(source.glob("*.png"))]:
        shutil.copy2(path, target / path.name)
    shutil.rmtree(source, ignore_errors=True)
    text = (target / "run.txt").read_text(errors="replace")
    used = [int(v, 16) for v in re.findall(rf"watch poll \d+: {HEAP_USED:08x} \w+ -> (\w+)", text)]
    print(f"{NAMES[k]} {what} {files}: {time.time() - began:.0f} s; heap in use at most {max(used, default=0) / 1e6:.2f} MB, last {used[-1] / 1e6 if used else 0:.2f} MB; "
          f"asserts {sorted({line.split('ASSERT', 1)[1].strip()[:90] for line in text.splitlines() if 'ASSERT' in line})}")
    return target


def main() -> int:
    args = [a for a in sys.argv[1:] if "=" not in a]
    at, settle = [], [SETTLE]
    while "--at" in args:
        i = args.index("--at")
        at.append(tuple(int(v) for v in args[i + 1].split(",")))
        del args[i:i + 2]
    if "--settle" in args:
        i = args.index("--settle")
        settle = [int(v) for v in args[i + 1].split(",")]
        del args[i:i + 2]
    extra = [a for a in sys.argv[1:] if "=" in a]
    if not args or args[0] not in ("ride", "look", "sheet") or (args[0] != "sheet" and (len(args) < 2 or args[1] not in ("pc", "dc"))):
        print(__doc__)
        return 2
    numbers = [int(a) for a in args if a.isdigit()]
    k = numbers[0] if numbers else 0
    folder = ROOT / f"build/play/dc/{k}"
    watch = f"OT_WATCH_WORDS={SKATER:08x},{HEAP_USED:08x}"
    if args[0] == "ride":
        target = run("ride", args[1], k, 7600, [150, 400, 900, 1800, 2700, 3700], keys_for(100 + k, 3800), [watch, *extra])
        seen = [int(v, 16) for v in re.findall(rf"watch poll \d+: {SKATER:08x} \w+ -> (\w+)", (target / "run.txt").read_text(errors="replace")) if int(v, 16) != 0]
        (target / "skater.json").write_text(json.dumps(seen[-1:]))
        print("skater", [f"{s:08x}" for s in seen])
    elif args[0] == "look":
        skater = json.loads((folder / f"ride-{args[1]}/skater.json").read_text())[0]
        pokes, shots = [], []
        for i, place in enumerate(at or places(k)):
            pokes += [f"{FIRST + EVERY * i}:{skater + 8 + 4 * axis:08x}={(v << 12) & 0xFFFFFFFF:#x}" for axis, v in enumerate(place)]
            shots += [FIRST + EVERY * i + s for s in settle]
        run("look", args[1], k, 2 * (shots[-1] + 40), shots, [], [f"OT_POKE_AT_POLL={','.join(pokes)}", watch, *extra])
    else:
        for what in ("look", "ride"):
            pairs = [(p, folder / f"{what}-dc" / p.name) for p in sorted((folder / f"{what}-pc").glob("*.png")) if (folder / f"{what}-dc" / p.name).exists()]
            for part in range(0, len(pairs), 4):
                rows = b""
                width = height = 0
                for left, right in pairs[part:part + 4]:
                    (wide, high, a), (_, _, b) = read_png(str(left)), read_png(str(right))
                    width, height, stride = 2 * wide, height + high, 3 * wide
                    rows += b"".join(bytes(picture[y * stride:(y + 1) * stride]) for y in range(high) for picture in (a, b))
                out = folder / f"sheet_{what}_{part // 4}.png"
                rgba = bytearray(b"\xff" * (len(rows) // 3 * 4))
                for channel in range(3):
                    rgba[channel::4] = rows[channel::3]
                video.write_png(out, width, height, bytes(rgba))
                print(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
