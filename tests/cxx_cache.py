"""A compile cache for the test tools that pytest builds with g++ (the replay binaries of the `*_layer`, screen and object tests).

Each test module used to build its tool in one `g++ -O1 a.cpp b.cpp ... -o tool` call: every source compiled again by every module that lists it
(the render, core, math and m3d files are in most of them) and by every xdist worker that runs one of the module's tests (a module-scoped fixture
is per worker). Most of `pytest`'s time was those builds.

`run(argv)` takes the same argv and returns a `subprocess.CompletedProcess`, but compiles each source on its own into an object file kept in
`build/pytest-cxx/`, and links from those. An object is reused while its source, flags, compiler and every header its last compile read (`-MMD`)
are byte for byte the same, as ccache's direct mode does; workers share the cache through file locks, so one source compiles once per run, and not
at all when it did not change since the last run. Deleting `build/pytest-cxx/` is always safe.
"""

from __future__ import annotations

import fcntl
import hashlib
import json
import os
import re
import shutil
import subprocess
from collections.abc import Sequence
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CACHE = Path(os.environ.get("OPENTONY_PYTEST_CXX_CACHE", ROOT / "build/pytest-cxx"))
SOURCE_SUFFIXES = (".cpp", ".cc", ".cxx", ".c")
LINK_ONLY_PREFIXES = ("-l", "-L", "-Wl,")
KART_ABSENT = str(ROOT / "tests/kart_absent.cpp")   # for the tools whose runtime sources name the golf cart, which no replayed call has
GAP_GATES_ABSENT = str(ROOT / "tests/gap_gates_absent.cpp")   # likewise Gap Attack's gates, for the tools with front_display.cpp

_file_hashes: dict[tuple[str, int, int], str] = {}


def _sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _file_sha(path: str) -> str | None:
    try:
        stat = os.stat(path)
    except OSError:
        return None
    key = (path, stat.st_mtime_ns, stat.st_size)
    if key not in _file_hashes:
        _file_hashes[key] = _sha(Path(path).read_bytes())
    return _file_hashes[key]


def _compiler_id(compiler: str) -> str:
    real = os.path.realpath(shutil.which(compiler) or compiler)
    stat = os.stat(real)
    return f"{real}:{stat.st_mtime_ns}:{stat.st_size}"


