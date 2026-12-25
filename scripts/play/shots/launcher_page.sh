#!/bin/bash
# launcher_page.sh TSV|none PAGE OUT.png [W,H]: the 64-bit launcher (build/hooks/kits64) draws --page PAGE against that stats file, under Wine and Xvfb, saved as a PNG.
# A scratch install in build/play/shots/launcher_page/inst: the exe, SDL3.dll, Saves/stats.tsv, and Data/Game a link to the test install's ($OT_TEST_INSTALL) so the setup page is passed.
# IMPORTED=DIR: that folder as Data/Imported (THPS3 / THPS4 levels; none without it); CAREER4=FILE: that file as Saves/arcade_career4.tsv (none without it).
# CAREER=FILE: that file as Saves/arcade_career.tsv, Arcade's own career (none without it).
# SAVE=FILE: that file as Saves/TEST.SAV, a career save of the original game for the Progress page (none without it).
# TROPHIES=FILE: that file as Saves/trophies.tsv; TROPHIES=none: no such file (without the variable too: then the page logs what the stats and scores prove). SCORES=FILE or none: as
# Saves/highscores.tsv. INI=FILE: that file as Config/THPSource2.ini (else what the last picture left: "[Launcher] Theme=light", "TrophiesSeen=N").
# HOVER=X,Y: the pointer there (window pixels), for a tooltip. KEYS=dds: pressed one after another first (u d l r arrows, s Space, e Enter, x Esc; U D L R A B a controller's).
# Side by side: an INST=DIR and a WINEPREFIX (.tools/wineprefix-head-w00..w05) each; two in one prefix share its X display and all but one fail.
set -e
here=$(cd "$(dirname "$0")" && pwd)
cd ~/THPSource2
d=${INST:-build/play/shots/launcher_page/inst}   # INST=DIR: an install of its own, so pictures can be taken side by side
mkdir -p $d/Build $d/Saves $d/Data
[ -e $d/Data/Game ] || ln -sfn "${OT_TEST_INSTALL:-/mnt/c/VSCode/THPS2/THPSource2-test}/Data/Game" $d/Data/Game
[ -e $d/Data/Unpacked ] || ln -sfn "${OT_TEST_INSTALL:-/mnt/c/VSCode/THPS2/THPSource2-test}/Data/Unpacked" $d/Data/Unpacked   # the trick list (TRICKS.BIN) for the Tricks page
cp build/hooks/kits64/THPSource2.exe $d/
cp build/release/thpsource2-win64/Build/SDL3.dll $d/Build/
cp .tools/ffmpeg/x86_64/bin/*.dll $d/Build/   # FFmpeg, for the films of THPS2 and THPS1 (Movies)
rm -f $d/Saves/trophies.tsv $d/Saves/TEST.SAV $d/Saves/stats.tsv $d/Saves/arcade_career4.tsv $d/Saves/arcade_career.tsv $d/Data/Imported $d/shot.bmp
[ -z "$IMPORTED" ] || ln -sfn "$(realpath "$IMPORTED")" $d/Data/Imported
[ -z "$CAREER4" ] || cp "$CAREER4" $d/Saves/arcade_career4.tsv
[ -z "$CAREER" ] || cp "$CAREER" $d/Saves/arcade_career.tsv
[ -z "$SAVE" ] || cp "$SAVE" $d/Saves/TEST.SAV
[ -z "$TROPHIES" ] || [ "$TROPHIES" = none ] || cp "$TROPHIES" $d/Saves/trophies.tsv
[ -z "$SCORES" ] || rm -f $d/Saves/highscores.tsv
[ -z "$SCORES" ] || [ "$SCORES" = none ] || cp "$SCORES" $d/Saves/highscores.tsv
[ -z "$INI" ] || { mkdir -p $d/Config; cp "$INI" $d/Config/THPSource2.ini; }
[ "$1" = none ] || cp "$1" $d/Saves/stats.tsv
WINEDEBUG=-all timeout 60 xvfb-run -a -s "-screen 0 ${XVFB_SCREEN:-1600x1200x24}" wine $d/THPSource2.exe --size "${4:-1280,800}" --page "$2" ${HOVER:+--hover "$HOVER"} ${KEYS:+--keys "$KEYS"} \
    --screenshot "$(winepath -w $d/shot.bmp 2>/dev/null)" > $d/shot.log 2>&1 || true
.tools/venv/bin/python "$here/bmp2png.py" $d/shot.bmp "$3" && echo "saved $3"
