"""GDB probe: TRG_InterpretCommandStream 0x004c5dc0 (Milestone 10b) on retail memory, over a level load and its first frames.

Rewritten 2026-12-09 from traffic_update_trace.py (the 10b original was never tracked and is lost). Record schema: c / r / w / cw / x events, the same as the
other capture/*_trace.py; scripts/make_trg_interpreter_fixture.py documents the fixture lines and turns this output into re/evidence/fixtures/trg-interpreter-*.txt.

A call record: "n" the sequence number of every interpreter entry (kept or not), "depth" the interpreter calls still open at entry (a nested call runs inside
TRG_ExecuteCommandList / TRG_SendSignalToNodes of its parent), "stream" / "index" / "mode" the three arguments, "caller" the return address, "stream_bytes" a
0x600-byte window of the stream (shorter at the end of readable memory). Tracked at entry: the globals the interpreter reads or writes (STATIC), the skater's
fields [0x56a960]+0x2c60.. (SKATER blocks) and the camera's [0x55fa38]+0x3a0 (0x180 bytes). Callees: every direct call target of the body
(0x4c5dc0..0x4c75f9), logged when the return address is inside the body; the bytes behind pointer arguments (POINTEES) and behind returned pointers
(RETURNED); the 0x20-byte link record TRG_FindCommandPointLink returns is tracked from its return on. A callee entry with no return (PSX_DrainSpooler loops back to its own entry) keeps its c line only.

Kept calls: every depth-0 call up to M10_QUOTA calls per caller address, with all its nested calls; a nested call of a dropped call is dropped. The run
stops after M10_MAX kept calls or M10_STOP_FRAMES Ob_AI entries (the frame hook of the other probes).

Env (capture/trg.sh sets them): M10_OUT (ndjson), P44_LEVEL (run_gdb_level.py), M10_MAX, M10_QUOTA, M10_STOP_FRAMES.
"""

import json
import os

os.makedirs(os.path.expanduser("~/THPSource2/build/play/capture"), exist_ok=True)  # outputs stay in build/

import gdb
from opentony.breakpoint import TonyBreakpoint
from opentony.memory import mem

OUT = open(os.environ.get("M10_OUT", (os.path.expanduser("~/THPSource2") + "/build/play/capture/trg.ndjson")), "w")  # noqa: SIM115 (written all through the GDB run)
MAX_CALLS = int(os.environ.get("M10_MAX", "4000"))
QUOTA = int(os.environ.get("M10_QUOTA", "40"))
STOP_FRAMES = int(os.environ.get("M10_STOP_FRAMES", "0"))

ENTRY = 0x004C5DC0
BODY = (0x004C5DC0, 0x004C75F9)
FRAME_HOOK = 0x00480FF0
STREAM_WINDOW = 0x600

