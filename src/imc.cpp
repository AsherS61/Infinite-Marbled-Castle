#include "core/Frame.h"
#include "core/Geometry.h"
#include "core/PassTimer.h"
#include "core/Sampler.h"
#include "core/Timer.h"
#include "utils/BakeAtlas.h"
#include "utils/Color.h"
#include "utils/CubeSeams.h"
#include "utils/Design.h"
#include "utils/Painter.h"
#include "utils/Sculpt.h"
#include "utils/Stroke.h"
#include "utils/StrokeGrid.h"
#include "utils/image.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

static constexpr float ROOM     = 8.0f;  // floor is ROOM x ROOM metres, centred on the origin
static constexpr float HEIGHT_M = 4.0f;
static constexpr float FOV_DEG  = 70.0f;
static constexpr float NEAR     = 0.05f;
static constexpr float FAR      = 100.0f;
static const glm::vec4 SKY(0.62f, 0.71f, 0.82f, 1.0f);

static constexpr float PI = 3.14159265358979f;

static constexpr float LOOK_AO       = 1.0f;   // studio look: ambient occlusion strength (--opt ao=)
static constexpr float LOOK_GLOSS     = 0.25f; // studio look: strength of the key light's glint on the ink (--opt gloss=)
static constexpr float LOOK_RELIEF_MM = 2.0f;  // studio look: raised-ink height of the lightest ink, mm (--opt relief=)
static constexpr float LOOK_VIGNETTE = 0.35f;  // studio look: darkening at the frame's corners (--opt vignette=)

static constexpr std::uint32_t MAX_STROKES  = 16384;
static constexpr float         TINE_RADIUS  = 0.03f;  // metres: the brush of headless runs, the paint benchmarks (--opt brushr=)
static constexpr float         BRUSH_RADIUS = 0.12f;  // metres: the window's starting brush ([ / ] change it)
static constexpr std::uint32_t RAKE_TINES   = 5;      // R's presets: a rake and a comb, both COMB_RADIUS * 2 wide
static constexpr std::uint32_t COMB_TINES   = 9;
static constexpr float         COMB_RADIUS  = 0.25f;
static constexpr float         BRUSH_STEP   = 1.25f;  // [ / ]: brush radius down / up by this factor
static constexpr float         BRUSH_MIN    = 0.005f;
static constexpr float         BRUSH_MAX    = 0.25f;
static constexpr float         MIN_STROKE   = 0.01f;  // metres: shorter drags are clicks, not strokes
static constexpr float         SEGMENT_LEN  = 0.03f;  // metres of drag per committed segment (--opt seglen=)
static constexpr float         PAINT_SPEED  = 0.015f; // headless --opt paint=1: metres of drag a frame
static const glm::vec2         PAINT_SIZE(0.6f, 0.4f);  // headless --opt paint=1: Lissajous half-extent, metres
static constexpr float         TIMELAPSE_SEC = 20.0f; // T in the window: seconds the time-lapse takes (--opt timelapsesec=)
// The ink ball (--opt inkball=n, I in the window).
static constexpr std::uint32_t INKBALL_STIRRERS        = 4;      // stirrers when I starts it without --opt inkball=
static constexpr std::uint32_t INKBALL_MAX_STIRRERS    = 8;
static constexpr float         INKBALL_TINE            = 0.05f;  // metres: a stirrer's tine radius (--opt inkballr=)
static constexpr float         INKBALL_SEGMENT         = 0.06f;  // metres of stirring per committed segment
static constexpr double        INKBALL_SPEED           = 0.5;    // rad/s around the ball (0.25 m/s at the equator)
static constexpr std::uint32_t INKBALL_RUN             = 1200;   // segments a run stirs before it stops (--opt inkballmax=)
static constexpr float         INKBALL_BULGE           = 0.2f;   // metres of bulge per unit of ink luminance (--opt inkbulge=)
static constexpr std::uint32_t INKBALL_SPHERE_SEGMENTS = 32;     // per cube face, so the bulge has vertices to move (--opt ballsegments=); 64 tripled the room pass while mixing
static constexpr double        INKBALL_STEP_S          = 1.0 / 60.0;  // stirring advances in steps of at most this
// The ball mixer (J, --opt mixballs=1): a comb spinning over both balls (BallMixer below).
static constexpr std::uint32_t MIX_TINES   = 10;     // two arms of five
static constexpr float         MIX_INNER   = 0.2f;   // metres from the spin axis to an arm's first tine
static constexpr float         MIX_GAP     = 0.2f;   // metres between an arm's tines
static constexpr float         MIX_SLIDE   = 0.12f;  // metres the comb slides in and out along its arms
static constexpr double        MIX_SLIDE_S = 5.0;    // seconds the slide takes, in and out
static constexpr double        MIX_TURN_S  = 8.0;    // seconds a turn takes
static constexpr double        MIX_RUN_S   = 16.0;   // seconds a run lasts (J again stops it sooner)
static constexpr float         MIX_TINE    = 0.08f;  // metres: a tine's radius (--opt mixtine=); thinner barely marks the room-scale design
static constexpr float         MIX_DROP    = 0.05f;  // metres: the radius of the drop a tine lays from the other ball (--opt mixdrop=)
// Sculpting the ball (src/utils/Sculpt.h): right-drag in the window, --opt pulls= headless.
static constexpr float         SCULPT_MIN_R   = 0.06f;  // metres: the grab radius is the brush's, at least this (--opt sculptr= fixes it)
static constexpr float         SCULPT_SCROLL  = 0.05f;  // metres the grip comes nearer per notch of the wheel
static constexpr float         SCULPT_NEAREST = 0.2f;   // metres: the grip comes no nearer than this
static constexpr float         SCULPT_MAX_DRAG = 0.1f;  // metres the grip moves a frame at most (it catches up over the next ones)
static constexpr float         SCULPT_STRETCH = 6.0f;   // a triangle stretches at most this many times its rest size (--opt sculptstretch=)
static constexpr float         SCULPT_SNAP    = 0.15f;  // metres: a grip held at its limit lets go once the crosshair is this far past it
static constexpr float         SCULPT_TENSION = 0.1f;   // surface tension: share of the way to the neighbours' mean a 60th of a second (--opt tension=)
static constexpr float         SCULPT_SETTLE  = 0.4f;   // seconds: held X eases the ball round with this time constant
static constexpr float         PULL_RADIUS    = 0.12f;  // --opt pulls=: the grab radius (--opt sculptr=)
static constexpr float         PULL_LENGTH    = 0.35f;  // --opt pulls=: metres each arm is pulled (--opt pulllen=)
static constexpr int           PULL_STEPS     = 40;     // --opt pulls=: drag samples an arm takes, like frames of a drag
// Contact between the two balls (--opt balls=2): each touch drops the other ball's ink.
static constexpr float         CONTACT_GAP    = 0.01f;  // metres: a ball is kept this far out of the other
static constexpr float         CONTACT_DROP_R = 0.06f;  // metres: the radius of the ink drop a touch lays (--opt contactdrop=)
static constexpr float         CONTACT_EVERY  = 0.25f;  // seconds between drops while the balls stay touching
static constexpr float         CONTACT_SOFT   = 0.06f;  // metres: a press gives way over this radius (Sculpt.h pushOut)
// The neck between the balls (Sculpt.h updateNeck): it forms where they come within
// FUSE_START and holds until they are pulled further apart than it reaches (FUSE_NECK).
static constexpr float         FUSE_START     = 0.02f;  // metres
static constexpr float         FUSE_NECK      = 0.10f;  // metres: the gap the neck reaches across (--opt neck=, at most 0.12)
static constexpr float         FUSE_RATE      = 0.15f;  // share of the way the neck eases to its shape in a 60th of a second
static constexpr float         FUSE_FIRST     = 0.03f;  // metres: the neck's reach as the balls first touch
static constexpr float         FUSE_MEET      = 0.015f; // metres: within this gap the balls meet, as they first touch,
static constexpr float         FUSE_MEET_WIDE = 0.02f;  //   and once the neck is open (--opt neckmeet=)
static constexpr float         FUSE_FILLET    = 0.06f;  // metres: the open neck's fillet (Sculpt.h NeckShape, --opt fillet=)
static constexpr float         FUSE_CALM_IN   = 0.12f;  // metres: the open neck calms the ink bulge fully within this of its middle,
static constexpr float         FUSE_CALM_OUT  = 0.25f;  //   and not at all past this (as it first touches: NeckShape's own)
static constexpr float         FUSE_BLEND_EVERY = 1.0f / 30.0f;  // seconds: the cross-fade is found at most this often (it moves slowly)
static constexpr float         FUSE_BLEND     = 0.06f;  // metres: the join's cross-fade reaches this far from the other ball (--opt fuseblend=, 0: none)
// The bridge between joined balls (Sculpt.h makeBridge; --opt bridge=0: the neck pulls them
// into each other instead): a rolling-ball fillet of radius BRIDGE_RADIUS (from BRIDGE_FIRST
// as they first touch, over FUSE_GROW_S); pulled apart it thins, its waist drawn in by up to
// BRIDGE_PINCH as the gap nears the neck's reach.
static constexpr float         BRIDGE_FIRST   = 0.004f;
static constexpr float         BRIDGE_RADIUS  = 0.04f;  // --opt bridgeradius=
static constexpr float         BRIDGE_REACH   = 0.25f;
static constexpr float         BRIDGE_PINCH   = 0.8f;
static constexpr float         FUSE_GROW_S    = 0.8f;   // seconds the neck takes to open to its full reach (--opt fusegrow=, 0: at once)
// Their ink running together through the neck (Pouring below).
static constexpr float         POUR_S         = 3.0f;   // seconds of pouring, once it starts (--opt pour=, 0: none)
static constexpr float         POUR_DELAY     = 0.8f;   // seconds after joining it starts: once the neck is open (FUSE_GROW_S)
static constexpr float         POUR_EVERY     = 0.15f;  // seconds between pours, which take turns: one way, then the other
static constexpr float         POUR_FLOW_S    = 0.6f;   // seconds a pour's tines take to run their length
static constexpr float         POUR_LEN       = 0.25f;  // metres each tine runs: in to the join on one ball, out of it on the other
static constexpr float         POUR_TINE      = 0.06f;  // metres: the tines' radius
static constexpr float         POUR_DROP      = 0.07f;  // metres: the radius of the drop of the giving ball's ink (--opt pourdrop=)
static constexpr float         POUR_RIM_BAND  = 0.04f;  // metres: Sculpt.h neckRim's band (over the 2.5 cm vertex spacing)
static constexpr float         POUR_STEP      = 0.01f;  // metres between the points of a tine's path

static constexpr float         DESIGN_SCALE = 3.0f;   // the gallery and stone ground, this many times the original size (--opt designscale=)
static constexpr float         CELL_SIZE    = 0.25f; // metres: stroke grid cell edge (--opt cell=)

static constexpr float         BAKE_RES      = 256.0f;  // bake texels per metre (--opt bakeres=)
static constexpr float         BAKE_MARGIN   = 0.5f;    // metres baked around each tray
static constexpr std::uint32_t BAKE_MAX_SIDE = 8192;    // atlas width limit, texels
static constexpr std::uint32_t HYBRID_RECENT = 8;       // hybrid: strokes kept direct (--opt recent=)
static constexpr float         BAKE_MS       = 4.0f;    // ms of bake pass a frame when the boundary moves (--opt bakems=)
static constexpr float         BAKE_CATCHUP  = 4.0f;    // most the bake budget grows by while catching up (--opt bakecatchup=)
static constexpr float         AUTO_CATCHUP  = 1.5f;    // the catch-up's most while the stirrers or the mixer run (--opt autocatchup=)
static constexpr float         SETTLE_S      = 0.5f;    // walls / balls: still this long, the recent strokes are baked too (--opt settle=)
static constexpr double        TILE_BASE     = 4.0;    // a bake tile's weight with no strokes, in strokes walked
static constexpr double        UNIT_MS_GUESS = 0.015;   // ms per unit of tile weight until one is measured
static constexpr std::uint32_t STAGING_SIDE  = 2048;    // texels: the budgeted bake's staging texture (1024 tiles)

static const char* METHOD_NAMES[METHOD_COUNT] = { "direct", "baked", "hybrid", "select", "accum" };

static constexpr std::uint32_t MARBLE_DEFAULT_GRID    = 2;  // marble()'s n x n grid when knob = 0
static constexpr std::uint32_t MARBLE_HYBRID_MAX_GRID = 4;  // MW_HYBRID_MAX_GRID: hybrid/select cap

static constexpr std::uint32_t TIMED_PASSES  = 8;
// The accum method's surface cache (shaders/accum.glsl); --opt accumslots / accumcap /
// accumms / accumrate / accumcell / accumprior / accumbias / accumrefine / accumrefineprior
// override these.
static constexpr std::uint32_t ACCUM_SLOTS_LOG2 = 22;       // 4M slots x 32 bytes = 128 MB
static constexpr std::uint32_t ACCUM_CAP        = 32;       // samples a cell takes
static constexpr float         ACCUM_MS         = 4.0f;     // room pass the fill rate is steered to (--opt accumms=)
static constexpr float         ACCUM_RATE_MAX   = 0.5f;     // share of 8 x 8 pixel blocks adding a sample a frame
static constexpr float         ACCUM_RATE_MIN   = 1.0f / 256.0f;
static constexpr float         ACCUM_RATE_START = 1.0f / 16.0f;
static constexpr float         ACCUM_CELL       = 0.00025f; // metres: cell edge at level 0
static constexpr std::uint32_t ACCUM_LEVELS     = 8;
static constexpr float         ACCUM_PRIOR      = 2.0f;     // the bake's weight in a cell, in samples
static constexpr std::uint32_t ACCUM_REFINE     = 0;        // finer levels a full cell refines into (--opt accumrefine=)
static constexpr float         ACCUM_REFINE_PRIOR = 4.0f;   // the coarser estimate's weight in a finer cell, in samples
static constexpr std::uint32_t ACCUM_HEADER     = 12;       // words before the tile epochs
static constexpr float         TAA_ALPHA     = 0.1f;  // TAA: the new frame's weight (--opt taaalpha=)
static constexpr std::uint32_t TIMED_FRAMES  = 240;  // headless: frames measured per pass (--opt frames=)
static constexpr double        TITLE_EVERY_MS = 500.0;

// One surface of the room: a run of the room mesh's indices with its own tray uv.
struct Surface {
  const char*   name       = "";
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
  glm::vec2     traySize{0.0f};  // metres: the tray spans [0, traySize]
};

struct Room {
  Mesh                 mesh;
  std::vector<Surface> surfaces;
};

// Showcase objects (--opt props=0 leaves them out, for the original 4-surface room).
static constexpr float     PEDESTAL_R = 0.3f;  // metres
static constexpr float     PEDESTAL_H = 1.0f;
static constexpr float     SPHERE_R   = 0.5f;
// The balls' orbit viewer (window): nearest and furthest the eye comes to the point between
// the balls. At the nearest, a side view still clears a bulging ball (1.1 m out, plus ink).
static constexpr float     ORBIT_NEAREST  = 1.2f;
static constexpr float     ORBIT_FURTHEST = 6.0f;
static constexpr std::uint32_t SPHERE_SEGMENTS = 16;  // per cube face
static constexpr float     PILLAR_R   = 0.35f;
static const glm::vec3     PEDESTAL_AT(-1.6f, 0.0f, -1.2f);  // floor point under the sphere
static const glm::vec3     PILLAR_AT(2.4f, 0.0f, -2.2f);
// --opt balls=2 (the room's default): a second ball on its own pedestal, this far along x
// from the first, so the two stand 20 cm apart (look.glsl's LK_BALL2).
static constexpr float     BALL2_SHIFT = -1.2f;
// The scenes (--opt scene=, params.scene.x).
static constexpr std::uint32_t SCENE_ROOM  = 0;  // everything together, the balls on pedestals
static constexpr std::uint32_t SCENE_WALLS = 1;  // the floor and the three walls
static constexpr std::uint32_t SCENE_BALLS = 2;  // the two balls, floating in a dark void

// A test room: floor, a flat back wall, a flat left wall and a curved right wall, then
// (with props) a cube-sphere on a cylinder pedestal and a floor-to-top cylinder pillar, and with
// balls = 2 a second ball ("sphere2", surface 7) whose pedestal is part of the pedestal surface.
// Every surface's uv is its unrolled tray position in metres. New surfaces go after the
// walls, so stroke files keep their surface ids.
static Room buildRoom(bool props, std::uint32_t sphereSegments, std::uint32_t balls) {
  // A quarter cylinder whose ends meet the back corners at (ROOM/2, +-ROOM/2) bulges out
  // to x = radius, so the floor is sized to reach under it.
  float radius = ROOM / 2.0f * std::sqrt(2.0f);
  Room  room{};
  auto  add    = [&](const char* name, const Mesh& part) {
    std::uint32_t first = append(room.mesh, part);
    glm::vec2     tray(0.0f);
    for (const Vertex& v : part.vertices) tray = glm::max(tray, v.uv);
    room.surfaces.push_back({ name, first, static_cast<std::uint32_t>(part.indices.size()), tray });
  };
  add("floor", plane(2.0f * radius, 2.0f * radius));

  Mesh wall = quad(ROOM, HEIGHT_M);
  for (Vertex& v : wall.vertices) v.uv *= glm::vec2(ROOM, HEIGHT_M);

  glm::mat4 back = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, HEIGHT_M / 2.0f, -ROOM / 2.0f));
  add("back wall", transformed(wall, back));

  glm::mat4 left = glm::translate(glm::mat4(1.0f), glm::vec3(-ROOM / 2.0f, HEIGHT_M / 2.0f, 0.0f)) *
                   glm::rotate(glm::mat4(1.0f), PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  add("left wall", transformed(wall, left));

  glm::mat4 right = glm::rotate(glm::mat4(1.0f), -PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  add("curved wall", transformed(arcWall(radius, PI / 2.0f, HEIGHT_M, 48), right));
  if (!props) return room;

  // The sphere sinks onto the pedestal until its cross-section at the pedestal's top is a
  // little wider than the pedestal, so the open top is hidden inside it. Turned half a turn,
  // the net's outer seam faces the back wall rather than the default camera.
  float     sink   = std::sqrt(SPHERE_R * SPHERE_R - (PEDESTAL_R + 0.02f) * (PEDESTAL_R + 0.02f));
  auto      ballAt = [&](glm::vec3 shift) {
    return glm::translate(glm::mat4(1.0f), PEDESTAL_AT + shift + glm::vec3(0.0f, PEDESTAL_H + sink, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), PI, glm::vec3(0.0f, 1.0f, 0.0f));
  };
  glm::vec3 shift2(BALL2_SHIFT, 0.0f, 0.0f);
  add("sphere", transformed(cubeSphere(SPHERE_R, sphereSegments), ballAt(glm::vec3(0.0f))));
  Mesh pedestals = transformed(cylinder(PEDESTAL_R, PEDESTAL_H, 32), glm::translate(glm::mat4(1.0f), PEDESTAL_AT));
  if (balls >= 2)
    append(pedestals, transformed(cylinder(PEDESTAL_R, PEDESTAL_H, 32), glm::translate(glm::mat4(1.0f), PEDESTAL_AT + shift2)));
  add("pedestal", pedestals);
  add("pillar", transformed(cylinder(PILLAR_R, HEIGHT_M, 48), glm::translate(glm::mat4(1.0f), PILLAR_AT)));
  if (balls >= 2) add("sphere2", transformed(cubeSphere(SPHERE_R, sphereSegments), ballAt(shift2)));

  return room;
}

// --opt solo= views: each surface alone, framed from inside the room.
struct SoloView {
  const char* alias;
  const char* surface;
  glm::vec3   eye, look;
};
// Each is framed so the surface fills most of the frame, from 1-2.5 m (props closer, being small).
static const SoloView SOLO_VIEWS[] = {
  { "floor", "floor", { 0.0f, 2.2f, 1.0f }, { 0.0f, 0.0f, -1.2f } },
  { "back", "back wall", { 0.0f, 2.0f, -1.5f }, { 0.0f, 2.0f, -4.0f } },
  { "left", "left wall", { -1.5f, 2.0f, 0.0f }, { -4.0f, 2.0f, 0.0f } },
  { "curved", "curved wall", { 2.5f, 2.0f, 0.0f }, { 5.0f, 2.0f, 0.0f } },
  { "sphere", "sphere", { -1.6f, 1.45f, -0.25f }, { -1.6f, 1.384f, -1.2f } },
  { "pedestal", "pedestal", { -1.6f, 0.6f, -0.1f }, { -1.6f, 0.5f, -1.2f } },
  { "pillar", "pillar", { 2.4f, 2.0f, -1.2f }, { 2.4f, 2.0f, -2.2f } },
  { "sphere2", "sphere2", { -2.8f, 1.45f, -0.25f }, { -2.8f, 1.384f, -1.2f } },
};

// What the crosshair points at: the ray through the centre of the screen.
// Returns (tray uv, surface id, AIM_HIT), or all zeros when it points at the sky.
static void printPassTable(const PassTimer& timer) {
  std::cout << label("gpu passes") << "ms per pass over the last " << timer.window << " frames\n"
            << indent() << "pass          median      p99\n";
  for (const PassStats& p : passStats(timer))
    std::cout << indent() << std::left << std::setw(12) << p.name << std::right << std::setw(8)
              << p.medianMs << " " << std::setw(8) << p.p99Ms << "\n";
  std::cout << std::flush;
}

static std::string passTitle(const PassTimer& timer) {
  std::ostringstream title;
  title << std::fixed << std::setprecision(3) << "Infinite Marbled Castle";
  for (const PassStats& p : passStats(timer))
    title << "  |  " << p.name << " " << p.medianMs << " ms (p99 " << p.p99Ms << ")";
  return title.str();
}

// `world`, when given, gets the hit point in world space, and `ray` the raycast's hit.
static glm::vec4 aimAt(const Room& room, const FlyCamera& cam, glm::vec3* world = nullptr, RayHit* ray = nullptr) {
  RayHit hit{};
  if (!raycast(room.mesh, cam.eye(), cam.forward(), hit)) return glm::vec4(0.0f);
  if (world != nullptr) *world = cam.eye() + hit.t * cam.forward();
  if (ray != nullptr) *ray = hit;
  std::uint32_t first = hit.triangle * 3;
  for (std::size_t s = 0; s < room.surfaces.size(); ++s)
    if (first >= room.surfaces[s].firstIndex &&
        first < room.surfaces[s].firstIndex + room.surfaces[s].indexCount)
      return glm::vec4(hit.uv, static_cast<float>(s), AIM_HIT);
  return glm::vec4(0.0f);
}

// The scripted walk (--opt walk=1, --opt walkat=t): a closed loop through the room, the same
// every run, past every kind of surface at overview and close-up distances. Keyframes are
// (eye, point looked at) in metres, joined by a closed Catmull-Rom spline at even time steps.
struct WalkKey {
  glm::vec3 eye;
  glm::vec3 look;
};
static const WalkKey WALK[] = {
  { { 0.0f, 1.6f, 3.0f }, { 0.0f, 1.4f, -4.0f } },   // overview of the back wall (the default view)
  { { 0.0f, 1.7f, -2.6f }, { 0.0f, 1.7f, -4.0f } },  // back wall, 1.4 m
  { { -0.4f, 1.6f, 0.2f }, { -1.6f, 1.4f, -1.2f } }, // the sphere on its pedestal
  { { -2.6f, 1.6f, 0.5f }, { -4.0f, 1.5f, 0.5f } },  // left wall, 1.4 m
  { { -1.0f, 1.4f, 2.5f }, { 1.5f, 0.0f, -0.5f } },  // the floor, looking down across it
  { { 2.2f, 1.6f, 0.5f }, { 5.0f, 1.6f, -0.5f } },   // curved wall, about 2.5 m
  { { 1.0f, 1.6f, -0.4f }, { 2.4f, 1.4f, -2.2f } },  // the pillar
};
static constexpr std::size_t WALK_KEYS = sizeof(WALK) / sizeof(WALK[0]);

// The pose at walk time t (wraps; 0 and 1 are the first keyframe).
static WalkKey walkPose(float t) {
  t         = t - std::floor(t);
  float     f = t * WALK_KEYS;
  auto      k = static_cast<std::size_t>(f);
  float     u = f - static_cast<float>(k);
  auto at = [&](std::size_t i) { return WALK[(k + i + WALK_KEYS - 1) % WALK_KEYS]; };
  auto spline = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3) {
    return 0.5f * (2.0f * p1 + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u * u +
                   (3.0f * p1 - p0 - 3.0f * p2 + p3) * u * u * u);
  };
  return { spline(at(0).eye, at(1).eye, at(2).eye, at(3).eye),
           spline(at(0).look, at(1).look, at(2).look, at(3).look) };
}

