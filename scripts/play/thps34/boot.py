"""A THPS3 or THPS4 PS1 level booted in the 64-bit standalone over row 0 (plans THPS3+4.md L1), as thps1/boot.py does THPS1's.

    .tools/venv/bin/python scripts/play/thps34/boot.py DIR BASE [--seed N] [--deliveries N] [--poke P:ADDR=V,...] [VAR=value ...]
    .tools/venv/bin/python scripts/play/thps34/boot.py --set thps3|thps4 K [--seed N] [--deliveries N] [--import DIR] [VAR=value ...]

--set (L2 on): no mod and no pokes; OT_LEVEL_SET=thps3|thps4 and a quick start into row K, the game's own set (its rows, files served from
OT_IMPORT_DIR = build/play/thps34/disc/imported, whose THPS3 and THPS4 link to files3 and files4; --import DIR another, such as a launcher import with
the levels' sound: L6). Outputs go to build/play/thps34/set/<set>-K/.

DIR: extract.py's output; BASE: the level's base name (aafoun, a1col). The level's files go into a mod (build/play/thps34/disc/mod/<BASE>/Data/, under
their own names: THPS4's TRG asks for `<base>_g.psx` itself), row 0's name field becomes "<BASE>_T" and its TRG pointer points at it (OT_POKE_AT_POLL at poll 0); the rest of
row 0 (Hangar: its sound bank, lights, goals) stays. Seeded random riding (thps1/boot.py's keys), frames, OPENTONY_MOD_TRACE=all.
Writes build/play/thps34/boot/<BASE>/{run.txt,frame_*.png} and a summary line: the stop, the files the mod served, the asserts.
"""
from __future__ import annotations

import collections
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/thps1"))
from boot import keys_for  # thps1/boot.py

from tony.hooks import _wine_z_path

PY = str(ROOT / ".tools/venv/bin/python")
ROW0 = 0x0053C1F8


def string_pokes(address: int, text: str) -> list[str]:
    data = text.encode() + b"\0"
    data += b"\0" * (-len(data) % 4)
    return [f"0:{address + i:08x}=0x{int.from_bytes(data[i:i + 4], 'little'):x}" for i in range(0, len(data), 4)]


def main() -> int:
    args = sys.argv[1:]
    seed, deliveries, more_pokes, extra, pos, use_set, import_dir = 1, 7600, [], [], [], "", None
    while args:
        a = args.pop(0)
        if a == "--set":
            use_set = args.pop(0).lower()
        elif a == "--seed":
            seed = int(args.pop(0))
        elif a == "--deliveries":
            deliveries = int(args.pop(0))
        elif a == "--import":
            import_dir = Path(args.pop(0)).resolve()
        elif a == "--poke":
            more_pokes.append(args.pop(0))
        elif "=" in a:
            extra.append(a)
        else:
            pos.append(a)
    if len(pos) != (1 if use_set else 2):
        print(__doc__)
        return 2
    polls = deliveries // 2
    shots = ",".join(str(f) for f in (150, 400, 900, 1800, 2700, polls - 100))
    if use_set:
        imported = import_dir or ROOT / "build/play/thps34/disc/imported"
        imported.mkdir(parents=True, exist_ok=True)
        for game, files in (("THPS3", "files3"), ("THPS4", "files4")):
            if import_dir is None and not (imported / game).exists():
                (imported / game).symlink_to(Path("..") / files)
        base = f"{use_set}-{int(pos[0])}"
        name = f"thps34-set-{base}"
        cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, str(int(pos[0])), "free", str(deliveries), shots, *keys_for(seed * 100 + 7, polls),
               f"OT_LEVEL_SET={use_set}", f"OT_IMPORT_DIR={_wine_z_path(imported)}", *extra]
    else:
        src, base = Path(pos[0]), pos[1].lower()
        mod = ROOT / "build/play/thps34/disc/mod" / base
        if mod.exists():
            shutil.rmtree(mod)
        (mod / "Data").mkdir(parents=True)
        (mod / "mod.ini").write_text(f"[Mod]\nName = {base}\n")
        for f in src.iterdir():
            name = f.name.lower()
            if name.startswith(base + "_") or name == base + ".psx":
                shutil.copy2(f, mod / "Data" / name)
        pokes = [*string_pokes(ROW0, base + "_T"), f"0:{ROW0 + 0x4c:08x}=0x{ROW0:x}", *more_pokes]
        name = f"thps34-boot-{base}"
        cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, "0", "free", str(deliveries), shots, *keys_for(seed * 100 + 7, polls),
               f"OT_POKE_AT_POLL={','.join(pokes)}", f"OPENTONY_MODS={_wine_z_path(mod)}", "OPENTONY_MOD_TRACE=all", *extra]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
    out = ROOT / "build/play/qs" / name
    dst = ROOT / "build/play/thps34" / ("set" if use_set else "boot") / base
    if dst.exists():
        shutil.rmtree(dst)
    dst.mkdir(parents=True)
    for f in [out / "run.txt", *out.glob("*.png")]:
        if f.exists():
            shutil.copy2(f, dst / f.name)
    shutil.rmtree(out, ignore_errors=True)
    text = (dst / "run.txt").read_text(errors="replace") if (dst / "run.txt").exists() else res.stdout + res.stderr
    served = sorted({l.split("replaced ", 1)[1].split(" ")[0] for l in text.splitlines() if "mods: replaced" in l})
    served += [l.split("level set: ", 1)[1][:120] for l in text.splitlines() if "level set: " in l]
    asserts = collections.Counter(l.split("ASSERT", 1)[1].strip()[:90] for l in text.splitlines() if "ASSERT" in l)
    stop = next((l for l in res.stdout.splitlines() if l.startswith("finished=")), res.stdout[-300:])
    print(f"{base}: {stop[:200]}\n  served {served}\n  asserts {dict(asserts)}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
