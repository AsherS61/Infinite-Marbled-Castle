"""Compare the engine's default headless view of the back wall against the Python reference.

Reproduces the engine camera (src/imc.cpp: eye (0, 1.6, 3.5) looking at (0, 1.4, -4), 70 deg
vertical fov, 1280x720) and ray-casts every pixel onto the back wall, whose tray is
u = x + 4, v = 4 - y in metres. Only pixels that lie wholly on the back wall are compared,
minus a box around the crosshair.

    S=reference/test_strokes.txt
    ./build/imc --headless --mode 1 --save report/uv.png
    ./build/imc --headless --mode 0 --knob 2 --opt shading=plain --opt strokes=$S --save report/gpu_k2.png
    python3 reference/compare_view.py --strokes $S --uv report/uv.png report/gpu_k2.png

For each GPU image --knob k (k x k samples a pixel; the file name must end in _k<k>.png,
k = 0 meaning marble.glsl's default of 2) it reports PSNR against
  matched: the reference at the same k x k sample positions (tests the port itself)
  truth:   the reference at --ss x --ss samples (tests the filtering)
"""

import argparse
import hashlib
import os
import re
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mixwell_ref as mw  # noqa: E402

WIDTH, HEIGHT = 1280, 720
FOV_DEG = 70.0
EYE = np.array([0.0, 1.6, 3.5])  # the engine's default view; set_camera() for --opt eye/look
TARGET = np.array([0.0, 1.4, -4.0])
ROOM, WALL_H = 8.0, 4.0
LIGHT = np.array([0.4, 0.8, 0.5])
NORMAL = np.array([0.0, 0.0, 1.0])
CROSSHAIR_BOX = 20  # pixels either side of the centre
DEFAULT_GRID = 2  # MW_DEFAULT_GRID in marble.glsl
BACK_WALL = 1  # surface id


def set_camera(eye, target):
    """Use the view of the engine's --opt eye=x,y,z --opt look=x,y,z instead of the default."""
    global EYE, TARGET
    EYE, TARGET = np.asarray(eye, float), np.asarray(target, float)


def camera_basis():
    f = TARGET - EYE
    f /= np.linalg.norm(f)
    r = np.cross(f, [0.0, 1.0, 0.0])
    r /= np.linalg.norm(r)
    up = np.cross(r, f)
    return f, r, up


def tray_at(sx, sy):
    """Back-wall tray uv where the ray through framebuffer point (sx, sy) lands."""
    f, r, up = camera_basis()
    t = np.tan(np.radians(FOV_DEG) / 2.0)
    nx = 2.0 * sx / WIDTH - 1.0
    ny = 2.0 * sy / HEIGHT - 1.0  # Vulkan: +y is down the screen
    d = (f[None] + (nx * (WIDTH / HEIGHT) * t)[:, None] * r[None]
         - (ny * t)[:, None] * up[None])
    s = (-ROOM / 2.0 - EYE[2]) / d[:, 2]
    hit = EYE[None] + s[:, None] * d
    return np.stack([hit[:, 0] + ROOM / 2.0, WALL_H - hit[:, 1]], 1)


def wall_mask():
    """Pixels whose four corners all land on the back wall, minus the crosshair."""
    ys, xs = np.mgrid[0:HEIGHT + 1, 0:WIDTH + 1]
    uv = tray_at(xs.ravel().astype(float), ys.ravel().astype(float)).reshape(HEIGHT + 1, WIDTH + 1, 2)
    inside = ((uv[..., 0] >= 0) & (uv[..., 0] <= ROOM) & (uv[..., 1] >= 0) & (uv[..., 1] <= WALL_H))
    m = inside[:-1, :-1] & inside[1:, :-1] & inside[:-1, 1:] & inside[1:, 1:]
    cy, cx = HEIGHT // 2, WIDTH // 2
    m[cy - CROSSHAIR_BOX:cy + CROSSHAIR_BOX, cx - CROSSHAIR_BOX:cx + CROSSHAIR_BOX] = False
    return m


def shade(linear):
    """What room.frag mode 0 writes for the back wall with --opt shading=plain, as 8-bit sRGB."""
    diff = abs(NORMAL @ (LIGHT / np.linalg.norm(LIGHT)))
    return mw.to_png8(mw.encode_srgb(linear * (0.35 + 0.65 * diff)))


