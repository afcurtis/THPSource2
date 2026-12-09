"""GDB probe: the traffic car's per-frame update 0x00412960 (WorldKit::update_traffic_object) on retail memory.

Record schema: c / r / w / cw / x events (the same as the other TRG probes; scripts/make_trg_interpreter_fixture.py turns it into a fixture; replay mode --trafficupdate of
world_trig_nodes_trace_test). The call record carries the car (ecx) in "stream". Tracked at entry: the whole car (0x1e8 bytes), the assertion words, the voice time scale 0x52be44, the car
speed 0x55fae8, the animation clock 0x5685f4 and its time scale 0x56865c, the players (0x56a858, two pointers; the count 0x533f3c; the first 0x20 bytes of each player).
Callees: every one the update (and TRG_CheckTrafficProximity 0x4136e0, which the port runs inline) calls, except the pure arithmetic the port does inline (the vector subtraction 0x4cabf0, the
normalisation 0x465f60, the angle difference 0x412930). The Replay_StoreCarPosition call's seventh argument (a word) travels in the "edx" field of its c line.

Not every update is kept: those where a car crosses a node, plays a sound, follows a recording or changes the latch always, the rest one in M10_SAMPLE.

Env: M10_OUT (ndjson), M10_MAX (stop after this many kept calls), M10_STOP_FRAMES (frame hook hits), M10_SAMPLE.
"""

import json
import os

os.makedirs(os.path.expanduser("~/THPSource2/build/play/capture"), exist_ok=True)  # outputs stay in build/

import gdb
from opentony.breakpoint import TonyBreakpoint
from opentony.memory import mem

OUT = open(os.environ.get("M10_OUT", (os.path.expanduser("~/THPSource2") + "/build/play/capture/traffic_update.ndjson")), "w")  # noqa: SIM115 (written all through the GDB run)
MAX_CALLS = int(os.environ.get("M10_MAX", "400"))
STOP_FRAMES = int(os.environ.get("M10_STOP_FRAMES", "0"))
SAMPLE = int(os.environ.get("M10_SAMPLE", "12"))

ENTRY = 0x00412960
BODY = ((0x00412960, 0x00412EE5), (0x004136E0, 0x004138AF))
STORAGE = 0x1E8
PLAYER_BYTES = 0x20

CALLEES = {
    0x4AD8B0: "SFX_ModifyPos", 0x4CDE70: "Video_Playing", 0x461BF0: "M3d_BuildTransform", 0x4CDEF0: "Replay_LoadCarPosition",
    0x4CDE80: "Replay_StoreCarPosition", 0x412EF0: "Traffic_Check", 0x4C8550: "TRG_GetNodeLinks", 0x4011E0: "assert",
    0x4C8650: "TRG_DecodeNodePosition", 0x4F5F90: "Fixed_DotProductQ12", 0x4F5FC0: "Fixed_MulQ12", 0x4E8560: "orig_ratan2",
    0x4F5F50: "Fixed_CrossSignQ12", 0x4C9620: "Utils_CrapDist", 0x4C9340: "Rnd", 0x4AD620: "SFX_PlayX",
}
RETURNED = {0x4C8550: 0x10}
INTERESTING = {0x4AD8B0, 0x4CDEF0, 0x4C9340, 0x4AD620}

STATIC = {
    "line_tag": (0x00568638, 0x04),
    "file_tag": (0x0056881C, 0x40),
    "sound_scale": (0x0052BE44, 0x04),
    "car_speed": (0x0055FAE8, 0x04),
    "clock": (0x005685F4, 0x04),
    "time_scale": (0x0056865C, 0x04),
    "players": (0x0056A858, 0x08),
    "player_count": (0x00533F3C, 0x04),
}


def emit(rec):
    OUT.write(json.dumps(rec, sort_keys=True) + "\n")
    OUT.flush()


def read(addr, size):
    try:
        return mem.bytes(addr, size)
    except Exception:  # noqa: BLE001 (an unreadable guest address: GDB raises its own error types)
        return None


def u32(addr):
    try:
        return mem.u32(addr)
    except Exception:  # noqa: BLE001 (an unreadable guest address: GDB raises its own error types)
        return 0


class Tracker:
    def __init__(self):
        self.regions = {}
        self.pending = []

    def add(self, addr, size):
        if addr:
            self.pending.append((addr, size))

    def finalize(self):
        merged = []
        for addr, size in sorted(self.pending):
            if merged and addr <= merged[-1][0] + merged[-1][1]:
                merged[-1][1] = max(merged[-1][1], addr + size - merged[-1][0])
            else:
                merged.append([addr, size])
        self.pending = []
        for addr, size in merged:
            if addr in self.regions:
                continue
            data = read(addr, size)
            while data is None and size > 4:
                size //= 2
                data = read(addr, size)
            if data is not None:
                self.regions[addr] = data

    def resolve(self, storage):
        for addr, size in STATIC.values():
            self.add(addr, size)
        self.add(storage, STORAGE)
        for slot in (0x0056A858, 0x0056A85C):
            self.add(u32(slot), PLAYER_BYTES)

    def diff(self):
        changes = []
        for addr, old in list(self.regions.items()):
            new = read(addr, len(old))
            if new is None or new == old:
                continue
            for off in range(0, len(old) - len(old) % 4, 4):
                if old[off:off + 4] != new[off:off + 4]:
                    changes.append([addr + off, old[off:off + 4].hex(), new[off:off + 4].hex()])
            for off in range(len(old) - len(old) % 4, len(old)):
                if old[off:off + 1] != new[off:off + 1]:
                    changes.append([addr + off, old[off:off + 1].hex(), new[off:off + 1].hex()])
            self.regions[addr] = new
        return changes

    def dump(self):
        return {f"{a:08x}": d.hex() for a, d in sorted(self.regions.items())}


