# Infinite Marbled Castle — Project Context

Planning context for the 2110479 Computer Graphics term project (Chula, 2026). It was compiled from the proposal drafts and the Claude planning session of 2026-10-16. The latest proposal is **V2**, which lives in Tawan's shared Google Doc ("Real" tab). This file summarizes it plus the decisions and open issues raised in review.

## Code

- **Build and run:** `make imc` (Release). `make imc TYPE=Debug` turns on validation.
- **Check headless:** `./build/imc --headless --save report/x.png --mode 0..3`, then look at the PNG.
- **Framework:** copied from the user's `../Lab08-Textures` lab code. It's a function-style Vulkan wrapper in `src/core` (`createX` / `destroyX`), and the frame loop is `runWindow` + `FrameHooks` in `src/core/Frame.h`. `Params.h` must stay byte-identical with `shaders/params.glsl`.
- **Integration point between the engine (Ashi, Person A) and Mixwell (Tawan, Person B):** `vec3 marble(vec2 trayUV, vec2 dUVdx, vec2 dUVdy)` in `shaders/marble.glsl`. Tray UV is in metres on the unrolled surface. The strokes come from `shaders/strokes.glsl` (engine-owned): `drawSurface()`, `strokeCount()`, `strokeAt(i)`, `struct Stroke` (32 bytes, mirrors `src/utils/Stroke.h`).
- **Git:** IMC is a submodule of `../` (the ComputerGraphics repo). Commit freely; always ask before `git push`.

## Status (end of 2026-10-25)

**Branch:** `skeleton`, in this folder, is the only working branch. The `mixwell` branch and its `../mixwell` worktree were retired on 2026-11-30, after everything on them had been merged into `skeleton`. The Mixwell code (`marble.glsl`, `mixwell_*.glsl`, `reference/mixwell_ref.py`) is now worked on here too. Commit only when the user asks, and always ask before `git push`. `README.md` has every flag and the full API.

**Built:**
- **Room:** a first-person test room (floor, flat walls, a curved wall) with a crosshair.
- **Strokes:** each mouse drag becomes a stroke, stored in a GPU stroke buffer.
- **Marbling:** Mixwell `marble()`, with a configurable brush step (`--knobf`).
- **GPU timing:** per-pass timestamps.
- **Stroke binning:** per-surface grid. It's exact, but measured at most 1.16x faster, because dense scenes are dominated by the work of in-reach strokes.
- **Bake atlas:** with exact incremental per-tile re-bake.
- **Methods:** direct / baked / hybrid / select / accum, all in `marble()`.
- **Accumulation reference:** `--opt accumulate`.
- **Bake budget (2026-11-30):** forward boundary moves bake into a staging texture under a time budget (`--opt bakems`, default 4 ms). Tiles are weighted by stroke-grid density, and the cost of a unit of weight is learned from GPU timestamps. `--opt bakebudget=N` sets a fixed tile count instead. A finished batch is copied in and `baked` flips in one frame. It's exact; bakecheck is byte-identical at all mip levels. Mips are rebuilt under changed tiles only (1.1 → 0.3 ms). Hybrid painting on back-1000: frame p99 17.2 → 4.9 ms.
- **Showcase objects (2026-11-30):** a cube-sphere on a cylinder pedestal and a pillar are surfaces 4–6. `--opt props=0` gives the old 4-surface room, so use it to reproduce the numbers below.
- **Marbled default room (2026-11-30):**
  - Ground: a stone (battal) ground, `--opt ground=stone`, with a curved weighted Voronoi and a palette per surface.
  - Design: a gallery of classic recipes made of strokes (`src/utils/Design.h`): chevron, nonpareil, feather and swirl.
  - It starts in hybrid, with the design baked at start-up.
  - Stroke-file scenes keep the drops ground and the direct default, so the numbers below still reproduce. For earlier empty-room numbers (e.g. `--opt paint=1` with no file), add `--opt design=none`.
  - Checked: the Python reference has the stone ground (GPU vs Python, matched 4 spp: 47.0 dB for the ground alone, 35.4 dB with the back-wall design; the differences are isolated edge pixels). Bakecheck passes and sync validation is clean.
- **Live painting (2026-11-30):** holding the button paints a curve of chained 3 cm segments plus a live tail stroke. The stroke grid updates in place (CPU 0.007 ms/frame at 1,000+ strokes, previously a ~1–6 ms rebuild). `--opt paint=1` benchmarks it headless.

