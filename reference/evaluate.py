"""Evaluation runner: the measurements the proposal's success criteria and the report need.

Every number comes from the engine's headless mode (GPU timestamps per pass), on two scenes:
  gallery   the default room: the marbled design (about 1,650 strokes, stone ground)
  back1000  1,000 random mouse-like strokes on the back wall (gen_strokes.py), drops ground
Suites (each writes CSVs to reference/results/eval/; renders go to report/eval/work/):
  walk      the scripted walk (--opt walk=1) per method, still and while painting at the
            crosshair: frame and pass median / p99, strokes past the bake, bake latency
  scaling   10 / 100 / 1,000 strokes per method on the walk: the 1,000 vs 10 cost ratio
  quality   PSNR (and FLIP, if flip_evaluator is installed) against a 256-spp accumulated
            direct render at the walk's keyframes, per method, plus a samples-per-pixel
            ablation for direct and hybrid
  motion    PSNR / FLIP at each keyframe after walking there from the start, per run: the
            accumulating methods (accum, the 1 spp + TAA baseline) as a moving player sees them
  converge  PSNR / FLIP after N frames held still at the two wall close-ups, for accum and
            TAA, and flicker: the mean change from frame N to N + 1 once converged
  ablate    hybrid painting: the recent window K, the bake budget, and stroke binning on/off
  repeat    the still walk --reps times per run: mean and spread of the frame median / p99
  res1440   the still walk at 2560x1440 per run (the criterion "1440p median <= 25 ms")
  plots     figures from whatever CSVs exist, into docs/figures/
    python3 reference/evaluate.py walk
    python3 reference/evaluate.py all --frames 300
    python3 reference/evaluate.py walk scaling res1440 --tag arc    # another GPU: its own folders
Run with .venv/bin/python for FLIP (a venv with the system packages plus flip-evaluator).
Frames are timed back to back offscreen with vsync off, so "frames" are GPU frames, not
display refreshes. Keep every frame at <= 16 spp (amdgpu ring timeouts above that).
"""

import argparse
import csv
import os
import re
import subprocess
import sys
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_strokes  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RESULTS = os.path.join(ROOT, "reference", "results", "eval")
FIGURES = os.path.join(ROOT, "docs", "figures")
WORK = os.path.join(ROOT, "report", "eval", "work")  # renders and stroke files, not committed
METHODS = ["direct", "baked", "hybrid", "select"]
# Every way of drawing a frame that the walk and motion suites compare: (knob, engine options).
# taa is the proposal's "1 sample + TAA" baseline: direct at 1 spp through screen-space TAA.
RUNS = {
    "direct": (0, ["method=direct"]),
    "baked": (0, ["method=baked"]),
    "hybrid": (0, ["method=hybrid"]),
    "select": (0, ["method=select"]),
    "accum": (0, ["method=accum"]),
    "taa": (1, ["method=direct", "taa=1"]),
}
KEYFRAMES = [k / 7 for k in range(7)]  # the walk's keyframes (WALK in src/imc.cpp)
CROSSHAIR_BOX = 20

PASS_ROW = re.compile(r"^\s+(\w+)\s+([\d.]+)\s+([\d.]+)\s*$")
MAX_DIRECT = re.compile(r"at most (\d+) strokes past the bake boundary")
LATENCY = re.compile(r"latency: (\d+) strokes baked after median (\d+) frames, p95 (\d+), max (\d+); (\d+) still")
NO_LATENCY = re.compile(r"latency: no painted stroke reached the bake; (\d+) still")
SEGMENTS = re.compile(r"paint\s+(\d+) segments over")
GPU_LINE = re.compile(r"^\s+gpu\s+(.+?)\s*$", re.M)
UPDATE = re.compile(r"cpu stroke update\s+median ([\d.]+) ms, p99 ([\d.]+) ms")


# --- engine runs ------------------------------------------------------------------------

GALLERY_SCALE = 3  # the gallery's --opt designscale (the engine default since 2026-12-01)


def scene_opts(scene):
    if scene == "gallery":
        return [f"designscale={GALLERY_SCALE}"]
    if scene.startswith("back"):
        count = int(scene[4:])
        path = os.path.join(WORK, f"back_{count}.txt")
        if not os.path.exists(path):
            gen_strokes.write(path, gen_strokes.generate("back", count),
                              f"gen_strokes.py --layout back --count {count} --seed 0")
        return [f"strokes={path}"]
    raise ValueError(scene)


