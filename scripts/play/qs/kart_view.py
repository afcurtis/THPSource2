"""The made golf cart (src/runtime/kart_model.cpp) without the game: python scripts/play/qs/kart_view.py [PAINT ...] [--steer RADIANS] [--head]

--head: the driver alone from six sides (behind, side, half from behind, half from the front, front, above), close up. One paint: six views (behind, side, from behind above, from the front, below, on its roof); several (or `all`): one view of each. Makes the file with opentony_kart_model_test --make from the
extracted C_KART.PSX and draws it with its faces' own sides, so a hole or a face turned the wrong way shows. Writes build/play/qs/kart_view.png."""

import math
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path.home() / "THPSource2"
sys.path.insert(0, str(ROOT))
from tony.assets import PsxArchive

PAINTS = ["cream", "red", "blue", "green", "yellow", "orange", "pink", "black"]
WHEELS = [(60, 84.4, -93.5), (-60, 84.4, -93.5), (60, 84.4, 80.5), (-60, 84.4, 80.5)]
W = 400


def turn_y(a):
    return np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])


def load(paint, steer, only=None):
    out = ROOT / "build/play/qs/kart_view.psx"
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([ROOT / "build/native/opentony_kart_model_test", "--make", ROOT / "build/assets/all-pkr/files/data/C_KART.PSX", paint, out], check=True)
    archive, data = PsxArchive.read(out), out.read_bytes()
    pictures = {}
    for t in archive.textures:
        palette = archive.palettes4[t.palette_name]
        row = (t.width + 3) // 4 * 2
        at = t.offset + 20
        index = np.array([[data[at + y * row + x // 2] >> (4 * (x & 1)) & 15 for x in range(t.width)] for y in range(t.height)])
        table = np.array([[(c & 31) * 8, (c >> 5 & 31) * 8, (c >> 10 & 31) * 8, c != 0x7C1F] for c in palette])
        pictures[t.name_index] = table[index]
    tag = next(t for t in archive.tags if t.tag_type == 0x73424752)
    ramp = np.frombuffer(data[tag.offset + 8 : tag.offset + 8 + tag.size], np.uint8).reshape(-1, 4)[:, :3]
    faces = []
    for number, m in enumerate(archive.models):
        places = [(np.eye(3), np.zeros(3))]
        if number == 0:
            places = [((turn_y(steer) if k < 2 else np.eye(3)) @ (np.eye(3) if k % 2 == 0 else turn_y(math.pi)), np.array(p)) for k, p in enumerate(WHEELS)]
        elif number == 1:
            places = [(np.eye(3), np.array([32.4, -5.8, -35.05]))]
        elif number == 3:
            continue
        if only is not None and number != only:
            continue
        vertices = np.array(m.vertices, float) / 16
        colour_at = m.offset + 28 + 8 * (len(m.vertices) + len(m.normals))
        for f in m.faces:
            colours = ramp[list(data[colour_at + 8 : colour_at + 12])].astype(float) / 128
            colour_at += data[colour_at + 2] | data[colour_at + 3] << 8
            raw = [x for p in zip(*f.uvs) for x in p]
            for r, p in places:
                faces.append(((vertices[list(f.vertex_indices)] @ r.T) + p, [(raw[2 * k], raw[2 * k + 1]) for k in range(4)], colours, f.base_flags & 0x10, pictures[f.texture_index]))
    return faces


def view(faces, yaw, pitch, wide=290, middle=(0, 16, 0)):
    a, b = math.radians(yaw), math.radians(pitch)
    r = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]]) @ turn_y(a)
    s = W / wide
    im = np.full((W, W, 3), (150, 90, 160), np.uint8)
    depth = np.full((W, W), 1e9)
    for corners, uv, colours, three, picture in faces:
        p = (corners - np.array(middle)) @ r.T
        for tri in ((0, 1, 2),) if three else ((0, 1, 2), (1, 3, 2)):
            q = p[list(tri)]
            x, y = W / 2 + q[:, 0] * s, W / 2 + q[:, 1] * s
            d = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if d < 1e-6:   # turned away
                continue
            x0, x1, y0, y1 = int(max(0, x.min())), int(min(W - 1, x.max() + 1)), int(max(0, y.min())), int(min(W - 1, y.max() + 1))
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
            w1 = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / d
            w2 = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / d
            w = (1 - w1 - w2, w1, w2)
            z = sum(k * v for k, v in zip(w, q[:, 2]))
            ok = (w[0] >= -1e-3) & (w1 >= -1e-3) & (w2 >= -1e-3) & (z < depth[y0 : y1 + 1, x0 : x1 + 1])
            u = np.round(sum(k * uv[t][0] for k, t in zip(w, tri))).astype(int) % picture.shape[1]
            v = np.round(sum(k * uv[t][1] for k, t in zip(w, tri))).astype(int) % picture.shape[0]
            texel = picture[v, u]
            ok &= texel[..., 3] > 0
            light = sum(k[..., None] * colours[t] for k, t in zip(w, tri))
            im[y0 : y1 + 1, x0 : x1 + 1][ok] = np.clip(texel[..., :3] * light, 0, 255).astype(np.uint8)[ok]
            depth[y0 : y1 + 1, x0 : x1 + 1][ok] = z[ok]
    return im


args = sys.argv[1:]
steer = 0.0
if "--steer" in args:
    at = args.index("--steer")
    steer = float(args[at + 1])
    del args[at : at + 2]
head = "--head" in args
args = [a for a in args if a != "--head"]
paints = PAINTS if args == ["all"] else args or ["cream"]
if head:
    made = load(paints[0], steer, only=2)
    tiles = [view(made, *v, wide=75, middle=(33, -40, 20)) for v in ((0, 0), (90, 0), (35, 15), (215, 15), (180, 0), (0, -80))]
elif len(paints) == 1:
    made = load(paints[0], steer)
    tiles = [view(made, *v) for v in ((0, 0), (90, 0), (35, 20), (215, 20), (35, -35), (150, -55))]
else:
    tiles = [view(load(p, steer), 215 if n % 2 else 325, 18) for n, p in enumerate(paints)]
columns = 3 if len(tiles) == 6 else 4
while len(tiles) % columns:
    tiles.append(np.zeros_like(tiles[0]))
Image.fromarray(np.vstack([np.hstack(tiles[k : k + columns]) for k in range(0, len(tiles), columns)])).save(ROOT / "build/play/qs/kart_view.png")
print(ROOT / "build/play/qs/kart_view.png")
