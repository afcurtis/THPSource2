"""scripts/git-hooks/pre-commit refuses what docs/WORKING.md section 5 forbids."""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import pytest

HOOK = Path(__file__).resolve().parents[1] / "scripts" / "git-hooks" / "pre-commit"

pytestmark = pytest.mark.skipif(shutil.which("git") is None, reason="needs git")


def git(repo: Path, *args: str, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", "-c", "user.name=t", "-c", "user.email=t@t", *args],
        cwd=repo, capture_output=True, text=True, env={**os.environ, **(env or {})}, check=False,
    )


@pytest.fixture
def repo(tmp_path: Path) -> Path:
    hooks = tmp_path / "hooks"
    hooks.mkdir()
    shutil.copy(HOOK, hooks / "pre-commit")
    (hooks / "pre-commit").chmod(0o755)
    r = tmp_path / "r"
    r.mkdir()
    git(r, "init", "-q")
    git(r, "config", "core.autocrlf", "false")
    git(r, "config", "core.hooksPath", str(hooks))
    (r / "lf.txt").write_bytes(b"a\nb\n")
    (r / "crlf.txt").write_bytes(b"a\r\nb\r\n")
    (r / "tool.sh").write_bytes(b"#!/bin/sh\n")
    (r / "tool.sh").chmod(0o755)
    git(r, "add", "-A")
    assert git(r, "commit", "-q", "--no-verify", "-m", "base").returncode == 0
    return r


def commit(repo: Path, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    return git(repo, "commit", "-q", "-m", "x", env=env)


def test_an_ordinary_change_commits(repo: Path) -> None:
    (repo / "lf.txt").write_bytes(b"a\nc\n")
    (repo / "crlf.txt").write_bytes(b"a\r\nc\r\n")
    (repo / "new.txt").write_bytes(b"n\n")
    git(repo, "add", "-A")
    assert commit(repo).returncode == 0


@pytest.mark.parametrize("path", [".claude/settings.local.json", "AGENTS.local.md", "re/evidence/fixtures/x.json"])
def test_per_machine_files_and_new_fixtures_are_refused(repo: Path, path: str) -> None:
    target = repo / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("x\n")
    git(repo, "add", "-f", path)
    result = commit(repo)
    assert result.returncode == 1
    assert path in result.stderr


def test_a_dropped_executable_bit_is_refused(repo: Path) -> None:
    git(repo, "update-index", "--chmod=-x", "tool.sh")
    assert commit(repo).returncode == 1
    assert commit(repo, {"OT_PRECOMMIT_ALLOW": "mode"}).returncode == 0


@pytest.mark.parametrize(("path", "content"), [("crlf.txt", b"a\nb\nc\n"), ("lf.txt", b"a\r\nb\r\n")])
def test_a_whole_file_line_ending_change_is_refused(repo: Path, path: str, content: bytes) -> None:
    (repo / path).write_bytes(content)
    git(repo, "add", path)
    result = commit(repo)
    assert result.returncode == 1
    assert "line-ending" in result.stderr
    assert commit(repo, {"OT_PRECOMMIT_ALLOW": "eol"}).returncode == 0


def test_a_new_crlf_text_file_is_refused(repo: Path) -> None:
    (repo / "win.txt").write_bytes(b"a\r\n")
    git(repo, "add", "win.txt")
    assert commit(repo).returncode == 1


RUFF = Path(__file__).resolve().parents[1] / ".tools" / "venv" / "bin" / "ruff"


@pytest.mark.skipif(not RUFF.exists(), reason="no .tools/venv ruff")
def test_a_ruff_error_in_staged_python_is_refused(repo: Path) -> None:
    env = {"OT_RUFF": str(RUFF)}
    (repo / "tony").mkdir()
    (repo / "tony" / "x.py").write_text("import os\n")
    git(repo, "add", "tony/x.py")
    result = commit(repo, env)
    assert result.returncode == 1
    assert "ruff" in result.stderr
    (repo / "tony" / "x.py").write_text("x = 1\n")
    git(repo, "add", "tony/x.py")
    assert commit(repo, env).returncode == 0
