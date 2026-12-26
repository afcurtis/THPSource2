"""One trophy of each kind of rule earned in play, headless: .tools/venv/bin/python scripts/play/qs/trophy_kinds.py [CASE ...] [--import DIR]

Each case is one run on saves made up to lack one last deed, in build/play/qs/trophy-kinds/CASE/; what the seed proves is past play, what the case names must be
earned live and logged once. Cases:
    many      Hawk's line on the Hangar (trophies.py): the tenth 900, day 10, trick 10,000, the 45th different one, the tenth level, the thirteenth pro, after midnight,
              and with those the Skater platinum
    pair      Reynolds' two specials in one visit
    career    Arcade's CAREER on the Hangar, its goals given (OT_CAREER_TEST): a goal, the fifth tape, the fifth skater, the whole career
    contest2, contest1, contest3   Arcade's CAREER contests of THPS2, THPS1 and THPS3 (career_contests.py's seeds): a gold, the third gold
    held      Arcade's single session, closed on its results screen: the run is written as the screen is left
    gaps      Jamie Thomas put through School II's gaps by pokes of his place: the Leap of Faith, the 50th gap, four in a combo
    burnside  THPS1's Burnside, the Twinkie Transfer, the level's last gap
    island    THPS3's Skater Island, an imported gap by its id
    thps4     THPS4's College in its career (thps34/sweep4.py), the fliers
    ease      Private Carrera's second special of two, the first in another visit
    speed     the fifth level with a 100% speed run, the Hangar's under four minutes
    right, wrong   the last six of THPS1's 36 goals in a speed run with THPS1's moves, with THPS4's; the other set's trophy is not earned
    manual    the last ten of THPS2's 50 goals in a speed run with THPS2's moves
    small     zero stats: the 25th gap, School II's, landed
    zero      zero stats as the launcher sets them (Arcade, [Arcade] Stats and DeckPremium): a run, a combo (the fourth moveset's too), 25 bails; a first run with one stat at 1 marks no visit
    humble    zero stats in Arcade's CAREER, the Hangar's ten goals; the same with the deck bonus on earns nothing
    talent    zero stats in Marseille's contest: the third gold
    lip, pro  Kona's tombstone with the 50th lip trick, Tony Hawk's goal with the fifth of the pros': need RIDES and build/psx-assets/imported
About a minute a case (contests three). DIR: default build/thps4-import, which must have THPS3 and THPS4.
"""
from __future__ import annotations

import re
import shutil
import struct
import subprocess
import sys
from datetime import UTC, datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/moves"), str(ROOT / "scripts/play/thps34"), str(ROOT / "scripts/play/qs")]
from career_contests import GAMES
from career_contests import HEADER as CAREER_HEADER
from gap_save import path
from gaps4 import boxes, gap_rows
from goals4 import Level
from moves import PLAYER, placed, run
from tricks import ARROWS, BUTTON, FULL, JUMP, catalog, tables

from tony import standalone_warehouse as sw

OUT = ROOT / "build/play/qs/trophy-kinds"
DATA = ROOT / "build/assets/all-pkr/files/data"
TRICKS = ROOT / "build/psx-assets/imported"
RIDES = ROOT / "build/play/thps34/rides10.txt"   # sweep4.py's rides for an import with THPS4's tricks (untracked; commit message of PSXAssets A10)
IDS = re.findall(r'^\s+\{"(\w+\.\w+)", Set::', (ROOT / "src/launcher/trophy_table.hpp").read_text(), re.MULTILINE)


