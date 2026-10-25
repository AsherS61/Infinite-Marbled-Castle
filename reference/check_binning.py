"""Check that stroke binning is exact: renders with --opt binning=0 and =1 must be identical.

    python3 reference/check_binning.py reference/test_strokes.txt report/strokes/back_1000.txt

Each stroke file is rendered in the default headless view at every --knobs value, once with
the full stroke walk and once binned; the two PNGs must match byte for byte. Stroke files
from gen_strokes.py can be (re)made with bench_stroke_scaling.py or gen_strokes.py.
"""

import argparse
import os
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def render(imc, strokes, knob, binning, out):
    subprocess.run([imc, "--headless", "--knob", str(knob), "--opt", f"strokes={strokes}",
                    "--opt", f"binning={binning}", "--save", out],
                   check=True, capture_output=True, text=True, timeout=600)
    return np.asarray(Image.open(out).convert("RGB")).astype(int)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("strokes", nargs="+", help="stroke files")
    ap.add_argument("--knobs", type=int, nargs="+", default=[1, 0])
    ap.add_argument("--imc", default=os.path.join(ROOT, "build", "imc"))
    ap.add_argument("--out", default=os.path.join(ROOT, "report", "binning"))
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    failed = 0
    for path in a.strokes:
        name = os.path.splitext(os.path.basename(path))[0]
        for knob in a.knobs:
            imgs = [render(a.imc, path, knob, b, os.path.join(a.out, f"{name}_k{knob}_bin{b}.png"))
                    for b in (0, 1)]
            diff = np.abs(imgs[0] - imgs[1]).max(axis=2)
            ok = diff.max() == 0
            failed += not ok
            print(f"{name:14} {(knob or 2) ** 2} spp: max abs diff {diff.max()}, "
                  f"{np.count_nonzero(diff)} px differ -> {'identical' if ok else 'DIFFERENT'}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
