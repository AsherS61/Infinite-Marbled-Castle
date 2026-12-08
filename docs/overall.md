# Infinite Marbled Castle — Mixwell in 3D: Review

2026-12-08 · Ashira Boonfongmanee. Also kept as a Claude Doc; this file is the repo copy.

## Summary

Mixwell's per-pixel marbling runs in real time on the surfaces of a 3D Vulkan room once old strokes are baked and only new ones are evaluated per pixel. This **hybrid** holds a 1080p walk at 1.6–1.8 ms p99 (3.2–5.6 ms while painting) on an RX 6650 XT, and costs the same with 10 or 1,000 strokes (1.00x). Evaluating every stroke per pixel (direct) costs 34x more at 1,000 strokes and reaches 309 ms p99.

- **What works:** per-surface trays in metres, a stroke grid, an incrementally re-baked atlas under a 4 ms budget, and a tray-space surface cache (accum) that beats 1 spp + TAA by 43–71% in FLIP.
- **What doesn't yet:** close-ups. Within about 1 m the bake is magnified (hybrid minimum 24–27 dB), and the only method that fixes it per frame (select) costs as much as direct there.
- **On the sphere:** two sculptable ink balls that bulge with their ink, trade it, and merge.

## Background: Mixwell

*Mixwell: Sharp 2D Fluid Brushes for Progressive Physics-Based Mixing* (James & James, SIGGRAPH 2026 Best Paper, TOG 45(4)) marbles a single, still, flat 2D canvas at any resolution. Each brush (tine, comb, drop, segment) is a closed-form fluid flow. A colour is never stored; it is recomputed per pixel.

- **Inverse brush map:** to shade a pixel, undo the strokes newest to oldest through each brush's reverse-drift field. Then read the base paint where the point started.
- **Progressive sharpening:** samples accumulate over frames on the still canvas, so the image converges to a sharp, alias-free result.
- **Cost:** one undo per stroke per sample, so cost grows linearly with the number of strokes.

We kept the authors' MIT-licensed brush GLSL verbatim (`rdLine`, `rdNonpareil`, `rdSegment` from upstream `cd55250`). The only change exposes the segment integrator's step (0.10 upstream) as a parameter, bit-identical at the default.

**Why 3D is hard.** The paper's assumptions break in a first-person room:

| Paper assumes | In a 3D room |
| :- | :- |
| One flat canvas | Many surfaces, some curved or spherical, with no natural 2D canvas |
| A pixel is a fixed square of canvas | A pixel covers a patch that stretches with distance and angle, into a sliver at grazing angles |
| A still view, so samples accumulate | The camera moves, so screen-space history goes stale or smears |
| Strokes come from a 2D mouse | Strokes come from a 3D ray hitting a surface |
| A modest stroke count on screen | The camera can see every stroke on every surface at once, and the count keeps growing |

## Porting Mixwell to 3D

Every surface gets its own flat Mixwell canvas, a **tray** unrolled in metres. All the cost machinery then works on trays, so the brush maths never changes. More detail per item is in [MIXWELL_3D.md](MIXWELL_3D.md).

### Making a surface a canvas

| Problem | What we added | Where |
| :- | :- | :- |
| No 2D canvas | A tray per surface. Flat and curved walls, pedestal and pillar unroll isometrically (exact). The sphere uses an equal-angle cube-sphere net, which is not isometric but has no pole pinch. | `Mesh.cpp` |
| Many canvases in one image | Surface ids (up to 8). Each 32-byte stroke carries its surface, and one stroke buffer serves them all. | `strokes.glsl`, `Stroke.h` |
| Strokes from a 3D ray | CPU raycast to tray UV. A held button paints chained 3 cm segments plus a live tail. A curve stops at a surface edge or a seam jump. | `imc.cpp`, `Painter.*` |
| A pixel's patch varies | Footprint from `dFdx`/`dFdy` of tray UV, box-filtered with 2 x 2 stratified samples. The bake uses mips and 16x anisotropic filtering. | `room_body.glsl`, `marble.glsl` |
| Sphere seams | The 7 outer net edges are glued by rigid tray maps. Undo folds a point across a seam and moves strokes into its frame. Only the cube corners stay approximate. | `CubeSeams.*`, `cube_seams.glsl` |
| A ground on every surface | Procedural stone (battal) and drops grounds with a palette per surface, built from integer hashing so Python can reproduce them. | `mixwell_paint.glsl` |
| Proof the port is right | A float64 Python reference. GPU vs Python on the back wall: 47.0 dB (ground), 35.4 dB (design). The remaining differences are isolated edge pixels. | `reference/mixwell_ref.py` |

