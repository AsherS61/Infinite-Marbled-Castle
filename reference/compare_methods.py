"""Image quality of the render methods (direct, baked, hybrid) on the back wall.

    python3 reference/compare_methods.py --strokes report/strokes/back_1000.txt
    python3 reference/compare_methods.py --eye 0 2 -3 --look 0 2 -4   # 1 m close-up

Renders each method with the engine (a few frames each, --opt frames) and reports PSNR over
the back-wall pixels (compare_view.wall_mask) against a truth image: the Python reference at
--ss x --ss samples when --python is given, otherwise the GPU's direct method at --truth-knob
(64 spp by default; the GPU port matches Python at about 55 dB there).

baked is the conventional baseline, one mipmapped lookup a pixel. hybrid with no recent
strokes reads the same bake through marble()'s grid of half-footprint lookups (2 x 2 by
default), so it is labelled "baked, 4 taps".
"""

import argparse
import os
import subprocess
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare_view as cv  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def render(imc, strokes, out, *opts, knob=0, view=()):
    cmd = [imc, "--headless", "--knob", str(knob), "--opt", f"strokes={strokes}", "--opt", "frames=10",
           "--save", out]
    for o in view:
        cmd += ["--opt", o]
    for o in opts:
        cmd += ["--opt", o]
    log = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=600).stdout
    return np.asarray(Image.open(out).convert("RGB")), log


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--strokes", default=os.path.join(ROOT, "reference", "test_strokes.txt"))
    ap.add_argument("--eye", type=float, nargs=3, default=list(cv.EYE), help="camera, metres")
    ap.add_argument("--look", type=float, nargs=3, default=list(cv.TARGET), help="look-at point")
    ap.add_argument("--opt", action="append", default=[],
                    help="extra engine --opt name=value for every render, e.g. bakeres=512")
    ap.add_argument("--recent", type=int, nargs="+", default=[0, 3, 50], help="hybrid windows")
    ap.add_argument("--python", action="store_true", help="truth from the Python reference")
    ap.add_argument("--ss", type=int, default=8, help="Python truth: ss x ss samples a pixel")
    ap.add_argument("--truth-knob", type=int, default=8, help="GPU truth: --knob of direct")
    ap.add_argument("--imc", default=os.path.join(ROOT, "build", "imc"))
    ap.add_argument("--out", default=os.path.join(ROOT, "report", "methods"))
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    cv.set_camera(a.eye, a.look)
    view = ["eye=" + ",".join(f"{x:g}" for x in a.eye), "look=" + ",".join(f"{x:g}" for x in a.look)]
    name = os.path.splitext(os.path.basename(a.strokes))[0]
    name += "_" + "_".join(view).replace(",", "_").replace("=", "")
    name += "".join("_" + o.replace("=", "") for o in a.opt)
    view += a.opt
    mask = cv.wall_mask()
    ys, xs = np.nonzero(mask)

    if a.python:
        truth = cv.shade(cv.reference(mask, a.ss, a.strokes, None, a.out))
        label = f"Python {a.ss * a.ss} spp"
    else:
        img, _ = render(a.imc, a.strokes, os.path.join(a.out, f"{name}_truth.png"), "method=direct",
                        knob=a.truth_knob, view=view)
        truth = img[ys, xs]
        label = f"GPU direct {a.truth_knob ** 2} spp"

    runs = [("direct", ["method=direct"]), ("baked", ["method=baked"])]
    runs += [("baked, 4 taps" if k == 0 else f"hybrid recent={k}", ["method=hybrid", f"recent={k}"])
             for k in a.recent]
    print(f"{name}: PSNR over {len(ys)} back-wall px against {label}")
    for title, opts in runs:
        tag = title.replace(",", "").replace(" ", "_").replace("=", "")
        img, log = render(a.imc, a.strokes, os.path.join(a.out, f"{name}_{tag}.png"), *opts, view=view)
        print(f"  {title:18} {cv.psnr(img[ys, xs], truth):6.2f} dB")
        if title == "baked":
            atlas = [l.strip() for l in log.splitlines() if "atlas" in l]
            print(f"  ({atlas[0] if atlas else 'no atlas line'})")


if __name__ == "__main__":
    main()