CALLEES = {
    0x401000: "ScriptObject_ClearFlag", 0x401030: "ScriptObject_SetFlag", 0x401060: "TRG_CreateScriptObject", 0x4011E0: "M3dUtils_InBetween",
    0x40BD00: "Camera_SetOverrideA", 0x40BD10: "Camera_SetOverrideB", 0x40BD20: "Camera_SetWindowWidth", 0x40BD30: "Camera_SetWindowHeight",
    0x40BE60: "Camera_ShakeHook", 0x40F140: "Camera_Hook_F140", 0x40F150: "Camera_Hook_F150", 0x40F160: "Camera_Hook_F160",
    0x40F170: "Camera_Hook_F170", 0x40F180: "Camera_Hook_F180", 0x40F190: "Camera_Hook_F190", 0x40F1A0: "Camera_SetBlendTarget",
    0x410C40: "Camera_ResetAndSettle", 0x414C50: "Gap_CompleteDefinition", 0x416050: "TrickConfig_FindByCharacter", 0x42FC70: "Db_UpdateSky",
    0x464710: "M3D_SetFogRange", 0x466C10: "LevelEvent_InitializeAndDispatch", 0x46C670: "Skater_ResetOrientationRows", 0x473650: "Mess_DeleteAll",
    0x47FD30: "TRG_AllocObjectStorage", 0x480730: "Animation_Start", 0x48E9C0: "CPanelData__OutOfBounds", 0x48F5F0: "Trick_TakeOff",
    0x48F690: "Gap_ApplyDefinitionState", 0x48F8F0: "Trick_Land", 0x48FB20: "CBruce__Trick_Bail", 0x4904C0: "CBruce__ResetTrickBuffers",
    0x496300: "Skater_ClearTrickFlags", 0x4AD5E0: "Audio_Nothing", 0x4AD620: "SFX_PlayX", 0x4AD9F0: "SFX_StopVoice",
    0x4ADA20: "SFX_SetReverb", 0x4ADC30: "SFX_Nothing1", 0x4ADC50: "SFX_Nothing2", 0x4ADC60: "SFX_Nothing3",
    0x4B3230: "PSX_FindLoadedRegionByName", 0x4B3270: "PSX_ClearNamedRegion", 0x4B37A0: "PSX_QueueResource", 0x4B3DF0: "PSX_DrainSpooler",
    0x4B8500: "Tag_SwapRoles", 0x4C4C50: "Trig_FindRestartByName", 0x4C4D10: "FudgeAngles", 0x4C5AC0: "TRG_FindCommandPointLink",
    0x4C5B00: "TRG_ExecuteCommandList", 0x4C5B60: "TRG_SendSignalToNodes", 0x4C5C70: "TRG_ApplyActivationOrSuspendList", 0x4C5D70: "TRG_SkipAlignedCString",
    0x4C5D90: "Trig_AllocateDualBuffer", 0x4C5DA0: "Trig_RemoveDualBuffer", 0x4C77F0: "TRG_SendVisible", 0x4C7A00: "TRG_SendKillFromNode",
    0x4C7C50: "TRG_SkipCommandPayload", 0x4C8550: "TRG_GetNodeLinks", 0x4C8650: "TRG_DecodeNodePosition", 0x4C9340: "Rnd",
    0x4CA270: "RuntimeObject_ApplyBoundsToLists", 0x4CA2D0: "RuntimeObject_UpdateVisibilityBounds", 0x4CDE70: "Video_Playing", 0x4DE010: "NetGame_IsRemotePlayer",
}
# bytes behind pointer arguments at the call: callee -> [(argument index, size)]
POINTEES = {0x4CA270: [(0, 12), (1, 12)], 0x4CA2D0: [(0, 12), (1, 12)], 0x401060: [(1, 6)]}
# bytes behind a returned pointer: callee -> size
RETURNED = {0x4C5AC0: 0x20, 0x4C8550: 0x400, 0x4C8650: 0x0C, 0x416050: 0x100}
LINK_LOOKUP = 0x4C5AC0  # TRG_FindCommandPointLink

STATIC = {
    "modes": (0x00533F38, 0x08), "distance": (0x00535AF8, 0x04), "node_index": (0x005477EC, 0x04), "camera": (0x0055FA38, 0x04),
    "d55ff94": (0x0055FF94, 0x04), "records_55ff98": (0x0055FF98, 0x100), "d560080": (0x00560080, 0x04), "command_list": (0x0056114C, 0x04),
    "d5614c4": (0x005614C4, 0x04), "d563a60": (0x00563A60, 0x04), "fog": (0x00564368, 0x04), "d5685ec": (0x005685EC, 0x04),
    "line_tag": (0x00568638, 0x04), "d56867c": (0x0056867C, 0x04), "file_tag": (0x0056881C, 0x40), "d56a838": (0x0056A838, 0x04),
    "player_one": (0x0056A858, 0x04), "level": (0x0056A898, 0x04), "d56a954": (0x0056A954, 0x04), "skater": (0x0056A960, 0x04),
    "d56db60": (0x0056DB60, 0x04), "goal_region": (0x0056DCB4, 0x04), "gap_table": (0x0056DD58, 0x04), "trig_state": (0x0056E160, 0xC0),
}
SKATER_BLOCKS = [(0x2C60, 0x80), (0x2DD0, 0x30), (0x2F60, 0x68), (0x3010, 0x18), (0x30B0, 0x14), (0x3190, 0x10)]
CAMERA_BLOCK = (0x3A0, 0x180)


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


def read_shrinking(addr, size):
    data = read(addr, size)
    while data is None and size > 4:
        size //= 2
        data = read(addr, size)
    return data