### Making it fast: the methods

Five ways to evaluate `marble()` were built and compared, plus a TAA baseline.

| Method | How it shades a pixel | Strength | Weakness |
| :- | :- | :- | :- |
| direct | Undoes every stroke per sample | Exact and sharp | Cost grows with stroke count (34x from 10 to 1,000) |
| baked | Reads a mipmapped atlas of all strokes | Cheapest (0.1–0.3 ms) | Blurs up close; every new stroke must be baked first |
| hybrid (default) | Undoes only the recent strokes, then reads the bake where the point lands | Flat cost in stroke count; new strokes are exact at once | Bake magnified at close-ups |
| select | Direct where a pixel is under half a bake texel, hybrid elsewhere, cross-faded | Best per-frame quality | As expensive as direct at close-ups |
| accum | Hybrid plus a tray-space cache of exact samples, finer than the bake | Sharpens close-ups while the camera moves | About 2 ms over hybrid; converges only while the view holds |
| 1 spp + TAA (baseline) | Screen-space jittered history with neighbourhood clamping | Cheap extra passes (0.08 ms) | Smears and flickers |

The supporting machinery, all exact unless noted:

- **Stroke grid:** a per-surface grid lists the strokes that can move a point in each cell. The walk re-reads the list of the cell the point is in now, and the output is bit-identical to the unbinned walk. Speed-up on direct: 2.5x (gallery), 1.8x (back-1000).
- **Bake atlas:** one mipmapped sRGB atlas, 256 texels/m, skyline-packed (91% used, 121 MB with mips). Moving the baked boundary re-bakes only the 64 x 64 tiles the crossed strokes reach, and rebuilds mips only under them (1.1 → 0.3 ms).
- **Bake budget:** new bakes go to a staging texture under a 4 ms GPU budget, then flip into the atlas in one frame. Tile cost is predicted from stroke density and learned from GPU timestamps. Painting on back-1000 dropped from 17.2 to 4.9 ms p99.
- **Warped-footprint read:** recent strokes stretch a sample's footprint (a rake compresses paint into lines), so hybrid filters the bake over the warped footprint, not the screen one.
- **Accum details:** cells are hashed by (surface, level, cell) and sized to the footprint after the recent strokes are undone. Samples are R2-stratified. Re-baked tiles bump an epoch, so painting never ghosts.

### The sphere: ink balls

On the sphere the port goes past a flat tray: the balls are painted, stirred, sculpted and mixed. Each step reuses the same tray, stroke and bake path, so the Mixwell evaluation itself is unchanged; the bulge and the sculpting move the mesh, and the tray UV rides along.

| Date | Feature | How it works | Cost (RX 6650 XT) |
| :- | :- | :- | :- |
| 2026-12-08 | Balls merge like ink | Joined balls grow a rolling-ball fillet bridge (4 cm). Ink pours both ways through the join for 3 s, and the two marblings cross-fade across it. | Bridge mesh ~1 ms CPU |
| 2026-12-06 | Bake skips off-net tiles | On glued balls, tiles out of reach of every face are no longer re-baked (exact). They were half the staged tiles. | Mix p99 20.6 → 17.4–17.9 ms |
| 2026-12-05 | Ball mixer (J) | An invisible two-arm comb of 8 cm tines spins over both balls for 16 s, painting and carrying each ball's ink to the other. | 1080p GPU frame 10.0 ms median, 17.4–17.9 ms p99 |
| 2026-12-05 | Two balls that trade ink | A second ball, collision push-out, and a new drop brush (`BRUSH_DROP`, 50.5 dB vs Python). Balls within 2 cm run together. | Room pass 0.97 → 1.68 ms |
| 2026-12-05 | Sculpting | Bi-scale regularized Kelvinlets (de Goes & James 2017) pull the CPU mesh. Tray UV is untouched, so the marbling rides along. A stretch limit and surface tension stop tearing. | CPU 2.3–2.9 ms median, ~11 ms at the limit |
| 2026-12-04 | Ink ball | The sphere stirs itself (automatic painters) and its vertices rise with ink luminance (undo recent strokes, read the bake, as hybrid does). | Sphere close-up hybrid 6.8 vs 2.4 ms |
| 2026-12-01 | Combs, time-lapse, studio look | 5- and 9-tine combs held rigid along the curve, a time-lapse replay, AO + key/fill lighting, raised ink. | — |

