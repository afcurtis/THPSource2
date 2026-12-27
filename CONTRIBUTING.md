# Contributing to THPSource2

Thanks for helping. Bug reports, ideas and code are all welcome.

## Bugs and ideas

- **Bugs:** [open an issue](https://github.com/afcurtis/THPSource2/issues/new?template=bug.md) with the logs. After a crash, the launcher's
  **Report on GitHub** button zips them for you. Otherwise use Settings > System > Support > **Zip last run**.
- **Ideas:** post them in [Discussions](https://github.com/afcurtis/THPSource2/discussions). For a large change, please ask there before you
  write it.

## Code

Set up with the [build guide](docs/BUILDING.md). The [developer guide](docs/DEVELOPING.md) shows how the code is laid out and which doc covers
which part.

Before you open a pull request:

- `.tools/venv/bin/python -m pytest -q` passes. Tests that need game files or Wine skip themselves.
- `.tools/venv/bin/ruff check tony tests scripts` is clean.
- You've played the change, if a player would notice it. Say what you tried.
- Files keep their line endings. A few use CRLF, and re-saving one with LF makes the whole file show as changed.
- Changes under `match/` follow [match/POLICY.md](match/POLICY.md) and pass `./tony.sh verify --all`. They must stay byte-identical to the
  original.

## Never commit game data

That means no game files, disc images, extracted assets, memory dumps, or the retail fixtures in `re/evidence/fixtures/`, which hold the game's
memory. Git ignores most of these already. Test with your own copy of the game.
