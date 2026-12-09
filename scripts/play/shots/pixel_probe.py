"""Night/daylight fixes (2026-12-05): a pixel probe in the GL backend, NOT for commit: which draws cover a pixel (texture key, flags, blend, depth, colour).

python scripts/play/shots/pixel_probe.py apply     puts pixel_probe.inc into src/hal/sdl/sdl_video_gl.cpp (the key comes from lit_classify, so OT_ATMOSPHERE must be set)
python scripts/play/shots/pixel_probe.py remove    git checkout of that file (any other change to it is lost: commit or stash first)
Then `ninja -C build/hooks/kits opentony_spike_video` and run with OT_PIXEL_PROBE="x,y;x,y" (the game's 640 x 480 pixels) and OT_PIXEL_PROBE_FRAMES=a-b (presents):
`probe f=N p=I key=... tex=... flags=... blend=src/dst/op z=... c=... lit=...` lines in the run's output, every draw over the pixel, hidden ones too (z: the larger is the nearer).
replay/run_folder.sh puts a player's run at the frame of their screenshot.
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / "src/hal/sdl/sdl_video_gl.cpp"
if sys.argv[1:] == ["remove"]:
    subprocess.run(["git", "checkout", "--", str(SRC)], cwd=ROOT, check=True)
    sys.exit(0)
s = SRC.read_bytes().decode("latin-1")
if "probe_draw" in s:
    sys.exit("already applied")
inc = (Path(__file__).parent / "pixel_probe.inc").read_text().replace("g_textures[state->texture].key", "g_probe_keys[state->texture]")
edits = [
    ("// Whether a whole upload is a light source (W4)", "unsigned long long g_probe_keys[kMaxTextures];\n// Whether a whole upload is a light source (W4)"),
    ("    int lit = 0;\n", "    g_probe_keys[&texture - g_textures] = key;\n    int lit = 0;\n"),
    ("void OT_HAL_CALL video_draw(const OtHalDrawState *state, uint32_t topology, const OtHalVertex *vertices, uint32_t count) {\n",
     inc + "\nvoid OT_HAL_CALL video_draw(const OtHalDrawState *state, uint32_t topology, const OtHalVertex *vertices, uint32_t count) {\n    probe_draw(state, topology, vertices, count);\n"),
    ("void OT_HAL_CALL video_present(void) {\n", "void OT_HAL_CALL video_present(void) {\n    ++g_probe_frame;\n"),
]
for old, new in edits:
    if s.count(old) != 1:
        sys.exit(f"anchor not found once: {old[:60]!r}")
    s = s.replace(old, new)
SRC.write_bytes(s.encode("latin-1"))
print("applied: build with ninja -C build/hooks/kits opentony_spike_video")