The balls scene (two balls floating in a dark void, with an orbit viewer) and the walls scene swap live with N.

## Performance

Hybrid meets every timing target at its stretch level, and its cost does not grow with stroke count. Quality per frame passes 30 dB on back-1000 but not on the gallery's fine detail, and not at close-ups. All numbers are from an AMD RX 6650 XT (RADV, Mesa 26.2.6) with vsync off and GPU timestamps; the Intel Arc machine is not measured yet.

### Frame time over the walk

Frame time p99 over a 600-frame scripted walk at 1920x1080 (`reference/results/eval/walk.csv`, re-run 2026-12-01). Gallery has 526 strokes, back-1000 has 1,000. Targets: 16.6 ms (minimum), 8.3 ms still / 11 ms painting (stretch).

| Method | Gallery still | Gallery painting | back-1000 still | back-1000 painting |
| :- | -: | -: | -: | -: |
| direct | 52.8 ms | 53.5 ms | 309.0 ms | 324.4 ms |
| select | 19.6 | 19.7 | 317.8 | 327.8 |
| 1 spp + TAA | 13.7 | 14.2 | 71.4 | 72.7 |
| accum | 5.2 | 5.6 | 7.1 | 10.3 |
| **hybrid** | **1.7** | **3.2** | **1.6** | **5.6** |
| baked | 0.34 | 2.6 | 0.31 | 4.7 |

Direct and select are not interactive with 1,000 strokes: select falls back to direct at close-ups. 1 spp + TAA is also slow on back-1000 (71 ms p99), because its one sample is still a full direct walk. Accum stays under the 11 ms painting stretch target. Per-frame plots: [walk_gallery_still](figures/walk_gallery_still.png), [walk_gallery_paint](figures/walk_gallery_paint.png), [walk_back1000_still](figures/walk_back1000_still.png), [walk_back1000_paint](figures/walk_back1000_paint.png), and stroke scaling in [scaling](figures/scaling.png).

### Quality against cost

PSNR against a 256-spp reference (mean of 7 walk keyframes, minimum in brackets) and room pass time, at 1280x720 (`reference/results/eval/quality_summary.csv`, re-run 2026-12-01).

| Method | Gallery PSNR | Gallery room pass | back-1000 PSNR | back-1000 room pass |
| :- | -: | -: | -: | -: |
| baked | 27.4 (24.5) dB | 0.10 ms | 32.2 (26.6) dB | 0.07 ms |
| **hybrid** | **28.8 (24.4)** | **0.47** | **34.1 (26.5)** | **0.41** |
| select | 30.3 (29.2) | 1.09 | 35.8 (31.9) | 21.5 |
| direct 4 spp | 27.7 (25.5) | 9.24 | 33.5 (29.7) | 46.5 |
| direct 16 spp | 34.9 (32.8) | 42.6 | 41.5 (37.7) | 195.7 |

Hybrid matches direct 4 spp quality at 20–110x lower cost. On back-1000 it scores 34.1 dB at 0.41 ms against direct's 33.5 dB at 46.5 ms. Hybrid stops improving above 4 spp (34.4 dB at 9 and 16 spp): its error is the magnified bake at close-up keyframes, where its minimum is 24–27 dB. Figures: [quality_gallery](figures/quality_gallery.png), [quality_back1000](figures/quality_back1000.png).

### Against the success criteria

| Criterion | Target (stretch) | Result | Met |
| :- | :- | :- | :- |
| Walk p99, no painting, 1080p | ≤ 16.6 (8.3) ms | hybrid 1.6–1.8 ms | stretch |
| Walk p99, painting, 1080p | ≤ 16.6 (11) ms | hybrid 3.2–5.6 ms | stretch |
| Median at 1440p | ≤ 25 (16.6) ms | hybrid 1.3–1.4 ms (2026-11-30 run) | stretch |
| 1,000 vs 10 strokes | ≤ 3x (1.5x) | hybrid 1.00x; direct 33.8x | stretch |
| Hybrid vs best single method | no slower (≥ 20% faster) | back-1000: higher PSNR than direct at 1/110 the room pass | stretch |
| PSNR vs 256-spp reference | ≥ 30 (35) dB | hybrid 34.1 (back-1000), 28.8 (gallery); close-up minima 24–27 | partly |
| FLIP vs 1 spp + TAA | 20% (40%) lower | accum 43–71% lower held still, 62–73% walking | stretch |
| Stroke → sharp | ≤ 5 (2) frames | exact at once (drawn direct); baked after a median 5–7 frames | yes |
| Atlas VRAM | ≤ 1 GB (512 MB) | 121 MB with mips | stretch |
| Surfaces | flat + curved (+ sphere) | flat, curved, cylinder, sphere with glued seams | stretch |

