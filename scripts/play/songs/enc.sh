#!/bin/bash
# enc.sh: the encoders samples.py needs, once (a minute): an ffmpeg of the pinned source with encoders, and LAME's Python module. For tests only, never shipped. In build/play/songs/enc
set -e
cd "$(dirname "$0")/../../.."
src=$PWD/.tools/ffmpeg/src/ffmpeg-8.1.3 python=$PWD/.tools/venv/bin/python
mkdir -p build/play/songs/enc && cd build/play/songs/enc
"$src/configure" --disable-everything --disable-autodetect --disable-doc --disable-network --disable-asm --disable-ffplay \
    --enable-encoder=aac,alac,flac,vorbis,opus,wmav2,'pcm_*',mjpeg --enable-muxer=image2,ipod,adts,flac,ogg,opus,wav,asf,aiff,mp3 --enable-demuxer=wav,mp3,aac,mov,flac,ogg,image2 \
    --enable-decoder=mp3float,aac,flac,'pcm_*',mjpeg,wrapped_avframe,rawvideo --enable-parser=mpegaudio,aac,flac,opus,vorbis,mjpeg --enable-filter='aresample,aformat,anull,format,scale,null,color' --enable-swscale --enable-indev=lavfi --enable-protocol=file
make -j"$(nproc)"
"$python" -m pip install --target py lameenc soundfile
