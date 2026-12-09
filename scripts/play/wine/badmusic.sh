#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/wine"  # outputs stay in build/ (scripts/play/README.md)
# songs that cannot be played: one bad file beside a good one, and a folder of bad files only (the game's own music should play)
cd $HOME/THPSource2
PY=.tools/venv/bin/python
bash tony.sh hooks build > build/play/wine/badmusic_b32.log 2>&1 || { tail -20 build/play/wine/badmusic_b32.log; exit 1; }
bash tony.sh hooks build --arch 64 > build/play/wine/badmusic_b64.log 2>&1 || { tail -20 build/play/wine/badmusic_b64.log; exit 1; }
rm -rf build/play/wine/mixmusic build/play/wine/allbad
mkdir -p build/play/wine/mixmusic build/play/wine/allbad
head -c 300000 /dev/urandom > build/play/wine/mixmusic/AAA-Broken.bik
cp "${OT_TEST_INSTALL:?set OT_TEST_INSTALL to the test install (AGENTS.local.md)}/Mods/Music/2001-THPS3-Trax/Adolescents-Amoeba.bik" build/play/wine/mixmusic/BBB-Good.bik
head -c 200000 /dev/urandom > build/play/wine/allbad/One-Broken.bik
head -c 200000 /dev/urandom > build/play/wine/allbad/Two-Broken.bik
echo "== one bad, one good"
$PY scripts/play/wine/badmusic.py mix mixmusic 2>&1 | grep -v No-CD
echo "== all bad"
$PY scripts/play/wine/badmusic.py allbad allbad 2>&1 | grep -v No-CD
