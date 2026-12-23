"""The change log the launcher ships (core/release_log_generated.hpp) is what docs/releases/ holds, with the launcher's own version in it."""

from __future__ import annotations

import importlib.util
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("release_log", ROOT / "scripts/release_log.py")
assert SPEC is not None and SPEC.loader is not None
release_log = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(release_log)


def test_header_is_made_from_the_notes() -> None:
    expected = release_log.header(release_log.releases())
    assert release_log.HEADER.read_text(encoding="utf-8") == expected, "run scripts/release_log.py"


def test_the_launchers_version_has_its_notes() -> None:
    source = (ROOT / "src/launcher/thpsource2/app/main.cpp").read_text(encoding="utf-8")
    version = re.search(r'kVersion = "([^"]+)"', source)
    assert version is not None
    assert release_log.releases()[0][0] == version[1], "docs/BUILDING.md, Releasing: write docs/releases/<date>_<tag>.md with the version"