def run(a, scene, opts=(), knob=0, save=None, size=None, frames=None):
    """One headless engine run; returns (parsed summary dict, stdout)."""
    cmd = [a.imc, "--headless", "--size", size or a.size, "--knob", str(knob)]
    opts = list(opts)
    # The engine's pass table keeps only the last 240 frames, so walk statistics come from the
    # per-frame CSV, which has every frame.
    frames_csv = next((o[4:] for o in opts if o.startswith("csv=")), None)
    if frames_csv is None and "walk=1" in opts:
        frames_csv = os.path.join(WORK, "last_frames.csv")
        opts.append(f"csv={frames_csv}")
    # The flat shading: the scores measure the marbling, and the cached truths were made with it.
    # Every surface marbled (plain=none), the sphere's seams cut (seams=cut) and one ball
    # (balls=1), as the room was when the suites were first measured and the truths were made.
    for o in scene_opts(scene) + ["shading=plain", "plain=none", "seams=cut", "balls=1", f"frames={frames or a.frames}"] + opts:
        cmd += ["--opt", o]
    if save:
        cmd += ["--save", save]
    t = time.time()
    out = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=a.timeout).stdout
    row = {"wall_s": round(time.time() - t, 1)}
    m = GPU_LINE.search(out)
    if m:
        row["gpu"] = m.group(1)
    in_table = False
    for line in out.splitlines():
        if "gpu passes" in line:
            in_table = True
            continue
        m = PASS_ROW.match(line)
        if in_table and m:
            row[f"{m.group(1)}_median_ms"] = float(m.group(2))
            row[f"{m.group(1)}_p99_ms"] = float(m.group(3))
    if frames_csv is not None:
        d = np.genfromtxt(frames_csv, delimiter=",", names=True)
        for name in ("frame", "room", "bake"):
            col = d[f"{name}_ms"]
            if name == "bake":
                col = col[col > 0]  # frames that baked
                row["bake_frames"] = len(col)
            if len(col):
                row[f"{name}_median_ms"] = float(np.median(col))
                row[f"{name}_p99_ms"] = float(np.percentile(col, 99))
                row[f"{name}_max_ms"] = float(np.max(col))
        row["frames_over_16_6ms"] = int(np.sum(d["frame_ms"] > 16.6))
    for pattern, names in ((MAX_DIRECT, ["max_direct"]), (SEGMENTS, ["segments"]),
                           (UPDATE, ["cpu_update_median_ms", "cpu_update_p99_ms"]),
                           (LATENCY, ["lat_strokes", "lat_median_frames", "lat_p95_frames",
                                      "lat_max_frames", "lat_pending"]),
                           (NO_LATENCY, ["lat_pending"])):
        m = pattern.search(out)
        if m:
            row.update({n: float(v) for n, v in zip(names, m.groups())})
    return row, out


def write_csv(name, rows):
    os.makedirs(RESULTS, exist_ok=True)
    keys = []
    for r in rows:
        keys += [k for k in r if k not in keys]
    path = os.path.join(RESULTS, name)
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        w.writerows(rows)
    print(f"  -> {os.path.relpath(path, ROOT)}")


def show(rows, cols):
    widths = [max(len(c), *(len(fmt(r.get(c))) for r in rows)) for c in cols]
    print("  " + "  ".join(c.ljust(w) for c, w in zip(cols, widths)))
    for r in rows:
        print("  " + "  ".join(fmt(r.get(c)).ljust(w) for c, w in zip(cols, widths)))


def fmt(v):
    if v is None:
        return "-"
    if isinstance(v, float):
        return f"{v:.3f}" if abs(v) < 100 else f"{v:.0f}"
    return str(v)


# --- suites -----------------------------------------------------------------------------

def suite_walk(a):
    rows = []
    for scene in a.scenes:
        for paint in (False, True):
            for method, (knob, base) in RUNS.items():
                tag = f"{scene}_{method}_{'paint' if paint else 'still'}"
                opts = base + ["walk=1", f"csv={os.path.join(RESULTS, 'frames', tag + '.csv')}"]
                if paint:
                    opts.append("paint=1")
                row, _ = run(a, scene, opts, knob=knob)
                rows.append({"scene": scene, "painting": int(paint), "method": method, **row})
                print(f"  {tag}: frame p99 {row.get('frame_p99_ms', float('nan')):.2f} ms")
    write_csv("walk.csv", rows)
    show(rows, ["scene", "painting", "method", "frame_median_ms", "frame_p99_ms", "frame_max_ms",
                "frames_over_16_6ms", "bake_p99_ms", "max_direct", "lat_median_frames", "lat_p95_frames"])