// The default room's design: a different classic recipe on each surface (src/utils/Design.h).
static void addGallery(std::vector<Stroke>& out, const Room& room, float scale) {
  for (std::uint32_t s = 0; s < room.surfaces.size(); ++s) {
    std::string name = room.surfaces[s].name;
    glm::vec2   tray = room.surfaces[s].traySize;
    if (name == "sphere" || name == "sphere2") {
      // Rakes would break at the cube edges that aren't neighbours in the net, so each face
      // gets a swirl of its own, kept inside the face.
      float           side    = PI * SPHERE_R / 2.0f;
      const glm::vec2 cells[] = { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 }, { 3, 0 }, { 3, 2 } };
      for (std::uint32_t f = 0; f < 6; ++f)
        // The face fixes the swirl's size, so a larger scale means a wider drag, fewer turns.
        addSpiral(out, s, (cells[f] + 0.5f) * side, 0.42f * side, std::max(1.5f, 4.0f / scale), 0.03f * scale,
                  (f % 2 == 0) == (name == "sphere"));
      continue;
    }
    const char* recipe = name == "floor"       ? "chevron"
                       : name == "back wall"   ? "nonpareil"
                       : name == "left wall"   ? "feather"
                       : name == "curved wall" ? "swirl"
                       : name == "pedestal"    ? "chevron"
                                               : "nonpareil";
    addRecipe(out, s, tray, recipe, s, scale);
  }
}

// The ink ball (--opt inkball=n, I in the window): n stirrers drag a tine around the sphere on
// their own, the way a marbler stirs a tray, so the ball keeps mixing while you watch. They
// paint through the same Painter as the player (chained segments plus a live tail), so the
// ball is ordinary strokes on the sphere's tray: every method, the bake and undo treat them
// like painted ones. With --opt inkball= the sphere is also finer and bulges with its ink
// (room.vert).
//
// Each stirrer follows a path on the ball, in the sphere's own frame (cubeSphereUV maps it to
// the tray): around the ball, neighbours in opposite directions so the ink between them
// shears, while the latitude wanders between about -46 and +69 degrees. The ball sits in its
// pedestal below about -50 degrees. With three or more, the last one stirs the cap instead,
// looping round the pole between about 49 and 83 degrees, which the others rarely reach.
struct InkBall {
  std::uint32_t          surface = UINT32_MAX;  // the sphere's id; UINT32_MAX: no sphere
  std::uint32_t          count   = 0;           // stirrers
  PaintSettings          settings{};
  std::vector<Painter>   stirrers;
  std::vector<glm::vec3> lastDir;               // where each stirrer was at the last step
  double                 t       = 0.0;         // seconds stirred
  bool                   on      = false;       // stirring
  std::uint32_t          made    = 0;           // segments this run
  std::uint32_t          limit   = INKBALL_RUN; // a run stops after this many
};

static glm::vec3 stirDirection(std::uint32_t k, std::uint32_t n, double t) {
  double sign = k % 2 == 0 ? 1.0 : -1.0;
  double lon  = sign * INKBALL_SPEED * t + 2.0 * PI * k / n;
  double lat  = 0.2 + 0.6 * std::sin(0.61 * t + 1.7 * k) + 0.4 * std::sin(0.23 * t + 0.9 * k);
  if (n >= 3 && k == n - 1) {
    // The cap stirrer: faster round, since a circle near the pole is short.
    lon = sign * 2.4 * INKBALL_SPEED * t + 2.0 * PI * k / n;
    lat = 1.15 + 0.3 * std::sin(0.37 * t + 1.1 * k);
  }
  return glm::vec3(std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon));
}

static void resetInk(InkBall& ink, std::uint32_t count) {
  ink.count = count;
  ink.stirrers.assign(count, Painter{});
  ink.lastDir.resize(count);
  for (std::uint32_t k = 0; k < count; ++k) ink.lastDir[k] = stirDirection(k, count, ink.t);
}

// On the sphere with glued seams (CubeSeams.h) a curve runs on over a seam instead of ending
// there: its last point, and a comb's axis, move into the frame of the face beyond, so the
// next segment starts over the seam and reaches back across it. False if this sample isn't
// such a crossing (then a jump ends the curve, as on any other tray).
static bool crossSeam(Painter& painter, BrushSample& brush) {
  const SeamlessSphere& sphere = seamlessSphere();
  if (!brush.jumped || !painter.active || !sphere.glued(brush.surface) || painter.surface != brush.surface)
    return false;
  CubeSeam seam = cubeSeam(cubeNearestFace(brush.uv, sphere.side), cubeNearestFace(painter.last, sphere.side));
  if (seam.turns < 0) return false;
  painter.last = cubeSeamMap(seam, painter.last, sphere.side);
  painter.axis = cubeSeamMap(CubeSeam{ seam.turns, glm::ivec2(0) }, painter.axis, 0.0f);
  brush.jumped = false;
  return true;
}

// Advances the stirrers by dt seconds, in steps of at most INKBALL_STEP_S so a slow frame
// doesn't cut a straight chord across the ball. Returns the strokes committed (stirrers in
// turn, oldest first) and the live tails of the last step. dt = 0 holds them still. A run
// lifts the stirrers once it has made `limit` segments; each curve keeps its last piece.
static PaintStep stirInk(InkBall& ink, double dt) {
  PaintStep out{};
  if (ink.surface == UINT32_MAX || ink.count == 0) return out;
  int steps = std::clamp(static_cast<int>(std::ceil(dt / INKBALL_STEP_S - 1e-9)), 1, 30);
  for (int i = 0; i < steps; ++i) {
    if (ink.on && ink.made >= ink.limit) ink.on = false;
    if (ink.on) ink.t += dt / steps;
    for (std::uint32_t k = 0; k < ink.count; ++k) {
      glm::vec3   dir = stirDirection(k, ink.count, ink.t);
      BrushSample brush{};
      brush.down    = ink.on;
      brush.hit     = true;
      brush.surface = ink.surface;
      brush.uv      = cubeSphereUV(SPHERE_R, dir);
      // A seam (an outer edge of the net) is a jump in uv much larger than the move on the ball.
      glm::vec2 was = cubeSphereUV(SPHERE_R, ink.lastDir[k]);
      brush.jumped  = glm::length(brush.uv - was) > 2.0f * SPHERE_R * glm::length(dir - ink.lastDir[k]) + 0.02f;
      ink.lastDir[k] = dir;
      crossSeam(ink.stirrers[k], brush);
      PaintStep step = paint(ink.stirrers[k], brush, ink.settings);
      ink.made += static_cast<std::uint32_t>(step.committed.size());
      out.committed.insert(out.committed.end(), step.committed.begin(), step.committed.end());
      if (i + 1 == steps) out.tails.insert(out.tails.end(), step.tails.begin(), step.tails.end());
    }
  }
  return out;
}

// A ball in the room (the sphere, and with --opt balls=2 "sphere2"): its surface, its shape
// (Sculpt.h) and where its round centre is.
struct Ball {
  std::uint32_t surface = UINT32_MAX;
  Sculpt        sculpt{};
  glm::vec3     centre{0.0f};
};
static bool isBallName(const std::string& name) { return name == "sphere" || name == "sphere2"; }

// The ball mixer (J in the window, --opt mixballs=1 headless): a comb held above the two balls,
// its tines pointing down, spins about the vertical line midway between them, one turn every
// MIX_TURN_S, while it slides in and out along its two arms, so each turn takes a new path.
// Each tine paints where it comes down on a ball, through the same Painter as the player and
// the ink ball's stirrers (chained segments plus a live tail), so its strokes are ordinary
// strokes on that ball's tray. A tine carries paint from one ball to the other: leaving a
// ball it takes up the ink where it was (the bake's colour there), and going into the other
// it lays a drop of it (BRUSH_DROP) and drags it in. A run lasts MIX_RUN_S.
struct BallMixer {
  bool                   on      = false;
  double                 t       = 0.0;  // seconds mixed
  double                 runEnd  = 0.0;  // the run stops when t gets here
  PaintSettings          settings{};
  std::vector<Painter>   tines;
  std::vector<int>       onBall;         // per tine: the ball it is on (-1: none)
  std::vector<glm::vec2> lastUV;         //   its last tray point on it, and the world point
  std::vector<glm::vec3> lastAt;
  std::vector<int>       carryFrom;      //   the ball whose ink it carries (-1: none), and the ink (dropInk)
  std::vector<float>     carry;
  std::uint32_t          made    = 0;    // segments this run
  std::uint32_t          drops   = 0;    // drops carried over this run
  float                  dropR   = MIX_DROP;
};

static void resetMixer(BallMixer& mix) {
  mix.tines.assign(MIX_TINES, Painter{});
  mix.onBall.assign(MIX_TINES, -1);
  mix.lastUV.assign(MIX_TINES, glm::vec2(0.0f));
  mix.lastAt.assign(MIX_TINES, glm::vec3(0.0f));
  mix.carryFrom.assign(MIX_TINES, -1);
  mix.carry.assign(MIX_TINES, 0.0f);
}

// Where a tine held above (x, z), pointing down, comes down on a ball: which (-1: none), its
// tray point and the world point. A round ball is its sphere; a sculpted one its mesh.
static int tineHit(const std::vector<Ball>& balls, const Mesh& mesh, glm::vec2 xz, glm::vec2& uv, glm::vec3& at) {
  int   hit = -1;
  float top = -1e30f;
  for (std::size_t k = 0; k < balls.size(); ++k) {
    const Ball& b = balls[k];
    glm::vec3   p(0.0f);
    glm::vec2   q(0.0f);
    if (!b.sculpt.shaped) {
      glm::vec2 d  = xz - glm::vec2(b.centre.x, b.centre.z);
      float     h2 = SPHERE_R * SPHERE_R - glm::dot(d, d);
      if (!(h2 > 0.0f)) continue;
      p           = glm::vec3(xz.x, b.centre.y + std::sqrt(h2), xz.y);
      glm::vec3 w = (p - b.centre) / SPHERE_R;
      q           = cubeSphereUV(SPHERE_R, glm::vec3(-w.x, w.y, -w.z));  // buildRoom turns the balls half a turn about y
    } else {
      Grip      grip{};
      float     t    = 0.0f;
      glm::vec3 from(xz.x, b.centre.y + 2.0f, xz.y);
      if (!gripAt(b.sculpt, mesh, from, glm::vec3(0.0f, -1.0f, 0.0f), grip, t)) continue;
      p = from - glm::vec3(0.0f, t, 0.0f);
      for (int i = 0; i < 3; ++i) q += grip.weights[i] * mesh.vertices[b.sculpt.first + b.sculpt.triangles[3 * grip.triangle + i]].uv;
    }
    if (p.y > top) {
      top = p.y;
      hit = static_cast<int>(k);
      uv  = q;
      at  = p;
    }
  }
  return hit;
}

// Advances the mixer by dt seconds, in steps of at most INKBALL_STEP_S. Returns the strokes
// committed (each tine's carried drop before its segments) and the live tails of the last
// step. inkAt(surface, tray point) is the ink there, as a drop's (dropInk). Once the run is
// over (or off), the tines lift: each curve keeps its last piece.
static PaintStep mixBalls(BallMixer& mix, double dt, const std::vector<Ball>& balls, const Mesh& mesh,
                          const std::function<float(std::uint32_t, glm::vec2)>& inkAt) {
  PaintStep out{};
  if (balls.size() != 2 || mix.tines.empty()) return out;
  glm::vec2 axis  = 0.5f * glm::vec2(balls[0].centre.x + balls[1].centre.x, balls[0].centre.z + balls[1].centre.z);
  int       steps = std::clamp(static_cast<int>(std::ceil(dt / INKBALL_STEP_S - 1e-9)), 1, 30);
  for (int i = 0; i < steps; ++i) {
    if (mix.on && mix.t >= mix.runEnd) mix.on = false;
    if (mix.on) mix.t += dt / steps;
    float     turn  = static_cast<float>(2.0 * PI * mix.t / MIX_TURN_S);
    float     slide = MIX_SLIDE * static_cast<float>(std::sin(2.0 * PI * mix.t / MIX_SLIDE_S));
    glm::vec2 arm(std::cos(turn), std::sin(turn));
    for (std::uint32_t k = 0; k < mix.tines.size(); ++k) {
      float     r  = MIX_INNER + static_cast<float>(k / 2) * MIX_GAP + slide;
      glm::vec2 xz = axis + (k % 2 == 0 ? r : -r) * arm;
      glm::vec2 uv(0.0f);
      glm::vec3 at(0.0f);
      int       on   = mix.on ? tineHit(balls, mesh, xz, uv, at) : -1;
      int       was  = mix.onBall[k];
      if (mix.on && was >= 0 && on != was) {
        // Off a ball: the tine takes its ink with it.
        mix.carry[k]     = inkAt(balls[static_cast<std::size_t>(was)].surface, mix.lastUV[k]);
        mix.carryFrom[k] = was;
      }
      if (on >= 0 && on != was && mix.carryFrom[k] >= 0 && mix.carryFrom[k] != on) {
        // Into the other ball: a drop of what it carries, which it then drags in.
        out.committed.push_back(dropStroke(balls[static_cast<std::size_t>(on)].surface, uv, mix.dropR, mix.carry[k]));
        mix.carryFrom[k] = -1;
        ++mix.drops;
      }
      BrushSample brush{};
      brush.down    = mix.on;
      brush.hit     = on >= 0;
      brush.surface = on >= 0 ? balls[static_cast<std::size_t>(on)].surface : 0u;
      brush.uv      = uv;
      // A seam (an outer edge of the net) is a jump in uv much larger than the move on the ball.
      brush.jumped  = on >= 0 && on == was && glm::length(uv - mix.lastUV[k]) > 2.0f * glm::length(at - mix.lastAt[k]) + 0.02f;
      crossSeam(mix.tines[k], brush);
      PaintStep step = paint(mix.tines[k], brush, mix.settings);
      mix.made += static_cast<std::uint32_t>(step.committed.size());
      out.committed.insert(out.committed.end(), step.committed.begin(), step.committed.end());
      if (i + 1 == steps) out.tails.insert(out.tails.end(), step.tails.begin(), step.tails.end());
      mix.onBall[k] = on;
      if (on >= 0) {
        mix.lastUV[k] = uv;
        mix.lastAt[k] = at;
      }
    }
  }
  return out;
}

// The two balls running together (the neck, Sculpt.h updateNeck) as two drops of ink that
// meet do: for POUR_S seconds, from POUR_DELAY after they join, every POUR_EVERY seconds one of them pours its
// ink into the other through the neck, by turns. A pour picks a point on the line where they
// meet (neckRim), a golden angle round the neck from the last one. On the giving ball a tine
// runs POUR_LEN in to that point, drawing its ink towards the join; on the taking ball the ink
// arrives as a drop of the giver's colour just past the join (BRUSH_DROP), which a tine drags
// POUR_LEN on into it. Both run over POUR_FLOW_S, so the flow carries on across the join, and
// the pours, both ways and all round the neck, leave tongues of each ball's ink reaching into
// the other. They are ordinary strokes on the balls' trays, painted through the Painter like
// the mixer's, so stirring or mixing afterwards marbles them on.
struct PourTine {
  Painter                painter{};
  std::uint32_t          surface = 0;
  std::vector<glm::vec2> uv;              // its path in the tray
  std::vector<bool>      jumped;          //   and where that crosses a seam of the net
  std::size_t            done     = 0;    // points of it painted
  double                 t        = 0.0;  // seconds run
  bool                   finished = false;
  std::vector<Stroke>    tails;           // its live tail, until it lifts
};
struct Pouring {
  double                left  = 0.0;  // seconds of pouring left
  double                wait  = 0.0;  // seconds until the next pour
  std::uint32_t         count = 0;    // pours so far: whose turn it is
  std::uint32_t         tries = 0;    // pours tried: the angle round the neck (a failed one tries the next)
  float                 dropR = POUR_DROP;
  PaintSettings         settings{};
  std::vector<PourTine> tines;
  PaintStep             step{};       // what the pouring painted: committed by applyPaint, tails this frame's
};

// A tine along a walk on a ball; `reverse` runs it the other way, to end where the walk starts.
static PourTine pourTine(std::uint32_t surface, std::vector<SurfacePoint> walk, bool reverse) {
  if (reverse) std::reverse(walk.begin(), walk.end());
  PourTine tine{};
  tine.surface = surface;
  for (std::size_t k = 0; k < walk.size(); ++k) {
    tine.uv.push_back(walk[k].uv);
    // A seam (an outer edge of the net) is a jump in uv much larger than the move on the ball.
    tine.jumped.push_back(k > 0 && glm::length(walk[k].uv - walk[k - 1].uv) >
                                       2.0f * glm::length(walk[k].at - walk[k - 1].at) + 0.02f);
  }
  return tine;
}

static bool rimPoints(Pouring& pour, const std::vector<Ball>& balls, const Mesh& mesh, std::size_t from, float angle,
                      std::uint32_t& at, std::uint32_t& atG, glm::vec3& across);

// Starts a pour from ball `from` into the other (call with the neck laid). inkAt(surface, tray
// point) is the ink there, as a drop's. False if the balls don't overlap yet (no rim) or a walk
// was cut short; then nothing is started.
static bool startPour(Pouring& pour, const std::vector<Ball>& balls, const Mesh& mesh, std::size_t from,
                      const std::function<float(std::uint32_t, glm::vec2)>& inkAt, const Bridge& bridge) {
  const Ball& giver = balls[from];
  const Ball& taker = balls[1 - from];
  float       angle = 2.39996323f * static_cast<float>(pour.tries++);  // the golden angle
  std::uint32_t at = 0, atG = 0;
  glm::vec3     across(0.0f);
  if (bridge.ok) {
    // From where the bridge leaves each ball, at the pour's angle round it.
    std::size_t i = static_cast<std::size_t>(std::lround(angle / 6.2831853f * BRIDGE_SEGMENTS)) % BRIDGE_SEGMENTS;
    at     = (from == 0 ? bridge.b : bridge.a)[i].vertex;
    atG    = (from == 0 ? bridge.a : bridge.b)[i].vertex;
    across = from == 0 ? bridge.axis : -bridge.axis;
  } else if (!rimPoints(pour, balls, mesh, from, angle, at, atG, across)) return false;
  int steps = static_cast<int>(std::lround(POUR_LEN / POUR_STEP));
  std::vector<SurfacePoint> out = surfaceWalk(taker.sculpt, mesh, at, across, POUR_STEP, steps);
  std::vector<SurfacePoint> in  = surfaceWalk(giver.sculpt, mesh, atG, -across, POUR_STEP, steps);
  if (out.size() < 4 || in.size() < 4) return false;
  // The giver's ink a couple of centimetres back from the join, the last its tine passes.
  float ink = inkAt(giver.surface, in[2].uv);
  pour.step.committed.push_back(dropStroke(taker.surface, out[1].uv, pour.dropR, ink));
  pour.tines.push_back(pourTine(giver.surface, std::move(in), true));
  pour.tines.push_back(pourTine(taker.surface, std::move(out), false));
  return true;
}

