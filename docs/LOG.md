# Project log

What was built, why, and what it measured, newest first. Each entry gives the commit, the
reasoning, the results with the command that produced them, and anything left open. It feeds
the report, the AI-use log and the final demo.

Hardware for every number unless stated: AMD RX 6650 XT (RADV NAVI23), Mesa 26.2.3, Vulkan
1.4.354, CachyOS. Headless runs are offscreen with vsync off, timed with GPU timestamps per pass.
Default size 1280x720 and 4 spp (2 x 2) unless stated.

Entries before 2026-11-30 were reconstructed from git history, README and CLAUDE.md when this
log was started. Where a number's exact command was not recorded, the entry says so.

---

## 2026-11-30: evaluation runner, scripted walk, this log

**Why.** The proposal's success criteria (1080p p99 while walking and painting, 1,000 vs 10
strokes ≤ 3x, stroke → sharp, PSNR vs reference) had no measurements behind them yet. The
evaluation rubric also asks for baselines, at least two ablations and failure cases.

**What.**
- **Scripted walk (engine):**
  - `--opt walk=1` moves the camera once along a closed Catmull-Rom loop through seven keyframes: overview, back wall at 1.4 m, the sphere, left wall at 1.4 m, the floor, the curved wall and the pillar (`WALK` in `src/imc.cpp`).
  - `--opt walkat=t` places the camera at walk time t, for still references.
  - With `paint=1` as well, the brush paints wherever the crosshair falls while walking.
- **Per-frame data (engine):**
  - `--opt csv=FILE` writes one row a timed frame: every pass's ms, the CPU stroke update, and the strokes, baked and direct counts.
  - A latency line reports how many frames each painted stroke took to reach the bake.
- **`reference/evaluate.py`:**
  - Suites: `walk`, `scaling`, `quality`, `ablate`, `plots`.
  - Output: CSVs go to `reference/results/eval/` (per-frame data in `frames/`), figures to `docs/figures/`.
  - Run it with `.venv/bin/python` for FLIP (a venv with the system packages plus `flip-evaluator`).
- **Bug fixed: use-after-free in the live stroke grid** (from `50a856c`). `forEachLiveCell` kept a pointer into `grid.words` while the callback could grow it, when a full list moves to the end. It crashed Release builds when painting quickly across dense cells; Debug happened to survive. Now the header values are copied first. A NaN guard also turns a non-finite stroke into an error instead of a garbage cell range.
- **Bugs found in the new code before the numbers were kept:**
  - The engine's pass table keeps only the last 240 frames, so walk statistics now come from the per-frame CSV.
  - `timePass` doesn't upload `Params`, so the walk camera didn't move until the loop uploaded it each frame.

**Results.** Run with
`.venv/bin/python reference/evaluate.py walk scaling quality ablate plots`: 600-frame walk,
1920x1080 for timing, 1280x720 for quality. Each configuration was run once, so the spread
between runs isn't measured.

*Walk, frame time at 1080p* (`walk.csv`, `docs/figures/walk_*.png`). "Painting" is about 500
segments painted at the crosshair along the walk.

| Scene | Method | Still: median / p99 | Painting: median / p99 / max | Painting: frames > 16.6 ms |
| :- | :- | :- | :- | :- |
| gallery | direct | 16.3 / 46.0 ms | 17.6 / 46.8 / 47.2 ms | 334 of 600 |
| gallery | baked | 0.16 / 0.38 | 0.65 / 2.1 / 2.4 | 0 |
| gallery | hybrid | 0.87 / 1.5 | 0.87 / 3.3 / 4.8 | 0 |
| gallery | select | 6.6 / 19.2 | 7.1 / 19.5 / 21.4 | 38 |
| back1000 | direct | 68 / 301 | 71 / 309 / 313 | 488 |
| back1000 | baked | 0.15 / 0.32 | 1.2 / 4.1 / 19.9 | 1 |
| back1000 | hybrid | 0.80 / 1.5 | 0.65 / 5.6 / 14.9 | 0 |
| back1000 | select | 1.6 / 308 | 4.1 / 313 / 316 | 218 |