- **Evaluation (2026-11-30):**
  - `reference/evaluate.py` runs the walk, scaling, quality, ablate and plots suites, using `--opt walk=1`, `--opt walkat=t` and `--opt csv`.
  - At 1080p, hybrid holds walk p99 at 1.5 ms, and 3.3–5.6 ms while painting.
  - Hybrid's cost with 1,000 vs 10 strokes is 1.01x.
  - Failure cases: close-ups, where select costs as much as direct (308 ms p99) and the bake is magnified (min 22–27 dB); and the gallery's fine detail aliasing (< 30 dB).
  - Full tables are in `docs/LOG.md`.

- **Accum + TAA (2026-11-30):**
  - `--opt method=accum` adds a surface cache (`shaders/accum.glsl`) of the baked marbling at finer than the bake, filled under a 4 ms room-pass budget.
  - `--opt taa=1` is the 1 spp + TAA baseline.
  - At close-ups held still, accum reaches 30.1 dB with FLIP 0.041 (TAA: 24.3 dB, 0.136) and doesn't flicker.
  - While walking it gains little over hybrid.
  - Details are in `docs/LOG.md`.

- **2026-12-01:**
  - **Atlas:** skyline packing (91% used, 121 MB, was 62% / 178 MB).
  - **Bake catch-up:** `--opt bakecatchup`, default 4x. Past 4 x `recent` strokes waiting, the budget grows.
  - **Accum level fix:** cells clamp below a texel, so accum no longer switches off where a pixel is 0.7–1 texel. Left walls: gallery 26.4 → 30.8 dB, back1000 35.7 → 41.9 dB.
  - **Refinement:** tried and off by default (`--opt accumrefine`). The half-pixel "win" was that gap, not finer cells.
  - **Fixed:** the crash when a key was pressed while painting.
  - **Bolder room:** `--opt designscale` (default 3) scales the gallery and the stone ground. The window brush starts at 12 cm (headless stays 3 cm), and the brush ring is always on. Gallery numbers before this are at `designscale=1`.
  - **Presentation:**
    - R cycles brush presets (one tine / 5-tine rake / 9-tine comb, 50 cm). Comb tines must be thick, because thin Mixwell tines barely mark the design.
    - T plays a time-lapse of the room's strokes.
    - The studio look (`--opt shading=studio`, AO + key/fill + tone curve) is the default; `evaluate.py` pins `shading=plain`.
  - **Topology:** `--opt solo=<surface>` and `evaluate.py topology` (the topology ablation).
  - **Accum fix:** cells are now sized from the footprint warped by the recent strokes (sphere 24.8 → 31.4 dB), and samples are stratified (R2).
  - **Raised ink:** `--opt relief` / `gloss`, studio only.
  - Eval re-run (walk, scaling, quality, motion, converge, ablate) after these changes; written up in `docs/LOG.md` on 2026-12-04, README numbers updated.
- **Ink ball (2026-12-04):** `--opt inkball=n` / I: the sphere stirs itself (automatic painters) and bulges with its ink (`room.vert`, via `shaders/mixwell_undo.glsl`).
  - The bulge is now the room's default too (`--opt inkbulge`, 0.2; needs glued seams), so the unstirred ball holds the design in relief. Sphere close-up hybrid at 1080p: 6.8 vs 2.4 ms round.
  - Studio shading now picks the lit side from the triangle (`look.glsl`), which fixed black outline rims.
  - **Seams glued (same day):** the sphere's 7 net seams are joined by rigid tray maps (`CubeSeams.*`, `cube_seams.glsl`).
    - At first only with the flag. Now it's the room's default: `--opt seams=glued|cut`, cut for stroke-file scenes, and `evaluate.py` pins `cut`.
    - A sphere close-up costs more glued: hybrid 2.4 vs 0.5 ms at 1080p.
  - **What that covers:** `mwUndo` folds points over seams and moves strokes across them, the ground is 3D, and the grid and bake list the moved copies. bakecheck passes, and binned == unbinned.
  - **Cost:** stirring frame p99 is about 8 ms, because the bake overruns its 4 ms budget on about 1 bake frame in 4.
  - **Bolder defaults (same day):**
    - bulge 0.2 m per unit of luminance;
    - 4 stirrers for I, and with 3 or more the last one stirs the cap;
    - runs of 1200 segments.
  - **Cost of the bolder defaults:** 4 stirrers at 30 s give frame p99 about 10 ms; at 150 s, about 25 ms. The cost grows with the strokes on the ball, and `inkballr` is the lever.

