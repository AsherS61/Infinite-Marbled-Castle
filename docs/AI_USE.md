# AI-use log

The course asks for this log (2110479 term project template): what AI tools were used for,
how their output was checked, and every place where AI-written code had to be corrected.
`docs/LOG.md` has the full record of each piece of work and its measurements. This page is
the summary the course asks for.

## Tool

**Claude Code** (Anthropic's Claude models, in the terminal) was used throughout. It worked in
this repository: it read and edited the code, ran builds, headless renders and benchmarks,
and wrote the documentation. A person asked for every step, read the results, and decided
what to keep, commit and push. Commits made with Claude carry a `Co-Authored-By: Claude`
trailer.

## What it was used for

| Area | AI's part | How it was checked |
| :- | :- | :- |
| Vulkan framework adaptation, room, cameras, picking (W1) | Wrote most of it, from the Lab 08 framework | Validation layers; headless screenshots of each debug mode |
| Mixwell port (`mixwell_brush.glsl` is the authors' MIT code, copied verbatim) | Wiring, the stroke buffer, `marble()`, the segment-integrator copy with a step parameter | The Python float64 reference (`reference/mixwell_ref.py`): GPU vs Python PSNR on fixed stroke files |
| Stroke binning, bake atlas, hybrid / select, live painting, bake budget | Design and code | Bit-identical renders with binning off; `--opt bakecheck` (byte-identical to a full bake at every mip level); the in-place grid checked against a full rebuild; sync validation |
| Marbled default room (stone ground, designs) | Design, code, and the Python port of the ground | GPU vs Python: 47.0 dB for the ground alone, with differences only at isolated edge pixels |
| Evaluation (scripted walk, `reference/evaluate.py`, plots) | Code, runs and write-up | Per-frame CSVs kept in `reference/results/eval/`; the camera reproduction checked against the engine's UV render |
| Surface cache (accum) and the TAA baseline | Design and code | Sync validation; bakecheck with both on; the hybrid render byte-identical before and after; quality against a 256-spp reference |
| Documentation: README, LOG, this file | Wrote it | Read by the team |

Numbers are never taken from how an image looks. Every quality claim compares against a
reference (Python float64, or 256-spp accumulated direct), and every timing comes from GPU
timestamps with vsync off.

## Corrections to AI-written code

These are the places where code Claude wrote was wrong and had to be fixed. Each one was
found by a check above, not by eye.

| Date | What was wrong | How it was found | Fix (commit) |
| :- | :- | :- | :- |
| 2026-10-25 | A single 64-spp frame on 1,000 strokes ran long enough for the amdgpu driver to reset the GPU (ring timeout) | The GPU hung during a reference render | References now accumulate many short frames (`--opt accumulate`), at most 16 spp a frame, with Python as ground truth (`8e0a822`, `0002822`) |
| 2026-10-25 | Untested interactive changes were committed | The user asked to test before committing | Process rule: commit only when asked, never push without asking |
| 2026-11-30 | Live painting rebuilt the whole stroke grid every frame: 1–6 ms of CPU | The paint benchmark's CPU timing | An incremental in-place grid, 0.007 ms, checked against a full rebuild (`50a856c`) |
| 2026-11-30 | A budgeted bake batch left out tiles that were already dirty, so the bake could miss changes | `--opt bakecheck` reported differences | The batch takes every reached tile (before `6a94c08`) |
| 2026-11-30 | The first time-based bake budget overshot (12.5 ms against an 8 ms budget) or collapsed to one tile, because tile cost varies about 15x | The bake pass's GPU timestamps | Tiles weighted by stroke-grid density (`620afb5`) |
| 2026-11-30 | `--opt method=` searched from the new default instead of from 0, so `method=direct` failed | A headless run errored | `4913cd9` |
| 2026-11-30 | Use-after-free in the live grid: a pointer into a vector that the callback could grow. Release builds crashed when painting fast across dense cells, while Debug happened to survive | A crash in the walk-and-paint smoke test; a gdb backtrace | Copy the values first; also a NaN guard (`343b355`) |
| 2026-11-30 | Walk statistics came from the engine's 240-frame window, so they missed most of a 600-frame walk | Direct's p99 almost equal to its median | Statistics from the per-frame CSV (`83ff7a5`, before the numbers were kept) |
| 2026-11-30 | The walk camera never moved: `timePass` doesn't upload `Params` | Flat per-frame costs along the walk | Upload in the loop (`83ff7a5`, before the numbers were kept) |
| 2026-11-30 | TAA resampled history at the reprojected *jittered* position, which drifts and blurs (worse than no TAA) | TAA without the clamp scored below raw 1 spp; a measured 1-pixel shift | Motion vectors between unjittered cameras (`99d3db3`, before the numbers were kept) |
| 2026-11-30 | The accum cache chose fill pixels one by one, so every GPU wave paid for direct evaluation: 24 ms instead of about 1 ms | The converge suite's room-pass time stayed flat as the cache converged | Fill per 8 x 8 block, and a time-steered rate (`99d3db3`) |
| 2026-11-30 | The fill-rate controller read the frame timing after `resetPassTimer` had cleared it, so it never adapted | A run that should have held 4 ms measured 15 ms | Read before the reset (`99d3db3`) |
| 2026-11-30 | README: the sphere face size was written as 0.25π·r | Review against `Mesh.cpp` | π·r/2 |
| 2026-12-01 | Any key pressed while painting (WASD, `[` / `]`) marked the live tail as gone while it was still in the stroke grid, so the next segment threw `pushLiveGrid: strokes must be added newest last` and the app quit | The app quit at the end of a painted curve in a window | Only a full re-upload forgets the tail (inside `uploadStrokes`) |
| 2026-12-01 | Accum sized its cells from the on-screen pixel footprint but read them after undoing the recent strokes, which can compress the paint a lot (rakes); on a sphere close-up the cells aliased: 24.8 dB, below hybrid and 4-spp direct | The new topology suite (`--opt solo`); ruled out shift, sample noise and cell bias, then `recent=0` gave 28.1 dB | Cells sized to the warped footprint: 31.4 dB |
| 2026-12-01 | Accum's level choice switched the cache off where a pixel was 0.7–1 bake texel (rounding gave texel-sized cells), leaving the bake magnified on much of the floor. The 2026-11-30 log read the half-pixel-cell gain there as "finer cells win where samples are cheap" | Per-row PSNR bands of one view: the gain was all on the floor, and on the wall pixel cells were better | Cells clamp to the finest level below a texel; the earlier conclusion corrected in `docs/LOG.md` |

## Team responsibility

AI output is treated like code from a new teammate: it is reviewed, tested, and only kept
when the team can explain it. Each design decision, and the reason for it, is written down
in `docs/LOG.md` and in comments at the code, so every part can be explained at the demo.