STACK = []
STATE = {"seq": 0, "logged": 0, "frames": 0, "seen": 0}
RET = {}
PENDING = {}
CALLEE_BPS = []


def arm(address, fn):
    if address not in RET:
        RET[address] = RetSite(address)
    PENDING.setdefault(address, []).append(fn)


class RetSite(TonyBreakpoint):
    def on_hit(self, ctx):
        stack = PENDING.get(self.address)
        if stack:
            stack.pop()(ctx)


class Entry(TonyBreakpoint):
    def __init__(self, address, handler, **kw):
        super().__init__(address, **kw)
        self.handler = handler

    def on_hit(self, ctx):
        self.handler(ctx, self.address)


def set_callees(enabled):
    for bp in CALLEE_BPS:
        bp.enabled = enabled


def in_body(ret_to):
    return any(lo <= ret_to < hi for lo, hi in BODY)


def interesting(rec):
    links = sum(1 for e in rec["events"] if e["e"] == "c" and e["a"] == 0x4C8550)
    if links > 1:
        return True
    if any(e["e"] == "c" and e["a"] in INTERESTING for e in rec["events"]):
        return True
    storage = rec["stream"]
    latch = f"{storage + 0x1E4:08x}"
    for e in rec["events"]:
        if e["e"] in ("w", "cw", "x"):
            for change in e["w"]:
                if f"{change[0]:08x}" == latch:
                    return True
    return False


def h_entry(ctx, _addr):
    STATE["seq"] += 1
    if STACK or STATE["logged"] >= MAX_CALLS:
        return
    storage = ctx.register("ecx") & 0xFFFFFFFF
    track = Tracker()
    track.resolve(storage)
    track.finalize()
    rec = {
        "t": "call", "n": STATE["seq"], "depth": 0, "stream": storage, "index": 0, "mode": 0,
        "caller": ctx.return_address(), "stream_bytes": "", "entry": track.dump(), "events": [],
    }
    STACK.append((rec, track))
    set_callees(True)

    def done(c):
        top_rec, top_track = STACK.pop()
        top_rec["events"].append({"e": "x", "w": top_track.diff(), "eax": c.register("eax") & 0xFFFFFFFF})
        set_callees(False)
        STATE["seen"] += 1
        if interesting(top_rec) or STATE["seen"] % SAMPLE == 0:
            STATE["logged"] += 1
            emit(top_rec)
        if STATE["logged"] >= MAX_CALLS:
            emit({"t": "stop", "calls": STATE["seq"]})
            gdb.execute("quit")

    arm(ctx.return_address(), done)


def h_callee(ctx, address):
    if not STACK:
        return
    ret_to = ctx.return_address()
    if not in_body(ret_to):
        return
    rec, track = STACK[-1]
    own = track.diff()
    if own:
        rec["events"].append({"e": "w", "w": own})
    edx = ctx.register("edx") & 0xFFFFFFFF
    if address == 0x4CDE80:
        edx = ctx.arg(6) & 0xFFFFFFFF
    call = {
        "e": "c", "a": address, "site": ret_to, "ecx": ctx.register("ecx") & 0xFFFFFFFF,
        "edx": edx, "args": [ctx.arg(i) & 0xFFFFFFFF for i in range(6)],
    }
    rec["events"].append(call)

    def back(c):
        eax = c.register("eax") & 0xFFFFFFFF
        ev = {"e": "r", "a": address, "eax": eax, "edx": c.register("edx") & 0xFFFFFFFF}
        if address in RETURNED and eax:
            data = read(eax, RETURNED[address])
            ev["data"] = data.hex() if data is not None else None
        theirs = track.diff()
        if theirs:
            rec["events"].append({"e": "cw", "w": theirs})
        rec["events"].append(ev)
        if address == 0x4C8650:
            vec = read(call["args"][0], 12)
            rec["events"].append({"e": "v", "data": vec.hex() if vec is not None else None})

    arm(ctx.return_address(), back)


def h_frame(ctx, _addr):
    STATE["frames"] += 1
    if STOP_FRAMES and STATE["frames"] >= STOP_FRAMES:
        emit({"t": "stop", "frames": STATE["frames"], "calls": STATE["seq"]})
        gdb.execute("quit")


Entry(ENTRY, h_entry)
for address in CALLEES:
    bp = Entry(address, h_callee)
    bp.enabled = False
    CALLEE_BPS.append(bp)
Entry(0x00480FF0, h_frame)
gdb.write("traffic update probe armed\n")
