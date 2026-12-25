#!/bin/bash
# files.sh [win]: every sound format of the custom soundtrack (samples.py's files) through the build's own decoder (files.cpp): the Linux build's, or with `win` the 64-bit Windows one's under Wine.
# After `tony linux build` or `tony hooks build --arch 64`. A bad/ file must say NONE. Output: build/play/songs/files.txt or files-win.txt
cd "$(dirname "$0")/../../.."
out=build/play/songs; samples=$out/samples
[ -d $samples/good ] || .tools/venv/bin/python scripts/play/songs/samples.py > /dev/null
if [ "$1" = win ]; then
    cxx=$(ls -d .tools/*/bin/x86_64-w64-mingw32-clang++ .tools/*/*/bin/x86_64-w64-mingw32-clang++ 2>/dev/null | head -1)
    "$cxx" -std=c++20 -O2 -municode -DOT_WMAIN -static -Isrc -Isrc/hal scripts/play/songs/files.cpp build/hooks/kits64/libopentony_movie_source.a -o $out/files.exe || exit 1
    OPENTONY_FFMPEG_DIR=$(winepath -w .tools/ffmpeg/x86_64/bin) WINEDEBUG=-all wine $out/files.exe $samples/*/* $samples/*.mp3 > $out/files-win.txt 2> $out/files-win.log
    sed "s#$samples/##" $out/files-win.txt
else
    g++ -std=c++20 -O2 -Wall -Wextra -Isrc -Isrc/hal scripts/play/songs/files.cpp build/linux/libopentony_movie_source.a build/linux/libopentony_platform.a -ldl -lpthread -o $out/files || exit 1
    ff=$PWD/.tools/ffmpeg/linux-x86_64/lib
    OPENTONY_FFMPEG_DIR=$ff LD_LIBRARY_PATH=$ff $out/files $samples/*/* $samples/*.mp3 > $out/files.txt 2> $out/files.log
    sed "s#$samples/##" $out/files.txt
fi
