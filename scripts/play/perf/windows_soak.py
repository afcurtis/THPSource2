"""Random and measured play of the real Windows build in the timing rig, from WSL: python scripts/play/perf/windows_soak.py KIND [FIRST_SEED [COUNT]] [options] [VAR=value ...]

KIND: quick, split, classic, park, quit (fuzz/soak.py's draws), arcade (fuzz/mixes.py's), ride (one level, the same riding every time: --level; the before/after of a speed-up),
menus (the main menus, no level), levels (Arcade: level after level in one run: memory),
bigpark (a full 100x100 park: loaded in the editor, then Test Play; the label starts with bigpark).
  --seconds N       wall time of a run, then the window is asked to close (default 60)
  --look NAME       the graphics: person (the person's played settings), enhanced (the launcher's preset), lowest (all off, 640 x 480, 60 fps), everything (240 fps, 4K, all on)
  --level SET:ROW   ride's level: thps2:0, thps1:3, thps3:5, thps4:2
  --affinity HEX    the CPU threads it may use (Windows' mask): 1 one core, 5 two cores of a PC with two threads a core
  --plan STEPS      window steps by second: 7:min,9:restore,12:size1000x700,20:alttab (only when the window is in front)
  --label NAME      the run's folder, diagtest/soak/NAME (default KIND-SEED); --sound: the real sound device
  --report NAME ... only sum up runs that are there
VAR=value goes to the game last. Saves, settings and scores are the run's own. One verdict line a run (ended, crash, hang, slow), then a line a level; exit code: crashes and hangs.
Pictures of two builds on the real card: OT_PACING=lockstep OT_FILM_GRAIN= OT_VIDEO_DIR=<folder> OT_VIDEO_SHOTS=100,200,... OT_SPIKE_FRAMES=N (a run writes its draw stream there
too, .otvh: delete it); the grain's seed is the clock, and one build differs from itself by one step of 255 in a few pixels.
Refuses to start while any opentony.exe runs. Needs OT_TEST_INSTALL and the rig (windows_rig.sh setup); the graphics card's own times are in the lines (`GPU`)."""
from __future__ import annotations

import argparse
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import zlib
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "fuzz"))
import mixes
import soak

RIG = Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test")).parent / "diagtest"
RUNS = RIG / "soak"


def win(path: Path) -> str:
    parts = path.parts   # /mnt/c/...
    return f"{parts[2].upper()}:\\" + "\\".join(parts[3:])


DATA = win(RIG / "Data")
OFF = {"OT_MSAA": "0", "OT_ALPHA_TO_COVERAGE": "0", "OT_SUPERSAMPLE": "1", "OT_AMBIENT_OCCLUSION": "", "OT_HAZE": "", "OT_FILM_GRAIN": "", "OT_VIGNETTE": "", "OT_GLOW": "", "OT_SUN_SHAFTS": "",
       "OT_AMBIENT_FX": "", "OT_NIGHT_LIGHTS": "0", "OT_TEXTURE_PACK": "", "OT_ANISOTROPY": "0", "OT_TEXTURE_FILTER": "smooth", "OT_HUD_FILTER": "sharp", "OT_VSYNC": "0"}
ON = {"OT_MSAA": "8", "OT_ALPHA_TO_COVERAGE": "1", "OT_SUPERSAMPLE": "2", "OT_AMBIENT_OCCLUSION": "high", "OT_HAZE": "70", "OT_FILM_GRAIN": "30", "OT_VIGNETTE": "50", "OT_GLOW": "5", "OT_SUN_SHAFTS": "5",
      "OT_AMBIENT_FX": "40", "OT_NIGHT_LIGHTS": "", "OT_ANISOTROPY": "16", "OT_TEXTURE_FILTER": "smooth", "OT_HUD_FILTER": "sharp", "OT_FOG_DISTANCE": "off", "OT_DETAIL_DISTANCE": "max",
      "OT_TEXTURE_PACK": f"{DATA}\\VectorFonts|{DATA}\\Upscaled|{DATA}\\TrueColour", "OT_INTERNAL_RESOLUTION": "window", "OT_ASPECT": "window", "OT_LIT_TEXTURES": win(RIG / "Config/Atmosphere/lit_textures.txt")}
