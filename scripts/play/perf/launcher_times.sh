#!/bin/bash
# launcher_times.sh LABEL [PAGE[+KEYS] ...]: the launcher's frame times and CPU use on Windows itself, a page at a time (about 8 s each; --time-frames), from WSL.
# launcher_times.sh setup makes the install it runs on.
# The install is a copy beside the test install, <test install>/../launchertest (its own Data, no junction: the launcher tidies and writes there), with the repository's
# last launcher build (EXE=FILE: that one). KEYS: pressed one a second (u d l r arrows, s Space, e Enter, x Esc). SECONDS_EACH=6. SIZE=W,H: the window's size.
# PACE=60: frames by the clock, not the screen: needed while the PC is locked or its screen is off (then Windows shows about four frames a second).
# Prints a line a page; the frames are in launchertest/times/LABEL/. One at a time, with nothing else running: they share the processor.
set -u
rig="$(dirname "${OT_TEST_INSTALL:?set OT_TEST_INSTALL to the test install (AGENTS.local.md)}")/launchertest"
if [ "${1:-}" = setup ]; then   # minutes: some 3 GB; delete the folder when done
    mkdir -p "$rig/Data" "$rig/Logs"
    for part in Build Config Saves Data/Game Data/Imported Data/Unpacked Data/TrueColour Data/VectorFonts; do
        [ -e "$rig/$part" ] || cp -r "$OT_TEST_INSTALL/$part" "$rig/$part" || exit 1
    done
    exit 0
fi
[ -d "$rig/Data" ] || { echo "no $rig: launcher_times.sh setup first"; exit 1; }
label="${1:?a label}"
shift
[ $# -gt 0 ] || set -- home player player:skater+dddd player:style decks stats
cp "${EXE:-$(dirname "$0")/../../../build/hooks/kits64/THPSource2.exe}" "$rig/THPSource2.exe" || exit 1
mkdir -p "$rig/times/$label"
cd "$rig" || exit 1
for asked in "$@"; do
    page="${asked%%+*}"
    keys=""
    [ "$page" = "$asked" ] || keys="${asked#*+}"
    name="$(echo "$asked" | tr ':+' '__')"
    timeout 60 ./THPSource2.exe ${SIZE:+--size "$SIZE"} --page "$page" ${keys:+--keys "$keys"} ${PACE:+--pace "$PACE"} --time-frames "${SECONDS_EACH:-6}" "times\\$label\\$name.tsv"
    printf '%-24s %s\n' "$asked" "$(head -1 "times/$label/$name.tsv" 2>/dev/null || echo 'no times written')"
done
