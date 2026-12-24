# THPSource2 launcher: The crash panel and updates

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## How each one works

- **The crash panel.** A run that ends as a `CRASH` or a `HANG SUSPECTED` (its line of `sessions.txt`) puts a red panel over the tabs: "The game stopped unexpectedly.", with "Your progress up to the last goal is saved." only after
  Arcade Mode and when the run's `run.txt` does not end with the career unwritten (`progress_kept`); no code or address (they are in the report's `result.txt`), and a box for what the player was doing
  (written into the run's folder as `what_happened.txt`) and a button that zips the run's folder (`Logs\reports\<run>.zip`, with Windows' `tar.exe`). Without Debug mode the zip is made before the
  panel shows; the note is added to it when the player clicks out of the box, on Dismiss and on either button. Three buttons: **Report on GitHub** (accent coloured), **Show crash zip** (re-zips with the
  note and selects the zip in Explorer) and **Dismiss**. Report on GitHub makes the zip (`report_on_github`: the same `make_report`, in either mode), selects it in Explorer (`reveal_in_explorer`) and opens the bug form
  (`kIssueUrl` = `<project page>/issues/new?template=bug.md`, `.github/ISSUE_TEMPLATE/bug.md`) with `SDL_OpenURL`; the player drags the zip into the form. Nothing is uploaded
  from the launcher. System > Diagnostics > Problems opens the same form. `--page crash` shows the panel for a made-up crash (the screenshot mode of the tests).
- **Updates** (`core/update_check.hpp`, `app/update_task.cpp`; System > Updates, `[Launcher] CheckForUpdates`, default on, and `SkippedUpdate`). When the launcher opens (not with
  `--no-update-check` or `--screenshot`) a detached thread runs Windows' `curl.exe --silent --head --proto =https --ssl-no-revoke --connect-timeout 5 --max-time 10
  --output NUL --write-out %{redirect_url} <project page>/releases/latest`: a HEAD request, not followed. GitHub answers 302 with the newest release's page as the address
  (`<project page>/releases/tag/v0.8`); a repository with no release answers `<project page>/releases`, a missing one 404 (an empty address). `tag_from_redirect` accepts only
  an address under the project page whose tag is a plain version (`v` and one to four numbers; "v0.8-rc1" is not), `is_newer` compares it with the running version number by
  number (0.10 is after 0.9). The result is `Newer`, `Current`, `NoRelease` or `Failed` (offline, no `curl.exe`: silent, with no banner). A newer release asks the API once
  more (`api.github.com/repos/<owner>/<repo>/releases/tags/<tag>`, unauthenticated: 60 an hour for an address, and only a newer release asks) for the release's text and the
  package's size (`parse_release`; `plain_notes` takes the Markdown marks out); if that fails the banner just has no notes. `Newer` shows a banner above the page: the notes
  ("What's new in v0.8", a box no taller than 150 points), **Update now**, **Release page** (`kLatestReleaseUrl`) and **Dismiss** (stores the tag in `SkippedUpdate` so the next
  release shows its own); the System page has the same Update now and Release page beside **Check now**, which asks at once, also with the check switched off.
  **Update now** (`UpdateInstall`, only for the launcher of an install folder: `THPSource2.exe` beside `Build\`; a launcher run from a build tree only offers the release page)
  downloads `<project page>/releases/download/<tag>/thpsource2-win64.zip` and its `.sha256` into `Data\Update\` (`curl --location --fail --proto =https --proto-redir =https`;
  a bar from the file's growing size, Cancel stops curl), then refuses the package unless its size is the API's and its SHA-256 is the `.sha256` file's, unpacks it with `tar.exe`,
  and refuses it unless it holds `THPSource2.exe`, `Build\opentony.exe` and `Build\SDL3.dll`. Only then does the banner say it is ready: **Restart and install** saves, starts
  `Data\Update\apply.cmd <pid>` (`update::apply_script`, `start_batch`: `cmd.exe /d /c` with a hidden console; a `DETACHED_PROCESS` start left the script hanging in its
  first `tasklist`) and closes. The script waits for that process to end (60 s at most), mirrors `Build\` and `Licenses\` from the unpacked release (robocopy `/MIR`: the release
  owns them, as `tony release install` does), copies `README.md` and `THPSource2.exe`, deletes the staging and starts the launcher again. `Config`, `Data`, `Saves`, `Mods`,
  `Screenshots` and `Logs` are never named in it. It logs to `Logs\update.txt`; on a failure it writes `Data\Update\failed.txt` and starts whatever launcher is there, which says
  "The last update did not finish" until OK is pressed (the install may be a mix of two versions: extract the release zip over it). A launcher that starts without a failure note
  deletes what an earlier update left in `Data\Update\`. The addresses are built from the project page and a tag that is a version, never taken from an answer; the notes are
  drawn as text and nothing in them is opened. Reset all keeps the check's setting. A release is found by the tag, so `kVersion` and the release's tag must agree, and the zip
  and `.sha256` must be named as `tony release package` names them ("Releasing", docs/BUILDING.md). `--page update` shows the banner and the section for a made-up newer release
  (no request).
  **Testing an update** (nothing newer than the newest release exists to test with): `THPSource2.exe --pretend-version v0.1` compares the newest release with v0.1 instead of
  the launcher's own version, so the real newest release counts as an update and the whole path (API, download, checks, restart) runs against GitHub; `--update-now` then
  does the two clicks itself. Do it on a throwaway install (`tony release install --to DIR`), never the one you play: the update replaces `THPSource2.exe` and `Build\` with the
  published ones. `Logs\update.txt` and the files' hashes against the zip's say what happened.
  **Linux:** the same path with the Linux package (`kPackageName` and the rest are per platform in `core/update_check.hpp`): `thpsource2-linux-x86_64.tar.gz`,
  the system's `curl` and `tar`, the unpacked release refused unless it holds `THPSource2`, `Build/opentony`, `Build/opentony_standalone.so` and
  `Build/libSDL3.so.0`, and `Data/Update/apply.sh` (`update::apply_shell_script`) in place of `apply.cmd` (docs/LINUX.md).
- **The change log** (System > Version > Change log, `change_log_popup`; the rules: `log_lines` to `was_updated` in `core/update_check.hpp`). Every release, newest first, one
  header each. The launcher ships with the notes up to its own version (`docs/releases/<date>_<tag>.md`, made into `core/release_log_generated.hpp` by `scripts/release_log.py`), so
  it works offline and makes no request. Only when the check finds something newer is the API's list read as well (`releases?per_page=50`, `UpdateCheck::log`) and laid over it
  (`merge_log`). Open at first: the newest and every release after the player's version. `log_lines` leaves out the title, the rules and the "No game files are included" sentences
  that each release repeats. The update notice has **See all N updates** when more than one release was missed.
- **What's new** (`whats_new_banner`) shows on the first start after an update: `[Launcher] LastVersion` is older than `kVersion`, or absent with an INI already there (v1.2.1 and
  older did not write it). The key is written at once, so it shows for one start. Not in a `--screenshot`; `--page changelog`, `--page whatsnew` and `--page update` show each.
