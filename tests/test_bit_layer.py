"""Phase 4.15d: the transient-bit effects (the bit lists and classes, the sparks and animated bits, the polylines and lines, Bit_Display, the dust and logos, the shatter and its effect object, and the
cheat codes) against the retail forced-call fixtures (re/evidence/fixtures/bit-calls-*.txt)."""

import shutil
import subprocess
from pathlib import Path

import cxx_cache
import pytest
import yaml

ROOT = Path(__file__).resolve().parents[1]
FIXTURE_DIR = ROOT / "re/evidence/fixtures"

MATH = ["src/runtime/math_gte.cpp", "src/runtime/math_fixed.cpp", "src/runtime/math_psx.cpp", "src/runtime/collision_cache.cpp"]
CORE = ["src/runtime/core_utils.cpp", "src/runtime/core_main.cpp", "src/runtime/core_init.cpp", "src/runtime/core_display.cpp", "src/runtime/core_pkr.cpp"]
M3D = sorted(f"src/runtime/{path.name}" for path in (ROOT / "src/runtime").glob("m3d_*.cpp") if not path.name.endswith("_test.cpp"))
BIT = ["src/runtime/bit_core.cpp", "src/runtime/bit_glow.cpp", "src/runtime/bit_spark.cpp", "src/runtime/bit_misc.cpp", "src/runtime/bit_dust.cpp", "src/runtime/bit_shatter.cpp",
       "src/runtime/bit_cheat.cpp", "src/runtime/bit_display.cpp"]
TEST = "src/runtime/bit_retail_calls_test.cpp"
SLICES = ["bit-lists-and-base", "bit-simple-classes", "bit-polygons-chunks-glow", "bit-sparks-and-animated", "bit-sweeps-and-lines", "bit-display", "dust-and-logos", "shatter-and-emitter",
          "cheat-codes"]
MIN_CASES = 5000


@pytest.fixture(scope="module")
def tool(tmp_path_factory):
    compiler = shutil.which("g++")
    if compiler is None:
        pytest.skip("g++ is not installed")
    binary = tmp_path_factory.mktemp("bit_replay") / "opentony_bit_retail_calls_test"
    build = cxx_cache.run(
        [compiler, "-std=c++20", "-O1", "-I", str(ROOT / "src/runtime"), *[str(ROOT / source) for source in [TEST, *BIT, *CORE, *MATH, *M3D]], cxx_cache.KART_ABSENT, "-o", str(binary)],
        cwd=ROOT, capture_output=True, text=True, check=False,
    )
    assert build.returncode == 0, build.stderr
    return binary


def _fixtures():
    return sorted(FIXTURE_DIR.glob("bit-calls-*.txt"))


def test_fixtures_are_present():
    assert _fixtures(), "no bit fixtures in re/evidence/fixtures"


def test_native_layer_matches_every_retail_call(tool):
    run = subprocess.run([str(tool), *map(str, _fixtures())], capture_output=True, text=True, check=False)
    assert run.returncode == 0, run.stdout + run.stderr
    first = run.stdout.splitlines()[0]
    replayed = int(first.split(":")[1].split()[0])
    assert replayed >= MIN_CASES // 10, first


def test_every_replayed_function_carries_a_curated_name():
    names = {entry["address"]: entry["name"] for entry in yaml.safe_load((ROOT / "re/symbols/functions.yml").read_text())["functions"]}
    for fixture in _fixtures():
        for line in fixture.read_text().splitlines():
            if line.startswith("C "):
                fields = dict(token.split("=", 1) for token in line.split()[1:] if "=" in token)
                assert names[int(fields["fn"], 16)] == fields["name"], (fixture.name, fields["fn"])


def _break(tool, tmp_path, marker, edit, needs=""):
    """Replays every fixture with the first case line that carries `marker` (and `needs`) rewritten by `edit`; the replay must fail."""
    for source in _fixtures():
        lines = source.read_text().splitlines()
        for index, line in enumerate(lines):
            if line.startswith("C ") and marker in line and needs in line:
                lines[index] = edit(line)
                broken = tmp_path / source.name
                broken.write_text("\n".join(lines) + "\n")
                run = subprocess.run([str(tool), str(broken)], capture_output=True, text=True, check=False)
                assert run.returncode != 0
                return True
    return False


def test_replay_has_teeth_on_a_return_value(tool, tmp_path):
    def edit(line):
        head, tail = line.split(" ret=", 1)
        value, rest = tail.split(" ", 1)
        return head + " ret=" + format((int(value, 16) + 1) & 0xFFFF, "x") + " " + rest

    assert _break(tool, tmp_path, "name=Camera_Rand ", edit)


def test_replay_has_teeth_on_a_written_byte(tool, tmp_path):
    def edit(line):
        head, writes = line.split("writes=", 1)
        digits, rest = writes.split(";", 1) if ";" in writes else (writes.split(" ", 1)[0], " " + writes.split(" ", 1)[1])
        address, data = digits.split("=", 1)
        flipped = ("0" if data[0] != "0" else "1") + data[1:]
        return head + "writes=" + address + "=" + flipped + ((";" + rest) if not rest.startswith(" ") else rest)

    assert _break(tool, tmp_path, "name=CBit_SetPos ", edit, needs="writes=")


def test_replay_has_teeth_on_a_service_call(tool, tmp_path):
    def edit(line):
        head, tail = line.split(" calls=", 1)
        calls, rest = tail.split(" values=", 1)
        first, _, others = calls.partition(";")
        call_name, _, args = first.partition(",")
        number, _, more = args.rpartition(",") if "," in args else ("", "", args)
        last = more if more else number
        bumped = format(int(last, 16) + 1, "x")
        new_args = (number + "," + bumped) if number else bumped
        return head + " calls=" + call_name + "," + new_args + (";" + others if others else "") + " values=" + rest

    assert _break(tool, tmp_path, "name=Bit_Init ", edit, needs="calls=engine_004b3680,")


def test_every_slice_is_complete_with_no_open_questions():
    for sid in SLICES:
        slice_ = yaml.safe_load((ROOT / "re/slices" / f"{sid}.yml").read_text())
        assert slice_["status"] == "complete", sid
        assert slice_["open_questions"] == [], sid
