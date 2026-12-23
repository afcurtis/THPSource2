"""Arcade CAREER's contests headless (plans ClassicCareer.md C3): python scripts/play/qs/career_contests.py [thps2|thps1|thps3 ...] [SCORE] [--imported DIR]

Each game's run starts from a seeded arcade_career.tsv (skater 0) with its first contest just opened: THPS2 The Hangar whole and School II's High and Pro
($3,050: Marseille needs $3,000), THPS1 Warehouse's five tapes and School's three (8: Skatepark Chicago), THPS3 Foundry's ten goals and Los Angeles' three
(13: Rio needs 10; needs an import with the contests' judges, default build/play/c3/imported, made by launcher_core_test with OPENTONY_PS1_KEEP). OT_ARCADE=1
boots the home on CAREER; Enter opens it (THPS2's page), Left or Right to the game's page, Down to the contest, Enter plays it, then Enter every 300 polls
through the rules, the heats, the judges, the standings and the results. SCORE is OT_COMPETITION_TEST (each heat's trick score, default 60000: gold on all
three). Checks the CAREER lines, the contest's set-up (the row's own judges, no ladder), the medal kept and paid, the level it opens, the results lines and
the file. Outputs in build/play/qs/career-contest-GAME/."""
from __future__ import annotations

import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

sb.set_arch(os.environ.get("OT_ARCH", "64"))

HEADER = "# THPSource2 arcade career v2\nskater\tlevel\tgoals\tcash0\tcash1\n"
GAMES = {
    # seed lines, the page key, Downs to the contest, the contest's id, what the checks expect
    "thps2": {"seed": "0\t0\t1023\t255\t0\n0\t1\t3\t0\t0\n", "page": None, "downs": 1, "id": 2,
              "expect": ["mode 4, level 1: GOALS 2 OF 10   NEXT: NY CITY, A MEDAL, TOTAL  GOALS 12 OF 50  GOLD 0 OF 3   $3,050", "mode 4, level 2: NO MEDAL   NEXT: NY CITY, A MEDAL",
                         "career: a CAREER contest on level 2 (best medal 0)", "career: contest 2, medal 3, best 3, cash +7000 (10050 the game's), opens 3",
                         "CAREER  MARSEILLE", "NEW BEST MEDAL  GOLD  +$7,000 | NEXT LEVEL OPEN  NY CITY"]},
    "thps1": {"seed": "0\t14\t31\t0\t0\n0\t15\t7\t0\t0\n", "page": "left", "downs": 3, "id": 17,
              "expect": ["mode 4, level 17: NO MEDAL   NEXT: DOWNTOWN, A MEDAL", "career: a CAREER contest on level 17 (best medal 0)",
                         "career: contest 17, medal 3, best 3, cash +0", "opens 18", "NEW BEST MEDAL  GOLD | NEXT LEVEL OPEN  DOWNTOWN"]},
    "thps3": {"seed": "0\t23\t1023\t0\t0\n0\t24\t7\t0\t0\n", "page": "right", "downs": 1, "id": 25,
              "expect": ["career: THPS3's levels are in, $99,500 in all", "mode 4, level 25: NO MEDAL   NEXT: SUBURBIA, A MEDAL",
                         "career: a CAREER contest on level 25 (best medal 0)", "career: contest 25, medal 3, best 3, cash +30000", "opens 26",
                         "NEW BEST MEDAL  GOLD  +$30,000 | NEXT LEVEL OPEN  SUBURBIA"]},
}


def main() -> int:
    argv = sys.argv[1:]
    imported = ROOT / "build/play/c3/imported"
    if "--imported" in argv:
        at = argv.index("--imported")
        imported = Path(argv[at + 1])
        del argv[at:at + 2]
    games = [a for a in argv if a in GAMES] or list(GAMES)
    numbers = [a for a in argv if a.isdigit()]
    score = numbers[0] if numbers else "60000"
    failed = []
    for game in games:
        g = GAMES[game]
        out = ROOT / "build/play/qs" / f"career-contest-{game}"
        out.mkdir(parents=True, exist_ok=True)
        for f in out.glob("*.tsv"):
            f.unlink()
        (out / "arcade_career.tsv").write_text(HEADER + g["seed"])
        keys = [{"poll": 750, "key": "enter", "hold": 2}]
        poll = 850
        if g["page"]:
            keys.append({"poll": poll, "key": g["page"], "hold": 3})
            poll += 60
        for _ in range(g["downs"]):
            keys.append({"poll": poll, "key": "down", "hold": 2})
            poll += 40
        keys.append({"poll": poll + 60, "key": "enter", "hold": 2})
        for p in range(poll + 600, 200000, 300):
            keys.append({"poll": p, "key": "enter", "hold": 2})
        env = {"OT_ARCADE": "1", "OT_SCORES_FILE": sw._wine_z_path(out / "highscores.tsv"), "OT_INITIALS": "TST", "OT_COMPETITION_TEST": score,
               "OT_IMPORT_DIR": sw._wine_z_path(imported)}
        document = {"name": f"cc-{game}", "deliveries": 30000, "every": 2, "keys": keys, "masks": []}
        finished, text = sb.run_standalone(f"cc-{game}", document, extra=env)
        (out / "run.txt").write_text(text)
        for line in text.splitlines():
            if line.startswith(("challenge: career", "challenge: competition", "scores: arcade")) or "FATAL" in line or "CRASH" in line:
                print(line[:260])
        for want in g["expect"]:
            good = want in text
            print(("ok   " if good else "FAIL ") + want)
            if not good:
                failed.append(f"{game}: {want}")
        progress = (out / "arcade_career.tsv").read_text()
        medal_line = f"\n0\t{g['id']}\t1024\t0\t0\n"
        good = medal_line in "\n" + progress
        print(("ok   " if good else "FAIL ") + f"the file keeps {g['id']}'s gold (goal word 1024)")
        if not good:
            failed.append(f"{game}: file")
        print(f"finished={finished} stop={sw.fatal_line(text)[:200]}")
    print("FAILED: " + "; ".join(failed) if failed else "all ok")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
