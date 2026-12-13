"""PARTYMOD's nine THPS1 level rows (src/thps1/level.c) in the Value build's level-table layout (0x1ac bytes), and the Value build's own rows decoded.

    .tools/venv/bin/python scripts/play/thps1/rows.py dump            # the Value rows 0..12 and PARTYMOD's 0..8, field by field
    .tools/venv/bin/python scripts/play/thps1/rows.py pokes K ROW [POLL]   # OT_POKE_AT_POLL text writing THPS1 level K over row ROW at POLL (0)
    .tools/venv/bin/python scripts/play/thps1/rows.py restore ROW POLL     # the Value build's row ROW and rows 1..9's names back, at POLL

The layout (PARTYMOD's SLevel; the same 0x1ac stride as kLevelTable 0x0053c1f8): +0 name[64] +0x40 city* +0x44 vab* +0x48 competition +0x4c TRG*
+0x50..+0x64 gold/silver/bronze score and cash +0x68 image* +0x6c STR +0x70 map_loc[2] +0x78 goals image* +0x7c cash to unlock +0x80 medals to unlock
+0x84 crowd +0x88 extra poly buffer[2] +0x90 trick tip mask[2] +0x98 FMV +0x9c intro pos xyz +0xa8 intro angle xyz (16-bit) +0xb0 gap lower +0xb4 gap upper
+0xb8 goals[10] of 0x18 (type, score, unit*, cash, name*, hidden) +0x1a8 OOB messages*.

`pokes` needs guest memory for the strings: the probe puts them in the name fields of rows 1..9 (only menus show those names; the probe never opens one),
so the row written must be 0 or >= 10. The vab name is the THPS2 bank name the level shares (ware, comp, JAM), else `hangar` (the probe has no THPS1 banks).
"""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[3]
PARTYMOD = Path("/mnt/c/VSCode/THPS2/Reference/PartyMod/partymod-thps2-main SOURCECODE/src/thps1/level.c")
VALUE = ROOT / "build/hooks/selftest/canonical/THawk2.exe"
TABLE, STRIDE = 0x0053C1F8, 0x1AC
OOB = 0x0052EF20  # the Value build's out-of-bounds messages (every retail row points here)
ORDER = ["warehouse", "school", "mall", "vans", "downtown", "jam", "burnside", "sf", "roswell"]


def parse_partymod() -> dict[str, dict]:
    text = re.sub(r"//[^\n]*", "", PARTYMOD.read_text())
    levels = {}
    for m in re.finditer(r"const SLevel (\w+) = \{(.*?)\n\};", text, re.DOTALL):
        body = m.group(2)
        goals_at = body.index(".goals")
        head, goals = body[:goals_at], body[goals_at:]
        row: dict = {}
        for k, v in re.findall(r'\.(\w+) = ("[^"]*"|[^,\n{]+|\{[^}]*\})', head):
            v = v.strip()
            if v.startswith("{"):
                row[k] = [int(x.strip(), 0) for x in v.strip("{} \n").split(",") if x.strip()]
            elif v.startswith('"'):
                row[k] = v.strip('"')
            else:
                row[k] = int(v, 0)
        row["goals"] = []
        for g in re.findall(r"\{([^{}]*)\}", goals):
            gd = {}
            for k, v in re.findall(r'\.(\w+) = ("[^"]*"|[^,\n]+)', g):
                v = v.strip()
                gd[k] = v.strip('"') if v.startswith('"') else (None if v == "NULL" else int(v, 0))
            row["goals"].append(gd)
        levels[m.group(1)] = row
    return levels


class Pool:
    """Strings in the name fields of rows 1..9 (+0x00..+0x3f each), NUL-terminated."""

    def __init__(self):
        self.slots = [(TABLE + r * STRIDE, 64) for r in range(1, 10)]
        self.bytes: dict[int, int] = {}
        self.at, self.left, self.slot = self.slots[0][0], 64, 0
        self.seen: dict[str, int] = {}

    def put(self, s: str | None) -> int:
        if s is None:
            return 0
        if s in self.seen:
            return self.seen[s]
        raw = s.encode() + b"\0"
        while len(raw) > self.left:
            self.slot += 1
            if self.slot >= len(self.slots):
                raise SystemExit("string pool full")
            self.at, self.left = self.slots[self.slot]
        addr = self.at
        for i, b in enumerate(raw):
            self.bytes[addr + i] = b
        self.at += len(raw)
        self.left -= len(raw)
        self.seen[s] = addr
        return addr