**Stroke → baked** (hybrid, painting). New strokes are exact from the frame they are painted,
because they are drawn directly. Reaching the bake then takes:

| Scene | Median | p95 | Most strokes direct at once |
| :- | :- | :- | :- |
| gallery | 5 frames | 14 | 11 |
| back1000 | 7 frames | 40 | 51 |

*Stroke scaling, 10 → 1,000 back-wall strokes, walk median at 1080p* (`scaling.csv`):

| Method | 10 | 1,000 | Ratio (median) | Ratio (p99) |
| :- | :- | :- | :- | :- |
| direct | 1.9 ms | 69 ms | 37.0x | 80.5x |
| baked | 0.17 | 0.16 | 0.93x | 1.07x |
| hybrid | 0.79 | 0.80 | 1.01x | 0.59x |

*Quality vs a 256-spp accumulated direct reference*, mean over the 7 walk keyframes at 720p
(`quality_summary.csv`, `docs/figures/quality_*.png`):

| Scene | Run | PSNR mean (min) | FLIP | Room pass |
| :- | :- | :- | :- | :- |
| gallery | direct 4 spp | 24.4 (22.6) dB | 0.065 | 9.3 ms |
| gallery | baked | 25.1 (22.5) | 0.069 | 0.10 |
| gallery | hybrid | 26.3 (22.4) | 0.065 | 0.53 |
| gallery | select | 27.7 (26.8) | 0.053 | 1.6 |
| gallery | direct 16 spp | 31.8 (30.0) | 0.033 | 41 |
| back1000 | direct 4 spp | 33.5 (29.7) | 0.027 | 43 |
| back1000 | baked | 32.2 (26.6) | 0.042 | 0.10 |
| back1000 | hybrid | 34.1 (26.5) | 0.039 | 0.47 |
| back1000 | select | 35.8 (31.9) | 0.032 | 20 |
| back1000 | direct 16 spp | 41.5 (37.7) | 0.015 | 184 |

Hybrid stops improving above 4 spp: 34.4 dB at 9 and at 16 spp on back1000. Its minimum comes
from the close-up keyframes, where the bake is magnified.

*Ablations* (`ablate.csv`, `docs/figures/ablate_recent.png`). The recent window and bake budget
were measured with hybrid, painting back1000 along the walk:

| Ablation | Setting | Frame p99 | Bake p99 | Most strokes direct | Stroke → baked p95 |
| :- | :- | :- | :- | :- | :- |
| recent K | 2 | 4.6 ms | 4.5 ms | 58 | 43 frames |
| recent K | 8 (default) | 5.3 | 4.9 | 56 | 44 |
| recent K | 32 | 9.9 | 6.0 | 85 | 54 |
| recent K | 128 | 26.0 | 7.2 | 193 | 156 |
| bake budget | none | 14.8 | 66 | 8 | 14 |
| bake budget | 2 ms | 5.0 | 3.8 | 176 | 186 |
| bake budget | 4 ms (default) | 5.9 | 5.6 | 54 | 45 |
| bake budget | 8 ms | 9.0 | 11.2 | 13 | 14 |
| bake budget | 8 tiles | 8.4 | 8.1 | 16 | 15 |

Binning, direct, walk median (p99):

| Scene | Binned | Unbinned | Speed-up |
| :- | :- | :- | :- |
| gallery | 16.9 (48.7) ms | 130 (231) ms | 7.7x |
| back1000 | 71 (313) ms | 130 (404) ms | 1.8x |

The earlier 1.16x at the default view understated binning. Over a walk, most of the view is
far from the strokes, and the gallery's swirls are local.

**Against the success criteria** (6650 XT, 1080p unless stated):

| Criterion | Target (stretch) | Result | Met? |
| :- | :- | :- | :- |
| Walk, no painting, p99 | ≤ 16.6 (8.3) ms | hybrid 1.5 ms on both scenes | yes (stretch) |
| Walk, painting, p99 | ≤ 16.6 (11) ms | hybrid 3.3 / 5.6 ms | yes (stretch) |
| 1,000 vs 10 strokes | ≤ 3x (1.5x) | hybrid 1.01x median | yes (stretch) |
| Hybrid vs best single method | no slower (≥ 20% faster) | back1000: 34.1 dB at 0.47 ms vs direct's 33.5 dB at 43 ms | yes |
| PSNR vs reference | ≥ 30 (35) dB | back1000 hybrid 34.1 dB mean, but 26.5 at close-ups; gallery 26.3 | partly |
| Stroke → sharp | ≤ 5 (2) frames | exact at once (drawn direct); in the bake after 5–7 frames (median) | yes |
| Atlas VRAM | ≤ 1 GB (512 MB) | 178 MB with mips | yes (stretch) |

