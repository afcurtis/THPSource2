"""Traffic into the standing golf cart, headless: python scripts/play/qs/kart_hit.py [CASE ...] [--shots]

`taxi`: New York's, met on its road; `school`: School II's own cart, on its path. The cart waits there (OT_RIDE_AT), is hit, and drives on 5 s later. Prints each hit (`ride hit:`), how high and
far it went, the turn it made, its time in the air, and the drive after. --shots: a sheet of the first flight. Runs: build/play/qs/kart-hit-CASE/."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
CASES = {"taxi": (3, "-60770,-90,25000,0"), "school": (1, "2800,900,19500,90")}


def show(case: str, shots: bool) -> bool:
    level, place = CASES[case]
    command = [sys.executable, "scripts/play/qs/kart.py", f"hit-{case}", str(level), "2400", "--every", "99999", f"OT_RIDE_AT={place}", "OT_RIDE_TRACE=1"]
    run = ROOT / f"build/play/qs/kart-hit-{case}/run.txt"

    def rows() -> tuple[list[str], int]:
        subprocess.run(command, cwd=ROOT, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        lines = [line for line in run.read_text(errors="replace").splitlines() if line.startswith(("ride: ", "ride hit"))]
        return lines, next((k for k, line in enumerate(lines) if line.startswith("ride hit")), -1)

    lines, first = rows()
    if first < 0:
        print(f"FAIL {case}: never hit")
        return False
    frame = int(re.match(r"ride: (\d+)", lines[first + 1]).group(1))
    command.insert(5, f"{60 + frame + 210}:gas:1")   # (a frame of the trace is a poll)
    if shots:
        command[5:5] = ["--shots", f"{frame - 4}:{frame + 62}:6"]
    lines, first = rows()
    poses, hits = [], [line for line in lines if line.startswith("ride hit")]
    for line in lines[first - 1:]:
        if m := re.match(r"ride: (\d+) at (\S+) (\S+) (\S+) mph (\S+) .* front (\S+) (\S+) (\S+) up (\S+) wheels (\d) .* air (\S+) right (\d+) rescue (\d+)", line):
            poses.append([float(v) for v in m.groups()])
    start = poses[0]
    flight = poses[1:151]
    far = max(((p[1] - start[1]) ** 2 + (p[3] - start[3]) ** 2) ** 0.5 for p in flight)
    rest = poses[205] if len(poses) > 205 else poses[-1]
    after = poses[206:]
    print("\n".join(hits[:6]))
    print(f"{case}: {len(hits)} hits; {start[2] - min(p[2] for p in flight):.0f} up, {far:.0f} away within 5 s, least up {min(p[8] for p in flight):.2f}, air {max(p[10] for p in flight):.2f} s, "
          f"{sum(p[9] == 0 for p in flight) / 30:.1f} s off its wheels; then up {rest[8]:.2f}, rightings {rest[11]:.0f}, rescues {rest[12]:.0f}; driving on, at most {max((p[4] for p in after), default=0):.0f} mph")
    return max((p[4] for p in after), default=0) > 10


if __name__ == "__main__":
    asked = [a for a in sys.argv[1:] if not a.startswith("--")] or list(CASES)
    results = [show(case, "--shots" in sys.argv) for case in asked]   # (all run, also after a failure)
    sys.exit(0 if all(results) else 1)