- **Plain floor and pedestal (2026-12-04):**
  - `--opt plain=` (default `floor,pedestal` in the room, `none` with a stroke file) draws those surfaces as plain stone blocks, with no design and no painting.
  - `evaluate.py` pins `plain=none`, and `plain=none` is byte-identical to before.

- **Sculpting the ball (2026-12-05, uncommitted):**
  - Paint across the ball and off its edge (left button): the curve pulls the ball out after it; drag back or scroll down to pull it in. Right-drag pulls without painting. Hold X to ease it back to round. Headless: `--opt pulledge=m`, `--opt pulls=n` (`pulllen`, `sculptr`).
  - Bi-scale regularized Kelvinlets (de Goes & James 2017) on the CPU mesh (`src/utils/Sculpt.*`), in steps of ≤ ε/5 so it doesn't fold. Tray UV is untouched, so the marbling rides along, and picking sees the new shape.
  - Limits so it can't tear: a step that stretches a triangle past 6x (`sculptstretch`) or turns one over is halved, then refused, so the arm stops at its limit; pulled 15 cm further, the grip lets go. Surface tension (`tension`, 0.1) smooths the offset from round every frame the ball is shaped.
  - CPU while pulling: median 2.3–2.9 ms a frame, spikes to about 11 ms at the limit. Unsculpted renders are byte-identical.

- **Two balls that trade ink (2026-12-05, uncommitted):**
  - `--opt balls=2` (room default with glued seams; 1 with a stroke file or `seams=cut`; `evaluate.py` pins 1): "sphere2", surface 7, 20 cm left of the first. `--opt balls=1` is byte-identical to before.
  - Arms can't go into the other ball (`pushOut` in `Sculpt.*`, inside each drag step). Pressing lays ink drops on both, each in the other's ink (read from the bake atlas), every 0.25 s.
  - New drop brush `BRUSH_DROP` (ink in `extra` as sRGB bytes), GPU + Python (50.5 dB matched), binned == unbinned, bakecheck passes on glued balls.
  - Headless: `--opt eye=-2.2,1.5,1.3 --opt pulledge=-0.9`. Room pass 0.97 → 1.68 ms with the second ball.
  - **Smoother join (same day):** soft contact (a Kelvinlet push), and a neck laid over the balls' own shapes (`updateNeck`, `--opt neck=`, 0 off), recomputed each frame so it can't grow. The ink bulge is calmed around it (`tangent.w`). Once within 2 cm the balls run together and stay joined after letting go; they part when pulled past the neck's reach, or with X. While joined: about 9.3 ms CPU a frame. The collision push is one-way (only the ball last held gives way): pushed both ways, the balls ratcheted apart and exploded into shards when pressed head-on (`pulledge=-1.2`). Headless check: add `--opt afterframes=600 --opt endeye=... --opt endlook=...` (see README).

- **Ball mixer (2026-12-05, uncommitted):** J (`--opt mixballs=1` headless, `mixtine`, `mixdrop`): an invisible comb (two arms of five 8 cm tines) spins over both balls for 16 s, painting where its tines come down and carrying each ball's ink to the other as drops. Off: byte-identical. A run at 1080p: GPU frame 10.0 / 20.6 ms median / p99 (after the 2026-12-05 optimizations). Drawn tool models (`--opt tools=`) were tried the same day and removed at the user's request.

- **Two scenes (2026-12-05, uncommitted):** `--opt scene=walls|balls|room`, N swaps walls and balls live. walls (default): floor + 3 walls. balls: the two balls floating in a dark void (`backdrop.frag`), free all round (no pedestal hold, bulge everywhere). room: the old everything-together room, the default with a stroke file, `props=0`, `solo`, `balls=1` or `seams=cut` (so `evaluate.py` is unchanged); `inkball`/`mixballs`/`pulledge`/`pulls` default to balls. `Params` grew `scene` (432 bytes). Proof with `scene=room`: byte-identical. **Add `--opt scene=room` to reproduce earlier room numbers without those flags.**

- **Settling (2026-12-05, uncommitted):** `--opt settle=s` (default 0.5 in walls/balls, off in room): still for s seconds, hybrid bakes its `recent` strokes too. Idle balls at 1080p: room 3.6 → 1.3 ms. Measured: in a mix run the bulge's per-vertex ink taps are the room pass (9.9 ms vs 2.6 ms with `inkbulge=0`); a catch-up cap for automated painters was tried and dropped (no gain).