@contextmanager
def _locked(path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path.with_suffix(".lock"), "w") as handle:
        fcntl.flock(handle, fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(handle, fcntl.LOCK_UN)


def _depfile_paths(text: str, cwd: Path) -> list[str]:
    """The prerequisites of a gcc depfile (`obj: a.cpp b.hpp \\` lines; a space in a path is `\\ `)."""

    body = text.replace("\\\n", " ").split(": ", 1)[1] if ": " in text else ""
    words = (word.replace("\\ ", " ") for word in re.split(r"(?<!\\)\s+", body) if word)
    return [str((cwd / word).resolve()) for word in words]


def _manifest_valid(manifest: Path, obj: Path) -> dict | None:
    try:
        data = json.loads(manifest.read_text())
    except (OSError, ValueError):
        return None
    if not obj.exists():
        return None
    for path, digest in data["deps"].items():
        if _file_sha(path) != digest:
            return None
    return data


def _compile(compiler: str, cid: str, flags: list[str], source: str, cwd: Path) -> tuple[str | None, str]:
    """The object file of `source` (its path in the cache) and the compiler's messages; None when it did not compile."""

    source_sha = _file_sha(source)
    key = _sha(json.dumps([cid, flags, source, source_sha]).encode())
    entry = CACHE / "obj" / key[:2] / key
    obj, manifest = entry.with_suffix(".o"), entry.with_suffix(".json")
    with _locked(entry):
        if _manifest_valid(manifest, obj) is not None:
            return str(obj), ""
        tmp_obj, tmp_dep = entry.with_suffix(f".{os.getpid()}.o"), entry.with_suffix(f".{os.getpid()}.d")
        run = subprocess.run([compiler, *flags, "-c", source, "-o", str(tmp_obj), "-MMD", "-MF", str(tmp_dep)], cwd=cwd,
                             capture_output=True, text=True, check=False)
        if run.returncode != 0:
            tmp_obj.unlink(missing_ok=True)
            tmp_dep.unlink(missing_ok=True)
            return None, run.stdout + run.stderr
        deps = {path: _file_sha(path) for path in _depfile_paths(tmp_dep.read_text(), cwd)}
        deps[source] = source_sha
        tmp_dep.unlink(missing_ok=True)
        os.replace(tmp_obj, obj)
        manifest.write_text(json.dumps({"source": source, "deps": deps, "object": _sha(obj.read_bytes())}))
        return str(obj), run.stdout + run.stderr


def _jobs() -> int:
    workers = int(os.environ.get("PYTEST_XDIST_WORKER_COUNT", "1") or 1)
    return max(1, (os.cpu_count() or 2) // max(1, workers))


def run(argv: Sequence[str], *, cwd: str | Path | None = None, **_ignored) -> subprocess.CompletedProcess:
    """`subprocess.run(argv, capture_output=True, text=True)` for a `g++ FLAGS SOURCES -o OUT` command, through the cache."""

    argv = [str(arg) for arg in argv]
    compiler, rest = argv[0], argv[1:]
    cwd = Path(cwd or ROOT)
    output, sources, flags, link_flags = None, [], [], []
    index = 0
    while index < len(rest):
        arg = rest[index]
        if arg == "-o":
            output = rest[index + 1]
            index += 2
            continue
        if arg in ("-I", "-D", "-include", "-isystem"):
            flags += [arg, str((cwd / rest[index + 1]).resolve()) if arg in ("-I", "-isystem") else rest[index + 1]]
            index += 2
            continue
        if not arg.startswith("-") and arg.endswith(SOURCE_SUFFIXES):
            sources.append(str((cwd / arg).resolve()))
        elif arg.startswith(LINK_ONLY_PREFIXES):
            link_flags.append(arg)
        else:
            flags.append(arg)
        index += 1
    if output is None or not sources:
        return subprocess.run(argv, cwd=cwd, capture_output=True, text=True, check=False)

    cid = _compiler_id(compiler)
    with ThreadPoolExecutor(max_workers=min(_jobs(), len(sources))) as pool:
        results = list(pool.map(lambda source: _compile(compiler, cid, flags, source, cwd), sources))
    messages = "".join(text for _, text in results)
    if any(obj is None for obj, _ in results):
        return subprocess.CompletedProcess(argv, 1, "", messages)

    objects = [obj for obj, _ in results]
    object_shas = [json.loads(Path(obj).with_suffix(".json").read_text())["object"] for obj in objects]
    key = _sha(json.dumps([cid, flags, link_flags, object_shas]).encode())
    binary = CACHE / "bin" / key[:2] / key / Path(output).name
    with _locked(binary.parent):
        if not binary.exists():
            binary.parent.mkdir(parents=True, exist_ok=True)
            tmp =binary.with_name(f"{binary.name}.{os.getpid()}")
            link = subprocess.run([compiler, *flags, *objects, *link_flags, "-o", str(tmp)], cwd=cwd, capture_output=True, text=True,
                                  check=False)
            if link.returncode != 0:
                tmp.unlink(missing_ok=True)
                return subprocess.CompletedProcess(argv, link.returncode, link.stdout, messages + link.stderr)
            os.replace(tmp, binary)
    target = cwd / output
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    try:
        os.link(binary, target)
    except OSError:
        shutil.copy2(binary, target)
    return subprocess.CompletedProcess(argv, 0, "", messages)


def work_dir(name: str) -> Path:
    """A fixed folder for a test's generated sources: a source in a fresh `tmp_path` never hits the cache, because its path is part of the key."""

    path = CACHE / "work" / name
    path.mkdir(parents=True, exist_ok=True)
    return path


def write(path: Path, text: str) -> Path:
    """Writes `text` to `path` unless it is already that text, atomically: xdist workers may write the same generated source at once."""

    if not path.exists() or path.read_text(encoding="utf-8") != text:
        partial = path.with_name(f"{path.name}.{os.getpid()}")
        partial.write_text(text, encoding="utf-8")
        os.replace(partial, path)
    return path
