# Building THPSource2

From a clean checkout to a running game. The build runs on Linux and cross-compiles the Windows program, so on Windows you use WSL2. For the
native Linux program, do step 1 and then follow [LINUX.md](LINUX.md).

To play or test what you build, you need your own copy of the PC game (which versions work: [PLAYING.md](PLAYING.md#setup)). The build itself
doesn't need it.

## 1. Set up

Use Ubuntu 24.04, in WSL2 or on its own. Python must be 3.12 or 3.13.

```bash
sudo apt-get install -y git python3 python3-venv build-essential cmake ninja-build xz-utils zlib1g-dev curl
git clone https://github.com/afcurtis/THPSource2.git && cd THPSource2
python3 -m venv .tools/venv && .tools/venv/bin/pip install -e ".[dev]"
```

The first build downloads the rest (the llvm-mingw compiler, SDL3, FFmpeg, zlib and Dear ImGui) into `.tools/`. Each download is checked against
the versions and hashes in `re/config/`. FFmpeg is built from source, which takes about ten minutes, once.

## 2. Build

```bash
./tony.sh hooks build --arch 64          # the programs, in build/hooks/kits64
./tony.sh release package --arch 64      # builds, then makes build/release/thpsource2-win64.zip
```

Or build straight into a folder you can play from:

```bash
./tony.sh release install --to /mnt/c/Games/THPSource2 --game-files <folder with THawk2.exe, ALL.PKR, Music, med/Movies>
```

Installing over an existing folder keeps its settings, saves, mods, screenshots, logs and game files. Close the launcher first. What each folder
holds is in [LAUNCHER.md](LAUNCHER.md#the-install-folder).

Always pass `--arch 64` to `hooks build`. Without it, the command also builds the 32-bit version that runs inside the original game for testing, and that
needs Visual C++ 6 (`tony setup vc6`).

## 3. Test

```bash
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native -j"$(nproc)"
ctest --test-dir build/native -j"$(nproc)" --output-on-failure
.tools/venv/bin/python -m pytest -q
```

CI runs steps 1 to 3 without game files, and you can too: tests that need them are skipped or disabled. To run more of them:

- **Tests on the game's data** need the disc unpacked ([DEVELOPING.md](DEVELOPING.md#reverse-engineering-setup), step 3). `OPENTONY_ASSET_ROOT` and
  `OPENTONY_ALL_PKR` point the tests at files kept elsewhere.
- **Tests against the original game's memory** need fixtures you capture yourself: `re/evidence/fixtures/README.md`.

## 4. Run

Unzip `thpsource2-win64.zip` anywhere and run `THPSource2.exe`. To start the game without the launcher:

```
Build\opentony.exe --game-dir <folder with THawk2.exe and ALL.PKR>
```

The first run reads the tables and text out of `THawk2.exe` and unpacks `ALL.PKR`, both into `Data\Unpacked`. `--prepare` does only that, and `--force`
does it again.

## 5. Compare with the original game

`./tony.sh gates full` runs every test, then plays recorded sessions in the original game under Wine and in THPSource2, and compares them frame by
frame. Run it when you change the game's own code (`src/runtime/`). It takes about ten minutes on 12 threads. `gates feature` and `gates quick` are
shorter versions, described in [WORKING.md](WORKING.md) section 5.

It needs the game files and Wine, so CI can't run it. Set up with [DEVELOPING.md](DEVELOPING.md#reverse-engineering-setup), then:

```bash
./tony.sh media extract
./tony.sh hooks build --capture
./tony.sh doctor
```

## 6. Releasing

For maintainers. The launcher finds updates by the release's tag and file names, so both have to be exact.

1. Write the notes in `docs/releases/<yyyy-mm-dd>_<tag>.md`, then run `.tools/venv/bin/python scripts/release_log.py`. The launcher shows them as its
   change log, so this comes before the build.
2. Set `kVersion` in `src/launcher/thpsource2/app/main.cpp` to the tag: `v` and one to four numbers, such as `v1.4.0`. A suffix (`v1.4.0-rc1`) isn't
   read as a version. Publish test versions as a GitHub *pre-release*, which the launcher ignores.
3. Build both packages. Each comes with a `.sha256` file that the launcher checks.

   ```bash
   ./tony.sh release package --arch 64
   ./tony.sh linux build && ./tony.sh release package --arch linux64
   ```

4. Commit, tag and push: `git tag v1.4.0 && git push origin main v1.4.0`.
5. Publish all four files, with their names unchanged:

   ```bash
   gh release create v1.4.0 build/release/thpsource2-win64.zip build/release/thpsource2-win64.zip.sha256 \
       build/release/thpsource2-linux-x86_64.tar.gz build/release/thpsource2-linux-x86_64.tar.gz.sha256 \
       --title "THPSource2 v1.4.0" --notes-file docs/releases/<yyyy-mm-dd>_v1.4.0.md
   ```

6. Check what launchers will see. This should print the new tag's address:

   ```bash
   curl -sI -o /dev/null -w "%{redirect_url}\n" https://github.com/afcurtis/THPSource2/releases/latest
   ```
