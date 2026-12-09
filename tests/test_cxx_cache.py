"""tests/cxx_cache.py: a cached build is rebuilt when a header it includes changes, and a failed compile is reported, not cached."""

import shutil
import subprocess

import cxx_cache
import pytest


@pytest.fixture
def compiler(tmp_path, monkeypatch):
    found = shutil.which("g++")
    if found is None:
        pytest.skip("g++ is not installed")
    monkeypatch.setattr(cxx_cache, "CACHE", tmp_path / "cache")
    return found


def _build(compiler, tmp_path, name):
    return cxx_cache.run([compiler, "-std=c++20", "-O1", "-I", str(tmp_path / "inc"), str(tmp_path / "main.cpp"), str(tmp_path / "value.cpp"),
                          "-o", str(tmp_path / name)], cwd=tmp_path)


def _output(path):
    return subprocess.run([str(path)], capture_output=True, text=True, check=True).stdout


def test_a_header_change_rebuilds_the_objects_that_include_it(compiler, tmp_path):
    (tmp_path / "inc").mkdir()
    (tmp_path / "inc/value.hpp").write_text("#pragma once\nconstexpr int kValue = 1;\nint value();\n")
    (tmp_path / "value.cpp").write_text('#include "value.hpp"\nint value() { return kValue; }\n')
    (tmp_path / "main.cpp").write_text('#include <cstdio>\n#include "value.hpp"\nint main() { std::printf("%d %d\\n", kValue, value()); }\n')
    assert _build(compiler, tmp_path, "a").returncode == 0
    assert _output(tmp_path / "a") == "1 1\n"
    assert _build(compiler, tmp_path, "b").returncode == 0  # from the cache
    assert _output(tmp_path / "b") == "1 1\n"
    (tmp_path / "inc/value.hpp").write_text("#pragma once\nconstexpr int kValue = 2;\nint value();\n")
    cxx_cache._file_hashes.clear()  # a same-size rewrite in the same clock tick: a new run starts with no memo
    assert _build(compiler, tmp_path, "c").returncode == 0
    assert _output(tmp_path / "c") == "2 2\n"


def test_a_compile_error_fails_the_build_and_is_not_cached(compiler, tmp_path):
    (tmp_path / "inc").mkdir()
    (tmp_path / "inc/value.hpp").write_text("int value();\n")
    (tmp_path / "value.cpp").write_text("int value() { return 3 }\n")
    (tmp_path / "main.cpp").write_text('#include <cstdio>\n#include "value.hpp"\nint main() { std::printf("%d\\n", value()); }\n')
    failed = _build(compiler, tmp_path, "a")
    assert failed.returncode != 0 and "error" in failed.stderr
    (tmp_path / "value.cpp").write_text("int value() { return 3; }\n")
    assert _build(compiler, tmp_path, "b").returncode == 0
    assert _output(tmp_path / "b") == "3\n"