- **Ball optimizations (2026-12-05, uncommitted):** bulging balls are 32 segments a face (`--opt ballsegments=`, was 64; the bulge footprint is fixed at 4.9 cm): the 64-segment mesh's tiny triangles tripled the room pass while mixing. `--opt autocatchup=` (1.5) caps the bake catch-up while stirrers/mixer run. 1080p: idle balls room 3.6 → 0.84 ms; mix run frame 13.7/32.9 → 10.0/20.6 ms; joined-balls CPU 9.6 → 1.6 ms. A bulge height cache was built, gained ~nothing, and was removed. The window presents with mailbox (`--opt present=`, was FIFO): at 720p a mix frame is ~5.3 ms median with a third over 6.9 ms, which FIFO on the user's 144 Hz screen turned into 72 fps stutter; smaller bake budgets don't help (the room pass grows as much). Proof with `ballsegments=64 scene=room`: byte-identical.

- **Balls orbit viewer (2026-12-06, 165bf58):** in the window's balls scene the cursor is free and aims the brush; a drag that starts off the balls orbits about the point between them, scroll zooms; `--opt orbit=0` keeps first-person (`FrameHooks::viewer`, `sculptFrame` takes the aim camera). README rewritten by scene (walls / balls / both / headless), technical sections kept under "How it works". Not yet tried in a window.

- **Bake skips off-net tiles (2026-12-06, f9ae301):** on glued balls, `markStroke` no longer marks tiles wholly farther than `CUBE_SEAM_BAND` (+1 texel) from every face: `mwUndo` leaves those texels unmoved, so strokes never change them (exact; bakecheck PASS on both paths). They were about half the staged tiles in a mix run and spoiled the bake-cost prediction (p95 actual/predicted 1.70 → 1.32). Mix run 1080p: frame p99 20.6 → 17.4–17.9 ms, bake p99 11.2 → 8.0, room median 6.9 → 6.2. `--opt csv` gained bake columns (atlas/staged tiles, weight, predicted ms, catch-up). `autocatchup` re-checked: 1.0 worse (20.3), 1.25 ≈ 1.5, kept 1.5. Next idea: rebase the bake on itself for long stirs.

- **Balls merge like ink (2026-12-08, uncommitted):** joined balls' neck opens over 0.8 s into a rounded bridge with a fillet (`NeckShape::fillet`; the balls don't move: a drift together was tried and removed at the user's request), then for 3 s their ink pours both ways through the join (`Pouring` in imc.cpp: drops + tines along `surfaceWalk` from `neckRim`). Flags `neckmeet fillet fusegrow fuseblend fuseshade pour pourdrop`. **Bridge (night, default):** `makeBridge` in `Sculpt.*` builds a tube mesh between joined balls every frame, a rolling-ball fillet (`bridgeradius`, 4 cm) found on per-ball height maps across the contact axis; the neck lays no offset any more (`NeckShape::pull` 0; `--opt bridge=0` restores the pulling neck), so the balls don't move. ~1 ms CPU. `IMC_BRIDGE_DUMP=<file>` writes an OBJ. CPU harnesses in the session scratchpad (`bridgeh`). Tuned headless + a CPU harness; old-behaviour byte-identity not run. After the user tried it: the join cross-fades the two marblings (`blendAcross`, second vertex stream, `fuseblend`), the neck fades out smoothly where the ball turns away (no ridge).

**Project log:** `docs/LOG.md`. Add a dated entry for every piece of work, with what, why, results and the command that produced them.

**Key results** (6650 XT, 720p, 4 spp):
- **back-1000, default view:**

  | Method | Room pass | PSNR vs truth |
  | :- | :- | :- |
  | direct | 24.7 ms | 26.5 dB |
  | baked | 0.07 ms | 27.9 dB |
  | hybrid | 0.2–1.0 ms | 34.4 dB |

  Hybrid cost tracks the recent window, not the total stroke count.
- **Full re-bake:** about 249 ms for back-1000.
- **1 m close-up:** the bake is magnified and loses about 8 dB to direct. That's why the select method exists.

**Next:**
- Run `res1440`, `repeat` and `topology` (the rest were re-run on 2026-12-01).
- Accum: converge faster while walking.
- Intel Arc numbers: run on the second machine (README, "Another GPU").
- Tag `v1.0` (D3). PR #8 is already merged.

