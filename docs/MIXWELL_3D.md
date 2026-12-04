# From Mixwell's 2D tray to a 3D room

Mixwell (James & James, SIGGRAPH 2026) marbles a **single, still, flat 2D canvas**. To evaluate a pixel, it undoes the strokes newest to oldest through each brush's reverse-drift field, then reads the base paint where the point started. The canvas is the screen, every pixel is one point, and the strokes are drawn on that canvas.

This page lists what we had to add or change so that the same evaluation works on the surfaces of a first-person 3D room. For each change it gives where it lives in the code. Flags and measurements are in `README.md`, and the history is in `docs/LOG.md`.

## What we kept unchanged

- **Brush maths:** `shaders/mixwell_brush.glsl` is the authors' MIT GLSL, copied verbatim from upstream commit `cd55250`. We added only a note and an include guard. It provides `rdLine`, `rdNonpareil` and `rdSegment` with its adaptive-midpoint integrator.
- **Evaluation order:** strokes are undone newest to oldest, and then the base paint is read where the point started (`mwUndo` and `mwBasePaint` in `shaders/marble.glsl`).

Everything below is new.

## Summary

| # | 3D problem | What we added | Where |
| :- | :- | :- | :- |
| 1 | A surface has no 2D canvas | A **tray** per surface: the surface unrolled to 2D, in metres | `src/utils/Mesh.cpp` |
| 2 | Several canvases in one image | Surface ids, and strokes tagged with their surface | `shaders/strokes.glsl`, `src/utils/Stroke.h` |
| 3 | Strokes come from a 3D ray, not a 2D mouse | CPU raycast to tray UV; curves as chained segments; seam detection | `src/imc.cpp`, `src/utils/Painter.*` |
| 4 | A pixel covers a varying, sheared patch of tray | Footprint from `dFdx`/`dFdy`; box-filtered samples | `shaders/room_body.glsl`, `marble.glsl` |
| 5 | Cost grows with every stroke, and the camera sees everything | Stroke grid, bake atlas, hybrid / select, bake budget | `StrokeGrid.*`, `BakeAtlas.*`, `bake.glsl` |
| 6 | A baked texture sampled after a warp | Filtering over the warped footprint | `mwHybrid` in `marble.glsl` |
| 7 | The camera moves, so screen-space accumulation smears | A surface cache in tray space (accum); TAA as a baseline | `shaders/accum.glsl`, `taa.frag` |
| 8 | Needs a ground to marble on every surface | A procedural ground with a palette per surface | `shaders/mixwell_paint.glsl` |
| 9 | Needs a parameter for the cost/accuracy trade-off | The segment integrator's step exposed as a parameter | `shaders/mixwell_segment.glsl` |
| 10 | Needs to look like a 3D object, not a flat image | Lighting, AO, and raised ink | `shaders/look.glsl` |
| 11 | Needs proof the port is right | A float64 Python reference with the same tray, strokes and ground | `reference/mixwell_ref.py` |

## 1. A tray per surface

Mixwell's flow is defined on a plane. So every surface gets a 2D parameterization, its *tray UV*, in **metres**. That way a 3 cm brush is 3 cm on every surface, and lengths agree with the world.

| Surface | Mapping | Exact? |
| :- | :- | :- |
| Floor, flat walls | Plane coordinates | Isometric |
| Curved wall | Unrolled by arc length (`arcWall()`) | Isometric (a cylinder is developable) |
| Pedestal, pillar | Unrolled around their full circumference (`cylinder()`); the u seam faces -z | Isometric, with one seam |
| Sphere | Cube-sphere (`cubeSphere()`). Each face uses an equal-angle mapping, and the faces are laid out as a cross-shaped net of squares with side π·r/2 | Not isometric (see below) |

- **Developable surfaces are exact.** Flat, curved and cylindrical surfaces unroll with no stretch, so Mixwell on the tray is exactly Mixwell on the surface.
- **The sphere can't be.** A sphere doesn't unroll without stretch.
  - The equal-angle cube map keeps the stretch small and avoids the pinch at the poles that a latitude-longitude map would give.
  - Even so, a stroke's width on the sphere varies slightly across a face.
  - The net is laid out so that wherever two faces touch in the net, they also touch on the sphere. Strokes flow across those edges.
  - The net's outer edges are **seams**. Cut, a stroke on one side has no effect on the other. By default they are glued (`--opt seams`, section 10).

