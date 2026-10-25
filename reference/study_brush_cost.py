"""How cheap can one segment stroke get? Two knobs of rdSegment, measured on single strokes.

1. Reach: rdSegment is zero beyond F * r (RDSEGMENT_MASK_R_FACTOR, F = 10 upstream) and
   fades out from F/2 * r. Cost in dense scenes scales with the in-reach area, about
   2 F r L + pi (F r)^2. Reports the displacement lost against the unmasked drift and
   against F = 10.
2. Step: the adaptive midpoint integrator steps 0.10 * max(r, R). Reports the error against
   a converged 0.01 run, and the mean step count inside the F = 10 reach.

Displacements are in mm and in pixels for two views: the default view of the back wall
(about 69 px/m, 14.5 mm a pixel) and a close-up 1 m from a wall (70 deg fov at 720p, about
1.9 mm a pixel). Displacement well under a pixel cannot show.

    python3 reference/study_brush_cost.py
"""

import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mixwell_ref as mw  # noqa: E402

R = 0.03  # mouse tine radius, metres
LENGTHS = (0.3, 1.15, 2.0)  # shortest, mean, longest generated stroke
SPACING = 0.01  # sample grid, metres
PIXEL_MM = {"default view": 1000.0 / 69.0, "1 m close-up": 2000.0 * np.tan(np.radians(35.0)) / 720.0}


def grid_around(L, margin):
    xs = np.arange(-margin, L + margin, SPACING) + SPACING / 2
    ys = np.arange(-margin, margin, SPACING) + SPACING / 2
    gx, gy = np.meshgrid(xs, ys)
    return np.stack([gx.ravel(), gy.ravel()], 1)


def fmt(mm):
    return f"{mm:6.2f} mm = " + " / ".join(f"{mm / px:5.2f}" for px in PIXEL_MM.values()) + " px"


def reach_study():
    print("1. Reach: displacement lost by cutting the stroke off at F * r")
    print(f"   (px columns: {' / '.join(PIXEL_MM)})")
    for L in LENGTHS:
        a, b = np.zeros(2), np.array([L, 0.0])
        p = grid_around(L, 0.6)
        drift = mw.rd_mixwell_brush_adaptive_midpoint(p, R, a, b)  # unmasked
        d = mw.sd_segment(p, a, b)

        def masked(F):
            return drift * (1.0 - mw.smoothstep(0.5 * F * R, F * R, d))[:, None]

        ref10 = masked(10.0)
        area10 = 2 * 10 * R * L + np.pi * (10 * R) ** 2
        print(f"   L = {L} m, max drift {np.linalg.norm(drift, axis=1).max() * 1000:.0f} mm")
        for F in (3, 4, 5, 6, 8, 10):
            m = masked(float(F))
            vs_free = np.linalg.norm(m - drift, axis=1).max() * 1000
            vs_10 = np.linalg.norm(m - ref10, axis=1).max() * 1000
            area = 2 * F * R * L + np.pi * (F * R) ** 2
            print(f"     F = {F:2}: cost {area / area10:4.2f}x, max loss vs unmasked {fmt(vs_free)}, "
                  f"vs F=10 {fmt(vs_10)}")


def step_study():
    print("\n2. Step: adaptive step fraction vs a converged 0.01 run, inside the F = 10 reach")
    for L in LENGTHS:
        a, b = np.zeros(2), np.array([L, 0.0])
        p = grid_around(L, 0.3)
        p = p[mw.sd_segment(p, a, b) < 10 * R]
        truth = mw.rd_mixwell_brush_adaptive_midpoint(p, R, a, b, step=0.01)
        print(f"   L = {L} m, {len(p)} points")
        for step in (0.05, 0.10, 0.15, 0.20, 0.30):
            n = np.zeros(len(p), np.int64)
            got = mw.rd_mixwell_brush_adaptive_midpoint(p, R, a, b, step=step, steps_out=n)
            err = np.linalg.norm(got - truth, axis=1) * 1000
            print(f"     step {step:4.2f}: steps mean {n.mean():5.1f} max {n.max():4}, "
                  f"error max {fmt(err.max())}, p99 {np.percentile(err, 99):5.2f} mm")


def dense_study(path, region=(3.5, 1.5, 4.0, 1.75), px_per_m=500.0):
    """Errors add up over overlapping strokes: compare whole scenes at close-up pixel size."""
    print(f"\n3. Dense scene {os.path.basename(path)}, back-wall patch {region} m, "
          f"{1000 / px_per_m:.0f} mm pixels, 1 sample each, against F = 10 step 0.10")
    strokes = mw.load_strokes(path, 1)
    u0, v0, u1, v1 = region
    us = u0 + (np.arange(int(round((u1 - u0) * px_per_m))) + 0.5) / px_per_m
    vs = v0 + (np.arange(int(round((v1 - v0) * px_per_m))) + 0.5) / px_per_m
    gu, gv = np.meshgrid(us, vs)
    p = np.stack([gu.ravel(), gv.ravel()], 1)

    base_src = mw.undo(p, strokes)
    base_rgb = mw.to_png8(mw.encode_srgb(mw.base_paint(base_src)))
    px_mm = 1000.0 / px_per_m
    for F, step in ((10, 0.20), (10, 0.30), (8, 0.20), (6, 0.10), (6, 0.20), (5, 0.20)):
        src = mw.undo(p, strokes, mask_factor=float(F), step=step)
        moved = np.linalg.norm(src - base_src, axis=1) * 1000
        rgb = mw.to_png8(mw.encode_srgb(mw.base_paint(src)))
        changed = np.any(rgb != base_rgb, axis=1).mean() * 100
        mse = np.mean((rgb.astype(float) - base_rgb) ** 2)
        psnr = 10 * np.log10(255.0 ** 2 / mse) if mse else float("inf")
        print(f"   F = {F:2}, step {step:4.2f}: source moved median {np.median(moved):5.2f} mm, "
              f"p99 {np.percentile(moved, 99):5.2f} mm ({np.percentile(moved, 99) / px_mm:4.2f} px), "
              f"samples changing colour {changed:5.2f}%, PSNR {psnr:5.1f} dB")


if __name__ == "__main__":
    reach_study()
    step_study()
    if len(sys.argv) > 1:  # a stroke file, e.g. report/strokes/back_1000.txt
        dense_study(sys.argv[1])
