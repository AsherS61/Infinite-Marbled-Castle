"""Python reference for the Mixwell marbling in shaders/marble.glsl.

A direct numpy port, in float64, of the parts of the authors' MixwellBrush.glsl we use
(rdLine1DS, rdLine, rdNonpareil, the adaptive-midpoint Mixwell brush behind rdSegment) and
of our base paint (shaders/mixwell_paint.glsl). Strokes come from a stroke file in the
engine's format (reference/test_strokes.txt by default), the same file the engine loads with
--opt strokes=FILE, so GPU and reference always share one scene.

The reverse-drift functions are translated from MixwellBrush.glsl, MIT licensed,
Copyright (c) 2026 Doug L. James and Ethan James (github.com/dougjam/mixwell-2026 @ cd55250).

Run as a script to render one surface's tray region to a PNG at high supersampling:
    python3 reference/mixwell_ref.py --out report/ref_tray.png
(--ground stone for the engine's default room, whose design --opt savestrokes= writes out).
"""

import argparse
import os
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHADERS = os.path.join(ROOT, "shaders")

# --- constants mirrored from the GLSL ---------------------------------------------------

RDSEGMENT_MASK_R_FACTOR = 10.0  # mixwell_brush.glsl
MW_COMB_PASSES = 4  # marble.glsl

MW_DROP_CELL = 0.5  # mixwell_paint.glsl
MW_RING_WIDTH = 0.045
MW_PAPER = np.array([0.82, 0.76, 0.62])
MW_INKS = np.array([
    [0.03, 0.06, 0.22],
    [0.45, 0.05, 0.05],
    [0.72, 0.46, 0.10],
    [0.04, 0.32, 0.33],
    [0.86, 0.83, 0.76],
])

# Stone ground (GROUND_STONE): one palette per surface, four inks then the vein colour.
MW_STONE_CELL = 0.16
MW_STONE_HEAD = 0.35
MW_STONE_VEIN = 0.005
MW_STONE_INNER = 0.3
MW_STONE_INKS = np.array([
    [[0.0176, 0.0343, 0.1119], [0.2623, 0.0232, 0.0160], [0.5841, 0.3050, 0.0284], [0.0467, 0.1559, 0.1441]],
    [[0.0123, 0.0356, 0.0953], [0.0232, 0.3372, 0.2747], [0.8148, 0.5520, 0.1441], [0.7991, 0.1590, 0.0823]],
    [[0.1529, 0.0103, 0.0369], [0.6939, 0.1912, 0.2582], [0.8879, 0.6795, 0.5841], [0.0273, 0.0232, 0.0331]],
    [[0.0212, 0.0369, 0.0091], [0.1170, 0.1500, 0.0395], [0.7231, 0.3564, 0.1119], [0.5029, 0.1500, 0.0185]],
    [[0.0070, 0.0152, 0.0467], [0.9734, 0.3663, 0.0056], [0.0423, 0.0782, 0.1946], [0.1946, 0.0137, 0.0242]],
])
MW_STONE_VEINS = np.array([
    [0.8632, 0.7913, 0.6308], [0.9047, 0.8632, 0.7682], [0.9301, 0.8632, 0.7913],
    [0.9911, 0.9560, 0.7454], [0.7835, 0.7835, 0.7835],
])

# --- strokes ----------------------------------------------------------------------------

TEST_STROKES = os.path.join(ROOT, "reference", "test_strokes.txt")