class Seed:
    """A stats.tsv and a highscores.tsv of made-up play"""

    def __init__(self) -> None:
        self.stats, self.scores, self.count = ["# THPSource2 stats v1"], ["# THPSource2 scores v1", "date\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\tsplits\tset\trules\tstats"], 0

    def visit(self, level: int, skater: int, day: int = 1, seconds: int = 70, counters: str = "tricks=1", tricks: tuple = (), records: tuple = ()) -> None:
        self.count += 1
        ident = 10**12 + self.count
        self.stats.append(f"visit\t{ident}\t2026-10-{day:02d} 12:00:{self.count % 60:02d}\tfree\t{level}\tL\t{skater}\tS\t0\t{seconds}.000\t{counters}")
        self.stats += [f"trick\t{ident}\t{name}\t{times}\t0\t0\t0" for name, times in tricks]
        self.stats += [f"record\t{ident}\t{key}\t1\t{text}" for key, text in records]

    def write(self, folder: Path) -> None:
        (folder / "stats.tsv").write_text("\n".join(self.stats) + "\n")
        (folder / "highscores.tsv").write_text("\n".join(self.scores) + "\n")


def folder_of(case: str) -> Path:
    folder = OUT / case
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    return folder


def files(folder: Path) -> dict[str, str]:
    return {"OPENTONY_SAVES_DIR": sw._wine_z_path(folder), "OT_STATS_FILE": sw._wine_z_path(folder / "stats.tsv"),
            "OT_SCORES_FILE": sw._wine_z_path(folder / "highscores.tsv"), "OT_TROPHIES": sw._wine_z_path(folder / "trophies.tsv")}


def quick(level: int, skater: int, **extra: str) -> dict[str, str]:
    return {"OT_QUICK_START": f"{level},{skater}", "OT_QUICK_MODE": "", **extra}


def skater_at(case: str, env: dict) -> tuple[int, int]:
    """The skater object's address on this boot (every run of the same start has the same heap) and the poll it is there"""
    text = run(f"kinds-{case}-a", 900, [], {**env, "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", text) if int(v, 16) != 0]
    if not live:
        raise SystemExit(f"{case}: no skater\n" + text[-2000:])
    return live[-1]


def verdict(case: str, folder: Path, text: str, wanted: list[str]) -> bool:
    (folder / "run.txt").write_text(text)
    log = [line.split("\t") for line in (folder / "trophies.tsv").read_text().splitlines()[1:]] if (folder / "trophies.tsv").exists() else []
    earned = re.findall(r"^trophies: earned (\S+)", text, re.MULTILINE)
    once = all([entry[2] for entry in log if entry[0] == name] == ["play"] for name in wanted)
    right = all(name in earned for name in wanted) and once
    print(f"{'ok  ' if right else 'FAIL'} {case}: {' '.join(wanted)}\n       earned: {' '.join(earned)}")
    if not right:
        print("\n".join("       " + line[:200] for line in text.splitlines() if re.search(r"^trophies:|FATAL|CRASH|options: stats", line)))
    return right


def specials(names: list[str], skater: int, at: int, air: int, place: str = "") -> tuple[list[dict], list[str], str]:
    """Specials and three flips landed as one line, as trophies.py's; `place`: put there first, at rest, in the air"""
    _, tricks = catalog(str(TRICKS))
    ordinary, special = tables()
    block, used = [0xFF] * 0x35, []
    for k, name in enumerate(names):
        combo = next(c for c, codes in enumerate(special) if c not in used and codes[-1] != 12 and {codes[0], codes[1]} != {1, 2})
        used.append(combo)
        block[0x2B + k], block[0x30 + k] = tricks[name][0], combo
    flips = ["kickflip", "heelflip", "impossible"]
    for slot, name in enumerate(flips, 6):
        block[slot] = tricks[name][0]
    keys, pokes = [{"poll": at, "key": JUMP, "hold": 6}], [f"{at - 2}:{skater + 0x2F70:08x}={FULL:#x}"]
    at += 16
    if place:
        keys = []
        pokes += placed(f"to:{place}", at, skater)
    pokes += [f"{poll}:{skater + 0x50:08x}=0x0" for poll in range(at, at + air)]
    at += 4
    for codes, wait in [(special[c], 80) for c in used] + [(ordinary[slot], 30) for slot in range(6, 6 + len(flips))]:
        *directions, button = codes
        for k, d in enumerate(directions):
            last = k + 1 == len(directions)
            keys += [{"poll": at, "key": code, "hold": 8 if last else 4} for code in ARROWS[d]]
            at += 4 if last else 8
        keys.append({"poll": at, "key": BUTTON[button], "hold": 8})
        at += wait
    return keys, pokes, bytes(block).hex()


