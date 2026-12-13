"""PARTYMOD's original-2000 addresses mapped onto the Value release (the canonical build) and the port that holds them.

Usage: .tools/venv/bin/python scripts/play/thps1/map_addrs.py [ADDR[:LEN] ...]
Default: every address `patchTHPS1Career` (PARTYMOD src/thps1/thps1.c) patches or calls. For each: the original function
(re/xref/original_2000.yml), the Value function and the matching instruction address (the patched bytes found again near the
same offset), the bytes on both sides, the Value function's name (re/symbols/functions.yml) and the first src/runtime line naming it.
Data addresses (outside .text) map through the yml's data list (nearest entry at or below, same delta).
"""
from __future__ import annotations

import bisect
import subprocess
import sys
from pathlib import Path

import pefile
import yaml

ROOT = Path(__file__).resolve().parents[3]
ORIG = ROOT / "build/hooks/selftest/original_2000/THawk2.exe"
VALUE = ROOT / "build/hooks/selftest/canonical/THawk2.exe"

# (original address, bytes patched or the call's 5, what PARTYMOD does)
DEFAULT = [
    (0x0045452A, 2, "nop: use THPS1 gaps"),
    (0x00454531, 10, "gap table pointer (+6 = list)"),
    (0x0049C0FC, 2, "nop: THPS1 big drop height"),
    (0x004A7881, 2, "nop: THPS1 rail-node check 1"),
    (0x004A7901, 2, "nop: THPS1 rail-node check 2"),
    (0x00453A41, 5, "jmp +0xe1: no texture replacement"),
    (0x004A95B6, 2, "nop: ambient stream 1"),
    (0x004A962C, 1, "jmp: ambient stream 2"),
    (0x004A97CC, 2, "nop: ambient stream 3"),
    (0x00414C5A, 2, "nop: gap checks"),
    (0x00414C5F, 5, "jmp 0x00414d85: gap checks"),
    (0x00414D85, 2, "gap checks jump target"),
    (0x0045D968, 3, "+2 = 3: first comp check"),
    (0x0052FA30, 12, "data: THPS2 CAREER"),
    (0x0052FA20, 12, "data: THPS2 REPLAY"),
    (0x004126DF, 5, "push imm -> c_van: Streets"),
    (0x004CF4C2, 5, "nop call: Burnside transparency"),
    (0x0046AD11, 5, "call PlayAway -> stats by tapes"),
    (0x00416612, 5, "call career_init 1"),
    (0x00416667, 5, "call career_init 2"),
    (0x00417EB8, 5, "call career_init 3"),
    (0x00458794, 5, "call career_init 4"),
    (0x0046C312, 5, "call career_init 5"),
    (0x0049E7E1, 5, "call SFX_PlayPos: Streets door -1"),
    (0x0045E0C0, 6, "+2 = 0x9c: checklist rows (load screen)"),
    (0x00415FA7, 6, "+2 = 0x9c: checklist rows"),
    (0x0045E0A8, 17, "nop 17: no cash on checklist (load screen)"),
    (0x00415F8F, 17, "nop 17: no cash on checklist"),
    (0x00450544, 5, "nop call: no cash post-play"),
    (0x0041463C, 3, "+2 = 10: 100% at 10"),
    (0x004141B8, 5, "call CountLevelGoals x2 (1)"),
    (0x00459CBD, 5, "call CountLevelGoals x2 (2)"),
    (0x00459CAC, 5, "+1 = 33: bronze cut"),
    (0x00459C98, 5, "+1 = 67: silver cut"),
    (0x00459C84, 5, "+1 = 100: gold cut"),
    (0x00459CB4, 1, "jmp: skip cash 10%"),
    (0x0041673F, 3, "+2 = 36: game completion"),
    (0x00416753, 2, "nop: comp medal check 1"),
    (0x00416759, 2, "nop: comp medal check 2"),
    (0x0041675F, 2, "nop: comp medal check 3"),
    (0x0045B642, 1, "jmp: no level-select FMV 1"),
    (0x0045B73D, 1, "jmp: no level-select FMV 2"),
    (0x0045B78D, 1, "jmp: no level-select FMV 3"),
    (0x0045B3B1, 1, "jmp: no level-select FMV 4"),
    (0x0045B428, 5, "jmp 0x0045b59c: no level-select FMV 5"),
    (0x0045B59C, 2, "FMV 5 jump target"),
    (0x00459A94, 2, "nop: Roswell on level select 1"),
    (0x00459B74, 2, "nop: Roswell on level select 2"),
    (0x00459AD2, 3, "+2 = 9: Roswell on level select 3"),
    (0x0046E674, 5, "call create_powerup 1"),
    (0x0046E6B1, 5, "call create_powerup 2"),
    (0x0046E6EA, 5, "call create_powerup 3"),
    (0x004A6790, 5, "call create_powerup 4"),
    (0x004A5530, 1, "create_powerup"),
    (0x004A5B30, 1, "maybe_destroy_model"),
    (0x004138F0, 1, "career_init"),
    (0x00414130, 1, "CountLevelGoals"),
    (0x0046A330, 1, "PlayAway"),
    (0x004AB0B0, 1, "SFX_PlayPos"),
    (0x00538FF8, 4, "data: level table"),
    (0x00549730, 4, "data: VABLookup"),
    (0x0055E8F0, 4, "data: level id"),
    (0x005674B8, 4, "data: profile pointer"),
    (0x005656CC, 4, "data: skater manager"),
    (0x005372FC, 4, "data: original stats"),
    (0x0052BDDC, 4, "data: OOB messages"),
]


