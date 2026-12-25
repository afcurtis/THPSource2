"""The invisible walls over the lips that the golf cart passes (KartPlay::query, open_beyond), found from the level files alone: python scripts/play/qs/lip_walls.py FILE.PSX [...]

Each unseen lip face (the file's 0x80, surface 0x40) is tried at its middle, 100 over its foot, as the game tries it. A line a file: how many hold and how many open, and every open one past which the
ground ends with no wall before it (looked for up to 3000 out). The skater goes through every such wall in the air, so these are places he can reach too."""

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path.home() / "THPSource2"))
from tony.assets import PsxArchive

ROOM, DROP = 330.0, 1500.0


def triangles(archive):
    corners, normals, flags = [], [], []
    for o in archive.objects:
        m, at = archive.models[o.model_index], np.array(o.position) / 4096
        for f in m.faces:
            if f.surface_flags & 3 in (1, 2):   # not solid
                continue
            v = [at + m.vertices[i] for i in f.vertex_indices]
            for t in ((0, 1, 2),) if f.base_flags & 0x10 else ((0, 1, 2), (1, 3, 2)):
                corners.append([v[k] for k in t])
                normals.append(np.array(m.normals[f.normal_index]) / 4096)
                flags.append((f.base_flags & 0x80 != 0, f.surface_flags & 0x40 != 0))
    return np.array(corners), np.array(normals), np.array(flags)


class Level:
    def __init__(self, path):
        self.c, self.n, self.f = triangles(PsxArchive.read(path))
        self.e1, self.e2 = self.c[:, 1] - self.c[:, 0], self.c[:, 2] - self.c[:, 0]

    def first(self, a, b, lips=True):
        """The first face on the line a..b, met from its normal's side: (share of the line, normal) or None"""
        d = b - a
        with np.errstate(all="ignore"):
            p = np.cross(d, self.e2)
            det = (self.e1 * p).sum(1)
            t = a - self.c[:, 0]
            u = (t * p).sum(1) / det
            q = np.cross(t, self.e1)
            v = (q * d).sum(1) / det
            s = (self.e2 * q).sum(1) / det
            ok = (np.abs(det) > 1e-6) & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (s >= 0) & (s <= 1) & (self.n @ d < 0)
        if not lips:
            ok &= ~self.f[:, 1]
        if not ok.any():
            return None
        k = np.where(ok, s, 9).argmin()
        return s[k], self.n[k]

    def open_beyond(self, at, out):
        if self.first(at - out * 4, at + out * ROOM, False) or self.first(at + out * 4, at + out * ROOM):
            return False
        for far in (0.4 * ROOM, ROOM):
            hit = self.first(at + out * far, at + out * far + np.array([0, DROP, 0]))
            if hit is None or hit[1][1] > -0.5:
                return False
        return True


for name in sys.argv[1:]:
    level = Level(Path(name).resolve())
    held, opened, ways_out, seen = 0, 0, [], set()
    for k in np.nonzero(level.f[:, 0] & level.f[:, 1])[0]:
        c, n = level.c[k], level.n[k]
        middle = c.mean(0)
        middle[1] = c[:, 1].max() - 100
        out = np.array([-n[0], 0, -n[2]])
        key = tuple(np.round(middle / 50))
        if key in seen or np.linalg.norm(out) < 0.5:
            continue
        seen.add(key)
        out /= np.linalg.norm(out)
        if not level.open_beyond(middle, out):
            held += 1
            continue
        opened += 1
        wall = level.first(middle + out * 4, middle + out * 3000)
        for far in np.arange(ROOM, 3000 * (wall[0] if wall else 1), 110):
            if level.first(middle + out * far, middle + out * far + np.array([0, 6000, 0])) is None:
                ways_out.append(f"{middle.round().astype(int).tolist()} towards {out.round(2).tolist()} at {far:.0f}")
                break
    print(f"{Path(name).stem}: {held} hold, {opened} open, ground ends past {len(ways_out)} {ways_out[:6]}", flush=True)
