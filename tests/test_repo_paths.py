"""Paths named in tracked files exist (added 2026-12-09, after a sweep found docs, comments and probes naming scripts and build folders that were gone).

* A `scripts/...`, `tests/...` or `re/<folder>/...` path in any tracked text file is a tracked file or folder, a prefix of one (a `grep` pattern), or
  gitignored (the retail fixtures, `re/evidence/fixtures/README.md`). Globs, brace lists and placeholders (`NAME`, `<x>`) are not checked; `re/<name>`
  without a folder of that name is a branch.
* No `build/<code>/` path has a digit in its code: those were milestone scratch folders (`build/p45/`, `build/m10/`), deleted with the milestone.
  `build/vc6/` and the release folders (`build/win64-smoke/`) are real; a lost scratch file is named in words ("Phase 4.11's scratch `fn.py` is lost").
"""

from __future__ import annotations

import bisect
import functools
import re
import subprocess

from tony.common import ROOT

PATH = re.compile(r"(?<![\w.~$@-])((?:scripts|re|tests)/[\w./*{}<>-]*[\w*}>])")
BUILD_CODE = re.compile(r"(?<![\w.~$-])build/([\w.-]*\d[\w.-]*)/")
BUILD_EXEMPT = re.compile(r"vc6|win(32|64)[\w-]*")
PLACEHOLDER = re.compile(r"(?<![A-Z])(NAME|ID|SEED|TAG|LEVEL|X|N)(?![A-Z])")
SKIP_SUFFIXES = (".bin", ".png", ".bmp", ".img", ".dll", ".exe", ".lib", ".obj", ".ico", ".ttf", ".gz", ".zip", ".wav", ".pdf")
# (file, path): a path that is meant not to exist
ALLOWED = {
    ("src/hooks/kits/standalone_spike.cpp", "re/config/no"),     # a guest path the spike opens to see a missing file refused
    ("tests/test_gates.py", "tests/test_extra.py"),               # written into a tmp_path
    ("tests/test_git_hooks.py", "re/evidence/fixtures/x.json"),   # a new fixture the pre-commit hook must refuse, staged in a scratch repository
}


@functools.cache
def _tracked() -> list[str]:
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True, capture_output=True, text=True).stdout
    return [name for name in out.split("\0") if name]


@functools.cache
def _texts() -> list[tuple[str, str]]:
    texts = []
    for name in _tracked():
        if name.startswith("re/evidence/fixtures/") or name.endswith(SKIP_SUFFIXES) or name == "tests/test_repo_paths.py":  # this file's examples
            continue
        try:
            texts.append((name, (ROOT / name).read_text(encoding="utf-8")))
        except (UnicodeDecodeError, FileNotFoundError, IsADirectoryError):
            continue
    return texts


def _missing_paths() -> dict[str, set[str]]:
    tracked = _tracked()
    known = set(tracked)
    ordered = sorted(tracked)
    folders = {name.rsplit("/", i)[0] for name in tracked for i in range(1, name.count("/") + 1)}
    found: dict[str, set[str]] = {}
    for name, text in _texts():
        for match in PATH.finditer(text):
            path = match.group(1).rstrip(".")
            follower = text[match.end():match.end() + 1]
            if follower in ("{", ",") or any(c in path for c in "*{}<>") or (name, path) in ALLOWED:
                continue
            if path in known or path.rstrip("/") in folders or PLACEHOLDER.search(path.rsplit("/", 1)[-1]):
                continue
            parts = path.split("/")
            if parts[0] == "re" and (len(parts) < 3 or f"re/{parts[1]}" not in folders):
                continue  # a branch (re/animation), not a path
            after = bisect.bisect_left(ordered, path)
            if after < len(ordered) and ordered[after].startswith(path):
                continue  # a prefix of a tracked path (a grep pattern)
            found.setdefault(path, set()).add(name)
    if found:
        ignored = subprocess.run(["git", "check-ignore", "--no-index", "--stdin"], cwd=ROOT, input="\n".join(found), capture_output=True,
                                 text=True, check=False).stdout.split()
        for path in ignored:
            found.pop(path, None)
    return found


def test_named_scripts_re_and_tests_paths_exist() -> None:
    missing = _missing_paths()
    assert not missing, "tracked files name paths that do not exist:\n" + "\n".join(
        f"  {path}  <- {', '.join(sorted(names))}" for path, names in sorted(missing.items()))


def test_no_milestone_scratch_folders_under_build() -> None:
    found = {}
    for name, text in _texts():
        for match in BUILD_CODE.finditer(text):
            if not BUILD_EXEMPT.fullmatch(match.group(1)):
                found.setdefault(f"build/{match.group(1)}/", set()).add(name)
    assert not found, "milestone scratch folders under build/ (gone; name a lost file in words, or track it in scripts/play/<topic>/):\n" + "\n".join(
        f"  {path}  <- {', '.join(sorted(names))}" for path, names in sorted(found.items()))