### Other measurements

- **Accum at close-ups held still** (720p, 256 frames): 32.6 dB and FLIP 0.026 on the gallery back wall, against TAA's 26.6 dB and 0.081. Converged flicker is 0.001–0.002 levels a pixel against TAA's 0.8–1.1. It costs about 2 ms of frame time over hybrid at 1080p. Figures: [converge_gallery](figures/converge_gallery.png), [converge_back1000](figures/converge_back1000.png), [motion](figures/motion.png).
- **Bake budget**, painting 94 segments on back-1000 at 720p: with no budget, frame p99 is 17.2 ms (bake pass 110 ms). With the default 4 ms budget it is 4.9 ms, and at most 30 strokes wait as direct.
- **Recent-window ablation** (hybrid, painting back-1000): frame p99 is 4.6 ms at K = 2, 5.3 ms at the default K = 8, and 26.0 ms at K = 128 ([ablate_recent](figures/ablate_recent.png)).
- **Full re-bake** of back-1000 takes about 249 ms, which is why baking is incremental and budgeted.
- **Balls scene, mixer run** at 1080p: GPU frame 10.0 ms median and 17.4–17.9 ms p99, after the off-net tile skip (20.6 ms before). Idle balls cost 0.84 ms of room pass.

## Failure cases and limitations

Close-ups are the one case no method handles cheaply in a single frame. Everything else that failed was measured, and was either fixed or dropped.

**Failure cases**

- **Close-ups within about 1 m:** the bake is magnified, so hybrid and baked bottom out at 24–27 dB, and more spp doesn't help. Select fixes the quality but costs 318 ms p99 on back-1000. Accum fixes it only while the view holds still.
- **Fine detail:** the gallery's 4 cm combs and 1 cm veins alias. Only 16 spp direct (34.9 dB at 43 ms) or select pass 30 dB there.
- **Small bake budgets with dense painting:** at 2 ms, up to 57 strokes wait direct, with a p95 of 42 frames to reach the bake (176 and 186 before the catch-up rule).
- **Long stirs on the balls:** frame p99 grows with the strokes on the ball, from about 10 ms at 30 s to about 25 ms at 150 s with 4 stirrers.

**Tried and not kept**

| Idea | Result | Why dropped |
| :- | :- | :- |
| Accum refinement (finer cells pass samples down) | +0.2 dB at most, room pass 4.5 ms vs ~1 ms | Pixel-sized cells are already best against a box-filtered reference |
| Catch-up cap for automatic painters | No gain | The bulge's per-vertex taps, not the bake, dominate the room pass |
| Bulge height cache | Gained about nothing | Removed |
| Two-way collision push between balls | Balls ratcheted apart and exploded into shards head-on | Made one-way: only the ball last held gives way |
| Drawn tool models for the mixer | Worked | Removed at the user's request |
| Balls drifting together to merge | Worked | Removed at the user's request; the bridge mesh replaced it |
| 64-segment ball faces | Tiny triangles tripled the room pass while mixing | 32 segments a face; idle balls 3.6 → 0.84 ms |

**Limitations of the port**

- **Strokes don't cross surfaces.** A stroke at the floor–wall corner stops at the edge, because each tray is independent.
- **The sphere isn't isometric.** Brush width varies slightly across a cube face, and the cube corners stay approximate even with glued seams.
- **Hard seams remain** on the cylinders' u seam, and on the sphere with `seams=cut`, the evaluation's setting.
- **The bulge, sculpting and merging are not Mixwell.** The paper's flow only slides ink along a surface; these are art choices on top.
- **Single GPU so far:** all numbers come from one RX 6650 XT, and each walk configuration was run once.

## Next steps

- [ ] Run the remaining evaluation suites: `res1440`, `repeat` (run-to-run spread) and `topology` (each surface alone, the topology ablation).
- [ ] Make accum converge faster while the camera walks.
- [ ] Measure the Intel Arc 125H machine (README, "Another GPU").
- [ ] Re-check old-behaviour byte-identity after the bridge work, and commit the uncommitted ball features.
- [ ] Tag `v1.0` for D3.
