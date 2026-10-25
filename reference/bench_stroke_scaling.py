"""Measure how the room pass scales with stroke count (the baseline before stroke binning).

For each layout (gen_strokes.py), samples per pixel (--knob) and stroke count, runs the
engine's headless timing (default view, 5 warm-up + 240 timed frames) --reps times and keeps
the median per pass. A series stops early once a frame exceeds --max-frame-ms, so a slow
configuration is reported as skipped instead of tying up the GPU.

    python3 reference/bench_stroke_scaling.py

Writes reference/results/stroke_scaling.csv (every run) and stroke_scaling_summary.csv
(median of the runs, ratio against the smallest count), and prints the summary as a table.
"""

import argparse
import csv
import os
import re
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_strokes  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PASS_ROW = re.compile(r"^\s+(\w+)\s+([\d.]+)\s+([\d.]+)\s*$")
GPU_ROW = re.compile(r"^\s+gpu\s+(.+?)\s*$")


def run_imc(imc, strokes, knob, cell=None, save=None, timeout=120):
    """{pass: (median ms, p99 ms)} and the gpu name from one headless run."""
    cmd = [imc, "--headless", "--knob", str(knob), "--opt", f"strokes={strokes}"]
    if cell is not None:
        cmd += ["--opt", f"cell={cell}"]
    if save:
        cmd += ["--save", save]
    out = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, check=True).stdout
    passes, gpu = {}, ""
    for line in out.splitlines():
        if m := PASS_ROW.match(line):
            passes[m.group(1)] = (float(m.group(2)), float(m.group(3)))
        elif m := GPU_ROW.match(line):
            gpu = gpu or m.group(1)
    if "room" not in passes:
        raise RuntimeError(f"no room timing in output of {' '.join(cmd)}:\n{out}")
    return passes, gpu


def git_head():
    return subprocess.run(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"],
                          capture_output=True, text=True).stdout.strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--counts", type=int, nargs="+", default=[10, 100, 1000, 4000])
    ap.add_argument("--layouts", nargs="+", default=["spread", "back"])
    ap.add_argument("--knobs", type=int, nargs="+", default=[1, 0],
                    help="--knob values: n x n samples a pixel, 0 = marble.glsl default (2)")
    ap.add_argument("--cells", type=float, nargs="+", default=[None],
                    help="stroke grid cell sizes in metres (--opt cell=h); default the engine's")
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--max-frame-ms", type=float, default=100.0,
                    help="skip larger counts of a series once its room median exceeds this")
    ap.add_argument("--save-at", type=int, default=1000, help="save one PNG per layout at this count")
    ap.add_argument("--imc", default=os.path.join(ROOT, "build", "imc"))
    ap.add_argument("--out", default=os.path.join(ROOT, "reference", "results"))
    ap.add_argument("--name", default="stroke_scaling", help="CSV file name prefix")
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    stroke_dir = os.path.join(ROOT, "report", "strokes")
    commit = git_head()
    raw, summary = [], []

    for layout, knob, cell in [(l, k, c) for l in a.layouts for k in a.knobs for c in a.cells]:
        spp = (knob or 2) ** 2
        too_slow = False
        for count in sorted(a.counts):
            key = dict(layout=layout, count=count, spp=spp, knob=knob, cell=cell or "default")
            if too_slow:
                summary.append(dict(key, status="skipped"))
                print(f"{layout:6} N={count:5} {spp:2} spp cell {key['cell']}: skipped (previous count too slow)")
                continue
            path = os.path.join(stroke_dir, f"{layout}_{count}.txt")
            gen_strokes.write(path, gen_strokes.generate(layout, count),
                              f"gen_strokes.py --layout {layout} --count {count} --seed 0")
            runs = []
            for rep in range(a.reps):
                save = None
                if rep == 0 and knob == 0 and count == a.save_at and cell == a.cells[0]:
                    save = os.path.join(ROOT, "report", f"stroke_scaling_{layout}_{count}.png")
                passes, gpu = run_imc(a.imc, path, knob, cell, save)
                runs.append(passes)
                raw.append(dict(key, rep=rep, commit=commit, gpu=gpu,
                                room_median_ms=passes["room"][0], room_p99_ms=passes["room"][1],
                                frame_median_ms=passes.get("frame", (np.nan,))[0],
                                frame_p99_ms=passes.get("frame", (np.nan, np.nan))[1]))
            med = float(np.median([r["room"][0] for r in runs]))
            p99 = float(np.median([r["room"][1] for r in runs]))
            summary.append(dict(key, status="ok", room_median_ms=med, room_p99_ms=p99))
            print(f"{layout:6} N={count:5} {spp:2} spp cell {key['cell']}: room median {med:8.3f} ms, p99 {p99:8.3f} ms")
            too_slow = med > a.max_frame_ms

    # Ratios against the smallest measured count of the same layout and spp.
    for row in summary:
        if row["status"] != "ok":
            continue
        base = min((r for r in summary if r["status"] == "ok" and r["layout"] == row["layout"]
                    and r["spp"] == row["spp"] and r["cell"] == row["cell"]), key=lambda r: r["count"])
        row["ratio_median"] = row["room_median_ms"] / base["room_median_ms"]
        row["ratio_p99"] = row["room_p99_ms"] / base["room_p99_ms"]

    fields = ["layout", "count", "spp", "knob", "cell", "rep", "commit", "gpu", "room_median_ms",
              "room_p99_ms", "frame_median_ms", "frame_p99_ms"]
    with open(os.path.join(a.out, f"{a.name}.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(raw)
    fields = ["layout", "count", "spp", "knob", "cell", "status", "room_median_ms", "room_p99_ms",
              "ratio_median", "ratio_p99"]
    with open(os.path.join(a.out, f"{a.name}_summary.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, restval="")
        w.writeheader()
        w.writerows(summary)

    print(f"\n| layout | N | spp | cell | room median ms | room p99 ms | x vs smallest N |")
    print("|---|---|---|---|---|---|---|")
    for r in summary:
        if r["status"] == "ok":
            print(f"| {r['layout']} | {r['count']} | {r['spp']} | {r['cell']} | {r['room_median_ms']:.3f} | "
                  f"{r['room_p99_ms']:.3f} | {r['ratio_median']:.2f} |")
        else:
            print(f"| {r['layout']} | {r['count']} | {r['spp']} | {r['cell']} | skipped | | |")


if __name__ == "__main__":
    main()
