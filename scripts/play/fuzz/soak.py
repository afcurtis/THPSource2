"""Random play over everything a launch can be, headless: python scripts/play/fuzz/soak.py KIND [FIRST_SEED [COUNT [POLLS]]] [--gl] [--install DIR] [VAR=value ...]

KIND: quick (a level of any of the four games in one of the modes, with First person, the cart, 30 to 240 fps, trophy cards at odd moments, fast retries), split (Split Screen, every mode,
two sets of keys), classic (the game's own menus and career), park (the Park Editor), quit (quick starts left and restarted as fast as the menus go).
--gl: drawn by the GL backend in an Xvfb window with the player's graphics (slower; every 600th frame kept as frame_*.ottx). --install: whose Data/Imported is read (default OT_TEST_INSTALL).
One line a seed and each line of the run that tells of a fault; exit code: how many stopped. Runs: build/play/fuzz/soak-KIND-SEED/. Several at once: one OPENTONY_WORKER each."""
from __future__ import annotations

import os
import random
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mixes import FAULT, KNOWN, ROOT, sb, sw

from tony import sdl3
from tony import session_scenarios as ss

SETS = {"": 13, "thps1": 9, "thps3": 9, "thps4": 8}
CONTESTS = {"": [2, 5, 7], "thps1": [3, 6, 8], "thps3": [2, 5, 7], "thps4": []}   # the levels with judges: the only ones the menus offer for a competition
KEY = {"up": 0xC8, "down": 0xD0, "left": 0xCB, "right": 0xCD, "enter": 0x1C, "esc": 0x01, "jump": 0x50, "grab": 0x4D, "kick": 0x4B, "grind": 0x48, "l": 0x47, "r": 0x49,
       "l2": 0x4F, "r2": 0x51, "view": 0x18, "retry": 0x40, "hour": 0x1B, "weather": 0x33, "shot": 0x42, "space": 0x39}
RIDE = ["up"] * 5 + ["left", "right", "down", "jump", "jump", "jump", "grab", "kick", "grind", "grind", "l", "r", "l2", "r2", "view"]
MENU = ["enter", "enter", "enter", "down", "down", "up", "left", "right", "esc"]
SPLIT = ["4", "5", "8", "9", "7", "combo", "gaps"]   # settings.cpp kSplitModeWords


def run_whole(command, seconds, **options):
    """subprocess.run in a session of its own: at the time limit all of it is stopped (xvfb-run would leave Xvfb and the game going)."""
    options.pop("timeout", None)
    if options.pop("capture_output", False):
        options |= {"stdout": subprocess.PIPE, "stderr": subprocess.PIPE}
    check = options.pop("check", False)
    with subprocess.Popen(command, start_new_session=True, **options) as process:
        try:
            out, err = process.communicate(timeout=seconds)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            out, err = process.communicate()
            raise subprocess.TimeoutExpired(command, seconds, output=out, stderr=err) from None
    if check and process.returncode:
        raise subprocess.CalledProcessError(process.returncode, command, out, err)
    return subprocess.CompletedProcess(command, process.returncode, out, err)


class Script:
    """Key events by poll; a key is never pressed while it is down."""

    def __init__(self) -> None:
        self.rows: list[tuple[int, str]] = []
        self.busy: dict[int, int] = {}

    def key(self, at: int, code: int, hold: int = 3) -> int:
        at = max(at, self.busy.get(code, 0) + 1)
        self.busy[code] = at + hold
        self.rows += [(at, f"key down {code:x}"), (at + hold, f"key up {code:x}")]
        return at + hold

    def text(self) -> str:
        return "".join(f"{at} {what}\n" for at, what in sorted(self.rows, key=lambda row: row[0]))