def load_strokes(path=TEST_STROKES, surface=None):
    """Strokes of a stroke file, oldest first, as dicts; only `surface`'s if given.

    One stroke a line, 'surface brush ax ay bx by r extra', '#' starts a comment
    (src/utils/Stroke.cpp loadStrokes).
    """
    strokes = []
    for number, line in enumerate(open(path), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        f = line.split()
        if len(f) != 8:
            raise ValueError(f"{path}:{number}: want 'surface brush ax ay bx by r extra'")
        s = dict(surface=int(f[0]), brush=int(f[1]),
                 a=np.array([float(f[2]), float(f[3])]), b=np.array([float(f[4]), float(f[5])]),
                 r=float(f[6]), extra=float(f[7]))
        if surface is None or s["surface"] == surface:
            strokes.append(s)
    return strokes


# --- GLSL helpers -----------------------------------------------------------------------

def fract(x):
    return x - np.floor(x)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def dot(a, b):
    return np.sum(a * b, axis=-1)


def rot90(v):
    return np.array([-v[1], v[0]])


# --- reverse-drift fields (port of MixwellBrush.glsl) -----------------------------------

def rd_line_1ds(height, r):
    y = height / r
    eps = 0.002
    y = np.sqrt(y * y + eps * eps)

    h = 1.0 / y
    h2 = h * h
    h3 = h * h2
    poly = ((((6615. * h2 - 1960.) * h2 + 600.) * h2 - 192.) * h2 + 64.)
    far = -(np.pi / 256.) * h3 * poly

    dy = y - 2.3
    num = (((((-1.01973e-7 * dy + 1.77539e-6) * dy - 0.0068946) * dy - 0.043355) * dy
             - 0.0937878) * dy - 0.0413839)
    den = ((((((0.00875686 * dy + 0.115772) * dy + 0.665761) * dy + 2.08615) * dy
              + 3.66495) * dy + 3.26035) * dy + 1.0)
    mid = num / den

    z = y * y
    A = ((((0.00015811568 * z - 0.00096477622) * z + 0.0076619254) * z - 0.16369764) * z
         - 0.039720771)
    B = ((((-0.00018775463 * z + 0.0010681152) * z - 0.0073242188) * z + 0.09375) * z + 0.5)
    near = A + B * np.log(y)

    dx = np.where(y > 6.50416858646776, far, np.where(y > 0.8220844420096408, mid, near))
    return 2.0 * r * dx


def rd_line(p, r, direction):
    d = direction / np.linalg.norm(direction)
    height = p @ rot90(d)
    return rd_line_1ds(height, r)[:, None] * d


def min_comb_dist(y, hy):
    return hy * np.abs(fract(y / hy - 0.5) - 0.5)


def rd_nonpareil(p, r, comb_dir, comb_gap, n_passes):
    d = comb_dir / np.linalg.norm(comb_dir)
    y = p @ rot90(d)
    pass_gap = n_passes * comb_gap
    rdf = np.zeros_like(p)
    for k in range(n_passes):
        height = min_comb_dist(y + k * comb_gap, pass_gap)
        rdf += rd_line_1ds(height, r)[:, None] * d
    return rdf


def brush_matrix_times(v, eps, db):
    """getMixwellBrushMatrix(v, eps) * db, for rows of v and db."""
    R2 = dot(v, v)
    e2 = eps * eps
    s = R2 + e2
    inv_sqrt_s = 1.0 / np.sqrt(s)
    inv_d = inv_sqrt_s ** 3
    inv_r = 1.0 / np.sqrt(np.maximum(R2, 1e-20))
    R = R2 * inv_r
    afd = 1.0 - R * (R2 + 2.0 * e2) * inv_d
    bfd = e2 * inv_r * inv_d
    # K = Afd I + Bfd v v^T, symmetric
    return afd[:, None] * db + (bfd * dot(v, db))[:, None] * v


def rd_mixwell_brush_adaptive_midpoint(p0, eps, a, b, step=0.10, steps_out=None):
    """step: adaptive step as a fraction of max(eps, R) (0.10 in the GLSL); steps_out, if
    given, receives each point's step count."""
    u_brush = a - b
    L = np.linalg.norm(u_brush)
    if L <= 1e-20:
        return np.zeros_like(p0)
    direction = u_brush / L
    p = p0.copy()
    brush = np.broadcast_to(b, p0.shape).copy()
    dist_left = np.full(len(p0), L)
    live = np.arange(len(p0))
    steps = np.zeros(len(p0), np.int64)
    # Each point steps on its own schedule; keep stepping the ones with distance left.
    while live.size:
        pl, bl = p[live], brush[live]
        v = pl - bl
        R = np.linalg.norm(v, axis=1)
        dL = np.minimum(dist_left[live], step * np.maximum(eps, R))
        dist_left[live] -= dL
        steps[live] += 1

        db = dL[:, None] * direction
        dp = brush_matrix_times(v, eps, db)
        vmid = v + 0.5 * (dp - db)
        p[live] = pl + brush_matrix_times(vmid, eps, db)
        brush[live] = bl + db
        live = live[dist_left[live] > 0.0]
    if steps_out is not None:
        steps_out[:] = steps
    return p - p0


def sd_segment(p, a, b):
    pa = p - a
    ba = b - a
    h = np.clip((pa @ ba) / dot(ba, ba), 0.0, 1.0)
    return np.linalg.norm(pa - h[:, None] * ba, axis=1)


def rd_segment(p, r, a, b, mask_factor=RDSEGMENT_MASK_R_FACTOR, step=0.10):
    d = sd_segment(p, a, b)
    d_max = mask_factor * r
    out = np.zeros_like(p)
    near = d < d_max
    if near.any():
        mask = 1.0 - smoothstep(0.5 * d_max, d_max, d[near])
        out[near] = mask[:, None] * rd_mixwell_brush_adaptive_midpoint(p[near], r, a, b, step)
    return out


def reverse_drift(stroke, p, **brush):
    """brush: mask_factor / step overrides for segment strokes (rd_segment)."""
    s = stroke
    if s["brush"] == 0:
        return rd_segment(p, s["r"], s["a"], s["b"], **brush)
    if s["brush"] == 1:
        return rd_line(p - s["a"], s["r"], s["b"] - s["a"])
    return rd_nonpareil(p - s["a"], s["r"], s["b"] - s["a"], s["extra"], MW_COMB_PASSES)


# --- base paint (port of mixwell_paint.glsl) --------------------------------------------

def mw_hash(x):
    x = np.asarray(x, dtype=np.uint32).copy()
    x ^= x >> np.uint32(16)
    x *= np.uint32(0x7feb352d)
    x ^= x >> np.uint32(15)
    x *= np.uint32(0x846ca68b)
    x ^= x >> np.uint32(16)
    return x


def mw_hash2(cx, cy):
    # uint(int) keeps the bit pattern, as in GLSL.
    ux = cx.astype(np.int64).astype(np.uint32)
    uy = cy.astype(np.int64).astype(np.uint32)
    return mw_hash(ux + mw_hash(uy))


def mw_unit(h):
    return (h >> np.uint32(8)).astype(np.float64) * (1.0 / 16777216.0)


def base_paint(p, ground=None):
    """ground: None for the drops ground; for the stone ground, the surface id (its palette), or
    (surface id, scale) for a ground drawn `scale` times larger (the engine's --opt designscale)."""
    if ground is not None:
        surface, scale = ground if isinstance(ground, tuple) else (ground, 1.0)
        return stone_ground(p / scale, surface)
    home = np.floor(p / MW_DROP_CELL).astype(np.int64)
    n = len(p)
    hit = np.zeros(n, bool)
    best = np.zeros(n, np.uint32)
    dist = np.zeros(n)
    one, two = np.uint32(1), np.uint32(2)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            cx, cy = home[:, 0] + i, home[:, 1] + j
            h = mw_hash2(cx, cy)
            centre = (np.stack([cx, cy], 1) + 0.2
                      + 0.6 * np.stack([mw_unit(mw_hash(h)), mw_unit(mw_hash(h + one))], 1))
            centre *= MW_DROP_CELL
            radius = (0.45 + 0.4 * mw_unit(mw_hash(h + two))) * MW_DROP_CELL
            d = np.linalg.norm(p - centre, axis=1)
            take = (d < radius) & (~hit | (h > best))
            hit |= take
            best = np.where(take, h, best)
            dist = np.where(take, d, dist)

    ring = np.floor(dist / MW_RING_WIDTH).astype(np.int64)
    pick = np.where(ring % 2 == 0, best, best >> np.uint32(8))
    ink = (pick % np.uint32(len(MW_INKS))).astype(np.int64)
    return np.where(hit[:, None], MW_INKS[ink], MW_PAPER)


def stone_ground(p, surface):
    home = np.floor(p / MW_STONE_CELL).astype(np.int64)
    n = len(p)
    d1 = np.full(n, 1e30)
    d2 = np.full(n, 1e30)
    near1 = np.zeros(n)
    head1 = np.zeros(n)
    h1 = np.zeros(n, np.uint32)
    u32 = np.uint32
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            cx, cy = home[:, 0] + i, home[:, 1] + j
            h = mw_hash2(cx, cy)
            centre = (np.stack([cx, cy], 1) + 0.15
                      + 0.7 * np.stack([mw_unit(mw_hash(h)), mw_unit(mw_hash(h + u32(1)))], 1))
            centre *= MW_STONE_CELL
            head = MW_STONE_HEAD * MW_STONE_CELL * mw_unit(mw_hash(h + u32(2)))
            r = np.linalg.norm(p - centre, axis=1)
            d = r - head
            first = d < d1
            second = ~first & (d < d2)
            d2 = np.where(first, d1, np.where(second, d, d2))
            d1 = np.where(first, d, d1)
            near1 = np.where(first, r, near1)
            head1 = np.where(first, head, head1)
            h1 = np.where(first, h, h1)

    base = surface % len(MW_STONE_VEINS)
    u = mw_unit(mw_hash(h1 + u32(3)))
    ink = np.where(u < 0.4, 0, np.where(u < 0.65, 1, np.where(u < 0.85, 2, 3)))
    inner = 0.45 * (head1 + 0.5 * MW_STONE_CELL)
    in_inner = (mw_unit(mw_hash(h1 + u32(4))) < MW_STONE_INNER) & (near1 < inner)
    inner_vein = in_inner & (near1 > inner - 2.0 * MW_STONE_VEIN)
    shift = (mw_hash(h1 + u32(5)) % u32(3)).astype(np.int64)
    ink = np.where(in_inner, (ink + 1 + shift) % 4, ink)
    vein = (0.5 * (d2 - d1) < MW_STONE_VEIN) | inner_vein
    return np.where(vein[:, None], MW_STONE_VEINS[base], MW_STONE_INKS[base][ink])


# --- evaluation -------------------------------------------------------------------------

# --- ink drops (port of BRUSH_DROP in strokes.glsl / mixwell_undo.glsl) ------------------

BRUSH_DROP = 3
MW_DROP_MARK = -1.0e6   # a point that found a drop's ink: (MARK, ink code)
MW_DROP_REACH = 3.0     # a drop pushes the paint out to this many radii


def is_drop(p):
    return p[:, 0] <= 0.5 * MW_DROP_MARK


def drop_ink(code):
    """sRGB bytes packed R << 16 | G << 8 | B, to linear RGB."""
    code = np.asarray(np.floor(code + 0.5), dtype=np.int64)
    c = np.stack([(code >> 16) & 255, (code >> 8) & 255, code & 255], 1).astype(np.float64) / 255.0
    return np.where(c >= 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)


def apply_drop(s, p, live):
    """Undoes drop s at the live points of p (in place); returns the points that found its ink."""
    d = p[live] - s["a"]
    r = np.linalg.norm(d, axis=1)
    R, reach = s["r"], MW_DROP_REACH * s["r"]
    inside = r < R
    w = 1.0 - smoothstep(R, reach, r)
    scale = np.where((r >= R) & (r < reach), np.sqrt(np.maximum(r * r - R * R * w, 0.0)) / np.maximum(r, 1e-30), 1.0)
    moved = s["a"] + d * scale[:, None]
    moved[inside] = (MW_DROP_MARK, s["extra"])
    p[live] = moved
    found = np.zeros(len(p), bool)
    found[np.flatnonzero(live)[inside]] = True
    return found


def undo(p, strokes, **brush):
    """Where the paint at tray points p (N x 2) started: strokes undone newest to oldest. A point
    that lands in a drop's ink becomes the drop's mark (is_drop) and is left there."""
    p = np.asarray(p, dtype=np.float64).copy()
    live = ~is_drop(p)
    for s in reversed(strokes):
        if not live.any():
            break
        if s["brush"] == BRUSH_DROP:
            live &= ~apply_drop(s, p, live)
        else:
            p[live] += reverse_drift(s, p[live], **brush)
    return p


def paint_at(q, ground=None):
    """The base paint at undone points q, or a drop's ink where q is a drop's mark."""
    out = np.empty((len(q), 3))
    marks = is_drop(q)
    if marks.any():
        out[marks] = drop_ink(q[marks, 1])
    if (~marks).any():
        out[~marks] = base_paint(q[~marks], ground)
    return out


def evaluate(p, strokes, ground=None, **brush):
    """Marbling at exact tray points p (N x 2), linear RGB (N x 3). ground: see base_paint."""
    return paint_at(undo(p, strokes, **brush), ground)


def _evaluate_chunk(args):
    p, strokes, ground, brush = args
    return evaluate(p, strokes, ground, **brush)


def evaluate_parallel(p, strokes, jobs=None, chunk=1 << 17, ground=None, **brush):
    """evaluate() over chunks of p on a process pool."""
    pieces = [(p[i:i + chunk], strokes, ground, brush) for i in range(0, len(p), chunk)]
    if jobs == 1 or len(pieces) == 1:
        return np.concatenate([_evaluate_chunk(x) for x in pieces])
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        return np.concatenate(list(pool.map(_evaluate_chunk, pieces)))


def stratified_offsets(ss):
    """ss x ss sample offsets in [-0.5, 0.5)^2 at the centres of a grid, like marble.glsl."""
    g = (np.arange(ss) + 0.5) / ss - 0.5
    sx, sy = np.meshgrid(g, g)
    return np.stack([sx.ravel(), sy.ravel()], 1)


def encode_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c > 0.0031308, 1.055 * c ** (1 / 2.4) - 0.055, c * 12.92)


