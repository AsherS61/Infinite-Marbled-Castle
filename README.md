# Infinite Marbled Castle

Real-time Mixwell marbling painted onto 3D surfaces in Vulkan, for the 2110479 Computer Graphics term project (Chula, 2026). Walk up to a marbled wall and comb through it, or pull and mix two floating balls of ink.

Research anchor: *Mixwell: Sharp 2D Fluid Brushes for Progressive Physics-Based Mixing* (James & James, SIGGRAPH 2026, TOG 45(4)).

**Status** (2026-12-06; [docs/LOG.md](docs/LOG.md) has every step and its measurements):
- **Two scenes:** the **walls** (a floor and three marbled walls, flat and curved, first-person) and the **balls** (two ink balls floating in a dark studio, which you paint, pull into shape, stir and mix). N swaps them.
- **Five ways to draw the marbling:** `direct` (every stroke per pixel), `baked` (a mipmapped atlas), `hybrid` (old strokes baked, new ones direct; the default), `select` (direct where the bake would be magnified) and `accum` (hybrid plus a surface cache that sharpens close-ups over frames). Plus a "1 sample + TAA" baseline.
- **Evaluation:** a scripted walk and a runner (`reference/evaluate.py`) for timing, scaling, quality (PSNR / FLIP against 256 spp and a Python reference), motion, convergence and ablations. It runs in the **room** scene, the walls and balls together, as everything was measured.
- **Headline results** (RX 6650 XT, 1080p):
  - Hybrid walk p99 is 1.6–1.8 ms, 3.2–5.6 ms while painting, and the same with 10 or 1,000 strokes (1.00x).
  - At close-ups held still (720p, 256 frames), accum reaches 32.6 dB with FLIP 0.026, against TAA's 26.6 dB and 0.081.
  - Mixing the two balls (J): GPU frame 10.0–10.4 ms median, 17.4–17.9 ms p99.
  - From the 2026-12-01 re-run of walk, scaling, quality, motion, converge and ablate (mixing: 2026-12-05). `res1440` and `repeat` are from 2026-11-30, and `topology` hasn't been run yet.

## Quick start

```sh
make imc                       # configure + build (Release) + run: opens the walls
make imc TYPE=Debug            # Debug build: Vulkan validation layers on
make imc ARGS="--opt scene=balls"
./build/imc --headless --save report/room.png      # no window: time 240 frames, print the table, save a PNG
```

