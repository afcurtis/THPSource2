"""Arcade COMPETITION's ladder headless: python scripts/play/qs/arcade_competition.py NAME [SCORE] [DELIVERIES] [--keep] [--sound] [VAR=value ...]

OT_ARCADE=1 boots the home (cursor on CAREER); Down, Enter: COMPETITION's list, its cursor on the furthest open level; Enter plays it, then Enter every 300 polls
through the rules, the heats, the judges, the standings and the results. SCORE is OT_COMPETITION_TEST (each heat's trick score, default 60000: gold on the
first level). Without --keep the run starts with no arcade_competition.tsv and a score file holding one old competition row (the ladder's first run moves it
aside); with --keep the last run's files are kept (the next level). Writes build/play/qs/NAME/run.txt, highscores.tsv, arcade_competition.tsv and prints the
challenge:, scores: and crowd lines. --sound: the video and SDL's dummy audio on, with OT_AUDIO_LOG (without them no sound loads headless: every sound reads
"unloaded"); the log's play lines for the crowd's sounds (44 its loop) are printed."""
import os
import sys
from pathlib import Path

os.makedirs(os.path.expanduser("~/THPSource2/build/play/qs"), exist_ok=True)  # outputs stay in build/

sys.path.insert(0, os.path.expanduser("~/THPSource2"))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

sb.set_arch(os.environ.get("OT_ARCH", "64"))
args = [a for a in sys.argv[1:] if not a.startswith("--") and "=" not in a]
extra = dict(a.split("=", 1) for a in sys.argv[1:] if "=" in a and not a.startswith("--"))
keep = "--keep" in sys.argv
name = args[0]
score = args[1] if len(args) > 1 else "60000"
deliveries = int(args[2]) if len(args) > 2 else 18000
out = Path(os.path.expanduser("~/THPSource2/build/play/qs")) / name
out.mkdir(parents=True, exist_ok=True)
scores = out / "highscores.tsv"
if not keep:
    for f in ("arcade_competition.tsv", "highscores_competition_before_ladder.tsv"):
        (out / f).unlink(missing_ok=True)
    scores.write_text("# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\n"
                      "2026-12-01 10:00:00\tcompetition\t4\tVenice Beach\t0\tTony Hawk\tTST\t165204\t\t1660\tbronze\n"
                      "2026-12-01 10:05:00\tsingle\t3\tNY City\t0\tTony Hawk\tTST\t12345\n")
keys = [{"poll": 750, "key": "down", "hold": 2}, {"poll": 800, "key": "enter", "hold": 2}, {"poll": 900, "key": "enter", "hold": 2}]
for p in range(1400, 200000, 300):
    keys.append({"poll": p, "key": "enter", "hold": 2})
env = {"OT_ARCADE": "1", "OT_SCORES_FILE": sw._wine_z_path(scores), "OT_INITIALS": "TST", "OT_COMPETITION_TEST": score}
if "--sound" in sys.argv:
    env.update({"OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64" if sb.ARCH == 64 else "x86").parent) + "\\", "OT_AUDIO": "dummy", "OT_AUDIO_LOG": "1"})
env.update(extra)
document = {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}
finished, text = sb.run_standalone(f"ac-{name}", document, extra=env)
(out / "run.txt").write_text(text)
for line in text.splitlines():
    if line.startswith(("challenge:", "scores:", "CRASH")) or "quick start" in line or "FATAL" in line or "crowd" in line.lower():
        print(line[:300])
print(f"finished={finished} stop={sw.fatal_line(text)[:300]}")
for f in ("arcade_competition.tsv", "highscores.tsv", "highscores_competition_before_ladder.tsv"):
    if (out / f).exists():
        print(f"--- {f}\n" + (out / f).read_text())