## 2. Many trays in one image

- Each surface has an id: 0 floor, 1 back wall, 2 left wall, 3 curved wall, 4 sphere, 5 pedestal, 6 pillar. At most 8 surfaces are supported (`STROKE_MAX_SURFACES`).
- Each `Stroke` (32 bytes) carries its `surface`. The room pass sets `drawSurface()` for the surface being shaded, and the stroke cursor skips strokes from any other surface.
- One stroke buffer serves all surfaces. Each surface also has its own stroke-grid region, atlas region and ground palette.

## 3. Painting from 3D

- **Picking:** the crosshair ray is cast against the room mesh on the CPU (`raycast()` in `Mesh.cpp`). The hit gives a triangle, and from it the surface id and the interpolated tray UV.
- **Curves:** a held button paints a curve of chained segment strokes, by default 3 cm each. A segment brush already integrates its flow along a→b, so the chain is exactly one brush dragged along the polyline. A live *tail* stroke follows the cursor every frame (`Painter.h`).
- **Seams:**
  - A curve ends when the brush leaves its surface, or when it jumps a tray seam.
  - A seam jump is a uv jump of more than twice the world-space move plus 2 cm.
  - Without this check, a stroke would be drawn across the whole tray between the two sides of a seam.
- **Combs:** a comb is held rigid and slides along the curve without turning, like a marbler's comb. So each tine is its own exact chain of segments.

## 4. The pixel footprint

On the 2D canvas, a pixel is a fixed square of tray. In 3D, a pixel covers a patch of tray whose size and shape change with distance and viewing angle; at grazing angles the patch becomes a long sliver.

- `room.frag` passes `dFdx(trayUV)` and `dFdy(trayUV)` to `marble()` as the footprint.
- `mwFiltered` box-filters over that parallelogram with a grid of stratified samples (2 x 2 by default). Each sample is undone separately.
- The bake is sampled with mips and 16x anisotropic filtering, which handles grazing walls.

## 5. Cost: a room shows every stroke at once

Direct evaluation costs one undo per stroke per sample. In 3D the camera can see all the surfaces at once, and the stroke count keeps growing as the player paints. We added these, each exact unless noted:

- **Stroke grid** (`StrokeGrid.h`): a per-surface grid that lists, for each cell, the strokes that can move a point inside it. A segment's reach is 10·r + 1 mm.
  - The walk re-reads the list of the cell the point is in now, because undoing a stroke moves the point.
  - Bit-identical to the unbinned walk.
- **Bake atlas** (`BakeAtlas.h`): strokes `[0, baked)` are rendered into one mipmapped sRGB atlas.
  - Each surface has a skyline-packed region at 256 texels/m.
  - When `baked` moves, only the 64 x 64 tiles that the crossed strokes reach are re-baked, along with the mips under them.
- **Methods:**
  - *hybrid:* undo only the recent strokes, then read the bake where the point lands.
  - *select:* use direct where the bake would be magnified, with a cross-fade in between.
- **Bake budget:** forward moves bake into a staging texture under a per-frame GPU-time budget, and then flip in one frame. Every frame stays exact.

## 6. Reading the bake after a warp

In hybrid, the recent strokes move the sample before the bake is read. They also stretch the sample's footprint; a rake, for example, compresses paint into fine lines.

- `mwHybrid` estimates the warped footprint from where neighbouring samples land. At 1 spp it uses two extra points a pixel away.
- It filters the bake over that warped footprint, not over the screen footprint.
- A sample that drifts off the baked region goes on through the old strokes directly, which is exact.

## 7. A moving camera

Mixwell's progressive sharpening assumes a still canvas. In first person the camera moves, so screen-space history goes stale or smears.