def ride(rng: random.Random, script: Script, at: int, end: int, two: bool = False) -> int:
    while at < end:
        script.key(at, KEY[rng.choice(RIDE)], rng.randrange(2, 45))
        if two:
            pad = rng.choice([0, 1, 2, 3, 9, 10, 4])
            script.rows += [(at, f"pad2 axis {rng.randrange(0, 2)} {rng.randrange(-32767, 32767)}"), (at + 1, f"pad2 down {pad}"), (at + rng.randrange(3, 20), f"pad2 up {pad}")]
        if rng.random() < 0.08:   # the right stick: free look
            script.rows += [(at, f"pad axis {rng.choice([2, 3])} {rng.randrange(-32767, 32767)}"), (at + 25, "pad axis 2 0"), (at + 25, "pad axis 3 0")]
        at += rng.randrange(3, 35)
    return at


def menu(rng: random.Random, script: Script, at: int, steps: int, gap: int = 12) -> int:
    for _ in range(steps):
        at = script.key(at, KEY[rng.choice(MENU)], 3) + rng.randrange(3, gap)
    return at


def play(rng: random.Random, polls: int, start: int, two: bool, fast: bool) -> Script:
    script = Script()
    at = start
    while at < polls - 60:
        at = ride(rng, script, at, at + rng.randrange(10, 80 if fast else 900), two)
        what = rng.random()
        if what < (0.5 if fast else 0.25):
            for _ in range(rng.randrange(1, 6)):
                at = script.key(at, KEY["retry"], 3) + rng.randrange(2, 90)
        elif what < 0.9:
            at = script.key(at, KEY["esc"], 3) + rng.randrange(3, 30)
            at = menu(rng, script, at, rng.randrange(1, 9))
        else:
            at = script.key(at, KEY[rng.choice(["hour", "weather", "shot"])], 3)
    return script


def park(rng: random.Random, polls: int) -> tuple[Script, str]:
    script = Script()
    for row in ss.load_session("boot-park-editor")["keys"][:7]:
        code = row["key"] if isinstance(row["key"], int) else KEY[row["key"]]
        script.key(row["poll"], code, row["hold"])
    at = 1350
    while at < polls - 60:
        what = rng.random()
        if what < 0.45:
            at = script.key(at, KEY[rng.choice(["left", "right", "up", "down"])], rng.randrange(3, 40)) + rng.randrange(2, 12)
        elif what < 0.75:   # put it down, turn it, another piece, another group
            at = script.key(at, rng.choice([KEY["enter"], KEY["enter"], KEY["space"], 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x4E, 0x4A, 0x0E, 0x53, 0x50, 0x4B, 0x4D, 0x48, 0x47, 0x49]), 4) + rng.randrange(3, 14)
        elif what < 0.88:
            at = script.key(at, KEY["esc"], 4) + 25
            at = menu(rng, script, at, rng.randrange(1, 9), 25)
        else:
            at = ride(rng, script, at, at + rng.randrange(60, 500))
    return script, "park editor"


def classic(rng: random.Random, polls: int) -> tuple[Script, str]:
    script = Script()
    at = 500
    if rng.random() < 0.6:
        for poll in range(500, 1200, 100):
            at = script.key(poll, KEY["enter"], 5)
    while at < polls - 60:
        at = menu(rng, script, at, rng.randrange(2, 14), 40)
        at = ride(rng, script, at + 5, at + rng.randrange(20, 700))
        if rng.random() < 0.4:
            at = script.key(at, KEY["esc"], 3) + 15
    return script, "classic"


INI = "[Game]\r\nLastCamera=5\r\n[Arcade]\r\nTimeOfDay=3\r\n"