// Without the bridge (--opt bridge=0): the taker's point on the line where the necks overlap
// (neckRim) nearest the pour's angle round the neck, the giver's beside it, and the way
// across from giver to taker. False while they don't overlap.
static bool rimPoints(Pouring& pour, const std::vector<Ball>& balls, const Mesh& mesh, std::size_t from, float angle,
                      std::uint32_t& at, std::uint32_t& atG, glm::vec3& across) {
  (void)pour;
  const Ball& giver = balls[from];
  const Ball& taker = balls[1 - from];
  std::vector<std::uint32_t> rimT = neckRim(taker.sculpt, mesh, giver.sculpt, giver.centre, SPHERE_R, POUR_RIM_BAND);
  std::vector<std::uint32_t> rimG = neckRim(giver.sculpt, mesh, taker.sculpt, taker.centre, SPHERE_R, POUR_RIM_BAND);
  if (rimT.empty() || rimG.empty()) return false;
  // Across the neck, from giver to taker: the way the two necks reach out, each to the other.
  across = glm::vec3(0.0f);
  for (glm::vec3 n : giver.sculpt.neck) across += n;
  for (glm::vec3 n : taker.sculpt.neck) across -= n;
  if (!(glm::dot(across, across) > 1e-12f)) across = taker.centre - giver.centre;
  across = glm::normalize(across);
  // The taker's rim point nearest the pour's angle round the neck, and the giver's beside it.
  const Vertex* vt = mesh.vertices.data() + taker.sculpt.first;
  const Vertex* vg = mesh.vertices.data() + giver.sculpt.first;
  glm::vec3     mid(0.0f);
  for (std::uint32_t i : rimT) mid += vt[i].pos;
  mid /= static_cast<float>(rimT.size());
  glm::vec3 e1 = glm::normalize(glm::cross(across, std::fabs(across.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
  glm::vec3 e2 = glm::cross(across, e1);
  glm::vec3 want  = std::cos(angle) * e1 + std::sin(angle) * e2;
  at                = rimT[0];
  float         best = -1e30f;
  for (std::uint32_t i : rimT) {
    glm::vec3 r     = vt[i].pos - mid;
    r              -= across * glm::dot(r, across);
    float     score = glm::dot(r, want) / std::max(glm::length(r), 1e-6f);
    if (score > best) {
      best = score;
      at   = i;
    }
  }
  atG               = rimG[0];
  float         near = 1e30f;
  for (std::uint32_t i : rimG) {
    float d = glm::length(vg[i].pos - vt[at].pos);
    if (d < near) {
      near = d;
      atG  = i;
    }
  }
  return true;
}

// Runs the pours' tines on by dt seconds: their strokes go into pour.step (committed added to,
// tails replaced). A tine at its path's end lifts, keeping its last piece.
static void flowPours(Pouring& pour, double dt) {
  pour.step.tails.clear();
  auto add = [&](const PaintStep& s) {
    pour.step.committed.insert(pour.step.committed.end(), s.committed.begin(), s.committed.end());
  };
  for (PourTine& tine : pour.tines) {
    tine.t           += dt;
    std::size_t last  = tine.uv.size() - 1;
    std::size_t upTo  = std::min(last, static_cast<std::size_t>(std::ceil(tine.t / POUR_FLOW_S * static_cast<double>(last))));
    for (; tine.done <= upTo; ++tine.done) {
      BrushSample brush{};
      brush.down    = true;
      brush.hit     = true;
      brush.surface = tine.surface;
      brush.uv      = tine.uv[tine.done];
      brush.jumped  = tine.jumped[tine.done];
      crossSeam(tine.painter, brush);
      PaintStep s = paint(tine.painter, brush, pour.settings);
      add(s);
      tine.tails = s.tails;
    }
    if (tine.done > last) {
      add(paint(tine.painter, BrushSample{}, pour.settings));  // lifted
      tine.finished = true;
    } else {
      pour.step.tails.insert(pour.step.tails.end(), tine.tails.begin(), tine.tails.end());
    }
  }
  pour.tines.erase(std::remove_if(pour.tines.begin(), pour.tines.end(), [](const PourTine& t) { return t.finished; }),
                   pour.tines.end());
}

int main(int argc, char** argv) {
  try {
    Args args = parseArgs(argc, argv);

    std::uint32_t width  = args.width ? args.width : WIDTH;
    std::uint32_t height = args.height ? args.height : HEIGHT;

    GLFWwindow* handle =
      args.headless ? nullptr : createHiddenWindow("Infinite Marbled Castle", width, height);

    Device dev    = createDevice(handle);
    if (!dev.hasFragmentStores)
      throw std::runtime_error("this GPU lacks fragmentStoresAndAtomics, which the room shader's accum cache needs");
    Target target = createTarget(dev, width, height, true);
    Pass   pass   = createTargetPass(dev, target, Load::Clear, SKY);

    Buffer uniform = createBuffer(dev, sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    // Set 0 draws the room (tex0 = the bake atlas); set 1 draws the bake itself, which must not
    // see the atlas it renders into, so its tex0 stays the dummy.
    // Sets 2-5 are TAA's: the resolve reading history 1 / 0 (2, 3) and the present reading
    // history 0 / 1 (4, 5).
    Descriptors      descs  = createDescriptors(dev, uniform, 6);
    VkPipelineLayout layout = createPipelineLayout(dev, descs, 2 * sizeof(std::uint32_t));  // surface, bakeTo

    PipelineState state{};
    state.depthCompare = VK_COMPARE_OP_GREATER;
    state.depthWrite   = true;
    // The room's vertices, plus a second stream: per vertex, the other ball's tray point, how
    // much of its marbling and normal to blend in, and its normal (Sculpt.h blendAcross; zero
    // off the join).
    VertexLayout roomLayout = meshLayout();
    roomLayout.binding(1, sizeof(JoinBlend))
              .attr(4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(JoinBlend, at))
              .attr(5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(JoinBlend, normal));
    Program roomProg   = createProgram(dev, pass, layout, "room.vert", "room.frag", roomLayout, state);

    // --opt taa=1: the "1 sample + TAA" baseline's screen-space TAA (shaders/taa.frag), for any
    // method. The room renders into scene textures (colour and world position) with a
    // sub-pixel jitter, the resolve blends them into a ping-pong history, and the history is
    // copied to the target under the crosshair. --opt taaalpha= is the new frame's weight.
    bool    taa      = args.options.count("taa") && args.options.at("taa") != "0";
    float   taaAlpha = args.options.count("taaalpha") ? std::stof(args.options.at("taaalpha")) : TAA_ALPHA;
    bool    taaClamp = !(args.options.count("taaclamp") && args.options.at("taaclamp") == "0");
    Texture sceneColor = createRenderTexture(dev, width, height, TARGET_FORMAT);
    Texture sceneWorld = createRenderTexture(dev, width, height, VK_FORMAT_R32G32B32A32_SFLOAT);
    Texture history[2] = { createRenderTexture(dev, width, height, VK_FORMAT_R16G16B16A16_SFLOAT),
                           createRenderTexture(dev, width, height, VK_FORMAT_R16G16B16A16_SFLOAT) };
    Pass    scenePass  = createPass(dev, { { &sceneColor, Load::Clear, SKY }, { &sceneWorld, Load::Clear, glm::vec4(0.0f) } },
                                    DepthAttachment{ &target, Load::Clear, 0.0f });
    Pass    taaPass[2] = { createPass(dev, { { &history[0], Load::Clear } }), createPass(dev, { { &history[1], Load::Clear } }) };
    Program roomTaaProg = createProgram(dev, scenePass, layout, "room.vert", "room_taa.frag", roomLayout, state);
    Program taaProg     = createProgram(dev, taaPass[0], layout, "fullscreen.vert", "taa.frag");
    Program presentProg = createProgram(dev, pass, layout, "fullscreen.vert", "present.frag");
    std::uint32_t taaFrame = 0;  // frames resolved; the first has no history
    glm::mat4     prevViewProj(1.0f);

    PipelineState overlay{};
    overlay.blend[0]   = BlendMode::Over;
    Program crossProg  = createProgram(dev, pass, layout, "fullscreen.vert", "crosshair.frag",
                                       VertexLayout{}, overlay);
    // The balls scene's dark void (backdrop.frag), drawn first in the room pass, without depth.
    Program backdropProg = createProgram(dev, pass, layout, "fullscreen.vert", "backdrop.frag", VertexLayout{},
                                         PipelineState{});

    bool    props    = !(args.options.count("props") && args.options.at("props") == "0");
    // --opt scene=walls|balls|room (README, Scenes). walls: the floor and the three walls.
    // balls: the two ink balls floating in a dark studio void, held by nothing. room: all of it
    // together, the balls on pedestals, as everything was measured. Every scene has the whole
    // room's mesh, each surface with its id, and draws (and picks) only its own, so N swaps
    // walls and balls live and the strokes on each stay. Default: the room wherever its old
    // setups are asked for (a stroke file, props=0, solo, balls=1, seams=cut), so those and
    // evaluate.py reproduce; the balls for the ink ball, the mixer and the scripted pulls;
    // else the walls.
    auto optIs = [&](const char* name, const char* value) { return args.options.count(name) && args.options.at(name) == value; };
    bool legacyRoom = args.options.count("strokes") || !props || args.options.count("solo") || optIs("balls", "1") || optIs("seams", "cut");
    bool ballWork   = args.options.count("inkball") || args.options.count("mixballs") || args.options.count("pulledge") ||
                      args.options.count("pulls");
    std::uint32_t scene = legacyRoom ? SCENE_ROOM : ballWork ? SCENE_BALLS : SCENE_WALLS;
    if (args.options.count("scene")) {
      const std::string& want = args.options.at("scene");
      scene = want == "room" ? SCENE_ROOM : want == "walls" ? SCENE_WALLS : want == "balls" ? SCENE_BALLS : UINT32_MAX;
      if (scene == UINT32_MAX) throw std::runtime_error("--opt scene= wants walls, balls or room");
      if (scene != SCENE_ROOM && legacyRoom)
        throw std::runtime_error("--opt scene=walls|balls doesn't mix with a stroke file, props=0, solo, balls=1 or seams=cut "
                                 "(those are --opt scene=room)");
      if (scene == SCENE_WALLS && ballWork)
        throw std::runtime_error("the ink ball, the mixer and the pulls are in --opt scene=balls (or room)");
    }
    // --opt inkball=n: the ink ball (see InkBall below) wants a finer sphere to bulge.
    std::uint32_t inkStirrers = args.options.count("inkball") ? std::stoul(args.options.at("inkball")) : 0;
    if (inkStirrers > INKBALL_MAX_STIRRERS) throw std::runtime_error("--opt inkball= wants 0..8 stirrers");
    if (inkStirrers > 0 && !props) throw std::runtime_error("--opt inkball= needs the sphere (props)");
    // --opt seams=glued|cut: the sphere's cube-net seams glued (CubeSeams.h, cube_seams.glsl), so
    // the marbling runs on over them, or cut as the evaluation was measured. Glued by default;
    // cut by default for a stroke-file scene, like plain= and design=. The ink ball needs glued.
    std::string seams = args.options.count("seams") ? args.options.at("seams")
                      : (args.options.count("strokes") && inkStirrers == 0 ? "cut" : "glued");
    if (seams != "glued" && seams != "cut") throw std::runtime_error("--opt seams= wants glued or cut");
    if (seams == "cut" && inkStirrers > 0) throw std::runtime_error("--opt inkball= needs --opt seams=glued");
    // The ball bulges with its ink (room.vert) wherever its seams are glued, so by default in
    // the room: --opt inkbulge=m metres per unit of ink luminance, 0 for a round ball. The
    // bulge needs the glued seams (cut, the two sides of a seam would part) and a finer sphere.
    float bulge = seams == "cut" ? 0.0f
                : args.options.count("inkbulge") ? std::stof(args.options.at("inkbulge")) : INKBALL_BULGE;
    if (seams == "cut" && args.options.count("inkbulge") && std::stof(args.options.at("inkbulge")) != 0.0f)
      throw std::runtime_error("--opt inkbulge= needs --opt seams=glued");
    std::uint32_t sphereSegments = bulge != 0.0f ? INKBALL_SPHERE_SEGMENTS : SPHERE_SEGMENTS;
    if (args.options.count("ballsegments")) sphereSegments = std::stoul(args.options.at("ballsegments"));
    if (sphereSegments < 4 || sphereSegments > 256) throw std::runtime_error("--opt ballsegments= wants 4..256");
    // --opt balls=1|2: a second ball beside the first (surface 7), to pull into the first and
    // trade ink with it (see Contact below). Two by default where the seams are glued and no
    // stroke file is loaded, so the reference scenes and evaluate.py (seams=cut) keep one.
    std::uint32_t balls = args.options.count("balls") ? std::stoul(args.options.at("balls"))
                        : (seams == "glued" && !args.options.count("strokes") ? 2u : 1u);
    if (balls < 1 || balls > 2) throw std::runtime_error("--opt balls= wants 1 or 2");
    if (!props) balls = 0;
    Room    roomData = buildRoom(props, sphereSegments, balls);
    // --opt solo=<surface>: the room has that one surface only (the topology ablation). The
    // others' triangles are made degenerate, so they are never drawn or picked while every
    // surface keeps its id, its index range and its atlas region.
    const SoloView* soloView = nullptr;
    std::uint32_t   solo     = static_cast<std::uint32_t>(roomData.surfaces.size());  // none
    if (args.options.count("solo")) {
      const std::string& want = args.options.at("solo");
      for (const SoloView& v : SOLO_VIEWS)
        if (want == v.alias || want == v.surface) soloView = &v;
      for (std::uint32_t s = 0; soloView != nullptr && s < roomData.surfaces.size(); ++s)
        if (roomData.surfaces[s].name == soloView->surface) solo = s;
      if (solo == roomData.surfaces.size())
        throw std::runtime_error("--opt solo= wants floor, back, left, curved, sphere, pedestal or pillar "
                                 "(the last three need props)");
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s) {
        if (s == solo) continue;
        const Surface& other = roomData.surfaces[s];
        std::fill_n(roomData.mesh.indices.begin() + other.firstIndex, other.indexCount, 0u);
      }
    }
    // Sculpting (src/utils/Sculpt.h): the balls in the room and in view can be pulled into
    // shape. --opt pulls=n pulls n arms out of the first at start-up, the way a right-drag in
    // the window does: each gripped from outside the ball and dragged PULL_STEPS times along a
    // path out and curling sideways, --opt pulllen= metres long, --opt sculptr= the grab radius.
    std::vector<Ball> ballList;
    for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s) {
      if (!isBallName(roomData.surfaces[s].name) || !(solo == roomData.surfaces.size() || solo == s)) continue;
      Ball ball{};
      ball.surface = s;
      ball.sculpt  = makeSculpt(roomData.mesh, roomData.surfaces[s].firstIndex, roomData.surfaces[s].indexCount);
      for (const Vertex& v : ball.sculpt.rest) ball.centre += v.pos;
      ball.centre /= static_cast<float>(ball.sculpt.rest.size());
      ballList.push_back(std::move(ball));
    }
    // The scene's surfaces: the others' triangles are made degenerate in the CPU mesh (as solo
    // does), so the crosshair never finds them, and the room pass skips them. fullIndices keeps
    // them for N. After the balls' sculpts are made, which read their triangles.
    const std::vector<std::uint32_t> fullIndices = roomData.mesh.indices;
    std::vector<bool>                shown(roomData.surfaces.size(), true);
    auto showScene = [&] {
      roomData.mesh.indices = fullIndices;
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s) {
        std::string name = roomData.surfaces[s].name;
        bool        wall = name == "floor" || name == "back wall" || name == "left wall" || name == "curved wall";
        shown[s]         = scene == SCENE_ROOM || (scene == SCENE_WALLS ? wall : isBallName(name));
        if (!shown[s])
          std::fill_n(roomData.mesh.indices.begin() + roomData.surfaces[s].firstIndex, roomData.surfaces[s].indexCount, 0u);
      }
    };
    showScene();
    // Floating, nothing holds a ball: it is free all round (Sculpt::freedom), and it bulges
    // all round (room.vert).
    if (scene != SCENE_ROOM)
      for (Ball& b : ballList) b.sculpt.freedom.assign(b.sculpt.rest.size(), 1.0f);
    std::uint32_t sculptSurface = ballList.empty() ? UINT32_MAX : ballList[0].surface;  // the scripted pulls' ball
    glm::vec3     ballCentre    = ballList.empty() ? glm::vec3(0.0f) : ballList[0].centre;
    std::uint32_t pulls = args.options.count("pulls") ? std::stoul(args.options.at("pulls")) : 0;
    // The limits on a pull and the surface tension (Sculpt.h).
    float sculptStretch = args.options.count("sculptstretch") ? std::stof(args.options.at("sculptstretch")) : SCULPT_STRETCH;
    if (!(sculptStretch > 1.0f)) throw std::runtime_error("--opt sculptstretch= must be > 1");
    float sculptTension = args.options.count("tension") ? std::stof(args.options.at("tension")) : SCULPT_TENSION;
    if (!(sculptTension >= 0.0f && sculptTension <= 1.0f)) throw std::runtime_error("--opt tension= wants 0..1");
    if (pulls > 0 && sculptSurface == UINT32_MAX) throw std::runtime_error("--opt pulls= needs the sphere in view (props, no other solo)");
    // A ball's touch on another (pushOut, Sculpt.h): where, and which ball (-1: none).
    struct BallContact {
      Contact contact{};
      int     other = -1;
      bool    deeper(const BallContact& than) const {
        return contact.touching && (!than.contact.touching || contact.depth > than.contact.depth);
      }
    };
    // Ball k can't go into the others: pushes it out of each, and returns the deepest touch.
    auto collide = [&](std::size_t k) {
      BallContact best{};
      for (std::size_t j = 0; j < ballList.size(); ++j) {
        if (j == k) continue;
        BallContact c{ pushOut(ballList[k].sculpt, roomData.mesh, ballList[j].sculpt, ballList[j].centre, SPHERE_R,
                               CONTACT_GAP, CONTACT_SOFT),
                       static_cast<int>(j) };
        if (c.deeper(best)) best = c;
      }
      return best;
    };
    // --opt sculptr=: a fixed grab radius (0: none given; the window's follows the brush).
    float sculptR = args.options.count("sculptr") ? std::stof(args.options.at("sculptr")) : 0.0f;
    if (args.options.count("sculptr") && !(sculptR > 0.0f)) throw std::runtime_error("--opt sculptr= must be > 0");
    // A rate per 60th of a second (0..1, the share of the way a step takes) over dt seconds
    // (at most a tenth: a long frame doesn't take it all the way).
    auto perFrame = [](float rate, float dt) { return 1.0f - std::pow(1.0f - rate, std::min(dt, 0.1f) * 60.0f); };
    double pullGrabMs = 0.0, pullFrameMs = 0.0;
    int    pullGrabs  = 0;
    if (pulls > 0) {
      Sculpt& sculpt = ballList[0].sculpt;
      float len = args.options.count("pulllen") ? std::stof(args.options.at("pulllen")) : PULL_LENGTH;
      float eps = sculptR > 0.0f ? sculptR : PULL_RADIUS;
      glm::vec3 centre = ballCentre;
      for (std::uint32_t k = 0; k < pulls; ++k) {
        float     lon  = 2.0f * PI * static_cast<float>(k) / static_cast<float>(pulls) + 0.4f;
        float     lat  = 0.3f;
        glm::vec3 out(std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon));
        glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out)) * (k % 2 == 0 ? 1.0f : -1.0f);
        Grip      grip{};
        float     t = 0.0f;
        if (!gripAt(sculpt, roomData.mesh, centre + 2.0f * out, -out, grip, t)) continue;
        glm::vec3 start = gripPoint(sculpt, roomData.mesh, grip);
        for (int j = 1; j <= PULL_STEPS; ++j) {
          float     f      = static_cast<float>(j) / PULL_STEPS;
          glm::vec3 target = start + len * (f * out + 0.6f * f * f * side + 0.3f * f * f * glm::vec3(0.0f, 1.0f, 0.0f));
          Stopwatch watch;
          grab(sculpt, roomData.mesh, grip, target - gripPoint(sculpt, roomData.mesh, grip), eps, sculptStretch,
               [&] { collide(0); });
          // Each drag sample is a frame of the window's pull, with its frame of surface tension.
          if (sculptTension > 0.0f) tension(sculpt, roomData.mesh, sculptTension);
          pullGrabMs += watch.ms();
          ++pullGrabs;
        }
      }
      Stopwatch watch;
      refreshFrame(sculpt, roomData.mesh);
      pullFrameMs = watch.ms();
    }
    GpuMesh room     = uploadMesh(dev, roomData.mesh);
    Buffer  roomBlend = createBuffer(dev, sizeof(JoinBlend) * roomData.mesh.vertices.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    std::memset(roomBlend.mapped, 0, sizeof(JoinBlend) * roomData.mesh.vertices.size());
    // The bridge between joined balls (Sculpt.h makeBridge): its own small mesh, its vertices
    // and cross-fade written each frame it is drawn.
    GpuMesh bridgeMesh{};
    {
      Mesh m{};
      m.vertices.assign(2 * BRIDGE_HALF, Vertex{});
      m.indices  = bridgeIndices();
      bridgeMesh = uploadMesh(dev, m);
    }
    Buffer bridgeBlend = createBuffer(dev, sizeof(JoinBlend) * 2 * BRIDGE_HALF, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    std::memset(bridgeBlend.mapped, 0, sizeof(JoinBlend) * 2 * BRIDGE_HALF);
    // A ball's vertices into the (host-visible) vertex buffer after it changes shape. Frames
    // are submitted and waited for one at a time, so the buffer is not in use here.
    auto uploadBall = [&](const Ball& ball) {
      std::memcpy(static_cast<Vertex*>(room.vertices.mapped) + ball.sculpt.first,
                  roomData.mesh.vertices.data() + ball.sculpt.first, ball.sculpt.rest.size() * sizeof(Vertex));
    };

    // --opt eye=x,y,z / look=x,y,z place the camera (metres), e.g. for close-up comparisons.
    auto vec3Option = [&](const char* name, glm::vec3 fallback) {
      if (!args.options.count(name)) return fallback;
      glm::vec3          v{};
      std::istringstream in(args.options.at(name));
      char               c1 = 0, c2 = 0;
      if (!(in >> v.x >> c1 >> v.y >> c2 >> v.z) || c1 != ',' || c2 != ',')
        throw std::runtime_error(std::string("--opt ") + name + "= wants x,y,z");
      return v;
    };
    // Solo: a view framed on the surface, about as far from it as the default view is from
    // the back wall's centre area, unless eye / look are given.
    // Each scene's own view, which N returns to: the walls (and the room) from the open side,
    // the balls from 1.5 m in front of the point between them.
    glm::vec3 ballsMid(0.0f);
    for (const Ball& b : ballList) ballsMid += b.centre / static_cast<float>(ballList.size());
    FlyCamera sceneCams[3] = { FlyCamera::looking(glm::vec3(0.0f, 1.6f, 3.5f), glm::vec3(0.0f, 1.4f, -ROOM / 2.0f)),
                               FlyCamera::looking(glm::vec3(0.0f, 1.6f, 3.5f), glm::vec3(0.0f, 1.4f, -ROOM / 2.0f)),
                               FlyCamera::looking(ballsMid + glm::vec3(0.0f, 0.35f, 1.5f), ballsMid) };
    glm::vec3 eye  = vec3Option("eye", soloView ? soloView->eye : sceneCams[scene].eye());
    glm::vec3 look = vec3Option("look", soloView ? soloView->look : scene == SCENE_BALLS ? ballsMid : glm::vec3(0.0f, 1.4f, -ROOM / 2.0f));
    // --opt walkat=t: the scripted walk's pose at time t in [0, 1), e.g. for a reference image
    // of one of the walk's views.
    if (args.options.count("walkat")) {
      WalkKey pose = walkPose(std::stof(args.options.at("walkat")));
      eye          = pose.eye;
      look         = pose.look;
    }
    if (glm::length(look - eye) < 1e-6f) throw std::runtime_error("--opt look= must differ from eye");
    FlyCamera cam = FlyCamera::looking(eye, look);
    // The window's balls scene is an orbit viewer (--opt orbit=0: first-person there too):
    // the cursor is free, a drag that starts off the balls turns the camera about the point
    // between them, and a press on a ball paints or pulls it under the cursor.
    bool orbitBalls  = !(args.options.count("orbit") && args.options.at("orbit") == "0");
    bool pointerView = false;  // this frame aims through the cursor: no crosshair

    Params params{};
    params.scene      = glm::vec4(static_cast<float>(scene), 0.0f, 0.0f, 0.0f);
    params.resolution = glm::vec2(width, height);
    params.time       = args.time;
    params.mode       = args.mode;
    params.knob       = args.knob;
    params.knobf      = args.knobf;
    params.light      = glm::vec4(glm::normalize(glm::vec3(0.4f, 0.8f, 0.5f)), 0.0f);
    // --opt shading=studio (default): key, fill and ambient light, ambient occlusion, a tone
    // curve and a vignette (shaders/look.glsl). shading=plain: the flat diffuse shading the
    // evaluation and the Python comparisons use. --opt ao= and --opt vignette= set the strengths.
    {
      std::string look = args.options.count("shading") ? args.options.at("shading") : "studio";
      if (look != "studio" && look != "plain") throw std::runtime_error("--opt shading= wants studio or plain");
      // Solo: no occlusion by default, since the room it would come from isn't drawn.
      float ao       = args.options.count("ao") ? std::stof(args.options.at("ao")) : (soloView ? 0.0f : LOOK_AO);
      float vignette = args.options.count("vignette") ? std::stof(args.options.at("vignette")) : LOOK_VIGNETTE;
      params.look    = glm::vec4(look == "studio" ? 1.0f : 0.0f, props && scene == SCENE_ROOM ? 1.0f : 0.0f, ao, vignette);
      // --opt relief=mm: how far the lightest ink stands proud of the surface (0 turns it off).
      float relief   = args.options.count("relief") ? std::stof(args.options.at("relief")) : LOOK_RELIEF_MM;
      float gloss    = args.options.count("gloss") ? std::stof(args.options.at("gloss")) : LOOK_GLOSS;
      params.look2   = glm::vec4(relief / 1000.0f, gloss, 0.0f, 0.0f);
    }
    // A shaped ball no longer fits the round one in the studio look's occlusion (look.glsl):
    // look2.z has bit s set while the ball on surface s is shaped; look2.w is how many balls
    // stand in the room.
    auto ballLook = [&](Params& p) {
      std::uint32_t mask = 0;
      for (const Ball& b : ballList)
        if (b.sculpt.shaped) mask |= 1u << b.surface;
      p.look2.z = static_cast<float>(mask);
      p.look2.w = static_cast<float>(balls);
    };
    ballLook(params);
    std::uint32_t seamMask = 0;  // the glued spheres' ids (bit s: surface s), those in the room
    if (seams == "glued" && props)
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s)
        if (isBallName(roomData.surfaces[s].name) && (solo == roomData.surfaces.size() || solo == s))
          seamMask |= 1u << s;
    // The sphere for the shaders (u.inkball): its bulge in metres per unit of ink luminance (0:
    // round), its id, a cube face's edge on the tray (0: seams cut) and the segments across a face.
    if (seamMask != 0)
      params.inkball = glm::vec4(bulge, static_cast<float>(seamMask), PI * SPHERE_R / 2.0f,
                                 static_cast<float>(sphereSegments));
    params.eye        = glm::vec4(cam.eye(), 1.0f);
    params.view       = cam.view();
    params.proj       = perspectiveReversedZ(glm::radians(FOV_DEG),
                                             static_cast<float>(width) / static_cast<float>(height),
                                             NEAR, FAR);

    // The aim ring, drag line and stroke lines are a debug overlay, off until F3
    // (or --opt overlay=1). Picking and stroke recording run either way.
    bool      showAim  = args.options.count("overlay") > 0 && args.options.at("overlay") != "0";
    glm::vec4 startAim = aimAt(roomData, cam);
    params.aim         = startAim + glm::vec4(0.0f, 0.0f, 0.0f, showAim ? AIM_SHOW : 0.0f);

    // Strokes, oldest first, mirrored into a storage buffer that strokes.glsl reads.
    std::vector<Stroke> strokes;
    if (args.options.count("strokes")) strokes = loadStrokes(args.options.at("strokes"));

    // With no stroke file the room starts marbled: a design on the stone ground. A stroke file
    // starts from its strokes alone, on the drops ground the reference scenes were made on.
    // --opt design=gallery|none|<recipe> and --opt ground=drops|stone override either.
    bool        fromFile = args.options.count("strokes") > 0;
    std::string design   = args.options.count("design") ? args.options.at("design")
                                                        : (fromFile ? "none" : "gallery");
    // --opt designscale=k draws the design and the stone ground k times larger (1: the original
    // fine design, used by the 2026-11-30 numbers).
    float designScale = args.options.count("designscale") ? std::stof(args.options.at("designscale")) : DESIGN_SCALE;
    if (!(designScale > 0.0f)) throw std::runtime_error("--opt designscale= must be > 0");
    // --opt plain=<surfaces>|none: surfaces drawn as plain stone instead of marbling (comma-separated,
    // as --opt solo= names them). The room defaults to the floor and the pedestal, so the
    // marbled walls and the ball stand out; a stroke-file scene, and plain=none, marble every
    // surface as the evaluation was measured. A plain surface gets no design and can't be painted.
    std::uint32_t plainMask = 0;
    {
      std::string want = args.options.count("plain") ? args.options.at("plain") : (fromFile ? "none" : "floor,pedestal");
      std::stringstream list(want == "none" ? std::string() : want);
      for (std::string item; std::getline(list, item, ',');) {
        const SoloView* view = nullptr;
        for (const SoloView& v : SOLO_VIEWS)
          if (item == v.alias || item == v.surface) view = &v;
        bool found = false;
        for (std::uint32_t s = 0; view != nullptr && s < roomData.surfaces.size(); ++s)
          if (roomData.surfaces[s].name == std::string(view->surface)) {
            plainMask |= 1u << s;
            found = true;
          }
        // The props' names are fine without props: there is just nothing to make plain.
        if (view == nullptr || (!found && props))
          throw std::runtime_error("--opt plain= wants none or a list of floor, back, left, curved, sphere, "
                                   "pedestal, pillar");
      }
    }
    auto isPlain = [&](std::uint32_t surface) { return surface < 32 && (plainMask >> surface & 1u) != 0u; };

    // The design goes under the file's strokes, as if the file were painted over it.
    std::vector<Stroke> designed;
    if (design == "gallery") {
      addGallery(designed, roomData, designScale);
    } else if (isRecipe(design)) {
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s)
        addRecipe(designed, s, roomData.surfaces[s].traySize, design, s, designScale);
    } else if (design != "none") {
      throw std::runtime_error("--opt design= wants gallery, none, chevron, nonpareil, feather or swirl");
    }
    designed.erase(std::remove_if(designed.begin(), designed.end(), [&](const Stroke& st) { return isPlain(st.surface); }),
                   designed.end());
    strokes.insert(strokes.begin(), designed.begin(), designed.end());
    // --opt savestrokes=FILE writes the strokes as loaded (design included), e.g. for the
    // Python reference.
    if (args.options.count("savestrokes")) saveStrokes(args.options.at("savestrokes"), strokes);

    std::uint32_t ground = design == "none" ? GROUND_DROPS : GROUND_STONE;
    if (args.options.count("ground")) {
      const std::string& g = args.options.at("ground");
      if (g == "drops") ground = GROUND_DROPS;
      else if (g == "stone") ground = GROUND_STONE;
      else throw std::runtime_error("--opt ground= wants drops or stone");
    }
    // Solo: only the strokes on that surface.
    if (solo < roomData.surfaces.size())
      strokes.erase(std::remove_if(strokes.begin(), strokes.end(), [&](const Stroke& s) { return s.surface != solo; }),
                    strokes.end());

    // The ink ball (InkBall above). --opt inkball=n starts it stirring with n stirrers, a finer
    // sphere and the bulge; without it, I in the window still stirs (INKBALL_STIRRERS), with
    // no bulge. --opt inkballmax=n: segments a run makes before it stops. --opt inkballr=m:
    // the tine radius. --opt inkballpre=s: the ball starts already stirred for s seconds, as
    // ordinary strokes laid at load (baked at start-up like the design).
    InkBall ink{};
    for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s)
      if (std::string(roomData.surfaces[s].name) == "sphere" && (solo == roomData.surfaces.size() || solo == s)) ink.surface = s;
    if (inkStirrers > 0 && ink.surface == UINT32_MAX)
      throw std::runtime_error("--opt inkball= needs the sphere in view (no solo, or solo=sphere)");
    ink.settings.radius    = args.options.count("inkballr") ? std::stof(args.options.at("inkballr")) : INKBALL_TINE;
    if (!(ink.settings.radius > 0.0f)) throw std::runtime_error("--opt inkballr= must be > 0");
    ink.settings.segment   = INKBALL_SEGMENT;
    ink.settings.minStroke = MIN_STROKE;
    ink.limit = args.options.count("inkballmax") ? std::stoul(args.options.at("inkballmax")) : INKBALL_RUN;
    resetInk(ink, inkStirrers > 0 ? inkStirrers : INKBALL_STIRRERS);
    ink.on = inkStirrers > 0;
    // Glued seams (--opt seams) are set before any stroke is binned or marked for the bake;
    // params.inkball.z > 0 tells the shaders.
    if (seamMask != 0) setSeamlessSphere(seamMask, PI * SPHERE_R / 2.0f);
    if (ink.on && args.options.count("inkballpre")) {
      double        pre   = std::stod(args.options.at("inkballpre"));
      std::uint32_t limit = ink.limit;
      ink.limit           = UINT32_MAX;
      for (double done = 0.0; done < pre; done += INKBALL_STEP_S) {
        PaintStep step = stirInk(ink, INKBALL_STEP_S);
        strokes.insert(strokes.end(), step.committed.begin(), step.committed.end());
      }
      ink.limit = limit;
      ink.made  = 0;
    }

    // The ball mixer (BallMixer above): J in the window, --opt mixballs=1 starts a run at once.
    BallMixer mixer{};
    resetMixer(mixer);
    mixer.settings.radius    = args.options.count("mixtine") ? std::stof(args.options.at("mixtine")) : MIX_TINE;
    mixer.dropR              = args.options.count("mixdrop") ? std::stof(args.options.at("mixdrop")) : MIX_DROP;
    if (!(mixer.settings.radius > 0.0f && mixer.dropR > 0.0f)) throw std::runtime_error("--opt mixtine= and mixdrop= must be > 0");
    mixer.settings.segment   = INKBALL_SEGMENT;
    mixer.settings.minStroke = MIN_STROKE;
    if (args.options.count("mixballs") && args.options.at("mixballs") != "0") {
      if (ballList.size() != 2) throw std::runtime_error("--opt mixballs=1 needs the two balls (--opt balls=2, seams glued)");
      mixer.on     = true;
      mixer.runEnd = MIX_RUN_S;
    }

    if (strokes.size() > MAX_STROKES)
      throw std::runtime_error("more than " + std::to_string(MAX_STROKES) + " strokes");
    Buffer strokeBuffer = createBuffer(dev, sizeof(StrokeHeader) + MAX_STROKES * sizeof(Stroke),
                                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 0, strokeBuffer);

    // The stroke grid (strokes.glsl's binned walk), rebuilt on the CPU whenever the strokes
    // change. --opt binning=0 keeps the header only, so the shader walks every stroke.
    bool  binning  = !(args.options.count("binning") && args.options.at("binning") == "0");
    float cellSize = args.options.count("cell") ? std::stof(args.options.at("cell")) : CELL_SIZE;
    std::vector<glm::vec2> traySizes;
    for (const Surface& s : roomData.surfaces) traySizes.push_back(s.traySize);
    Buffer    gridBuffer = createBuffer(dev, 1 << 20, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    GridStats gridStats{};
    for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 1, gridBuffer);

    // The bake: strokes [0, baked) rendered into one mipmapped sRGB atlas, a region per surface.
    // Moving `baked` re-bakes only the tiles the strokes it crosses can reach (exact).
    float         bakeRes = args.options.count("bakeres") ? std::stof(args.options.at("bakeres")) : BAKE_RES;
    std::uint32_t maxSide = std::min(BAKE_MAX_SIDE, dev.props.limits.maxImageDimension2D);
    BakeAtlas     atlasLayout = packBakeAtlas(traySizes, bakeRes, BAKE_MARGIN, maxSide);
    if (atlasLayout.height > maxSide)
      throw std::runtime_error("the bake atlas is taller than " + std::to_string(maxSide) +
                               " texels; lower --opt bakeres");
    Texture  atlas    = createRenderTexture(dev, atlasLayout.width, atlasLayout.height,
                                            VK_FORMAT_R8G8B8A8_SRGB,
                                            fullMipCount(atlasLayout.width, atlasLayout.height));
    Pass     bakePass = createPass(dev, { { &atlas, Load::Keep } });
    Samplers samplers = createSamplers(dev);
    bindTexture(dev, descs.sets[0], 0, atlas.view, samplers.get(Filter::Aniso16, Wrap::Clamp));
    for (std::uint32_t i = 0; i < 2; ++i) {
      VkSampler nearest = samplers.get(Filter::Nearest, Wrap::Clamp);
      bindTexture(dev, descs.sets[2 + i], 0, sceneColor.view, nearest);
      bindTexture(dev, descs.sets[2 + i], 1, sceneWorld.view, nearest);
      bindTexture(dev, descs.sets[2 + i], 2, history[1 - i].view, samplers.get(Filter::Bilinear, Wrap::Clamp));
      bindTexture(dev, descs.sets[4 + i], 0, history[i].view, nearest);
    }

    // Bake tiles are instanced quads: the tile's atlas rect and where it is drawn (bake.vert).
    struct BakeQuad {
      glm::uvec4 rect;  // atlas texels x0, y0, x1, y1
      glm::uvec4 slot;  // target texels x, y, and the target's width, height
    };
    VertexLayout rectLayout{};
    rectLayout.binding(0, sizeof(BakeQuad), VK_VERTEX_INPUT_RATE_INSTANCE)
              .attr(0, 0, VK_FORMAT_R32G32B32A32_UINT, 0)
              .attr(1, 0, VK_FORMAT_R32G32B32A32_UINT, sizeof(glm::uvec4));
    Program   bakeProg   = createProgram(dev, bakePass, layout, "bake.vert", "bake.frag", rectLayout);
    BakeTiles tiles      = bakeTiles(atlasLayout);

    // The accum method's surface cache (shaders/accum.glsl): a small host-visible state buffer
    // (settings, frame counter, an epoch per bake tile) and a device-local hash table. Each
    // tile's epoch is bumped, with its neighbours', whenever the atlas changes there, which
    // retires the cached cells in it.
    auto optU = [&](const char* name, std::uint32_t fallback) {
      return args.options.count(name) ? static_cast<std::uint32_t>(std::stoul(args.options.at(name))) : fallback;
    };
    auto optF = [&](const char* name, float fallback) {
      return args.options.count(name) ? std::stof(args.options.at(name)) : fallback;
    };
    std::uint32_t accumSlotsLog2 = optU("accumslots", ACCUM_SLOTS_LOG2);
    if (accumSlotsLog2 < 10 || accumSlotsLog2 > 26) throw std::runtime_error("--opt accumslots= wants 10..26 (log2 of the slots)");
    std::uint32_t tileCount    = static_cast<std::uint32_t>(tiles.dirty.size());
    Buffer        accumState   = createBuffer(dev, (ACCUM_HEADER + tileCount) * sizeof(std::uint32_t),
                                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    Buffer        accumSlots   = createDeviceBuffer(dev, VkDeviceSize(32) << accumSlotsLog2,
                                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto*         accumWords   = static_cast<std::uint32_t*>(accumState.mapped);
    bool          accumCleared = false;  // the table is zeroed by the first frame
    {
      auto asWord = [](float f) { return std::bit_cast<std::uint32_t>(f); };
      std::uint32_t header[ACCUM_HEADER] = {
        0, (1u << accumSlotsLog2) - 1u, tiles.columns, tileCount, asWord(optF("accumcell", ACCUM_CELL)),
        ACCUM_LEVELS, optU("accumcap", ACCUM_CAP), asWord(ACCUM_RATE_MAX),
        asWord(optF("accumprior", ACCUM_PRIOR)), asWord(optF("accumbias", 0.0f)),
        optU("accumrefine", ACCUM_REFINE), asWord(optF("accumrefineprior", ACCUM_REFINE_PRIOR)) };
      std::memcpy(accumWords, header, sizeof(header));
      std::fill(accumWords + ACCUM_HEADER, accumWords + ACCUM_HEADER + tileCount, 0u);
    }
    for (VkDescriptorSet set : descs.sets) {
      bindStorage(dev, set, 2, accumState);
      bindStorage(dev, set, 3, accumSlots);
    }
    // The fill rate: fixed with --opt accumrate=r, otherwise steered each frame so the room pass
    // stays near --opt accumms (filling is what the rate buys; reading converged cells is cheap).
    bool  accumFixed = args.options.count("accumrate") > 0;
    float accumRate  = accumFixed ? optF("accumrate", ACCUM_RATE_MAX) : ACCUM_RATE_START;
    float accumMs    = optF("accumms", ACCUM_MS);
    auto bumpEpoch = [&](std::uint32_t tile) {
      std::int64_t x = tile % tiles.columns, y = tile / tiles.columns;
      for (std::int64_t dy = -1; dy <= 1; ++dy)
        for (std::int64_t dx = -1; dx <= 1; ++dx)
          if (x + dx >= 0 && x + dx < tiles.columns && y + dy >= 0 && y + dy < tiles.rows)
            ++accumWords[ACCUM_HEADER + (y + dy) * tiles.columns + (x + dx)];
    };

    // Budgeted bake (--opt bakebudget=N tiles a frame; 0 bakes every tile at once). Moving the
    // boundary forward from `baked` to `bakeTarget` re-bakes the union of the tiles the crossed
    // strokes reach. Those tiles are baked at the new boundary into `staging`, N a frame,
    // while the room keeps reading the old atlas, which stays consistent with `baked`. The
    // frame the last one is done copies them all into the atlas and moves `baked`, so every
    // frame is exact and each tile is baked once.
    Texture       staging      = createRenderTexture(dev, STAGING_SIDE, STAGING_SIDE, VK_FORMAT_R8G8B8A8_SRGB, 1);
    Pass          stagingPass  = createPass(dev, { { &staging, Load::Keep } });
    Program       stageProg    = createProgram(dev, stagingPass, layout, "bake.vert", "bake.frag", rectLayout);
    std::uint32_t stagingSlots = (STAGING_SIDE / BAKE_ALIGN) * (STAGING_SIDE / BAKE_ALIGN);
    // The budget is time (--opt bakems=X, the default): each frame stages as many tiles as fit
    // in X ms of bake pass, by the measured cost of a tile. --opt bakebudget=N stages a fixed N
    // tiles a frame instead. Either at 0 turns the budget off: every tile in one frame.
    bool          fixedTiles = args.options.count("bakebudget") > 0;
    std::uint32_t tileBudget = fixedTiles ? std::stoul(args.options.at("bakebudget")) : 0;
    float         bakeMs     = args.options.count("bakems") ? std::stof(args.options.at("bakems")) : BAKE_MS;
    bool          budgeted   = fixedTiles ? tileBudget > 0 : bakeMs > 0.0f;
    // --opt bakecatchup=X: how far the budget may grow while a long direct window waits (1: never).
    float         bakeCatchup = args.options.count("bakecatchup") ? std::stof(args.options.at("bakecatchup")) : BAKE_CATCHUP;
    if (!(bakeCatchup >= 1.0f)) throw std::runtime_error("--opt bakecatchup= must be >= 1");
    // While the stirrers or the mixer run, strokes come every frame for seconds on end, and a
    // grown budget, which the cost model also underestimates there, makes the long frames:
    // the catch-up is capped at --opt autocatchup= (mix run at 1080p: frame p99 26.8 -> 20.0 ms).
    float autoCatchup = args.options.count("autocatchup") ? std::stof(args.options.at("autocatchup"))
                                                          : std::min(AUTO_CATCHUP, bakeCatchup);
    if (!(autoCatchup >= 1.0f)) throw std::runtime_error("--opt autocatchup= must be >= 1");
    // Settling (walls and balls scenes): hybrid keeps the `recent` strokes direct so painting
    // doesn't re-bake on every segment, but once nothing has changed for --opt settle= seconds
    // they are baked too, and a still scene costs what the bake does. 0 turns it off; the room
    // scene (the evaluation) keeps them direct, as measured.
    float settleS = args.options.count("settle") ? std::stof(args.options.at("settle")) : (scene == SCENE_ROOM ? 0.0f : SETTLE_S);
    if (!(settleS >= 0.0f)) throw std::runtime_error("--opt settle= must be >= 0");
    double        maxCatchup  = 1.0;  // the largest catch-up factor used
    // A tile's cost is predicted by its weight: TILE_BASE plus the strokes a texel there walks
    // (the mean list length of the stroke-grid cells under it). The bake time of frames that
    // only staged tiles, over the weight they staged, gives the ms per unit of weight.
    double unitMs      = UNIT_MS_GUESS;
    double lastWeight  = 0.0;  // weight the last frame staged (0: none, or it baked into the atlas too)
    // What the last frame's bake did, for --opt csv: tiles baked straight into the atlas
    // (unbudgeted), tiles staged, the staged weight and its predicted ms, the catch-up.
    struct BakeFrame {
      std::uint32_t atlasTiles = 0;
      std::uint32_t staged     = 0;
      double        weight     = 0.0;
      double        predicted  = 0.0;
      double        catchup    = 1.0;
    } bakeFrame;
    auto budgetText = [&] {
      std::ostringstream out;
      if (!budgeted) out << "no budget";
      else if (fixedTiles) out << tileBudget << " tiles a frame";
      else out << std::setprecision(3) << bakeMs << " ms a frame, " << unitMs * 1000.0 << " us a unit of tile weight now";
      return out.str();
    };
    struct BakeBatch {
      bool                       active = false;
      std::uint32_t              target = 0;  // the boundary the staged tiles are baked at
      std::vector<std::uint32_t> tiles;       // atlas tile indices; tile i goes to staging slot i
      std::size_t                next   = 0;  // tiles [0, next) are in staging
      std::vector<double>        weight;      // per tile: its predicted cost (time budget)
    } batch;
    Buffer rectBuffer = createBuffer(dev, (tiles.dirty.size() + stagingSlots) * sizeof(BakeQuad),
                                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

    // A design is static, so its room starts hybrid: the design is baked at start-up and only
    // new paint is drawn directly.
    std::uint32_t method = design == "none" ? METHOD_DIRECT : METHOD_HYBRID;
    if (args.options.count("method")) {
      std::string name = args.options.at("method");
      method           = 0;
      while (method < METHOD_COUNT && name != METHOD_NAMES[method]) ++method;
      if (method == METHOD_COUNT)
        throw std::runtime_error("--opt method= takes direct, baked, hybrid or select, not " + name);
    }
    std::uint32_t recent = args.options.count("recent") ? std::stoul(args.options.at("recent")) : HYBRID_RECENT;
    bool          rebakeAll  = args.options.count("rebake") && args.options.at("rebake") == "all";
    std::uint32_t baked      = 0;  // strokes in the atlas once the dirty tiles are baked
    std::uint32_t bakeTarget = 0;  // where the budgeted bake is taking `baked`
    std::uint32_t lastTiles  = 0;  // tiles drawn by the last bake
    std::uint32_t bakeRuns   = 0;  // frames that ran the bake pass, and the tiles they drew
    std::uint64_t bakedTiles = 0;
    std::uint32_t bakeFlips  = 0;  // budgeted moves of `baked` completed
    bool          fullMips   = false;  // rebuild every mip level after a bake (the bakecheck reference)
    auto stagingSlot = [](std::uint32_t i) {
      std::uint32_t columns = STAGING_SIDE / BAKE_ALIGN;
      return glm::uvec2(i % columns, i / columns) * BAKE_ALIGN;
    };
    for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);  // base paint

    auto reach = [](const Stroke& s) { return MIXWELL_MASK_R_FACTOR * s.r + GRID_PAD; };
    // Moves the bake boundary to `target` now: every tile the crossed strokes reach is marked
    // and re-baked in the next frame, whatever the budget. A staged batch is dropped (its
    // tiles are among the ones marked, or the strokes it baked are gone).
    auto setBaked = [&](std::uint32_t target) {
      target = std::min<std::uint32_t>(target, static_cast<std::uint32_t>(strokes.size()));
      for (std::uint32_t i = std::min(target, baked); i < std::max(target, baked); ++i)
        markStroke(atlasLayout, strokes[i], reach(strokes[i]), tiles);
      baked      = target;
      bakeTarget = target;
      batch      = BakeBatch{};
    };
    // Asks for `baked` to reach `target`: forward moves go through the budget, others at once.
    auto aimBake = [&](std::uint32_t target) {
      target = std::min<std::uint32_t>(target, static_cast<std::uint32_t>(strokes.size()));
      if (!budgeted || target < baked) setBaked(target);
      else bakeTarget = target;
    };
    // Before a stroke leaves the list: if it is in the bake, the bake has to lose it, and a
    // batch staged with it is stale.
    auto removing = [&](std::uint32_t index) {
      if (batch.active && index < batch.target) batch = BakeBatch{};
      bakeTarget = std::min(bakeTarget, index);
      if (index >= baked) return;
      for (std::uint32_t i = index; i < baked; ++i) markStroke(atlasLayout, strokes[i], reach(strokes[i]), tiles);
      baked = index;
    };
    // After the strokes change: baked shows everything; hybrid and select re-bake once more
    // than `recent` strokes are waiting; direct leaves the bake alone.
    auto usesRecent = [&] { return method == METHOD_HYBRID || method == METHOD_SELECT || method == METHOD_ACCUM; };
    auto bakePolicy = [&] {
      auto count = static_cast<std::uint32_t>(strokes.size());
      if (method == METHOD_BAKED) aimBake(count);
      if (usesRecent() && count - bakeTarget > recent) aimBake(count);
    };
    // At start-up the bake is made whole at once.
    if (method == METHOD_BAKED) setBaked(static_cast<std::uint32_t>(strokes.size()));
    if (usesRecent())
      setBaked(static_cast<std::uint32_t>(strokes.size()) - (settleS > 0.0f ? 0u : std::min<std::uint32_t>(recent, strokes.size())));

    // Frames are submitted and waited for one at a time, so neither buffer is in use here.
    // Both are host-mapped: the writes below land straight in them.
    LiveGrid      liveGrid{};
    std::uint32_t shownCount = 0;  // strokes the header last said, live tail included
    auto writeHeader = [&](std::uint32_t count) {
      shownCount = count;
      StrokeHeader header{};
      header.count     = count;
      header.baked     = baked;
      header.method    = method;
      header.ground    = ground;
      header.groundScale = designScale;
      header.plain       = plainMask;
      header.atlasSize = glm::vec2(atlasLayout.width, atlasLayout.height);
      for (std::size_t s = 0; s < atlasLayout.regions.size(); ++s) {
        const BakeRegion& r    = atlasLayout.regions[s];
        glm::vec2         size = header.atlasSize;
        float             tpm  = atlasLayout.texelsPerMetre;
        header.bake[s].map     = glm::vec4(glm::vec2(tpm) / size, (glm::vec2(r.origin) - r.trayMin * tpm) / size);
        header.bake[s].covers  = glm::vec4(r.trayMin, r.trayMax);
      }
      std::memcpy(strokeBuffer.mapped, &header, sizeof(header));
    };
    // strokes[from..] and then the live tails, if any, in the slots after the last stroke.
    auto writeStrokes = [&](std::size_t from, const std::vector<Stroke>* tails) {
      auto* slots = reinterpret_cast<Stroke*>(static_cast<std::uint8_t*>(strokeBuffer.mapped) + sizeof(StrokeHeader));
      if (from < strokes.size()) std::memcpy(slots + from, strokes.data() + from, (strokes.size() - from) * sizeof(Stroke));
      if (tails != nullptr)
        for (std::size_t k = 0; k < tails->size(); ++k) slots[strokes.size() + k] = (*tails)[k];
    };
    // Copies the grid words changed since the last flush (all of them after a reset, or when
    // the grid outgrows its buffer).
    auto flushGrid = [&] {
      VkDeviceSize need = liveGrid.words.size() * sizeof(std::uint32_t);
      if (need > gridBuffer.size) {
        vkDeviceWaitIdle(dev.device);
        destroyBuffer(dev, gridBuffer);
        gridBuffer = createBuffer(dev, std::max(need, 2 * gridBuffer.size), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        for (VkDescriptorSet set : descs.sets) bindStorage(dev, set, 1, gridBuffer);
        liveGrid.full = true;
      }
      auto* dst = static_cast<std::uint32_t*>(gridBuffer.mapped);
      if (liveGrid.full) std::memcpy(dst, liveGrid.words.data(), need);
      else
        for (std::uint32_t w : liveGrid.dirty) dst[w] = liveGrid.words[w];
      liveGrid.dirty.clear();
      liveGrid.full = false;
    };
    // The grid and the buffer hold these live tails at indices strokes.size() and on.
    std::vector<Stroke> lastTails;
    double              stillS = 0.0;  // seconds since the strokes or the live tails last changed (settle)
    // Everything again: every stroke, and the grid rebuilt (and compacted) from them. That
    // drops the live tails, so painting sends them again next frame.
    auto uploadStrokes = [&] {
      writeHeader(static_cast<std::uint32_t>(strokes.size()));
      writeStrokes(0, nullptr);
      resetLiveGrid(liveGrid, strokes, traySizes, cellSize, binning, &gridStats);
      flushGrid();
      lastTails.clear();
    };
    uploadStrokes();

    // Live painting (src/utils/Painter.h), shared by the window and the headless --opt paint=1
    // benchmark. Only what changed is written: the header, the new strokes, the live tail
    // (the newest stroke, never in `strokes`, so never baked and always recent), and the
    // grid cells they reach.
    PaintSettings paintSettings{};
    // --opt brushr=m sets the brush radius; [ and ] change it in the window. --opt tines=n
    // paints with a comb of n tines across it; R cycles 1 / 5 / 9 tines in the window.
    // The window paints with a brush large enough to see on the design; headless runs keep the
    // 3 cm tine the paint benchmarks were measured with.
    paintSettings.radius    = args.options.count("brushr") ? std::stof(args.options.at("brushr"))
                                                           : (args.headless ? TINE_RADIUS : BRUSH_RADIUS);
    if (!(paintSettings.radius > 0.0f)) throw std::runtime_error("--opt brushr= must be > 0");
    paintSettings.tines     = args.options.count("tines") ? std::stoul(args.options.at("tines")) : 1;
    if (paintSettings.tines < 1 || paintSettings.tines > 32) throw std::runtime_error("--opt tines= wants 1..32");
    if (args.options.count("tineshare")) paintSettings.tineShare = std::stof(args.options.at("tineshare"));
    paintSettings.minStroke = MIN_STROKE;
    paintSettings.segment   = args.options.count("seglen") ? std::stof(args.options.at("seglen")) : SEGMENT_LEN;
    if (!(paintSettings.segment > 0.0f)) throw std::runtime_error("--opt seglen= must be > 0");
    Painter painter{};
    bool    warnedFull = false;
    // Where each painted curve starts in `strokes`, for undo: a comb's tines are interleaved,
    // so its curves can't be found by following chains back the way lastCurveStart does.
    std::vector<std::size_t> curveStarts;
    std::vector<Stroke>      contactDrops;  // ink drops the balls' touches lay (sculptFrame), committed with the paint
    Pouring                  pouring{};     // the joined balls' ink running together (sculptFrame), likewise
    pouring.settings.radius    = POUR_TINE;
    pouring.settings.segment   = SEGMENT_LEN;
    pouring.settings.minStroke = MIN_STROKE;
    pouring.dropR = args.options.count("pourdrop") ? std::stof(args.options.at("pourdrop")) : POUR_DROP;
    if (!(pouring.dropR > 0.0f)) throw std::runtime_error("--opt pourdrop= must be > 0");
    // The bake's ink at tray point `tray` of a surface, as a drop's ink (Stroke.h dropInk): the
    // atlas is sRGB, so its bytes are the code. Strokes past the bake boundary aren't in it.
    auto bakedInk = [&](std::uint32_t surface, glm::vec2 tray) {
      const BakeRegion& r = atlasLayout.regions[surface];
      glm::vec2 t = glm::vec2(r.origin) + (tray - r.trayMin) * atlasLayout.texelsPerMetre;
      t           = glm::clamp(t, glm::vec2(r.origin), glm::vec2(r.origin + r.size) - 1.0f);
      std::vector<std::uint8_t> rgba = readTexelBytes(dev, atlas, 0, static_cast<std::uint32_t>(t.x), static_cast<std::uint32_t>(t.y));
      return dropInk(rgba[0], rgba[1], rgba[2]);
    };
    // `stirDt`: seconds the ink ball's stirrers (and the ball mixer) advance this frame (0 holds them). Their
    // strokes go in after the player's, and their tails after the player's tail.
    auto applyPaint = [&](BrushSample brush, double stirDt) {
      if (brush.hit && isPlain(brush.surface)) brush.hit = false;  // plain stone takes no paint
      crossSeam(painter, brush);
      PaintStep   step    = paint(painter, brush, paintSettings);
      PaintStep   stir    = stirInk(ink, stirDt);
      PaintStep   mix     = mixBalls(mixer, stirDt, ballList, roomData.mesh, bakedInk);
      std::size_t before  = strokes.size();
      auto commit = [&](const std::vector<Stroke>& from) {
        for (const Stroke& s : from) {
          if (strokes.size() >= MAX_STROKES) {
            if (!warnedFull) std::cout << label("paint") << "stroke buffer full (" << MAX_STROKES << "), dropping" << std::endl;
            warnedFull = true;
            break;
          }
          strokes.push_back(s);
        }
      };
      commit(step.committed);
      if (step.started) curveStarts.push_back(strokes.size());
      commit(stir.committed);
      commit(mix.committed);
      commit(contactDrops);  // the balls' touches (sculptFrame)
      contactDrops.clear();
      commit(pouring.step.committed);  // and their pours
      pouring.step.committed.clear();
      bool changed = strokes.size() > before;
      if (changed) bakePolicy();
      std::vector<Stroke> tails = step.tails;
      tails.insert(tails.end(), stir.tails.begin(), stir.tails.end());
      tails.insert(tails.end(), mix.tails.begin(), mix.tails.end());
      tails.insert(tails.end(), pouring.step.tails.begin(), pouring.step.tails.end());
      if (strokes.size() + tails.size() > MAX_STROKES) tails.clear();  // the tails need free slots too
      bool tailMoved = tails.size() != lastTails.size();
      for (std::size_t k = 0; !tailMoved && k < tails.size(); ++k)
        tailMoved = tails[k].a != lastTails[k].a || tails[k].b != lastTails[k].b;
      if (changed || tailMoved) {
        // The old tails come off newest first, so each is the newest in its cells.
        for (std::size_t k = lastTails.size(); k-- > 0;)
          popLiveGrid(liveGrid, lastTails[k], static_cast<std::uint32_t>(before + k));
        for (std::size_t i = before; i < strokes.size(); ++i)
          pushLiveGrid(liveGrid, strokes[i], static_cast<std::uint32_t>(i));
        for (std::size_t k = 0; k < tails.size(); ++k)
          pushLiveGrid(liveGrid, tails[k], static_cast<std::uint32_t>(strokes.size() + k));
        writeHeader(static_cast<std::uint32_t>(strokes.size() + tails.size()));
        writeStrokes(before, &tails);
        flushGrid();
      }
      lastTails = tails;
      if (changed || tailMoved) stillS = 0.0;
      return step;
    };
    // Settling (settleS above): call once a frame, dt seconds on.
    auto settleBake = [&](double dt) {
      stillS += dt;
      auto count = static_cast<std::uint32_t>(strokes.size());
      if (settleS > 0.0f && stillS >= settleS && usesRecent() && lastTails.empty() && bakeTarget < count) aimBake(count);
    };
    // After strokes are taken away (undo, clear, the time-lapse), every curve, the player's
    // and the stirrers', ends; one still held starts again next frame.
    auto endCurves = [&] {
      painter.active = false;
      for (Painter& p : ink.stirrers) p.active = false;
      for (Painter& p : mixer.tines) p.active = false;
      pouring.tines.clear();
      pouring.step = PaintStep{};
    };

    // Sculpting by hand (Sculpt.h), shared by the window and the headless --opt pulledge=1:
    //  - Left button: a curve painted on the ball that runs off its edge pulls the ball out
    //    after it, like taffy. The material point under the brush when it left the ball is
    //    gripped at the distance it was at, and follows the crosshair until the button is
    //    let go. Drag back towards the ball (or scroll down) to pull it back in. While the
    //    ball is gripped the brush paints nothing, so the curve ends where it left the ball.
    //  - Right button pressed on the ball grips the point under the crosshair the same way,
    //    without painting.
    //  - Scrolling while gripping brings the grip nearer (up) or pushes it away (down).
    //  - Easing (X held in the window) brings the ball back towards round.
    //  - Two balls (--opt balls=2): a ball can't go into the other (pushOut, Sculpt.h). While
    //    a gripped ball's arm presses on the other, each touch lays an ink drop on both, of the
    //    other one's ink where they touch (the bake's colour there): the ink pushes the ball's
    //    own aside in sharp rings, and painting or stirring afterwards marbles the two together.
    struct SculptHand {
      bool        gripping = false;
      int         button   = 0;      // GLFW_MOUSE_BUTTON_LEFT or _RIGHT: the one holding the grip
      std::size_t ball     = 0;      // which ball (ballList)
      Grip        grip{};
      float       dist     = 0.0f;   // metres from the eye the grip is held at
      double      scroll   = 0.0;    // wheel notches since the last frame
      int         onBall   = -1;     // the ball the crosshair was on last frame (-1: none)
      Grip        lastBall{};        // where, and how far
      float       lastDist = 0.0f;
      bool        rightWas = false;
      bool        snapped  = false;  // pulled past its limit: the grip let go (until the button is)
    } hand;
    // The balls touching: when the last drops were laid (sculptClock seconds), and where.
    struct Touch {
      bool      was  = false;
      double    last = -1e9;
      glm::vec2 at{0.0f};
    } touch;
    bool                fused        = false;  // the balls' neck holds
    float fuseNeck = args.options.count("neck") ? std::stof(args.options.at("neck")) : FUSE_NECK;
    if (!(fuseNeck >= 0.0f && fuseNeck <= 0.12f)) throw std::runtime_error("--opt neck= wants 0..0.12 (0: no neck)");
    float fuseMeet = args.options.count("neckmeet") ? std::stof(args.options.at("neckmeet")) : FUSE_MEET_WIDE;
    if (!(fuseMeet >= 0.0f)) throw std::runtime_error("--opt neckmeet= must be >= 0");
    float fuseFillet = args.options.count("fillet") ? std::stof(args.options.at("fillet")) : FUSE_FILLET;
    if (!(fuseFillet >= 0.0f && fuseFillet <= 0.1f)) throw std::runtime_error("--opt fillet= wants 0..0.1");
    float fuseGrow = args.options.count("fusegrow") ? std::stof(args.options.at("fusegrow")) : FUSE_GROW_S;
    if (!(fuseGrow >= 0.0f)) throw std::runtime_error("--opt fusegrow= must be >= 0");
    float pourS = args.options.count("pour") ? std::stof(args.options.at("pour")) : POUR_S;
    if (!(pourS >= 0.0f)) throw std::runtime_error("--opt pour= must be >= 0 (0: no pouring)");
    float fuseAge = 0.0f;  // seconds the balls have been joined
    float fuseBlend = args.options.count("fuseblend") ? std::stof(args.options.at("fuseblend")) : FUSE_BLEND;
    if (!(fuseBlend >= 0.0f && fuseBlend <= 0.08f)) throw std::runtime_error("--opt fuseblend= wants 0..0.08 (0: none)");
    bool  blendShown = false;  // roomBlend holds a cross-fade
    // --opt fuseshade=0: the cross-fade leaves the shading normals alone (colour only).
    bool  bridgeOn   = !(args.options.count("bridge") && args.options.at("bridge") == "0");
    float bridgeRadius = args.options.count("bridgeradius") ? std::stof(args.options.at("bridgeradius")) : BRIDGE_RADIUS;
    if (!(bridgeRadius > 0.0f && bridgeRadius <= 0.1f)) throw std::runtime_error("--opt bridgeradius= wants (0, 0.1]");
    // With the bridge the join has no crease to light over, and the normals stay the balls' own.
    float fuseShade  = args.options.count("fuseshade") ? (args.options.at("fuseshade") == "0" ? 0.0f : 1.0f)
                                                       : (bridgeOn ? 0.0f : 1.0f);
    Bridge bridge{};
    bool   bridgeShown = false;
    float blendWait  = 0.0f;   // seconds until it is next found
    double              sculptClock  = 0.0;
    int                 touches      = 0;  // drop pairs laid
    float contactDropR = args.options.count("contactdrop") ? std::stof(args.options.at("contactdrop")) : CONTACT_DROP_R;
    if (!(contactDropR > 0.0f)) throw std::runtime_error("--opt contactdrop= must be > 0");
    // Ball k's arm touched ball `other` (contact c, from pushOut) while gripped: lays the pair
    // of drops, at the touch's start, then every CONTACT_EVERY seconds or when it slides
    // further than a drop's radius.
    auto touchDrops = [&](std::size_t k, const BallContact& touched) {
      const Contact& c     = touched.contact;
      int            other = touched.other;
      if (other < 0 || !c.touching) {
        touch.was = false;
        return;
      }
      const Ball&   a  = ballList[k];
      const Ball&   b  = ballList[static_cast<std::size_t>(other)];
      const Vertex& va = roomData.mesh.vertices[a.sculpt.first + c.vertex];
      const Vertex& vb = roomData.mesh.vertices[b.sculpt.first + nearestVertex(b.sculpt, roomData.mesh, va.pos)];
      bool due = !touch.was || sculptClock - touch.last >= CONTACT_EVERY || glm::length(va.uv - touch.at) > contactDropR;
      touch.was = true;
      if (!due) return;
      touch.last = sculptClock;
      touch.at   = va.uv;
      float inkA = bakedInk(a.surface, va.uv);
      float inkB = bakedInk(b.surface, vb.uv);
      contactDrops.push_back(dropStroke(a.surface, va.uv, contactDropR, inkB));
      contactDrops.push_back(dropStroke(b.surface, vb.uv, contactDropR, inkA));
      if (touches++ == 0) std::cout << label("sculpt") << "the balls touch: trading ink" << std::endl;
    };
    // Moves the balls for this frame, then aims (at the new shapes): returns aimAt()'s result.
    // `pointer`'s forward is the aim: the crosshair's (the camera), or in the balls' orbit
    // viewer the ray through the cursor.
    auto sculptFrame = [&](const FlyCamera& pointer, bool left, bool right, bool easing, float dt, glm::vec3* world) {
      if (ballList.empty()) return aimAt(roomData, pointer, world);
      sculptClock += dt;
      std::vector<bool> moved(ballList.size(), false);
      // The balls' own shapes, without the neck between them (laid back on below).
      for (Ball& b : ballList) liftNeck(b.sculpt, roomData.mesh);
      if (hand.gripping && !(hand.button == GLFW_MOUSE_BUTTON_LEFT ? left : right)) {
        hand.gripping = false;
        touch.was     = false;
        std::ostringstream cm;
        cm << std::fixed << std::setprecision(1) << 100.0f * maxOffset(ballList[hand.ball].sculpt, roomData.mesh);
        std::cout << label("sculpt") << "let go: the ball is up to " << cm.str() << " cm from round" << std::endl;
      }
      if (hand.gripping && !hand.snapped) {
        Sculpt& sculpt = ballList[hand.ball].sculpt;
        // Scrolling up brings the grip nearer: the ball comes out towards you.
        hand.dist   = std::max(SCULPT_NEAREST, hand.dist - SCULPT_SCROLL * static_cast<float>(hand.scroll));
        float     eps   = sculptR > 0.0f ? sculptR : std::max(paintSettings.radius, SCULPT_MIN_R);
        glm::vec3 delta = pointer.eye() + hand.dist * pointer.forward() - gripPoint(sculpt, roomData.mesh, hand.grip);
        // A fast swing doesn't drag metres in one frame (hundreds of steps): the grip follows
        // at most SCULPT_MAX_DRAG a frame and catches up over the next ones.
        if (glm::length(delta) > SCULPT_MAX_DRAG) delta *= SCULPT_MAX_DRAG / glm::length(delta);
        BallContact touched{};
        if (glm::length(delta) > 1e-5f) {
          // Each step is kept out of the other ball; the deepest touch of the frame counts.
          bool whole = grab(sculpt, roomData.mesh, hand.grip, delta, eps, sculptStretch, [&] {
            BallContact c = collide(hand.ball);
            if (c.deeper(touched)) touched = c;
          });
          moved[hand.ball] = true;
          // At its limit the arm stops; pulled on well past that, the grip lets go like taffy
          // and the arm is left to the surface tension.
          glm::vec3 behind = pointer.eye() + hand.dist * pointer.forward() - gripPoint(sculpt, roomData.mesh, hand.grip);
          // Pressed on the other ball, it is the ball that stops the arm, not its limit: it holds.
          if (!whole && !touched.contact.touching && glm::length(behind) > SCULPT_SNAP) {
            hand.snapped = true;
            std::cout << label("sculpt") << "pulled past its limit: let go" << std::endl;
          }
        }
        touchDrops(hand.ball, touched);
      }
      hand.scroll = 0.0;
      for (std::size_t k = 0; k < ballList.size(); ++k) {
        Sculpt& sculpt = ballList[k].sculpt;
        // Surface tension, every frame the ball is shaped (Sculpt.h).
        if (sculpt.shaped && sculptTension > 0.0f) {
          tension(sculpt, roomData.mesh, perFrame(sculptTension, dt));
          moved[k] = true;
        }
        if (easing && sculpt.shaped) {
          settle(sculpt, roomData.mesh, std::exp(-dt / SCULPT_SETTLE));
          moved[k] = true;
          if (!sculpt.shaped) std::cout << label("sculpt") << "the ball is round again" << std::endl;
        }
        // Still kept out of the other ball after the tension has had its way. Only the ball
        // last held gives way (hand.ball); the other is what it gives way to. Pushed both
        // ways, each ball's push (measured to the other's nearest vertex, coarser than the
        // gap) left the other a little inside, which it then pushed out of: they ratcheted
        // apart every frame, and in the neck, where the tension is held off, into shards.
        if (moved[k] && ballList.size() > 1 && k == hand.ball) collide(k);
      }
      // The neck (Sculpt.h updateNeck): it forms where the balls come within FUSE_START and
      // holds until they are pulled further apart than it reaches; X lets it go.
      float neckGap = 1e30f, neckReach = fuseNeck;
      if (ballList.size() == 2 && fuseNeck > 0.0f) {
        // The neck opens over fuseGrow seconds, fast at first and slowing, as the square root
        // of time, the way the bridge between two drops that touch widens: its reach from
        // FUSE_FIRST to fuseNeck, the gap within which the two meet from FUSE_MEET to fuseMeet
        // (at most half the reach, so the surfaces still part smoothly), and its fillet.
        NeckShape shape{};
        float first    = std::min(FUSE_FIRST, fuseNeck);
        float grow     = fuseGrow > 0.0f ? std::sqrt(std::min(1.0f, fuseAge / fuseGrow)) : 1.0f;
        shape.reach    = first + grow * (fuseNeck - first);
        shape.plateau  = std::min(FUSE_MEET + grow * (std::max(fuseMeet, FUSE_MEET) - FUSE_MEET), 0.5f * shape.reach);
        // Its fillet rounds the waist, and the ink bulge is calmed over the wider join.
        shape.fillet    = grow * fuseFillet;
        shape.filletGap = shape.reach;
        shape.calmIn   += grow * (FUSE_CALM_IN - shape.calmIn);
        shape.calmOut  += grow * (FUSE_CALM_OUT - shape.calmOut);
        if (bridgeOn) shape.pull = 0.0f;  // the bridge joins them; the balls stay as they are
        float rate     = perFrame(FUSE_RATE, dt);
        bool  changed  = false;
        float gap      = updateNeck(ballList[0].sculpt, ballList[1].sculpt, roomData.mesh, ballList[0].centre,
                                    ballList[1].centre, SPHERE_R, fused, shape, rate, &changed);
        bool  now      = !easing && gap <= (fused ? shape.reach : FUSE_START);
        if (now != fused) {
          std::cout << label("sculpt") << (now ? "the balls run together" : "the balls part");
          if (now && pourS > 0.0f) std::cout << ": their ink pours both ways for " << pourS << " s";
          std::cout << std::endl;
          fuseAge      = 0.0f;
          pouring.left = now && pourS > 0.0f ? POUR_DELAY + pourS : 0.0;
          pouring.wait = POUR_DELAY;
        }
        fused = now;
        if (fused) fuseAge += dt;
        if (changed) moved[0] = moved[1] = true;
        neckGap   = gap;
        neckReach = shape.reach;
      }
      for (std::size_t k = 0; k < ballList.size(); ++k) {
        layNeck(ballList[k].sculpt, roomData.mesh);
        if (moved[k]) {
          refreshFrame(ballList[k].sculpt, roomData.mesh);
          uploadBall(ballList[k]);
        }
      }
      // The cross-fade at the join (blendAcross): it opens with the neck, is found 30 times a
      // second, and is cleared once when they part.
      if (ballList.size() == 2) {
        float strength = fused && fuseBlend > 0.0f ? std::sqrt(std::min(1.0f, fuseAge / std::max(fuseGrow, 1e-3f))) : 0.0f;
        blendWait -= dt;
        if ((strength > 0.0f && blendWait <= 0.0f) || (strength == 0.0f && blendShown)) {
          blendWait = FUSE_BLEND_EVERY;
          std::vector<JoinBlend> blend;
          for (std::size_t k = 0; k < 2; ++k) {
            const Ball& b = ballList[k];
            const Ball& o = ballList[1 - k];
            blendAcross(b.sculpt, roomData.mesh, o.sculpt, fuseBlend, strength, static_cast<float>(o.surface), fuseShade, blend);
            std::memcpy(static_cast<JoinBlend*>(roomBlend.mapped) + b.sculpt.first, blend.data(), blend.size() * sizeof(JoinBlend));
          }
          blendShown = strength > 0.0f;
        }
      }
      // The bridge, rebuilt every frame the balls are joined (they move, and so does the rim).
      bridgeShown = false;
      if (bridgeOn && ballList.size() == 2 && fused) {
        float       grow = fuseGrow > 0.0f ? std::sqrt(std::min(1.0f, fuseAge / fuseGrow)) : 1.0f;
        BridgeShape bs{};
        bs.radius = BRIDGE_FIRST + grow * (bridgeRadius - BRIDGE_FIRST);
        bs.reach = BRIDGE_REACH;
        float apart = std::clamp((neckGap - FUSE_START) / std::max(neckReach - FUSE_START, 1e-3f), 0.0f, 1.0f);
        bs.pinch = BRIDGE_PINCH * apart * apart * (3.0f - 2.0f * apart);
        const JoinBlend* blends = static_cast<const JoinBlend*>(roomBlend.mapped);
        if (makeBridge(ballList[0].sculpt, ballList[1].sculpt, roomData.mesh, blends + ballList[0].sculpt.first,
                       blends + ballList[1].sculpt.first, static_cast<float>(ballList[0].surface),
                       static_cast<float>(ballList[1].surface), bs, bridge)) {
          std::memcpy(bridgeMesh.vertices.mapped, bridge.vertices.data(), bridge.vertices.size() * sizeof(Vertex));
          std::memcpy(bridgeBlend.mapped, bridge.blend.data(), bridge.blend.size() * sizeof(JoinBlend));
          bridgeShown = true;
          // IMC_BRIDGE_DUMP=<file>: the bridge and the two balls as an OBJ (debugging), each frame.
          if (const char* dump = std::getenv("IMC_BRIDGE_DUMP")) {
            std::ofstream obj(dump);
            for (const Vertex& v : bridge.vertices) obj << "v " << v.pos.x << ' ' << v.pos.y << ' ' << v.pos.z << '\n';
            std::uint32_t base = static_cast<std::uint32_t>(bridge.vertices.size());
            for (const Ball& b : ballList)
              for (std::uint32_t i = 0; i < b.sculpt.rest.size(); ++i) {
                const glm::vec3& p = roomData.mesh.vertices[b.sculpt.first + i].pos;
                obj << "v " << p.x << ' ' << p.y << ' ' << p.z << '\n';
              }
            std::vector<std::uint32_t> idx = bridgeIndices();
            obj << "g bridge\n";
            for (std::size_t k = 0; k < idx.size(); k += 3) obj << "f " << idx[k] + 1 << ' ' << idx[k + 1] + 1 << ' ' << idx[k + 2] + 1 << '\n';
            for (const Ball& b : ballList) {
              obj << "g ball" << b.surface << '\n';
              for (std::size_t k = 0; k < b.sculpt.triangles.size(); k += 3)
                obj << "f " << base + b.sculpt.triangles[k] + 1 << ' ' << base + b.sculpt.triangles[k + 1] + 1 << ' '
                    << base + b.sculpt.triangles[k + 2] + 1 << '\n';
              base += static_cast<std::uint32_t>(b.sculpt.rest.size());
            }
            obj << "# axis " << bridge.axis.x << ' ' << bridge.axis.y << ' ' << bridge.axis.z << " middle " << bridge.middle.x << ' '
                << bridge.middle.y << ' ' << bridge.middle.z << " gap " << bridge.gap << '\n';
          }
        }
      }
      if (!bridgeShown) bridge.ok = false;
      // Joined, their ink runs together (Pouring): a pour every POUR_EVERY seconds, by turns,
      // once the two overlap (until then, each frame tries again).
      if (ballList.size() == 2 && fused && pouring.left > 0.0) {
        pouring.left -= dt;
        pouring.wait -= dt;
        if (pouring.wait <= 0.0 && startPour(pouring, ballList, roomData.mesh, pouring.count % 2, bakedInk, bridge)) {
          pouring.wait = POUR_EVERY;
          ++pouring.count;
        }
        if (pouring.left <= 0.0)
          std::cout << label("sculpt") << pouring.count << " pours so far, " << strokes.size() << " strokes in all" << std::endl;
      }
      flowPours(pouring, dt);

      RayHit    ray{};
      glm::vec4 aim    = aimAt(roomData, pointer, world, &ray);
      int       onBall = -1;
      for (std::size_t k = 0; k < ballList.size() && aim.w == AIM_HIT; ++k)
        if (static_cast<std::uint32_t>(aim.z) == ballList[k].surface) onBall = static_cast<int>(k);
      Grip here{};
      if (onBall >= 0) {
        const Ball& ball = ballList[static_cast<std::size_t>(onBall)];
        here = gripOf(ball.sculpt, roomData.mesh, (3 * ray.triangle - roomData.surfaces[ball.surface].firstIndex) / 3,
                      pointer.eye() + ray.t * pointer.forward());
      }
      auto start = [&](int button, std::size_t ball, Grip grip, float dist) {
        hand.gripping = true;
        hand.snapped  = false;
        hand.button   = button;
        hand.ball     = ball;
        hand.grip     = grip;
        hand.dist     = dist;
        hand.scroll   = 0.0;
        touch.was     = false;
      };
      if (!hand.gripping && right && !hand.rightWas && onBall >= 0)
        start(GLFW_MOUSE_BUTTON_RIGHT, static_cast<std::size_t>(onBall), here, ray.t);
      if (!hand.gripping && left && onBall < 0 && hand.onBall >= 0 && painter.active &&
          painter.surface == ballList[static_cast<std::size_t>(hand.onBall)].surface)
        start(GLFW_MOUSE_BUTTON_LEFT, static_cast<std::size_t>(hand.onBall), hand.lastBall, hand.lastDist);
      hand.rightWas = right;
      hand.onBall   = onBall;
      if (onBall >= 0) {
        hand.lastBall = here;
        hand.lastDist = ray.t;
      }
      return aim;
    };
    // The brush paints nothing while the left button holds the ball.
    auto leftHolds = [&] { return hand.gripping && hand.button == GLFW_MOUSE_BUTTON_LEFT; };

    // Time-lapse (T in the window, --opt timelapse=1 headless): the room's strokes are taken
    // away and laid down again, oldest first, so the marbling builds up from the bare ground.
    // A stroke changes only its own surface, so strokes on different surfaces commute: the
    // replay interleaves the surfaces (each stroke at its share of the way through its own
    // surface's list), every surface develops together, and the end result is the same image.
    // Strokes come back through the painting path (grid pushed in place, only new strokes
    // uploaded). The replay draws direct, since every stroke is new; the method comes back
    // at the end and the bake catches up then.
    struct Replay {
      bool                active = false;
      std::vector<Stroke> all;     // the order the strokes come back in
      std::size_t         next   = 0;
      std::uint32_t       method = METHOD_DIRECT;  // restored at the end
    } replay;
    auto startReplay = [&] {
      if (strokes.empty()) return;
      std::vector<std::size_t> perSurface(STROKE_MAX_SURFACES + 1, 0), rank(strokes.size());
      for (std::size_t i = 0; i < strokes.size(); ++i)
        rank[i] = perSurface[std::min<std::size_t>(strokes[i].surface, STROKE_MAX_SURFACES)]++;
      auto share = [&](std::size_t i) {
        return (rank[i] + 0.5) / perSurface[std::min<std::size_t>(strokes[i].surface, STROKE_MAX_SURFACES)];
      };
      std::vector<std::size_t> order(strokes.size());
      std::iota(order.begin(), order.end(), std::size_t{0});
      std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return share(a) < share(b); });
      replay = Replay{ true, {}, 0, replay.active ? replay.method : method };
      for (std::size_t i : order) replay.all.push_back(strokes[i]);
      removing(0);
      strokes.clear();
      curveStarts.clear();
      endCurves();
      method         = METHOD_DIRECT;
      uploadStrokes();
    };
    // Brings back the first `progress` (0..1) of the strokes.
    auto stepReplay = [&](double progress) {
      if (!replay.active) return;
      std::size_t want = std::min(replay.all.size(),
                                  static_cast<std::size_t>(std::ceil(std::clamp(progress, 0.0, 1.0) * replay.all.size())));
      if (want > replay.next) {
        std::size_t before = strokes.size();
        for (; replay.next < want; ++replay.next) {
          strokes.push_back(replay.all[replay.next]);
          pushLiveGrid(liveGrid, strokes.back(), static_cast<std::uint32_t>(strokes.size() - 1));
        }
        writeHeader(static_cast<std::uint32_t>(strokes.size()));
        writeStrokes(before, nullptr);
        flushGrid();
      }
      if (replay.next == replay.all.size()) {
        replay.active = false;
        method        = replay.method;
        bakePolicy();
        writeHeader(static_cast<std::uint32_t>(strokes.size()));
      }
    };

    // A bake tile's predicted cost (see unitMs): TILE_BASE plus the mean stroke-list length of
    // the stroke-grid cells under it.
    auto tileWeight = [&](std::uint32_t tile) {
      std::uint32_t s = tileSurface(atlasLayout, tiles, tile);
      if (s >= traySizes.size() || liveGrid.words.empty() || liveGrid.words[0] == 0u) return TILE_BASE;
      const BakeRegion&    r    = atlasLayout.regions[s];
      glm::uvec4           rect = tileRect(tiles, tile);
      float                tpm  = atlasLayout.texelsPerMetre;
      glm::vec2            lo   = (glm::vec2(rect.x, rect.y) - glm::vec2(r.origin)) / tpm + r.trayMin;
      glm::vec2            hi   = (glm::vec2(rect.z, rect.w) - glm::vec2(r.origin)) / tpm + r.trayMin;
      const std::uint32_t* g    = &liveGrid.words[4 + 4 * s];
      float                inv  = std::bit_cast<float>(g[3]);
      auto cell = [&](float m, std::uint32_t dim) {
        return static_cast<std::uint32_t>(std::clamp(std::floor(m * inv), 0.0f, static_cast<float>(dim - 1)));
      };
      std::uint32_t x0 = cell(lo.x, g[0]), x1 = cell(std::nextafter(hi.x, lo.x), g[0]);
      std::uint32_t y0 = cell(lo.y, g[1]), y1 = cell(std::nextafter(hi.y, lo.y), g[1]);
      double sum = 0.0;
      for (std::uint32_t y = y0; y <= y1; ++y)
        for (std::uint32_t x = x0; x <= x1; ++x)
          sum += liveGrid.words[GRID_DATA_WORD + 2 * (g[2] + y * g[0] + x) + 1];
      return TILE_BASE + sum / static_cast<double>((x1 - x0 + 1) * (y1 - y0 + 1));
    };

    // Every pass gets a GPU timestamp pair; "frame" spans all of them.
    PassTimer timer  = createPassTimer(dev, TIMED_PASSES);
    auto      record = [&](VkCommandBuffer cmd, const Params& live) {
      // Learn the cost of a unit of weight from the last frame, if it only staged tiles and
      // has been read. Rising faster than falling errs towards staying inside the budget.
      if (lastWeight > 0.0) {
        double ms = lastPassMs(timer, "bake");
        if (ms > 0.0) {
          double sample = ms / lastWeight;
          unitMs        = sample > unitMs ? 0.3 * unitMs + 0.7 * sample : 0.7 * unitMs + 0.3 * sample;
        }
      }
      lastWeight = 0.0;
      bakeFrame  = BakeFrame{};
      // The accum fill rate, steered by the last frame's room pass (read before the reset).
      if (!accumFixed && method == METHOD_ACCUM) {
        double ms = lastPassMs(timer, "room");
        // Over the target: cut in proportion (at most to 0.3x); under it: grow 10% a frame.
        if (ms > 0.0)
          accumRate = std::clamp(accumRate * static_cast<float>(std::clamp(accumMs / ms, 0.3, 1.1)), ACCUM_RATE_MIN,
                                 ACCUM_RATE_MAX);
      }
      resetPassTimer(cmd, timer);
      std::uint32_t frame = beginTimed(cmd, timer, "frame");

      if (rebakeAll)
        for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);

      // A budgeted move of the boundary starts once the last one has landed.
      bool movedBaked = false;
      if (!batch.active && bakeTarget > baked) {
        BakeTiles reached = bakeTiles(atlasLayout);
        for (std::uint32_t i = baked; i < bakeTarget; ++i) markStroke(atlasLayout, strokes[i], reach(strokes[i]), reached);
        std::vector<std::uint32_t> list;
        for (std::uint32_t t = 0; t < reached.dirty.size(); ++t)
          if (reached.dirty[t]) list.push_back(t);  // a dirty one too: it is baked below at the old boundary
        if (list.size() > stagingSlots) {
          setBaked(bakeTarget);  // too many to stage: every tile this frame
        } else if (list.empty()) {
          baked = bakeTarget;
        } else {
          // Grouped by surface, so each surface's quads are one draw.
          std::stable_sort(list.begin(), list.end(), [&](std::uint32_t a, std::uint32_t b) {
            return tileSurface(atlasLayout, tiles, a) < tileSurface(atlasLayout, tiles, b);
          });
          batch = BakeBatch{ true, bakeTarget, std::move(list), 0, {} };
          for (std::uint32_t tile : batch.tiles) batch.weight.push_back(tileWeight(tile));
        }
        movedBaked = !batch.active;
      }

      // Draws quads[first, first + count) with bakeTo, one draw per run of one surface.
      auto drawQuads = [&](const std::vector<std::uint32_t>& surfaceOf, std::uint32_t first,
                           std::uint32_t bakeTo) {
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &rectBuffer.handle, &zero);
        for (std::size_t i = 0; i < surfaceOf.size();) {
          std::size_t j = i;
          while (j < surfaceOf.size() && surfaceOf[j] == surfaceOf[i]) ++j;
          std::uint32_t push[2] = { surfaceOf[i], bakeTo };
          vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof(push), push);
          vkCmdDraw(cmd, 6, static_cast<std::uint32_t>(j - i), 0, first + static_cast<std::uint32_t>(i));
          i = j;
        }
      };
      auto*                   quads     = static_cast<BakeQuad*>(rectBuffer.mapped);
      std::uint32_t           drawn     = 0;
      std::vector<glm::uvec4> mipRects;  // level-0 texels that changed this frame
      bool                    anyBake   = false;
      std::uint32_t           t         = 0;

      // Tiles marked for the current boundary: straight into the atlas.
      if (std::find(tiles.dirty.begin(), tiles.dirty.end(), true) != tiles.dirty.end()) {
        anyBake = true;
        t       = beginTimed(cmd, timer, "bake");
        std::vector<std::uint32_t> surfaceOf;
        for (std::uint32_t s = 0; s < traySizes.size(); ++s)
          for (const glm::uvec4& r : dirtyRects(atlasLayout, tiles, s)) {
            quads[drawn++] = { r, glm::uvec4(r.x, r.y, atlasLayout.width, atlasLayout.height) };
            surfaceOf.push_back(s);
            mipRects.push_back(r);
          }
        beginPass(cmd, bakePass);
        bindProgram(cmd, bakeProg, descs.sets[1]);
        drawQuads(surfaceOf, 0, baked);
        endPass(cmd);
        bakeFrame.atlasTiles = drawn;
        for (std::uint32_t tile = 0; tile < tiles.dirty.size(); ++tile)
          if (tiles.dirty[tile]) bumpEpoch(tile);
        std::fill(tiles.dirty.begin(), tiles.dirty.end(), false);
      }

      // The batch's next tiles: into staging, baked at the batch's boundary.
      if (batch.active && batch.next < batch.tiles.size()) {
        if (!anyBake) t = beginTimed(cmd, timer, "bake");
        anyBake = true;
        // This frame's slice: a fixed count, or the tiles whose predicted cost fits the time.
        // Catching up: strokes keep arriving while a batch bakes, and they stay direct until it
        // lands. Past 4 x `recent` of them the budget grows by one more budget for every
        // `recent` further strokes, up to bakeCatchup x.
        double catchup = 1.0;
        if (recent > 0 && strokes.size() > baked + 4 * recent)
          catchup = std::min<double>(ink.on || mixer.on ? autoCatchup : bakeCatchup,
                                     1.0 + double(strokes.size() - baked - 4 * recent) / recent);
        catchup     = std::max(catchup, 1.0);
        maxCatchup  = std::max(maxCatchup, catchup);
        std::size_t upTo   = batch.tiles.size();
        double      weight = 0.0;
        if (budgeted && fixedTiles)
          upTo = std::min(upTo, batch.next + static_cast<std::size_t>(std::ceil(tileBudget * catchup)));
        if (budgeted && !fixedTiles) {
          double room = bakeMs * catchup / unitMs;
          upTo        = batch.next;
          while (upTo < batch.tiles.size() && (upTo == batch.next || weight + batch.weight[upTo] <= room))
            weight += batch.weight[upTo++];
        }
        std::uint32_t              first = drawn;
        std::vector<std::uint32_t> surfaceOf;
        for (std::size_t i = batch.next; i < upTo; ++i) {
          glm::uvec4 r    = tileRect(tiles, batch.tiles[i]);
          glm::uvec2 slot = stagingSlot(static_cast<std::uint32_t>(i));
          quads[drawn++]  = { r, glm::uvec4(slot, STAGING_SIDE, STAGING_SIDE) };
          surfaceOf.push_back(tileSurface(atlasLayout, tiles, batch.tiles[i]));
        }
        beginPass(cmd, stagingPass);
        bindProgram(cmd, stageProg, descs.sets[1]);
        drawQuads(surfaceOf, first, batch.target);
        endPass(cmd);
        if (weight == 0.0)
          for (std::size_t i = batch.next; i < upTo; ++i) weight += batch.weight[i];
        lastWeight = first > 0 ? 0.0 : weight;  // atlas tiles shared the timing: not a clean sample
        bakeFrame.staged    = static_cast<std::uint32_t>(upTo - batch.next);
        bakeFrame.weight    = weight;
        bakeFrame.predicted = weight * unitMs;
        bakeFrame.catchup   = catchup;
        batch.next = upTo;
      }
      if (anyBake) {
        endTimed(cmd, timer, t);
        lastTiles = drawn;
        ++bakeRuns;
        bakedTiles += drawn;
      }

      // The batch is complete: into the atlas in one go, and the boundary moves with it.
      if (batch.active && batch.next == batch.tiles.size()) {
        t = beginTimed(cmd, timer, "copy");
        std::vector<TexelCopy> copies;
        for (std::size_t i = 0; i < batch.tiles.size(); ++i) {
          glm::uvec4 r = tileRect(tiles, batch.tiles[i]);
          copies.push_back({ stagingSlot(static_cast<std::uint32_t>(i)), glm::uvec2(r.x, r.y), glm::uvec2(BAKE_ALIGN) });
          mipRects.push_back(r);
        }
        copyTexels(cmd, staging, atlas, copies);
        endTimed(cmd, timer, t);
        for (std::uint32_t tile : batch.tiles) bumpEpoch(tile);
        baked      = batch.target;
        batch      = BakeBatch{};
        movedBaked = true;
        ++bakeFlips;
      }
      if (movedBaked) writeHeader(shownCount);

      if (!mipRects.empty()) {
        t = beginTimed(cmd, timer, "mips");
        if (fullMips) generateMips(cmd, atlas);
        else generateMipsIn(cmd, atlas, mipRects);
        endTimed(cmd, timer, t);
      }

      // The surface cache: zeroed once, and this frame's room pass sees the last one's writes.
      ++accumWords[0];
      accumWords[7] = std::bit_cast<std::uint32_t>(accumRate);
      if (!accumCleared) {
        vkCmdFillBuffer(cmd, accumSlots.handle, 0, VK_WHOLE_SIZE, 0u);
        accumCleared = true;
      }
      {
        VkMemoryBarrier barrier{};
        barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
      }

      // TAA: this frame's camera with a sub-pixel jitter (R2 sequence), the last frame's
      // unjittered camera for reprojection, and the blend weight (0 on the first frame).
      std::uint32_t cur = taaFrame % 2;
      if (taa) {
        Params    p = live;
        glm::vec2 r = glm::fract(glm::vec2(0.5f) + float(taaFrame % 1024) * glm::vec2(0.7548777f, 0.5698403f));
        glm::vec2 o = r - 0.5f;  // pixels
        p.proj[2][0] -= 2.0f * o.x / width;
        p.proj[2][1] -= 2.0f * o.y / height;
        p.prevViewProj = prevViewProj;
        p.taa          = glm::vec4(taaFrame == 0 ? 0.0f : taaAlpha, taaClamp ? 1.0f : 0.0f, o);
        uploadBuffer(uniform, &p, sizeof(Params));
        prevViewProj = live.proj * live.view;
        ++taaFrame;
      }

      beginPass(cmd, taa ? scenePass : pass);
      t = beginTimed(cmd, timer, "room");
      if (live.scene.x == static_cast<float>(SCENE_BALLS) && !taa) {
        bindProgram(cmd, backdropProg, descs.set);
        drawFullscreen(cmd);
      }
      bindProgram(cmd, taa ? roomTaaProg : roomProg, descs.set);
      bindInstances(cmd, roomBlend, 1);
      for (std::uint32_t s = 0; s < roomData.surfaces.size(); ++s) {
        if (!shown[s]) continue;
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(s), &s);
        drawMeshRange(cmd, room, roomData.surfaces[s].firstIndex, roomData.surfaces[s].indexCount);
      }
      if (bridgeShown && ballList.size() == 2 && shown[ballList[0].surface] && shown[ballList[1].surface]) {
        bindInstances(cmd, bridgeBlend, 1);
        std::uint32_t half = bridgeMesh.indexCount / 2;
        for (std::uint32_t h = 0; h < 2; ++h) {
          std::uint32_t s = ballList[h].surface;
          vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(s), &s);
          drawMeshRange(cmd, bridgeMesh, h * half, half);
        }
      }
      endTimed(cmd, timer, t);

      if (taa) {
        endPass(cmd);
        t = beginTimed(cmd, timer, "taa");
        beginPass(cmd, taaPass[cur]);
        bindProgram(cmd, taaProg, descs.sets[2 + cur]);
        drawFullscreen(cmd);
        endPass(cmd);
        beginPass(cmd, pass);
        bindProgram(cmd, presentProg, descs.sets[4 + cur]);
        drawFullscreen(cmd);
        endTimed(cmd, timer, t);
      }

      t = beginTimed(cmd, timer, "overlay");
      if (!pointerView) {
        bindProgram(cmd, crossProg, descs.set);
        drawFullscreen(cmd);
      }
      endTimed(cmd, timer, t);

      endPass(cmd);
      endTimed(cmd, timer, frame);
    };

    std::vector<std::uint8_t> rgba = renderOnce(dev, target, uniform, params, record);
    readPassTimer(dev, timer);

    // --opt accumulate=N: a reference image from N short frames instead of one long one (a
    // single many-sample frame can run long enough for the driver to reset the GPU). Each
    // frame shifts the whole image by a sub-stratum offset, so marble()'s n x n grid lands on
    // jittered points inside its strata; the average is a jittered stratified box filter over
    // each pixel with N * n * n samples. Averaged in linear light.
    if (args.options.count("accumulate")) {
      std::uint32_t frames = std::stoul(args.options.at("accumulate"));
      std::uint32_t grid   = args.knob ? args.knob : MARBLE_DEFAULT_GRID;
      if (usesRecent()) grid = std::min(grid, MARBLE_HYBRID_MAX_GRID);
      Stopwatch     watch;
      std::vector<double> sum(std::size_t(width) * height * 3, 0.0);
      glm::mat4           proj = params.proj;
      for (std::uint32_t i = 0; i < frames; ++i) {
        // R2 low-discrepancy sequence in [0, 1)^2, centred on the stratum.
        glm::dvec2 r = glm::fract(glm::dvec2(0.5) + double(i) * glm::dvec2(0.7548776662466927, 0.5698402909980532));
        glm::dvec2 o = (r - 0.5) / double(grid);  // pixels
        Params     p = params;
        p.proj[2][0] = proj[2][0] - static_cast<float>(2.0 * o.x / width);
        p.proj[2][1] = proj[2][1] - static_cast<float>(2.0 * o.y / height);
        std::vector<std::uint8_t> frame = renderOnce(dev, target, uniform, p, record);
        for (std::size_t px = 0; px < std::size_t(width) * height; ++px)
          for (int c = 0; c < 3; ++c) sum[3 * px + c] += byteToLinear(frame[4 * px + c]);
      }
      for (std::size_t px = 0; px < std::size_t(width) * height; ++px)
        for (int c = 0; c < 3; ++c)
          rgba[4 * px + c] = static_cast<std::uint8_t>(toByte(linearToSrgb(sum[3 * px + c] / frames)));
      std::cout << label("accumulated") << frames << " frames x " << grid * grid << " samples = "
                << frames * grid * grid << " samples a pixel in " << std::fixed << std::setprecision(1)
                << watch.ms() / 1000.0 << " s" << std::endl;
    }

    // --opt bakecheck=1: move the bake boundary over the strokes not yet baked the way painting
    // does (through the budget, so over several frames, re-baking only the tiles those strokes
    // reach, with mips rebuilt under them only), then re-bake everything with every mip level
    // rebuilt, and compare the two atlases byte for byte at every level.
    if (args.options.count("bakecheck")) {
      std::uint32_t from      = baked;
      std::uint64_t tilesFrom = bakedTiles;
      aimBake(static_cast<std::uint32_t>(strokes.size()));
      uploadStrokes();
      std::uint32_t frames = 0;
      do {
        renderOnce(dev, target, uniform, params, record);
        ++frames;
      } while ((baked < bakeTarget || batch.active) && frames < 100000);
      std::uint64_t partial = bakedTiles - tilesFrom;
      std::vector<std::vector<std::uint8_t>> stepped;
      for (std::uint32_t l = 0; l < atlas.levels; ++l) stepped.push_back(readTextureBytes(dev, atlas, l));

      for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);
      fullMips = true;
      renderOnce(dev, target, uniform, params, record);
      fullMips = false;
      std::size_t differ = 0, differLevels = 0;
      for (std::uint32_t l = 0; l < atlas.levels; ++l) {
        std::vector<std::uint8_t> full = readTextureBytes(dev, atlas, l);
        std::size_t               here = 0;
        for (std::size_t i = 0; i < full.size(); ++i) here += full[i] != stepped[l][i];
        differ += here;
        differLevels += here != 0;
      }
      std::cout << label("bake check") << "baked " << from << " -> " << baked << " in " << frames
                << (frames == 1 ? " frame" : " frames") << " (" << budgetText() << "), re-baked "
                << partial << " of " << lastTiles << " tiles; " << differ << " bytes in " << differLevels
                << " of " << atlas.levels << " levels differ from a full bake " << (differ ? "FAIL" : "PASS")
                << std::endl;
    }
    timePass(dev, WARMUP_FRAMES, 1, [&](VkCommandBuffer cmd) { record(cmd, params); }, 1);
    timer.history.clear();
    timer.historyNames.clear();
    timer.pending = false;
    std::uint32_t timedFrames = args.options.count("frames") ? std::stoul(args.options.at("frames")) : TIMED_FRAMES;
    // --opt paint=1: the timed frames paint a live curve, a Lissajous figure in the tray of
    // the surface under the crosshair, starting there and moving PAINT_SPEED (--opt
    // paintspeed=) metres a frame, released on the last frame. It times live painting: the
    // CPU stroke update (commit, bake policy, upload, grid rebuild) and every GPU pass.
    // --opt walk=1: the timed frames follow the scripted walk once (walkPose, t from 0 to 1).
    // With paint=1 as well, the brush is held down and paints wherever the crosshair falls,
    // the way a player paints while moving, instead of the Lissajous figure.
    // --opt csv=FILE writes one row a timed frame: each pass's ms, the CPU stroke update and
    // the bake state. Strokes painted in the timed frames record how many frames each took to
    // reach the bake (the latency line).
    bool paintBench = args.options.count("paint") && args.options.at("paint") != "0";
    bool walk       = args.options.count("walk") && args.options.at("walk") != "0";
    // --opt walkend=t: the timed frames walk only [0, t) of the path, and --save gets the frame
    // at t after them, as a player arriving there would see it (accumulated history included).
    float walkEnd   = args.options.count("walkend") ? std::stof(args.options.at("walkend")) : 1.0f;
    if (paintBench && !walk && startAim.w < AIM_HIT) throw std::runtime_error("--opt paint=1: the crosshair is not on a surface");
    if (paintBench && !walk && isPlain(static_cast<std::uint32_t>(startAim.z)))
      throw std::runtime_error("--opt paint=1: the crosshair is on a plain surface (--opt plain=none marbles it)");
    // --opt timelapse=1: the timed frames replay the room's strokes from the bare ground (see
    // startReplay); --opt timelapseend=f stops the replay at that share, so --save shows it
    // part way.
    bool  timelapse    = args.options.count("timelapse") && args.options.at("timelapse") != "0";
    float timelapseEnd = args.options.count("timelapseend") ? std::stof(args.options.at("timelapseend")) : 1.0f;
    if (timelapse && paintBench) throw std::runtime_error("--opt timelapse=1 and --opt paint=1 don't mix");
    if (timelapse && ink.on) throw std::runtime_error("--opt timelapse=1 and --opt inkball= don't mix");
    if (timelapse) startReplay();
    // --opt pulledge=m: the left-button pull, scripted (see sculptFrame). The crosshair starts on
    // the ball's centre and sweeps sideways m metres (at the ball's distance) over the timed
    // frames with the left button held, let go on the last: it paints across the ball, runs
    // off its edge and pulls the ball out after it. A negative m sweeps the other way, towards
    // the second ball (--opt balls=2), so the arm presses on it and they trade ink.
    float pullEdge = args.options.count("pulledge") ? std::stof(args.options.at("pulledge")) : 0.0f;
    if (pullEdge != 0.0f && sculptSurface == UINT32_MAX) throw std::runtime_error("--opt pulledge= needs the sphere in view");
    if (pullEdge != 0.0f && (paintBench || walk || timelapse))
      throw std::runtime_error("--opt pulledge= doesn't mix with paint, walk or timelapse");
    glm::vec3 edgeEye  = cam.eye();
    glm::vec3 edgeSide = glm::normalize(glm::cross(ballCentre - edgeEye, glm::vec3(0.0f, 1.0f, 0.0f)));
    float               paintSpeed = args.options.count("paintspeed") ? std::stof(args.options.at("paintspeed")) : PAINT_SPEED;
    bool                linePath   = args.options.count("paintpath") && args.options.at("paintpath") == "line";
    if (args.options.count("paintpath") && !linePath && args.options.at("paintpath") != "lissajous")
      throw std::runtime_error("--opt paintpath= wants lissajous or line");
    std::size_t         paintFrom  = strokes.size();
    std::uint32_t       runsFrom   = bakeRuns;
    std::uint64_t       tilesFrom  = bakedTiles;
    std::uint32_t       flipsFrom  = bakeFlips;
    std::size_t         maxDirect  = 0;  // most strokes past the bake boundary in a frame
    std::vector<double> updateMs;
    float               lissT      = 0.0f;
    auto lissajous = [&](float t) {
      return glm::vec2(startAim) + PAINT_SIZE * glm::vec2(std::sin(3.0f * t), std::sin(4.0f * t));
    };
    std::ofstream csv;
    const char*   CSV_PASSES[] = { "frame", "bake", "copy", "mips", "room", "overlay" };
    if (args.options.count("csv")) {
      std::filesystem::path path(args.options.at("csv"));
      if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
      csv.open(path);
      if (!csv) throw std::runtime_error("could not write " + path.string());
      csv << "i";
      for (const char* name : CSV_PASSES) csv << ',' << name << "_ms";
      csv << ",cpu_update_ms,strokes,baked,direct,atlas_tiles,staged_tiles,staged_weight,predicted_bake_ms,catchup\n";
    }
    std::vector<int>    commitFrame(strokes.size(), -1);  // timed frame each painted stroke was committed in
    std::size_t         latNext = paintFrom;              // next stroke whose bake latency is pending
    std::vector<double> latency;                          // frames from commit to baked
    bool                walkHit = false;
    glm::vec4           walkAim(0.0f);
    glm::vec3           walkWorld(0.0f);
    for (std::uint32_t i = 0; i < timedFrames; ++i) {
      double update = 0.0;
      if (walk) {
        WalkKey pose = walkPose(walkEnd * static_cast<float>(i) / static_cast<float>(timedFrames));
        cam          = FlyCamera::looking(pose.eye, pose.look);
        params.eye   = glm::vec4(cam.eye(), 1.0f);
        params.view  = cam.view();
        // timePass doesn't upload params (renderOnce does); the last frame has finished.
        uploadBuffer(uniform, &params, sizeof(Params));
      }
      if (paintBench && walk) {
        glm::vec3   world(0.0f);
        glm::vec4   aim = aimAt(roomData, cam, &world);
        BrushSample brush{};
        brush.down    = i + 1 < timedFrames;
        brush.hit     = aim.w == AIM_HIT;
        brush.surface = static_cast<std::uint32_t>(aim.z);
        brush.uv      = glm::vec2(aim);
        brush.jumped  = brush.hit && walkHit && aim.z == walkAim.z &&
                        glm::length(brush.uv - glm::vec2(walkAim)) > 2.0f * glm::length(world - walkWorld) + 0.02f;
        walkHit   = brush.hit;
        walkAim   = aim;
        walkWorld = world;
        Stopwatch watch;
        applyPaint(brush, INKBALL_STEP_S);
        update = watch.ms();
      } else if (paintBench) {
        // Advance by arc length in small steps, so the brush moves at a steady speed.
        for (float left = i ? paintSpeed : 0.0f; left > 0.0f;) {
          glm::vec2 d     = PAINT_SIZE * glm::vec2(3.0f * std::cos(3.0f * lissT), 4.0f * std::cos(4.0f * lissT));
          float     piece = std::min(left, 0.002f);
          lissT += piece / std::max(glm::length(d), 1e-3f);
          left  -= piece;
        }
        BrushSample brush{};
        brush.down    = i + 1 < timedFrames;
        brush.hit     = true;
        brush.surface = static_cast<std::uint32_t>(startAim.z);
        // --opt paintpath=line: a straight pull along u through the aim point instead, the
        // classic comb move, at the same speed (centred on the aim).
        brush.uv      = linePath ? glm::vec2(startAim) + glm::vec2(paintSpeed * (static_cast<float>(i) - 0.5f * timedFrames), 0.0f)
                                 : lissajous(lissT);
        Stopwatch watch;
        applyPaint(brush, INKBALL_STEP_S);
        update = watch.ms();
      } else if (pullEdge != 0.0f) {
        float f      = static_cast<float>(i) / static_cast<float>(std::max(timedFrames, 2u) - 1);
        cam          = FlyCamera::looking(edgeEye, ballCentre + pullEdge * f * edgeSide);
        params.eye   = glm::vec4(cam.eye(), 1.0f);
        params.view  = cam.view();
        bool      down = i + 1 < timedFrames;
        glm::vec3 world(0.0f);
        Stopwatch watch;
        glm::vec4 aim = sculptFrame(cam, down, false, false, static_cast<float>(INKBALL_STEP_S), &world);
        ballLook(params);
        uploadBuffer(uniform, &params, sizeof(Params));
        BrushSample brush{};
        brush.down    = down && !leftHolds();
        brush.hit     = aim.w == AIM_HIT;
        brush.surface = static_cast<std::uint32_t>(aim.z);
        brush.uv      = glm::vec2(aim);
        brush.jumped  = brush.hit && walkHit && aim.z == walkAim.z &&
                        glm::length(brush.uv - glm::vec2(walkAim)) > 2.0f * glm::length(world - walkWorld) + 0.02f;
        walkHit   = brush.hit;
        walkAim   = aim;
        walkWorld = world;
        applyPaint(brush, INKBALL_STEP_S);
        update = watch.ms();
        updateMs.push_back(update);
      } else if (ink.on || mixer.on) {
        // The ink ball or the ball mixer alone: they advance a 60th of a second a frame.
        Stopwatch watch;
        applyPaint(BrushSample{}, INKBALL_STEP_S);
        update = watch.ms();
      }
      if (timelapse) stepReplay(timelapseEnd * static_cast<double>(i + 1) / timedFrames);
      if (paintBench) {
        updateMs.push_back(update);
        maxDirect = std::max<std::size_t>(maxDirect, strokes.size() - baked);
        commitFrame.resize(strokes.size(), static_cast<int>(i));
      }
      settleBake(INKBALL_STEP_S);
      timePass(dev, 0, 1, [&](VkCommandBuffer cmd) { record(cmd, params); }, 1);
      readPassTimer(dev, timer);
      for (; latNext < std::min<std::size_t>(baked, commitFrame.size()); ++latNext)
        latency.push_back(static_cast<double>(i) - commitFrame[latNext]);
      if (csv.is_open()) {
        csv << i;
        for (const char* name : CSV_PASSES) csv << ',' << std::max(0.0, lastPassMs(timer, name));
        csv << ',' << update << ',' << strokes.size() << ',' << baked << ',' << strokes.size() - baked << ','
            << bakeFrame.atlasTiles << ',' << bakeFrame.staged << ',' << bakeFrame.weight << ','
            << bakeFrame.predicted << ',' << bakeFrame.catchup << '\n';
      }
    }
    if (args.options.count("mixballs") && args.options.at("mixballs") != "0")
      std::cout << label("mix") << std::fixed << std::setprecision(1) << mixer.t << " s of mixing, " << mixer.made
                << " segments, " << mixer.drops << " drops carried over, " << strokes.size() << " strokes in all" << std::endl;
    // After the timed frames: the painted result, what the accum cache or TAA has converged
    // to, or the walk's end pose.
    if (walk) {
      WalkKey pose = walkPose(walkEnd);
      cam          = FlyCamera::looking(pose.eye, pose.look);
      params.eye   = glm::vec4(cam.eye(), 1.0f);
      params.view  = cam.view();
    }
    if (pullEdge != 0.0f) {
      // --opt afterframes=n: n more 60ths of a second with the button up, so the surface
      // tension (and the balls' neck) has its way before the picture.
      int after = args.options.count("afterframes") ? std::stoi(args.options.at("afterframes")) : 0;
      std::vector<double> afterMs;
      for (int k = 0; k < after; ++k) {
        glm::vec3 world(0.0f);
        Stopwatch watch;
        sculptFrame(cam, false, false, false, static_cast<float>(INKBALL_STEP_S), &world);
        applyPaint(BrushSample{}, INKBALL_STEP_S);
        afterMs.push_back(watch.ms());
      }
      if (!afterMs.empty()) {
        std::sort(afterMs.begin(), afterMs.end());
        std::ostringstream off;
        off << std::fixed << std::setprecision(1);
        for (const Ball& b : ballList) off << " " << 100.0f * maxOffset(b.sculpt, roomData.mesh);
        std::cout << label("after") << after << " frames let go" << (fused ? ", the balls joined" : "")
                  << ", balls' cm from round:" << off.str()
                  << ": cpu frame update median " << afterMs[afterMs.size() / 2] << " ms, max " << afterMs.back() << " ms"
                  << std::endl;
      }
      ballLook(params);
      uploadBuffer(uniform, &params, sizeof(Params));
      // Looking back at the ball, to see what the pull made of it (or from --opt endeye=x,y,z
      // at --opt endlook=x,y,z, default the ball).
      cam         = FlyCamera::looking(vec3Option("endeye", edgeEye), vec3Option("endlook", ballCentre));
      params.eye  = glm::vec4(cam.eye(), 1.0f);
      params.view = cam.view();
    }
    bool mixRan = args.options.count("mixballs") && args.options.at("mixballs") != "0";
    if (walk || paintBench || timelapse || pullEdge != 0.0f || mixRan || method == METHOD_ACCUM || taa)
      rgba = renderOnce(dev, target, uniform, params, record);

    std::cout << std::fixed << std::setprecision(3);
    std::cout << label("gpu") << dev.props.deviceName << "\n";
    std::cout << label("room") << roomData.surfaces.size() << " surfaces, "
              << roomData.mesh.vertices.size() << " vertices, " << roomData.mesh.indices.size() / 3
              << " triangles\n";
    if (startAim.w >= AIM_HIT)
      std::cout << label("aim") << roomData.surfaces[static_cast<std::size_t>(startAim.z)].name
                << " at tray (" << startAim.x << ", " << startAim.y << ") m\n";
    if (pullEdge != 0.0f) {
      std::vector<double> sorted = updateMs;
      std::sort(sorted.begin(), sorted.end());
      std::cout << label("pull edge") << "painted " << strokes.size() - paintFrom << " segments, then pulled the ball up to "
                << std::setprecision(1) << 100.0f * maxOffset(ballList[0].sculpt, roomData.mesh) << " cm from round"
                << ", " << touches << " ink drop pairs from touching"
                << std::setprecision(3) << "; cpu frame update median " << (sorted.empty() ? 0.0 : sorted[sorted.size() / 2])
                << " ms, max " << (sorted.empty() ? 0.0 : sorted.back()) << " ms\n";
    }
    if (pulls > 0)
      std::cout << label("sculpt") << pulls << (pulls == 1 ? " arm" : " arms") << " pulled, up to "
                << std::setprecision(1) << 100.0f * maxOffset(ballList[0].sculpt, roomData.mesh) << " cm from round; "
                << std::setprecision(3) << pullGrabs << " drags of " << ballList[0].sculpt.rest.size() << " vertices, "
                << pullGrabMs / std::max(pullGrabs, 1) << " ms each (cpu), normals " << pullFrameMs << " ms\n";
    std::cout << label("strokes") << strokes.size() << " loaded"
              << (showAim ? ", overlay on" : "") << "\n";
    if (binning)
      std::cout << label("stroke grid") << cellSize << " m cells: " << gridStats.cells << " cells, "
                << std::setprecision(1) << gridStats.meanPerCell << " strokes a cell on average, "
                << gridStats.maxPerCell << " at most\n" << std::setprecision(3);
    else
      std::cout << label("stroke grid") << "off: every pixel walks every stroke on its surface\n";
    std::cout << label("bake") << METHOD_NAMES[method] << ", atlas " << atlasLayout.width << "x"
              << atlasLayout.height << " (" << std::setprecision(0)
              << atlasLayout.texelsPerMetre << " texels/m, "
              << atlasLayout.width * double(atlasLayout.height) * 4.0 * 4.0 / 3.0 / (1 << 20)
              << " MB with mips, " << 100.0 * atlasUsed(atlasLayout) << "% used), " << baked << " of "
              << strokes.size() << " strokes baked"
              << (usesRecent() ? ", " + std::to_string(recent) + " kept direct" : "")
              << "\n" << std::setprecision(3);
    std::cout << label("resolution") << width << "x" << height << ", vsync off (offscreen)\n";
    printPassTable(timer);
    if (walk) std::cout << label("walk") << "the scripted walk once over " << timedFrames << " frames\n";
    // Frames from commit to baked over the painted strokes that reached the bake.
    auto latencyText = [&] {
      std::vector<double> l = latency;
      std::sort(l.begin(), l.end());
      std::ostringstream out;
      std::size_t        pending = commitFrame.size() > paintFrom ? commitFrame.size() - paintFrom - l.size() : 0;
      if (l.empty()) out << "no painted stroke reached the bake";
      else
        out << l.size() << " strokes baked after median " << int(l[l.size() / 2]) << " frames, p95 "
            << int(l[std::min(l.size() - 1, l.size() * 95 / 100)]) << ", max " << int(l.back());
      out << "; " << pending << " still direct at the end";
      return out.str();
    };
    if (paintBench) {
      std::vector<double> sorted = updateMs;
      std::sort(sorted.begin(), sorted.end());
      auto at = [&](double q) { return sorted.empty() ? 0.0 : sorted[std::min(sorted.size() - 1, std::size_t(q * sorted.size()))]; };
      // The live grid also holds the tails still in flight (the ink ball's stirrers may be).
      auto withTails = [&]() {
        std::vector<Stroke> all = strokes;
        all.insert(all.end(), lastTails.begin(), lastTails.end());
        return all;
      };
      std::cout << label("paint") << strokes.size() - paintFrom << " segments over " << timedFrames
                << " frames (" << (walk ? std::string("brush at the crosshair along the walk")
                                         : std::to_string(paintSpeed * 100.0f) + " cm a frame")
                << ", " << paintSettings.segment * 100.0f
                << " cm segments), " << strokes.size() << " strokes in all\n"
                << indent() << "cpu stroke update  median " << at(0.5) << " ms, p99 " << at(0.99)
                << " ms, max " << (sorted.empty() ? 0.0 : sorted.back()) << " ms\n"
                << indent() << "bake ran in " << bakeRuns - runsFrom << " frames, "
                << bakedTiles - tilesFrom << " tiles in all, " << bakeFlips - flipsFrom
                << " budgeted batches landed (" << budgetText() << ")\n"
                << indent() << "at most " << maxDirect << " strokes past the bake boundary, budget up to "
                << std::setprecision(2) << maxCatchup << "x while catching up\n" << std::setprecision(3)
                << indent() << "latency: " << latencyText() << "\n"
                << indent() << "grid check: in-place grid "
                << (sameGridLists(liveGrid.words, buildStrokeGrid(withTails(), traySizes, cellSize, binning))
                      ? "matches a full rebuild PASS" : "differs from a full rebuild FAIL")
                << std::endl;
    }

    if (!args.save.empty()) {
      writePng(args.save, rgba, target.width, target.height);
      std::cout << label("saved") << args.save << std::endl;
    }

    if (!args.headless) {
      // --opt present=mailbox|fifo|immediate: mailbox by default, so a frame that misses a
      // refresh shows at the next one instead of halving the rate (FIFO waits for the vblank,
      // and frames are submitted one at a time); no tearing. Falls back to FIFO.
      std::string present = args.options.count("present") ? args.options.at("present") : "mailbox";
      if (present != "mailbox" && present != "fifo" && present != "immediate")
        throw std::runtime_error("--opt present= wants mailbox, fifo or immediate");
      Window win = createSwapchain(dev, handle, present == "fifo"      ? VK_PRESENT_MODE_FIFO_KHR
                                                : present == "immediate" ? VK_PRESENT_MODE_IMMEDIATE_KHR
                                                                         : VK_PRESENT_MODE_MAILBOX_KHR);
      std::cout << label("present") << (win.presentMode == VK_PRESENT_MODE_MAILBOX_KHR     ? "mailbox"
                                        : win.presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate (vsync off)"
                                                                                           : "fifo (vsync)")
                << std::endl;

      FrameHooks hooks{};
      hooks.record    = record;
      hooks.shaders   = { "room.vert", "room.frag", "room_taa.frag", "crosshair.frag", "bake.vert", "bake.frag",
                          "taa.frag", "present.frag", "backdrop.frag" };
      hooks.savePath  = std::string(REPORT_DIR) + "/room.png";
      hooks.fly       = &cam;
      hooks.extraKeys = "mode 0 marble, 1 tray uv, 2 pixel footprint, 3 normals\n"
                        "hold the left button and move: paints a curve live, segment by segment;\n"
                        "[ / ] brush smaller / larger, R one tine / rake / comb,\n"
                        "Backspace undoes the last curve, Delete clears,\n"
                        "F5 saves them to report/strokes.txt\n"
                        "F3 shows the aim ring, the drag and the strokes\n"
                        "M cycles direct / baked / hybrid / select / accum, B bakes every stroke now\n"
                        "T replays the room's strokes from the bare ground (a time-lapse)\n"
                        "paint across the ball and off its edge: the curve pulls the ball out after it;\n"
                        "right-drag the ball: pulls it without painting (walk or scroll to pull further / push in),\n"
                        "hold X: the ball eases back to round\n"
                        "J: a comb spins over both balls and mixes their paints (J again stops it)\n"
                        "N: swaps the walls and the two floating balls (each keeps its strokes and its view)\n"
                        "in the balls the cursor is free: drag off the balls to turn round them, scroll to zoom,\n"
                        "press on a ball to paint (left) or pull (right) it under the cursor";
      hooks.onReload  = [&](const std::vector<std::string>&) {
        reloadProgram(dev, roomProg);
        reloadProgram(dev, roomTaaProg);
        reloadProgram(dev, taaProg);
        reloadProgram(dev, presentProg);
        reloadProgram(dev, crossProg);
        reloadProgram(dev, backdropProg);
        reloadProgram(dev, bakeProg);
        reloadProgram(dev, stageProg);
        // The marbling code may have changed: bake everything again, and drop a batch staged
        // with the old code (the next frame stages it again).
        for (std::uint32_t s = 0; s < traySizes.size(); ++s) markSurface(atlasLayout, s, tiles);
        batch = BakeBatch{};
      };

      Stopwatch sinceReplay;  // since T started the time-lapse
      float     timelapseSec = args.options.count("timelapsesec") ? std::stof(args.options.at("timelapsesec")) : TIMELAPSE_SEC;
      hooks.onKey = [&](int key, Params&) {
        if (key == GLFW_KEY_T) {
          // T: replay the room's strokes from the bare ground over --opt timelapsesec seconds;
          // T again finishes it at once.
          if (replay.active) {
            stepReplay(1.0);
          } else {
            startReplay();
            sinceReplay.restart();
            std::cout << label("time-lapse") << replay.all.size() << " strokes over " << timelapseSec << " s"
                      << std::endl;
          }
        } else if (key == GLFW_KEY_F3) {
          showAim = !showAim;
          std::cout << label("overlay") << (showAim ? "on" : "off") << std::endl;
        } else if (key == GLFW_KEY_M) {
          method = (method + 1) % METHOD_COUNT;
          bakePolicy();
          uploadStrokes();
          std::cout << label("method") << METHOD_NAMES[method] << ", " << baked << " of "
                    << strokes.size() << " strokes baked" << std::endl;
        } else if (key == GLFW_KEY_B) {
          setBaked(static_cast<std::uint32_t>(strokes.size()));
          uploadStrokes();
          std::cout << label("bake") << baked << " strokes" << std::endl;
        } else if (key == GLFW_KEY_BACKSPACE && !strokes.empty()) {
          // A curve is many chained segments: undo all of it. Mid-drag, the curve ends here
          // and a new one starts on the next frame.
          // Painted curves undo by their recorded start; loaded ones by following the chain.
          while (!curveStarts.empty() && curveStarts.back() >= strokes.size()) curveStarts.pop_back();
          std::size_t from = lastCurveStart(strokes);
          if (!curveStarts.empty()) {
            from = curveStarts.back();
            curveStarts.pop_back();
          }
          removing(static_cast<std::uint32_t>(from));
          std::size_t gone = strokes.size() - from;
          strokes.resize(from);
          endCurves();
          bakePolicy();
          uploadStrokes();
          std::cout << label("undo") << gone << (gone == 1 ? " stroke, " : " segments, ") << strokes.size()
                    << " strokes left" << std::endl;
        } else if (key == GLFW_KEY_DELETE) {
          removing(0);
          strokes.clear();
          curveStarts.clear();
          endCurves();
          uploadStrokes();
          std::cout << label("cleared") << "all strokes" << std::endl;
        } else if (key == GLFW_KEY_R) {
          // R: brush presets, from the next segment on: one tine, a rake, a comb. Each sets the
          // tines and the width (the ring); [ and ] still change the width after.
          paintSettings.tines  = paintSettings.tines == 1 ? RAKE_TINES : paintSettings.tines == RAKE_TINES ? COMB_TINES : 1;
          paintSettings.radius = paintSettings.tines == 1 ? BRUSH_RADIUS : COMB_RADIUS;
          std::cout << label("brush") << (paintSettings.tines == 1 ? std::string("one tine")
                                          : std::to_string(paintSettings.tines) + "-tine " +
                                              (paintSettings.tines == RAKE_TINES ? "rake" : "comb"))
                    << ", " << std::lround(200.0f * paintSettings.radius) << " cm wide" << std::endl;
        } else if (key == GLFW_KEY_LEFT_BRACKET || key == GLFW_KEY_RIGHT_BRACKET) {
          // The next segment uses the new size; a curve in progress keeps going.
          float step           = key == GLFW_KEY_RIGHT_BRACKET ? BRUSH_STEP : 1.0f / BRUSH_STEP;
          paintSettings.radius = std::clamp(paintSettings.radius * step, BRUSH_MIN, BRUSH_MAX);
          std::cout << label("brush") << std::setprecision(1) << paintSettings.radius * 100.0f << " cm radius"
                    << std::endl;
        } else if (key == GLFW_KEY_N) {
          // N: the walls scene and the balls scene swap; the room scene (everything, from
          // --opt scene=room or its old setups) goes to the balls. The strokes and the bake stay;
          // a curve in progress ends; each scene keeps its own view; ink and mixing stop.
          std::uint32_t next = scene == SCENE_BALLS ? SCENE_WALLS : SCENE_BALLS;
          sceneCams[scene] = cam;
          scene            = next;
          cam              = sceneCams[scene];
          showScene();
          std::memcpy(room.indices.mapped, roomData.mesh.indices.data(), roomData.mesh.indices.size() * sizeof(std::uint32_t));
          if (scene != SCENE_ROOM)
            for (Ball& b : ballList) b.sculpt.freedom.assign(b.sculpt.rest.size(), 1.0f);
          params.scene  = glm::vec4(static_cast<float>(scene), 0.0f, 0.0f, 0.0f);
          params.look.y = 0.0f;
          endCurves();
          if (scene == SCENE_WALLS) {
            ink.on   = false;
            mixer.on = false;
          }
          std::cout << label("scene") << (scene == SCENE_BALLS ? "the two balls" : "the walls") << " (N swaps)" << std::endl;
        } else if (scene == SCENE_WALLS && (key == GLFW_KEY_I || key == GLFW_KEY_J)) {
          std::cout << label(key == GLFW_KEY_I ? "ink ball" : "mix") << "the balls are in the other scene: press N" << std::endl;
        } else if (key == GLFW_KEY_I) {
          // I: the ink ball stirs itself, or stops. A run stops by itself after inkballmax segments.
          if (ink.surface == UINT32_MAX) {
            std::cout << label("ink ball") << "needs the sphere (no props=0, solo only on the sphere)" << std::endl;
          } else if (ink.on) {
            ink.on = false;
            std::cout << label("ink ball") << "stopped after " << ink.made << " segments" << std::endl;
          } else {
            ink.on   = true;
            ink.made = 0;
            std::cout << label("ink ball") << ink.count << " stirrers, up to " << ink.limit << " segments"
                      << (params.inkball.x != 0.0f ? ", bulging" : " (round: --opt inkbulge=0 or seams=cut)") << std::endl;
          }
        } else if (key == GLFW_KEY_J) {
          // J: the ball mixer starts a run over both balls, or stops.
          if (ballList.size() != 2) {
            std::cout << label("mix") << "needs the two balls (--opt balls=2, seams glued)" << std::endl;
          } else if (mixer.on) {
            mixer.on = false;
            std::cout << label("mix") << "stopped: " << mixer.made << " segments, " << mixer.drops << " drops carried over"
                      << std::endl;
          } else {
            mixer.on     = true;
            mixer.runEnd = mixer.t + MIX_RUN_S;
            mixer.made   = 0;
            mixer.drops  = 0;
            std::cout << label("mix") << "a comb spins over both balls for " << MIX_RUN_S << " s (J stops it)" << std::endl;
          }
        } else if (key == GLFW_KEY_F5) {
          std::string path = std::string(REPORT_DIR) + "/strokes.txt";
          saveStrokes(path, strokes);
          std::cout << label("saved") << strokes.size() << " strokes to " << path << std::endl;
        }
      };

      // Left button held: the painter turns the crosshair's path into a live curve.
      // A jump in tray uv much larger than the move in the world is a seam (the sphere net's
      // outer edges, a cylinder's u seam): the curve ends there and a new one starts.
      bool        wasActive  = false;
      std::size_t curveFrom  = 0;
      bool        prevHit    = false;
      glm::vec4   prevAim(0.0f);
      glm::vec3   prevWorld(0.0f);
      Stopwatch   sinceTitle;
      Stopwatch   sinceFrame;  // the ink ball stirs by real time
      Stopwatch   sinceSculpt;
      // The balls' orbit viewer: the camera turns about the point between the balls. A press
      // off the balls orbits until it is let go; one on a ball paints or pulls as ever.
      OrbitCamera orbit{};
      bool        orbiting  = false;  // a drag that started off the balls
      bool        pressWas  = false;
      bool        viewWas   = false;
      glm::dvec2  cursorWas(0.0);
      hooks.viewer = [&] { return orbitBalls && scene == SCENE_BALLS; };
      hooks.onScroll = [&](double dy) {
        if (hand.gripping) {
          hand.scroll += dy;
          return true;
        }
        if (!hooks.viewer()) return false;
        orbit.zoom(static_cast<float>(dy));
        return true;
      };
      // The ray through the cursor, as a camera at the eye looking along it.
      auto cursorRay = [&](const Params& p, glm::dvec2 at) {
        int w = 1;
        int h = 1;
        glfwGetWindowSize(handle, &w, &h);
        glm::vec2 ndc(2.0f * static_cast<float>(at.x) / static_cast<float>(std::max(w, 1)) - 1.0f,
                      2.0f * static_cast<float>(at.y) / static_cast<float>(std::max(h, 1)) - 1.0f);
        glm::mat4 inv  = glm::inverse(p.proj * p.view);
        glm::vec4 onNear = inv * glm::vec4(ndc, 1.0f, 1.0f);  // reversed Z: 1 is the near plane
        glm::vec4 onFar  = inv * glm::vec4(ndc, 0.5f, 1.0f);
        return FlyCamera::looking(cam.eye(), cam.eye() + (glm::vec3(onFar) / onFar.w - glm::vec3(onNear) / onNear.w));
      };
      hooks.onFrame = [&](Params& live) {
        // runWindow waits for each frame's submit, so last frame's timestamps are ready.
        readPassTimer(dev, timer);
        if (sinceTitle.ms() >= TITLE_EVERY_MS) {
          sinceTitle.restart();
          glfwSetWindowTitle(handle, passTitle(timer).c_str());
        }

        // The ball moves first (sculpting), so the brush aims at its new shape.
        bool      left  = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        bool      right = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        float     dt    = static_cast<float>(std::min(sinceSculpt.ms() / 1000.0, 0.25));
        sinceSculpt.restart();
        // The balls' orbit viewer moves the camera and aims through the cursor.
        bool      viewing = hooks.viewer();
        FlyCamera pointer = cam;
        if (viewing) {
          if (!viewWas) {
            orbit             = OrbitCamera::looking(cam.eye(), ballsMid);
            orbit.minDistance = ORBIT_NEAREST;
            orbit.maxDistance = ORBIT_FURTHEST;
            orbit.distance    = std::clamp(orbit.distance, ORBIT_NEAREST, ORBIT_FURTHEST);
            orbiting          = false;
          }
          glm::dvec2 at(0.0);
          glfwGetCursorPos(handle, &at.x, &at.y);
          if (!viewWas) cursorWas = at;
          bool pressed = left || right;
          if (pressed && !pressWas)
            orbiting = !hand.gripping && aimAt(roomData, cursorRay(live, at)).w != AIM_HIT;
          if (!pressed) orbiting = false;
          pressWas = pressed;
          if (orbiting) {
            orbit.orbit(static_cast<float>(at.x - cursorWas.x), static_cast<float>(at.y - cursorWas.y));
            left = right = false;
          }
          cursorWas  = at;
          float speed = cam.speed;
          cam         = FlyCamera::looking(orbit.eye(), orbit.target);
          cam.speed   = speed;
          live.view   = cam.view();
          live.eye    = glm::vec4(cam.eye(), 1.0f);
          pointer     = cursorRay(live, at);
        }
        viewWas     = viewing;
        pointerView = viewing;
        glm::vec3 world(0.0f);
        glm::vec4 aim = sculptFrame(pointer, left, right, glfwGetKey(handle, GLFW_KEY_X) == GLFW_PRESS, dt, &world);
        ballLook(live);
        BrushSample brush{};
        brush.down    = left && !leftHolds();
        brush.hit     = aim.w == AIM_HIT;
        brush.surface = static_cast<std::uint32_t>(aim.z);
        brush.uv      = glm::vec2(aim);
        brush.jumped  = brush.hit && prevHit && aim.z == prevAim.z &&
                        glm::length(brush.uv - glm::vec2(prevAim)) > 2.0f * glm::length(world - prevWorld) + 0.02f;
        prevHit   = brush.hit;
        prevAim   = aim;
        prevWorld = world;

        // The time-lapse lays the strokes back down; no painting until it's done, and the ink
        // ball holds still. A long frame stirs at most a quarter second.
        double frameS = std::min(sinceFrame.ms() / 1000.0, 0.25);
        sinceFrame.restart();
        if (replay.active) {
          stepReplay(sinceReplay.ms() / (1000.0 * timelapseSec));
          brush.down = false;
          frameS     = 0.0;
        }
        bool      stirring = ink.on;
        bool      mixing   = mixer.on;
        PaintStep step     = applyPaint(brush, frameS);
        settleBake(frameS);
        if (mixing && !mixer.on)
          std::cout << label("mix") << "run done: " << mixer.made << " segments, " << mixer.drops << " drops carried over, "
                    << strokes.size() << " strokes in all (J mixes again)" << std::endl;
        if (stirring && !ink.on)
          std::cout << label("ink ball") << "run done: " << ink.made << " segments, " << strokes.size()
                    << " strokes in all (I stirs again)" << std::endl;
        if (step.ended && wasActive) {
          std::size_t made = strokes.size() >= curveFrom ? strokes.size() - curveFrom : 0;
          if (made > 0)
            std::cout << label("curve") << roomData.surfaces[strokes.back().surface].name << ": " << made
                      << (made == 1 ? " segment, " : " segments, ") << strokes.size() << " strokes in all"
                      << std::endl;
        }
        if (step.started) curveFrom = strokes.size();
        wasActive = painter.active;

        if (painter.active) {
          live.dragFrom = glm::vec4(painter.last, static_cast<float>(painter.surface), 0.0f);
          aim.w += AIM_HELD;
        }
        // The brush ring, the size of the brush, is always on in the window.
        live.dragFrom.w = paintSettings.radius;
        aim.w += AIM_RING;
        if (showAim) aim.w += AIM_SHOW;
        live.aim = aim;
      };

      runWindow(dev, win, target, uniform, params, args, hooks);
      destroySwapchain(dev, win);
      printPassTable(timer);
    }

    destroyBuffer(dev, rectBuffer);
    destroyProgram(dev, roomTaaProg);
    destroyProgram(dev, taaProg);
    destroyProgram(dev, presentProg);
    destroyPass(dev, scenePass);
    for (Pass& p : taaPass) destroyPass(dev, p);
    destroyTexture(dev, sceneColor);
    destroyTexture(dev, sceneWorld);
    for (Texture& h : history) destroyTexture(dev, h);
    destroyBuffer(dev, accumState);
    destroyBuffer(dev, accumSlots);
    destroyProgram(dev, bakeProg);
    destroyProgram(dev, stageProg);
    destroyPass(dev, stagingPass);
    destroyTexture(dev, staging);
    destroySamplers(dev, samplers);
    destroyPass(dev, bakePass);
    destroyTexture(dev, atlas);
    destroyBuffer(dev, gridBuffer);
    destroyBuffer(dev, strokeBuffer);
    destroyPassTimer(dev, timer);
    destroyMesh(dev, room);
    destroyBuffer(dev, roomBlend);
    destroyBuffer(dev, bridgeBlend);
    destroyMesh(dev, bridgeMesh);
    destroyProgram(dev, crossProg);
    destroyProgram(dev, backdropProg);
    destroyProgram(dev, roomProg);
    vkDestroyPipelineLayout(dev.device, layout, nullptr);
    destroyDescriptors(dev, descs);
    destroyBuffer(dev, uniform);
    destroyPass(dev, pass);
    destroyTarget(dev, target);
    destroyDevice(dev);
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