CLEAR = "hour=own,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6"
LOOKS = {
    "person": ON | {"OT_FRAME_RATE": "144", "OT_VSYNC": "1", "OT_WINDOW_SIZE": "3630x2040", "OT_ATMOSPHERE": CLEAR},
    "enhanced": ON | {"OT_FRAME_RATE": "60", "OT_VSYNC": "0", "OT_WINDOW_SIZE": "1920x1080", "OT_MSAA": "2", "OT_SUPERSAMPLE": "1", "OT_ATMOSPHERE": CLEAR},
    "lowest": OFF | {"OT_FRAME_RATE": "60", "OT_WINDOW_SIZE": "1280x720", "OT_INTERNAL_RESOLUTION": "pc", "OT_ASPECT": "4:3", "OT_FOG_DISTANCE": "100", "OT_DETAIL_DISTANCE": "100", "OT_ATMOSPHERE": ""},
    "everything": ON | {"OT_FRAME_RATE": "240", "OT_VSYNC": "0", "OT_WINDOW_SIZE": "3630x2040", "OT_INTERNAL_RESOLUTION": "2160", "OT_ATMOSPHERE": "hour=23.5,weather=rain,intensity=1.0,wind=0.5,wet=1.0,cover=1.0"},
}


def big_park() -> bytes:
    """A 100x100 park file (docs/CUSTOM_PARKS.md): the editor's pieces in turn on every fourth cell each way, 576 of them, one player start (piece 144)."""
    grid = bytearray(struct.pack("<BBHHH", 6, 1, 100, 100, 0))
    for n in range(100 * 100):
        row, column = divmod(n, 100)
        if (row, column) == (50, 50):
            grid += struct.pack("<BBHB", 1, 1, 144, 0)
        elif row % 4 == 3 and column % 4 == 3 and row < 97 and column < 97:
            grid += struct.pack("<BBHB", 1, 1, (row * 6 + column // 4) % 140, (row // 4) % 4)
        else:
            grid += b"\1\0"
    chunks = [(b"GRID", bytes(grid)), (b"GAPS", struct.pack("<HH", 10, 0x24) + bytes(0x168)), (b"HISC", bytes(64)), (b"END ", b"")]
    return b"THP2PRKX" + struct.pack("<HHI", 1, 1, 0) + b"".join(struct.pack("<4sI", kind, len(data)) + data + struct.pack("<I", zlib.crc32(kind + data)) for kind, data in chunks)


def stretched(text: str, by: float) -> str:
    """The input is written in 60ths of a second, a level polls once a frame."""
    return "".join(f"{int(float(line.split(' ', 1)[0]) * by)} {line.split(' ', 1)[1]}\n" for line in text.splitlines())


def drawn(kind: str, seed: int, seconds: int, look: dict[str, str], level: str) -> tuple[dict[str, str], str, str, str]:
    """The options, the input, the settings file and a word on the run."""
    rng = random.Random(f"{kind}{seed}")
    ini = soak.INI
    if kind in ("quick", "split", "classic", "park", "quit"):
        rate, env, script, said = soak.draw(rng, kind, seconds * 60)
        env.pop("OT_PACING")
        rate = int(look.get("OT_FRAME_RATE") or rate)
        text = script.text()
        return env, stretched(text, rate / 60) if kind not in ("classic", "park") else text, ini, said
    rate = int(look.get("OT_FRAME_RATE", "60") or 30)
    env = {"OT_EXTENDED_FONT_CHARACTERS": "1", "OT_NEW_GAP": "1", "OT_AUTOKICK": "2", "OT_RETAIL_FIXES": "1", "OT_CAMERA_VIEWS": "6", "OT_CAMERA": "2", "OT_FRAME_RATE": str(rate), "OT_INITIALS": "TST"}
    script = soak.Script()
    if kind == "ride":
        chosen, row = level.split(":")
        env |= {"OT_LEVEL_SET": "" if chosen == "thps2" else chosen, "OT_QUICK_START": f"{row},1", "OT_QUICK_MODE": "", "OT_MAX_STATS": "1"}
        soak.ride(rng, script, 60, seconds * 60)
        return env, stretched(script.text(), rate / 60), ini, level
    if kind == "menus":
        at = 200
        while at < seconds * 40:   # a menu polls 30 to 60 times a second; right, left and back, never QUIT
            for name in ("down", "down", "up", "up", "enter", "down", "down", "right", "left", "esc", "down"):
                at = script.key(at, soak.KEY[name], 3) + 12
        return env, script.text(), ini, "main menus"
    if kind == "bigpark":   # the editor, Load (the only park there is), Test Play, ride
        env |= {"OT_PARK_UNLIMITED": "1"}
        for n in range(5):
            script.key(530 + 30 * n, soak.KEY["right"], 5)
        script.key(710, soak.KEY["enter"], 5)
        script.key(900, soak.KEY["enter"], 5)
        at = script.key(1800, soak.KEY["esc"], 5) + 60
        for _ in range(7):
            at = script.key(at, soak.KEY["down"], 5) + 25
        at = script.key(at, soak.KEY["enter"], 5) + 90
        at = script.key(at, soak.KEY["enter"], 5) + 300
        script.key(at - 100, soak.KEY["shot"], 3)
        at = script.key(at, soak.KEY["esc"], 5) + 60
        at = script.key(at, soak.KEY["down"], 5) + 25
        at = script.key(at, soak.KEY["enter"], 5) + 300
        for _ in range(3):
            at = script.key(at, soak.KEY["enter"], 5) + 200
        script.key(at + 200, soak.KEY["shot"], 3)
        soak.ride(rng, script, at + 210, at + 210 + seconds * rate)
        return env, script.text(), ini, "100x100 park"
    env |= {"OT_ARCADE": "1", "OT_QUICK_START": "", "OT_ARCADE_TEST_PLAY": "0"}
    if kind == "arcade":
        lines, _ = mixes.script(rng, seconds * 60, rng.randrange(5), rng.randrange(4), rng.randrange(9))
        ini = "[Game]\r\nQuickSkater=" + str(rng.randrange(13)) + "\r\n[Arcade]\r\nRide=skater\r\n"
        return env, "\n".join(lines) + "\n", ini, "arcade"
    # levels: the script is in the settings of --step below: FREE SKATE, a level, ride, pause, END RUN, CHANGE LEVEL, the next one
    at = 600
    for _ in range(4):
        at = script.key(at, soak.KEY["down"], 3) + 20
    at = script.key(at + 20, soak.KEY["enter"], 3) + 60
    while at < seconds * rate:
        at = script.key(at, soak.KEY["enter"], 3) + 60      # the level, then its PLAY
        at = script.key(at + 200, soak.KEY["enter"], 3) + 60
        at = soak.ride(rng, script, at, at + 6 * rate) + 60
        at = script.key(at, soak.KEY["esc"], 3) + 30
        at = script.key(at, soak.KEY["up"], 3) + 20         # END RUN is the last line
        at = script.key(at, soak.KEY["enter"], 3) + 120
        at = script.key(at, soak.KEY["down"], 3) + 20       # CHANGE LEVEL
        at = script.key(at, soak.KEY["enter"], 3) + 90
        at = script.key(at, soak.KEY["down"], 3) + 30       # the next level of the list
    return env, script.text(), ini, "level after level"


def play(label: str, env: dict[str, str], text: str, ini: str, args: argparse.Namespace) -> None:
    out = RUNS / label
    shutil.rmtree(out, ignore_errors=True)
    (out / "saves").mkdir(parents=True)
    shutil.copytree(RIG / "Config", out / "config")
    (out / "THPSource2.ini").write_bytes(ini.encode())
    (out / "input_script.txt").write_text(text)
    if label.startswith("bigpark"):
        (out / "saves/BIG.PRK").write_bytes(big_park())
    base = {"OT_WINDOW_MODE": "windowed", "OT_UNLOCK": "levels,skaters,cheats", "OPENTONY_SESSION_SKIP_MOVIES": "1", "OT_DIAG": "1", "OT_AUDIO": "" if args.sound else "off",
            "OPENTONY_SETTINGS": win(out / "THPSource2.ini"), "OPENTONY_CONFIG_DIR": win(out / "config"), "OPENTONY_SAVES_DIR": win(out / "saves"), "OT_INPUT_LOG": win(out / "input_script.txt"),
            "OT_SCORES_FILE": win(out / "saves/highscores.tsv"), "OT_SCORES_IN_GAME": "1", "OT_STATS_FILE": win(out / "saves/stats.tsv"), "OT_TROPHIES": win(out / "saves/trophies.tsv"),
            "OT_HOTKEY_SCREENSHOT": "66,0,0,0", "OT_SCREENSHOTS": win(out), "OT_IMPORT_DIR": f"{DATA}\\Imported", "OT_TEXTURE_DUMP": "", "OPENTONY_LOG_DIR": win(out), "OPENTONY_DEBUG": ""}
    start = f'start "" /b /wait /affinity {args.affinity} ' if args.affinity else ""
    lines = ["@echo off", f"cd /d {win(RIG)}", *(f'set "{k}={v.replace("%", "%%")}"' for k, v in (base | env).items()), f'{start}"{win(RIG / "Build/opentony.exe")}"']
    (RIG / "soak_now.cmd").write_bytes(("\r\n".join(lines) + "\r\n").encode())
    shutil.copyfile(HERE / "windows_soak.ps1", RIG / "windows_soak.ps1")
    logs = RIG / "Logs/runs"
    before = {p.name for p in logs.iterdir()} if logs.is_dir() else set()
    command = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", win(RIG / "windows_soak.ps1"), "-out", win(out), "-seconds", str(args.seconds)]
    if args.plan:
        command += ["-plan", args.plan]
    subprocess.run(command, cwd=RIG, capture_output=True, timeout=args.seconds + 150, check=False)
    new = [p for p in logs.iterdir() if p.name not in before]
    if new:
        shutil.copytree(max(new, key=lambda p: p.stat().st_mtime), out / "run", dirs_exist_ok=True)


SCENE = re.compile(r"diag: scene (\d+) end: (.*?) \| frames (\d+) in ([\d.]+) s \(played ([\d.]+) s.*?median ([\d.]+), p95 ([\d.]+), p99 ([\d.]+), longest ([\d.]+) ms; over 8.8 ms \d+, over 16.7 ms (\d+), over 33 ms (\d+)")
SPLIT_LINE = re.compile(r"game update ([\d.]+) \(frame limiter wait ([\d.]+)\), game drawing ([\d.]+), video calls ([\d.]+).*?present ([\d.]+) \(swap ([\d.]+)\) \| GPU ([\d.]+)")

STOP = re.compile(r"diag: slow frame (\d+) \((?!0\.\d s)([\d.]+) s into scene \d+, ((?!loading)[^)]*(?:\([^)]*\))?)\): ((?:[4-9]\d|\d{3,})\.\d+) ms .*?game update ([\d.]+) \(frame limiter wait ([\d.]+)\).*?"
                  r"video calls ([\d.]+).*?longest call (\S+ [\d.]+) ms")


def report(label: str, said: str = "") -> str:
    out = RUNS / label
    found = next(iter(out.glob("run/run.txt")), None) or next(iter(out.glob("run.txt")), None)
    text = found.read_text(errors="replace") if found else ""
    result = (out / "run/result.txt").read_text(errors="replace") if (out / "run/result.txt").is_file() else ""
    events = (out / "events.txt").read_text(errors="replace") if (out / "events.txt").is_file() else ""
    rows = [[float(x) for x in line.split(",")] for line in (out / "samples.csv").read_text().splitlines()[1:] if line.count(",") == 12] if (out / "samples.csv").is_file() else []
    lines, slow, levels = [], False, defaultdict(list)
    wanted = re.search(r"options: frame rate (\d+)", text)
    cap = 1000 / int(wanted.group(1)) if wanted else 33.3
    parts = text.splitlines()
    for k, line in enumerate(parts):
        if m := SCENE.match(line):
            if float(m[5]) < 1:
                continue
            split = next((s for s in (SPLIT_LINE.search(x) for x in parts[k + 1:k + 3]) if s), None)
            work = ""
            if split:
                update, wait, drawing, calls, present, swap, gpu = (float(x) for x in split.groups())
                work = f" | update {update:.2f} drawing {drawing:.2f} video {calls:.2f} present {present:.2f} swap {swap:.2f} wait {wait:.2f} GPU {gpu:.2f}"
            levels[m[2]].append((float(m[5]), f"med {m[6]} p95 {m[7]} p99 {m[8]} max {m[9]}, over 33 ms {m[11]} of {m[3]}{work}"))
            if m[2] not in ("menu", "loading") and "replay" not in m[2] and (float(m[6]) > 1.25 * cap or int(m[11]) > 0.01 * int(m[3])):
                slow = True
    hung = sum(1 for r in rows if r[10])
    crash = "CRASH" in result or "CRASH" in text or "FATAL" in text
    hang = "did not close" in events or "no window" in events or "HANG" in result or hung > 1
    verdict = "crash" if crash else "hang" if hang else "no log" if not text else "slow" if slow else "ended"
    lines.append(f"{label}: {verdict} | {said} | {len(rows)} s | {result.split('|')[1].strip() if result.count('|') > 1 else 'no result.txt'}; {events.strip().splitlines()[-1] if events else ''}")
    if rows:
        def span(column: int) -> str:
            values = [r[column] for r in rows]
            fifth = max(1, len(values) // 5)
            return f"{values[min(5, len(values) - 1)]:.0f}>{sum(values[-fifth:]) / fifth:.0f} (max {max(values):.0f})"
        cpu = (rows[-1][7] - rows[0][7]) / max(1.0, rows[-1][0] - rows[0][0])
        lines.append(f"    private MB {span(1)}, working {span(2)}, handles {span(3)}, GDI {span(4)}, threads {span(6)}, video MB {span(8)}, shared {span(9)}, CPU {cpu:.2f} cores, not responding {hung} s")
    if len(levels) > 6 or sum(map(len, levels.values())) > 8:
        lines.append(f"    {sum(map(len, levels.values()))} scenes; the longest:")
    for seconds, name, what in sorted(((s, n, w) for n, all_of in levels.items() for s, w in all_of), reverse=True)[:6]:
        lines.append(f"    {name} {seconds:.0f} s: {what}")
    faults, stops = defaultdict(int), []
    for line in parts:
        if m := STOP.search(line):   # not a scene's first frames: a load ends in them
            stops.append((float(m[4]), f"{m[4]} ms (frame {m[1]}, {float(m[2]):.0f} s into {m[3]}: update {float(m[5]) - float(m[6]):.0f}, video {m[7]}, longest call {m[8]})"))
        if mixes.FAULT.search(line) and not mixes.KNOWN.search(line):
            faults[line[:200]] += 1
    lines += [f"    {len(stops)} stops over 40 ms: " + "; ".join(what for _, what in sorted(stops, reverse=True)[:3])] if stops else []
    lines += [f"    ! {count} x {line}" for line, count in sorted(faults.items(), key=lambda kv: -kv[1])[:6]]
    (out / "summary.txt").write_text("\n".join(lines) + "\n")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="*")
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--look", choices=LOOKS)
    parser.add_argument("--level", default="thps2:0")
    parser.add_argument("--affinity", default="")
    parser.add_argument("--plan", default="")
    parser.add_argument("--label", default="")
    parser.add_argument("--sound", action="store_true")
    parser.add_argument("--report", nargs="*")
    args = parser.parse_intermixed_args()
    if args.report is not None:
        for label in args.report:
            print(report(label))
        return 0
    given = dict(w.split("=", 1) for w in args.words if "=" in w)
    kind, *numbers = [w for w in args.words if "=" not in w]
    first, count = (int(numbers[0]) if numbers else 1), (int(numbers[1]) if len(numbers) > 1 else 1)
    if b"opentony" in subprocess.run(["tasklist.exe"], capture_output=True, cwd="/mnt/c", check=False).stdout.lower():
        print("a game is running (opentony.exe): not started")
        return 1
    bad = 0
    look = LOOKS[args.look] if args.look else {}
    for seed in range(first, first + count):
        label = (args.label or kind) + (f"-{seed}" if count > 1 or not args.label else "")
        env, text, ini, said = drawn(kind, seed, args.seconds, look | {k: v for k, v in given.items() if k == "OT_FRAME_RATE"}, args.level)
        # a draw with no look: the person's graphics in a small window
        play(label, (ON | {"OT_WINDOW_SIZE": "1280x720"} if not look else {}) | env | look | given, text, ini, args)
        said_all = f"{said}, {args.look or 'drawn'}{', CPUs ' + args.affinity if args.affinity else ''}{', sound' if args.sound else ''}"
        line = report(label, said_all)
        print(line, flush=True)
        bad += line.split("|")[0].split(": ")[1].strip() in ("crash", "hang", "no log")
    return bad


if __name__ == "__main__":
    sys.exit(main())
