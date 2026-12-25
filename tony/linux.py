"""The native x86-64 Linux build (docs/LINUX.md, re/config/linux.yml).

`tony setup linux` provisions it without root: the pinned Ubuntu 24.04 sysroot (re/config/linux_sysroot.lock.yml, each .deb checked), then SDL3 and the decode-only
FFmpeg built from their pinned sources against it. `tony linux build` configures and builds src/linux with cmake/toolchains/linux-x86_64.cmake into build/linux.
`tony release package --arch linux64` lays the result out as the install folder (src/launcher/layout.hpp) and a .tar.gz beside it.
"""

from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request
from pathlib import Path

from . import ffmpeg, imgui_source, zlib_source
from .common import ROOT, load_yaml, resolve, sha256

CONFIG = "re/config/linux.yml"
LOCK = "re/config/linux_sysroot.lock.yml"
TOOLCHAIN = ROOT / "cmake/toolchains/linux-x86_64.cmake"
BUILD_DIR = "build/linux"
_CHUNK = 1024 * 1024


class LinuxError(RuntimeError):
    pass


def spec() -> dict:
    return load_yaml(CONFIG)


def lock() -> dict:
    return load_yaml(LOCK)


def sysroot() -> Path:
    return resolve(spec()["sysroot"]["dir"])


def _fetch(url: str, target: Path, size: int, digest: str) -> Path:
    """`url` into `target`, checked by size and SHA-256; a file already there must match."""

    if target.is_file():
        if target.stat().st_size == size and sha256(target) == digest:
            return target
        raise LinuxError(f"refusing to replace {target}: unexpected size or SHA-256")
    target.parent.mkdir(parents=True, exist_ok=True)
    hasher = hashlib.sha256()
    got = 0
    with tempfile.NamedTemporaryFile(mode="wb", dir=target.parent, prefix=f".{target.name}.", suffix=".part", delete=False) as output:
        partial = Path(output.name)
        try:
            with urllib.request.urlopen(url, timeout=120) as response:
                while chunk := response.read(_CHUNK):
                    output.write(chunk)
                    hasher.update(chunk)
                    got += len(chunk)
        except BaseException:
            partial.unlink(missing_ok=True)
            raise
    if got != size or hasher.hexdigest() != digest:
        partial.unlink(missing_ok=True)
        raise LinuxError(f"{target.name}: got {got} bytes, SHA-256 {hasher.hexdigest()}; expected {size} bytes, {digest}")
    os.replace(partial, target)
    return target


def _lock_stamp() -> str:
    return hashlib.sha256((ROOT / LOCK).read_bytes()).hexdigest()


def sysroot_ready() -> bool:
    stamp = sysroot() / ".opentony-lock"
    return stamp.is_file() and stamp.read_text().strip() == _lock_stamp()


def _relink_absolute(root: Path) -> None:
    """A package's absolute symlink (/lib/x86_64-linux-gnu/libz.so.1) would leave the sysroot: point it at the same file inside it."""

    for path in root.rglob("*"):
        if path.is_symlink():
            target = os.readlink(path)
            if target.startswith("/"):
                inside = root / target.lstrip("/")
                path.unlink()
                path.symlink_to(os.path.relpath(inside, path.parent))


def _link_include(root: Path) -> None:
    """`include -> usr/include`. clang finds libstdc++ through `lib/gcc/x86_64-linux-gnu/13/../../../../include` (`lib` is `usr/lib`) and the depfiles
    name that path; ninja shortens it to `<sysroot>/include/...`, which without this link does not exist, so every header was dirty and every
    `tony linux build` (each gate tier) recompiled all 416 objects (280 s)."""

    link = root / "include"
    if not link.exists() and not link.is_symlink():
        link.symlink_to("usr/include")