- **Windows:** `make.bat imc [args]`.
- **Dependencies:** Vulkan SDK (1.3+), glfw3, glm, and glslc or glslangValidator. CMake downloads the two stb headers into `external/stb` at a pinned commit and checks their SHA-256.
- **Validation:** Debug builds turn on `VK_LAYER_KHRONOS_validation` (Arch: `vulkan-validation-layers`). For synchronization validation as well, run with `VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true`.
- Flags are `--opt name=value`, plus the few plain ones in [Headless runs](#headless-runs-and-the-evaluation). Shaders hot-reload on save: edit anything in `shaders/` while the window is open.

## The scenes

| Scene | What's in it | Camera | How to get it |
| :- | :- | :- | :- |
| **walls** | the floor (plain stone) and three marbled walls: back, left, curved | first-person | the default; N from the balls |
| **balls** | two ink balls floating in a dark studio void, held by nothing, bulging with their ink | orbit about the point between them | N from the walls; `--opt scene=balls`; the default with `inkball`, `mixballs`, `pulledge` or `pulls` |
| **room** | everything together: the walls, the balls on pedestals, a pillar | first-person | `--opt scene=room`; the default with a stroke file, `props=0`, `solo`, `balls=1` or `seams=cut` |

Every scene has the whole room's mesh and draws and picks only its own surfaces, so N swaps walls and balls live: each keeps its strokes and its own view, a curve in progress ends, and the ink ball and the mixer stop in the walls. From the room, N goes to the balls. The room is where the evaluation runs (`evaluate.py` gets it through its stroke files and `seams=cut`); add `--opt scene=room` to reproduce an earlier room-wide number without those.

### Controls in both scenes

| Key | Action |
| :- | :- |
| N | swap the walls and the balls |
| Left button held on a surface | paint live: a curve follows the brush, one 3 cm segment at a time (see [Live painting](#live-painting)) |
| [ / ] | brush radius down / up (x1.25, 0.5–25 cm; starts at 12 cm). The ring on the surface shows the brush |
| R | brush presets: one tine (24 cm), a 5-tine rake (50 cm), a 9-tine comb (50 cm) |
| Backspace / Delete | undo the last curve / clear every stroke |
| T | time-lapse: replay the strokes from the bare ground over 20 s; T again finishes it |
| M | cycle the method: direct / baked / hybrid / select / accum |
| B | bake every stroke now |
| F5 | save the strokes to `report/strokes.txt` |
| F3 | debug overlay: the drag in progress (orange) and the recorded strokes (blue) |
| 0 / 1 / 2 / 3 | debug views: marble / tray UV (one colour cycle a metre) / pixel footprint (blue 1 mm/px to red 10 cm/px) / normals |
| F12 | save `report/room.png` |
| Esc | quit |

The title bar shows each pass's GPU time (median and p99 ms over the last 240 frames), and the same table is printed when the window closes.

### Flags for both scenes

| Flag | Meaning |
| :- | :- |
| `--opt scene=walls\|balls\|room` | the scene to start in (see the table above). walls and balls refuse the room's old setups, and walls refuses the ball options |
| `--size WxH` | render size, e.g. `1920x1080` (default 1280x720). The window shows it stretched to the window |
| `--opt present=mailbox\|fifo\|immediate` | the window's present mode (default mailbox, falling back to fifo where it isn't offered). Under fifo a frame that misses a refresh waits for the next, so on a 144 Hz screen a 7 ms frame shows at 72 fps; mailbox shows it at the next refresh, without tearing. immediate: vsync off |
| `--opt method=m` | `direct`, `baked`, `hybrid`, `select` or `accum` (see [Bake and hybrid](#bake-and-hybrid), [Surface cache](#surface-cache-accum-and-taa)). Default `hybrid` (`direct` when there's no design: a stroke file or `design=none`) |
| `--opt recent=K` | hybrid and select: the newest strokes kept direct (default 8) |
| `--opt settle=s` | once the strokes have been still for s seconds, the `recent` ones are baked too (default 0.5; 0 off; always off in the room, as the evaluation measured). Two idle balls at 1080p: room pass 3.6 → 1.3 ms |
| `--opt brushr=m` | brush radius, metres: one tine's radius or half a comb's width (default 0.12 in the window, 0.03 headless so the paint benchmarks stay comparable) |
| `--opt tines=n` / `tineshare=s` | a rigid comb of n tines across the brush (default 1) / each tine's radius as a share of the gap between tines (default 0.5). R cycles presets in the window |
| `--opt seglen=m` | metres of drag per committed segment (default 0.03) |
| `--opt timelapsesec=s` | seconds T's time-lapse takes (default 20) |
| `--opt shading=studio\|plain` | `studio` (default: key, fill and ambient light, ambient occlusion, a tone curve, a vignette) or `plain` (flat diffuse light; the evaluation and the Python comparisons use it) |
| `--opt ao=a` / `vignette=v` | studio: ambient occlusion strength (default 1; 0 with `solo`) / darkening at the frame's corners (default 0.35) |
| `--opt relief=mm` / `gloss=g` | studio: raised ink, the height of the lightest ink in mm (default 2; 0 off) / the key light's glint on the ink (default 0.25) |
| `--opt overlay=1` | start with the F3 overlay on |
| `--opt eye=x,y,z` / `look=x,y,z` | where the camera starts and the point it looks at, metres. Default: the walls from 0,1.6,3.5 looking at 0,1.4,-4; the balls from 1.5 m in front of the point between them. The balls' orbit viewer keeps the eye and always looks at that point |

## The walls

The floor and three walls (back, left, and a curved one) in a first-person room. With no stroke file the walls start already marbled, the way a marbler works a sheet: a stone (battal) ground with a classic recipe combed over it on each wall (the back wall nonpareil, the left wall feather, the curved wall swirls; see [Design and ground](#design-and-ground)). The floor is plain stone. Paint over the design with the crosshair: a single tine cuts a curl through it, the rake and the comb (R) pull it into new bands.

| Key | Action |
| :- | :- |
| Mouse | look around (the cursor is captured) |
| W A S D | walk (5 m/s) |
| Space / C | up / down |
| Shift | run (3x) |
| Scroll | walking speed |
| Tab | free / recapture the mouse |

| Flag | Meaning |
| :- | :- |
| `--opt design=d` | the strokes the walls start with: `gallery` (default with no stroke file), `none`, or one recipe on every surface: `chevron`, `nonpareil`, `feather`, `swirl` |
| `--opt ground=stone\|drops` | the base paint: `stone` (default with a design) or `drops`, scattered bullseyes (default with `design=none`) |
| `--opt designscale=k` | draw the design and the stone ground k times larger than the original fine version (default 3; 1 reproduces numbers from before 2026-12-01) |
| `--opt plain=list` | surfaces drawn as plain stone instead of marbling, comma-separated (`floor`, `back`, `left`, `curved`, `sphere`, `pedestal`, `pillar`), or `none`. Default `floor,pedestal`; `none` with a stroke file. A plain surface gets no design and can't be painted |

**Try it:** `./build/imc`, then hold the left button and drag across the back wall; R twice for the comb.

## The balls

Two ink balls, 1 m across and 20 cm apart, float in a dark studio void, each with its own palette and a spiral on every face of its cube-sphere. They bulge with their ink: light ink stands up and dark ink sinks, so the marbling is in relief and changes the silhouette as it moves. Nothing holds them, so they bulge, and can be pulled, all round. Paint them, pull them into arms and horns, press one into the other until they run together and trade ink, let them stir themselves (I) or spin a comb over both (J).

The camera orbits the point between the balls, and the cursor is free: it aims the brush.

| Input | Action |
| :- | :- |
| Drag off the balls (either button) | turn the camera round the balls: left / right about the vertical, up / down over them |
| Scroll | zoom in and out (1.2–6 m from the centre) |
| Left button held on a ball | paint under the cursor. Keep dragging past the ball's edge and the curve pulls the ball out after it like taffy; drag back to pull it in |
| Right button held on a ball | pull without painting: the point under the cursor follows it, at the distance it was gripped from |
| Scroll while pulling | bring the grip nearer (up) or push it away (down), 5 cm a notch |
| X held | the balls ease back to round (time constant 0.4 s); let go to keep them part way |
| I | the ink ball: four stirrers drag tines round the first ball, or stop; a run stops by itself after 1,200 segments |
| J | mix the two balls: an invisible comb spins over both for 16 s, carrying each ball's ink into the other; J again stops it |

- **Pulling has limits, like ink:** an arm stops when its triangles would stretch past 6x or fold, and pulled 15 cm further it lets go. Surface tension smooths the shape every frame, and slowly sags whole arms back.
- **Pressing the balls together:** an arm can't go into the other ball; it presses it aside and lays drops of each ball's ink on the other where they touch. Within 2 cm they merge where they touch, like two drops of ink: a bridge of ink grows between them over about a second, a smooth fillet that wraps an arm's tip and flares onto the other ball (the balls themselves don't move or pull together), the two marblings cross-fade over it instead of meeting in a line, and then for 3 s each ball's ink pours into the other through the join, in tongues all round it. They stay joined after you let go, until pulled apart or eased round with X.
- **First-person instead:** `--opt orbit=0` gives the balls the walls' camera (the crosshair aims; the mouse looks; WASD walks; right-drag, walk or turn to pull).

| Flag | Meaning |
| :- | :- |
| `--opt orbit=0` | first-person in the balls too, as before 2026-12-06 (default 1: the orbit viewer above) |
| `--opt inkball=n` | start with the ink ball stirring: n stirrers (1–8; I starts 4), neighbours in opposite directions; with 3 or more the last one stirs the cap. Headless, the timed frames stir 1/60 s each |
| `--opt inkballpre=s` / `inkballmax=n` / `inkballr=m` | start already stirred for s seconds (laid at load, baked at start-up) / segments a run makes before it stops (default 1200) / the stirrers' tine radius (default 0.05) |
| `--opt mixballs=1` / `mixtine=m` / `mixdrop=m` | start a mixer run at once (headless, the timed frames advance it; `frames=960` is a whole run) / the comb's tine radius (default 0.08) / the radius of the drops its tines carry over (default 0.05) |
| `--opt autocatchup=X` | the most the bake budget grows by while the stirrers or the mixer run (default 1.5, at most `bakecatchup`) |
| `--opt inkbulge=m` | the bulge: metres per unit of ink luminance (default 0.2; 0 for round balls) |
| `--opt ballsegments=n` | the balls' mesh: segments across a cube face (default 32 when they bulge, 16 round). The bulge's footprint is 4.9 cm whatever n |
| `--opt sculptr=m` | the grab radius of a pull (default: in the window the brush's radius, at least 6 cm; 0.12 for the scripted `pulls`) |
| `--opt sculptstretch=k` / `tension=r` | how far a triangle may stretch, in times its rest size (default 6) / surface tension, the share of the way each vertex's offset from round moves to its neighbours' mean every 60th of a second (default 0.1; 0 off) |
| `--opt neck=m` | the neck between joined balls: the widest gap it holds across, metres (default 0.10, at most 0.12; 0 off) |
| `--opt bridge=0` / `bridgeradius=m` | join the balls by pulling their surfaces together (the neck's meeting and fillet) instead of with a bridge / the bridge's fillet radius (default 0.04) |
| `--opt neckmeet=m` / `fillet=m` / `fusegrow=s` | with `bridge=0`: the gap within which the two surfaces meet (default 0.02; 1.5 cm as they first touch) / how far the neck's fillet pushes the waist out (default 0.06; 0 none); either way: seconds the join takes to open (default 0.8; 0 at once) |
| `--opt fuseblend=m` / `fuseshade=0\|1` | how far from the other ball the join cross-fades the two balls' marbling (default 0.06; 0 none) / whether it cross-fades their shading normals too (default 0 with the bridge, 1 with `bridge=0`) |
| `--opt pour=s` / `pourdrop=m` | seconds the joined balls' ink pours into each other, from 0.8 s after they join (default 3; 0 none) / the radius of each pour's drop (default 0.07) |
| `--opt contactdrop=m` | the radius of the ink drops a touch lays (default 0.06) |

**Try it** in the window: `./build/imc --opt scene=balls`, then J, or paint a ball and drag off its edge. Headless:

```sh
# the two balls mixed by a whole J run
./build/imc --headless --opt mixballs=1 --opt frames=960 --opt eye=-2.2,3.2,0.6 --opt look=-2.2,1.3,-1.2 --save report/mixed.png
# an arm pulled from one ball into the other: they trade ink and run together
./build/imc --headless --opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9 --opt afterframes=600 --opt endeye=-2.2,2.5,0.3 --opt endlook=-2.2,1.4,-1.2 --save report/fused.png
# the first ball stirred for 40 s
./build/imc --headless --opt inkball=4 --opt inkballpre=40 --save report/inkball.png
```

## Headless runs and the evaluation

`--headless` opens no window: it renders, times 240 frames per pass, prints the table and exits. These flags are for scripted runs, references and the evaluation, which runs in the room scene.

| Flag | Meaning |
| :- | :- |
| `--headless` | no window: render, time the frames per pass, print the table, exit |
| `--save f.png` | write the frame to a PNG (for a scripted run, as it ends) |
| `--mode m` | start in debug view m (0–3, see the keys) |
| `--time T` | freeze shader time at T |
| `--knob n` | Mixwell samples a pixel on an n x n grid (0 = default 2 x 2, max 16) |
| `--knobf x` | Mixwell brush integration step when > 0 (default 0.10; 0.2 is about 2x faster in dense scenes) |
| `--opt frames=N` | frames timed per pass (default 240) |
| `--opt csv=f.csv` | one row a timed frame: each pass's ms, CPU stroke update, strokes / baked / direct, and the bake's tiles drawn straight into the atlas, tiles staged, their weight and predicted ms, and the catch-up factor |
| `--opt accumulate=N` | a reference: average N jittered frames (N x knob² samples a pixel, e.g. `--knob 2 --opt accumulate=64` = 256) without one long GPU job |
| `--opt walk=1` | the timed frames follow the scripted walk once (seven views: overview, wall close-ups, sphere, floor, curved wall, pillar). With `paint=1`, paint at the crosshair while walking |
| `--opt walkat=t` / `walkend=t` | place the camera at walk time t in [0, 1) / with `walk=1`, walk only [0, t) over the timed frames, then `--save` the frame at t |
| `--opt paint=1` | the timed frames paint a live curve on the surface under the crosshair, then report the CPU stroke update and how often the bake ran |
| `--opt paintspeed=m` / `paintpath=p` | with `paint=1`: metres of drag a frame (default 0.015, about 0.9 m/s at 60 fps) / `lissajous` (default) or `line`, a straight pull through the aim point |
| `--opt timelapse=1` / `timelapseend=f` | the timed frames replay the strokes from the bare ground / stop at share f, so `--save` shows it part way |
| `--opt pulledge=m` | the balls: the crosshair starts on the first ball's centre and sweeps sideways m metres over the timed frames with the button held, so it paints across the ball, runs off its edge and pulls it out. Negative m sweeps towards the second ball |
| `--opt afterframes=n` / `endeye=x,y,z` / `endlook=x,y,z` | with `pulledge`: n more 60ths of a second with the button up before the picture (so the tension and the neck settle), and where it is taken from and looks at |
| `--opt pulls=n` / `pulllen=m` | the balls: n arms pulled out of the first ball at start-up, each gripped from outside and dragged along a path out and curling sideways, m metres long (default 0.35) |
| `--opt strokes=f.txt` | load strokes from a file (the format F5 writes): starts the room, with no design, on the drops ground |
| `--opt savestrokes=f.txt` | write the strokes as loaded, design included (e.g. for `reference/mixwell_ref.py`) |
| `--opt solo=s` | one surface alone (`floor`, `back`, `left`, `curved`, `sphere`, `pedestal` or `pillar`), framed to fill the view, only its strokes kept. For the topology ablation |
| `--opt props=0` | leave out the sphere, pedestal and pillar (the original 4-surface room) |
| `--opt balls=1\|2` | the room's second ball, "sphere2" (default 2 with glued seams, 1 with a stroke file or `seams=cut`) |
| `--opt seams=glued\|cut` | the sphere's cube-net seams: `glued` (default) lets the marbling run on over them; `cut` is the original net with hard seams (default with a stroke file; `evaluate.py` pins it). The ink ball and the bulge need `glued` |
| `--opt bakeres=t` | bake texels per metre (default 256) |
| `--opt bakems=X` / `bakebudget=N` | bake budget: ms of bake pass a frame when the boundary moves forward (default 4; 0 bakes every tile in one frame) / a fixed N tiles a frame instead |
| `--opt bakecatchup=X` | the most the bake budget grows by while catching up with a long direct window (default 4; 1 never grows it) |
| `--opt rebake=all` | re-bake the whole atlas every frame, to time a full bake |
| `--opt bakecheck=1` | self-test: move the boundary over the unbaked strokes through the budget, then check the atlas matches a full bake byte for byte at every mip level |
| `--opt accumms=X` / `accumrate=r` / `accumcap=n` | accum: room-pass ms the fill rate is steered to (default 4) / a fixed share of 8 x 8 pixel blocks that add a sample a frame instead / samples a cell takes (default 32) |
| `--opt accumslots=n` / `accumcell=m` / `accumbias=b` / `accumprior=w` | accum: 2^n hash slots of 32 bytes (default 22, 128 MB) / level-0 cell edge (default 0.25 mm) / level shift (default 0; -1 = cells half a pixel) / the bake's weight in a cell, in samples (default 2) |
| `--opt accumrefine=n` / `accumrefineprior=w` | accum, experimental: a full cell hands its samples on to cells up to n levels finer (default 0, off) / the coarser estimate's weight in a finer cell (default 4) |
| `--opt taa=1` | screen-space TAA over any method (the "1 sample + TAA" baseline is `--knob 1 --opt method=direct --opt taa=1`) |
| `--opt taaalpha=a` / `taaclamp=0` | TAA: the new frame's weight (default 0.1) / turn off the 3 x 3 neighbourhood clamp |
| `--opt binning=0` | walk every stroke instead of the stroke grid (a reference: renders are bit-identical) |
| `--opt cell=h` | stroke grid cell edge in metres (default 0.25) |

**GPU timing.** Every pass is wrapped in a pair of GPU timestamps (`src/core/PassTimer.h`), with `frame` spanning all of them. To time a new pass, wrap it in `beginTimed` / `endTimed` inside `record` in `src/imc.cpp`.

## How it works

### Code layout

| Path | What |
| :- | :- |
| `src/imc.cpp` | the app: builds the room, sets up the pass, runs the frame loop |
| `src/core/` | thin Vulkan wrapper (device, buffers, passes, pipelines, timer, window) |
| `src/utils/` | meshes, cameras, args, image I/O, strokes, painting, designs (`Design.h`), sculpting the ball (`Sculpt.h`); `Params.h` mirrors `shaders/params.glsl` |
| `shaders/room.vert`, `room.frag` | the room pass, its debug modes, the F3 aim ring and drag line; `room.vert` also bulges the ball with its ink |
| `shaders/crosshair.frag` | screen-centre crosshair overlay |
| `shaders/marble.glsl` | **`vec3 marble(vec2 trayUV, vec2 dUVdx, vec2 dUVdy)`**: the marbling hook |
| `shaders/mixwell_undo.glsl` | `mwUndo()`: undoing strokes at a point, shared by `marble()` and `room.vert` (no fragment-only code) |
| `shaders/cube_seams.glsl`, `src/utils/CubeSeams.*` | the ink ball's glued sphere: the cube net's seam maps, folding, and the stroke copies the grid and bake list |
| `shaders/strokes.glsl` | the stroke buffer `marble()` reads; mirrors `src/utils/Stroke.h` |

### The `marble()` contract

[docs/MIXWELL_3D.md](docs/MIXWELL_3D.md) summarizes everything we added to take Mixwell from a flat 2D canvas to the room's 3D surfaces.

Every surface carries a *tray UV*: its position on the unrolled surface, in metres.
- Flat walls use their plane coordinates.
- Curved walls are unrolled by arc length (`arcWall()` in `src/utils/Mesh.cpp`).
- Cylinders (the pedestal and the pillar) are unrolled the same way around their full circumference (`cylinder()`). The u seam faces -z.
- The sphere is a cube-sphere (`cubeSphere()`): each face uses an equal-angle mapping, so the pattern doesn't pinch at the poles. The faces are laid out as a cross-shaped net of squares with side π·r/2. The four side faces form one row, and the caps sit above and below the last one. Wherever two faces touch in the net, they also touch on the sphere, so strokes flow across those edges. The net's outer edges are seams. By default they are glued (`--opt seams=glued`, see Ink ball), so the marbling runs on over them; `seams=cut` leaves them hard. With glued seams the ball also bulges with its ink by default (Bulge, under Ink ball; `--opt inkbulge=0` keeps it round).

Surface ids: 0 floor, 1 back wall, 2 left wall, 3 curved wall, 4 sphere, 5 pedestal, 6 pillar. Ids 4–6 exist unless `--opt props=0`. The engine allows at most 8 surfaces (`STROKE_MAX_SURFACES`).

`room.frag` calls `marble(trayUV, dFdx(uv), dFdy(uv))` and expects linear RGB back. The two derivatives are the pixel footprint, which lets the pattern filter itself at a distance. It evaluates Mixwell (`marble.glsl`): the strokes, newest first, through the authors' reverse-drift fields, then the base paint where the point started.

### Strokes

A stroke is a tine of radius 3 cm dragged from `a` to `b` in one surface's tray. Painting makes curves out of chained strokes (see Live painting below). Strokes go into a storage buffer (binding 4) that `shaders/strokes.glsl` exposes to `marble()`:

```glsl
uint   drawSurface();   // the surface being shaded
uint   strokeCount();   // strokes in the buffer, all surfaces, oldest first
Stroke strokeAt(uint i);
// struct Stroke { vec2 a, b; float r; uint surface; uint brush; float extra; }   // 32 bytes
```

`marble()` should apply only the strokes whose `surface` equals `drawSurface()`. For Mixwell's reverse drift, walk them newest to oldest.

#### Live painting

Holding the left button paints a curve that follows the crosshair (`src/utils/Painter.h`):
- **Curves are chained segments.** Each segment starts exactly where the previous one ended. A segment brush already integrates its flow along a→b in small steps, so the chain is the same flow as one brush dragged along the polyline. Chaining adds no approximation.
- **Committing.** Each time the brush is `--opt seglen` (3 cm) from the curve's last point, a segment is committed. The piece from that point to the brush is the live *tail*. It's uploaded as the newest stroke every frame the brush moves, so the paint follows the cursor with no lag. The tail is never in the stroke list, so it is never baked; hybrid and select treat it as recent.
- **Ending a curve.** The curve ends on release (keeping a last piece of at least 1 cm), when the brush leaves its surface, or when it jumps a tray seam. A seam jump is a uv jump more than twice the world-space move plus 2 cm. While the button stays down, a new curve starts where the brush is. On the sphere with glued seams a seam doesn't end the curve: it runs on over it.
- **Upload cost.** Strokes and the stroke grid are re-uploaded only on frames where something changed. Hybrid and select re-bake once more than `recent` segments are waiting, and only the tiles those segments reach.
- **Undo.** Backspace removes the whole last curve. Strokes count as one curve when each starts exactly where the previous one ended, on the same surface. Stroke files keep full float precision, so curves survive F5 and `--opt strokes=`.

#### Combs, time-lapse and the studio look

- **Combs** (R, `--opt tines=n`).
  - The brush becomes a rigid comb, as a marbler holds one: the tines sit evenly across the ring, on an axis at right angles to the curve's first segment, and the comb slides along the curve without turning. So each tine is its own exact chain of segments.
  - Tines are thick (radius half the gap) and the presets are 50 cm wide. A Mixwell tine drags along only a band about its own radius wide, and ink beside it moves aside and comes back. A 24 cm comb of thin tines barely marks the design.
  - Undo removes the whole comb curve: painted curves record where they start, since a comb's tines are interleaved in the list.
  - A straight 3.6 m pull with the 9-tine comb (`--opt paint=1 --opt paintpath=line --opt brushr=0.25 --opt tines=9`) has frame p99 2.4 ms at 720p in hybrid.
- **Time-lapse** (T, `--opt timelapse=1`).
  - The room's strokes are taken away and laid down again, so the marbling builds up from the bare ground: stone, then raked bands, then chevrons, combs and swirls.
  - A stroke changes only its own surface, so the replay interleaves the surfaces (each stroke at its share of its own surface's list) and every surface develops together. The result is the same image: in `direct`, the replay's last frame is byte-identical to the room's.
  - The replay draws direct (room pass 1.4 → 5.9 ms at 720p as the strokes return). The method comes back at the end, and the bake catches up in one frame (about 120 ms for the gallery, which reaches every tile), while the image is already final.
- **Studio look** (`--opt shading=studio`, the default; `shaders/look.glsl`).
  - Light: a warm key light, a cool fill from the other side, and sky / floor-bounce ambient.
  - Ambient occlusion from a signed distance field of the room: planes, the curved wall's circle, the pillar, the pedestal and the sphere, five taps along the normal.
  - A filmic tone curve (ACES fit) and a soft vignette.
  - Raised ink: the paint stands up in proportion to its luminance (`--opt relief`, 2 mm for the lightest ink). The normal is bumped with the surface gradient from screen-space derivatives (Mikkelsen 2010), so ink edges show as a thin embossed rim, clearest at close range, with a soft glint of the key light (`--opt gloss`). Inks are flat, so the relief lives at their edges.
  - All of it costs about 0.05 ms of room pass at 720p.
  - `shading=plain` keeps the flat diffuse light, which `evaluate.py` and `compare_view.py` pin, so quality scores measure the marbling and stay comparable with earlier ones. (`--opt shading=plain` is the lighting; `--opt plain=` is which surfaces aren't marbled.)

#### Ink ball

`--opt inkball=n` (or I in the window) makes the sphere stir itself. It's a showcase of a surface that never stops being painted, on the hardest topology.
- **Stirring:**
  - n stirrers drag a 5 cm tine around the ball, neighbours in opposite directions so the ink between them shears. Their latitude wanders between about -46 and +69 degrees, above where the ball sits in its pedestal.
  - With 3 or more, the last one stirs the cap instead, looping round the pole between about 49 and 83 degrees, where the others rarely reach. I without the flag starts 4.
  - They paint through the player's `Painter` (6 cm chained segments plus a live tail), so the ball is ordinary strokes on the sphere's tray: every method, the bake, undo and F5 treat them like painted ones. Hybrid draws the recent ones directly and bakes the rest in the background.
  - A path is mapped to the tray by `cubeSphereUV()` (`Mesh.h`), the same map the mesh is built with. At an outer edge of the net the curve runs on: its last point moves into the frame of the face beyond (see Seams below).
  - A run stops after `inkballmax` segments (1,200 by default, about 70 s with 4 stirrers), so the ball's stroke count stays bounded. I starts another run, but each run adds about 1,200 strokes and makes the ball slower to draw (see Cost).
- **Bulge** (`room.vert`; the room's default since 2026-12-04, with or without the ink ball, wherever the seams are glued; `--opt inkbulge=0` or `seams=cut` for a round ball; a bulging sphere has 32 segments a face instead of 16, 64 until 2026-12-05):
  - Unstirred, the ball holds the design's spirals in relief.
  - Cost at 1080p: default view room pass 1.15 vs 0.93 ms round (p99 2.3 vs 1.0 ms); sphere close-up (`solo=sphere`) 6.8 vs 2.4 ms. Picking a point on the finer sphere costs about 0.27 ms of CPU instead of 0.01 ms.
  - The studio look decides which side of a mesh it lights from the triangle, not the smooth normal: a normal leaning past the outline used to be flipped and lit the rim black. It is leaned back to facing the camera instead (`look.glsl`). That also fixes a few black outline pixels on the round sphere and the pillar.
  - The sphere rises where its ink is light and sinks where it is dark, by `inkbulge` metres per unit of luminance, around the ink ball's palette mean (0.15 luminance, mostly midnight), so a stirred ball keeps its size. The design's ball is mostly light (gold, white), so unstirred it stands a few centimetres proud on average: up to about 7 cm up and 3 cm down. Luminance is capped at the gold ink's, so the thin pale veins don't stand up as spikes.
  - The ink at a vertex is found the way hybrid finds a pixel's: undo the recent strokes (the live tails too, so the bulge follows the stirrers with no lag), then read the bake where the point lands, blurred over 4 vertex spacings. Read at one spacing, ink edges stepped from vertex to vertex and the silhouette turned to a saw. The colour is still drawn per pixel, so it stays sharp.
  - It's read at five taps across the blur, so a stirrer's fresh trail (recent strokes, undone exactly at a point) doesn't stand up as a sharp ridge. The normal comes from the same taps' slope, and the studio look's raised ink adds the fine edges on top.
  - A vertex on a seam is in the mesh once per face. Each copy reads its ink at points on the sphere around it, in a frame set by its direction alone, mapped to the tray so that every copy lands on the same face (`csUV`). So the copies get the same height and the seams don't crack. The height fades to zero only on the low part of the ball, inside the pedestal.
  - The bulge isn't seen by picking or by ambient occlusion, which still use the round sphere.
- **Glued seams** (`--opt seams=glued`, the room's default since 2026-12-04, first made for the ink ball): the cube net's seven outer edges are glued, so the marbling runs on over them instead of stopping at a hard line.
  - Across a seam the two faces are joined by a rigid map of the tray: a quarter-turn multiple and a shift (`CubeSeams.h`, checked against the faces at start-up). With it, a seam acts like an edge inside the net.
  - `mwUndo` keeps the point on a face: a point that drifts over a seam comes out on the face beyond. A stroke on a face across a seam from the point's face is moved into that face's frame first (`cube_seams.glsl`). Hybrid's warped footprint takes its differences the same way.
  - The ground is drawn from the point on the sphere (a 3D battal or drops), so it has no seams either.
  - The stroke grid lists a stroke in the cells its moved copies reach too, and the bake re-bakes their tiles (`seamImages`). Binned and unbinned walks still match byte for byte, and `bakecheck` passes.
  - Bake texels off the net, which filtering reads at a seam, use the nearest face's frame within 25 cm of it, and see no strokes farther out. So a stroke never changes a tile that lies wholly farther out (with a texel to spare), and such tiles aren't re-baked (`markStroke`): about half the tiles a ball's stroke used to mark are in the margin and the empty squares round the net. `bakecheck` still passes.
  - Exact only along an edge: where three faces meet at a cube corner, the net has a gap, and the marbling there is approximate.
  - `--opt seams=cut` (with `plain=none`) is byte-identical to the room before. Stroke-file scenes default to `cut`, and `evaluate.py` pins it, so its cached truths and logged numbers still hold.
  - Cost: none in the default view (room pass 0.92 vs 0.91 ms at 1080p). In a sphere close-up (`solo=sphere`, 1080p) the room pass is 2.4 ms against 0.49 ms cut, and direct is 20.3 against 7.9 ms. The design's spirals have a 9 cm tine that reaches 0.9 m, so each now also moves ink on the faces across its seams. Hybrid feels it most because its 8 directly drawn strokes are the bottom cap's, which reach the visible faces only through the seams.
- **Cost** (default view, 1080p, hybrid, stirring during the timed frames, measured 2026-12-04 on the glued sphere, two runs each):

  | | Strokes in the room | Frame median / p99 | Room pass median | Bake pass p99 |
  | :- | :- | :- | :- | :- |
  | no ink ball | 78 | 1.24 / 1.36–1.41 ms | 1.20 ms | |
  | 2 stirrers, 30 s pre-stirred, no bulge | 823 | 1.43–1.45 / 8.0–8.4 ms | 1.39–1.40 ms | 6.0–6.3 ms |
  | 2 stirrers, 30 s pre-stirred | 823 | 1.60–1.62 / 7.7–8.1 ms | 1.56–1.58 ms | 6.9–7.2 ms |
  | 4 stirrers, 30 s pre-stirred | 1,115 | 1.96–2.30 / 9.4–10.4 ms | 1.84–1.85 ms | 7.5–8.0 ms |
  | 4 stirrers, 150 s pre-stirred | 3,195 | 11.7–12.0 / 24–25 ms | 3.33–3.34 ms | 21–22 ms |

  - The bulge costs about 0.17 ms: five taps a vertex.
  - The p99 comes from the bake pass. A stirrer's 5 cm tine reaches 0.5 m, so most strokes also re-bake their copies across the seams. The bake goes over its 4 ms budget on some frames, and once it falls behind, catch-up grows the budget.
  - The cost grows with the strokes on the ball: each re-baked texel undoes every stroke within reach, and here that is most of a face. One run (1,200 segments) stays near 10 ms p99; 150 s of stirring is past the 16.6 ms target. A thinner tine (`inkballr`) reaches less and costs less, but marks the ball less.
  - Before the seams were glued, the frame p99 was about 4.2 ms with 2 stirrers.
- **Try it:** `./build/imc --opt inkball=4` in the window, or headless `./build/imc --headless --opt inkball=4 --opt inkballpre=40 --opt solo=sphere --save report/inkball.png`.

#### Sculpting the ball

The ball can be pulled into shape: arms, horns, dents, in any direction (`src/utils/Sculpt.h`).
- **With the paint brush (left button):** paint on the ball as usual. Keep dragging past its edge, and the curve pulls the ball out after it like taffy. The material point under the brush when it left the ball is gripped at the distance it was at, and follows the crosshair until you let go. Drag back towards the ball, or scroll down, to pull it back in. While the ball is gripped the brush paints nothing, so the curve ends where it left the ball, and the arm carries the fresh ink out with it.
- **Without painting (right button):** press on the ball to grip the point under the crosshair, then turn, walk or scroll.
- **Headless:** `--opt pulledge=m` scripts the left-button pull, and `--opt pulls=n` pulls n curling arms at start-up.
- **In the balls' orbit viewer** the cursor takes the crosshair's place: the grip follows the ray through it, and a drag that starts off the balls turns the camera instead (`--opt orbit=0` for the crosshair).
- **The grab** is a bi-scale regularized Kelvinlet (de Goes & James, "Regularized Kelvinlets", SIGGRAPH 2017): the closed-form displacement of an elastic body (Poisson ratio 0.45) under a point force, regularized at radius ε minus the same at 2ε. It falls off fast (about 27% of the drag one radius to the side, 1% at two), so it doesn't move the whole ball. It is scaled so that the gripped point moves by exactly the drag.
- **No folds:** a drag is applied in steps of at most ε/5. Each step is a small smooth displacement, so the composition is a smooth flow, the way Mixwell composes small brush steps. A frame drags the grip at most 10 cm; a faster swing catches up over the next frames.
- **A limit, like ink's:** the mesh can't hold a strand thinner than its vertex spacing (about 1.2 cm at 64 segments a face). Pulled on without end, its tip triangles used to stretch and fold into shards. Now a step is kept only if no triangle stretches past `sculptstretch` times its rest size (6) and none turns over. Otherwise it is halved, up to three times, and then the pull stops: the arm has reached its limit and tapers to a thin tip, as a pulled ink filament does. Pulled 15 cm further past the limit, the grip lets go, like taffy snapping.
- **Surface tension:** every frame the ball is shaped, each vertex's offset from round moves `tension` (0.1) of the way to its neighbours' mean, as a skin would pull it. Kinks and needles a few vertices wide are smoothed within a few frames. Whole arms sag back slowly, since smoothing reaches across n vertices in about n² frames. Eventually the ball is round again (held still at the pedestal, the offsets decay to zero), and within 0.01 mm it is restored exactly.
- **The marbling rides along:** only the vertices move, and their tray UV stays as it was. So the pattern stretches with the material (an arm pulled from a swirl carries the swirl), and every method, the bake, the accum cache and the ink ball need nothing new. The ink ball's stirrers keep stirring in those material coordinates, so their trails run out along the arms.
- **Painting on it:** picking raycasts the CPU mesh, which is the sculpted one, so the brush lands where the crosshair is. On the GPU the vertex buffer is host-visible, so the ball's vertices are copied in after each change.
- **Seams and the pedestal:** the cube-sphere's seam vertices are welded (moved together, one area-weighted normal), so the seams neither open nor show in the light. The low part of the ball, in the pedestal, is held still, as the bulge is. The ink bulge rises on top of the sculpted shape along its new normals.
- **Back to round:** hold X. Each vertex keeps exp(-dt/0.4 s) of its offset a frame, and within 0.01 mm of round the ball is restored exactly.
- **Cost** (6650 XT, Release): a drag step over the ball's 25,350 vertices is about 0.2 ms of CPU plus the limit check, and the normals and tangents about 0.6–0.8 ms. While pulling, the CPU frame update (sculpt, aim, paint) has a median of about 2.3–2.9 ms, with spikes to about 11 ms on frames that meet the limit and retry steps. While the ball is shaped, surface tension and the normals run every frame (about 1 ms) until it is round again. The room pass for the 720p close-up below goes from 0.93 ms (round) to 1.16 ms, mostly because the arms cover more pixels.
- **Not seen by:** the studio look's ambient occlusion, which still uses the round ball for the other surfaces (on the ball itself it is left out while it is shaped), and TAA's reprojection.
- **Unchanged when unused:** the round ball renders byte-identical to before. `evaluate.py` never sculpts.
- **Two balls** (`--opt balls=2`, the room's default): the second ball stands 20 cm to the left of the first, with its own palette and design. Either can be sculpted.
  - **Collision:** a ball can't go into the other. Each drag step pushes the moving ball out to 1 cm from the other (`pushOut` in `Sculpt.h`): the deepest point first, with a Kelvinlet of radius 6 cm, so the ball gives way smoothly around a press instead of flattening and creasing where it touches; what is still inside then goes straight out. The other ball's surface is its sphere while round (exact), else its nearest vertex and that vertex's normal, found in a dense grid of 4 cm cells over its bounds (rebuilt only when it has moved). The push is part of the step, so the stretch limit checks it and undoes it with the step, and an arm pressed on the other ball holds instead of snapping. The push is one-way: only the ball last held gives way, also after the surface tension each frame. Pushed both ways, the two balls ratcheted apart frame after frame, because each push is measured to the other's nearest vertex, which is coarser than the gap. In the neck, where the tension is held off, that tore them into shards.
  - **Running together:** once the surfaces come within 2 cm, the balls run together like two touching drops of ink (`updateNeck` in `Sculpt.h`). The neck is laid over the balls' own shapes, not into them: every frame its target is found afresh from the two shapes without it, and the neck eases towards that, so it can't build on itself. A vertex whose gap to the other ball is h rises along its own normal by (h + 4 mm) / 2 × w, with w = 1 − smoothstep(1.5 cm, `neck`, h): within 1.5 cm the two meet (overlapping by 4 mm), and the gap opens smoothly back to its own by 12 cm (as it opens: see Merging below). The gap left rises steadily with h, so the surfaces part without a fold, and the target is smoothed over 6 rings of the mesh. Inside the neck the surface tension is held off, so the join holds after you let go. Pulled apart past the neck's reach, the balls part; X (easing back to round) lets go too.
  - **The bridge (2026-12-08):** the default join. Two balls that touch are joined by a tube of its own mesh (`makeBridge` in `Sculpt.h`, 64 × 14 vertices, drawn after the room's surfaces in two halves, one with each ball's surface id), rebuilt every frame they are joined; the balls don't move. Its axis runs from one ball's nearest point to the other's; each ball's surface facing the other is laid out as a height map over the plane across the axis (0.6 cm cells). At each of 64 angles round the axis, in the half-plane of the axis and that angle, the two surfaces are profiles, and the bridge is a rolling-ball fillet: a circle of radius `bridgeradius` (4 cm, growing from 4 mm over `fusegrow`) that touches both in the wedge between them, found where the two profiles, offset by the radius into the gap, first cross. The bridge runs round its arc, a Hermite curve tangent to both surfaces, so there is no crease: between two round balls a neck, from an arm's tip a meniscus that flares out onto the other ball. The rims are smoothed round the axis. Each half carries its ball's marbling on from the rim (its tray uv continued along the curve through the triangle's own uv map) and cross-fades to the other's, from the ball's own cross-fade at the rim to half and half in the middle; its ink bulge fades out from the rim. Pulled further apart than the fillet spans, the circle widens to span the gap and the waist is drawn in, up to 80% as the gap nears the neck's reach, where they part. The neck still decides when the balls are joined and calms the bulge, but lays no offset (`NeckShape::pull` 0). Pours start where the bridge leaves each ball. CPU: about 1 ms a frame (0.8 ms arm to ball, 1.0 ms ball to ball on a CPU test). `IMC_BRIDGE_DUMP=<file>` writes the bridge and both balls as an OBJ each frame it is built, for debugging.
  - **Merging, without the bridge (`bridge=0`; 2026-12-08):** the neck opens over `fusegrow` (0.8 s) as the square root of time, the way the bridge between two touching drops widens: its reach from 3 cm to `neck`, the gap within which the two meet from 1.5 cm to `neckmeet` (2 cm), and a fillet (`fillet`, 6 cm). Meeting in a plane leaves a concave corner, a V-crease at the waist; the fillet pushes the surface out from the neck's axis (through the middle of the part that meets the other, along the mean way to it) by `fillet` where they meet, falling as the square of the way on to the neck's reach. Both balls are pushed alike, so where they meet they still meet. On a CPU test of two round balls 1 cm apart, the neck moves the surfaces at most 4.8 cm (outward, into the corner) and the bridge is 14 cm in radius (10 cm with the old 1.5 cm / no fillet). The push tapers to nothing within 5 cm of the axis, so the hidden middle of the join doesn't tear.
  - **Cross-fade at the join (2026-12-08):** the two balls' marbling met in a hard line. The room pass now blends the other ball's marbling in near the join: half on the line where they meet, so both sides show the same mix there, fading to none `fuseblend` (6 cm) from the other ball. Per vertex, the CPU finds the other ball's nearest vertex (its contact grid) and steps from its tray point along its tangent frame to the point nearest this one (`blendAcross` in `Sculpt.h`), 30 times a second; a second vertex stream carries (tray point, weight, surface) to `room.vert`, and `room_body.glsl` evaluates `marble()` a second time for the other surface (`drawSurface()` can be overridden for it). The shading normal is cross-faded the same way (`room.vert`, the other ball's normal at its nearest vertex), so on the line both sides are lit alike and the light doesn't break along the crease. Off the join the weight is exactly 0 and nothing changes.
  - **Not drawing together:** for a while (2026-12-08) joined floating balls drifted 10 cm into each other, for a broad peanut-shaped join, easing the joining arm back in as they came. Trying it, the balls "sucked to each other very hard": the centres shouldn't move, only the parts that touch should merge. The drift and its easing (which also left a dark fold in a sculpted ball) were removed. The neck fades out smoothly where the round ball turns away from the other (it used to cut off, and the fillet left a ridge there).
  - **Pouring:** 0.8 s after joining, once the neck is open, the balls' ink runs together for `pour` seconds (3): every 0.15 s one ball pours into the other, by turns. A pour picks a point on the line where they meet (`neckRim`: the taking ball's vertices just outside the giving one, next to one inside it), a golden angle round the neck from the last. On the giving ball a tine (6 cm) runs 25 cm in to that point along the surface (`surfaceWalk`), drawing its ink to the join; on the taking ball the ink arrives as a 7 cm drop of the giver's colour there (one texel of the bake read back), which a tine drags 25 cm on into it. Both run over 0.6 s, so the flow carries on across the join and leaves tongues of each ball's ink in the other. They are ordinary strokes, painted through the Painter like the mixer's; a pour is one drop and about 16 segments, so 3 s of pouring (about 20 pours) adds about 300 strokes.
  - **The ink bulge at the join:** it is calmed around the neck, fully within 6 cm and fading out by 20 cm (as the neck opens, 12 cm and 25 cm) (passed to `room.vert` in each vertex's `tangent.w`). Light ink rises and dark sinks, so at the join the two balls' bulges crumpled it.
  - **Trading ink:** while a gripped arm presses on the other ball, each touch lays an ink drop (radius 6 cm, `contactdrop`) on both balls where they touch: on this one in the other's ink, on the other in this one's. That's at the touch's start, then every 0.25 s or whenever it slides further than a drop's radius. The ink is the bake's colour at that point (one texel read back from the atlas), so strokes past the bake boundary aren't in it yet.
  - **The drop brush:** a drop is a new Mixwell brush (`BRUSH_DROP`, `strokes.glsl`). Ink of radius R lands at a point and pushes the ink already there outwards: a point at distance r outside it came from sqrt(r² − R² w(r)), with w fading from 1 at R to 0 at 3R, so area is kept near the drop and nothing moves beyond 3R. A point inside it is the drop's ink, whatever was there before. So repeated touches nest in sharp rings, and painting or stirring afterwards drags the two balls' inks into each other like any marbling. The ink rides in the stroke's `extra` as sRGB bytes. Drops work on every surface, in every method, in the bake, across glued seams and in the Python reference (GPU vs Python on the back wall, matched 4 spp: 50.5 dB).
  - **Not modelled:** the ink bulge is drawn on the GPU only, so the collision is against the shape without it: bulged ink can look a few cm into the other ball, or short of it (except at the neck, where the bulge is calmed).
  - **Cost:** while the balls are joined, the CPU frame update is about 1.6 ms median (32-segment balls; it was 9.3 ms at 64 segments, 720p headless, Release), every frame. At 64 segments that was both balls' contact lookups (about 2 ms, in a grid of 4 cm cells, each cell knowing how far the nearest vertex is so far ones are skipped), the grids' rebuilds (2 ms), normals (1.6 ms), tension (1.5 ms) and the neck (1 ms). While pressing, the median is about 1.1 ms, with spikes to 22–29 ms on frames that meet the limit.
- **Mixing the two balls (J, `--opt mixballs=1`):** a comb held above both balls, its tines pointing down, spins about the vertical line midway between them, one turn every 8 s, while it slides 12 cm in and out along its arms, so each turn takes a new path. It has two arms of five tines, 20 cm apart, from 20 cm to 1 m out.
  - **Where it paints:** each tine paints where it comes down on a ball. On a round ball that's its sphere; on a sculpted one, a ray down its mesh (brute force over its triangles, so a pulled ball costs more). It paints through the same painter as the ink ball's stirrers, so its strokes are ordinary chained segments with live tails, and they cross glued seams.
  - **Carrying paint:** leaving a ball, a tine takes up the ink where it was (one texel of the bake read back, as the touch drops are). Going into the other ball, it lays a 5 cm drop of that ink and drags it in. So pink streaks run through the yellow ball and yellow and navy through the pink one.
  - **A run:** 16 s, two turns, about 720 segments and 38 carried drops at the defaults. J starts one and J again stops it early.
  - **Tine size:** the tines are 8 cm. At 4 cm they barely mark the room-scale design.
  - **Cost:** at 1080p a run's GPU frame is 10.0–10.4 ms median and 17.4–17.9 ms p99: the room pass 6.2–6.3 / 11.6–11.8 ms (the strokes not yet baked, drawn direct) and the bake 4.1 / 8.0 ms (its catch-up capped at 1.5x, `autocatchup`). Before the bake stopped re-baking tiles off the net, 10.0 / 20.6 ms. See docs/LOG.md, 2026-12-05 and 2026-12-06.
  - **Unchanged without it:** with no run, everything renders byte-identical to before.
  - **Try it:** `./build/imc`, N, then J, or headless `./build/imc --headless --opt mixballs=1 --opt frames=960 --opt eye=-2.2,3.2,0.6 --opt look=-2.2,1.3,-1.2 --save report/mixed.png`.
- **Try the two balls:** `./build/imc --headless --opt brushr=0.12 --opt eye=-2.2,1.9,0.1 --opt pulledge=-0.9 --opt afterframes=600 --opt endeye=-2.2,2.5,0.3 --opt endlook=-2.2,1.4,-1.2 --save report/fused.png`.
- **Try it:** `./build/imc --opt scene=balls` and paint across a ball and off its edge, or headless `./build/imc --headless --opt eye=-1.6,1.5,0.8 --opt pulledge=1.4 --opt frames=120 --opt brushr=0.12 --save report/pulledge.png`, or `./build/imc --headless --opt pulls=4 --opt sculptr=0.18 --opt pulllen=0.45 --opt eye=-3.2,1.9,0.3 --opt look=-1.6,1.4,-1.2 --save report/sculpt.png`.

#### Design and ground

With no stroke file, the room starts already marbled, the way a marbler works a sheet (`src/utils/Design.h`). The *ground* is the ink before any stroke, and the *design* is ordinary strokes laid over it at start-up. Painting, undo, the bake and every method treat those strokes like painted ones.

- **Scale** (`--opt designscale=k`, default 3): every length below is multiplied by k, the ground's too, so the default room has broad bands and 48 cm cells that a painted cut shows up against. The lengths below are at k = 1, the original fine design, which hid a 3 cm cut almost completely.
- **Stone ground** (`--opt ground=stone`, battal): drops on a jittered 16 cm grid, each laid with a different head start and spreading at the same speed until it meets its neighbours. That is a weighted Voronoi, so the cell borders curve. A thin vein shows where two drops meet, and 30% of drops hold a smaller drop of another ink. Each surface has its own palette of four inks, with the first laid most (`mixwell_paint.glsl`).
- **Drops ground** (`--opt ground=drops`): the original scattered bullseyes, kept for the stroke-file scenes and every measurement made on them.
- **Recipes:** each one first rakes along u (alternating line strokes 0.5 m apart, r = 20 cm), which streaks the cells into bands.
  - `chevron` rakes back along v, half a pitch over.
  - `nonpareil` adds a fine comb (tines 4 cm apart).
  - `feather` adds a light rake back across the comb.
  - `swirl` skips the second rake and winds the bands into spirals of segment strokes (r = 10 cm, about one per 2.5 m²).
- **Gallery** (the default): back wall nonpareil, left wall feather, curved wall swirl, pillar nonpareil. The floor (chevron) and pedestal (chevron) are drawn as plain stone by default (`--opt plain=`); `plain=none` brings their designs back. The sphere gets one spiral per cube face instead, because rakes would break at the net's seams.

**Cost.** Rakes and combs are closed form per point. The swirls are chains of segment strokes, which cost more per pixel, so the gallery starts in `hybrid`: the design is baked at start-up (well under a second), and only new paint is evaluated directly. At the default scale the gallery is 526 strokes (1,647 at k = 1).

Measured on the default view (6650 XT, 720p, 4 spp):

| Method | Room pass, k = 3 | k = 1 |
| :- | :- | :- |
| direct | 6.7 ms | 7.2 ms |
| hybrid / select | 0.44 ms | 0.44 ms |
| baked | 0.05 ms | 0.08 ms |

**Reference.** The Python reference has the stone ground too (`mixwell_ref.py --ground stone`, `compare_view.py --ground stone`, both with `--ground-scale k` to match `designscale`, default 3). At k = 3 the ground alone matches at 44.5 dB (1 spp). The numbers below are at k = 1. Write the design out with `--opt savestrokes=f.txt`, then render it from the file with `--opt strokes=f.txt --opt ground=stone`. On the back wall (`--opt props=0`, matched 4 spp), GPU vs Python is 47.0 dB for the ground alone and 35.4 dB with the nonpareil design. On the same strokes, the drops ground gives 41.3 dB. The differences are isolated pixels on ink edges, where float32 and float64 round to opposite sides, and the combed stone has many more edges.

#### Binned walk

Undo strokes through the stroke grid rather than looping over all of them:

```glsl
StrokeCursor c = strokeCursor();
Stroke s;
while (nextStroke(c, p, s)) p += reverseDrift(s, p);   // newest to oldest, following p
```

Each surface's tray has a grid (`src/utils/StrokeGrid.h`, rebuilt on the CPU when strokes change).
- **What a cell lists:** oldest first, the strokes that can move a point inside it. For a segment stroke, that's any cell within 10·r + 1 mm of it, where 10·r is the reach of `rdSegment`'s mask. Line and comb strokes are listed in every cell of their surface.
- **How the walk follows the point:** undoing a stroke moves the point, so the walk always reads the list of the cell the point is in now, resuming below the last stroke it applied.
- **Exactness:** a stroke missing from that list contributes exactly zero there, so the output is bit-identical to `--opt binning=0`.

### Bake and hybrid

Strokes `[0, baked)` can be rendered into one mipmapped sRGB atlas. Each surface gets a region of the atlas covering its tray plus 0.5 m, at 256 texels/m by default. The regions are skyline-packed, trying every atlas width on the 64-texel grid and a few orders, and the smallest atlas wins: the default room's atlas is 3392 x 7040, 91% of it regions (121 MB with mips; the earlier shelf packing used 62% and 178 MB). The room samples the atlas with 16x anisotropic filtering.
- **direct:** `marble()` evaluates every stroke for every pixel.
- **baked:** the room reads the atlas only, and every stroke is baked as it is made.
- **hybrid:** `marble()` walks only the recent strokes `[baked, count)`, then reads the atlas at the point it ends on. Once more than `recent` strokes are waiting, the rest are baked.
- **select:** decided per pixel. A pixel smaller than half a bake texel (`bakeTexelMetres()`) would see the bake magnified, so it is drawn direct. A pixel at least one texel wide is drawn hybrid. In between, `marble()` cross-fades the two, so switching never pops. Baking works as in hybrid.

Moving `baked` changes the atlas only inside the reach of the strokes it crosses, so only those 64 x 64 tiles are re-baked (`src/utils/BakeAtlas.h`). Their mips are rebuilt only under those tiles (`generateMipsIn()`): 64 x 64 cells per level while levels halve exactly, then whole levels from the first odd one.

### Surface cache (accum) and TAA

**accum** is the hybrid plus a surface cache (`shaders/accum.glsl`), which fixes the hybrid's weak spot at close range: there the bake is magnified.
- **What's cached:** the marbling of the baked strokes, at finer than the bake, only where a pixel is smaller than a bake texel.
- **Cells:** cells live in a hash table keyed by (surface, level, cell). A cell's edge is the pixel footprint rounded to a power of two (0.25 mm · 2^level), but always finer than a bake texel: where a pixel is between about 0.7 and 1 texel, rounding would give texel-sized cells, so the next finer level is used. (Before 2026-12-01 accum turned off there, leaving the bake magnified on much of the floor.)
- **What a cell holds:** the sum and count of exact samples at random points inside it, so its mean is the box-filtered marbling over the cell.
- **Filling:** each frame, a share of 8 x 8 pixel blocks undo the recent strokes from a random point in each pixel and add one sample to the cell it lands in, until the cell has `accumcap`.
  - Blocks rather than single pixels, because a GPU wave runs as long as its slowest lane. Scattered single pixels made nearly every wave pay for a direct sample: 24 ms instead of 9.9 ms on a back-1000 close-up at a 25% rate.
  - The share is steered each frame from the room pass's GPU time towards `--opt accumms` (default 4 ms). It is cut in proportion when over the target and grows 10% a frame under it, so a dense close-up converges more slowly instead of slowing the frame.
- **Display:** recent strokes are undone exactly, then the cells are read with a count-weighted bilinear blend, with the bake counting as `accumprior` samples. A view starts at the bake and sharpens with no pops.
- **Cell size from the warped footprint:** cells are sized to the pixel's footprint where it lands once the recent strokes are undone, not on screen. Recent strokes can stretch it a lot: a rake compresses paint into fine lines. Sized on screen, a sphere close-up under the feather recipe's last rakes aliased and scored 24.8 dB against hybrid's 29.0. Sized after the warp it scores 31.4.
- **Stratified samples:** a cell's n-th sample goes to the n-th point of an R2 sequence with a per-cell random offset (+0.3 dB on a wall close-up).
- **Cost:** on the 1080p walk, about 2 ms of frame time over the hybrid (median 2.9 against 0.9 ms; p99 5.2–7.1 ms still, 5.7–10.3 ms painting). Before the 2026-12-01 fixes it was 0.3–0.5 ms. At 720p it is about 0.6 ms over.
- **Locality:** cells are hashed in 4 x 4 blocks to adjacent slots, so a bilinear read touches one or two cache lines.
- **Invalidation:** the baked marbling changes only where the atlas is re-baked. The CPU bumps a per-tile epoch for those tiles and their neighbours, and a slot with an old epoch counts as empty, so painting never ghosts.
- **Eviction:** slots unused for 600 frames can be reclaimed.
- **Refinement (experimental, off):** with `--opt accumrefine=1` a full cell passes further samples on to the half-size cell under the same point, whose estimate starts from the coarser one. It was the planned way to get finer cells only where they converge. Measured, it gains at most 0.2 dB and keeps the room pass at 4–5 ms: one sample a pixel read from cells finer than a pixel is slightly aliased against the box-filtered reference, so pixel-sized cells are already the best (`docs/LOG.md`, 2026-12-01).

**TAA** (`--opt taa=1`, `shaders/taa.frag`) is the comparison baseline, in its common form:
- The room is rendered with a sub-pixel jitter into scene textures (colour and world position).
- The history is fetched along the motion between the unjittered cameras, clamped to the 3 x 3 neighbourhood's colour range, and blended at `taaalpha`. A still camera reads its history texel for texel.
- A present pass copies the history to the target under the crosshair.
- The extra passes cost about 0.08 ms at 720p.

**Bake budget.** Forward moves (painting, the hybrid's re-bakes) go through a per-frame budget: `--opt bakems` (4 ms of bake pass a frame by default), or a fixed `--opt bakebudget` tiles a frame:
- **Staging.** The tiles a move reaches are baked at the new boundary into a separate 2048² staging texture (1,024 tiles), N a frame. The room keeps reading the old atlas, which still matches the old `baked`, so every frame is exact.
- **Flip.** The frame the last tile is done copies them all into the atlas (one `vkCmdCopyImage`, about 0.05 ms), and `baked` moves in that same frame. Each tile is baked once.
- **Waiting.** Strokes that arrive meanwhile stay direct. The next move starts when this one lands.
- **Catching up.** A large batch at a small budget can take hundreds of frames, and the direct window keeps growing behind it. Once more than 4 x `recent` strokes wait, the budget grows by one more budget for every `recent` further strokes, up to `--opt bakecatchup` times (default 4). Normal painting at the default 4 ms never reaches the threshold.
- **Immediate moves.** Backward moves (undo, clear), B, start-up, and moves reaching more tiles than staging holds bake every tile at once, as before.
- **Time budget.** A tile's cost depends on how many strokes its texels walk, and that varies about 15× across a scene. So each tile gets a weight: 4, plus the mean stroke-list length of the stroke-grid cells under it (one cell a tile at the defaults). Each frame stages tiles in order until their weight times the cost of a unit of weight would pass the budget, always staging at least one. The cost of a unit of weight comes from the GPU timestamps of frames that only staged tiles: the bake time over the weight staged. The estimate rises faster than it falls.
- **Self-test.** `--opt bakecheck=1` runs the budgeted path and compares every mip level against a full bake with full mips.

Painting 94 segments over back-1000 in hybrid (6650 XT, 720p, `--opt paint=1`):

| Budget | Frame median | Frame p99 | Bake pass p99 | Most strokes drawn direct |
| :- | :- | :- | :- | :- |
| none (all at once) | 0.28 ms | 17.2 ms | 110 ms | 8 |
| 8 tiles | 0.28 ms | 8.5 ms | 8.4 ms | 19 |
| 16 tiles | 0.28 ms | 12.5 ms | 14.2 ms | 14 |
| 4 ms (default) | 2.85 ms | 4.9 ms | 4.7 ms | 30 |
| 8 ms | 0.28 ms | 9.1 ms | 8.9 ms | 15 |

- **Where tiles are cheap.** Painting on an empty wall with the 4 ms budget, a move lands in 10 bake frames rather than 27 with 8 tiles, because the time budget stages more tiles a frame there.
- **Batch size limits the time budget.** At 2 ms, the first move in this run is about 237 dense tiles: it also bakes 8 long strokes left over from loading. Without catching up it takes most of the run, and up to 93 strokes wait as direct strokes behind it. With catching up (reaching 3.4x), at most 51 wait, 82 of the 94 segments reach the bake (median 36 frames after being painted, against 1 stroke after 205), and frame p99 goes from 4.4 to 6.2 ms.

For `marble()` (`shaders/bake.glsl`, `strokes.glsl`):

```glsl
uint renderMethod();   // METHOD_DIRECT / METHOD_BAKED / METHOD_HYBRID / METHOD_SELECT
uint bakedCount();     // strokes [0, bakedCount()) are in the atlas
StrokeCursor strokeCursorRange(uint lowest, uint below);   // walk only lowest <= index < below
bool bakeCovers(vec2 trayUV);                             // the atlas has this point for drawSurface()
vec3 sampleBake(vec2 trayUV, vec2 dUVdx, vec2 dUVdy);     // linear RGB, filtered over the footprint
float bakeTexelMetres();                                  // one bake texel on drawSurface()'s tray
```

The bake pass (`bake.vert` / `bake.frag`) calls `marbleRange(trayUV, dUVdx, dUVdy, 0, bakeTo)`, where `bakeTo` is a push constant: `baked` for the atlas, the batch's boundary for staging. It does this with a one-texel footprint when `marble.glsl` defines `MARBLE_HAS_RANGE`; otherwise it falls back to `marble()`.

Stroke files are plain text, one stroke a line: `surface brush ax ay bx by r extra`. Use them for repeatable scenes, for example the 10 / 100 / 1,000-stroke evaluation runs.

## Evaluation

`reference/evaluate.py` runs the measurements for the success criteria and the report:
- **walk:** the scripted walk per method, still and while painting.
- **scaling:** 10 / 100 / 1,000 strokes.
- **motion:** quality at each keyframe after walking there, per run (accum and TAA included).
- **converge:** quality over frames held still, and flicker, for accum (also with half-pixel cells, and refined) and TAA.
- **topology:** the topology ablation. Each surface alone (`--opt solo`), framed to fill the view, all with the same recipe (`feather`). For every method: quality after 64 frames held against 256 spp, room pass per covered megapixel, and frame p99 while painting. `--solos` picks surfaces.
- **repeat:** the still walk 5 times per run, for run-to-run spread.
- **res1440:** the still walk at 2560x1440.
- **`--tag name`:** results and figures for another GPU go to their own subfolders.
- **Other options:** `--reps n` (repeat suite runs per configuration, default 5), `--quality-size WxH` (quality runs, default 1280x720; truth is 256 spp), `--quality-frames n` (timed frames per quality render, default 20), `--timeout s` (seconds per engine run, default 900), `--imc path` (the engine binary, default `build/imc`).
- **quality:** PSNR and FLIP against a 256-spp reference at the walk's keyframes, plus a samples-per-pixel ablation.
- **ablate:** the hybrid recent window, the bake budget, and binning.
- **plots:** draws the figures.

It writes CSVs to `reference/results/eval/` and figures to `docs/figures/`. Use the venv for FLIP:

```sh
python3 -m venv --system-site-packages .venv && .venv/bin/pip install flip-evaluator
.venv/bin/python reference/evaluate.py walk scaling quality ablate plots   # about 15 min
```

Results and their interpretation are in [docs/LOG.md](docs/LOG.md), the project log. Each piece of work gets a dated entry there with its results.

## Hardware tested

| GPU | Driver | Vulkan | CPU, OS |
| :- | :- | :- | :- |
| AMD Radeon RX 6650 XT, 8 GB (RADV NAVI23) | Mesa 26.2.3 (results up to 2026-10-25), Mesa 26.2.6 (results from 2026-11-30) | 1.4.354 | Intel Core i5-12400F, 16 GB, CachyOS (Linux 7.3) |
| Intel Arc (Core Ultra 125H iGPU) | not measured yet | | second machine |

Toolchain used: GCC 16.2, CMake 4.5, glslc (shaderc 2026.4), Python 3.14 with numpy, Pillow, matplotlib and flip-evaluator.

## Reproducing the results

1. **Build and check:**

   ```sh
   make imc TYPE=Debug ARGS="--headless --opt bakecheck=1"        # Debug: validation layers on
   VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true ./build/imc --headless --opt method=accum --opt walk=1 --opt paint=1 --opt frames=60
   make imc ARGS="--headless --save report/room.png"              # back to Release before timing anything
   ```

   - The Debug runs should print no validation messages, and `bakecheck` should end in `PASS`.
   - `make` builds into `build/` for either type, so time only after the Release rebuild.

2. **Datasets.** Every scene is generated or checked in, with no downloads:
   - **gallery:** the default room. Its strokes come from `src/utils/Design.cpp`; write them out with `--opt savestrokes=f.txt`.
   - **back1000 / back10 / back100:** `reference/gen_strokes.py --layout back --count N --seed 0`. `reference/evaluate.py` writes these to `report/eval/work/back_N.txt` itself.
   - **test_strokes:** `reference/test_strokes.txt`, a small scene for the Python reference.

3. **Evaluation:**

   ```sh
   python3 -m venv --system-site-packages .venv && .venv/bin/pip install flip-evaluator
   .venv/bin/python reference/evaluate.py walk scaling quality motion converge ablate repeat res1440 topology plots
   ```

   Without `topology` this takes about 45 min on the 6650 XT. `topology` has not been timed yet. CSVs go to `reference/results/eval/`, figures to `docs/figures/`, and the interpretation is in `docs/LOG.md`.

4. **GPU vs the Python reference:** `reference/compare_view.py`; see its docstring for the commands.

5. **Another GPU** (for example the Intel Arc 125H machine), into its own folders:

   ```sh
   make imc ARGS="--headless"     # build and check that it runs; note the gpu line it prints
   .venv/bin/python reference/evaluate.py walk scaling res1440 repeat plots --tag arc --scenes gallery back1000 --size 1920x1080
   ```

   - Results go to `reference/results/eval/arc/` and figures to `docs/figures/arc/`. Every CSV row records the GPU name.
   - On a slower GPU, add `--frames 300` to halve the time.
   - For the record, also send `vulkaninfo --summary` (driver and Vulkan version).

## Credits, licenses, AI use

- `src/core/`, `src/utils/`, the CMake/Make scripts and `shaders/params.glsl` / `fullscreen.vert` come from the 2110479 Lab 08 framework. The changes are:
  - IMC-specific trimming
  - a first-person camera
  - `arcWall()`
  - a warning when validation layers are missing
- `shaders/mixwell_brush.glsl`, `shaders/mixwell_segment.glsl` (a copy of its segment integrator with a step parameter), and the brush maths ported in `reference/mixwell_ref.py`: from the Mixwell release, MIT, (c) 2026 Doug L. James and Ethan James, github.com/dougjam/mixwell-2026 @ cd55250. The SPDX header is kept in the GLSL files.
- lowbias32 integer hash (in `shaders/mixwell_paint.glsl`): Chris Wellons, hash-prospector (public domain).
- stb_image / stb_image_write: public domain / MIT (`external/stb-LICENSE.txt`).
- The Mixwell MIT licence text: `external/mixwell-LICENSE.txt`.
- flip-evaluator (NVIDIA FLIP, BSD-3-Clause): used only by the evaluation scripts, installed from PyPI into `.venv`, not bundled.

**Assets and ethics.**
- **No third-party assets.** All geometry is generated in code (`src/utils/Mesh.cpp`). The marbling is computed from strokes. The palettes and designs were chosen by us (`mixwell_paint.glsl`, `Design.cpp`).
- **No game, film or scanned content.** The *Demon Slayer* Infinity Castle is mood inspiration for the theme only: no model, texture or image from it, or from any other game or film, is used. Concept images in the proposal that came from third-party art are mood references only and are not part of this repository.
- **No personal data.** The app records only mouse strokes on its own walls.

**AI use.** Claude Code was used throughout, for code, runs and documentation. [docs/AI_USE.md](docs/AI_USE.md) lists what it did, how each part was checked, and every correction made to AI-written code.