def pack(row: dict, strings) -> bytes:
    """strings(s) -> guest address for a string field (None -> 0)."""
    out = bytearray(STRIDE)
    name = row["levelName"].encode()[:63]
    out[0 : len(name)] = name
    S = strings
    struct.pack_into("<IIII", out, 0x40, S(row.get("pCityName")), S(row.get("pVab")), row.get("isCompetition", 0), S(row.get("pTRGName")))
    struct.pack_into("<6I", out, 0x50, *(row.get(k, 0) for k in ("GoldScore", "SilverScore", "BronzeScore", "GoldCash", "SilverCash", "BronzeCash")))
    struct.pack_into("<I", out, 0x68, S(row.get("pImageName")))
    struct.pack_into("<I", out, 0x6C, row.get("STR", 0))
    ml = row.get("map_loc", [0, 0])
    struct.pack_into("<II", out, 0x70, ml[0] & 0xFFFFFFFF, ml[1] & 0xFFFFFFFF)
    struct.pack_into("<IIII", out, 0x78, S(row.get("pGoalsImage")), row.get("CashToUnlock", 0), row.get("MedalsToUnlock", 0), row.get("Crowd", 0))
    ep, tt = row.get("ExtraPolyBuffer", [0, 0]), row.get("TrickTipMask", [0, 0])
    struct.pack_into("<IIIII", out, 0x88, ep[0], ep[1], tt[0] & 0xFFFFFFFF, tt[1] & 0xFFFFFFFF, row.get("FMV", 0))
    struct.pack_into("<iiihhh", out, 0x9C, *(row.get(k, 0) for k in ("IntroStartPosX", "IntroStartPosY", "IntroStartPosZ", "IntroStartAngX", "IntroStartAngY", "IntroStartAngZ")))
    struct.pack_into("<II", out, 0xB0, row["ActiveGapLower"], row["ActiveGapUpper"])
    for i, g in enumerate(row["goals"][:10]):
        struct.pack_into("<iIIIII", out, 0xB8 + i * 0x18, g.get("type", -1), g.get("score", 0) & 0xFFFFFFFF, S(g.get("unit")), g.get("cash", 0), S(g.get("name")), g.get("maybe_hidden", 0))
    struct.pack_into("<I", out, 0x1A8, OOB)
    return bytes(out)


def value_rows():
    pe = pefile.PE(str(VALUE), fast_load=True)
    B = pe.OPTIONAL_HEADER.ImageBase
    rd = lambda a, n: pe.get_data(a - B, n)
    s = lambda p: rd(p, 40).split(b"\0")[0].decode("latin1") if 0x400000 <= p < 0x600000 else (None if p == 0 else hex(p))
    rows = []
    for r in range(13):
        b = rd(TABLE + r * STRIDE, STRIDE)
        w = lambda o, b=b: struct.unpack_from("<I", b, o)[0]
        goals = []
        for i in range(10):
            t, sc, unit, cash, nm, hid = struct.unpack_from("<iIIIII", b, 0xB8 + i * 0x18)
            if t != -1:
                goals.append((t, sc, s(unit), cash, s(nm), hid))
        rows.append({"name": b[:64].split(b"\0")[0].decode(), "city": s(w(0x40)), "vab": s(w(0x44)), "comp": w(0x48), "trg": s(w(0x4C)),
                         "scores": struct.unpack_from("<6I", b, 0x50), "image": s(w(0x68)), "str": w(0x6C), "map": struct.unpack_from("<II", b, 0x70),
                         "goals_image": s(w(0x78)), "unlock": (w(0x7C), w(0x80)), "crowd": w(0x84), "poly": struct.unpack_from("<II", b, 0x88),
                         "tips": struct.unpack_from("<II", b, 0x90), "fmv": w(0x98), "intro": struct.unpack_from("<iiihhh", b, 0x9C), "gaps": (hex(w(0xB0)), hex(w(0xB4))),
                         "goals": goals, "oob": hex(w(0x1A8))})
    return rows


def main() -> int:
    cmd = sys.argv[1] if len(sys.argv) > 1 else "dump"
    pm = parse_partymod()
    if cmd == "dump":
        for r, row in enumerate(value_rows()):
            print(f"value {r}: {row}")
        for k, key in enumerate(ORDER):
            row = dict(pm[key])
            print(f"thps1 {k}: {row}")
        return 0
    if cmd == "pokes":
        k, target = int(sys.argv[2]), int(sys.argv[3])
        poll = int(sys.argv[4]) if len(sys.argv) > 4 else 0
        if 1 <= target <= 9:
            raise SystemExit("the string pool lives in rows 1..9: write row 0 or >= 10")
        row = pm[ORDER[k]]
        pool = Pool()
        shared = {"ware": "ware", "comp": "comp", "JAM": "JAM"}
        vab = shared.get(row["pVab"], "hangar")

        def strings(s):
            if s is row.get("pVab"):
                s = vab
            return pool.put(s)

        data = pack(row, strings)
        words: dict[int, int] = {}
        base = TABLE + target * STRIDE
        for i in range(0, STRIDE, 4):
            words[base + i] = struct.unpack_from("<I", data, i)[0]
        # the pool's bytes, merged into words over the rows' name fields (the rest of each word kept as zero)
        for addr in sorted(pool.bytes):
            w = addr & ~3
            words[w] = (words.get(w, 0) & ~(0xFF << (8 * (addr & 3)))) | (pool.bytes[addr] << (8 * (addr & 3)))
        # whole pool words: the rest of each touched name field's word is zero, which is a NUL
        print(",".join(f"{poll}:{a:08x}={v:#x}" for a, v in sorted(words.items())))
        return 0
    if cmd == "restore":  # rows.py restore ROW POLL: the Value build's own bytes back over ROW and the pool (rows 1..9's names), at that poll
        target, poll = int(sys.argv[2]), int(sys.argv[3])
        pe = pefile.PE(str(VALUE), fast_load=True)
        B = pe.OPTIONAL_HEADER.ImageBase
        spans = [(TABLE + target * STRIDE, STRIDE)] + [(TABLE + r * STRIDE, 64) for r in range(1, 10)]
        words = {}
        for start, n in spans:
            raw = pe.get_data(start - B, n)
            for i in range(0, n, 4):
                words[start + i] = struct.unpack_from("<I", raw, i)[0]
        print(",".join(f"{poll}:{a:08x}={v:#x}" for a, v in sorted(words.items())))
        return 0
    raise SystemExit(__doc__)


if __name__ == "__main__":
    raise SystemExit(main())