def draw(rng: random.Random, kind: str, polls: int) -> tuple[int, dict[str, str], Script, str]:
    """What a seed plays: the frame rate, the options (no paths), the input and a word on it. perf/windows_soak.py plays the same draws on Windows."""
    rate = rng.choice([30, 60, 144, 144, 165, 240])
    cards = f"{rng.randrange(40, polls)}:{card_ids(rng)}"
    env = {"OT_FRAME_RATE": "" if rate == 30 else str(rate), "OT_INITIALS": "TST",
           "OT_SCORES_IN_GAME": "1", "OT_EXTENDED_FONT_CHARACTERS": "1", "OT_ASPECT": rng.choice(["4:3", "16:9", "21:9"]), "OT_HUD_ANCHOR": "1", "OT_NEW_GAP": "1",
           "OT_TROPHY_POPUPS": "1", "OT_TROPHY_SOUND": "1", "OT_TROPHY_PREVIEW": cards, "OT_AUTOKICK": "2", "OT_RETAIL_FIXES": "1", "OT_PARK_UNLIMITED": "1", "OT_VEHICLE_SOUND_FIX": "1",
           "OT_FOG_DISTANCE": rng.choice(["off", "200", "100"]), "OT_DETAIL_DISTANCE": rng.choice(["max", "100"]), "OT_CAMERA_VIEWS": "6", "OT_CAMERA": rng.choice(["6", "6", "6", "", "4"]),
           "OT_REMEMBER_CAMERA": "1", "OT_FREELOOK": rng.choice(["spring", "stay", ""]), "OT_FREELOOK_STICK": "right", "OT_FREELOOK_SENS": "9", "OT_GRIND_METER": "1", "OT_FPS": "1",
           "OT_HOTKEY_RETRY": "63,0,0,0", "OT_HOTKEY_HOUR_FORWARD": "27,0,0,0", "OT_HOTKEY_WEATHER": "53,0,0,0", "OT_PACING": "lockstep",
           "OT_ATMOSPHERE": f"hour={rng.choice(['own', '7.0', '12.5', '18.5', '23.5'])},weather={rng.choice(['clear', 'overcast', 'rain', 'snow', 'sunny'])},intensity=0.4,wind=0.0,wet=0.6,cover=0.6"}
    if kind in ("quick", "quit", "split"):
        chosen = rng.choice(["", "thps1", "thps3", "thps4"])
        row, skater = rng.randrange(SETS[chosen]), rng.choice([*range(20), 14, 20, 21, 22, 23])
        env |= {"OT_LEVEL_SET": chosen, "OT_QUICK_START": f"{row},{skater}", "OT_QUICK_LOOK": str(rng.randrange(4)), "OT_MAX_STATS": "1"}
        if kind == "split":
            mode = rng.choice(SPLIT)
            env["OT_SPLIT_SCREEN"] = f"mode={mode},layout=side,p2={rng.randrange(24)}:{rng.randrange(4)},hcap=0:-3,time=1,word=SKATE{',gates=1' if mode == 'gaps' else ''}"
            env |= {"OT_P1_INPUT": "keyboard", "OT_P2_INPUT": "pad2"}
            said = f"{mode} {chosen or 'thps2'} {row} skaters {skater}, {env['OT_SPLIT_SCREEN'].split('p2=')[1].split(',')[0]}"
        else:
            mode = rng.choice(["", "single", "speedrun", "gaps", "competition"])
            if mode == "competition" and row not in CONTESTS[chosen]:
                chosen, row = "thps3" if chosen == "thps4" else chosen, rng.choice(CONTESTS["thps3" if chosen == "thps4" else chosen])
                env |= {"OT_LEVEL_SET": chosen, "OT_QUICK_START": f"{row},{skater}"}
            kart = mode == "" and rng.random() < 0.4
            env |= {"OT_QUICK_MODE": mode, "OT_MOVES": rng.choice(["", "thps3", "thps4", "match"])} | ({"OT_RIDE": "kart"} if kart else {})
            said = f"{mode or 'free'}{' kart' if kart else ''} {chosen or 'thps2'} {row} skater {skater} moves {env['OT_MOVES'] or 'thps2'}"
        script = play(rng, polls, 30 if kind == "quit" else rng.randrange(60, 400), kind == "split", kind == "quit")
    else:
        script, said = park(rng, polls) if kind == "park" else classic(rng, polls)
    return rate, env, script, said