def ensure_sysroot() -> Path:
    if sysroot_ready():
        _link_include(sysroot())
        return sysroot()
    pins = lock()
    downloads = resolve(".tools/media/linux-sysroot")
    root = sysroot()
    shutil.rmtree(root, ignore_errors=True)
    root.mkdir(parents=True)
    for pin in pins["packages"]:
        deb = _fetch(f"{pins['mirror']}/{pin['file']}", downloads / Path(pin["file"]).name, int(pin["size"]), pin["sha256"])
        subprocess.run(["dpkg-deb", "-x", str(deb), str(root)], check=True)
    # Ubuntu's merged /usr: /lib and /lib64 are /usr's (the linker scripts in libc6-dev name /lib/x86_64-linux-gnu/libc.so.6)
    for name in ("lib", "lib64", "bin", "sbin"):
        link = root / name
        if not link.exists() and not link.is_symlink():
            (root / "usr" / name).mkdir(parents=True, exist_ok=True)
            link.symlink_to(f"usr/{name}")
    _relink_absolute(root)
    _link_include(root)
    (root / ".opentony-lock").write_text(_lock_stamp() + "\n")
    print(f"linux sysroot: {len(pins['packages'])} packages of Ubuntu {pins['release']} in {root}")
    return root


def sysroot_tool(name: str) -> Path:
    """A program of the sysroot (wayland-scanner) wrapped to run on this machine: through the sysroot's own loader and libraries, so it never mixes
    with the host's glibc or misses a library the host does not have."""

    root = sysroot()
    wrapper = resolve(".tools/linux/bin") / name
    wrapper.parent.mkdir(parents=True, exist_ok=True)
    libs = ":".join(str(root / d) for d in ("usr/lib/x86_64-linux-gnu", "lib/x86_64-linux-gnu"))
    wrapper.write_text(f'#!/bin/sh\nexec "{root}/lib64/ld-linux-x86-64.so.2" --library-path "{libs}" "{root}/usr/bin/{name}" "$@"\n')
    wrapper.chmod(0o755)
    return wrapper


def _host_environment() -> dict[str, str]:
    env = os.environ.copy()
    env["PATH"] = f"{sysroot_tool('wayland-scanner').parent}{os.pathsep}{env['PATH']}"
    return env


def sdl3_dir() -> Path:
    return resolve(spec()["sdl3"]["install_dir"])


def sdl3_library() -> Path:
    return sdl3_dir() / "lib" / "libSDL3.so.0"


def ensure_sdl3() -> Path:
    item = spec()["sdl3"]
    if sdl3_library().is_file() and (sdl3_dir() / "include/SDL3/SDL.h").is_file():
        return sdl3_dir()
    ensure_sysroot()
    archive = _fetch(item["url"], resolve(item["path"]), int(item["size"]), item["sha256"])
    source_root = resolve(item["source_dir"])
    source = source_root / item["root"]
    if not (source / "CMakeLists.txt").is_file():
        shutil.rmtree(source_root, ignore_errors=True)
        source_root.mkdir(parents=True)
        with tarfile.open(archive, "r:gz") as package:
            package.extractall(source_root, filter="tar")
    build = resolve(item["build_dir"])
    shutil.rmtree(build, ignore_errors=True)
    env = _host_environment()
    configure = [
        "cmake", "-S", str(source), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_TOOLCHAIN_FILE={TOOLCHAIN}", f"-DOPENTONY_LINUX_SYSROOT={sysroot()}", f"-DCMAKE_INSTALL_PREFIX={sdl3_dir()}",
        "-DSDL_SHARED=ON", "-DSDL_STATIC=OFF", "-DSDL_TEST_LIBRARY=OFF", "-DSDL_TESTS=OFF", "-DSDL_EXAMPLES=OFF",
        # every backend a desktop may need, each loaded at run time when the machine has it
        "-DSDL_X11=ON", "-DSDL_WAYLAND=ON", "-DSDL_WAYLAND_LIBDECOR=ON", "-DSDL_OPENGL=ON", "-DSDL_OPENGLES=ON", "-DSDL_VULKAN=ON",
        "-DSDL_PULSEAUDIO=ON", "-DSDL_PIPEWIRE=ON", "-DSDL_ALSA=ON", "-DSDL_JACK=OFF", "-DSDL_SNDIO=OFF", "-DSDL_HIDAPI_LIBUSB=OFF",
        "-DSDL_DEPS_SHARED=ON", f"-DWAYLAND_SCANNER={sysroot_tool('wayland-scanner')}",
        "-DCMAKE_SKIP_INSTALL_RPATH=ON",
    ]
    subprocess.run(configure, check=True, env=env)
    subprocess.run(["cmake", "--build", str(build), "-j", str(os.cpu_count() or 2)], check=True, env=env)
    subprocess.run(["cmake", "--install", str(build)], check=True, env=env)
    if not sdl3_library().is_file():
        raise LinuxError(f"the SDL3 build did not produce {sdl3_library()}")
    return sdl3_dir()


