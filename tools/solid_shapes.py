#!/usr/bin/env python3
"""The boxes of a solid BigDecor for avatars3d/objects/solid.txt, measured from its model.

    python3 tools/solid_shapes.py 26 [27 ...]

prints a "box" line for each half block of height, over the model's vertices in it as the game draws
the icon (icons.txt: its yaw, flip and offset; standing on the cell's floor). A slice without vertices
(along a trunk) takes the smaller of its neighbours'; one thinner than 0.05 blocks (a flat leaf) has no
box. For a new decor in kSolidBigDecorIcons, or a deliberate change of what is solid: the lines of a
decor that is there already decide how the worlds play, so after changing them play the worlds that
have it again (tools/autoplay_all.sh, tools/verify_demos.sh).
"""

import argparse
import math
import sys
from pathlib import Path

import numpy as np

OBJECTS = Path(__file__).resolve().parents[1] / "avatars3d" / "objects"
VERTEX = np.dtype([("pos", "<f4", 3), ("rest", "V40")])  # tools/rd4_to_gltf/export_model.py
SLICE = 0.5
THIN = 0.05


def measure(folder: Path, line: str) -> list[tuple]:
    """[(min X, max X, min Y, max Y, min Z, max Z)] of a model as an "icon" line of its icons.txt draws it."""
    f = line.split()
    mirror, yaw, pixels, dx, dy = int(f[4]), math.radians(float(f[5])), int(f[7]), int(f[8]), int(f[9])
    points = np.concatenate([np.fromfile(p, dtype=VERTEX)["pos"] for p in sorted(folder.glob("*.verts.bin"))]).astype(float)
    x = points[:, 0] * math.cos(yaw) + points[:, 2] * math.sin(yaw)
    y = points[:, 1]
    z = -points[:, 0] * math.sin(yaw) + points[:, 2] * math.cos(yaw)
    if mirror == 1:
        x = -x - 1 / 64
    elif mirror == 2:
        y = -y + 1 / 64
    x = x + dx / 64
    y = y - dy / 64 + (pixels or 128) / 128
    count = max(1, math.ceil(max(0.0, float(y.max())) / SLICE))
    level = np.clip(np.floor(y / SLICE).astype(int), 0, count - 1)
    slices = [(x[level == k].min(), x[level == k].max(), z[level == k].min(), z[level == k].max())
              if (level == k).any() else None for k in range(count)]

    def nearest(k: int):
        for distance in range(1, count):
            near = [slices[n] for n in (k - distance, k + distance) if 0 <= n < count and slices[n] is not None]
            if near:
                return min(near, key=lambda b: (b[1] - b[0]) * (b[3] - b[2]))
        return None

    boxes = [s or nearest(k) for k, s in enumerate(slices)]
    return [(b[0], b[1], SLICE * k, SLICE * (k + 1), b[2], b[3]) for k, b in enumerate(boxes)
            if b is not None and b[1] - b[0] >= THIN and b[3] - b[2] >= THIN]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("icons", nargs="+", type=int, help="explo.png's icons")
    for icon in ap.parse_args().icons:
        found = [(d, line) for d in sorted(p for p in OBJECTS.iterdir() if p.is_dir())
                 for line in (d / "icons.txt").read_text().splitlines() if line.startswith(f"icon explo {icon} ")]
        if not found:
            print(f"no model draws explo icon {icon}", file=sys.stderr)
            return 1
        for box in measure(*found[0]):
            print(f"box {icon} " + " ".join(f"{v:.6g}" for v in box))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
