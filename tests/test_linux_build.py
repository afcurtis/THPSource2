"""The native Linux build's pins and its shared source lists (docs/LINUX.md). No network and no build: what can drift without a compiler noticing."""

from __future__ import annotations

import re
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]


def test_the_sysroot_lock_pins_exactly_the_packages_the_config_names() -> None:
    config = yaml.safe_load((ROOT / "re/config/linux.yml").read_text())["sysroot"]
    lock = yaml.safe_load((ROOT / "re/config/linux_sysroot.lock.yml").read_text())
    assert lock["release"] == config["release"] and lock["mirror"] == config["mirror"]
    # a dated snapshot: a pinned file never leaves it
    assert re.fullmatch(r"https://snapshot\.ubuntu\.com/ubuntu/\d{8}T\d{6}Z", lock["mirror"])
    assert [pin["package"] for pin in lock["packages"]] == config["packages"], "rerun scripts/linux/make_sysroot_lock.py"
    for pin in lock["packages"]:
        assert re.fullmatch(r"[0-9a-f]{64}", pin["sha256"]) and pin["size"] > 0 and pin["file"].startswith("pool/") and pin["file"].endswith(".deb")


def test_every_file_of_the_shared_source_lists_exists() -> None:
    text = (ROOT / "cmake/opentony_standalone_sources.cmake").read_text()
    roots = {"_kits": "src/hooks/kits", "_hal": "src/hal", "_launcher": "src/launcher/thpsource2", "OPENTONY_ROOT": "."}
    named = [(root, path) for root, path in re.findall(r'"\$\{(_kits|_hal|_launcher|OPENTONY_ROOT)\}/([^"]+\.(?:cpp|c))"', text)
             if "*" not in path]   # (a glob, as the launcher build stamp's inputs: not a file)
    assert len(named) > 50
    missing = [f"{roots[root]}/{path}" for root, path in named if not (ROOT / roots[root] / path).is_file()]
    assert not missing


def test_both_builds_take_the_programs_from_the_shared_lists() -> None:
    for cmake in ("src/hooks/kits/CMakeLists.txt", "src/linux/CMakeLists.txt"):
        text = (ROOT / cmake).read_text()
        assert "cmake/opentony_standalone_sources.cmake" in text
        code = "\n".join(line.split("#", 1)[0] for line in text.splitlines())   # the comments may name a file
        for name in ("OPENTONY_STANDALONE_SOURCES", "OPENTONY_SPIKE_SOURCES", "OPENTONY_SPIKE_VIDEO_MAIN", "OPENTONY_SPIKE_VIDEO_SOURCES",
                     "OPENTONY_RUNNER_SOURCES", "OPENTONY_LAUNCHER_MAIN", "OPENTONY_LAUNCHER_SOURCES", "OPENTONY_KITS_RUNTIME_OPTIONS"):
            assert "${" + name + "}" in code, f"{cmake} does not use {name}"
        # a source of the shared lists named again in a build's own CMake would be a second list to keep in step
        assert "standalone_seams.cpp" not in code and "sdl_audio.cpp" not in code and "core/settings.cpp" not in code


def test_the_linux_release_ships_its_own_sdl_and_ffmpeg() -> None:
    from tony import release

    assert release.release_name("linux64") == "thpsource2-linux-x86_64"
    source = (ROOT / "tony/release.py").read_text()
    for name in ('"Build/libSDL3.so.0"', "linux.ffmpeg_libraries()", '"Licenses/libstdc++-copyright.txt"'):
        assert name in source