class Image:
    def __init__(self, path: Path):
        self.pe = pefile.PE(str(path), fast_load=True)
        self.base = self.pe.OPTIONAL_HEADER.ImageBase

    def read(self, va: int, n: int) -> bytes:
        try:
            return self.pe.get_data(va - self.base, n)
        except pefile.PEFormatError:
            return b""


def load_map():
    doc = yaml.safe_load((ROOT / "re/xref/original_2000.yml").read_text())
    funcs = sorted((f[0], f[1], f[3]) for f in doc["functions"])
    data = sorted((d[0], d[1]) for d in doc["data"])
    return funcs, data


def names():
    out = {}
    for row in yaml.safe_load((ROOT / "re/symbols/functions.yml").read_text())["functions"]:
        out[row["address"]] = row["name"]
    return out


def port_line(addr: int) -> str:
    pat = f"0x{addr:08x}"
    try:
        hits = subprocess.run(["grep", "-rn", "-i", pat, "src/runtime", "src/hooks/kits", "--include=*.cpp", "--include=*.hpp", "--include=*.h"],
                              cwd=ROOT, capture_output=True, text=True, check=False).stdout.splitlines()
    except OSError:
        return ""
    hits = [h for h in hits if "_test" not in h and "generated" not in h]
    return hits[0][:140] if hits else ""


def main() -> int:
    orig, value = Image(ORIG), Image(VALUE)
    funcs, data = load_map()
    starts = [f[0] for f in funcs]
    dstarts = [d[0] for d in data]
    fname = names()
    fkeys = sorted(fname)
    items = DEFAULT
    if len(sys.argv) > 1:
        items = []
        for a in sys.argv[1:]:
            addr, _, n = a.partition(":")
            items.append((int(addr, 16), int(n or "1"), ""))
    for addr, n, what in items:
        ob = orig.read(addr, max(n, 8))
        if addr < 0x00515000:
            i = bisect.bisect_right(starts, addr) - 1
            vstart, cstart, _identical = funcs[i]
            off = addr - vstart
            # the patched bytes again near the same offset in the Value function
            want = ob[: max(n, 6)]
            cand = None
            if ob[:1] == b"\xe8":  # a call: find the call to the mapped target near the same offset
                tgt = (addr + 5 + int.from_bytes(ob[1:5], "little", signed=True)) & 0xFFFFFFFF
                j = bisect.bisect_right(starts, tgt) - 1
                ctgt = funcs[j][1] + (tgt - funcs[j][0])
                for d in sorted(range(-0x100, 0x101), key=abs):
                    at = cstart + off + d
                    vb = value.read(at, 5)
                    if vb[:1] == b"\xe8" and (at + 5 + int.from_bytes(vb[1:5], "little", signed=True)) & 0xFFFFFFFF == ctgt:
                        cand = at
                        want = b""
                        break
            if cand is None and want and ob[:1] == value.read(cstart + off, 1) and ob[:1] in (b"\x68", b"\xc7", b"\xb8", b"\xbe", b"\xbf", b"\xba", b"\xb9", b"\xbb"):
                cand = cstart + off   # same offset, same opcode: only the immediate (a moved data address) differs
            for d in sorted(range(-0x80, 0x81), key=abs):
                if cand is not None:
                    break
                if want and value.read(cstart + off + d, len(want)) == want:
                    cand = cstart + off + d
                    break
            if cand is None and want:
                for k in (4, 3, 2):
                    for d in sorted(range(-0x80, 0x81), key=abs):
                        if value.read(cstart + off + d, k) == ob[:k]:
                            cand = cstart + off + d
                            break
                    if cand is not None:
                        break
            mark = "" if cand is not None and cand - cstart == off else " (moved)" if cand is not None else " (NOT FOUND, offset kept)"
            va = cand if cand is not None else cstart + off
            k = bisect.bisect_right(fkeys, va) - 1
            fn = f"{fname[fkeys[k]]}@0x{fkeys[k]:08x}"
            print(f"0x{addr:08x} -> 0x{va:08x}{mark}  fn 0x{vstart:08x}->0x{cstart:08x} {fn}+0x{va - fkeys[k]:x}  "
                  f"orig {ob[:n].hex()} value {value.read(va, n).hex()}  | {what}")
            pl = port_line(fkeys[k])
            if pl:
                print(f"    port: {pl}")
        else:
            i = bisect.bisect_right(dstarts, addr) - 1
            vd, cd = data[i]
            va = cd + (addr - vd)
            vb = value.read(va, n)
            print(f"0x{addr:08x} -> 0x{va:08x}  (data entry 0x{vd:08x}->0x{cd:08x})  orig {ob[:n].hex()} value {vb.hex()}  | {what}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