**Caution:** a 64-spp single-frame close-up render of 1,000 strokes caused amdgpu ring timeouts. Keep each frame at ≤16 spp; use `--opt accumulate` for references.

## Team

- **Tawan Jitroongruangnij** (Day): owns the shared proposal Google Doc
- **Ashira Boonfongmanee** (Ashi)

The weekly plan still uses "Person A / Person B". Roles must be traceable from commits.

## One-line pitch

The player paints Mixwell marbling strokes onto 3D surfaces (flat, curved, spherical walls) in a first-person Vulkan room, in real time. We measure when marbling should be **baked**, **evaluated directly**, or **hybrid**.

The inspiration is the endless rooms of the Infinity Castle (*Demon Slayer*). The long-term vision is a castle where every room has procedural GPU-generated marbled walls. The 5-week scope is only the core technique.

## Research anchor

**Mixwell: Sharp 2D Fluid Brushes for Progressive Physics-Based Mixing.** James & James, SIGGRAPH 2026 Best Paper, TOG 45(4).

- We reimplement the core evaluation (inverse brush map + the periodic trick) in GLSL compute shaders. We start from the authors' MIT-licensed GLSL.
- We keep only 2–3 brushes: comb, tine, drop.
- Demo: https://dougjam.github.io/mixwell-2026/demos/webgpu/app/Mixwell.html
- The course lists Mixwell as a ★★ topic ("fluid brush, infinite-resolution marble pattern; measured by FPS at 4K and pattern sharpness"). That fits a 1–2 person team.

## Research question

When should marbling on a 3D surface be baked into a texture, evaluated directly per pixel, or mixed? And can a hybrid that picks the best method **per tile** beat both?

What we explore:
- **Surface topology:** flat walls, curved walls, spheres
- **Baked vs rendered:** baked texture with mipmaps vs direct per-pixel evaluation
- **Static vs dynamic:** surfaces nobody is painting vs surfaces getting new strokes
- **Hybrid optimization:** use the best method at the best time, per tile. This is the main contribution.

## Problem

Mixwell is sharp and resolution-independent, but only on a still 2D canvas. In a first-person 3D room:
- (a) the camera moves, so accumulated samples go stale
- (b) walls at grazing angles alias, and there are no mipmaps to fall back on
- (c) every stroke adds a deformation step, so cost grows as the player paints
- (d) no single method wins everywhere:
  - baked is cheap, but blurs up close and goes stale while painting
  - direct is sharp, but expensive

## Goals (V2)

**Primary**
- Create and evaluate static Mixwell texture in a regular first-person 3D room.
- Create and evaluate dynamic Mixwell texture in the same room.

Suggested rewording from the review, to put the research in the goal: "Compare baked, direct and hybrid evaluation of Mixwell on static and dynamic surfaces in a first-person 3D room (quality vs frame time)."

**Stretch**
- Mixwell in a section of an Infinity-Castle-style model. Use self-made geometry; see the ethics note below.
- An interactive wall or door that reacts to a user mixing action. The door is a **stretch** goal in V2.

## Design pipeline

V2 says Vulkan 1.4+; see the decisions section. There is one GPU timestamp per pass.

1. **Stroke input + binning**
   - A mouse ray hits a surface, and the stroke is stored in tray UV.
   - A compute pass bins strokes into surface tiles (like tiled light culling) and marks touched tiles dirty.
2. **G-buffer**
   - Contents: surface ID, tray UV, UV derivatives, depth.
   - Surface mappings:
     - flat walls unroll into one strip
     - curved walls unroll by arc length
     - spheres use a cube-sphere mapping, so the pattern doesn't pinch at the poles
3. **Method selection**
   - Each tile is *static* (unpainted for N frames) or *dynamic*.
   - From its state, screen footprint and stroke count, each tile uses one of:
     - **baked**: static and far away
     - **direct**: close up or dynamic
     - **hybrid**: old strokes baked, new strokes evaluated directly
   - A short cross-fade on each switch avoids pops.
4. **Bake + resolve**
   - Static tiles are baked into a mipmapped cache atlas, under a per-frame tile budget.
   - Direct pixels trace back only through their own tile's strokes, with samples adapted to the pixel footprint.