- **Not yet measured:** the 1440p median, FLIP against 1 spp + TAA (that baseline doesn't exist), and flicker.
- **Caveat:** "frames" are offscreen GPU frames with vsync off, not display refreshes.

**Failure cases worth reporting.**
- *Select at close-ups.* It switches to direct where the bake would be magnified, so on back1000 it costs as much as direct (p99 308 ms). It wins on quality (35.8 dB) but is not interactive there.
- *Hybrid and baked at close-ups.* The bake is magnified: the minimum PSNR is 22–27 dB, and more spp doesn't help.
- *The gallery's fine detail.* Combs 4 cm apart and 1 cm veins alias. Even 4 spp direct (24.4 dB) loses to the mipmapped bake (25.1 dB). Only 16 spp direct passes 30 dB.
- *Small bake budgets with dense painting.* At 2 ms, up to 176 strokes wait direct, with a p95 of 186 frames to reach the bake.

**Open.**
- Surface-space temporal accumulation would address both close-up failures: more samples over time, without a magnified bake.
- Still missing: the 1 spp + TAA baseline, flicker, the 1440p median, and variance across repeated runs.

---

## 2026-11-30: marbled default room (`4913cd9`)

**Why.** The room showed only the base paint, scattered bullseye drops, so it "looked like
random dots". Real marbling, and the Shadertoy pieces it was compared to, come from a recipe:
lay a ground of ink, rake it, comb it, swirl it.

**What.**
- **Stone ground** (`--opt ground=stone`): a battal ground. Drops sit on a jittered 16 cm grid with random head starts and spread at equal speed, which is a weighted Voronoi with curved borders. It has thin veins, and 30% of drops hold an inner drop. There is one palette of four inks per surface.
- **Designs:** made of ordinary strokes (`src/utils/Design.h`).
  - Recipes: chevron, nonpareil, feather and swirl.
  - The gallery puts one recipe on each surface, and a spiral on each sphere face.
- **Defaults:** the design room starts in hybrid, so the design is baked at start-up. Stroke-file scenes keep the drops ground and the direct default, so earlier numbers still reproduce.
- **Python reference:** ported the stone ground. `--opt savestrokes` writes the design out for it.
- **Fix:** `--opt method=` searched from the current default instead of 0.

**Results.**

| Method (gallery, default view) | Room pass |
| :- | :- |
| direct | 7.2 ms |
| hybrid / select | 0.44 ms |
| baked | 0.08 ms |

- **Load-time bake:** the whole program starts and bakes in about 0.5 s.
- **GPU vs Python** (back wall, `--opt props=0`, matched 4 spp, `compare_view.py --ground stone`):

  | Scene | PSNR |
  | :- | :- |
  | stone ground alone | 47.0 dB |
  | stone with the nonpareil design | 35.4 dB |
  | drops ground with the same strokes | 41.3 dB |

  The differences are isolated pixels on ink edges, with no structure. The combed stone simply has more edges.
- **Bakecheck:** passes on the gallery, byte-identical at all 13 mip levels.
- **Sync validation:** clean in all methods and during painting.

**Open.**
- The 3 cm live brush barely shows on a busy pattern.
- The cylinder u seam cuts through the stone cells (it faces away from the default view).

---

## 2026-11-30: time-based bake budget (`620afb5`)

**Why.** A fixed tile count either overshoots or undershoots: tile cost varies about 15x with
stroke density.

**What.**
- `--opt bakems=X` (default 4 ms) stages tiles until their predicted cost would pass the budget.
- Each tile's weight is 4 plus the mean stroke-grid list length under it.
- The ms per unit of weight is learned from the bake pass's GPU timestamps, rising faster than it falls.
- `--opt bakebudget=N` keeps a fixed tile count.

**Results** (hybrid painting on back-1000, `--opt paint=1`):

| Budget | Frame p99 | Bake p99 | Most strokes direct |
| :- | :- | :- | :- |
| none | 17.2 ms | 110 ms | 8 |
| 8 tiles | 8.5 ms | 8.4 ms | 19 |
| 4 ms (default) | 4.9 ms | 4.7 ms | 30 |
| 8 ms | 9.1 ms | 8.9 ms | 15 |

- **Sparse wall:** a batch lands in 10 frames with the 4 ms budget, against 27 with 8 tiles.
- **Bakecheck:** byte-identical.

**Open.** At 2 ms, a huge first batch (about 237 dense tiles) leaves up to 93 strokes direct for
most of the run. Catching up when the direct window grows was considered.

---

## 2026-11-30: per-frame bake budget, staging, partial mips (`6a94c08`)

**Why.** One forward bake of back-1000 stalled a frame for 110 ms.

**What.**
- **Staging:** forward boundary moves bake tiles into a 2048² staging texture across frames. One copy, and `baked` moving, land in the same frame (an atomic flip).
- **Partial mips:** mips are rebuilt only under changed tiles.

**Results.**
- Mips: 1.1 → 0.3 ms.
- Hybrid painting frame p99: 17.2 → 8.5 ms (8 tiles a frame).
- Bakecheck byte-identical at budgets 0, 1 and 8.

---

## 2026-11-30: showcase objects and live curve painting (`50a856c`)

**What.**
- **Showcase objects:** a cube-sphere (equal-angle faces in a cross net) on a cylinder pedestal, and a pillar, as surfaces 4–6. `--opt props=0` gives the old room.
- **Live painting:** holding the button paints chained 3 cm segment strokes plus a live tail stroke. A chain is exact, because the segment brush integrates along a→b. Seam jumps end a curve. Backspace undoes a curve.
- **Incremental grid:** the stroke grid updates in place (`LiveGrid`).

**Results.**
- CPU stroke update: 0.007 ms/frame at 1,000+ strokes, previously a 1–6 ms full rebuild.
- Renders are bit-identical to a rebuilt grid.

---

## 2026-10-25: W1–W3 engine and Mixwell port (`de8eb54` … `46ccf7a`)

Reconstructed from commits and README.
- **Skeleton:** the W1 Vulkan skeleton: a first-person room (floor, flat walls, curved wall) with crosshair picking, and per-pass GPU timestamps.
- **Mixwell port:** the authors' MIT GLSL (`rdSegment`, `rdLine`, `rdNonpareil`) behind `marble()`, with a Python float64 reference (`reference/mixwell_ref.py`) as ground truth. This followed a GPU reset from a long single frame; see the caution below.
- **Stroke scaling before binning** (`reference/results/stroke_scaling_summary.csv`, default view, direct):

  | Layout, spp | 1,000 vs 10 strokes |
  | :- | :- |
  | back, 4 spp | 36.9x |
  | spread, 4 spp | 25.8x |

  1,000 back strokes at 4 spp cost 25.2 ms.
- **Stroke binning:** a per-surface grid of the strokes that can reach each cell. It's exact (bit-identical), but at most 1.16x faster, because dense scenes are dominated by strokes that really are in reach.
- **Bake atlas + methods:** direct / baked / hybrid / select, with exact incremental per-tile re-bake. Results on back-1000, default view:

  | Method | Room pass | PSNR vs truth |
  | :- | :- | :- |
  | direct | 24.7 ms | 26.5 dB |
  | baked | 0.07 ms | 27.9 dB |
  | hybrid | 0.2–1.0 ms | 34.4 dB |

  - A full re-bake takes about 249 ms.
  - At a 1 m close-up, the bake is magnified and loses about 8 dB to direct, which is why select exists. Select costs as much as direct at 1.7 m, because of its cross-fade.
- **References:** `--opt accumulate=N` builds multi-frame references.

**Caution recorded.** A 64-spp single-frame close-up of 1,000 strokes caused amdgpu ring
timeouts. Keep each frame at ≤ 16 spp.