def suite_scaling(a):
    rows = []
    for count in (10, 100, 1000):
        for method in ("direct", "baked", "hybrid"):
            row, _ = run(a, f"back{count}", ["walk=1", f"method={method}"])
            rows.append({"strokes": count, "method": method, **row})
            print(f"  back{count} {method}: frame median {row['frame_median_ms']:.2f} ms")
    for method in ("direct", "baked", "hybrid"):
        lo = next(r for r in rows if r["strokes"] == 10 and r["method"] == method)
        for r in rows:
            if r["method"] == method:
                r["ratio_vs_10_median"] = r["frame_median_ms"] / lo["frame_median_ms"]
                r["ratio_vs_10_p99"] = r["frame_p99_ms"] / lo["frame_p99_ms"]
    write_csv("scaling.csv", rows)
    show(rows, ["strokes", "method", "frame_median_ms", "frame_p99_ms", "ratio_vs_10_median",
                "ratio_vs_10_p99"])


def surface_mask(truth, sky):
    """Pixels on a surface: not the sky colour, minus the crosshair box."""
    h, w, _ = truth.shape
    mask = np.any(truth != sky, axis=2)
    mask[h // 2 - CROSSHAIR_BOX:h // 2 + CROSSHAIR_BOX, w // 2 - CROSSHAIR_BOX:w // 2 + CROSSHAIR_BOX] = False
    return mask


def psnr(a, b):
    mse = np.mean((a.astype(float) - b.astype(float)) ** 2)
    return float("inf") if mse == 0 else 10.0 * np.log10(255.0 ** 2 / mse)


def flip_mean(test, ref, mask):
    try:
        import flip_evaluator as flip
    except ImportError:
        return None
    # sRGB inputs in [0, 1]; the raw error map, not the colour-mapped one.
    err, _, _ = flip.evaluate(ref.astype(np.float32) / 255.0, test.astype(np.float32) / 255.0, "LDR",
                              inputsRGB=True, applyMagma=False)
    return float(np.mean(np.squeeze(err)[mask]))


_SKY = []


def truth_path(scene, t):
    """The cached 256-spp reference's file. Gallery references carry the design scale, so ones
    rendered before the scale changed (2026-12-01, fine design) are never reused."""
    tag = f"_ds{GALLERY_SCALE}" if scene == "gallery" else ""
    return os.path.join(WORK, f"q_{scene}{tag}_t{t:.3f}_truth.png")


def truth_at(a, scene, t):
    """The 256-spp reference at walk time t (direct, 4 x 4 samples x 16 jittered frames), the
    surface mask, and the file; rendered once and kept in report/eval/work/."""
    os.makedirs(WORK, exist_ok=True)
    path = truth_path(scene, t)
    if not os.path.exists(path):
        run(a, scene, [f"walkat={t:.6f}", "method=direct", "accumulate=16"], knob=4, save=path,
            size=a.quality_size, frames=2)
    truth = np.asarray(Image.open(path).convert("RGB"))
    if not _SKY:  # the overview (t = 0) has sky above the back wall
        first = truth_at(a, scene, 0.0)[0] if t != 0.0 else truth
        _SKY.append(first[2, first.shape[1] // 2].copy())
    return truth, surface_mask(truth, _SKY[0])


def score(img_path, truth, mask):
    img = np.asarray(Image.open(img_path).convert("RGB"))
    return psnr(img[mask], truth[mask]), flip_mean(img, truth, mask), img


def suite_motion(a):
    rows = []
    for scene in a.scenes:
        for t in KEYFRAMES[1:]:
            truth, mask = truth_at(a, scene, t)
            frames = max(1, round(a.frames * t))  # walking at the walk suite's speed
            for label, (knob, opts) in RUNS.items():
                path = os.path.join(WORK, f"m_{scene}_t{t:.3f}_{label}.png")
                row, _ = run(a, scene, opts + ["walk=1", f"walkend={t:.6f}"], knob=knob, save=path,
                             size=a.quality_size, frames=frames)
                p, f, _ = score(path, truth, mask)
                rows.append({"scene": scene, "t": round(t, 3), "run": label, "psnr_db": p, "flip": f,
                             "frame_median_ms": row.get("frame_median_ms")})
            print(f"  {scene} t={t:.3f}: " + ", ".join(
                f"{r['run']} {r['psnr_db']:.1f}" for r in rows if r["scene"] == scene and r["t"] == round(t, 3)))
    write_csv("motion.csv", rows)
    summary = []
    for scene in a.scenes:
        for label in RUNS:
            sel = [r for r in rows if r["scene"] == scene and r["run"] == label]
            flips = [r["flip"] for r in sel if r["flip"] is not None]
            summary.append({"scene": scene, "run": label,
                            "psnr_mean_db": float(np.mean([r["psnr_db"] for r in sel])),
                            "psnr_min_db": float(np.min([r["psnr_db"] for r in sel])),
                            "flip_mean": float(np.mean(flips)) if flips else None,
                            "frame_median_ms": float(np.median([r["frame_median_ms"] for r in sel]))})
    write_csv("motion_summary.csv", summary)
    show(summary, ["scene", "run", "psnr_mean_db", "psnr_min_db", "flip_mean", "frame_median_ms"])


def suite_converge(a):
    runs = {"accum": RUNS["accum"], "accum, half-pixel cells": (0, ["method=accum", "accumbias=-1"]),
            "accum, refined": (0, ["method=accum", "accumrefine=1"]),
            "taa": RUNS["taa"], "taa, no clamp": (1, ["method=direct", "taa=1", "taaclamp=0"])}
    rows = []
    for scene in a.scenes:
        for t in (KEYFRAMES[1], KEYFRAMES[3]):  # back wall and left wall at 1.4 m
            truth, mask = truth_at(a, scene, t)
            for label, (knob, opts) in runs.items():
                tag = label.replace(", ", "_").replace(" ", "_")
                last = None
                for n in (1, 4, 16, 64, 256, 257):
                    path = os.path.join(WORK, f"c_{scene}_t{t:.3f}_{tag}_{n}.png")
                    row, _ = run(a, scene, opts + [f"walkat={t:.6f}"], knob=knob, save=path,
                                 size=a.quality_size, frames=n)
                    p, f, img = score(path, truth, mask)
                    if n == 257:  # flicker: how much the converged image changes in one frame
                        rows[-1]["flicker"] = float(np.mean(np.abs(img[mask].astype(float) - last[mask].astype(float))))
                        continue
                    rows.append({"scene": scene, "t": round(t, 3), "run": label, "frames": n, "psnr_db": p,
                                 "flip": f, "room_median_ms": row.get("room_median_ms")})
                    last = img
            print(f"  {scene} t={t:.3f}: " + ", ".join(
                f"{r['run']}@{r['frames']} {r['psnr_db']:.1f}" for r in rows if r["scene"] == scene and r["t"] == round(t, 3)))
    write_csv("converge.csv", rows)
    show(rows, ["scene", "t", "run", "frames", "psnr_db", "flip", "room_median_ms", "flicker"])


SOLOS = ["back", "left", "floor", "curved", "sphere", "pillar", "pedestal"]
TOPOLOGY = {"back": "flat", "left": "flat", "floor": "flat", "curved": "curved",
            "sphere": "sphere", "pillar": "cylinder", "pedestal": "cylinder"}
SKY_BYTES = np.array([158, 181, 209], np.uint8)  # SKY in src/imc.cpp, as the UNORM target stores it


def suite_topology(a):
    """The topology ablation: each surface alone (--opt solo), framed to fill the view, all with
    the same recipe (feather). Still: quality after 64 frames held (so accum and TAA have
    converged a while) against 256 spp, and room-pass cost per covered megapixel. Painting:
    frame and room p99 while a curve is painted on it."""
    rows = []
    w, h = (int(v) for v in a.quality_size.split("x"))
    for solo in a.solos:
        base = [f"solo={solo}", "design=feather"]
        truth_file = os.path.join(WORK, f"t_{solo}_feather_ds{GALLERY_SCALE}_truth.png")
        if not os.path.exists(truth_file):
            run(a, "gallery", base + ["method=direct", "accumulate=16"], knob=4, save=truth_file,
                size=a.quality_size, frames=2)
        truth = np.asarray(Image.open(truth_file).convert("RGB"))
        mask = surface_mask(truth, SKY_BYTES)
        cover = float(mask.mean())
        for label, (knob, opts) in RUNS.items():
            path = os.path.join(WORK, f"t_{solo}_{label}.png")
            row, _ = run(a, "gallery", base + opts, knob=knob, save=path, size=a.quality_size, frames=64)
            p, f, _ = score(path, truth, mask)
            paint, _ = run(a, "gallery", base + opts + ["paint=1"], knob=knob, size=a.quality_size, frames=240)
            room = row.get("room_median_ms")
            rows.append({"surface": solo, "topology": TOPOLOGY[solo], "run": label, "coverage": round(cover, 3),
                         "psnr_db": p, "flip": f, "room_median_ms": room,
                         "room_ms_per_mpx": room / (cover * w * h / 1e6) if room else None,
                         "paint_frame_p99_ms": paint.get("frame_p99_ms"),
                         "paint_room_p99_ms": paint.get("room_p99_ms")})
            print(f"  {solo} {label}: {p:.1f} dB, room {room} ms, painting frame p99 {paint.get('frame_p99_ms')} ms")
    write_csv("topology.csv", rows)
    show(rows, ["surface", "run", "coverage", "psnr_db", "flip", "room_median_ms", "room_ms_per_mpx",
                "paint_frame_p99_ms"])


def suite_quality(a):
    os.makedirs(WORK, exist_ok=True)
    size = a.quality_size
    sky = None
    rows = []
    for scene in a.scenes:
        for t in KEYFRAMES:
            view = [f"walkat={t:.6f}"]
            base = os.path.join(WORK, f"q_{scene}_t{t:.3f}")
            # Truth: direct, 4 x 4 samples a frame x 16 jittered frames = 256 spp.
            run(a, scene, view + ["method=direct", "accumulate=16"], knob=4, save=truth_path(scene, t),
                size=size, frames=2)
            truth = np.asarray(Image.open(truth_path(scene, t)).convert("RGB"))
            if sky is None:  # t = 0 looks at the back wall with sky above it
                sky = truth[2, truth.shape[1] // 2].copy()
            mask = surface_mask(truth, sky)
            runs = [(m, 0, [f"method={m}"]) for m in METHODS]
            runs += [(f"direct k{k}", k, ["method=direct"]) for k in (1, 3, 4)]
            runs += [(f"hybrid k{k}", k, ["method=hybrid"]) for k in (1, 3, 4)]
            for label, knob, opts in runs:
                path = f"{base}_{label.replace(' ', '_')}.png"
                row, _ = run(a, scene, view + opts, knob=knob, save=path, size=size, frames=a.quality_frames)
                img = np.asarray(Image.open(path).convert("RGB"))
                rows.append({"scene": scene, "t": round(t, 3), "run": label, "knob": knob or 2,
                             "psnr_db": psnr(img[mask], truth[mask]), "flip": flip_mean(img, truth, mask),
                             "room_median_ms": row.get("room_median_ms"), "frame_median_ms": row.get("frame_median_ms")})
            print(f"  {scene} t={t:.3f}: " + ", ".join(
                f"{r['run']} {r['psnr_db']:.1f}" for r in rows if r["scene"] == scene and r["t"] == round(t, 3)))
    write_csv("quality.csv", rows)
    # Mean over keyframes per scene and run.
    summary = []
    for scene in a.scenes:
        for label in dict.fromkeys(r["run"] for r in rows):
            sel = [r for r in rows if r["scene"] == scene and r["run"] == label]
            flips = [r["flip"] for r in sel if r["flip"] is not None]
            summary.append({"scene": scene, "run": label,
                            "psnr_mean_db": float(np.mean([r["psnr_db"] for r in sel])),
                            "psnr_min_db": float(np.min([r["psnr_db"] for r in sel])),
                            "flip_mean": float(np.mean(flips)) if flips else None,
                            "room_mean_ms": float(np.mean([r["room_median_ms"] for r in sel]))})
    write_csv("quality_summary.csv", summary)
    show(summary, ["scene", "run", "psnr_mean_db", "psnr_min_db", "flip_mean", "room_mean_ms"])


def suite_repeat(a):
    """Run-to-run spread: every run's still walk, --reps times."""
    rows, summary = [], []
    for scene in a.scenes:
        for label, (knob, opts) in RUNS.items():
            got = []
            for rep_i in range(a.reps):
                row, _ = run(a, scene, opts + ["walk=1"], knob=knob)
                got.append(row)
                rows.append({"scene": scene, "run": label, "rep": rep_i, **row})
            med = np.array([r["frame_median_ms"] for r in got])
            p99 = np.array([r["frame_p99_ms"] for r in got])
            summary.append({"scene": scene, "run": label, "reps": a.reps,
                            "median_mean_ms": float(med.mean()), "median_std_ms": float(med.std(ddof=1)) if len(med) > 1 else 0.0,
                            "p99_mean_ms": float(p99.mean()), "p99_std_ms": float(p99.std(ddof=1)) if len(p99) > 1 else 0.0,
                            "p99_cv_percent": float(100 * p99.std(ddof=1) / p99.mean()) if len(p99) > 1 else 0.0})
            print(f"  {scene} {label}: p99 {p99.mean():.2f} +- {summary[-1]['p99_std_ms']:.2f} ms")
    write_csv("repeat.csv", rows)
    write_csv("repeat_summary.csv", summary)
    show(summary, ["scene", "run", "reps", "median_mean_ms", "median_std_ms", "p99_mean_ms", "p99_std_ms", "p99_cv_percent"])


def suite_res1440(a):
    rows = []
    for scene in a.scenes:
        for label, (knob, opts) in RUNS.items():
            row, _ = run(a, scene, opts + ["walk=1"], knob=knob, size="2560x1440")
            rows.append({"scene": scene, "run": label, "size": "2560x1440", **row})
            print(f"  {scene} {label}: median {row['frame_median_ms']:.2f} ms")
    write_csv("res1440.csv", rows)
    show(rows, ["scene", "run", "frame_median_ms", "frame_p99_ms", "frame_max_ms", "frames_over_16_6ms"])


def suite_ablate(a):
    rows = []
    scene = "back1000"
    for k in (2, 8, 32, 128):
        row, _ = run(a, scene, ["walk=1", "paint=1", "method=hybrid", f"recent={k}"])
        rows.append({"ablation": "recent", "value": k, **row})
    for name, value in (("bakems", 0), ("bakems", 2), ("bakems", 4), ("bakems", 8), ("bakebudget", 8)):
        row, _ = run(a, scene, ["walk=1", "paint=1", "method=hybrid", f"{name}={value}"])
        rows.append({"ablation": name, "value": value, **row})
    for s in a.scenes:
        for binning in (1, 0):
            row, _ = run(a, s, ["walk=1", "method=direct", f"binning={binning}"])
            rows.append({"ablation": f"binning {s}", "value": binning, **row})
    write_csv("ablate.csv", rows)
    show(rows, ["ablation", "value", "frame_median_ms", "frame_p99_ms", "room_median_ms", "bake_p99_ms",
                "max_direct", "lat_median_frames", "lat_p95_frames"])


# --- plots ------------------------------------------------------------------------------

def read_csv(name):
    path = os.path.join(RESULTS, name)
    if not os.path.exists(path):
        return None
    with open(path) as f:
        return [{k: _num(v) for k, v in r.items()} for r in csv.DictReader(f)]


def _num(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return v


def suite_plots(a):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    os.makedirs(FIGURES, exist_ok=True)
    colors = {"direct": "#d1495b", "baked": "#00798c", "hybrid": "#edae49", "select": "#30638e",
              "accum": "#3c9d4e", "taa": "#8e5ea2"}

    frames_dir = os.path.join(RESULTS, "frames")
    for scene in a.scenes:
        for mode in ("still", "paint"):
            fig, ax = plt.subplots(figsize=(8, 3.2))
            drawn = False
            for m in RUNS:
                path = os.path.join(frames_dir, f"{scene}_{m}_{mode}.csv")
                if not os.path.exists(path):
                    continue
                d = np.genfromtxt(path, delimiter=",", names=True)
                ax.plot(d["i"] / len(d["i"]), d["frame_ms"], label=m, color=colors[m], lw=1)
                drawn = True
            if not drawn:
                plt.close(fig)
                continue
            for t in KEYFRAMES:
                ax.axvline(t, color="#999", lw=0.5, ls=":")
            ax.axhline(16.6, color="#555", lw=0.8, ls="--", label="16.6 ms")
            ax.set_yscale("log")
            ax.set_xlabel("walk time")
            ax.set_ylabel("GPU frame (ms)")
            ax.set_title(f"{scene}, {'painting while walking' if mode == 'paint' else 'walk, no painting'}")
            ax.legend(ncol=7, fontsize=7)
            fig.tight_layout()
            fig.savefig(os.path.join(FIGURES, f"walk_{scene}_{mode}.png"), dpi=150)
            plt.close(fig)

    rows = read_csv("scaling.csv")
    if rows:
        fig, ax = plt.subplots(figsize=(5, 3.2))
        for m in ("direct", "baked", "hybrid"):
            sel = [r for r in rows if r["method"] == m]
            ax.plot([r["strokes"] for r in sel], [r["frame_median_ms"] for r in sel], "o-", label=m, color=colors[m])
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlabel("strokes")
        ax.set_ylabel("GPU frame, walk median (ms)")
        ax.legend(fontsize=8)
        fig.tight_layout()
        fig.savefig(os.path.join(FIGURES, "scaling.png"), dpi=150)
        plt.close(fig)

    rows = read_csv("quality_summary.csv")
    if rows:
        for scene in dict.fromkeys(r["scene"] for r in rows):
            fig, ax = plt.subplots(figsize=(5, 3.6))
            for r in (r for r in rows if r["scene"] == scene):
                base = r["run"].split()[0]
                ax.scatter(r["room_mean_ms"], r["psnr_mean_db"], color=colors.get(base, "#666"))
                ax.annotate(r["run"], (r["room_mean_ms"], r["psnr_mean_db"]), fontsize=7,
                            xytext=(4, 2), textcoords="offset points")
            ax.set_xscale("log")
            ax.set_xlabel("room pass, mean over keyframes (ms)")
            ax.set_ylabel("PSNR vs 256 spp (dB)")
            ax.set_title(scene)
            fig.tight_layout()
            fig.savefig(os.path.join(FIGURES, f"quality_{scene}.png"), dpi=150)
            plt.close(fig)

    rows = read_csv("converge.csv")
    if rows:
        for scene in dict.fromkeys(r["scene"] for r in rows):
            fig, axes = plt.subplots(1, 2, figsize=(9, 3.4), sharey=True)
            for ax, t in zip(axes, dict.fromkeys(r["t"] for r in rows if r["scene"] == scene)):
                for label, color, ls in (("accum", colors["accum"], "-"), ("accum, half-pixel cells", colors["accum"], ":"),
                                         ("accum, refined", colors["accum"], "--"),
                                         ("taa", colors["taa"], "-"), ("taa, no clamp", colors["taa"], "--")):
                    sel = [r for r in rows if r["scene"] == scene and r["t"] == t and r["run"] == label]
                    if not sel:
                        continue
                    ax.plot([r["frames"] for r in sel], [r["psnr_db"] for r in sel], "o", ls=ls, color=color, label=label)
                ax.set_xscale("log", base=2)
                ax.set_xlabel("frames held still")
                ax.set_title(f"{scene}, walk t = {t:.3f}")
            axes[0].set_ylabel("PSNR vs 256 spp (dB)")
            axes[0].legend(fontsize=8)
            fig.tight_layout()
            fig.savefig(os.path.join(FIGURES, f"converge_{scene}.png"), dpi=150)
            plt.close(fig)

    rows = read_csv("motion_summary.csv")
    if rows:
        scenes = list(dict.fromkeys(r["scene"] for r in rows))
        fig, axes = plt.subplots(1, len(scenes), figsize=(4.5 * len(scenes), 3.4))
        for ax, scene in zip(np.atleast_1d(axes), scenes):
            for r in (r for r in rows if r["scene"] == scene):
                ax.scatter(r["frame_median_ms"], r["psnr_mean_db"], color=colors.get(r["run"], "#666"))
                ax.annotate(r["run"], (r["frame_median_ms"], r["psnr_mean_db"]), fontsize=8,
                            xytext=(4, 2), textcoords="offset points")
            ax.set_xscale("log")
            ax.set_xlabel("frame, walk median at 720p (ms)")
            ax.set_ylabel("PSNR while walking (dB)")
            ax.set_title(scene)
        fig.tight_layout()
        fig.savefig(os.path.join(FIGURES, "motion.png"), dpi=150)
        plt.close(fig)

    rows = read_csv("ablate.csv")
    if rows:
        sel = [r for r in rows if r["ablation"] == "recent"]
        if sel:
            fig, ax = plt.subplots(figsize=(5, 3.2))
            ax.plot([r["value"] for r in sel], [r["frame_p99_ms"] for r in sel], "o-", label="frame p99", color="#30638e")
            ax.plot([r["value"] for r in sel], [r["room_p99_ms"] for r in sel], "o-", label="room p99", color="#edae49")
            ax.set_xscale("log", base=2)
            ax.set_xlabel("hybrid recent window K (strokes)")
            ax.set_ylabel("ms")
            ax.set_title("back1000, painting while walking")
            ax.legend(fontsize=8)
            fig.tight_layout()
            fig.savefig(os.path.join(FIGURES, "ablate_recent.png"), dpi=150)
            plt.close(fig)
    rows = read_csv("topology.csv")
    if rows:
        surfaces = list(dict.fromkeys(r["surface"] for r in rows))
        runs = list(dict.fromkeys(r["run"] for r in rows))
        fig, axes = plt.subplots(1, 3, figsize=(13, 3.6))
        width = 0.8 / len(runs)
        for k, run_name in enumerate(runs):
            for ax, key in zip(axes, ("room_ms_per_mpx", "psnr_db", "paint_frame_p99_ms")):
                vals = [next((r[key] for r in rows if r["surface"] == s and r["run"] == run_name), np.nan)
                        for s in surfaces]
                ax.bar(np.arange(len(surfaces)) + (k - (len(runs) - 1) / 2) * width, vals, width,
                       color=colors.get(run_name, "#888888"), label=run_name)
        for ax, title in zip(axes, ("room pass per covered megapixel (ms)", "PSNR vs 256 spp, 64 frames held (dB)",
                                    "frame p99 while painting (ms)")):
            ax.set_xticks(np.arange(len(surfaces)))
            ax.set_xticklabels([f"{s}\n({next(r['topology'] for r in rows if r['surface'] == s)})" for s in surfaces],
                               fontsize=8)
            ax.set_title(title, fontsize=10)
        axes[0].set_yscale("log")
        axes[2].set_yscale("log")
        axes[0].legend(fontsize=7, ncol=2)
        fig.tight_layout()
        fig.savefig(os.path.join(FIGURES, "topology.png"), dpi=150)
        plt.close(fig)
    print(f"  -> figures in {os.path.relpath(FIGURES, ROOT)}")


SUITES = {"walk": suite_walk, "scaling": suite_scaling, "quality": suite_quality,
          "motion": suite_motion, "converge": suite_converge, "ablate": suite_ablate,
          "repeat": suite_repeat, "res1440": suite_res1440, "topology": suite_topology, "plots": suite_plots}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("suites", nargs="+", choices=list(SUITES) + ["all"])
    ap.add_argument("--scenes", nargs="+", default=["gallery", "back1000"])
    ap.add_argument("--solos", nargs="+", default=SOLOS, choices=SOLOS, help="topology suite: surfaces")
    ap.add_argument("--size", default="1920x1080", help="timing runs (the success criteria are at 1080p)")
    ap.add_argument("--quality-size", default="1280x720", help="quality runs (truth is 256 spp)")
    ap.add_argument("--frames", type=int, default=600, help="timed frames per walk (one walk)")
    ap.add_argument("--quality-frames", type=int, default=20, help="timed frames per quality render")
    ap.add_argument("--timeout", type=int, default=900, help="seconds per engine run")
    ap.add_argument("--reps", type=int, default=5, help="repeat suite: runs per configuration")
    ap.add_argument("--tag", default="", help="write results and figures to a subfolder (e.g. another GPU)")
    ap.add_argument("--imc", default=os.path.join(ROOT, "build", "imc"))
    a = ap.parse_args()
    global RESULTS, FIGURES
    if a.tag:
        RESULTS = os.path.join(RESULTS, a.tag)
        FIGURES = os.path.join(FIGURES, a.tag)
    names = list(SUITES) if "all" in a.suites else a.suites
    for name in names:
        print(f"== {name}")
        t = time.time()
        SUITES[name](a)
        print(f"   {name} took {time.time() - t:.0f} s")


if __name__ == "__main__":
    main()