def to_png8(srgb):
    return np.clip(np.round(srgb * 255.0), 0, 255).astype(np.uint8)


def render_tray(u0, v0, u1, v1, px_per_m, ss, strokes, jobs=None, ground=None, **brush):
    """Box-filtered linear RGB image of the tray rectangle; rows follow v downwards."""
    w = int(round((u1 - u0) * px_per_m))
    h = int(round((v1 - v0) * px_per_m))
    px = 1.0 / px_per_m
    us = u0 + (np.arange(w) + 0.5) * px
    vs = v0 + (np.arange(h) + 0.5) * px
    uu, vv = np.meshgrid(us, vs)
    centres = np.stack([uu.ravel(), vv.ravel()], 1)
    offs = stratified_offsets(ss) * px
    pts = (centres[:, None, :] + offs[None, :, :]).reshape(-1, 2)
    col = evaluate_parallel(pts, strokes, jobs, ground=ground, **brush).reshape(h * w, ss * ss, 3).mean(1)
    return col.reshape(h, w, 3)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--strokes", default=TEST_STROKES, help="stroke file")
    ap.add_argument("--surface", type=int, default=1, help="whose tray (1 = back wall)")
    ap.add_argument("--region", type=float, nargs=4, default=[0, 0, 8, 4],
                    metavar=("U0", "V0", "U1", "V1"), help="tray rectangle, metres")
    ap.add_argument("--step", type=float, default=0.10,
                    help="segment integrator step (marble.glsl MW_BRUSH_STEP / --knobf)")
    ap.add_argument("--ppm", type=float, default=100.0, help="pixels per metre")
    ap.add_argument("--ss", type=int, default=8, help="ss x ss samples per pixel")
    ap.add_argument("--jobs", type=int, default=None, help="worker processes")
    ap.add_argument("--ground", choices=["drops", "stone"], default="drops",
                    help="base paint (the engine's --opt ground)")
    ap.add_argument("--ground-scale", type=float, default=3.0,
                    help="stone ground size (the engine's --opt designscale, default 3)")
    ap.add_argument("--out", default=os.path.join(ROOT, "report", "ref_tray.png"))
    a = ap.parse_args()

    strokes = load_strokes(a.strokes, a.surface)
    ground = (a.surface, a.ground_scale) if a.ground == "stone" else None
    col = render_tray(*a.region, a.ppm, a.ss, strokes, a.jobs, ground=ground, step=a.step)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    Image.fromarray(to_png8(encode_srgb(col))).save(a.out)
    print(f"{len(strokes)} strokes, {col.shape[1]}x{col.shape[0]} px, {a.ss * a.ss} spp -> {a.out}")


if __name__ == "__main__":
    main()