def gap_places(trg: Path, psx: Path) -> dict[int, tuple]:
    """Gap id -> the box that opens it and the one that closes it (gap_save.py's, of any level)"""
    level, places, out = Level(trg), boxes(psx), {}
    for node in level.nodes:
        if node.node_type != 6:
            continue
        own = struct.unpack_from("<I", level.data, (node.offset + 4 + 2 * len(level.links(node.index)) + 3) & ~3)[0]
        for at in range(node.offset + 8, node.offset + node.size - 7, 2):
            if level.u16(at) == 0xC9:
                other, gap = struct.unpack_from("<IH", level.data, (at + 5) & ~3)
                if own in places and other in places:
                    out.setdefault(gap, (places[own][0], places[other][0]))
    return out


def sweeps(skater: int, at: int, pairs: list[tuple], up: float, rest: int, fall: int = 0, lead: int = 0) -> tuple[list[str], int]:
    """The skater put through each pair of boxes, in the air first; `rest` polls between two; `fall`: his speed down (a level trigger is not crossed without);
    `lead`: so many steps of 40 more before the first box, for a wide one (it opens as its side is crossed)"""
    pokes = []
    for pair in pairs:
        points = path(pair, up)
        step = [b - a for a, b in zip(*points[:2], strict=True)]
        points = [[a - k * d for a, d in zip(points[0], step, strict=True)] for k in range(lead, 0, -1)] + points
        held = [[points[0][0], points[0][1] - 3 * h, points[0][2]] for h in range(6)]
        pokes += placed(f"ride:{points[-1][0] - points[0][0]},{points[-1][2] - points[0][2]}", at, skater)
        for poll, point in enumerate(held + points, at):
            pokes += [f"{poll}:{skater + 8 + 4 * i:08x}={(v << 12) & 0xFFFFFFFF:#x}" for i, v in enumerate(point)]
            pokes.append(f"{poll}:{skater + 0x50:08x}={fall:#x}")
        at += len(held) + len(points)
        pokes.append(f"{at}:{skater + 0x50:08x}=0x0")   # (too fast a landing is a bail)
        at += rest
    return pokes, at