- **accum** (`accum.glsl`) accumulates in **tray space**, not screen space.
  - A hash table of cells keyed by (surface, level, cell) holds exact samples of the baked marbling.
  - Cells are sized to the pixel footprint after the recent strokes are undone.
  - So a wall keeps sharpening while the camera moves around it.
- **Invalidation:** re-baking a tile bumps a per-tile epoch for it and its neighbours. So painting never leaves ghosts.
- **TAA** (`taa.frag`): screen-space, jittered, with neighbourhood clamping. It's kept as the 1 spp + TAA baseline to compare against.

## 8. A ground for every surface

The upstream demo marbles a single canvas over one paint texture. The room needs a ground on every surface, and it must be reproducible in Python.

- `mixwell_paint.glsl` offers two grounds:
  - *stone:* battal, a weighted Voronoi of drops with veins.
  - *drops:* scattered bullseyes.
- Each surface has its own palette.
- It uses only integer hashing and exact float operations, so `mixwell_ref.py` reproduces it.
- The default room's design (`Design.h`) is made of ordinary strokes over that ground, so it goes through the same path as painted strokes.

## 9. The integrator's step as a parameter

`mixwell_segment.glsl` is a copy of upstream `rdSegment` and its adaptive-midpoint integrator. The only change is that the step fraction (0.10 upstream) is a parameter, `--knobf`. At 0.10 the result is bit-identical to upstream.

## 10. Reading as a 3D surface

`look.glsl` (`--opt shading=studio`, the default) adds:
- a key light, a fill light and ambient light
- SDF ambient occlusion
- a tone curve
- raised ink: luminance becomes height, and the normal is bumped from screen-space derivatives

Evaluation pins `shading=plain`, so quality scores measure only the marbling.

The *ink ball* (`--opt inkball=n`) goes one step further and moves the geometry itself. The sphere's vertices rise and sink with the ink's luminance, which `room.vert` finds the same way hybrid finds a pixel's: undo the recent strokes, then read the bake. Mixwell's flow only slides ink along the surface, so this bulge is an art choice layered on top, not part of the paper's model.

The sphere's **seams are glued**. This was first made for the ink ball, whose stirring showed them as hard cut lines, and since 2026-12-04 it's the room's default (`--opt seams=glued`).
- **The maps:** across each of the net's 7 outer edges, the two faces are joined by a rigid map of the tray, a quarter-turn multiple plus a shift (`CubeSeams.h`, `cube_seams.glsl`).
- **Undo:** `mwUndo` keeps the point on a face, folding it over a seam when it drifts across one. It moves a stroke on a face beyond the point's seams into the point's frame.
- **Grid and bake:** they list those moved copies, so binning and incremental baking stay exact.
- **Ground:** drawn in 3D at the point on the sphere.
- **Exactness:** a seam is then as good as an edge inside the net. Only the cube corners, where three faces meet, stay approximate.
- **Scope:** `evaluate.py` pins `seams=cut`, so the evaluated room keeps its seams and its numbers.

## 11. Checking the port

- `reference/mixwell_ref.py` ports the brush maths, the grounds and the tray in float64.
- `compare_view.py` renders the same view from the same stroke file and compares it with the GPU image.
- Back wall, matched 4 spp:

  | Scene | GPU vs Python |
  | :- | :- |
  | Ground alone | 47.0 dB |
  | Nonpareil design | 35.4 dB |

  The remaining differences are isolated pixels on ink edges, where float32 and float64 round to opposite sides.

## Still not handled

- **Strokes don't cross surfaces.** A stroke at the floor–wall corner stops at the edge; each surface's tray is independent.
- **Seams:**
  - The cylinder u seam is a hard seam, and so are the sphere net's outer edges with `seams=cut` (the evaluation's setting). By default the sphere's are glued (section 10).
  - A stroke near a seam doesn't affect the other side.
  - The stone ground's cells are cut at the cylinder seam.
- **The sphere isn't exact:** brush width varies slightly across a cube face. The design gives the sphere spirals instead of rakes, because rakes would break at the net's seams.
- **Close-ups:**
  - Within about 1 m, the bake is magnified.
  - select is then as expensive as direct.
  - accum converges only while the view holds still.
  - See the failure cases in `docs/LOG.md`.
