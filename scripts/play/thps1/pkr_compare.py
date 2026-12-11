"""THPS1 level files in two ALL.PKR archives: same names, same bytes?

Usage: .tools/venv/bin/python scripts/play/thps1/pkr_compare.py [A.PKR] [B.PKR]
Default: the Value release's ALL.PKR (game files the test install holds, else the extracted
build/assets/all-pkr is not an archive, so give it) against game/variants/original-2000/ALL.PKR.
Prints one line per THPS1 file (the nine sets' PSX/TRG and their variants) and a total.
"""
from __future__ import annotations

import hashlib
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tony.assets import PkrArchive  # noqa: E402

STEMS = ("SKWARE", "SKATWARE", "SKSCHL", "SKMALL", "SKVANS", "SKDOWN", "SKJAM", "SKBURN", "SKSF", "SKROS")


def thps1_entries(path: Path) -> dict[str, str]:
    archive = PkrArchive.read(path)
    out = {}
    with path.open("rb") as stream:
        for entry in archive.entries:
            name = entry.name.upper()
            if not any(name.startswith(s) for s in STEMS) or not re.search(r"\.(PSX|TRG)$", name):
                continue
            stream.seek(entry.data_offset)
            out[entry.archive_path.upper()] = hashlib.sha256(stream.read(entry.size)).hexdigest()
    return out


def main() -> int:
    test = Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test"))
    a = Path(sys.argv[1]) if len(sys.argv) > 1 else next(p for p in (test / "Data/Game/ALL.PKR", test / "Data/ALL.PKR") if p.is_file())
    b = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("game/variants/original-2000/ALL.PKR")
    ea, eb = thps1_entries(a), thps1_entries(b)
    same = 0
    for name in sorted(ea.keys() | eb.keys()):
        ha, hb = ea.get(name), eb.get(name)
        state = "same" if ha == hb else ("only " + ("A" if hb is None else "B") if ha is None or hb is None else "DIFFERENT")
        same += state == "same"
        print(f"{state:10} {name}")
    print(f"A={a} ({len(ea)} files)  B={b} ({len(eb)} files)  same={same}")
    return 0 if ea == eb else 1


if __name__ == "__main__":
    raise SystemExit(main())