def many() -> bool:
    folder, seed = folder_of("many"), Seed()
    for level in range(1, 10):
        seed.visit(level, level, day=level)
    for skater in range(1, 13):
        seed.visit(1, skater, day=1)
    seed.visit(1, 0, day=1, seconds=50, counters="tricks=9977", tricks=(("{the 900}", 9), *((f"made up {k}", 1) for k in range(42))))
    seed.write(folder)
    wanted = ["sk.nine_hundred", "sk.regular", "sk.ten_thousand", "sk.vocabulary", "sk.roll_call", "sk.midnight", "sk.linked_up", "t2.road_trip", "sk.skater_platinum"]
    others = [i for i in IDS if i.startswith("sk.") and i not in wanted]
    (folder / "trophies.tsv").write_text("# THPSource2 trophies v1\n" + "".join(f"{i}\t2026-10-01 12:00:00\tpast\t0\t0\n" for i in others))
    hour = datetime.now(UTC).hour
    env = quick(0, 0, **files(folder), TZ=f"XXX{hour - 1}")   # one in the morning there
    skater, start = 0x054C4158, 420
    keys, pokes, block = specials(["the 900"], skater, start, 190)
    text = run("kinds-many", 1200, keys, {**env, "OT_QUICK_TRICKS": block, "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("many", folder, text, wanted)


def pair() -> bool:
    folder, seed = folder_of("pair"), Seed()
    seed.write(folder)
    env = quick(0, 9, **files(folder))
    start, skater = skater_at("pair", quick(0, 9))
    keys, pokes, block = specials(["triple heelflip", "hardflip late flip"], skater, start + 260, 290, "-1001,-700,-1000")
    text = run("kinds-pair", 1300, keys, {**env, "OT_QUICK_TRICKS": block, "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("pair", folder, text, ["sk.the_boss"])


def career() -> bool:
    folder, seed = folder_of("career"), Seed()
    for skater in range(1, 5):
        seed.visit(0, skater, records=(("goal", "9. 100% Goals and Cash"),))
    seed.write(folder)
    (folder / "arcade_career.tsv").write_text(CAREER_HEADER + "".join(f"0\t{level}\t1023\t0\t0\n" for level in (1, 3, 4, 6)))
    keys = [{"poll": 750, "key": "enter", "hold": 2}, {"poll": 1250, "key": "enter", "hold": 2}]   # (the page opens on the Hangar)
    text = run("kinds-career", 3500, keys, {**files(folder), "OT_ARCADE": "1", "OT_CAREER_TEST": "600:0x3ff"})
    return verdict("career", folder, text, ["t2.barrel_of_laughs", "t2.directors_cut", "t2.sick_note", "t2.team_rider", "t2.turning_pro"])


def contest(game: str, imported: Path) -> bool:
    case = "contest" + game[-1]
    folder, seed, g = folder_of(case), Seed(), GAMES[game]
    first = {"thps1": 17, "thps2": 2, "thps3": 25}[game]
    others = {"thps1": (20, 22), "thps2": (5, 7), "thps3": (28, 30)}[game]
    seed.write(folder)
    (folder / "arcade_career.tsv").write_text(CAREER_HEADER + g["seed"] + "".join(f"3\t{level}\t1024\t0\t0\n" for level in others))
    keys, poll = [{"poll": 750, "key": "enter", "hold": 2}], 850
    if g["page"]:
        keys.append({"poll": poll, "key": g["page"], "hold": 3})
        poll += 60
    for _ in range(g["downs"]):
        keys.append({"poll": poll, "key": "down", "hold": 2})
        poll += 40
    keys.append({"poll": poll + 60, "key": "enter", "hold": 2})
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(poll + 600, 15000, 300)]
    env = {**files(folder), "OT_ARCADE": "1", "OT_INITIALS": "TST", "OT_COMPETITION_TEST": "60000", "OT_IMPORT_DIR": sw._wine_z_path(imported)}
    text = run(f"kinds-{case}", 15000, keys, env)
    wanted = {2: ["t2.vive_la_planche", "t2.medal_detector"], 17: ["t1.windy_city", "t1.triple_crown"], 25: ["t3.carnival_king", "t3.podium_hog"]}[first]
    return verdict(case, folder, text, wanted)


def held() -> bool:
    folder, seed = folder_of("held"), Seed()
    seed.write(folder)
    keys = [{"poll": 760, "key": "down", "hold": 3}, {"poll": 775, "key": "down", "hold": 3}, {"poll": 790, "key": "down", "hold": 3}, {"poll": 820, "key": "enter", "hold": 3}, {"poll": 920, "key": "enter", "hold": 3}]
    boot = {"OT_ARCADE": "1", "OT_INITIALS": "TST"}
    text = run("kinds-held-a", 1800, keys, {**boot, "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", text) if int(v, 16) != 0]
    start, skater = live[-1]
    done = start + 3000
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(done + 1200, done + 3000, 150)]
    text = run("kinds-held", done + 3000, keys, {**files(folder), **boot, "OT_POKE_AT_POLL": f"{done}:{skater + 0x16C:08x}={60_000:#x}"})
    return verdict("held", folder, text, ["sk.on_the_board"])


def gaps() -> bool:
    folder, seed = folder_of("gaps"), Seed()
    names = re.findall(r'"((?:[^"\\]|\\.)*)"', re.search(r"kGapNames6\[\] = \{(.*?)\};", (ROOT / "src/launcher/gap_names.hpp").read_text()).group(1))
    more = re.findall(r'"((?:[^"\\]|\\.)*)"', re.search(r"kGapNames2\[\] = \{(.*?)\};", (ROOT / "src/launcher/gap_names.hpp").read_text()).group(1))
    seed.visit(6, 0, records=tuple(("gap", n.replace('\\"', '"')) for n in names))
    seed.visit(2, 0, records=tuple(("gap", n) for n in more[: 49 - len(names)]))
    seed.write(folder)
    start, skater = skater_at("gaps", quick(1, 12))
    school = gap_places(DATA / "SKSL2_T.TRG", DATA / "SKSL2.PSX")
    pokes, at = sweeps(skater, start + 60, [school[3302], school[3302], school[3302], school[3300]], 0.1, 0, 0x10000)
    text = run("kinds-gaps", at + 400, [], {**quick(1, 12), **files(folder), "OT_POKE_AT_POLL": ",".join(pokes), "OT_RESOLVER_WATCH": "00414c50"})
    return verdict("gaps", folder, text, ["sk.the_leap", "sk.mind_the_gap", "sk.connect_four"])


def small_gap() -> bool:
    folder, seed = folder_of("small"), Seed()
    names = re.findall(r'"((?:[^"\\]|\\.)*)"', re.search(r"kGapNames2\[\] = \{(.*?)\};", (ROOT / "src/launcher/gap_names.hpp").read_text()).group(1))
    seed.visit(2, 0, counters="tricks=1\tzero_stats=1", records=tuple(("gap", n) for n in names[:24]))
    seed.write(folder)
    boot = quick(1, 12)
    start, skater = skater_at("small", boot)
    school = gap_places(DATA / "SKSL2_T.TRG", DATA / "SKSL2.PSX")
    pokes, at = sweeps(skater, start + 60, [school[3302]], 0.1, 0, 0x10000)
    seen = run("kinds-small-b", start + 60, [], {**boot, "OT_WATCH_WORDS": ",".join(f"{skater + k:08x}" for k in (8, 12, 16))})
    home = [re.findall(rf"watch poll \d+: {skater + k:08x} \w+ -> (\w+)", seen)[-1] for k in (8, 12, 16)]
    x, y, z = (struct.unpack(">i", bytes.fromhex(word))[0] >> 12 for word in home)
    pokes += placed(f"to:{x},{y - 40},{z}", at, skater)   # the line ends on the flat where he began: at zero stats the roof's landing is a bail
    stats = 0x00568A6C + 12 * 0x104 + 0x38   # his record's ten stat bytes: a quick start does not take the launcher's (Arcade's) stats
    pokes += [f"{poll}:{stats + k:08x}=0x0" for poll in range(max(1, start - 6), start + 1) for k in (0, 4, 6)]
    text = run("kinds-small", at + 400, [], {**boot, **files(folder), "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("small", folder, text, ["sk.small_gap"])


def burnside() -> bool:
    folder, seed = folder_of("burnside"), Seed()
    names = re.findall(r'"((?:[^"\\]|\\.)*)"', re.search(r"kGapNames20\[\] = \{(.*?)\};", (ROOT / "src/launcher/gap_names.hpp").read_text()).group(1))
    seed.visit(20, 0, records=tuple(("gap", n) for n in names if "TWINKIE" not in n))
    seed.write(folder)
    text = (ROOT / "src/runtime/thps1_data.cpp").read_text()
    ident = next(int(i) for i, n in re.findall(r'\{0x\w+u, (\d+)u, \d+u, "([^"]*)"\}', text) if "TWINKIE" in n)
    boot = quick(6, 0, OT_LEVEL_SET="thps1")
    start, skater = skater_at("burnside", boot)
    place = gap_places(DATA / "SKBURN_T.TRG", DATA / "SKBURN.PSX")[ident]
    pokes, at = sweeps(skater, start + 200, [place] * 3, 0.7, 200, lead=12)
    text = run("kinds-burnside", at + 300, [], {**boot, **files(folder), "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("burnside", folder, text, ["t1.snack_run", "t1.local_knowledge"])


def island(imported: Path) -> bool:
    folder, seed = folder_of("island"), Seed()
    seed.write(folder)
    boot = quick(5, 0, OT_LEVEL_SET="thps3", OT_IMPORT_DIR=sw._wine_z_path(imported))
    start, skater = skater_at("island", boot)
    place = gap_places(imported / "THPS3/aaskil_t.trg", imported / "THPS3/aaskil.psx")[2204]
    print("       the gap:", gap_rows(imported / "THPS3/gaps.bin")[2204][:2], place)
    pokes, at = sweeps(skater, start + 60, [place] * 3, 0.9, 200)
    text = run("kinds-island", at + 300, [], {**boot, **files(folder), "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("island", folder, text, ["t3.island_hopper"])


def ease() -> bool:
    folder, seed = folder_of("ease"), Seed()
    seed.visit(0, 18, tricks=(("{ho ho handplant}", 1),))
    seed.write(folder)
    boot = quick(0, 18)
    start, skater = skater_at("ease", boot)
    keys, pokes, block = specials(["double splits"], skater, start + 260, 190, "-1001,-700,-1000")
    text = run("kinds-ease", 1200, keys, {**boot, **files(folder), "OT_QUICK_TRICKS": block, "OT_POKE_AT_POLL": ",".join(pokes)})
    return verdict("ease", folder, text, ["sk.at_ease"])


def speed() -> bool:
    folder, seed = folder_of("speed"), Seed()
    for level in (1, 3, 4, 6):
        seed.scores.append(f"2026-10-01 13:00:00\tspeedrun_cash\t{level}\tL\t0\tS\tAAA\t1000\t245466\t\t\t\t0:1000")
    seed.write(folder)
    text = run("kinds-speed", 1500, [], {**quick(0, 0), **files(folder), "OT_QUICK_MODE": "speedrun", "OT_SPEED_RUN_TEST": "60"})
    return verdict("speed", folder, text, ["t2.five_star", "t2.hangar_time"])


def thps4(case: str, level: int, row: int, imported: Path, wanted: list[str], seed: Seed) -> bool:
    folder = folder_of(case)
    seed.write(folder)
    command = [sys.executable, str(ROOT / "scripts/play/thps34/sweep4.py"), str(level), "--only", str(row), "--import", str(imported),
               *(["--rides", str(RIDES)] if RIDES.exists() else []), *(f"{k}={v}" for k, v in files(folder).items())]
    print("\n".join("       " + line for line in subprocess.run(command, capture_output=True, text=True, check=False).stdout.splitlines()[:2]))
    return verdict(case, folder, (ROOT / f"build/play/thps34/career4/goals{level}_{row}/run.txt").read_text(), wanted)


def settings(folder: Path, stats: str, bonus: int) -> dict[str, str]:
    """The launcher's settings file with Edit Stats' ten stats, the same for all twenty skaters, and the deck bonus"""
    file = folder / "THPSource2.ini"
    file.write_text(f"[Game]\r\nQuickSkater=0\r\nQuickLook=0\r\n[Arcade]\r\nStats={','.join([stats] * 20)}\r\nDeckPremium={','.join([str(bonus)] * 20)}\r\n")
    return {"OPENTONY_SETTINGS": sw._wine_z_path(file)}


def not_earned(folder: Path, names: list[str]) -> bool:
    file = folder / "trophies.tsv"
    got = [i for i in names if file.exists() and f"\n{i}\t" in file.read_text()]
    print(f"{'FAIL' if got else 'ok  '} not earned: {' '.join(names)}")
    return not got


def manual() -> bool:
    folder, seed = folder_of("manual"), Seed()
    for level in (1, 3, 4, 6):
        seed.visit(level, 0, records=tuple(("goal", f"{goal}. A goal") for goal in range(10)))
    seed.write(folder)
    env = {**quick(0, 0), **files(folder), "OT_MOVES": "thps2", "OT_QUICK_MODE": "speedrun", "OT_SPEED_RUN_TEST": "400", "OT_POKE_AT_POLL": "800:0055fd7c=0x3ff"}   # (the poke: moveset's)
    return verdict("manual", folder, run("kinds-manual", 1300, [], env), ["t2.manual_labour"])


def moveset(case: str, moves: str, wanted: str, other: str) -> bool:
    folder, seed = folder_of(case), Seed()
    for level in (15, 16, 18, 19, 21):
        for rules in (1, 4):
            seed.visit(level, 0, counters=f"tricks=1\trules={rules}", records=tuple(("goal", f"{goal}. A goal") for goal in range(6)))
    seed.write(folder)
    # the switch gives a speed run its goals in the career's record alone: the word that Career::give_goal sets with it is poked
    env = {**quick(0, 0), **files(folder), "OT_LEVEL_SET": "thps1", "OT_MOVES": moves, "OT_QUICK_MODE": "speedrun", "OT_SPEED_RUN_TEST": "400", "OT_POKE_AT_POLL": "800:0055fd7c=0x3f"}
    return all([verdict(case, folder, run(f"kinds-{case}", 1300, [], env), [wanted]), not_earned(folder, [other])])


def zero() -> bool:
    folder, seed = folder_of("zero"), Seed()
    for rules in (1, 3, 4):
        seed.visit(0, 0, counters=f"tricks=1\trules={rules}")
        seed.stats.append(f"record\t{10**12 + seed.count}\tbest_combo\t100000\t")
    keys = [{"poll": 760, "key": "down", "hold": 3}, {"poll": 775, "key": "down", "hold": 3}, {"poll": 790, "key": "down", "hold": 3}, {"poll": 820, "key": "enter", "hold": 3}, {"poll": 920, "key": "enter", "hold": 3}]
    boot = {"OT_ARCADE": "1", "OT_INITIALS": "TST"}
    seed.write(folder)
    text = run("kinds-zero-a", 1800, keys, {**files(folder), **boot, **settings(folder, "0000000001", 0), "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    (folder / "run-one.txt").write_text(text)
    unmarked = "zero_stats" not in (folder / "stats.tsv").read_text() and "stats 0 0 0 0 0 0 0 0 0 1, deck bonus off" in text
    print(f"{'ok  ' if unmarked else 'FAIL'} zero: one stat at 1, no visit marked")
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", text) if int(v, 16) != 0]
    start, skater = live[-1]
    done = start + 3000
    seed.write(folder)
    (folder / "trophies.tsv").unlink(missing_ok=True)
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(done + 1200, done + 3000, 150)]
    pokes = [f"{done}:{skater + 0x16C:08x}={200_000:#x}", f"{start + 400}:{skater + 0x174:08x}={(3 << 16) + 25:#x}", f"{start + 500}:{skater + 0x178:08x}={100_000:#x}"]
    text = run("kinds-zero", done + 3000, keys, {**files(folder), **boot, **settings(folder, "0000000000", 0), "OT_POKE_AT_POLL": ",".join(pokes)})
    rode = "stats 0 0 0 0 0 0 0 0 0 0, deck bonus off" in text and "zero_stats=1" in (folder / "stats.tsv").read_text()
    return all([verdict("zero", folder, text, ["sk.gravity_wins", "sk.zero_hero", "sk.time_traveller", "sk.bare_minimum", "sk.something_from_nothing"]), rode, unmarked])


def humble() -> bool:
    right = []
    for case, bonus in (("humble", 0), ("humble-deck", 1)):
        folder, seed = folder_of(case), Seed()
        seed.write(folder)
        keys = [{"poll": 750, "key": "enter", "hold": 2}, {"poll": 1250, "key": "enter", "hold": 2}]   # (the page opens on the Hangar)
        text = run(f"kinds-{case}", 3500, keys, {**files(folder), "OT_ARCADE": "1", "OT_CAREER_TEST": "600:0x3ff", **settings(folder, "0000000000", bonus)})
        right.append(verdict(case, folder, text, ["t2.barrel_of_laughs", *([] if bonus else ["t2.humble_beginnings"])]))
        right.append(not_earned(folder, ["t2.humble_beginnings"]) if bonus else "zero_stats=1" in (folder / "stats.tsv").read_text())
    return all(right)


def talent() -> bool:
    folder, seed = folder_of("talent"), Seed()
    for level in (5, 7):
        seed.scores.append(f"2026-10-01 13:00:00\tcompetition\t{level}\tL\t0\tS\tAAA\t60000\t\t950\tgold\t\t\t\t\tzero")
    seed.write(folder)
    (folder / "arcade_career.tsv").write_text(CAREER_HEADER + GAMES["thps2"]["seed"])
    keys, poll = [{"poll": 750, "key": "enter", "hold": 2}], 850
    for _ in range(GAMES["thps2"]["downs"]):
        keys.append({"poll": poll, "key": "down", "hold": 2})
        poll += 40
    keys.append({"poll": poll + 60, "key": "enter", "hold": 2})
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(poll + 600, 15000, 300)]
    text = run("kinds-talent", 15000, keys, {**files(folder), "OT_ARCADE": "1", "OT_INITIALS": "TST", "OT_COMPETITION_TEST": "60000", **settings(folder, "0000000000", 0)})
    return verdict("talent", folder, text, ["t2.natural_talent"])   # (the seed's golds are the medal: past play)


def fliers(imported: Path) -> bool:
    return thps4("thps4", 0, 3, imported, ["t4.party_planner"], Seed())


def lip() -> bool:
    seed = Seed()
    seed.visit(0, 0, tricks=(("nosestall", 49),))
    return thps4("lip", 5, 3, TRICKS, ["t4.rest_in_pieces", "sk.lip_service"], seed)


def pro() -> bool:
    seed = Seed()
    for level, row in ((32, 20), (33, 19), (33, 20), (34, 20)):
        seed.visit(level, 1, records=(("goal", f"{row}. A pro's"),))
    return thps4("pro", 0, 21, TRICKS, ["t4.birdmans_favour", "t4.friends_in_high_places"], seed)


def main() -> int:
    args, imported = sys.argv[1:], ROOT / "build/thps4-import"
    if "--import" in args:
        at = args.index("--import")
        imported = Path(args[at + 1]).resolve()
        del args[at : at + 2]
    cases = {"many": many, "pair": pair, "career": career, "contest2": lambda: contest("thps2", imported), "contest1": lambda: contest("thps1", imported),
             "contest3": lambda: contest("thps3", imported), "held": held, "gaps": gaps, "small": small_gap, "manual": manual, "burnside": burnside, "island": lambda: island(imported), "thps4": lambda: fliers(imported),
             "ease": ease, "speed": speed, "right": lambda: moveset("right", "thps1", "t1.no_manual", "t1.back_to_the_future"),
             "wrong": lambda: moveset("wrong", "thps4", "t1.back_to_the_future", "t1.no_manual"), "zero": zero, "humble": humble, "talent": talent, "lip": lip, "pro": pro}
    if any(a not in cases for a in args):
        print(__doc__)
        return 2
    failed = [name for name in args or cases if not cases[name]()]
    print("FAILED: " + " ".join(failed) if failed else "all ok")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