def main() -> int:
    words = sys.argv[1:]
    kind = words.pop(0)
    gl = "--gl" in words
    if gl:
        words.remove("--gl")
    install = os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test")
    if "--install" in words:
        k = words.index("--install")
        install = words[k + 1]
        del words[k:k + 2]
    given = dict(w.split("=", 1) for w in words if "=" in w)
    numbers = [int(w) for w in words if "=" not in w]
    first, count, polls = (numbers + [1, 4, 8000][len(numbers):])[:3]
    code = [0]
    wall = int(os.environ.get("WALL", "1200" if gl else "200"))

    def kept(command, **options):
        if gl and command[0] == "wine":
            command = ["xvfb-run", "-a", "-n", str(120 + 10 * int(os.environ.get("OPENTONY_WORKER", "0") or 0)), "-s", "-screen 0 1280x1024x24", *command]
        done = run_whole(command, wall, **options)
        code[0] = done.returncode
        return done

    sb.subprocess.run = kept
    bad = 0
    for seed in range(first, first + count):
        rng = random.Random(f"{kind}{seed}")
        out = ROOT / "build/play/fuzz" / f"soak-{kind}-{seed}"
        (out / "saves").mkdir(parents=True, exist_ok=True)
        for old in [*out.glob("saves/*"), *out.glob("frame_*")]:
            old.unlink()
        rate, env, script, said = draw(rng, kind, polls)
        z = sw._wine_z_path
        ini = out / "THPSource2.ini"
        ini.write_text(INI)
        env |= {"OPENTONY_SETTINGS": z(ini), "OPENTONY_SAVES_DIR": z(out / "saves"), "OT_SCORES_FILE": z(out / "saves/highscores.tsv"), "OT_STATS_FILE": z(out / "saves/stats.tsv"),
                "OT_TROPHIES": z(out / "saves/trophies.tsv"), "OT_IMPORT_DIR": z(Path(install) / "Data/Imported")}
        (out / "input.txt").write_text(script.text())
        env["OT_INPUT_LOG"] = z(out / "input.txt")
        if gl:
            env |= {"OT_VIDEO_DIR": z(out), "OT_VIDEO_SDL": z(sdl3.dll_path("x64").parent) + "\\", "OT_VIDEO_SHOTS": ",".join(str(f) for f in range(600, 2 * polls, 600)), "OT_MSAA": "4", "OT_GLOW": "5",
                    "OT_AMBIENT_OCCLUSION": "high", "OT_HAZE": "70", "OT_FILM_GRAIN": "30", "OT_SUN_SHAFTS": "5", "OT_AMBIENT_FX": "40", "OT_TEXTURE_FILTER": "smooth", "OT_ANISOTROPY": "4"}
        env |= given
        began = time.time()
        try:
            finished, text = sb.run_standalone(f"soak-{kind}-{seed}", {"name": f"soak-{kind}-{seed}", "deliveries": 2 * polls + 2000, "every": 2000, "keys": [], "masks": []}, extra=env)
        except subprocess.TimeoutExpired as over:
            finished, code[0] = False, -1
            text = "".join(part.decode(errors="replace") if isinstance(part, bytes) else part or "" for part in (over.stdout, over.stderr)) + "\nTIMEOUT\n"
        (out / "run.txt").write_text(text)
        left = "quit to the launcher" in text and not finished and code[0] == 0
        bad += not (finished or left)
        state = "ok" if finished else "left" if left else "HANG" if code[0] == -1 else f"STOPPED (exit {code[0]})"
        print(f"{kind} {seed}: {state} | {said} | {rate} fps cam {env['OT_CAMERA'] or 1} | {time.time() - began:.0f}s | {sw.fatal_line(text)[:200]}", flush=True)
        for line in sorted({line[:220] for line in text.splitlines() if FAULT.search(line) and not KNOWN.search(line)})[:8]:
            print(f"    {line}", flush=True)
    return bad


def card_ids(rng: random.Random) -> str:
    """One to three trophies of the launcher's table (src/launcher/trophy_table.hpp)."""
    import re
    rows = re.findall(r'^\s*\{"([a-z0-9_.]+)"', (ROOT / "src/launcher/trophy_table.hpp").read_text(), re.MULTILINE)
    return ",".join(rng.choice(rows) for _ in range(rng.randrange(1, 4)))


if __name__ == "__main__":
    sys.exit(main())