5. **Temporal accumulation in surface UV, not screen space**
   - Each frame takes a few samples and blends them into a running average stored per point on the surface.
   - A wall gets sharper the longer it stays in view, even while the camera moves. This fixes problem (a); screen-space TAA would smear instead.
   - A stroke resets the history of the tiles it touches, so old paint doesn't ghost. V2 dropped this sentence; it should be re-added.
   - This matters most for direct-evaluated tiles. Baked tiles are already stable.
6. **Door check** (stretch)
   - Measures the painted share of the door from stroke coverage, not from the rendered image, so accumulation never delays it.
   - Opens the door past a threshold.

## Success criteria

These targets are for the **AMD RX 6650 XT**, proposed on 2026-10-16 to replace V2's table. Conditions: RADV/Mesa, vsync off, GPU timestamps. They are spec-based estimates, not measured; we re-check them at the W3 midpoint once the first per-pass timing table exists.

| Metric | Minimum | Stretch |
| :- | :- | :- |
| Frame time @1080p, p99, scripted walk (no painting) | ≤ 16.6 ms | ≤ 8.3 ms |
| Frame time @1080p, p99, while painting (100 strokes) | ≤ 16.6 ms | ≤ 11 ms |
| Frame time @1440p, median | ≤ 25 ms | ≤ 16.6 ms |
| Cost with 1,000 strokes vs 10 strokes | ≤ 3× | ≤ 1.5× |
| Hybrid vs best single method, at equal FLIP | no slower | ≥ 20% faster |
| PSNR vs 256-sample reference | ≥ 30 dB | ≥ 35 dB |
| FLIP vs 1 sample + TAA | 20% lower | 40% lower |
| Stroke → sharp result | ≤ 5 frames | ≤ 2 frames |
| Cache atlas VRAM | ≤ 1 GB | ≤ 512 MB |
| Surfaces supported (from V2) | flat + curved | + sphere |

Notes on the targets:
- **1440p, not 4K:** the 6650 XT's bandwidth is modest (128-bit bus, ~280 GB/s, 32 MB Infinity Cache).
- **VRAM budget:** the card has 8 GB.
- **Intel Arc 125H:** runs correctly at 1080p, and its numbers are reported for comparison only. It isn't graded against these targets.
- **Placeholders:** the N-frame static threshold, "equal quality" and "≥ 20% faster" were invented, so tune them.
- **If space is tight:** drop the 1440p and VRAM rows first.

## Evaluation

- **Baselines:** 1 sample + TAA, baked only, direct only, brute force (256-sample reference).
- **Metrics:** PSNR / FLIP, flicker, frame time per pass, VRAM.
- **Scenes:** scripted walks through flat, curved and spherical rooms, with and without live painting (10 / 100 / 1,000 strokes). One scripted test compares a static scene against painting while moving.
- **Ablations:** method (baked / direct / hybrid), topology, stroke culling, samples per pixel, and how soon a static tile gets baked.

## Risks and Plan B

| Risk | Plan B |
| :- | :- |
| Inverse map is not per-pixel closed form | Evaluate on a fixed grid per wall and resample |
| Hybrid switching pops or flickers | Longer cross-fade; switch per surface, not per tile |
| Sphere mapping has bad seams | Triplanar on the sphere, or keep flat + curved only |
| Too much game scope | 3 handmade rooms, one door rule, no level generator |

## Weekly plan

| Week | Person A | Person B |
| :- | :- | :- |
| W1 | Vulkan skeleton, room geometry, camera, timestamps | Read paper, Python Mixwell reference, proposal |
| W2 | G-buffer and tray UV (flat, curved, sphere), mouse picking | GLSL Mixwell port, stroke SSBO, 1 sample + TAA |
| W3 | Stroke binning, dirty tiles, first ms table (midpoint) | Direct footprint sampling, baked baseline, reference renderer |
| W4 | Cache atlas, static/dynamic tiles, hybrid selector | Door check, evaluation scripts, ablations |
| W5 | Bug fixes, validation, one-command build | Report, video, project page |

## Decisions made

- **Vulkan version:**
  - The course requires 1.3+, which is a floor, not a cap.
  - Everything the design needs is core in 1.3: dynamic rendering, sync2, timeline semaphores, BDA, descriptor indexing.
  - Recommendation: require 1.3 in code, and use 1.4 features (push descriptors, maintenance5/6, dynamic rendering local read) only when the device reports them.
  - V2 says "1.4+". Before promising that, run `vulkaninfo --summary` on the Intel Arc 125H machine, especially on Windows.
