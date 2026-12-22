"""Split Screen on the THPS3/THPS4 sets (plans THPS3+4.md L3), headless in the 64-bit standalone: a one-minute Trick Attack on each row given, as the
launcher starts it (OT_LEVEL_SET=thps3|thps4, OT_QUICK_START=row, files from build/play/thps34/disc/imported as boot.py --set serves them). Prints the
level set and split: lines, the round line, the files the game opened by name and the asserts; run.txt and frames in build/play/thps34/split/<set>-ROW/.

    .tools/venv/bin/python scripts/play/thps34/split.py thps3|thps4 ROW [ROW ...] [--import DIR]   (DIR: a launcher import instead)
"""
from __future__ import annotations

import collections
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")
sys.path.insert(0, str(ROOT))
from tony.hooks import _wine_z_path


def main() -> int:
    imported = ROOT / "build/play/thps34/disc/imported"
    if "--import" in sys.argv:
        at = sys.argv.index("--import")
        imported = Path(sys.argv[at + 1]).resolve()
        del sys.argv[at : at + 2]
    if len(sys.argv) < 3 or sys.argv[1] not in ("thps3", "thps4"):
        print(__doc__)
        return 2
    use_set = sys.argv[1]
    for row in sys.argv[2:]:
        name = f"thps34-split-{use_set}-{row}"
        dst = ROOT / "build/play/thps34/split" / f"{use_set}-{row}"
        if dst.exists():
            shutil.rmtree(dst)
        dst.mkdir(parents=True)
        rounds = dst / "rounds.txt"
        cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, row, "free", "5200", "300,900,2000", f"OT_LEVEL_SET={use_set}",
               f"OT_IMPORT_DIR={_wine_z_path(imported)}", "OT_SPLIT_SCREEN=mode=5,layout=side,p2=4:0,hcap=0:0,time=1",
               "OT_P1_INPUT=keyboard", "OT_P2_INPUT=pad2", f"OT_SPLIT_RESULT={rounds}", "OT_FILES_LOG=1"]
        subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
        out = ROOT / "build/play/qs" / name
        for f in [out / "run.txt", *out.glob("*.png")]:
            if f.exists():
                shutil.copy2(f, dst / f.name)
        shutil.rmtree(out, ignore_errors=True)
        text = (dst / "run.txt").read_text(errors="replace") if (dst / "run.txt").exists() else ""
        print(f"== {use_set} row {row}")
        for line in text.splitlines():
            if re.match(r"level set|split: (round|two-player)|CRASH|FATAL", line):
                print(line[:200])
        asserts = collections.Counter(line.split("ASSERT", 1)[1].strip()[:90] for line in text.splitlines() if "ASSERT" in line)
        opened = sorted({m.group(1).lower() for m in re.finditer(r"files: open \S*?([^\\/\s]+\.(?:psx|trg)) -> ok", text, re.IGNORECASE)})
        print(f"opened {opened}")
        print(f"asserts {dict(asserts)}")
        print(rounds.read_text().strip() if rounds.exists() else "(no round)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