class Tracker:
    def __init__(self):
        self.regions = {}
        self.pending = []

    def add(self, addr, size):
        if addr:
            self.pending.append((addr, size))

    def finalize(self):
        # no merging: 0x560080 stays a region of its own inside 0x55ff98's 0x100 bytes, as in the fixtures
        for addr, size in sorted(self.pending):
            if addr in self.regions:
                continue
            data = read_shrinking(addr, size)
            if data is not None:
                self.regions[addr] = data
        self.pending = []

    def resolve(self):
        for addr, size in STATIC.values():
            self.add(addr, size)
        skater = u32(0x0056A960)
        if skater:
            for off, size in SKATER_BLOCKS:
                self.add(skater + off, size)
        camera = u32(0x0055FA38)
        if camera:
            self.add(camera + CAMERA_BLOCK[0], CAMERA_BLOCK[1])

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


STACK = []            # one entry per open interpreter call: (record, tracker), or None for a call that is not kept
STATE = {"seq": 0, "logged": 0, "frames": 0}
QUOTAS = {}           # depth-0 caller -> kept calls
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


def stop(**fields):
    emit({"t": "stop", "calls": STATE["seq"], "frames": STATE["frames"], **fields})
    gdb.execute("quit")


def keep(caller):
    if STATE["logged"] >= MAX_CALLS:
        return False
    if not STACK:
        if QUOTAS.get(caller, 0) >= QUOTA:
            return False
        QUOTAS[caller] = QUOTAS.get(caller, 0) + 1
        return True
    return STACK[-1] is not None


def h_entry(ctx, _addr):
    STATE["seq"] += 1
    caller = ctx.return_address()
    depth = len(STACK)
    if not keep(caller):
        STACK.append(None)
        arm(caller, lambda _c: STACK.pop())
        return
    stream = ctx.arg(0) & 0xFFFFFFFF
    track = Tracker()
    track.resolve()
    track.finalize()
    window = read_shrinking(stream, STREAM_WINDOW) or b""
    rec = {
        "t": "call", "n": STATE["seq"], "depth": depth, "stream": stream, "index": ctx.arg(1) & 0xFFFFFFFF, "mode": ctx.arg(2) & 0xFFFFFFFF,
        "caller": caller, "stream_bytes": window.hex(), "entry": track.dump(), "events": [],
    }
    STACK.append((rec, track))
    set_callees(True)

    def done(c):
        top_rec, top_track = STACK.pop()
        top_rec["events"].append({"e": "x", "w": top_track.diff(), "eax": c.register("eax") & 0xFFFFFFFF})
        if not any(STACK):
            set_callees(False)
        STATE["logged"] += 1
        emit(top_rec)
        if STATE["logged"] >= MAX_CALLS and not STACK:
            stop()

    arm(caller, done)


def h_callee(ctx, address):
    if not STACK or STACK[-1] is None:
        return
    ret_to = ctx.return_address()
    if not BODY[0] <= ret_to < BODY[1]:
        return
    rec, track = STACK[-1]
    own = track.diff()
    if own:
        rec["events"].append({"e": "w", "w": own})
    args = [ctx.arg(i) & 0xFFFFFFFF for i in range(6)]
    call = {
        "e": "c", "a": address, "site": ret_to, "ecx": ctx.register("ecx") & 0xFFFFFFFF,
        "edx": ctx.register("edx") & 0xFFFFFFFF, "args": args,
    }
    if address in POINTEES:
        pointees = []
        for index, size in POINTEES[address]:
            data = read(args[index], size) if args[index] else None
            pointees.append(data.hex() if data is not None else None)
        call["pointees"] = pointees
    rec["events"].append(call)

    def back(c):
        eax = c.register("eax") & 0xFFFFFFFF
        ev = {"e": "r", "a": address, "eax": eax, "edx": c.register("edx") & 0xFFFFFFFF}
        data = None
        if address in RETURNED and eax:
            data = read(eax, RETURNED[address])
            ev["data"] = data.hex() if data is not None else None
        theirs = track.diff()
        if theirs:
            rec["events"].append({"e": "cw", "w": theirs})
        rec["events"].append(ev)
        if address == LINK_LOOKUP and data is not None and eax not in track.regions:
            track.regions[eax] = data       # the command point's link record: the interpreter's writes into it are w lines from here on

    arm(ret_to, back)


def h_frame(_ctx, _addr):
    STATE["frames"] += 1
    if STOP_FRAMES and STATE["frames"] >= STOP_FRAMES:
        stop()


Entry(ENTRY, h_entry)
for address in CALLEES:
    bp = Entry(address, h_callee)
    bp.enabled = False
    CALLEE_BPS.append(bp)
Entry(FRAME_HOOK, h_frame)
gdb.write("trg interpreter probe armed\n")