def ffmpeg_dir() -> Path:
    return resolve(spec()["ffmpeg"]["install_dir"])


def ffmpeg_libraries() -> list[Path]:
    """The built shared objects by soname (libavutil.so.60 ...), avutil first, or an empty list when they are not built."""

    found = []
    for name in ffmpeg.spec()["libraries"]:
        matches = sorted(p for p in (ffmpeg_dir() / "lib").glob(f"lib{name}.so.*") if p.name.count(".") == 2)
        if not matches:
            return []
        found.append(matches[-1])
    return found


def ensure_ffmpeg() -> Path:
    options = ffmpeg.spec()["configure"]
    if ffmpeg_libraries() and (ffmpeg_dir() / "include/libavcodec/avcodec.h").is_file() and ffmpeg.built_with(ffmpeg_dir(), options):
        return ffmpeg_dir()
    root = ensure_sysroot()
    source = ffmpeg._extract(ffmpeg._download())
    item = spec()["ffmpeg"]
    target_flags = ("--arch=", "--target-os=", "--enable-cross-compile", "--cross-prefix=", "--cc=", "--cxx=", "--ar=", "--ranlib=", "--nm=", "--strip=")
    shared = [flag for flag in load_yaml(ffmpeg.CONFIG)["ffmpeg"]["configure"] if not flag.startswith(target_flags)]
    flags = f"--target=x86_64-linux-gnu --sysroot={root}"
    build = resolve(item["build_dir"])
    shutil.rmtree(build, ignore_errors=True)
    build.mkdir(parents=True)
    prefix = ffmpeg_dir()
    configure = [str(source / "configure"), f"--prefix=/{prefix.name}", *item["configure_target"], *shared,
                 "--cc=clang", f"--extra-cflags={flags}",
                 # no rpath: the game loads avutil, swresample, avcodec and avformat by full path (movie_source.cpp), and the loader matches each one's
                 # DT_NEEDED against the sonames already loaded
                 f"--extra-ldflags={flags} -fuse-ld=lld"]
    result = subprocess.run(configure, cwd=build, check=False)
    if result.returncode != 0:
        log = build / "ffbuild" / "config.log"
        raise LinuxError("FFmpeg configure failed:\n" + "\n".join(log.read_text().splitlines()[-20:] if log.is_file() else []))
    problems = ffmpeg.licence_errors(build)
    if problems:
        raise LinuxError("not an LGPL build: " + "; ".join(problems))
    subprocess.run(["make", f"-j{os.cpu_count() or 2}"], cwd=build, check=True)
    subprocess.run(["make", "install", f"DESTDIR={prefix.parent}"], cwd=build, check=True)
    if not ffmpeg_libraries():
        raise LinuxError(f"the FFmpeg build did not produce its libraries in {prefix / 'lib'}")
    ffmpeg.write_stamp(prefix, options)
    return prefix


def ensure_all() -> None:
    ensure_sysroot()
    ensure_sdl3()
    ensure_ffmpeg()
    imgui_source.source_dir()
    zlib_source.source_dir()


def build(jobs: int | None = None) -> Path:
    ensure_all()
    out = resolve(BUILD_DIR)
    configure = [
        "cmake", "-S", str(ROOT / "src/linux"), "-B", str(out), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_TOOLCHAIN_FILE={TOOLCHAIN}", f"-DOPENTONY_LINUX_SYSROOT={sysroot()}",
        f"-DOPENTONY_SDL3_INCLUDE={sdl3_dir() / 'include'}", f"-DOPENTONY_SDL3_LIBRARY={sdl3_library()}",
        f"-DOPENTONY_FFMPEG_INCLUDE={ffmpeg_dir() / 'include'}", f"-DOPENTONY_IMGUI_SOURCE={imgui_source.source_dir()}",
        f"-DOPENTONY_ZLIB_SOURCE={zlib_source.source_dir()}",
    ]
    subprocess.run(configure, check=True, env=_host_environment())
    subprocess.run(["cmake", "--build", str(out), "-j", str(jobs or os.cpu_count() or 2)], check=True, env=_host_environment())
    from .hooks import write_build_info
    write_build_info(out)
    return out