def reference(mask, ss, strokes_path, jobs, cache_dir, step=0.10, ground=None):
    """Box-filtered reference over each masked pixel with ss x ss samples, cached on disk."""
    src = open(strokes_path).read()
    src += open(os.path.join(mw.SHADERS, "mixwell_paint.glsl")).read()
    key = hashlib.sha1((src + open(mw.__file__).read() + open(__file__).read()
                       + repr((EYE.tolist(), TARGET.tolist(), ground))).encode())
    path = os.path.join(cache_dir, f"ref_view_ss{ss}_step{step:g}_{key.hexdigest()[:10]}.npy")
    if os.path.exists(path):
        return np.load(path)

    ys, xs = np.nonzero(mask)
    offs = mw.stratified_offsets(ss)
    sx = (xs[:, None] + 0.5 + offs[None, :, 0]).ravel()
    sy = (ys[:, None] + 0.5 + offs[None, :, 1]).ravel()
    col = mw.evaluate_parallel(tray_at(sx, sy), mw.load_strokes(strokes_path, BACK_WALL), jobs,
                               ground=ground, step=step)
    col = col.reshape(len(xs), ss * ss, 3).mean(1)
    np.save(path, col)
    return col


def psnr(a, b):
    mse = np.mean((a.astype(float) - b.astype(float)) ** 2)
    return float("inf") if mse == 0 else 10.0 * np.log10(255.0 ** 2 / mse)


def check_uv(path, mask):
    """Mode 1 writes fract(tray uv) to R, G; check the camera reproduction against it."""
    img = np.asarray(Image.open(path).convert("RGB")).astype(float) / 255.0
    ys, xs = np.nonzero(mask)
    uv = tray_at(xs + 0.5, ys + 0.5)
    want = mw.fract(uv)
    got = img[ys, xs, :2]
    err = np.abs(got - want)
    err = np.minimum(err, 1.0 - err)  # fract wraps
    print(f"camera check vs {os.path.basename(path)}: tray uv error max {err.max() * 255:.2f}/255, "
          f"mean {err.mean() * 255:.3f}/255 over {len(xs)} px")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("gpu", nargs="*", help="engine mode-0 PNGs named ..._k<knob>.png")
    ap.add_argument("--strokes", default=mw.TEST_STROKES, help="the stroke file the GPU used")
    ap.add_argument("--step", type=float, default=0.10,
                    help="segment integrator step the GPU used (--knobf; 0.10 default)")
    ap.add_argument("--uv", help="engine mode-1 PNG, to check the camera reproduction")
    ap.add_argument("--ss", type=int, default=16, help="ground truth ss x ss samples a pixel")
    ap.add_argument("--jobs", type=int, default=None)
    ap.add_argument("--ground", choices=["drops", "stone"], default="drops",
                    help="base paint the GPU used (--opt ground)")
    ap.add_argument("--ground-scale", type=float, default=3.0,
                    help="stone ground size (the engine's --opt designscale, default 3)")
    ap.add_argument("--out", default=os.path.join(mw.ROOT, "report"))
    a = ap.parse_args()
    ground = (BACK_WALL, a.ground_scale) if a.ground == "stone" else None

    os.makedirs(a.out, exist_ok=True)
    mask = wall_mask()
    ys, xs = np.nonzero(mask)
    if a.uv:
        check_uv(a.uv, mask)

    truth = shade(reference(mask, a.ss, a.strokes, a.jobs, a.out, a.step, ground))
    full = np.zeros((HEIGHT, WIDTH, 3), np.uint8)
    full[ys, xs] = truth
    Image.fromarray(full).save(os.path.join(a.out, f"ref_view_ss{a.ss}.png"))

    for path in a.gpu:
        m = re.search(r"_k(\d+)\.png$", path)
        if not m:
            sys.exit(f"{path}: name must end in _k<knob>.png")
        k = int(m.group(1)) or DEFAULT_GRID
        gpu = np.asarray(Image.open(path).convert("RGB"))[ys, xs]
        matched = shade(reference(mask, k, a.strokes, a.jobs, a.out, a.step, ground))
        d = np.abs(gpu.astype(int) - matched.astype(int)).max(1)
        print(f"{os.path.basename(path)} ({k * k} spp): "
              f"matched PSNR {psnr(gpu, matched):.2f} dB (px off by >2: {np.mean(d > 2) * 100:.3f}%), "
              f"truth PSNR {psnr(gpu, truth):.2f} dB")

        heat = np.zeros((HEIGHT, WIDTH), np.uint8)
        heat[ys, xs] = np.clip(np.abs(gpu.astype(int) - truth.astype(int)).max(1) * 4, 0, 255)
        name = os.path.splitext(os.path.basename(path))[0]
        Image.fromarray(heat).save(os.path.join(a.out, f"diff_{name}_vs_truth.png"))


if __name__ == "__main__":
    main()
