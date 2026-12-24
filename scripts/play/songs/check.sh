#!/bin/bash
# check.sh INSTALL (about a minute): every song of the launcher's music player (check.cpp) from INSTALL/Data and INSTALL/Mods/Music, after `tony linux build`. Reads only. Output: build/play/songs/check.txt
set -e
cd "$(dirname "$0")/../../.."
out=build/play/songs; mkdir -p $out
sdl=.tools/linux/sdl3; ff=.tools/ffmpeg/linux-x86_64/lib; l=src/launcher/thpsource2
export LD_LIBRARY_PATH=$PWD/$sdl/lib:$PWD/$ff OPENTONY_FFMPEG_DIR=$PWD/$ff
i="-include src/platform/posix_compat.h -Isrc -Isrc/hal -Isrc/platform -I$l/core -I$l/app -I$sdl/include"
sources="scripts/play/songs/check.cpp $l/app/song_player.cpp $l/core/song_library.cpp src/runtime/level_set.cpp src/runtime/thps1_data.cpp"
rm -f $out/*.o
printf '%s\n' $sources | xargs -P 5 -I{} sh -c "g++ -std=c++20 -O2 -Wall -Wextra $i -c {} -o $out/\$(basename {} .cpp).o"
g++ $out/*.o build/linux/libopentony_movie_source.a build/linux/libopentony_platform.a -L$sdl/lib -lSDL3 -ldl -lpthread -o $out/check
{ find "$1"/Data/Imported/*/music \( -name '*.xa' -o -name '*.adx' \) -printf 'xa|%p\n'
  find "$1/Data/Game/Music" "$1/Mods/Music" \( -iname 'ltix[1-3]?.dat' -o -iname '*.bik' \) -printf 'bink|%p\n'; } |
    xargs -d '\n' -P 16 -I{} bash -c 'IFS="|" read -r k f <<< "{}"; '$out'/check $k "$f"' > $out/check.txt || true
grep -c '^ok' $out/check.txt; grep -v '^ok' $out/check.txt || echo "none to look at"
