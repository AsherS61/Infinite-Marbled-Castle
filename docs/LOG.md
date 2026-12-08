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

## 2026-12-08: review document (docs only)

**What.** A review document (a Claude Doc, "Infinite Marbled Castle — Mixwell in 3D: Review"): Mixwell background, what the 3D port added, the methods (direct / baked / hybrid / select / accum / TAA), the ball extensions, performance against the success criteria (two charts drawn from `walk.csv` and `quality_summary.csv`), failure cases, ideas not kept, and next steps.

The same content is in the repo as `docs/overall.md`, with the two charts as tables and links to `docs/figures/`. A 10-slide deck of the same review (Claude Slides, "Infinite Marbled Castle — Mixwell in 3D") was made from it too, then reworked around fresh headless renders (`build/imc` at d89f809, RX 6650 XT, studio shading): the walls at 1080p (default view and a back-wall close-up), the balls, the room with `--mode 1` (tray UV) and `--mode 2` (footprint), the README's mixed / fused / inkball commands, and a back-wall close-up at 720p per method (`--opt eye=0.2,1.45,-3.7 --opt look=0.2,1.45,-4`; room pass median baked 0.12, accum 0.93, direct 2.57 ms). Each render took 0–7 s.

**Why.** To have one review for the team that collects `docs/MIXWELL_3D.md`, the README numbers and this log in a single place.

**Results.** No code changed and nothing was re-run. Every figure is quoted from the 2026-12-01 eval CSVs, the README, or earlier entries here.

**Reframed (same day).** At the user's request the ink balls are no longer "beyond the proposal". They are part of the port, as its sphere case: in the deck they come after the methods slide under "The port · the sphere", and in `overall.md` they are a subsection of Porting.

