#!/bin/bash
# check.sh build | play IMPORTED MOVIES | compare IMPORTED FFMPEG | sofdec IMPORTED FFMPEG FILES: the Films page's films (check.cpp says what each does), after `tony linux build`.
# IMPORTED: a Data/Imported; MOVIES: the PC game's med/Movies; FFMPEG: an ffmpeg with the psxstr demuxer (a Windows ffmpeg.exe works; the shipped FFmpeg has none).
# FILES: the Dreamcast disc's own files (scripts/play/dc/list_disc.py --unpack), whose .SFD the imported films are compared with. A folder left out: "-".
# Output in build/play/films/. Reads the films only.
set -e
cd "$(dirname "$0")/../../.."
out=build/play/films; mkdir -p $out/shots
sdl=.tools/linux/sdl3; ff=.tools/ffmpeg/linux-x86_64/lib; l=src/launcher/thpsource2
export LD_LIBRARY_PATH=$PWD/$sdl/lib:$PWD/$ff OPENTONY_FFMPEG_DIR=$PWD/$ff
case $1 in
build)
    g++ -std=c++20 -O2 -Wall -Wextra -include src/platform/posix_compat.h -Isrc -Isrc/hal -Isrc/platform -I$l/core -I$l/app -I$sdl/include \
        scripts/play/films/check.cpp $l/app/film_player.cpp $l/app/film_reader.cpp $l/core/psx_film.cpp \
        build/linux/libopentony_movie_source.a build/linux/libopentony_platform.a -L$sdl/lib -lSDL3 -ldl -lpthread -o $out/check ;;
play)   # twelve at once: each waits for its film's clock most of the time
    { for f in "$2"/THPS*/films/*.str; do echo "psx|$f|$(basename "$(dirname "$(dirname "$f")")")_$(basename "$f" .str)"; done
      for f in "$3"/*.dat; do echo "ffmpeg|$f|THPS2_$(basename -- "$f" .dat)"; done
      for f in "$2"/THPS1/films/*.sfd; do echo "ffmpeg|$f|THPS1_$(basename "$f" .sfd)"; done; } | grep -v '\*' |
        xargs -d '\n' -P 8 -I{} bash -c 'IFS="|" read -r k f n <<< "{}"; '$out'/check play $k "$f" '$out'/shots/$n.rgba' > $out/play.txt || true
    grep -c '^ok' $out/play.txt; grep -v '^ok' $out/play.txt || echo "none to look at" ;;
compare)
    export FFMPEG=$3
    one() {
        n=$(basename "$(dirname "$(dirname "$1")")")_$(basename "$1" .str); t=build/play/films/$n
        # raw 2352-byte sectors (sync and header put back), as the demuxer wants them
        .tools/venv/bin/python -I scripts/play/films/raw_sectors.py "$1" $t.raw.str
        in=$t.raw.str; pcm=$t.pcm; case $FFMPEG in *.exe) in=$(wslpath -w $in); pcm=$(wslpath -w $t.pcm 2>/dev/null || echo "$(wslpath -w "$(dirname $t)")\\$n.pcm");; esac
        "$FFMPEG" -v error -y -i "$in" -vn -f s16le "$pcm" < /dev/null
        "$FFMPEG" -v error -i "$in" -an -fps_mode passthrough -f rawvideo -pix_fmt yuvj420p - < /dev/null | build/play/films/check compare "$1" - $t.pcm || true
        rm -f $t.raw.str $t.pcm
    }
    export -f one
    ls "$2"/THPS*/films/*.str | xargs -d '\n' -P 6 -I{} bash -c 'one "{}"' > $out/compare.txt
    grep -c '^ok' $out/compare.txt; grep -v '^ok' $out/compare.txt || echo "none differ" ;;
sofdec)
    export FFMPEG=$3 FILES=$4
    one() {
        n=$(basename "$1" .sfd); t=build/play/films/$n.pcm; in=$FILES/$(echo "$n" | tr a-z A-Z).SFD; pcm=$t
        case $FFMPEG in *.exe) in=$(wslpath -w "$in"); pcm=$(wslpath -w "$(dirname $t)")\\$n.pcm;; esac
        rm -f $t; "$FFMPEG" -v error -y -i "$in" -vn -f s16le "$pcm" < /dev/null 2> /dev/null || rm -f $t   # (one has no sound)
        "$FFMPEG" -v error -i "$in" -an -fps_mode passthrough -f rawvideo -pix_fmt yuv420p - < /dev/null | build/play/films/check sofdec "$1" - $t || true
        rm -f $t
    }
    export -f one
    ls "$2"/THPS1/films/*.sfd | xargs -d '\n' -P 6 -I{} bash -c 'one "{}"' > $out/sofdec.txt
    grep -c '^ok' $out/sofdec.txt; grep -v '^ok' $out/sofdec.txt || echo "none differ" ;;
*) sed -n 2,5p "$0"; exit 2 ;;
esac