def ready() -> bool:
    """Everything `tony linux build` needs is set up on this machine (the gates skip the Linux steps when it is not: `tony setup linux` downloads)."""

    return sysroot_ready() and sdl3_library().is_file() and bool(ffmpeg_libraries())


SMOKE_DIR = "build/linux-smoke"


def smoke(frames: int = 300, game_files: Path | None = None) -> tuple[bool, str]:
    """The Linux release, installed in build/linux-smoke with the recorded disc's game files, runs a Quick Start of the Hangar for `frames` frames with no
    display and no sound device (SDL's offscreen and dummy drivers): the first-run reads, the cold boot, the level load and play. Passes on a NORMAL QUIT that
    reached the frame limit with no FATAL."""

    from . import release
    from .identity import recorded_executable

    if game_files is None:
        game_files = recorded_executable().parent   # the disc's SETUP/data: THawk2.exe, ALL.PKR, Music
    target = resolve(SMOKE_DIR)
    shutil.rmtree(target / "Logs", ignore_errors=True)
    release.install(release.LINUX, target, game_files)
    env = os.environ.copy()
    env.update({"SDL_VIDEODRIVER": "offscreen", "SDL_AUDIO_DRIVER": "dummy", "OT_QUICK_START": "0,0", "OT_SPIKE_FRAMES": str(frames),
                "OT_WINDOW_MODE": "windowed"})
    done = subprocess.run([str(target / "Build/opentony"), "--root", str(target), "--game-dir", str(target / "Data/Game")], env=env,
                          capture_output=True, text=True, timeout=600, check=False)
    runs = sorted((target / "Logs/runs").glob("*/run.txt"))
    text = runs[-1].read_text(errors="replace") if runs else ""
    sessions = (target / "Logs/sessions.txt").read_text(errors="replace") if (target / "Logs/sessions.txt").is_file() else ""
    problems = []
    if done.returncode != 0:
        problems.append(f"opentony exited {done.returncode}")
    if "NORMAL QUIT" not in sessions:
        problems.append("no NORMAL QUIT in Logs/sessions.txt")
    if f"frame limit: {frames} frames" not in text:
        problems.append(f"the run did not reach {frames} frames")
    if "FATAL" in text or "CRASH" in text:
        problems.append("a FATAL or CRASH line in run.txt")
    detail = "; ".join(problems) if problems else next((line for line in text.splitlines() if line.startswith("frame limit:")), "")
    if problems:
        detail += "\n" + "\n".join((text or done.stdout + done.stderr).splitlines()[-25:])
    return not problems, detail


def linux_smoke(args) -> int:
    try:
        ok, detail = smoke(args.frames)
    except (OSError, subprocess.SubprocessError) as exc:
        print(f"FAIL {exc}")
        return 1
    print(("ok " if ok else "FAIL ") + detail)
    return 0 if ok else 1


def setup_linux(args) -> int:
    try:
        ensure_all()
    except (LinuxError, OSError, tarfile.TarError, subprocess.CalledProcessError, ffmpeg.FfmpegError) as exc:
        print(f"FAIL {exc}")
        return 1
    print(f"linux: sysroot {sysroot()}\n       SDL3 {sdl3_library()}\n       FFmpeg {', '.join(p.name for p in ffmpeg_libraries())}")
    return 0


def linux_build(args) -> int:
    try:
        out = build(args.jobs)
    except (LinuxError, OSError, tarfile.TarError, subprocess.CalledProcessError, ffmpeg.FfmpegError) as exc:
        print(f"FAIL {exc}")
        return 1
    print(f"linux: built in {out.relative_to(ROOT)}")
    return 0


def register(subparsers) -> None:
    linux = subparsers.add_parser("linux", help="the native x86-64 Linux build (docs/LINUX.md)")
    sub = linux.add_subparsers(dest="linux_command", required=True)
    p = sub.add_parser("build", help="build src/linux against the pinned sysroot into build/linux (runs `tony setup linux` first when needed)")
    p.add_argument("--jobs", type=int, default=None)
    p.set_defaults(func=linux_build)
    p = sub.add_parser("smoke", help="install the Linux release in build/linux-smoke and play a Hangar quick start headless (offscreen video, no sound device)")
    p.add_argument("--frames", type=int, default=300)
    p.set_defaults(func=linux_smoke)
