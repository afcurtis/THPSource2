"""The golf cart from Arcade's own menus, headless (plans golfcart.md C4): python scripts/play/qs/arcade_kart.py [NAME] [--wide] [VAR=value ...]

A scratch THPSource2.ini on the skater and empty score, stats and career files. SETTINGS > RIDE KART > PAINT BLUE > APPLY (the home reloads with the kart), the main menu (only FREE SKATE of
the modes), FREE SKATE > School II, 40 s of driving, END RUN, QUIT, then SETTINGS > RIDE SKATER > APPLY and the menu again. Checks the log, the file's keys and that the three record files are
byte for byte as before. Pictures: build/play/qs/NAME/sheet.png (--wide: 16:9). About 3 minutes."""

import os
import re
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(os.path.expanduser("~/THPSource2"))
sys.path.insert(0, str(ROOT))
from tony import standalone_warehouse as sw

args = [a for a in sys.argv[1:] if not a.startswith("--") and "=" not in a]
name = args[0] if args else "arcade-kart"
wide = "--wide" in sys.argv
out = ROOT / "build/play/qs" / name
out.mkdir(parents=True, exist_ok=True)
ini = out / "THPSource2.ini"
ini.write_bytes(b"; kept\r\n[Game]\r\nQuickSkater=4\r\nQuickLook=1\r\n[Arcade]\r\nTimeOfDay=2\r\nWeather=4\r\nTrucks=1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1\r\n")
records = [out / "highscores.tsv", out / "stats.tsv", out / "arcade_career.tsv"]
for path in records:
    path.unlink(missing_ok=True)
    path.write_bytes(b"")
before = [path.read_bytes() for path in records]

keys = ["600:down:2", "630:down:2", "660:down:2", "690:down:2", "750:enter:2"]                         # SETTINGS, on RIDE
keys += ["800:right:2", "840:down:2", "870:right:2", "900:right:2"]                                    # KART, PAINT BLUE
keys += ["960:down:2", "990:down:2", "1020:down:2", "1080:enter:2"]                                    # APPLY
keys += ["2000:esc:2", "2100:up:2", "2200:enter:2", "2300:up:2", "2330:up:2", "2380:enter:2"]            # the menu, FREE SKATE, two above NY City
# the drive, through OT_INPUT_LOG: the scripted menu keys do not reach the game's action mask, which a ride reads. The pad's trigger, then the keyboard alone
drive = ["0 pad axis 5 0", "2950 pad axis 5 32767", "3000 pad axis 0 -20000", "3060 pad axis 0 0", "3300 pad axis 5 0", "3300 key down c8", "3400 key down cd", "3440 key up cd", "4000 key up c8"]
(out / "input.txt").write_text("\n".join(drive) + "\n")
keys += ["4300:esc:2", "4340:down:2", "4370:down:2", "4400:down:2", "4450:enter:2"]                    # END RUN
keys += ["4650:down:2", "4680:down:2", "4720:enter:2"]                                                 # QUIT
keys += ["5500:down:2", "5560:enter:2", "5640:right:2"]                                                # SETTINGS, SKATER
keys += [f"{5700 + 30 * k}:down:2" for k in range(8)] + ["5980:enter:2", "6900:esc:2"]                 # APPLY, the menu
shots = [540, 850, 960, 1010, 1960, 2080, 2170, 2280, 2880, 2950, 3000, 3900, 4420, 4700, 5450, 5700, 6880, 7000]
command = [sys.executable, "scripts/play/qs/shots.py", name, "3", "free", "14400", ",".join(map(str, shots)), *keys, "OT_ARCADE=1", "OT_RIDE_TRACE=1", f"OT_INPUT_LOG={sw._wine_z_path(out / 'input.txt')}", "OT_INITIALS=TST",
           f"OPENTONY_SETTINGS={sw._wine_z_path(ini)}", f"OT_SCORES_FILE={sw._wine_z_path(records[0])}", f"OT_STATS_FILE={sw._wine_z_path(records[1])}"]
command += [a for a in sys.argv[1:] if "=" in a]
if wide:
    command.append("OT_ASPECT=16:9")
subprocess.run(command, cwd=ROOT, check=False, stdout=subprocess.DEVNULL)
text = (out / "run.txt").read_text(errors="replace")
failed = 0


def check(what: str, good: bool) -> None:
    global failed
    failed += not good
    print(("ok   " if good else "FAIL ") + what)


rides = re.findall(r"options: ride (.*)", text)
check(f"the kart, blue, then the skater again ({rides})", rides == ["kart, blue", "skater"])
menus = [m.strip() for m in re.findall(r"options: arcade: menu 0x41 on ([A-Z ]*)", text)]
check(f"the menu opens on FREE SKATE after a drive, on CAREER with a skater ({menus})", menus[:1] == ["CAREER"] and menus[5:9] == ["SETTINGS", "FREE SKATE", "FREE SKATE", "SETTINGS"])
check("a free skate on School II", "quick start: free skate, level 1, skater 4, look 1" in text)
speeds = [float(v) for v in re.findall(r"^ride: .* mph ([\d.]+) ", text, re.MULTILINE)]
check(f"it drives (at most {max(speeds, default=0):.0f} mph)", max(speeds, default=0) > 15)
check("no results or card", "scores: arcade results" not in text)
check("no FATAL or crash", "FATAL" not in text.replace("FATAL: stop", "") and "CRASH" not in text)
file = ini.read_text()
check("the file: Ride=skater, KartPaint=blue, the skater, style and trucks kept",
      all(re.search(rf"^{line}\s*$", file, re.MULTILINE) for line in ("Ride=skater", "KartPaint=blue", "QuickSkater=4", "QuickLook=1", r"Trucks=1,1,1,1,2,.*", "; kept")))
for path, old in zip(records, before, strict=True):
    check(f"{path.name} as before", path.exists() and path.read_bytes() == old)
pictures = [Image.open(p).convert("RGB") for p in sorted(out.glob("frame_*.png"))]
if pictures:
    width = 400
    height = pictures[0].height * width // pictures[0].width
    sheet = Image.new("RGB", (4 * width, (len(pictures) + 3) // 4 * height))
    for k, p in enumerate(pictures):
        sheet.paste(p.resize((width, height)), (k % 4 * width, k // 4 * height))
    sheet.save(out / "sheet.png")
    print(out / "sheet.png")
sys.exit(failed != 0)
