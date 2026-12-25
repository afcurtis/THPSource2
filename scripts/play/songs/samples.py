"""samples.py: the custom soundtrack's test files in build/play/songs/samples (good/ and bad/), every format it plays. Needs, once, in build/play/songs/enc: an ffmpeg with encoders built from
the pinned source and `pip install --target py lameenc soundfile` (enc.sh). Each good file is 8 s of a tone that goes up every second (left 400, 500 .. 1100 Hz, right a third of the loudness), so songs/files.cpp can tell the pitch
and where a jump landed."""
import math
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BASE = ROOT / "build/play/songs"
ENC = BASE / "enc"
sys.path.insert(0, str(ENC / "py"))
import lameenc
import soundfile

SECONDS = 8


def tone(rate: int, channels: int, level: float = 0.5) -> list[float]:
    out, phase = [], 0.0
    for n in range(rate * SECONDS):
        phase += 2 * math.pi * (400 + 100 * (n // rate)) / rate
        value = level * math.sin(phase)
        out += [value] if channels == 1 else [value, value / 3] + [0.0] * (channels - 2)
    return out


def wav(path: Path, rate: int, channels: int, level: float = 0.5) -> Path:
    data = b"".join(struct.pack("<h", round(v * 32767)) for v in tone(rate, channels, level))
    head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, channels, rate, rate * channels * 2, channels * 2, 16, b"data", len(data))
    path.write_bytes(head + data)
    return path


def ffmpeg(*args) -> None:
    subprocess.run([str(ENC / "ffmpeg"), "-v", "error", "-y", *map(str, args[:-1]), "-strict", "-2", str(args[-1])], check=True)


def mp3(path: Path, rate: int, channels: int, vbr: bool, level: float = 0.5) -> Path:
    encoder = lameenc.Encoder()
    encoder.set_in_sample_rate(rate)
    encoder.set_channels(channels)
    encoder.silence()
    if vbr:
        encoder.set_vbr(4)
        encoder.set_vbr_quality(4)
    else:
        encoder.set_bit_rate(160)
    pcm = b"".join(struct.pack("<h", round(v * 32767)) for v in tone(rate, channels, level))
    path.write_bytes(bytes(encoder.encode(pcm)) + bytes(encoder.flush()))
    return path


def main() -> None:
    out, tmp = BASE / "samples", BASE / "samples/tmp"
    shutil.rmtree(out, ignore_errors=True)
    good, bad = out / "good", out / "bad"
    for folder in (good, bad, tmp):
        folder.mkdir(parents=True)
    cd, dat, mono, hires = wav(tmp / "cd.wav", 44100, 2), wav(tmp / "dat.wav", 48000, 2), wav(tmp / "mono.wav", 22050, 1), wav(tmp / "hires.wav", 96000, 2)
    six = wav(tmp / "six.wav", 48000, 6)
    art = tmp / "art.jpg"
    ffmpeg("-f", "lavfi", "-i", "color=red:s=64x64:d=0.04", "-frames:v", "1", "-update", "1", art)
    tags = lambda title, band: ["-metadata", f"title={title}", "-metadata", f"artist={band}"]
    raw = mp3(tmp / "cbr.mp3", 44100, 2, False)
    ffmpeg("-i", raw, "-i", art, "-map", "0:a", "-map", "1:v", "-c", "copy", "-id3v2_version", "3", "-disposition:v", "attached_pic", *tags("Tagged MP3", "The Encoders"), good / "a mp3 with art.mp3")
    shutil.copy(mp3(tmp / "vbr.mp3", 44100, 1, True), good / "04 - No Tags - Mono VBR.mp3")
    ffmpeg("-i", dat, "-i", art, "-map", "0:a", "-map", "1:v", "-c:a", "aac", "-c:v", "copy", "-disposition:v", "attached_pic", "-f", "ipod", *tags("Tagged M4A", "The Encoders"), good / "b.m4a")
    ffmpeg("-i", cd, "-c:a", "aac", good / "c raw.aac")
    ffmpeg("-i", cd, "-c:a", "alac", "-f", "ipod", *tags("Apple Lossless", "The Encoders"), good / "d alac.m4a")
    ffmpeg("-i", hires, "-c:a", "flac", "-sample_fmt", "s32", *tags("Caf\u00e9 \u2019Til Dawn \u6771\u4eac", "Bj\u00f6rk \u0141\u00f3d\u017a"), good / "e 24-bit 96k \u00e9\u6771.flac")
    ffmpeg("-i", six, "-c:a", "flac", good / "f six channels.flac")
    ffmpeg("-i", cd, "-c:a", "vorbis", *tags("Tagged Ogg", "The Encoders"), good / "g.ogg")
    data, rate = soundfile.read(dat)   # (libsndfile's libopus: FFmpeg's own Opus encoder garbles a plain tone)
    with soundfile.SoundFile(good / "h.opus", "w", rate, 2, format="OGG", subtype="OPUS") as song:
        song.title, song.artist = "Tagged Opus", "The Encoders"
        song.write(data)
    ffmpeg("-i", cd, *tags("Tagged WAV", "The Encoders"), good / "i.wav")
    ffmpeg("-i", hires, "-c:a", "pcm_s24le", good / "j 24-bit.wav")
    ffmpeg("-i", mono, "-c:a", "pcm_u8", good / "k mono 8-bit.wav")
    ffmpeg("-i", cd, "-c:a", "wmav2", *tags("Tagged WMA", "The Encoders"), good / "l.wma")
    ffmpeg("-i", cd, "-c:a", "pcm_s16be", *tags("Tagged AIFF", "The Encoders"), good / "m.aiff")
    ffmpeg("-i", cd, "-c:a", "flac", "-metadata", "REPLAYGAIN_TRACK_GAIN=-6.02 dB", "-metadata", "REPLAYGAIN_TRACK_PEAK=0.5", good / "n replaygain.flac")

    (bad / "0 empty.mp3").write_bytes(b"")
    (bad / "0 text.mp3").write_text("not a song\n" * 500)
    (bad / "1 noise.flac").write_bytes(bytes((n * 7919 >> 3) & 0xFF for n in range(100000)))
    (bad / "2 no index.m4a").write_bytes((good / "d alac.m4a").read_bytes()[:200000])
    half = bytearray(raw.read_bytes())
    half[40000:60000] = bytes((n * 104729 >> 5) & 0xFF for n in range(20000))
    (out / "damaged middle.mp3").write_bytes(half)
    shutil.rmtree(tmp)
    print("\n".join(sorted(str(p.relative_to(out)) for p in out.rglob("*") if p.is_file())))


if __name__ == "__main__":
    main()