- **Temporal accumulation is image quality only.** It doesn't drive the door logic.
- **The hybrid's "bake old strokes every K strokes"** used to be a Plan B. It is now part of the main design.
- **Name:**
  - Current: "Infinite Marbled Castle: Mixwell applications in interactive wall structures".
  - Suggested subtitle: "Hybrid Baked and Direct Mixwell Marbling on 3D Surfaces in Real Time".
  - Alternative main title: *Suminagashi Castle*.

## Open issues in V2 (as of 2026-10-16, may be fixed since)

1. V2 is **4 pages**, and the limit is 1–2. Shrink the concept images, for example to Fig 1 + Fig 3 side by side, or move them to an appendix.
2. The door is a stretch goal, but the Motivation, the W4 plan and Risks still treat it as core. Pick one.
3. The Primary Goal doesn't mention the hybrid, even though the hybrid is the research question.
4. "Dynamic (moving or mixing)": "moving" is undefined. The design's "dynamic" means "being painted".
5. **Rights:**
   - Fig 4 is third-party ArtStation art (Omorphia Visual).
   - Fig 7 is a ChatGPT edit of that art.
   - The course forbids game or film assets. Drop Fig 7, label Fig 4 "mood reference only", and give Fig 2 a source.
6. Success criteria should name the 6650 XT as the target (see the table above).
7. Design step 5 is missing the tile-history-reset sentence.
8. Polish:
   - the Research anchor sentence is cut off ("…2–3 brushes (comb, tine, drop).")
   - the indentation of problem (a)–(d) is uneven
   - bullet styles are mixed
   - there's a stray space in "1.4+ ,"

## Course requirements (from the template in this repo)

The full template is `2110479 Computer Graphics — Term Project Template 2026 (1).docx`, dated Oct 7, 2026.

**Hard requirements**
- The core algorithm runs on **Vulkan 1.3+** (graphics/compute).
- Shaders are GLSL or Slang compiled to SPIR-V.
- No game engine as the core.
- At least one SIGGRAPH / SIGGRAPH Asia / TOG 2024–2026 paper as the research anchor.
- Measure ms/frame **per pass** with GPU timestamps, plus a quality metric vs a reference.
- Reproducible: one-command build, and a README that states the GPU, driver and dataset.
- Honest: an AI-use log plus a license/ethics statement. Missing either costs −5 each.
- Recommended libraries: vk-bootstrap, VMA, volk.
- Keep validation and sync validation on, vsync off when timing, and compare GPU output against a CPU/Python reference.

**Deliverables**

| # | Deliverable | When | Spec | Pts |
| :- | :- | :- | :- | :- |
| D1 | Proposal | end W1 | template (1–2 pages) + repo with a running Vulkan skeleton | 10 |
| D2 | Midpoint demo | end W3 | 5-min demo, core on GPU, RenderDoc capture + first per-pass ms table | 15 |
| D3 | Source | W5 | 1-command build, README, no validation errors, tag `v1.0` | |
| D4 | Report | W5 | 4–6 pages ACM acmart: method, results, ablation, limitations, AI-use log | |
| D5 | Video | W5 | 60–90 s + 30 s cut | |
| D6 | Project page | W5 | 1 page, GitHub Pages | |
| D7 | Final demo | W5 | 10 min + 5 min Q&A, everyone must answer | |
| D8 | Peer eval | W5 | ±10% individual adjustment | |

**Rubric**

| Criterion | Pts |
| :- | :- |
| Proposal | 10 |
| Midpoint | 15 |
| Technical depth (correct pipeline/sync, no validation errors) | 25 |
| Performance engineering (find the bottleneck from the profile, measure before/after) | 15 |
| Evaluation & visual QA (baselines, ≥ 2 ablations, failure cases) | 15 |
| Reproducibility | 10 |
| Video/page/demo | 10 |

Bonus is up to +5 if the report can be turned into a SIGGRAPH Posters / SRC abstract.

## Hardware

- **Primary:** AMD Radeon RX 6650 XT (RADV NAVI23), Mesa 26.2.3, Vulkan 1.4.354, on CachyOS Linux.
- **Secondary:** Intel Arc Graphics (Core Ultra 125H iGPU), a second machine. Its driver and Vulkan version are unchecked.

## AI use (proposal statement)

AI is used for Vulkan boilerplate, debugging and plotting scripts. All AI-written code is logged, checked with validation layers, and compared against the Python reference.
