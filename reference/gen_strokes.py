"""Generate random mouse-like stroke files in the engine's format, for stroke-count scaling.

Every stroke is a segment brush (0) with r = 0.03 m (what a mouse drag records), 0.3 to 2 m
long in a random direction, both ends inside its surface's tray. Deterministic per seed.

    python3 reference/gen_strokes.py --layout spread --count 1000 --out report/strokes/x.txt

Layouts:
  spread  each stroke on one of the 4 surfaces, picked uniformly
  back    all strokes on the back wall (surface 1), which fills the centre of the default view
"""

import argparse
import os

import numpy as np

# Tray extents (u, v) in metres, by surface id: floor, back wall, left wall, curved wall.
TRAYS = {
    0: (11.31, 11.31),
    1: (8.0, 4.0),
    2: (8.0, 4.0),
    3: (8.89, 4.0),
}
LAYOUTS = {"spread": (0, 1, 2, 3), "back": (1,)}
TINE_RADIUS = 0.03
LENGTH = (0.3, 2.0)


def generate(layout, count, seed=0):
    """count strokes as (surface, brush, ax, ay, bx, by, r, extra) tuples, oldest first."""
    rng = np.random.default_rng([seed, count, sorted(LAYOUTS).index(layout)])
    surfaces = LAYOUTS[layout]
    strokes = []
    while len(strokes) < count:
        s = surfaces[rng.integers(len(surfaces))]
        size = np.array(TRAYS[s])
        a = rng.uniform(0.0, 1.0, 2) * size
        angle = rng.uniform(0.0, 2.0 * np.pi)
        b = a + rng.uniform(*LENGTH) * np.array([np.cos(angle), np.sin(angle)])
        if np.all(b >= 0.0) and np.all(b <= size):  # redraw drags that leave the tray
            strokes.append((s, 0, a[0], a[1], b[0], b[1], TINE_RADIUS, 0.0))
    return strokes


def write(path, strokes, comment=""):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w") as f:
        f.write(f"# {comment}\n" if comment else "")
        f.write("# surface brush ax ay bx by r extra   (tray metres; oldest first)\n")
        for s, brush, ax, ay, bx, by, r, extra in strokes:
            f.write(f"{s} {brush} {ax:.6f} {ay:.6f} {bx:.6f} {by:.6f} {r:g} {extra:g}\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--layout", choices=sorted(LAYOUTS), default="spread")
    ap.add_argument("--count", type=int, required=True)
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    write(a.out, generate(a.layout, a.count, a.seed),
          f"gen_strokes.py --layout {a.layout} --count {a.count} --seed {a.seed}")


if __name__ == "__main__":
    main()