**Recoloured (same day).** At the user's request the deck is now monochrome plus one colour: neutral greys from #FAFAFA to #111111, with blue #1F5BC6 as the only hue (first terracotta #A63D2A, then blue at the user's request). On dark slides it uses a lighter tint of the same hue (#8DB4F0) so small text stays readable. The cream background and navy text are gone.

**Restyled (same day).** At the user's request ("a bit more unique") the deck has a lab-readout style. Headings are Space Grotesk (EB Garamond is gone), and numbers, method names, captions and section labels are IBM Plex Mono. Each section label is numbered (01 Background … 04 Still open) and sits over a hairline rule. A blue tab runs down the left edge of every slide. Images are square-cornered and framed, and the table header is dark. Vertical padding went from 128 to 104/112 px to make room. Not previewed: there is no browser on this machine. The quality slide is no longer solid blue: it is plain like the rest, with hybrid's 34.1 dB in blue and direct's 33.5 dB in grey. Then, at the user's request, every slide went black (#111111), as the ball slides already were. The deck now uses one blue, #7FA8F0, a lighter shade so it reads on black. Titles are now two-tone: Space Grotesk Bold, tighter (h2 64 px at -2.5 px spacing, cover h1 104 px), with each title's key phrase in blue. Title font then swapped from Space Grotesk to Bricolage Grotesque (h2 66 px Bold, cover h1 108 px ExtraBold) for a less common face. The blue left-edge tab was removed at the user's request, and titles were made smaller (h2 54 px, cover h1 92 px). The numbered section labels (01 / Background …) were removed from the content slides; the cover keeps its "Infinite Marbled Castle" label. The criteria table was trimmed: minimum targets only (stretch levels moved to the speaker notes), shorter results, row rules instead of a full grid, and the Met column in mono with stretch in blue. Then cut to the six key criteria as a 3×2 grid of score tiles (walk, painting, scaling, hybrid vs best, FLIP, PSNR); 1440p, VRAM, surfaces and stroke→sharp moved to the speaker notes. The quality slide was merged into the walk slide as two more rows (PSNR 34.1 vs 33.5 dB; room pass 0.41 vs 46.5 ms), titled "Hybrid matches direct’s quality at 1/110 of the cost"; the deck is now 11 slides.

**New render for the merging-balls slide (same day).** The user asked for more mixing between the balls on slide 6. Four headless 1080p variants (4–9 s each, `build/imc` at d89f809), common flags `--opt brushr=0.12 --opt eye=-2.2,1.9,0.1`:
- `pulledge=-0.9 afterframes=900 pour=8 pourdrop=0.1`: the join came out crumpled, with little more ink across;
- `pulledge=-0.9 afterframes=960 mixballs=1`: well mixed, but the balls barely touch;
- `pulledge=-1.2 afterframes=960 mixballs=1`, from above (`endeye=-2.2,2.5,0.3 endlook=-2.2,1.4,-1.2`): joined, with navy and yellow streaks through the red ball and red at the join of the yellow one. **Used.**
- The same from a close three-quarter view (`endeye=-2.2,1.95,-0.35 endlook=-2.2,1.38,-1.2`): shows mesh shards and sawtooth rims on the bulge under heavy stirring, not used.

The chosen render also shows ragged rims along the top of both balls (the bulge under heavy stirring); the speaker notes say so.

Slide 7's "Mixed by the comb" panel then duplicated slide 6, so it was cut. Slide 7 is now two larger panels (at rest, stirred for 40 s) plus the mixer's frame times, titled "The balls bulge with their ink and stir themselves".

The user then asked whether the deck covers how the port is made. Much of the machinery was only in speaker notes, and 3D painting was missing, so two slides were added (13 in all): "Painting from a 3D ray, checked against Python" after the trays (raycast to tray UV, chained 3 cm segments, one stroke buffer with surface ids; GPU vs float64 Python 47.0 / 35.4 dB), and "Four pieces make hybrid fast and sharp" after the methods (stroke grid 1.8–2.5×, tile re-bake mips 1.1 → 0.3 ms, 4 ms budget painting p99 17.2 → 4.9 ms, warped footprint 24.8 → 31.4 dB on the accum sphere close-up). All numbers come from earlier entries here. The grid uses the 2026-12-04 re-run (2.5× gallery, 1.8× back-1000), not the early 1.16×.

At the user's request slide 5 drops how the pointer paints (the raycast, chained segments and live tail) and keeps the graphics side. It is now titled "Strokes live on the trays, checked against Python": the pointer is the brush and a stroke is stored on its surface's tray, one stroke buffer carries surface ids, and a pixel undoes only its own surface's strokes.

Titles were rewritten so each names its slide's topic, with the claim in blue (e.g. "Success criteria: five of six at stretch level", "Four optimizations, measured before and after"). Slide 5's Python check is now one tile (35–47 dB; ground 47.0, design 35.4): it stays because the course requires a GPU-vs-reference comparison. Slide 7's "exact"/"quality" tags were replaced by one line: the grid and re-bake change no pixel, and the budget changes only when tiles are baked.

To fill the sparse slides, short "Why" lines (a blue mono WHY label plus one sentence, taken from the what/why summary given in chat) were added: the two trays figures, slide 5 (the steps and the Python tile), each of slide 7's four tiles (its footnote folded into "same image" on the grid and re-bake tiles), and both slide 9 panels.

The user found the WHY lines tacked on, so they were reworked into each slide's own structure. Caption sentences (trays, ball panels) now say what and why together. Slide 5's steps carry their reasons, and its Python tile says what the check proves. Slide 7's tiles get a two-row Problem / Fix block under the number, behind a hairline. The `.why` styles were removed.

At the user's request, slide 9's stirred panel was re-rendered with 120 s of stirring: `./build/imc --headless --size 1920x1080 --opt inkball=4 --opt inkballpre=120 --opt inkballmax=100000 --save stir120.png`, 5 s wall time, 2,738 strokes in the scene (the 40 s render had 1,357). The run cap (`inkballmax`, 1200 by default) was raised so the stir isn't cut short. The yellow ball is covered in fine feathered swirls. The finest lines break into speckle at this distance, the same fine-detail aliasing as the gallery, and the speaker notes say so.

---

## 2026-12-08 (night): a bridge between the balls

**What the user asked:** after the normal cross-fade and the 6 cm fillet: build the bridge ("yea sure"), and "there's still a little too much pull on the paint".

**Changes:**
- **The bridge** (`makeBridge`, `bridgeIndices` in `Sculpt.*`): a tube of its own mesh between the joined balls, rebuilt every frame while joined; the balls don't move. Each ball's surface facing the other is a height map over the plane across the axis (0.6 cm cells). Per angle (64), the bridge is a rolling-ball fillet of radius 4 cm (`--opt bridgeradius=`, growing from 4 mm over `fusegrow`): the circle that touches both profiles in the wedge between them, where the profiles offset by the radius first cross. Its arc is a Hermite curve tangent to both surfaces (tangents = chord / cos^2(turn / 4)). The two halves carry their own ball's marbling on through the triangle's uv map and cross-fade to half and half in the middle, starting from the ball's own cross-fade at the rim. Drawn after the room's surfaces with its own vertex and blend buffers.
- **No pull:** `NeckShape::pull` (0 with the bridge) scales the neck's whole offset (meeting and fillet), so the neck only decides when they are joined, pins the join against the tension and calms the bulge. `--opt bridge=0` brings back the old neck.
- The shading-normal cross-fade is off by default with the bridge (`fuseshade`), since there is no crease to light over.
- Pours start where the bridge leaves each ball (`startPour`; `rimPoints` is the old neck rim, for `bridge=0`).

**How it got there** (CPU harness `bridgeh`, plus `fromobj`, which rebuilds the bridge from an OBJ dump of a run's balls, and a numpy rasterizer of the OBJ):
1. Rim where the gap is `open` wider than at its narrowest, the same distance from the axis on both balls. On an arm's tip the rim search stopped after a cell: a slope test meant to catch running off a surface also caught the arm's steep sides. Replaced by a 2 cm jump test.
2. Renders then showed a dark patch and an angular flap at the join. A dump showed the bridge was a straight 4–8 cm collar (a peg) and that the dark, crumpled shapes are the arm's own bulge and shading (they're in the renders from before the bridge too).
3. The end directions were the axis projected onto the surface, whose sign is arbitrary where a surface faces the axis square on. They're now the surface's tangent in the half-plane: going in at the first ball, out at the second.
4. The rolling-ball fillet replaced the rim rule: arm to ball it is now a meniscus wrapping the tip and flaring onto the ball. Radius 2 cm was small next to the arm, 3.5 cm showed a faint crease line, 4–5 cm reads as one wet join; 4 cm kept.
5. Timing: 1.5–1.8 ms per build with 0.4 cm cells and an all-pairs crossing search; a window on the search and 0.6 cm cells bring it to 0.8 ms (arm to ball) / 1.0 ms (ball to ball).

**Results:** headless joined-balls run (`--opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9 --opt afterframes=600`, views `endeye=-2.2,1.5,-0.25 endlook=-2.2,1.38,-1.2`, `endeye=-2.29,1.75,-0.85 endlook=-2.29,1.46,-1.2`, `endeye=-2.0,1.45,-0.8 endlook=-2.3,1.42,-1.2`): the second ball stays round (0.0 cm), the arm joins it through a smooth waist with the marbling running across. CPU frame update while joined: median 3.5–3.6 ms, max 8.5 ms (2.5 / 9.6 ms before the bridge). 17 pours, 814 strokes.

**Open:** a dark crumpled patch under the join and a white flap in the side view are in the renders from before the bridge too: most likely the arm's ink bulge and its shading (not checked with `inkbulge=0`). Not tried in the window. Byte-identity of `bridge=0` with the previous build not checked.

---

## 2026-12-08 (evening): the join's hard edge

**What the user saw** (window, close-up): "still the hard edge of the two balls where the paints should mix together". The colours were already cross-faded; the edge was the crease's light (each side shaded with its own normal) and, from most angles, a silhouette: the surfaces meet in a V, and the nearer ball's edge hides the crease.

**Changes:**
- The cross-fade carries the other ball's normal too (`JoinBlend`, 32 bytes a vertex: at + normal), and `room.vert` leans the shading normal to it (half on the line). `--opt fuseshade=0` turns that off.
- Fillet 3 → 6 cm (`fillet`). CPU harness, balls 1 cm apart, reach 10 cm: bridge radius 12 → 14 cm, surfaces moved at most 4.8 cm, outward.
- Tried and reverted: reach 12 cm with a 7 cm fillet and an 8 cm cross-fade. In the arm-tip contact of the test run it changed little, and the CPU frame update while joined rose to 3.5 ms median, 18 ms max (2.5 / 9.6 ms at reach 10 cm).

**Command:** `./build/imc --headless --opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9 --opt afterframes=600 --opt endeye=-2.05,1.55,-0.75 --opt endlook=-2.2,1.4,-1.2 [--opt fuseshade=0] --save x.png`

**Checked:** close-ups of the joined-balls run (`endeye=-2.05,1.55,-0.75 endlook=-2.2,1.4,-1.2`), `fuseshade=0` vs on: the highlight runs on over the join where the arm meets the ball. The contact still reads as two surfaces meeting in a pinch. The neck is laid over two separate meshes, which can only bend towards each other within 10–12 cm (the contact grid's reach); a seamless join would need its own geometry (a bridge mesh between the two, not built).

---

## 2026-12-08 (later still): the balls no longer pull together

**What the user saw** (window, screenshot): "the balls still suck to each other very hard when touched, their center shouldn't really pull together, but their paint parts that touch should merge cleanly". The screenshot also showed a dark hole (a fold) in the sculpted ball.

**Changes:**
- The drift together (`fusedraw`, `fusesink`, `Ball::drawn`, `translate`, `settleAbout`) is removed; the fold was most likely the pin-weighted easing (held and free vertices pulled different ways). The collision push is on again while joined (in a drag and after the tension), as before the merge work.
- The neck is local again: meeting gap 5 → 2 cm (`neckmeet`), reach 12 → 10 cm (`neck`), fillet 5 → 3 cm, bulge calm 22/35 → 12/25 cm, pouring starts 0.8 s after joining (was 1.2 s, after the drift).
- CPU harness, two round balls 1 cm apart (`neckh`): max surface move 2.8 cm (the wide setting: 5.6 cm, plus the 10 cm drift), bridge radius 12 cm (10 cm with the original neck).

**Checked:** the joined-balls run, front and top (`endeye=-2.2,1.5,-0.25` and `-2.2,2.5,0.3`): the balls stay at their places (second ball 2.0 cm from round), joined by a smooth bridge with the pours' marbling into both. CPU frame update while joined: median 2.3 ms, max 5.9 ms (3.9 ms before the cross-fade's bounds test and 30 Hz throttle). Not checked in the window.

---

## 2026-12-08 (later): merging fixes from trying it in the window

**What the user saw:** hard edges where the balls meet (the two marblings in a sharp line, and a ridge at the edge of the neck), and "too much force pulling into itself": pulled out, the ink pulled itself back together instantly.

**Causes and fixes:**
- **Snapping back:** the drift's `settleAbout` eased the whole shape round, 4% a frame, for the ~2 s of the drift (and again on every re-join), erasing arms pulled meanwhile. It now acts on the neck only (weighted by `Sculpt::pin`) and never on the ball in hand; the collision push inside a drag is also off while joined (it fought the 5 cm overlap).
- **Hard line:** a cross-fade (`blendAcross`, `--opt fuseblend=`, 6 cm). A second vertex stream (binding 1, `vec4` per room vertex, zero off the join) gives each ball vertex near the other the other's tray point (its nearest vertex's, stepped along that vertex's tangent frame) and a weight of 0.5 on the other's surface fading to 0; `room_body.glsl` evaluates `marble()` again with `drawSurface()` overridden and mixes. Updated 30 times a second, with a bounds test before the grid lookups.
- **Ridge:** the neck dropped vertices facing away from the other outright. It now fades them (smoothstep over the facing). Judged by the shape's own normal, the fillet turned the normals away and cut itself back: the join became a deep slot (render); judged by the round ball's normal (`rest`), it holds.

**Checked:** the joined-balls run, front and high three-quarter views (`endeye=-2.2,1.5,-0.25` / `-2.2,1.95,-0.35`, `endlook=-2.2,1.38,-1.2`): the join shows one blended band across both balls instead of a line. CPU frame update while joined was 3.9 ms median before the bounds test and throttle (2.0 ms before the cross-fade); after them not measured. Not checked: the window, byte-identity off the join.

---

## 2026-12-08: the two balls merge like ink (uncommitted)

**Why.** The user: when the two balls are dragged together and touch, they should "kinda merge, like real ink", with the Mixwell textures of the two mixed between them. Before, they joined at a pinpoint: the neck (`updateNeck`) closed a gap of 1.5 cm and faded out by 10 cm, but the balls rest 20 cm apart, so all that joined them was the tip of the pulled arm, and ink only crossed as touch drops while the arm was pressed.

**What.** Four parts, all in the sculpt frame (`imc.cpp` `sculptFrame`, `Sculpt.*`):
- **The neck opens** over `fusegrow` (0.8 s) as the square root of time: reach 3 cm → `neck` (now 12 cm, the most), meeting gap 1.5 cm → `neckmeet` (5 cm).
- **A fillet** (`NeckShape::fillet`, `--opt fillet=`, 5 cm): meeting in a plane leaves a V-crease at the waist. The surface is pushed out from the neck's axis by the fillet where the two meet, falling as the square of the way on to the reach; both balls alike, so they still meet. The bulge calm grows with it (22 / 35 cm).
- **Drawing together** (balls scene only, `fusedraw`, `fusesink`): joined floating balls drift into each other (`translate`) until their round shapes overlap by 5 cm, and each drift step eases the shape about the drift round by the same share (`settleAbout`), so the arm that joined them flows back in. The collision push is off while joined.
- **Pouring** (`Pouring`, `startPour`, `flowPours`, `--opt pour=`, `pourdrop=`): from 1.2 s after joining, for 3 s, a pour every 0.15 s, by turns. Each picks a point on the line where they meet (`neckRim`), a golden angle round the neck from the last; a 6 cm tine runs 25 cm along the giving ball's surface in to it (`surfaceWalk`), and on the taking ball a 7 cm drop of the giver's ink (bake texel read back) is dragged 25 cm on in.

**How it was tuned.** Headless renders of the README's joined-balls run (`./build/imc --headless --opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9 --opt afterframes=600 --opt endeye=... --opt endlook=...`), front (`endeye=-2.2,1.5,-0.25 endlook=-2.2,1.38,-1.2`) and top, and a CPU-only harness (two 32-segment cube-spheres, overlap 5 cm, 120 neck frames, cross-section dumped):
- Pours alone (first try, 15 cm tongues): ran, but the neck was a pinch, so they were flecks. Widening the meeting gap gave a visible bridge, still pinched: the balls are 20 cm apart. Drifting together buried the arm 20 cm in the other ball and crumpled the join; easing the shape round with the drift fixed that.
- The harness showed every meeting-gap / smoothing setting leaves a V (waist radius dropping ~1.1–1.4 cm per cm over the last 5 cm). The fillet's first two forms did nothing or tore the hidden middle (a vertex normal along the axis has no "out"); out from the axis through the middle of the meeting part, tapered within 5 cm of it, gave a slope of ~0.65 over the last 4.5 cm.
- The pours then barely showed. Debug output: walks could start on the far side of a ball (the first point was projected along a normal that is unsure at a join, and had nothing to be checked against); `surfaceWalk` now starts on the vertex. After that every pour was on the join circle (radius ~22 cm) with full-length walks and real colours, and tongues were visible in a zoom but small; drops 5 → 7 cm, tines 5 → 6 cm, tongues 15 → 25 cm made them read at 1 m.
- Final run: 19 pours, 913 strokes at the end (600 with no pours), CPU frame update while joined median 2.0 ms, max 8.8 ms (was 1.5 / 3.3 ms).

**Not checked.** The window (interactive dragging, the orbit view); byte-identical output with everything off (`pour=0 fusegrow=0 fusedraw=0 fillet=0 neckmeet=0.015 neck=0.10` should be the old behaviour, not run); the bake/stroke cost of repeated joins (each join adds ~300 strokes). The seam itself is still a thin line where the two surfaces meet.

---

## 2026-12-06: the bake skips tiles off the balls' net

**Why.** Mixing the two balls (J) still stuttered: at 1080p frame p99 20.6 ms, with the bake pass at p99 11.2 ms against a 4 ms budget (6 ms with the 1.5x catch-up).

**Diagnosis.** `--opt csv` gained the bake's per-frame state (tiles drawn straight into the atlas, tiles staged, their weight, the predicted ms, the catch-up), and a throwaway per-tile log gave each staged tile's surface and tray position.
- No frame baked unbudgeted atlas tiles; every bake frame only staged, and each was predicted at most 4 ms x catch-up. The prediction was off: actual / predicted p50 0.82, p95 1.70, max 2.21; the weight explained R² 0.35 of the bake time.
- Not the GPU clock: the bake's residual didn't correlate with the room pass's (−0.02).
- It depended on where a frame was in its batch: frames 0–1 ran at 0.4–0.5x the prediction, frames 2–3 at 1.3–1.5x. Batches are sorted by surface and tile.
- **The cause:** about half the staged tiles (4,500 of 9,650 per ball) lay outside the net's rectangle, in the 0.5 m margin, and the rest were spread evenly over all 12 squares of the 4 x 3 rectangle, of which the net is 6. A texel farther than `CS_BAND` (25 cm) from every face returns from `mwUndo` before any stroke: its bake doesn't depend on the strokes. The seam copies' reach plus the band marked those tiles anyway, and the grid gave them large weights while they cost next to nothing, so the prediction swung with the batch's mix of tiles.

**Fix.** `markStroke` (BakeAtlas.cpp) doesn't mark, on a glued sphere, a tile whose tray rectangle, grown by a texel, is farther than `CUBE_SEAM_BAND` from every face's square (`netDistance`, CubeSeams.h). `markSurface` (start-up, reload, the full bake) still marks everything, so those tiles hold the ground baked once, which is what a re-bake would write again. Exact:
- `./build/imc --headless --opt scene=balls --opt inkball=4 --opt inkballpre=40 --opt method=direct --opt bakecheck=1 --opt frames=1`: 0 → 1287 strokes in one frame, 2,770 of 5,572 tiles re-baked, 0 bytes differ at 13 levels, PASS.
- The same with `--opt inkballpre=2 --opt design=none` goes through staging: 0 → 35 in 7 frames, PASS.

**Results.** `./build/imc --headless --size 1920x1080 --opt mixballs=1 --opt frames=960 --opt csv=...` (a whole run), ms, median / p99:

| | Frame | Room pass | Bake | Actual / predicted bake, p50 / p95 | Frames > 13.9 ms |
| :- | :- | :- | :- | :- | :- |
| before | 10.5 / 20.6 | 6.9 / 11.6 | 4.1 / 11.2 | 0.82 / 1.70 | 10.2% |
| off-net tiles skipped, run 1 | 10.0 / 17.4 | 6.2 / 11.6 | 4.1 / 8.0 | 0.89 / 1.33 | 8.1% |
| run 2 | 10.4 / 17.9 | 6.3 / 11.8 | 4.2 / 7.9 | 0.87 / 1.31 | 8.0% |

The bake still fills its budget (median unchanged) but spends it on tiles that matter, so the room pass's direct window is shorter (room median 6.9 → 6.2 ms). The bake-time fit rose to R² 0.55, and the batch-position pattern is mostly gone (0.77 / 0.97 / 1.16 / 1.04).

**The catch-up cap, re-checked** (same run): `autocatchup=1` frame 12.3 / 20.3 ms (room 8.9 / 17.2, bake 3.1 / 5.8: the direct window grows); `1.25` 10.3 / 17.4; `1.5` (default) 10.0–10.4 / 17.4–17.9. Kept at 1.5.

**Left.** The top 1% of frames are now bake ≈ 7.3 ms (6 ms of catch-up budget x the remaining ±30% error) plus room ≈ 10.4 ms. Long stirs still grow with the strokes on a ball; next: rebase the bake on itself (bake only the new strokes over the last bake) for the balls. Unaffected: the walls and the room with `seams=cut` (no glued surface), so `evaluate.py`'s numbers stand. Not measured: the ink ball (I) on its own.

---

## 2026-12-06: the balls are an orbit viewer; the README is by scene (165bf58)

**Why.** The user asked for the README to be about the two scenes, with each one's flags and controls, and for the balls to turn with a drag "around the origin point when not clicking on an inkball object". First-person suits walking up to a wall; the balls are two objects you look at from outside.

**What.**
- **Orbit viewer** (window, balls scene only): the cursor is free and aims the brush, through the pixel under it (the ray from `inverse(proj * view)`; the window shows the render stretched, so window coordinates map straight to it). A press that starts off the balls (either button) orbits the camera about the point between the balls until it is let go (`OrbitCamera`, already in `Camera.h`), and nothing under the cursor is painted or gripped meanwhile. A press on a ball paints (left) or pulls (right) under the cursor; painting off a ball's edge pulls, as before. Scroll zooms (1.2–6 m), or moves the grip while pulling. No crosshair; WASD and Tab do nothing there. `--opt orbit=0` keeps first-person.
- **Code:** `FrameHooks::viewer` (Frame.h) frees the cursor and leaves the camera to the app while it returns true. `sculptFrame` now takes the camera whose forward is the aim, so the crosshair and the cursor share it; headless passes `cam` as before.
- **README:** quick start, a scenes table, controls and flags for both scenes, then the walls' and the balls' own controls and flags, then the headless / evaluation flags; the technical sections are kept under "How it works". Every flag of the old table is still there (checked by script). Stale facts fixed: a bulging ball is 32 segments a face, and the "try it" lines need N or `scene=balls`.

**Checked.** Release builds without warnings. Headless is untouched by construction (the viewer exists only in the window branch, and `sculptFrame` gets `cam` there). **Not verified in a window:** that is left to the user.

---

## 2026-12-05: the window presents with mailbox (uncommitted)

**Why.** The user tried the window: it "struggles slightly", during J (mixing), maximized on a 1920x1080 144 Hz screen.

**Findings.**
- **Render size:** the window isn't resizable and renders at `--size` (1280x720 by default), so a maximized window costs the same as 720p.
- **Present mode:** it presented with FIFO, one frame at a time. Any frame over 6.9 ms waits a whole refresh, so the rate jumps between 144, 72 and 48 fps.
- **Mix run at 720p:** frame 7.5 / 16.2 ms (last 240 frames, median / p99), with the bake 3.9 / 11.8 and the room pass 3.7 / 6.2. Over the whole run 35% of frames are over 6.9 ms and 2.3% over 13.9 ms (`--opt csv`).
- **CPU:** the update is 0.13 ms median, so the GPU is the cost.

**A smaller bake budget doesn't help.** Whole run at 720p, ms:

| `bakems` | Frame median / p99 | Room pass median | Frames > 6.9 ms | Frames > 13.9 ms | Most direct |
| :- | :- | :- | :- | :- | :- |
| 4 | 5.37 / 14.7 | 2.30 | 34% | 1.5% | 60 |
| 3 | 5.27 / 14.5 | 2.66 | 31% | 1.2% | 94 |
| 2.5 | 5.35 / 13.4 | 3.06 | 35% | 0.3% | 98 |
| 2 | 6.05 / 15.0 | 3.86 | 42% | 2.5% | 134 |

The room pass grows by as much as the bake saves, so mixing is about 5.3 ms of real work a frame.

**Change.** `--opt present=mailbox|fifo|immediate`, default mailbox, which falls back to FIFO where it isn't offered. RADV here offers IMMEDIATE, MAILBOX, FIFO and FIFO_RELAXED. With mailbox a late frame shows at the next refresh instead of costing one, with no tearing. `createSwapchain` takes the wanted mode, and mailbox gets at least 3 images. Headless is unaffected.

**Not verified here.** The window wasn't opened (it would show on the user's screen). It needs the user to try J again, and a debug-build window run for validation.

---

## 2026-12-05: the balls' mesh, and the bake's catch-up while mixing (uncommitted)

**The cost of a mix run's room pass.** After settling, a mix run at 1080p was still 13.7 / 32.9 ms frame (median / p99), with the room pass 9.9 / 15.6 ms, and 2.6 ms with `inkbulge=0`.

**1. A bulge height cache: built, measured, removed.** The guess was the bulge's five traces per vertex. I built `--opt bulgecache=N` (`ink_height.frag`):
- **How:** the ink luminance was computed once a frame on a corner-aligned cube map of each ball's directions (33 x 33 a face, R32F, edge samples shared between faces so the seams stay crack-free), and each vertex read it bilinearly.
- **Result:** the mix room pass went 8.9 → 8.4 ms and the idle room pass 1.36 → 1.30 ms. It looked the same (2.2% of pixels moved by more than 16/255, no cracks).
- **Removed:** at the final 32-segment mesh it was a wash: mix room pass 5.4 vs 5.0 ms median, 9.0 vs 10.2 ms p99, and the ink ball 1.48 vs 1.69 ms. It wasn't worth a pass, a texture and two shaders.

**2. The mesh: the cause.** `inkbulge=0` also drops the balls from 64 to 16 segments a face.

| Mix run, 1080p | Room pass (ms) |
| :- | :- |
| `inkbulge=0.0001` (64 segments, no visible bulge) | 7.3 / 11.1 |
| `inkbulge=0` (16 segments) | 2.6 / 4.9 |

So it's the mesh, not the bulge. At 64 segments a ball's triangles are a few pixels each, and `room.frag` runs in 2x2 quads. While many strokes are direct it is expensive, and partly covered quads pay for helper pixels.

New `--opt ballsegments=n`, room pass in a mix run (ms):

| Segments | 64 | 48 | 32 | 24 | 16 |
| :- | :- | :- | :- | :- | :- |
| Room pass, median | 8.4 | 7.2 | 4.85 | 3.3 | 2.6 |

- **Footprint:** the bulge's footprint was 4 vertex spacings, so coarser meshes also blurred it. It is now fixed at 4 spacings of a 64-segment face (4.9 cm, `INK_BLUR_CUTS`).
- **Look:** with that, 32 keeps the 64-segment relief in close-ups. 24 shows facets on the silhouette.
- **Default:** 32 segments for bulging balls (`INKBALL_SPHERE_SEGMENTS`).
- **Sculpting:** on the CPU it got cheaper too: a scripted pull's update median 2.4 → 0.6 ms, and joined balls after letting go 9.6 → 1.6 ms. The arms and neck still look right.

**3. The bake's spikes while mixing.** The per-frame CSV and a temporary debug print showed:
- 40 bake frames over 8 ms, none with unbudgeted dirty tiles;
- the catch-up had raised the budget 1.25–2.25x, to a predicted 5–9 ms;
- the cost model then underestimated by 1.4–1.8x, so those frames took 8–13 ms.

Mix runs, ms, median / p99:

| Setting | Frame | Room pass | Bake |
| :- | :- | :- | :- |
| as was (`bakecatchup` 4) | 9.4 / 26.8 | 5.9 / 10.4 | 4.0 / 17.0 |
| `bakecatchup=1.5` | 9.9 / 20.0 | 6.8 / 12.1 | 4.0 / 11.1 |
| `bakecatchup=1` | 12.4 / 20.6 | 9.2 / 16.3 | 3.1 / 8.4 |
| `bakems=3` | 10.1 / 26.0 | 6.8 / 11.6 | 3.3 / 16.4 |

A cap of 1.5x is the trade-off. Changing `bakecatchup` everywhere would change the evaluation's painting numbers, so the new `--opt autocatchup=` (default 1.5) applies only while the stirrers or the mixer run.
- **Mix run:** frame p99 27.8 → 20.6 ms (with `autocatchup=4` vs the default).
- **Ink ball:** 30 s run unchanged (frame p99 8.7 vs 9.3 ms; its catch-up rarely engages).

**Results at 1080p, before today → now (ms, median / p99):**

| Run | Before | Now |
| :- | :- | :- |
| walls walk, frame | 0.89 / 1.19 | 0.90 / 1.21 |
| balls idle, room pass | 3.57 / 3.95 | **0.84 / 0.98** |
| mix run, frame | 13.7 / 32.9 | **10.0 / 20.6** |
| mix run, room pass | 9.9 / 15.6 | 6.7 / 12.2 |
| mix run, bake | 4.4 / 17.3 | 4.1 / 11.5 |
| joined balls, CPU update (median) | 9.6 | **1.6** |

- **Unchanged otherwise:** the eight-scenario proof with `--opt scene=room --opt ballsegments=64` is byte-identical to the base, so the only change to the default look is the coarser mesh.
- **Validation:** the debug build gives no messages while mixing or while pulling the balls together.

```
./build/imc --headless --opt mixballs=1 --opt frames=960 --size 1920x1080 --save x.png
./build/imc --headless --opt mixballs=1 --opt frames=960 --size 1920x1080 --opt ballsegments=64 --opt autocatchup=4 --save x.png   # as before
./build/imc --headless --opt mixballs=1 --opt frames=960 --opt csv=mix.csv --save x.png   # per-frame passes
```

**Open.**
- **Spikes:** the bake's cost model underestimates on mixing frames by up to 1.8x. Spikes remain to 11.5 ms p99.
- **Long runs:** the bake still traces every stroke behind a tile, so long runs get slower. Folding a ball's history into its bake every K strokes is the fix, not built.

---

## 2026-12-05: profiling the two scenes, and settling the bake (uncommitted)

**Why.** The user asked what could be optimized now, so I profiled the two scenes at 1080p, headless, Release, GPU ms (median / p99):

| Run | Frame | Room pass | Bake |
| :- | :- | :- | :- |
| walls, scripted walk (`walk=1 frames=600`) | 0.89 / 1.19 | 0.86 / 1.10 | none |
| balls, idle (`scene=balls frames=300`) | 3.64 / 4.04 | 3.57 / 3.95 | none |
| balls, 16 s mix run (`mixballs=1 frames=960`) | 13.7 / 32.9 | 9.9 / 15.6 | 4.4 / 17.3 |
| balls, ink ball 15 s (`inkball=4 frames=900`) | 2.3 / 9.7 | 2.2 / 3.8 | 3.1 / 7.1 |

**Why two idle balls cost 4x all the walls.** Room pass of the idle balls, one thing off at a time (1080p, ms, median / p99):

| Run | Room pass |
| :- | :- |
| as is | 3.57 / 4.00 |
| `method=baked` | **0.58 / 0.70** |
| `inkbulge=0` | 1.20 / 1.23 |
| `relief=0` | 3.56 / 3.97 |
| `shading=plain` | 3.45 / 3.81 |
| `ao=0` | 3.58 / 3.93 |
| baked + no bulge + plain | 0.17 / 0.20 |

The cost is hybrid's 8 direct strokes, the last of the design, which are on the balls. The bulge traces them at every vertex, five taps each (`room.vert`), across the glued seams. The pixels trace them too.

**Change: settling.** `--opt settle=s` (default 0.5 s in the walls and balls scenes, off in the room). Once the strokes and live tails have been still for s seconds, hybrid (and select and accum) bake the `recent` strokes too (`settleBake`, called once a frame in both loops). At start-up the whole bake is made at once.
- Painting again keeps the next `recent` strokes direct, as before.
- The room scene, and so `evaluate.py`, still keeps them direct, as measured.

**Results (1080p, ms, median / p99).**

| Run | Before | Settled |
| :- | :- | :- |
| balls idle, room pass | 3.60 / 3.98 | **1.34 / 1.61** |
| walls walk, room pass | 0.86 / 1.10 | 0.85 / 1.10 |

- **Image:** the settled balls differ from before in 8,626 of 2.07 M pixels, a hairline along ink edges (the bake's texels instead of the exact trace). Side by side they look the same.
- **Unchanged in the room:** the eight-scenario proof with `--opt scene=room` is byte-identical.
- **Validation:** the debug build gives no messages.

**Tried and dropped: capping the catch-up while the stirrers or the mixer run.** Mix run, ms, median / p99:

| Cap | Room pass | Bake | Frame |
| :- | :- | :- | :- |
| 4 (as is) | 9.9 / 15.2 | 4.1 / 15.4 | 13.5 / 29.5 |
| 2 | 9.1 / 16.3 | 4.4 / 15.3 | 12.9 / 29.9 |
| 1 | 15.6 / 25.9 | 3.1 / 7.9 | 19.0 / 29.3 |

The bake's spikes aren't the catch-up, and a slower bake leaves more strokes direct, which the room pass then pays for. Removed.

**Found: in a mix run, the room pass is the bulge.** With `inkbulge=0` a mix run's room pass is 2.6 / 4.8 ms instead of 9.9 / 15.2. That's every ball vertex tracing its five taps through the strokes not yet baked and the ten live tails, every frame.

**Next:** a per-ball height cache. Heights would be computed once per frame on a coarse cube map (the bulge is blurred over 4 vertex spacings anyway), and each vertex would read it, instead of 5 traces per vertex.

```
./build/imc --headless --opt scene=balls --opt frames=300 --size 1920x1080 --save x.png
./build/imc --headless --opt scene=balls --opt frames=300 --opt settle=0 --size 1920x1080 --save x.png   # as before
./build/imc --headless --opt mixballs=1 --opt frames=960 --opt inkbulge=0 --size 1920x1080 --save x.png
```

---

## 2026-12-05: two scenes, the walls and the floating balls (uncommitted)

**What.** The user asked to separate the walls from the balls: one scene with the three walls, another with just the two ink balls floating. They chose a flag plus a key, a dark studio void and balls free all round.
- **`--opt scene=walls|balls|room`:**
  - walls: the floor and the three walls.
  - balls: the two balls in a dark gradient void (`shaders/backdrop.frag`, drawn first in the room pass, not under TAA), without the pedestal or the pillar.
  - room: everything together, as before.
- **N** swaps walls and balls in the window, each scene with its own camera.
- **How:** every scene has the whole room's mesh and surface ids, so the strokes, the stroke grid and the bake atlas don't change between scenes. The hidden surfaces' indices are made degenerate (as `solo` does) and re-copied into the mapped index buffer on N, so picking never finds them. The room pass also skips them.
- **Floating balls:**
  - sculpt freedom is 1 everywhere, so nothing is held at the pedestal line;
  - the ink bulge isn't faded at the foot (`room.vert`, `u.scene.x`);
  - the studio AO counts only the two balls (`look.glsl`).
- **Defaults:**
  - room wherever its old setups are asked for (a stroke file, `props=0`, `solo`, `balls=1`, `seams=cut`). `evaluate.py` always pins `balls=1` and `seams=cut`, so it still measures the room.
  - balls for `inkball`, `mixballs`, `pulledge` and `pulls`;
  - else walls.
- **Params:** `Params` grew a `scene` vec4 (416 → 432 bytes, in step with `params.glsl`).

**Results.**
- **Unchanged as the room:** the eight-scenario sculpt proof with `--opt scene=room` is byte-identical to the base.
- **Validation:** the debug build gives no messages in the walls or in the balls (with a mix run).
- **Cost:** the balls scene's room pass is 5.4 ms vs 3.5 ms in the room for `inkball=4 inkballpre=600`, because the balls are bigger in view. The bake dominates both: frame p99 is about 110 ms, as before.
- **Mixer:** a whole mix run in the balls scene gives frame p99 23.0 ms, as in the room.

```
./build/imc --headless --save walls.png
./build/imc --headless --opt scene=balls --save balls.png
./build/imc --headless --opt mixballs=1 --opt frames=960 --save mixed.png
```

**Open.**
- **The N key:** not pressed by hand yet.
- **Under the balls:** nothing paints their undersides (the mixer comes from above, and the stirrers' latitudes were chosen for a ball on a pedestal).
- **Earlier numbers:** a run without the room's old setups now opens the walls. Add `--opt scene=room` to reproduce the earlier room-wide numbers.

---

## 2026-12-05: a key that mixes the two balls, and the tool models removed (uncommitted)

**Tools, removed.** I first drew the marbler's tools (`--opt tools=`):
- a stylus on each ink-ball stirrer;
- the brush as a stylus or comb at the crosshair, placed from the strokes' tray points on the mesh and riding the bulge.

The user didn't like the stirrer models ("the old invisible one was fine"), so all of it was taken out. The patch was kept in the session scratchpad, not in the repo.

**What.** J (`--opt mixballs=1` headless) starts the ball mixer, as the user described it: spinning combs from above, facing down, going in and out of both spheres in a bigger circle, mixing both their paints.
- **The comb:** two arms of five tines (20 cm to 1 m out, 20 cm apart), held above the balls. It spins about the vertical line midway between them (8 s a turn) and slides 12 cm in and out along its arms.
- **Painting:** each tine paints where it comes down on a ball, through the same `Painter` as the stirrers. On a round ball that point comes from its sphere; on a sculpted one, from `gripAt` straight down.
- **Carrying paint:** leaving a ball, a tine reads the bake's ink there (`bakedInk`, now defined before `applyPaint`). Entering the other ball, it lays a `BRUSH_DROP` of that ink and drags it in.
- **Runs and flags:** a run is 16 s; J again stops it. `mixtine` and `mixdrop` set the sizes.

**Two things found on the way.**
- **Headless saved the wrong picture.** An ink-only run saves the picture rendered before its timed frames. That's why the README's ink-ball example uses `inkballpre`. My first mix renders were therefore byte-identical to the unmixed room. A mix run now renders again at the end. The ink ball's own headless output is unchanged.
- **Thin tines barely show.** At 4 cm the tines barely mark the room-scale design. 8 cm reads as the two paints mixing.

**Results.** All with `--opt mixballs=1 --opt frames=960` (one whole run), 720p headless, Release:

| Tines | GPU frame p99 | Look |
| :- | :- | :- |
| 4 cm | 12.3 ms | combed lines, a few carried drops |
| 8 cm (default) | 23.0 ms | pink through the yellow ball, yellow and navy through the pink |
| 12 cm | 26.0 ms | stronger still |

- **A run:** 722 segments and 38 carried drops. The p99 is the bake catching up on thick strokes.
- **With sculpting:** `pulledge=-1.2` with the mixer running at once: the balls are joined and mixed, CPU update median 9.6 ms, GPU frame p99 31.8 ms.
- **Unchanged without it:** the eight-scenario proof is byte-identical.
- **Validation:** the debug build gives no messages during a run.
- **One ball:** `balls=1` with the mixer is refused with a message.

```
./build/imc --headless --opt mixballs=1 --opt frames=960 --opt eye=-2.2,3.2,0.6 --opt look=-2.2,1.3,-1.2 --save x.png
./build/imc --headless --opt mixballs=1 --opt mixtine=0.04 ...   # the thinner comb, for comparison
```

**Open.**
- **Window:** J hasn't been pressed by hand.
- **Cost:** a run's p99 is over the 16.6 ms target while the bake catches up.
- **Sculpted balls:** finding a tine's hit on one is brute force over its triangles.
- **Under the comb:** a tine comes down vertically, so it only paints what's visible from above. A ball's sides and underside, and anything under an arm, don't get mixed.

---

## 2026-12-05: sculpt code cleanup (uncommitted, refactor only)

**What.** A behaviour-preserving cleanup of the sculpting and two-ball code, after `2911e1c`.
- **`Sculpt.h`:**
  - The contact-grid cache (six `near*` fields) is now one `NearGrid` struct, `Sculpt::grid`.
  - The comments that sat beside the wrong fields are fixed.
  - The stale "hash grid of 5 cm cells" is now the dense 4 cm grid (also in README).
- **`Sculpt.cpp`:**
  - The 120-line `nearSurface` is split into `buildGrid` and `nearestInGrid`.
  - `roundIfClose` is shared by `tension` and `settle`, and `offsetByNeck` by `liftNeck` and `layNeck`.
  - The neck's ink calm is its own `calmAround`.
  - `settle` uses `snapWelded`.
- **`imc.cpp`:**
  - `collide` returns a `BallContact` (touch + ball), with no out-parameter.
  - A `perFrame(rate, dt)` helper replaces the two copies of the 60 fps rate formula.
  - `--opt sculptr=` is parsed once, not every frame.

**Behaviour change.** One only: a `sculptr` of 0 or less is now rejected at start-up in every mode. Before, it was only checked with `pulls=`, and in the window it made a grab do nothing.

**Proof.** Eight headless scenarios were run before and after, with a fixed bake budget (`bakebudget=64`) so the pull runs are byte-deterministic:
- the default room and `balls=1`;
- `pulledge` −0.9, −1.2 and −2.0 with 300 frames after letting go;
- −1.2 with `neck=0`;
- the single-ball side pull (`pulledge=0.9`);
- `pulls=4`.

All eight PNGs are byte-identical and every printed number matches, apart from CPU timings. Release and debug both build without warnings.

---

## 2026-12-05: the balls no longer explode when pressed together (uncommitted)

**What.** The user reported that the vertices still exploded when the balls touched. My earlier checks only swept the arm along the side of the other ball (`pulledge=-0.9`). Pushing straight at it reproduced the explosion.

| `pulledge` | At let-go | 120 frames later (pulled / other ball) |
| :- | :- | :- |
| −1.2 | 41.3 cm | 69.5 / 76.2 cm |
| −1.5 | 54.3 cm | 65.9 / 45.1 cm |

The render showed large shards between the balls.

**Why.** Turning parts off narrowed it down: with `neck=0` (26.8 cm) or `tension=0` (23.4 cm) it stayed sane. A per-frame trace then showed the neck stays small (at most about 3 cm). The balls' own shapes grew instead: the ball nobody held went from 1 cm to 80 cm off round. That ball moves only through the collision.
- After the surface tension, `collide` pushed each ball out of the other, both ways.
- Each push is measured to the other ball's nearest vertex. Its spacing (about 1.2 cm) is coarser than the 1 cm gap, so every push left the other ball slightly inside, and that ball pushed back the next frame.
- The balls ratcheted apart every frame. In the neck the tension is held off (`pin`), so nothing smoothed the spikes, and they folded into shards.

**Fix.** The push is one-way. Only the ball last held (`hand.ball`) gives way, and the other ball is its obstacle. A vertex already at the gap is never moved again, so nothing ratchets. The drag's own push, inside `grab`, was already one-way.

**Results.** 600 frames after letting go, from the same command:

| `pulledge` | At let-go | 600 frames later (pulled / other ball) | CPU frame median |
| :- | :- | :- | :- |
| −0.9 | 23.6 cm | 22.6 / 1.6 cm | 8.2 ms |
| −1.0 | 23.2 cm | 22.6 / 1.7 cm | 7.5 ms |
| −1.2 | 23.3 cm | 22.8 / 1.7 cm | 7.4 ms |
| −1.35 | 23.6 cm | 23.0 / 1.7 cm | 7.8 ms |
| −1.5 | 24.5 cm | 23.7 / 1.7 cm | 8.3 ms |
| −2.0 | 24.8 cm | 23.8 / 1.7 cm | 8.0 ms |

- **Shape:** the balls stay joined, with no shards, and the arm presses flat against the other ball.
- **Regressions:** the default two-ball room and `--opt balls=1` render byte-identical to before.
- **Behaviour change:** the ball you don't hold is no longer dented by a press. It only gets its side of the neck.

```
./build/imc --headless --opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-1.2 --opt afterframes=600 \
  --opt endeye=-2.2,2.5,0.3 --opt endlook=-2.2,1.4,-1.2 --save x.png
```

**Open.** Only ball 0 can be pulled headless, so switching the held ball has only been reasoned about, not run. The window still hasn't been tried by hand.

---

## 2026-12-05: a neck that doesn't grow, and a calm join (uncommitted)

**What.** The bridge between the two balls is replaced by a neck laid over their shapes, and
the ink bulge is calmed around it.

**Why.** The user: "I dont think the connection is quite smooth yet, and It seems when the two
touch it kinda buldges and keeps slightly expanding without my touch."
- **The expanding:** came from the bridge's design. Every frame it pressed the balls 3 cm
  together with a 12 cm Kelvinlet, then each gave way with a 6 cm one. The two don't cancel on
  the flanks, so the join crept outwards every frame, held back only by the surface tension
  (19.4 → 22.6 cm from round over 10 s).
- **The roughness:** was mostly the ink bulge, not the geometry. Shown by zeroing the bulge in
  the shader on the same mesh: both balls came out smooth, with a clean meniscus at the join.
  Dark ink sinks and light rises, so at the join the two bulges crumpled it.

**How** (`Sculpt.*`, `sculptFrame`, `room.vert`).
- **The neck is an overlay** (`Sculpt::neck`), lifted off before sculpting and laid back on
  after. Its target is recomputed each frame from the two shapes without it, and eased
  towards (15% per 60th of a second), so it can't accumulate.
  - **Target:** a vertex whose gap to the other is h rises along its own normal by
    (h + 4 mm) / 2 × (1 − smoothstep(1.5 cm, reach, h)), reach 10 cm (`--opt neck=`, ≤ 12 cm),
    smoothed over 6 rings.
  - **Held:** the tension is held off inside it (`Sculpt::pin`), so the join holds after
    letting go.
  - **Parts:** past its reach, or with X.
  - **Gone:** the old bridge, its press and the half-and-half push.
- **Calm bulge:** `Sculpt::calm` is 1 within 6 cm of the neck's middle, fading to 0 by 20 cm.
  `refreshFrame` writes 1 − calm into `tangent.w` (1 everywhere before, and no shader read
  it), and `room.vert` scales the bulge by it.
  - **A first try spread the calm by smoothing over the mesh:** 12 passes reach only about 3
    rings, so it changed nothing visible.
- **Lookups:**
  - **Grid:** 4 cm cells again, with up to three rings searched.
  - **Ring distance:** each cell stores the ring of the nearest occupied cell (three
    one-cell dilations at build), so a lookup skips at once when even that is beyond its
    range, and starts at the first non-empty ring.
  - **Caching and builds:** the bounds are cached with the grid; the build is plain nested
    loops.
  - **Exact:** the shape numbers are identical with and without these.
- **Tried and dropped:** moving the pink ball's side along the arm's normals (no visible
  difference to its own normals, which are kept since they also thicken the arm's foot).

**Results** (Release, 720p; `--opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9
--opt afterframes=n`).
- **No growth:** the pulled ball / the other, cm from round, at n = 300, 600, 1200, 1800
  frames let go: 24.7 / 2.9, 24.7 / 3.1, 23.9 / 2.1 (1800). They relax slowly and stay joined.
  The earlier per-frame-press bridge grew instead.
- **Look:** from the front, above and the default view, the arm flows into the other ball in
  a smooth meniscus, and the relief calms around the join instead of crumpling.
- **CPU while joined:** 9.3 ms median a frame, max about 15–18 ms.

  | Stage | Time |
  | :- | :- |
  | Lookups | 2 ms |
  | Grid builds (3 a frame) | 2 ms |
  | Normals | 1.6 ms |
  | Tension | 1.5 ms |
  | Neck | 1 ms |

  Before the ring distances: about 10.3 ms.
- **Unchanged:** the default two-ball room and `--opt balls=1` render byte-identical (nothing
  touches, and `tangent.w` is 1).
- **Validation:** the debug build's run printed no validation messages.

**Open.**
- **Neck width:** it is narrow where an arm's tip meets a ball (the gap opens fast there).
- **Untested headless:** parting by pulling apart, and X.
- **The window:** still untried by hand.

## 2026-12-05: the two balls run together smoothly (uncommitted)

**What.** Two changes to how the balls meet. A press now gives way smoothly (soft contact),
and once they touch they bridge like two drops of ink into a broad rounded join that holds
after letting go.

**Why.** The user: "Can we make it combine a little smoother? the colors work but the actual
shape is kinda hard." Up close, the pressed arm was a creased stub with a flat face on the
other ball: the collision moved only the vertices inside the other ball, each straight out.

**How** (`Sculpt.*`, `sculptFrame` in `imc.cpp`).
- **Soft contact:** `pushOut(..., soft)` pushes the deepest point out with a Kelvinlet of radius
  6 cm first (the grab's field, now a shared `kelvinlet()`), then the rest straight out.
- **Bridge** (`bridge()`): if the narrowest gap is within 2 cm (5 cm once bridged), each side
  moves a quarter of the way (per 60th of a second) to 3 cm past touching, as one Kelvinlet of
  radius 12 cm (`--opt neck=`) at that point. Then the two give way equally (half each, the
  soft push only). It runs every frame against the surface tension; X breaks it.
- **Tried first, and failed:**
  - **Per-vertex pulls** of every vertex near the other ball, weighted by distance from the
    neck. They ran away (vertices pulled closer got pulled harder) and tore the mesh into
    shards within 120 frames (59.9 cm from round).
  - **Pressing past touching with one-sided pushing:** one ball walked into the other
    (46.5 cm from round at 240 frames).
  - **No press at all:** stable, but only a point touch.
  - **The per-vertex straight-out push while bridged:** it creased a faceted lump into the
    join over 600 frames, so bridged contact uses the soft push only.
- **Speed:** the contact grid was an `unordered_map` rebuilt several times a drag step.
  - **Cache:** it's now kept until the ball moves (a `version` counter), and the soft-only push
    skips its second lookup.
  - **A hashed grid was tried first:** slower (15 ms), and slot collisions first let far
    vertices count as near (fixed by filtering, but still slow).
  - **Dense grid:** 5 cm cells over the ball's bounds.

**Results** (Release, 720p headless; `--opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt
pulledge=-0.9 --opt afterframes=600 --opt endeye=-2.2,2.5,0.3 --opt endlook=-2.2,1.4,-1.2`).
- **Shape:** after 600 frames let go, the two balls lean into each other and meet in a broad
  rounded join, with no creases or shards. With `--opt neck=0` (no bridge) the arm still pokes
  in with a crease.
- **CPU per bridged frame**, per stage (timers removed afterwards):

  | Stage | Before | After |
  | :- | :- | :- |
  | Push | 5.6 ms | 1.9 ms |
  | Bridge | 1.9 ms | 1.1 ms |
  | Tension | 1.1 ms | 1.1 ms |
  | Normals | 1.2 ms | 1.2 ms |
  | Aim | 0.65 ms | 0.65 ms |
  | **Frame update median** | 14.7 ms | 7.7 ms |

  Worst pressing spike: 64 → 22–29 ms.
- **Unchanged:** the default two-ball room and `--opt balls=1` render byte-identical to before
  (nothing touches).
- **Not reproducible byte for byte:** this scenario differs between runs of the same binary,
  because the bake budget is time-based and the drop inks are read from the bake. The geometry
  numbers repeat.
- **Validation:** the debug build's run (30 frames pulling, 60 let go) printed no validation
  messages.

**Open.** 7.7 ms of CPU every frame for as long as the balls stay bridged. The window path is
still untried by hand.

## 2026-12-05: two balls that trade ink, and a drop brush (uncommitted)

**What.** A second ball on its own pedestal (`--opt balls=2`, surface 7 "sphere2", 20 cm to the
left of the first), the room's default. Pull an arm from either ball into the other: the arm
can't go in, and while it presses, each touch lays an ink drop on both balls, on each in the
other's ink. Painting or stirring afterwards marbles the two inks together.

**Why.** The user asked to put two spheres side by side and drag them to fuse their colours.
They chose arms pulled to touch (the balls stay on their pedestals) and ink drops marbled in
(rather than a soft blend), so the exchange stays sharp and Mixwell-like.

**How.**
- **Drop brush** (`BRUSH_DROP`, `strokes.glsl`, `mixwell_undo.glsl`): a disc of ink of radius R
  lands and pushes what is there outwards, keeping area near it: undone, a point at r > R came
  from sqrt(r² − R² w(r)), w = 1 − smoothstep(R, 3R, r). A point inside becomes a mark carrying
  the drop's ink (sRGB bytes in `extra`), which `mwBasePaint` decodes and `mwUndo` stops at.
  The grid, the bake's tile marking and the glued seams' copies treat a drop like a segment
  (reach 3R). Ported to `mixwell_ref.py`.
- **Two balls:** the glued sphere became a mask (`SeamlessSphere::mask`, `u.inkball.y`), the
  studio AO has the second ball and pedestal, `look2.z` is a mask of the shaped balls and
  `look2.w` the ball count. Sculpting keeps a list of balls; the grip remembers its ball.
- **Collision** (`pushOut`, `Sculpt.cpp`): run inside each drag step (a new `afterStep` hook in
  `grab`), so the stretch limit checks it and undoes it with the step. It pushes the moving
  ball's free vertices out to 1 cm from the other: against its sphere while round, else
  against the nearest vertex's tangent plane, found in a 4 cm hash grid. Run again after
  the surface tension.
- **Trading ink:** the deepest touch of a frame lays a drop pair (6 cm, `contactdrop`), at the
  touch's start and then every 0.25 s or when it slides a drop's radius. The ink comes from one
  atlas texel read back (`readTexelBytes`), so strokes not yet baked are missed.
- **Defaults:** two balls only in the room with glued seams and no stroke file, so stroke-file
  scenes and `evaluate.py` (now also pinning `balls=1`) are unchanged.

**Results.**
- **Drop brush vs Python** (back wall, `--opt props=0`, matched 4 spp, `compare_view.py --ss 1`):
  12 strokes with 7 drops, some nested, tines dragged through them, 50.5 dB (0.11% of pixels
  off by more than 2). The old `test_strokes.txt` gives 44.7 dB in the same run.
- **Drops on the glued balls** (a stroke file of 22 strokes on both balls, some drops on glued
  seams, `--opt balls=2 --opt seams=glued`): binned == unbinned byte for byte; `bakecheck`
  PASS (0 bytes in 13 levels differ, 238 of 5572 tiles re-baked).
- **Unchanged:** `--opt balls=1` renders the default room byte-identical to before.
- **Touch, headless:** `./build/imc --headless --opt eye=-2.2,1.5,1.3 --opt pulledge=-0.9
  --save x.png`: the arm reaches the other ball, 4 drop pairs (with 4 cm drops), then the pull
  meets its limit and lets go. The arm's tip carries the other ball's pink and white in rings.
  From the default eye the sweep also heads toward the camera and the arm passes in front of
  the other ball (0 touches).
- **Cost:** the default view's room pass goes from 0.97 to 1.68 ms median (720p) with the
  second ball. CPU while pressing: median about 1.1 ms a frame, spikes to 20–37 ms on frames
  that meet the limit and retry steps with the shaped ball's hash grid rebuilt each step.
- **Validation:** the debug build's touch run printed no validation messages.

**Open.** The collision ignores the GPU-only ink bulge. The window path hasn't been tried by
hand. The hash grid is rebuilt for every drag step when the other ball is shaped.

## 2026-12-05: a stretch limit and surface tension for the pull (uncommitted)

**What.** The user pulled the ball hard in the window, and it exploded into shards: thin yellow sheets folded over each other, and long needles. They asked for it to pull only to the limit ink would allow, with further pulling just making it thin, and some surface tension.

**Why it exploded.** The mesh can't hold a strand thinner than its vertex spacing (about 1.2 cm at 64 segments a face). Pulled on without end, the grab kept stretching the same few tip triangles. A grip at the silhouette pulled sideways and sheared the surface over its neighbours, which made the sheets.

**Changes** (`Sculpt.{h,cpp}`, `imc.cpp`).
- **Limit:** a drag step is kept only if no triangle stretches past `--opt sculptstretch` (default 6) times its rest edge lengths, and none turns over (its normal against the one before the step). Otherwise the step is undone and halved, up to three times, and then the pull stops: `grab()` returns false. A shortened step drops the rest of its way, so a step costs at most four tries. A triangle already past the limit (tension can leave one there) may not stretch further but may relax.
- **Snap:** a grip that is at its limit and 15 cm behind the crosshair lets go until the button is released.
- **Surface tension** (`tension()`, `--opt tension`, default 0.1 a 60th of a second): a Jacobi step of uniform Laplacian smoothing on each welded vertex's offset from round, weighted by how free it is (0 at the pedestal), run every frame the ball is shaped. High-frequency kinks go in a few frames; whole arms sag slowly; it converges to round.
- **Frame drag cap:** 25 → 10 cm, so a frame takes fewer steps.
- **Scripted pulls:** `--opt pulls` now apply tension once per drag sample, as the window does per frame.

**Tuning** (`--opt eye=-1.6,1.5,0.8 --opt pulledge=3 --opt frames=150 --opt brushr=0.12`, reach is from round at the end):

| sculptstretch | tension | reach |
| :- | :- | :- |
| 4 | 0 | 34.3 cm |
| 4 | 0.3 | 25.0 cm |
| 8 | 0 | 52.3 cm |
| 8 | 0.3 | 37.7 cm |
| 16 | 0.3 | 55.4 cm |
| 6 | 0.1 | 38.8 cm |

With tension 0.3 the arm sagged visibly even while held, so the default is 0.1, with 6x.

**Results** (6650 XT, Release, 720p).
- **`pulledge=1.4`:** a clean arm tapering to a thin tip, 50.6 cm from round; it hit the limit and let go. **`pulledge=3`:** let go at the limit, 38.8 cm.
- **CPU frame update while pulling:** median 2.3–2.9 ms, max 10.6–11.8 ms (frames that meet the limit retry steps).
- **Absurd scripted pulls** (`--opt pulls=4 --opt pulllen=1.5`, side view): no shards; the arms stop at their limits (48.7 cm). One arm keeps a thin needle of gripped ink at its tip; tension would remove it within a few frames after release in the window, but the startup script has no frames after the pull.
- **Unchanged:** the default room is still byte-identical.
- **Validation:** Debug with validation, `pulledge=3` over 40 frames: no messages.

**Open.**
- The CPU spikes of about 11 ms at the limit. The check measures every triangle on each try. Checking only the triangles near the grip would bound it, but the bi-scale field reaches across the whole 0.5 m ball for a 12 cm brush.
- Still untried by hand in the window.

---

## 2026-12-05: pulling the ball with the paint brush (uncommitted)

**What.** The user asked whether the left click that paints could also do the pulling, instead of a separate right-drag. One drag can't paint and pull at the same point: painting slides the brush over the ink, and pulling makes the ink follow the brush. So they picked "pull off the edge": paint on the ball as usual, and when the crosshair runs off the ball's edge with the button still held, the curve pulls the ball out after it.
- **Grip:** the material point under the brush on the last frame it was on the ball, at the distance it was at. It follows the crosshair until the button is let go. Drag back or scroll down to pull it back in. While it is held the brush paints nothing, so the curve ends at the edge.
- **Right-drag** still grips without painting.
- **Code:** sculpting and aiming are now one per-frame function (`sculptFrame` in `imc.cpp`), shared by the window and the new headless script `--opt pulledge=m`. `aimAt` returns its ray hit, and `gripOf` (`Sculpt.h`) turns it into a grip, so gripping costs no second raycast.

**Results** (6650 XT, Release, 720p).
- `./build/imc --headless --opt eye=-1.6,1.5,0.8 --opt pulledge=1.4 --opt frames=120 --opt brushr=0.12 --save x.png`: painted 15 segments across the ball, then pulled it up to 65.9 cm from round into a long arm carrying the ink.
- CPU frame update (sculpt, aim and paint): median 1.35 ms, max 3.2 ms. Room pass median 1.58 ms.
- **Validation:** Debug with validation, `pulledge` over 60 frames: no messages.
- **Unchanged:** the default room is still byte-identical to before sculpting existed, and `--opt pulls=3` renders identically twice.

**Open.** The window gesture is still untried by hand.

---

## 2026-12-05: sculpting the ball (uncommitted)

**What.** The user asked whether the ball could deform and extend into shapes freely with the painting. Of three options (a signed height per stroke, a lifted Mixwell map, free 3D deformation brushes) they chose free sculpting.
- **Right-drag on the ball** grips a material point (a triangle and its barycentric weights). The point follows the crosshair at the distance it was gripped from, so turning, walking and the wheel (5 cm a notch, only while gripping; `FrameHooks::onScroll`) pull the ball out or push it in. **Hold X** to ease it back to round.
- **The grab** (`src/utils/Sculpt.{h,cpp}`) is a bi-scale regularized Kelvinlet (de Goes & James 2017), ε and 2ε, Poisson ratio 0.45, normalized so the gripped point moves by exactly the drag. The radius is the brush's (at least 6 cm), or `--opt sculptr=`.
- **Headless:** `--opt pulls=n` pulls n curling arms at start-up (`pulllen`, `sculptr`).

**Why this way.**
- **Positions on the CPU, not a compute pass** (the plan in chat said compute): picking already raycasts the CPU mesh, so painting on the sculpted ball needs the positions there anyway. The cost is small (below), and the room's vertex buffer is host-visible, so an upload is a memcpy.
- **Tray UV untouched:** UV is the material coordinate. The marbling stretches with the surface, and the bake, hybrid, accum and the ink ball need no change.
- **Bi-scale, not a single Kelvinlet:** a single one falls off as 1/r and drags the whole ball (and its base) along. The ε / 2ε difference is about 27% one radius to the side and about 1% at two (tabulated in Python before choosing 2ε; 1.5ε was tighter but too pinched).
- **Steps of ≤ ε/5:** small smooth displacements compose into a smooth flow, so arms don't fold through themselves. A frame drags at most 25 cm, so a fast swing can't cost hundreds of steps in one frame.
- **Seams:** the cube-sphere's seam vertices are welded by rest position (to 10 µm). They move together and share one area-weighted normal, so neither cracks nor shading creases appear. Tangents are recomputed along u per face (the bulge's frame uses them).
- **Pedestal:** vertices fade from free to held over rest normal y -0.45 to -0.75, as the bulge does. The bulge's fade now reads the rest direction (`d.y`) instead of the normal, which sculpting turns; for the round ball they are equal.
- **AO:** on the shaped ball itself, the studio look's round-sphere occlusion term is left out (`look2.z` = ball id + 1 while shaped). A round ball never occludes itself, so the round case is unchanged.

**Results** (6650 XT, Release, 1280x720 unless stated).
- **Unchanged when unused:** the default room and a ball close-up render byte-identical to HEAD's shaders (`cmp`, `--opt frames=1`, default view and `--opt eye=-0.3,1.7,0.6 --opt look=-1.6,1.3,-1.2`).
- **CPU:** `./build/imc --headless --opt pulls=3 --opt eye=-0.3,1.7,0.6 --opt look=-1.6,1.3,-1.2 --save x.png`: 3 arms, up to 44.7 cm from round, 120 drags of 25,350 vertices at 0.20 ms each, normals and tangents 0.77 ms.
- **GPU:** room pass median 1.16 ms against 0.93 ms round in that view; the arms cover more pixels.
- **Stirred too:** `--opt pulls=4 --opt sculptr=0.18 --opt pulllen=0.45 --opt inkball=4 --opt inkballpre=20 --opt frames=60` (side view `eye=-3.2,1.9,0.3`, `look=-1.6,1.4,-1.2`): frame median 1.92 / p99 9.6 ms, room 1.62 ms. The p99 is the ink ball's bake, as before. The stirrers stir in material coordinates, so their trails run out along the arms.
- **Validation:** a Debug build (`build-debug`) with `--opt pulls=3` prints no validation messages. Debug CPU cost: 4.0 ms a drag step, 19.7 ms normals.
- **Visual check:** no cracks at the seams. The arms are smooth and curl, and the design's swirls stretch along them.

**Open.**
- The window path (right-drag, wheel, X) is built but was not exercised here; it needs a try in the window.
- Long arms stretch the 64-segment faces (faceting at the tips). Finer faces or tessellation would fix it.
- The other surfaces' AO still sees the round ball, and TAA's reprojection doesn't know the ball moved.
- The painter's seam-jump test compares uv steps with world steps, so a region squashed by more than 2x could end a curve early.

---

## 2026-12-04: the ball bulges by default

**What.** The user asked for the ink ball's bulge in the default room, not only with `--opt inkball`.
- **Default:** the ball bulges wherever its seams are glued: in the room, with or without stirring. Unstirred, it holds the design's spirals in relief.
- **Off:** `--opt inkbulge=0` gives a round ball. `seams=cut` (stroke-file scenes, `evaluate.py`) stays round and 16 segments a face; `inkbulge` with `seams=cut` is refused.
- **Mesh:** the sphere is built with 64 segments a face whenever it bulges (before, only with the ink ball).
- **Black rims fixed** (`look.glsl`): the studio look flipped any normal facing away from the camera, taking it for the back of a two-sided mesh. On the bulges the smooth normal leans past the outline, so the rim was lit from inside the ball, black. The side is now decided by the triangle (`cross(dFdx(p), dFdy(p))`), and a smooth normal leaning away is leaned back to just facing the camera. Plain shading (which `evaluate.py` uses) didn't have the problem.

**Checks.**
- **`--opt seams=cut --opt plain=none`:** no longer byte-identical with studio shading, only because of the rim fix: 14 pixels differ in the default view (hybrid, direct, accum), 137 in `solo=sphere`, 273 faint ones under TAA. The old pixels were black (luminance 0–30) at the sphere's and pillar's outline.
- **Default room:** `bakecheck` PASS. A stroke-file scene still builds the round 2008-vertex room.
- **Ink ball:** `--opt inkball=4 --opt inkballpre=20 --opt bakecheck=1` PASS.
- **Validation:** the Debug build with sync validation, `frames=60` alone, with `taa=1`, and with `inkball=2 inkballpre=10`, prints no validation messages.

**Cost** (`--size 1920x1080`, hybrid, frame and room pass median / p99):

| | Round (`inkbulge=0`) | Bulging |
| :- | :- | :- |
| default view, frame | 0.98 / 1.17 ms | 1.19 / 2.43 ms |
| default view, room pass | 0.93 / 1.04 ms | 1.15 / 2.32 ms |
| `solo=sphere`, room pass | 2.42 / 2.52 ms | 6.79 / 7.64 ms |

- **CPU:** picking a point on the 64-segment sphere costs about 0.27 ms a raycast instead of 0.01 ms (timed with a small test program over `raycast()`). Live painting's CPU stroke update is unchanged (0.008 ms median).
- **Still open:** picking and ambient occlusion use the round sphere, so a brush lands on the round surface up to about 7 cm from the bulged one.

---

## 2026-12-04: glued seams by default

**What.** The user asked for the glued sphere seams in the main build, not just the ink ball. `--opt seams=glued|cut` now chooses them.
- **Defaults:**
  - `glued` is the default in the room.
  - `cut` is the default for a stroke-file scene, like `plain` and `design`.
  - `--opt inkball=` refuses `cut`.
- **How the shaders tell:** `u.inkball` now describes the sphere whenever its seams are glued: x the ink ball's bulge (0 without the ink ball), y its id, z a face's edge on the tray, w segments a face. `csOn()` keys on `z > 0`, not on the ink ball's `w`.
- **Setup:** `setSeamlessSphere` runs whenever the sphere is in the room and glued.
- **Evaluation:** `evaluate.py` pins `seams=cut` (with `plain=none` and `shading=plain`). Its cached truth images were rendered with cut seams, and the logged numbers stay comparable.

**Checks.**
- **`--opt seams=cut --opt plain=none`:** byte-identical to the baselines for hybrid, direct, `solo=sphere`, accum and TAA.
- **Default room:**
  - `bakecheck` PASS, and with `solo=sphere` PASS.
  - `--opt paint=1` grid check PASS.
  - Direct and hybrid with `--opt binning=0` match the binned renders byte for byte (top view of the sphere).
- **Errors:** `seams=foo` and `inkball` with `seams=cut` are refused.
- **Validation:** the Debug build with sync validation, `--opt frames=60` alone, with `taa=1`, and with `inkball=2 inkballpre=10`, prints no validation messages.
- **Renders:** the default room's sphere from the top and back, cut vs glued. The cap's pattern no longer stops at the net's edges.

**Cost** (`--size 1920x1080`):

| | Cut | Glued |
| :- | :- | :- |
| default view, room pass | 0.91 ms | 0.92 ms |
| `solo=sphere`, hybrid | 0.49 ms | 2.42 ms |
| `solo=sphere`, direct | 7.9 ms | 20.3 ms |
| `solo=sphere`, baked | 0.15 ms | 0.16 ms |
| `solo=sphere`, `--knob 1` | 0.34 ms | 1.79 ms |

- **Why the close-up costs more:** the design's sphere spirals have a 9 cm tine (reach 0.9 m, more than a 0.785 m face), so glued, each also moves ink on the faces across its seams, and those pixels now do real undo work.
- **Hybrid:** its 8 directly drawn strokes are the last spirals, on the bottom cap. Cut, they reach only the hidden cap and face 3; glued, they reach the visible faces too.
- **Not the ground:** the ground type doesn't matter (drops also 2.42 ms).
- **Not the grid:** unbinned is 2.15 ms.
- **Budget:** still far inside the 16.6 ms budget.

---

## 2026-12-04: plain floor and pedestal

**What.** The user asked to clean up the room: the floor and the pedestal under the ball don't need to be marbled. `--opt plain=<surfaces>|none` now draws the listed surfaces as plain stone blocks instead.
- **Default:** `floor,pedestal` for the room, `none` for stroke-file scenes. The rule is the same as `design`'s default, so the reference scenes, `check_binning.py`, `compare_methods.py`, `bench_stroke_scaling.py` and `compare_view.py` are unchanged.
- **Material** (`plainStone` in `room_body.glsl`): dark warm-grey 0.6 m blocks in a running bond, each ±20 % in tone, with 6 mm darker joints that fade once a pixel is wider than about 2.4 cm, so they don't alias. It goes through the same studio shading.
- **Header:** the shader reads a per-surface bit from the stroke header's old `pad1` word (`StrokeHeader::plain` / `strokeBuffer.plain`, `surfacePlain()`), so no layout changed.
- **Strokes and painting:**
  - A plain surface gets no design strokes: the default room has 500 strokes instead of 526.
  - `applyPaint` treats the brush on a plain surface as off any surface.
  - `--opt paint=1` refuses a crosshair on one.
  - Plain surfaces keep their atlas regions, so the packing and the other surfaces' bakes are unchanged.
- **Evaluation:** `evaluate.py` pins `plain=none` with `shading=plain`, so every suite (topology `solo=floor` / `pedestal` included) keeps marbling them and stays comparable with the logged numbers.

**Checks.**
- **`plain=none`:** byte-identical to the pre-ink-ball baselines for hybrid, direct, `solo=sphere`, accum and TAA (`cmp`).
- **New default room:** `bakecheck` PASS, and `--opt paint=1` grid check PASS.
- **Ink ball:** `--opt inkball=4 --opt inkballpre=20 --opt bakecheck=1` PASS.
- **Other cases:**
  - `props=0` runs (413 strokes).
  - A bad name (`plain=floor,bogus`) is rejected with the list.
- **Validation:** the Debug build with `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true --opt frames=60` prints no validation messages.

---

## 2026-12-04: the ink ball wobbles more and stirs more

**What.** The user asked for more wobble on the ball and more marbling on it. Only flag-gated defaults changed (`src/imc.cpp`):
- **Bulge:** `INKBALL_BULGE` 0.08 → 0.2 m per unit of luminance. Compared at 0.08, 0.14 and 0.2 (4 stirrers, 40 s, left view): 0.2 is clearly lumpy without folding over itself.
- **Stirrers:** `INKBALL_STIRRERS` (I without the flag) 2 → 4.
- **Paths:**
  - The latitude now wanders over about -46 to +69 degrees (was -43 to +54).
  - With 3 or more stirrers, the last one is a cap stirrer: it loops round the pole between about 49 and 83 degrees, at 2.4x the angular speed.
  - With the band alone, 150 s of stirring left the top cap untouched; with the cap stirrer it swirls.
- **Runs:** `INKBALL_RUN` 400 → 1200 segments, about 70 s with 4 stirrers.
- Renders compared: `--opt inkball=4 --opt inkballpre=40` and `=150`, front, top and back views.

**Checks.**
- Without the flag, the hybrid, direct, `solo=sphere`, accum and TAA renders are byte-identical to the baselines.
- `--opt inkball=4 --opt inkballpre=30 --opt bakecheck=1` PASSes.

**Cost** (`--size 1920x1080`, default view, two runs each):

| | Strokes | Frame median / p99 | Room median | Bake p99 |
| :- | :- | :- | :- | :- |
| `inkball=2 inkballpre=30` | 823 | 1.60–1.62 / 7.7–8.1 ms | 1.56–1.58 ms | 6.9–7.2 ms |
| `inkball=4 inkballpre=30` | 1,115 | 1.96–2.30 / 9.4–10.4 ms | 1.84–1.85 ms | 7.5–8.0 ms |
| `inkball=4 inkballpre=150` | 3,195 | 11.7–12.0 / 24–25 ms | 3.33–3.34 ms | 21–22 ms |

- **What grows:** the cost follows the strokes on the ball. A re-baked texel undoes every stroke within reach, and a 5 cm tine reaches 0.5 m, most of a 0.785 m face.
- **Past the target:** at 150 s the bake falls behind and catch-up grows its budget, which takes the frame past 16.6 ms.
- **Inside it:** one default run stays near 10 ms p99.
- **Lever:** `inkballr` (less reach) is the knob if longer stirring is wanted.

**Open.**
- Repeated runs (I again) keep adding about 1,200 strokes each, so the ball gets slower to draw. Nothing caps that yet.

---

## 2026-12-04: the ink ball's seams glued

**What.** The user saw the ink ball's marbling "cut off". Renders from five sides (`--opt inkball=2 --opt inkballpre=40 --opt eye=… --opt look=-1.6,1.384,-1.2`) showed why: the cube net's 7 outer edges are seams. There, the stirrers' curves ended, strokes didn't reach across, and the stone ground's cells were cut by straight lines (the top cap was a different pattern from the sides). With `--opt inkball=n` the seams are now glued; without the flag nothing changes.
- **Seam maps:**
  - Across each seam the two faces are joined by a rigid map of the tray: a quarter-turn multiple and a shift in faces.
  - The tables are in `src/utils/CubeSeams.cpp` and `shaders/cube_seams.glsl`. `checkCubeSeams()` derives them from `CUBE_FACES` at start-up (the corners of the shared edge land on themselves, and the far face lands beside the near one), and throws if they differ.
  - `CUBE_FACES` moved there from `Mesh.cpp`.
- **Evaluation** (`mwUndo` in `mixwell_undo.glsl`):
  - A point on a face is kept on a face: one that drifts over a seam is folded onto the face beyond.
  - Each segment stroke counts as on the face nearest its midpoint. If that face is across a seam from the point's face, the stroke is moved into the point's frame (`csStrokeInto`).
  - Hybrid's and accum's warped-footprint differences go through `mwTrayDelta`, which moves the other point into the first's frame. These are the only edits to `marble.glsl`.
- **Ground:** on the glued sphere `mwBasePaint` draws the battal or drops in 3D at the point on the sphere (`mwStoneGround3`, `mwDropsGround3`), so the ground has no seams either. `mwStoneGround`'s colour step was split out unchanged (`mwStoneColour`).
- **Grid and bake:**
  - `seamImages` makes a segment's copies across every seam of every face it reaches. `forEachReachedCell` bins them, each cell once, so the live grid's push and pop see the same cells, and `markStroke` re-bakes their tiles.
  - Texels off the net (between faces, read by filtering at a seam) walk in the nearest face's frame within 25 cm of it (`CUBE_SEAM_BAND` / `CS_BAND`), and see no strokes farther out.
  - The first version folded those texels onto a face too. Then their strokes came from two seams away, which no copy covered, and `bakecheck` failed: 42 kB over 11 levels, all in off-net tiles, located with a temporary per-tile dump.
- **Painting:** a stirrer, or the player, crossing a seam on the glued sphere doesn't end the curve. `crossSeam` moves the painter's last point (and a comb's axis) into the new face's frame.
- **Bulge** (`room.vert`):
  - The 10 cm seam fade is gone.
  - Gluing alone left hairline cracks along the seams (black pixels at the silhouette). A seam vertex is in the mesh once per face, and each copy read slightly different ink: other bake texels, other filtering.
  - Now each copy reads at points on the sphere around it, in a tangent frame fixed by its direction alone. They're mapped by `csUV`, which breaks near-ties towards the lower face, so every copy gets the same height. Checked at 5x bulge (`--opt inkbulge=0.4 --opt solo=sphere`, five views): no seam lines.
  - The height is the mean of 5 taps across the blur (centre counted twice), and the normal is the slope between the outer taps. With a single tap, a fresh tine trail (recent strokes, undone exactly per vertex) stood up as a ridge that showed as a notch at the silhouette.
- **Grid check:** the paint benchmark's check now rebuilds over the strokes plus the tails in flight. While the ink ball stirs, the live grid holds the stirrers' tails, so the old check reported FAIL even though the grid was right.

**Checks.**
- **Without the flag, output is unchanged:** hybrid, direct, `solo=sphere`, accum and TAA renders are byte-identical to the baselines from before the ink ball (`cmp`).
- **Bake:** `--opt inkball=2 --opt inkballpre=10 --opt bakecheck=1` and `inkballpre=40` both PASS (0 bytes over 13 levels).
- **Grid:**
  - With `--opt inkball=2 --opt inkballpre=40` from the top view, direct and hybrid renders with `--opt binning=0` match the binned ones byte for byte, so the grid lists every copy that can move a point.
  - Accum with the ink ball isn't repeatable even with the same flags (the stirring and the time budgets vary run to run), so it can't be compared that way.
  - Paint benchmark (`--opt inkball=2 --opt inkballpre=20 --opt solo=sphere --opt paint=1 --opt brushr=0.05`): grid check PASS. `--opt paint=1` alone also PASS.
- **Validation:** the Debug build with `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true`, `--opt inkball=2 --opt inkballpre=10 --opt frames=60`, with and without `--opt taa=1`, prints no validation messages.

**Cost** (1080p, `--size 1920x1080`, default view, `inkballpre=30`, two runs):

| | Frame median / p99 | Room median | Bake p99 |
| :- | :- | :- | :- |
| no ink ball | 1.24 / 1.36–1.41 ms | 1.20 ms | |
| stirring, no bulge | 1.43–1.45 / 8.0–8.4 ms | 1.39–1.40 ms | 6.0–6.3 ms |
| stirring and bulging | 1.60 / 7.4–8.1 ms | 1.55 ms | |

- **Baseline drift:** the no-flag row reads 1.24 ms today against 1.04 ms in the entry below, the same build path with nothing changed for it. So compare within this table.
- **Bulge:** 5 taps a vertex cost about 0.17 ms. The first glued version took 15 taps (three heights for finite differences, 0.42 ms); taking the normal from the same 5 taps cut it.
- **Bake:**
  - The p99 rose from about 4.2 ms. A stirrer's 5 cm tine reaches 0.5 m (10 r), and a face is 0.785 m, so most strokes also re-bake copies across 2–4 seams.
  - With `--opt csv`, 10 of 35 bake frames went over the 4 ms budget, up to 6.0 ms.
  - Catch-up isn't the cause: with `--opt bakecatchup=1` the bake p99 is still 6.0 ms.
  - Weighting the sphere's tiles 1.5–3x didn't help either: every tile baked here is a sphere tile, so the learned unit cost absorbs any constant. The overrun is tile-to-tile variance the stroke-count weight doesn't see. Left as is: about 8 ms is inside the 16.6 ms target.

**Open.**
- Cube corners: three faces meet there, the net has a gap, and the marbling is approximate.
- I in the window without the flag still stirs a sphere whose seams cut.
- The bake budget overruns on the glued sphere, as above.
- The window (I key, real-time crossing) wasn't run, only headless.

---

## 2026-12-04: the ink ball (a self-stirring, bulging sphere)

**What.** `--opt inkball=n`, and I in the window: the sphere stirs itself and bulges with its ink. Details are in the README under "Ink ball".
- **Stirring:**
  - n automatic painters drag a 5 cm tine around the ball on wandering paths, neighbours counter-rotating.
  - They use the player's `Painter`, so their strokes are ordinary 6 cm chained segments plus live tails, merged into `applyPaint` after the player's.
  - `cubeSphereUV()` (`Mesh.cpp`) maps a direction to the tray with the mesh's own face table.
  - A run stops after `inkballmax` segments (400). `inkballpre=s` lays s seconds of stirring at load.
- **Bulge** (`room.vert`):
  - Per vertex, the height is hybrid's ink lookup: undo the recent strokes, then read the bake, blurred over 4 vertex spacings. Luminance is capped at 0.5 and centred on 0.15.
  - Normals come from finite differences along the tangent frame.
  - The height fades to 0 within 10 cm of the net's outer seams and low on the ball.
  - The sphere has 64 segments a face only with the flag.
- **Refactor:** `mwUndo` and `mwReverseDrift` moved unchanged from `marble.glsl` to `shaders/mixwell_undo.glsl`. The vertex shader can't include `marble.glsl`, because accum's fill uses `gl_FragCoord` and writes a buffer.
- **`Params` grew** a `vec4 inkball` (400 → 416 bytes), mirrored in `params.glsl`.

**Why.** It's a showcase of the "dynamic surface" case on the sphere, for the video. The user asked for both the self-mixing and the bulging versions. It's flag-gated, so nothing measured before changes.

**Checks.**
- **Without the flag, output is unchanged:** headless renders before and after are byte-identical for hybrid, direct, `solo=sphere`, accum and TAA (`--save` PNGs compared with `cmp`).
- **Bake:** `--opt inkball=2 --opt inkballpre=10 --opt bakecheck=1` passes (0 bytes differ over 13 levels).
- **Validation:** the Debug build with `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true` and `--opt inkball=2 --opt inkballpre=10 --opt frames=60`, and again with `--opt taa=1`, prints no validation messages.
- **Tried and changed:**
  - With the bake read at one vertex spacing and no luminance cap, ink edges stepped vertex to vertex (a sawtooth silhouette), and the pale veins stood up as 5 cm spikes. Blurring over 4 spacings and capping fixed both.
  - Viewed from behind (`--opt eye=-1.6,2.3,-2.6 --opt look=-1.6,1.384,-1.2 --opt solo=sphere`), the seams show a soft crease and no cracks.

**Cost** (default view, 1920x1080, hybrid, `--opt inkballpre=30`, stirring in the timed frames; `./build/imc --headless --size 1920x1080 [--opt inkball=2 --opt inkballpre=30 [--opt inkbulge=0]]`):

| Run | Frame median / p99 | Room pass median | Bake p99 |
| :- | :- | :- | :- |
| no ink ball | 1.04 / 1.17 ms | 1.00 ms | |
| stirring, `inkbulge=0` | 1.38 / 4.17 ms | 1.32 ms | 3.9 ms |
| stirring and bulging | 1.41 / 4.24 ms | 1.36 ms | 3.8 ms |

- The bulge costs about 0.04 ms of room pass, for three undos of the recent strokes at each of 25,624 vertices.
- The rest is stirring:
  - the finer sphere
  - up to `recent` direct strokes
  - re-bakes inside the 4 ms budget

**Not checked.** The window itself (I key, real-time stirring) wasn't launched here; its path is the same `applyPaint` / `stirInk` as the headless frames.

**Open.**
- The colour on the sphere still shows hybrid's magnified-bake stair-steps at close range. `--opt method=accum` or `select` is sharper there.
- The bulge's 0.15 mean is tuned to the sphere's night palette, so the drops ground or another palette shifts the ball's average size slightly.

---

## 2026-12-04: the 2026-12-01 eval re-run, written up; README brought up to date

**What.**
- **The re-run:** walk, scaling, quality, motion, converge and ablate were re-run on 2026-12-01 between 14:39 and 14:55, after `4d65bba`. Their CSVs sat uncommitted and unlogged; this entry writes them up.
  - The exact command wasn't recorded. The CSVs match `evaluate.py walk scaling quality motion converge ablate`.
  - `res1440` and `repeat` were not re-run (their CSVs are from 2026-11-30). `topology` has never been run.
- **Figures:** redrawn from these CSVs with `evaluate.py plots` (CSV only, 3 s).
- **README:**
  - Status headline numbers updated, and the accum cost line.
  - The M key row now includes accum.
  - The reproduce command includes `topology`.
  - The minor `evaluate.py` options are listed.

**Why.** The atlas packing, design scale 3 and the accum fixes (level gap, warped-footprint cells, R2 samples) all landed on 2026-12-01 and change the numbers.

**What moved and why.**
- **back1000 quality is unchanged** (PSNR and FLIP identical to the decimal). Its strokes come from a file on the drops ground, which `designscale` doesn't touch. This confirms the atlas repacking changed nothing in the image.
- **The gallery is now design scale 3,** so its fine detail is broader and every method gains about 2.5–3 dB. It's a different scene from the k = 1 gallery, not a better method.

  | gallery, quality at walk keyframes | PSNR mean / min (dB) | FLIP | before (k = 1) |
  | :- | :- | :- | :- |
  | direct 4 spp | 27.7 / 25.5 | 0.037 | 24.4 / 22.6 |
  | baked | 27.4 / 24.5 | 0.047 | 25.1 / 22.5 |
  | hybrid | 28.8 / 24.4 | 0.043 | 26.3 / 22.4 |
  | select | 30.3 / 29.2 | 0.035 | 27.7 / 26.8 |

- **Accum held still (720p, 256 frames)** gains from the level fix and warped-footprint cells:

  | View | accum PSNR / FLIP | before | TAA PSNR / FLIP | FLIP lower than TAA |
  | :- | :- | :- | :- | :- |
  | gallery back wall | 32.6 / 0.026 | 30.1 / 0.041 | 26.6 / 0.081 | 68% |
  | gallery left wall | 33.6 / 0.025 | 26.4 / 0.059 | 27.6 / 0.085 | 71% |
  | back1000 back wall | 29.0 / 0.053 | 29.1 / 0.053 | 29.2 / 0.095 | 44% |
  | back1000 left wall | 42.2 / 0.012 | 35.7 / 0.024 | 39.7 / 0.021 | 43% |

  - Converged flicker is 0.001–0.002 levels a pixel (was 0.0002–0.0003), against TAA's 0.8–1.1.
  - Refined cells (`accumrefine`) add at most 0.2 dB, and cost 4.5 ms of room pass against about 1 ms. They stay off.
- **Accum while walking** now gains more over hybrid: +1.0 dB on the gallery (29.2 vs 28.2) and +0.8 on back1000 (34.3 vs 33.5), against +0.4 / +0.3 before. Its FLIP is 73% / 62% lower than TAA's.
- **Accum costs more.** On the 1080p walk its frame median is 2.9 ms on both scenes (was 1.4 / 1.2), and its p99 is 5.2 / 7.1 ms still (was 4.1 / 6.1) and 5.7 / 10.3 ms painting (was 4.2 / 8.9).
  - It's now active on more pixels (the level gap) and takes two extra undos a pixel for the warped footprint.
  - Which of the two dominates wasn't isolated.
  - It still meets the stretch targets (8.3 ms still, 11 ms painting).
- **Hybrid and scaling** are unchanged within noise.
  - Walk p99 is 1.75 / 1.61 ms still and 3.22 / 5.62 ms painting.
  - With 1,000 vs 10 strokes, hybrid's median ratio is 1.00x and direct's is 33.8x.
- **Binning on the gallery** now saves 2.5x on the median (16.1 vs 40.7 ms unbinned; was 7.7x). At k = 3 the gallery has 526 larger strokes instead of 1,647 small ones, so each cell lists a larger share of them. back1000 is unchanged at 1.8x.
- **Bake catch-up shows in the 2 ms budget ablation:**

  | | Before | Now |
  | :- | :- | :- |
  | Most strokes waiting direct | 176 | 57 |
  | p95 frames to reach the bake | 186 | 42 |
  | Frame p99 | 5.0 ms | 7.5 ms |

**Success criteria** (1080p unless stated):
- **Met:**
  - Walk p99 (stretch).
  - Painting p99 (stretch).
  - 1,000 vs 10 strokes (stretch).
  - FLIP vs TAA (stretch, every case ≥ 43% lower).
  - Stroke → sharp: hybrid's bake latency is a median of 5–7 frames, and the stroke is drawn direct at once.
- **PSNR ≥ 30 dB is still only partly met.**
  - Hybrid scores 34.1 dB on back1000 and 28.8 on the gallery.
  - Select is the only method past 30 on the gallery (30.3), but it costs 318 ms p99 at back1000 close-ups.
  - Held still, accum passes 30 everywhere except the back1000 back wall (29.0).

**Open.**
- `res1440`, `repeat` and `topology` (GPU, long; not run).
- The Intel Arc numbers.

---

## 2026-12-04: Mixwell-to-3D summary (docs only)

**What.** `docs/MIXWELL_3D.md` gathers in one place what we had to add to Mixwell's single flat canvas so that it works on a 3D room. It covers the trays and their mappings, surface ids, picking and seams, the pixel footprint, the cost machinery (grid, bake, hybrid/select, budget), the warped-footprint bake read, the tray-space accum, the grounds, the step parameter, the shading and the Python check, and it ends with what is still unhandled.

**Why.** These points were scattered across the README and this log, and the report's method section needs them as one list. No code changed and no numbers are new. Every figure is quoted from the README.

---

## 2026-12-01: solo surfaces and the topology suite, accum fix, raised ink

**Why.**
- The proposal's topology ablation (flat / curved / sphere) had never been measured on its own: the walk mixes every surface in one frame.
- For presentation, the ink should look like it has some body. Real geometry deformation was ruled out: Mixwell is a 2D surface flow, and every part of the pipeline is keyed to the undeformed trays.

**Solo** (`--opt solo=floor|back|left|curved|sphere|pedestal|pillar`).
- The other surfaces' triangles are made degenerate before upload, so they're never drawn or picked, and every surface keeps its id, index range and atlas region.
- Only the solo surface's strokes are kept, and the camera frames it from 1–2.5 m.
- AO is off by default in solo, since the room it would come from isn't there.
- Coverage of the frame at 720p: walls 99–100%, floor 84%, sphere 34%, pillar 30%, pedestal 19%.

**Topology suite** (`evaluate.py topology`, `topology.csv`, `docs/figures/topology.png`).
- Per surface, all with the `feather` recipe, and per method:
  - PSNR / FLIP after 64 frames held, against 256 spp;
  - room pass per covered megapixel;
  - frame p99 while painting.
- Smoke-tested on the sphere (6 s). The full run is pending, with the other suites.

**Accum bug found by the topology suite, and fixed.**
- **Symptom:** on the sphere close-up (`feather`, 64 frames held), accum scored **24.8 dB**, below hybrid (29.0) and 4-spp direct (28.1). Its edges were sharp but wrong.
- **What it wasn't:**
  - not a shift: the best alignment to the truth was (0, 0);
  - not sample noise: stratifying the samples changed nothing;
  - not cell size: `accumbias` ±1 gave 24.7 / 25.7 dB.
- **What it was:** with `recent=0` accum scored 28.1. Accum sized its cells from the pixel's footprint *on screen* but read them where the pixel lands *after the recent strokes are undone*. The feather recipe's last strokes are rakes, which compress the paint into fine lines, so the warped footprint was far larger than the cells, and the cells aliased. Hybrid already uses the warped footprint for its bake lookup.
- **Fix:** accum undoes the recent strokes at the pixel and at its two neighbours (as hybrid does at 1 spp) and sizes the cells to that warped footprint.
- **Result:** sphere **24.8 → 31.4 dB** (FLIP 0.037 → 0.026), now above hybrid and direct.
- **Stratified fill (kept):** a cell's n-th sample takes the n-th R2 point with a per-cell random offset. The sphere is unchanged (±0.05 dB); the gallery left wall close-up (design scale 3, 256 frames) goes 33.3 → 33.6 dB.
- **Every accum number before this changes wherever recent strokes warp the view.** Re-run converge and motion with the other suites.

**Raised ink** (studio shading only; `--opt relief=mm`, default 2; `--opt gloss=g`, default 0.25).
- **What:** the height is proportional to the ink's luminance. The normal is bumped from the surface gradient (Mikkelsen 2010) with fine screen-space derivatives, and a soft Blinn glint of the key light makes it read. AO uses the geometric normal.
- **Result:** inks are flat, so the relief shows as a thin embossed rim on ink edges, clearest at close range, and fades with distance by itself.
- **Cost:** default view room pass 0.497 → 0.501 ms.
- **Rejected:** coarse derivatives stair-stepped the edges, and diffuse light alone didn't show the relief, hence the glint.

**Checks.** Debug, sync validation clean on:
- solo sphere + accum + paint;
- solo curved + walk;
- accum + walk + paint (full room).

Bakecheck `PASS`; the stroke grid matches a rebuild.

---

## 2026-12-01: comb brush, time-lapse, studio look (AO + lighting)

**Why.** For presentation: painting that reads as marbling, an opening shot that shows how a design is made, and less flat shading. Each was to be dropped if it cost too much.

**Comb brush** (R presets, `--opt tines=n`, `tineshare=s`).
- **What:** a rigid comb. The tines sit across the brush ring on an axis at right angles to the curve's first segment, and the comb translates without turning, so each tine is an exact chain. A step's tines go into the list one after another. Live tails became a list (one a tine), popped newest first. Undo uses recorded curve starts, because tines are interleaved.
- **First try (24 cm comb, tine radius 0.3 of the gap) barely showed.**
  - On the Lissajous path the comb changed 5.9K pixels, against 13.2K for one 12 cm tine.
  - On a straight pull (new `--opt paintpath=line`), the stroke overlay showed five correct tine paths, but they only nudged the cells.
  - A Mixwell tine is a cylinder in Stokes-like flow. Ink beside it moves aside and comes back, and only a band about its radius wide is dragged along.
- **Tuning** on the straight pull over the gallery back wall:

  | Width | Tines | Tine radius / gap | Frame p99 | Visible |
  | :- | :- | :- | :- | :- |
  | 24 cm | 5 | 0.3 | 1.35 ms | barely |
  | 24 cm | 5 | 0.5 | 1.71 ms | slightly |
  | 50 cm | 5 | 0.3 | 2.08 ms | a band |
  | 50 cm | 5 | 0.5 | 3.72 ms | a clear combed band |
  | 50 cm | 9 | 0.5 | 2.35 ms | clear, finer |
  | 80 cm | 7 | 0.5 | 4.98 ms | broad |

- **Kept:** tine radius 0.5 of the gap. R cycles presets: one tine (12 cm radius), a 5-tine rake and a 9-tine comb (both 50 cm wide).
- **Checks:** the in-place stroke grid matches a full rebuild for 1, 5 and 9 tines; sync validation is clean.

**Time-lapse** (T in the window, `--opt timelapse=1` / `timelapseend=f` headless).
- **What:** the room's strokes are removed and laid down again through the painting path, drawn direct, with the method restored at the end. The surfaces are interleaved by each stroke's share of its own surface's list. Strokes on different surfaces commute, so the image is unchanged.
- **Check:** in `direct`, the replay's final frame is byte-identical to a normal start (`cmp`). In hybrid it is 39 dB, because the replay ends with all 526 strokes baked instead of 8 left direct.
- **Cost** (720p):
  - room pass 1.4 → 5.9 ms as the strokes return;
  - one 23 ms bake frame at the start (the bare-ground atlas);
  - one 122 ms bake frame at the end. The rakes reach every tile, which is more than staging holds, so the bake can't be budgeted; the image is already final then.

**Studio look** (`--opt shading=studio`, default; `shaders/look.glsl`).
- **What:**
  - warm key, cool fill, and sky / floor-bounce ambient;
  - ambient occlusion from the room's SDF (floor, two walls, the curved wall's circle, pillar, pedestal, sphere; 5 taps along the normal, 0.1–0.5 m);
  - an ACES-fit tone curve and a vignette.
- **Cost:** room pass 0.446 → 0.497 ms on the default view, 0.333 → 0.390 ms at walk t = 0.3 (720p).
- **Shading kept out of the measurements:** `shading=plain` keeps the old shading. `evaluate.py` now passes it on every run, and `compare_view.py` documents it. Quality scores stay about the marbling, and the cached 256-spp truths stay valid.
- **Option name:** `--opt look=` was already the camera's look-at, so the option is `shading`.

**Evaluation housekeeping.**
- `evaluate.py` passes the gallery's `designscale=3` explicitly.
- Gallery truths are cached under `q_gallery_ds3_*`, so the ones made with the fine design (k = 1) are never reused.

**All kept.** Nothing cost enough to drop: the comb costs at most a few ms of bake while painting (inside the budget), the look 0.05 ms, and the time-lapse only while it runs.

---

## 2026-12-01: bolder design, bigger brush, brush ring

**Why.** Painting was hard to see. A 3 cm brush dragged through the gallery's fine, dense pattern looked like more of the same pattern.

| Brush | Pixels changed | What showed |
| :- | :- | :- |
| 3 cm | 4.4K of 921K | nothing visible |
| 8 cm | 8.5K | a faint swirl |
| 15 cm | 15.9K | a swirl, but camouflaged |

(Painting a 3.6 m Lissajous on the back wall with `--opt paint=1 --opt brushr=r`.)

**What.**
- **`--opt designscale=k` (default 3):**
  - every length in the recipes is multiplied by k: rake pitch and radius, comb gap and tine radius, swirl size and spacing;
  - the stone ground is drawn k times larger: the shader evaluates it at p / k, passed in the stroke header's spare word;
  - the sphere's swirls keep their size (the face fixes it), with wider drags and fewer turns.
  - The gallery goes from 1,647 to 526 strokes.
  - Default view room pass: direct 7.2 → 6.7 ms, hybrid unchanged at 0.44 ms, baked 0.08 → 0.05 ms.
- **Brush:** the window starts at 12 cm. Headless runs keep 3 cm, so every paint benchmark stays comparable. `--opt brushr` overrides both.
- **Brush ring:** in the window, the ring around the crosshair is drawn at the brush's radius and is always on. F3 still adds the drag line and stroke lines. Headless renders don't draw it.
- **Python reference:** `--ground-scale k` in `mixwell_ref.py` and `compare_view.py` (default 3).

**Checks.**
- With design scale 3, a 12 cm cut on the back wall reads as a clear swirl.
- GPU vs Python, stone ground alone, 1 spp: 44.5 dB at k = 3, 41.1 dB at k = 1. Commands:
  ```sh
  ./build/imc --headless --opt props=0 --knob 1 --opt strokes=empty.txt --opt ground=stone --save gpu_k1.png
  reference/compare_view.py --strokes empty.txt --ground stone --ss 1 gpu_k1.png
  ```
- Debug: bakecheck `PASS`, and sync validation clean on accum + walk + paint.

**Effect on earlier numbers.**
- Every **gallery**-scene number in this log was measured at k = 1. `--opt designscale=1` reproduces them.
- The back1000 / back10 / back100 scenes use the drops ground and no design, so they are unaffected.

---

## 2026-12-01: atlas packing, bake catch-up, accum level fix (refinement tried, not kept), painting crash

**Painting crash (fixed).**
- Pressing any key while painting (WASD to walk, or `[` / `]`) made the app quit at the next segment with `pushLiveGrid: strokes must be added newest last`.
- Cause: `onKey` marked the live tail as gone after every key, but only a full re-upload removes it from the stroke grid. The next segment was then pushed at the tail's index, which was still in the grid's lists.
- Fix: `uploadStrokes` itself forgets the tail, so nothing else does.
- Not testable headless, because the paint benchmark presses no keys. The reasoning is in the code comment.

**Atlas packing.**
- **What:** skyline packing in place of shelf packing. It tries every atlas width on the 64-texel grid and four orders (tallest, widest, largest and longest side first), and the smallest atlas wins.
- **Results:**

  | Room | Before | After |
  | :- | :- | :- |
  | default | 7808 x 4480, 62% used, 178 MB with mips | 3392 x 7040, **91%**, **121 MB** |
  | `props=0` | 56% | 88%, 112 MB |

  The start-up line now prints the share used.
- **Checks:**
  - Bakecheck `PASS` (Release and Debug).
  - The default view against the old layout: 97% of pixels identical, 59 dB, with differences only at pattern edges. The cause is float rounding, because normalised atlas coordinates change with the atlas size.

**Bake catch-up** (`--opt bakecatchup=X`, default 4).
- **What:** past 4 x `recent` strokes waiting behind a batch, each further `recent` strokes adds one more budget, up to X times.
- **Results:** painting over back-1000 in hybrid (`--opt paint=1`, 720p):

  | Budget | Catch-up | Most strokes direct | Painted strokes baked by the end | Latency median / max | Frame p99 |
  | :- | :- | :- | :- | :- | :- |
  | 2 ms | off | 93 | 1 | 205 / 205 frames | 4.4 ms |
  | 2 ms | on (reached 3.4x) | **51** | **82** | **36 / 110** | 6.2 ms |
  | 4 ms (default) | off | 31 | 82 | 25 / 67 | 5.2 ms |
  | 4 ms (default) | on | 31 | 82 | 25 / 66 | 5.2 ms |

  The default never reaches the threshold, so earlier painting numbers still hold.
- **Command:** `./build/imc --headless --opt strokes=report/eval/work/back_1000.txt --opt method=hybrid --opt paint=1 --opt bakems=2 --opt bakecatchup=4`

**Accum: progressive refinement, tried.**
- **Plan (from the last entry):** a cell that reaches the cap passes further samples to the half-size cell under the same point, and a finer cell's estimate starts from the coarser one (`--opt accumrefine=1`, `accumrefineprior=w`).
- **Result:** no gain. On the gallery left wall (whole-image PSNR) it stayed at about 26.3 dB from 512 to 4096 frames, below no refinement (26.4).
- **Finding:** per-row PSNR bands showed what the half-pixel cells had really won on 2026-11-30:

  | Band of the view | Pixel cells | Refined | Half-pixel cells |
  | :- | :- | :- | :- |
  | wall (rows 0–450) | **30.0–30.8 dB** | 27.6–29.5 | 28.7–30.6 |
  | floor (rows 450–720) | 22.8–24.5 | 22.8–24.3 | **30.9–31.6** |

  - Where a pixel was 0.7–1 bake texel, rounding picked texel-sized cells, and `acLevel` then switched accum off. The floor there showed the magnified bake.
  - Half-pixel cells happened to stay below a texel, so they kept accumulating. That was their whole gain.
  - On the wall, finer cells are slightly *worse*: one sample a pixel, read from cells finer than a pixel, aliases against the box-filtered reference.
  - So the conclusion of 2026-11-30 ("half-pixel cells are sharper where samples are cheap") was wrong.

**Accum: level fix (kept).**
- **What:** accum applies wherever a pixel is smaller than a bake texel, and cells clamp to the finest level below a texel.
- **Results:** 256 frames held still, 720p, whole-image PSNR against the cached 256-spp truth (the suite's masked numbers will differ slightly):

  | View | Before | After | Room pass |
  | :- | :- | :- | :- |
  | gallery back wall | 30.1 dB | 30.1 dB | 1.1 ms |
  | gallery left wall | 26.4 | **30.8** | 1.3 ms |
  | back1000 back wall | 29.1 | 29.0 | 4.0 ms |
  | back1000 left wall | 35.7 | **41.9** | 0.7 ms |

  - The left walls now beat both half-pixel cells (28.8 / 40.3) and TAA without the clamp (26.8 / 39.8).
  - With the fix, refinement adds 0.2 dB at 2048 frames, but keeps the room pass at 4–5 ms. It stays as an option, off by default. The converge suite now runs it as "accum, refined".

**Checks.**
- Debug build: bakecheck `PASS`.
- Sync validation clean for:
  - accum + refine + walk + paint;
  - hybrid painting with catch-up at 2 ms.

**Not yet re-run:** the evaluation suites. Every bake-reading number shifts slightly with the new atlas (float rounding), and accum's numbers change on views with floor. The tables above are quick checks. The official numbers come from the next `evaluate.py` run.

---

## 2026-11-30: deliverable docs, PR, brush size, variance, 1440p, cell-size experiment

**What.**
- **Deliverable docs:**
  - `docs/AI_USE.md`: the course's AI-use log, with every correction made to AI-written code.
  - `external/mixwell-LICENSE.txt`: the full MIT text for the Mixwell code.
  - README: current status, a "Reproducing the results" section (build, datasets, evaluation, another GPU), hardware and toolchain, and a licences, assets and ethics statement.
- **PR [#8](https://github.com/AsherS61/Infinite-Marbled-Castle/pull/8)** from `skeleton` into `main`.
- **Brush size:** `[` / `]` in the window (x1.25, 0.5–25 cm) and `--opt brushr=m`. The default stays 3 cm, so the paint benchmarks stay comparable.
- **Runner:**
  - `--tag name`, so another GPU's results go to their own folders.
  - The GPU name in every CSV row.
  - New suites: `repeat` (run-to-run spread) and `res1440`.
  - A half-pixel-cell accum variant in `converge`.

**Checks.**
- A fresh clone of `skeleton` from GitHub builds and runs with `make imc ARGS="--headless ..."` in 14 s, including the pinned stb download.
- The README's Debug commands, run as written in that clone: bakecheck `PASS`, sync validation clean on accum + walk + painting.

**Results** (`.venv/bin/python reference/evaluate.py converge repeat res1440 plots`):

*Run-to-run spread* (`repeat_summary.csv`; the still walk at 1080p, 5 runs each, mean ± std):

| Scene | Run | Frame median | Frame p99 |
| :- | :- | :- | :- |
| gallery | hybrid | 0.88 ± 0.00 ms | 1.50 ± 0.03 ms |
| gallery | accum | 1.42 ± 0.02 | 4.14 ± 0.08 |
| gallery | taa | 4.62 ± 0.03 | 12.16 ± 0.05 |
| gallery | direct | 16.8 ± 0.4 | 47.7 ± 1.2 |
| back1000 | hybrid | 0.82 ± 0.01 | 1.57 ± 0.02 |
| back1000 | accum | 1.17 ± 0.01 | 6.17 ± 0.16 |
| back1000 | taa | 16.6 ± 0.04 | 69.2 ± 0.1 |
| back1000 | direct | 70.6 ± 0.4 | 314 ± 2.5 |

- p99 varies by at most 2.6% between runs for every method except baked. Baked varies 13–14%, but its whole frame is about 0.4 ms. The single-run tables in this log can be read to about ±3%.

*1440p, the still walk at 2560x1440* (`res1440.csv`; frame median / p99, criterion: median ≤ 25 ms, stretch 16.6):

| Run | gallery | back1000 |
| :- | :- | :- |
| baked | 0.21 / 0.39 ms | 0.23 / 0.39 ms |
| hybrid | 1.42 / 2.61 | 1.34 / 2.70 |
| accum | 3.15 / 7.58 | 3.04 / 11.0 (3 frames over 16.6) |
| taa | 8.2 / 21.2 | 27.6 / 117 |
| select | 16.8 / 84.9 | 32.7 / 540 |
| direct | 30.9 / 86.9 | 120 / 542 |

- Hybrid and accum meet the 1440p stretch target by a wide margin. Direct, select and TAA do not on back1000.

*Cell size: accum with half-pixel cells* (`--opt accumbias=-1`, `converge.csv`; PSNR / FLIP after 256 frames held still):

| View | accum (default) | accum, half-pixel cells | TAA, no clamp |
| :- | :- | :- | :- |
| gallery back wall | **30.1 dB / 0.041**, 1.1 ms | 24.7 / 0.077, 4.4 ms | 26.8 / 0.121 |
| gallery left wall | 26.4 / 0.059, 0.8 ms | **28.8 / 0.049**, 3.4 ms | 26.8 / 0.134 |
| back1000 back wall | **29.1 / 0.053**, 4.0 ms | 27.6 / 0.064, 4.0 ms | 30.6 / 0.094, 29 ms |
| back1000 left wall | 35.7 / 0.024, 0.4 ms | **40.3 / 0.016**, 3.1 ms | 39.8 / 0.021 |

- **Half-pixel cells are sharper where they converge, but they need four times the samples.**
  - Where few strokes are in reach, so each sample is cheap (the left walls), they converge within the 4 ms budget and beat both default accum and TAA. On back1000 the left wall reaches 40.3 dB, against TAA's 39.8.
  - Where samples are expensive (the dense back walls), the budget-limited fill can't fill four times the cells in 256 frames, so they end up worse.
- **Decision:** keep whole-pixel cells as the default.
- **Next step this points to:** refine progressively, starting coarse and moving to finer cells once a cell has converged. That would get the left-wall gain without the back-wall loss.

**Success criteria, updated:**
- **1440p median:** now met for hybrid and accum (≤ 3.2 ms, stretch 16.6).
- **Run-to-run spread:** measured.
- **Still unmeasured:** only the Intel Arc numbers. The commands are in the README, under "Another GPU".

---

## 2026-11-30: one working branch

**Why.** Engine and Mixwell work had run on two branches (`skeleton`, and `mixwell` in a
`../mixwell` worktree). Recent work changed both sides at once (`marble.glsl`, `Params`,
storage bindings), so keeping them apart only meant merges.

**What.**
- **Before retiring it, checked:** every commit on `mixwell` and `origin/mixwell` was already in `skeleton` (last `e1651e4`), and the worktree had no uncommitted changes or stashes.
- **Removed:** the worktree and the local `mixwell` branch.
- **Now:** `skeleton` is the only working branch.
- **History:** the merged commits keep their authorship, so roles stay traceable from the history.
- **Remote:** `origin/mixwell` still exists on GitHub. Deleting it needs a push, so it is the user's call.

---

## 2026-11-30: surface cache (accum) and the 1 spp + TAA baseline

**Why.** The evaluation's two failure cases were both at close range:
- the bake is magnified (hybrid min 22–27 dB);
- select fixes that only by paying for direct (p99 308 ms).

The proposal's design step 5 (accumulation in surface space, not screen space) and its
"FLIP vs 1 spp + TAA" criterion needed both a method and a baseline.

**What.**
- **`accum` method** (`shaders/accum.glsl`, `mwAccum` in `marble.glsl`). It is the hybrid, plus a cache of the *baked* strokes' marbling at finer than the bake, used only where a pixel is smaller than a bake texel.
  - **Cells:** hashed by (surface, level, cell), in 4 x 4 blocks of adjacent slots. A cell's edge is the pixel footprint rounded to a power of two from 0.25 mm. A cell holds the sum and count of exact samples at random points inside it.
  - **Display:** a count-weighted bilinear read, with the bake as a 2-sample prior. Recent strokes stay exact.
  - **Invalidation:** per-tile epochs, bumped on the CPU where the atlas changes (and at neighbouring tiles).
  - **Fill rate:** steered each frame from the room pass's GPU time towards `--opt accumms` (4 ms).
  - **Engine:** a 128 MB device-local table, `fragmentStoresAndAtomics`, `early_fragment_tests` in the room shader, and a barrier between frames.
- **TAA baseline** (`--opt taa=1`, `shaders/taa.frag`): jittered scene textures (colour and world position), history fetched along the unjittered motion, 3 x 3 min/max clamp (`--opt taaclamp=0` turns it off), blend 0.1, then a present pass.
- **Runner:** `motion` suite (quality at each keyframe after walking there) and `converge` suite (quality over frames held still, plus flicker); `--opt walkend=t`; accum and taa in every suite.
- **Bugs found along the way, before the numbers were kept:**
  - TAA first resampled history at the reprojected *jittered* position, which drifts and blurs (no clamp: 20.7 dB, worse than raw 1 spp). The fix is motion vectors between unjittered cameras.
  - Accum's fill pixels were chosen one by one. A GPU wave runs as long as its slowest lane, so it cost as much as filling them all: 24 ms on the back-1000 close-up. Choosing per 8 x 8 block brought it to 9.9 ms, and time steering to about 4 ms.
  - The fill-rate controller first read the room timing after `resetPassTimer` had cleared it, so it never adapted.

**Results** (`.venv/bin/python reference/evaluate.py walk motion converge plots`. Walk at 1080p, quality at 720p against 256 spp. "Frames held still" come after about 7 start-up frames).

*Walk, frame time at 1080p* (`walk.csv`; median / p99 / max):

| Scene | Run | Still | Painting |
| :- | :- | :- | :- |
| gallery | hybrid | 0.89 / 1.6 / 1.7 ms | 0.86 / 3.1 / 3.8 ms |
| gallery | accum | 1.4 / 4.1 / 4.4 | 1.4 / 4.2 / 4.6 |
| gallery | taa (1 spp) | 4.4 / 11.5 / 11.6 | 4.9 / 12.2 / 12.2 |
| back1000 | hybrid | 0.84 / 1.6 / 1.7 | 0.69 / 5.5 / 16.1 |
| back1000 | accum | 1.2 / 6.1 / 16.9 | 2.3 / 8.9 / 21.5 |
| back1000 | taa (1 spp) | 16.5 / 69 / 70 | 17.0 / 69 / 71 |

Accum's frames over 16.6 ms: 1 still and 2 painting, out of 600.

*Held still at a close-up* (`converge.csv`, `docs/figures/converge_*.png`; PSNR dB / FLIP):

| Scene, view | Run | 1 frame | 16 | 64 | 256 | Room pass at 256 | Flicker |
| :- | :- | :- | :- | :- | :- | :- | :- |
| gallery, back wall 1.4 m | accum | 22.9 / 0.092 | 24.5 / 0.076 | 28.9 / 0.047 | **30.1 / 0.041** | 1.1 ms | 0.000 |
| | taa | 23.2 / 0.121 | 24.3 / 0.134 | 24.3 / 0.135 | 24.3 / 0.136 | 0.85 ms | 1.47 |
| | taa, no clamp | 24.0 / 0.102 | 26.7 / 0.117 | 26.5 / 0.119 | 26.8 / 0.121 | 0.85 ms | 1.33 |
| gallery, left wall 1.4 m | accum | 23.2 / 0.094 | 24.2 / 0.083 | 26.1 / 0.063 | 26.4 / **0.059** | 0.83 ms | 0.000 |
| | taa | 23.5 / 0.130 | 24.7 / 0.144 | 24.7 / 0.145 | 24.8 / 0.146 | 1.1 ms | 1.46 |
| | taa, no clamp | | | | 26.8 / 0.134 | | |
| back1000, back wall 1.4 m | accum | 26.9 / 0.068 | 27.1 / 0.066 | 27.6 / 0.062 | 29.1 / 0.053 | 4.0 ms | 0.20 |
| | taa | 27.1 / 0.084 | 29.2 / 0.093 | 29.0 / 0.095 | 29.2 / 0.095 | 31 ms | 1.10 |

Flicker is the mean absolute change of an 8-bit pixel from frame 256 to frame 257. Hybrid on
the gallery back wall is 22.4 dB, and direct at 4 spp is 25.5 dB.

*While walking* (`motion_summary.csv`, `docs/figures/motion.png`; mean over the 6 keyframes
reached by walking, PSNR mean (min) / FLIP / 720p frame median):

| Run | gallery | back1000 |
| :- | :- | :- |
| hybrid | 25.7 (22.4) / 0.068 / 0.40 ms | 33.5 (26.5) / 0.040 / 0.47 ms |
| accum | 26.1 (23.5) / 0.063 / 0.56 ms | 33.8 (27.0) / 0.039 / 0.53 ms |
| select | 27.3 (26.8) / 0.054 / 1.5 ms | 35.5 (31.9) / 0.033 / 0.65 ms (direct up close) |
| taa | 20.6 (19.5) / 0.236 / 1.8 ms | 28.2 (25.9) / 0.098 / 10.5 ms |

**Reading.**
- **Held still, accum is the best cheap method at close range.** On the gallery back wall it gains 7.7 dB over hybrid and beats 4-spp direct by 4.6 dB, at about 1 ms. Converged it doesn't flicker (0.000), while TAA changes by 1.1–1.5 levels a pixel every frame.
- **Against the proposal's "FLIP vs 1 spp + TAA, 20% lower (stretch 40%)":**

  | Comparison | FLIP | Lower by |
  | :- | :- | :- |
  | gallery back wall, 256 frames | 0.041 vs 0.136 | 70% |
  | gallery left wall | 0.059 vs 0.146 | 60% |
  | back1000 back wall | 0.053 vs 0.095 | 44% |
  | while walking, gallery | 0.063 vs 0.236 | 73% |
  | while walking, back1000 | 0.039 vs 0.098 | 60% |

  Every case meets the stretch target.
- **TAA's clamp is the classic trade-off on detail this fine.** It stops accumulation at about 24 dB. Without the clamp it reaches about 26.8 dB when still, but it would ghost in motion.
- **Limits, honestly:**
  - *While walking at the walk's speed, accum gains little over hybrid* (+0.4 / +0.3 dB). A close-up is in view for fewer frames than it takes to converge, and the 4 ms budget slows convergence where the strokes are dense: back1000 reaches 29.1 dB at 256 frames, against 34.6 dB unbudgeted in the earlier run, which cost 24 ms a frame.
  - *On the gallery left wall accum plateaus at 26.4 dB,* just under unclamped TAA's 26.8. Cells of about one pixel, read bilinearly, blur slightly. `--opt accumbias=-1` (half-pixel cells) is the next experiment.
  - *Select still wins on PSNR while walking,* but pays direct's cost up close (p99 307 ms on back1000).
- **Validation:** sync validation is clean for accum and TAA (still, walking and painting). The bakecheck passes with both on. The hybrid render is byte-identical to before (room shader split, early depth test).

**Open.**
- The cell-size bias experiment.
- Prefetching cells for the walk direction, or a larger budget while the camera is slow.
- Cylinder seam and atlas packing, as before.
- The 1440p median.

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
