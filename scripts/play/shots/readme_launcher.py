"""readme_launcher.py: the README's four launcher pictures (docs/images/launcher-*.png) with a made-up player: no save, score or setting of the test install is shown.

Only the gaps' names of each level come from the test install's stats.tsv, for the completion bars. `--keep`: pictures to build/readme_shots only.
"""
import os
import random
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "build/readme_shots"
PREFIX = OUT / "pfx"   # a Wine prefix of its own, with Windows' Segoe UI: the launcher looks as it does on Windows
FONTS = Path("/mnt/c/Windows/Fonts")
INSTALL = Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test"))
LEVELS = {0: "The Hangar", 1: "School II", 2: "Marseille", 3: "New York City", 4: "Venice Beach", 5: "Skate Street", 6: "Philadelphia",
          14: "Warehouse", 15: "School", 16: "Mall", 17: "Skatepark Chicago", 18: "Downtown", 19: "Downhill Jam", 20: "Burnside", 23: "Foundry", 24: "Canada"}
FIRST = {14: "thps1", 23: "thps3"}   # stats.tsv numbers the levels on, highscores.tsv from 0 in each game with the game's name last
SKATERS = {0: "Tony Hawk", 1: "Bob Burnquist", 7: "Rodney Mullen", 8: "Chad Muska", 11: "Elissa Steamer"}
TRICKS = ["KICKFLIP", "HEELFLIP", "50-50", "NOSEGRIND", "CROOKED", "MANUAL", "INDY", "MELON", "BENIHANA", "POP SHOVE-IT"]
PAGES = {"main": "lastrun", "progress": "stats", "leaderboard": "scores", "graphics-settings": "graphics"}


def gap_names() -> dict[int, list[str]]:
    level_of: dict[str, int] = {}
    names: dict[int, set[str]] = {}
    for line in (INSTALL / "Saves/stats.tsv").read_text(encoding="utf-8").splitlines():
        cell = line.split("\t")
        if cell[0] == "visit":
            level_of[cell[1]] = int(cell[4])
        elif cell[0] == "record" and cell[2] == "gap" and len(cell) > 4:
            names.setdefault(level_of.get(cell[1], -1), set()).add(cell[4])
    return {level: sorted(found) for level, found in names.items()}


def made_up(folder: Path) -> None:
    rng = random.Random(23)
    gaps = gap_names()
    stats = ["# THPSource2 stats v1"]
    scores = ["# THPSource2 scores v1", "date\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\tset"]
    for i in range(100):
        level = rng.choice(list(LEVELS))
        skater = rng.choices(list(SKATERS), [6, 2, 3, 2, 2])[0]
        ms = rng.randint(70000, 240000)
        session = 1796100000 + (i // 4) * 40000
        visit = session * 10000 + i % 4
        date = f"2026-12-{1 + i // 5:02d} {18 + i % 4}:{rng.randint(10, 59)}:{rng.randint(10, 59)}"
        tricks = rng.randint(15, 70)
        count = {"air_ms": ms * 2 // 5, "bails": rng.randint(0, 5), "dist": ms * 3 // 5, "grind_ms": ms // 15, "lines_landed": tricks // 3, "manual_ms": ms // 30,
                 "perfect": tricks // 6, "points": rng.randint(60000, 420000), "session": session, "sloppy": 1, "tricks": tricks}
        stats.append("\t".join(["visit", str(visit), date, "single", str(level), LEVELS[level], str(skater), SKATERS[skater], "0", f"{ms / 1000:.3f}"] +
                               [f"{key}={value}" for key, value in count.items()]))
        stats += [f"trick\t{visit}\t{trick}\t{rng.randint(1, 9)}\t0" for trick in rng.sample(TRICKS, 5)]
        combo = rng.randint(9000, 140000)
        stats += [f"record\t{visit}\tbest_combo\t{combo}", f"record\t{visit}\ttop_speed\t{rng.randint(1900, 2300)}"]
        stats += [f"record\t{visit}\tgap\t{rng.randint(1, 3)}\t{name}" for name in rng.sample(gaps.get(level, []), min(3, len(gaps.get(level, []))))]
        base = max((first for first in FIRST if first <= level), default=0)
        game = FIRST.get(base, "")
        who = f"{level - base}\t{LEVELS[level]}\t{skater}\t{SKATERS[skater]}\t{rng.choice(['SK8', 'SK8', 'SK8', 'OLI'])}"
        scores += [f"{date}\tsingle\t{who}\t{combo * 2 + rng.randint(5000, 160000)}\t\t\t\t\t\t{game}", f"{date}\tcombo\t{who}\t{combo}\t\t\t\t{rng.randint(5, 24)}\t\t{game}"]
    (folder / "stats.tsv").write_text("\n".join(stats) + "\n", encoding="utf-8")
    (folder / "scores.tsv").write_text("\n".join(scores) + "\n", encoding="utf-8")
    (folder / "player.ini").write_text('[Game]\nInitials="SK8"\nQuickLevel=3\nQuickSkater=0\n\n[Launcher]\nTheme=dark\nUpscalePromptDismissed=1\n', encoding="utf-8")


def picture(item: tuple[str, str]) -> str:
    name, page = item
    env = {**os.environ, "INST": str(OUT / f"inst-{name}"), "SCORES": str(OUT / "scores.tsv"), "INI": str(OUT / "player.ini"), "TROPHIES": "none", "HOVER": "4,4", "WINEPREFIX": str(PREFIX),
           "IMPORTED": str(INSTALL / "Data/Imported")}
    done = subprocess.run(["bash", str(ROOT / "scripts/play/shots/launcher_page.sh"), str(OUT / "stats.tsv"), page, str(OUT / f"launcher-{name}.png"), "1327,787"],
                          env=env, capture_output=True, text=True, check=False)
    return done.stdout.strip() or f"{name}: no picture\n{done.stderr[-400:]}"


OUT.mkdir(parents=True, exist_ok=True)
made_up(OUT)
if not (PREFIX / "drive_c/windows/Fonts/segoeui.ttf").exists():
    subprocess.run(["wineboot", "-i"], env={**os.environ, "WINEPREFIX": str(PREFIX), "WINEDEBUG": "-all", "WINEDLLOVERRIDES": "mscoree,mshtml=", "DISPLAY": ""}, check=False)
    for font in ("segoeui.ttf", "seguisb.ttf", "seguisym.ttf"):
        shutil.copyfile(FONTS / font, PREFIX / "drive_c/windows/Fonts" / font)
for each in PAGES.items():   # one at a time: `xvfb-run -a` started twice at once takes the same display
    print(picture(each))
if "--keep" not in sys.argv:
    for name in PAGES:
        (ROOT / f"docs/images/launcher-{name}.png").write_bytes((OUT / f"launcher-{name}.png").read_bytes())
