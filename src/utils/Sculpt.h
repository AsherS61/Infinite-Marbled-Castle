#ifndef __SCULPT_H_INCLUDED__
#define __SCULPT_H_INCLUDED__

#include "utils/Mesh.h"

#include <cstdint>
#include <functional>
#include <vector>

// Sculpting the ball (right-drag in the window, --opt pulls= headless): grabbing a point of
// the sphere and dragging it pulls the ball out into arms, or pushes it in, in any direction.
//
// A grab is a bi-scale regularized Kelvinlet (de Goes & James, "Regularized Kelvinlets",
// SIGGRAPH 2017): the closed-form displacement of an elastic body under a point force,
// regularized at radius eps, minus the same at 2 eps, so it falls off fast (about 27% one
// radius to the side of the grab, 1% at two) instead of moving the whole ball. It is scaled
// so the grabbed point moves by exactly the drag. A drag is applied in steps of at most a
// fifth of eps: each step is a small smooth displacement, so their composition is a smooth
// flow and the surface doesn't fold, the way Mixwell composes its brushes' small steps.
//
// Only the vertices move. Their tray uv stays as it was, so the marbling rides along with the
// material: an arm pulled out of a swirl carries the stretched swirl, and every method, the
// bake and the accum cache need nothing new. Painting on the shaped ball works too, since
// picking raycasts the CPU mesh this changes.
//
// Limits, so a pull can't tear the mesh: a drag step is kept only if no triangle stretches
// past maxStretch times its rest size and none turns over (a fold); otherwise it is halved
// and tried again, and past that the pull stops there: the arm has reached its limit. The
// mesh can't hold a strand thinner than its vertex spacing (about 1.2 cm at 64 segments a
// face), and pulled further than that its tip triangles used to stretch without end and fold
// into shards.
//
// Surface tension (tension()): each frame the shape's offset from round is smoothed a little,
// as a skin would pull it. Shards and kinks a few vertices wide are gone in a few frames;
// whole arms sag back slowly (smoothing reaches across n vertices in about n^2 frames).
//
// The low part of the ball, in the pedestal, is held still (it fades in as room.vert's bulge
// does). Copies of a vertex on the cube-sphere's seams are welded: they move together and
// share one normal, so the seams don't open or show in the shading.

// A ball's vertices in a grid, for the other ball's contact lookups (pushOut, updateNeck):
// dense over the ball's bounds [lo, hi] (dims cells of 4 cm), cell i's vertices are
// items[start[i], start[i + 1]), and ring[i] is how many cells away the nearest occupied cell
// is (255: further than three). Rebuilt only when the ball has moved (Sculpt::version).
struct NearGrid {
  std::uint64_t              version = UINT64_MAX;  // the Sculpt::version it was built at
  std::vector<std::uint32_t> start, items;
  std::vector<std::uint8_t>  ring;
  glm::vec3                  lo{0.0f}, hi{0.0f};
  glm::ivec3                 dims{0};
};

struct Sculpt {
  std::uint32_t              first = 0;     // mesh.vertices[first, first + rest.size()) are the ball's
  std::vector<Vertex>        rest;          // as built: the round ball
  std::vector<std::uint32_t> weld;          // per vertex: the first one at its rest position (local index)
  std::vector<std::uint32_t> triangles;     // local indices, three a triangle
  std::vector<float>         freedom;       // per vertex: 1 moves freely, 0 held (in the pedestal)
  std::vector<glm::vec3>     restEdges;     // per triangle: its edges' rest lengths squared (ab, bc, ca)
  std::vector<std::uint32_t> ringStart;     // per vertex (welded ones only): its neighbours are
  std::vector<std::uint32_t> ring;          //   ring[ringStart[i], ringStart[i + 1]), welded
  float                      orient = 1.0f; // +1 if the triangles wind outwards
  bool                       shaped = false;
  // The neck to another ball (updateNeck), per vertex: an offset laid over the ball's own
  // shape, how much it holds the vertex against the surface tension (0..1), and how much of
  // the ink bulge it calms there (refreshFrame writes tangent.w = 1 - calm).
  std::vector<glm::vec3> neck;
  std::vector<float>     pin;
  std::vector<float>     calm;
  // Bumped whenever the positions change, so `grid` is rebuilt only when they have.
  std::uint64_t    version = 0;
  mutable NearGrid grid;
};

// The ball is the run of triangles mesh.indices[firstIndex, firstIndex + indexCount).
Sculpt makeSculpt(const Mesh& mesh, std::uint32_t firstIndex, std::uint32_t indexCount);

// A material point on the ball: barycentric weights in one of its triangles.
struct Grip {
  std::uint32_t triangle = 0;  // local, into Sculpt::triangles / 3
  glm::vec3     weights{0.0f};
};

// The ball's nearest point along the ray, as a grip; t gets its distance.
bool      gripAt(const Sculpt& s, const Mesh& mesh, glm::vec3 origin, glm::vec3 dir, Grip& grip, float& t);
glm::vec3 gripPoint(const Sculpt& s, const Mesh& mesh, const Grip& grip);
// The grip at `point` on the ball's triangle `triangle` (local), e.g. from a raycast of the room.
Grip      gripOf(const Sculpt& s, const Mesh& mesh, std::uint32_t triangle, glm::vec3 point);

// Drags the gripped point by `delta` (metres) with a grab of radius eps, in small steps, as far
// as the limits allow (no triangle past maxStretch times its rest size, none turned over).
// Returns false if it stopped short. Positions only: call refreshFrame() before drawing.
// afterStep, if given, runs after each step is applied and before it is checked (the
// collision with another ball, pushOut), so what it does is checked and undone with the step.
bool grab(Sculpt& s, Mesh& mesh, const Grip& grip, glm::vec3 delta, float eps, float maxStretch,
          const std::function<void()>& afterStep = {});

// Two balls touching (--opt balls=2): ball a can't go into ball b. pushOut() moves a's free
// vertices that are inside b, or within `gap` of its surface, out to `gap` from it, and says
// where they touched. With soft > 0 the deepest point is pushed out first with a Kelvinlet of
// that radius, so the ball around it gives way smoothly instead of flattening where it
// touches. While b is round its surface is its sphere (exact); once shaped, it is its
// vertices, each with its normal (a point is inside where it is behind the nearest one),
// found in its NearGrid, so only the nearby ones are looked at.
struct Contact {
  bool          touching = false;
  std::uint32_t vertex   = 0;      // a's vertex that went deepest (local index)
  float         depth    = 0.0f;   // how far inside b it was (negative: within the gap, outside)
};
Contact pushOut(Sculpt& a, Mesh& mesh, const Sculpt& b, glm::vec3 bCentre, float bRadius, float gap, float soft = 0.0f);

// The neck between two balls that touch, as two drops of ink that meet run together. It is
// laid over the balls' own shapes, not into them: each frame its target is found afresh from
// the two shapes (without it), and the neck eases towards that, so it can't build on itself
// and grow. A vertex whose gap to the other ball is h moves towards it by
// (h + overlap) / 2 * w, with w = 1 - smoothstep(plateau, reach, h): within `plateau` the two
// meet (overlapping by `overlap`), and the gap opens smoothly back to its own by `reach`
// (<= 12 cm). The target is smoothed over `smoothing` rings of the mesh. Inside the neck the
// surface tension is held off (Sculpt::pin), so the join holds after the grip lets go.
//
// Each frame: liftNeck() both balls (their own shapes), sculpt them, updateNeck(), layNeck().
struct NeckShape {
  float plateau   = 0.015f;
  float reach     = 0.06f;
  float overlap   = 0.004f;
  int   smoothing = 6;
  // The fillet: the concave corner where the two meet is filled by pushing the surface out
  // from the line between them: by `fillet` where they meet (gap h <= plateau), falling as
  // the square of the way on to filletGap. Both balls alike, so where they meet they still
  // meet; the waist rounds. 0: none.
  float fillet    = 0.0f;
  float filletGap = 0.12f;
  float calmIn    = 0.06f;  // the ink bulge is calmed fully within this of the neck's middle,
  float calmOut   = 0.20f;  //   and not at all past this
  // How much of the offset (meeting and fillet) is laid: 1 all of it; 0 none, the neck only
  // holds the join and calms the bulge, and a Bridge joins the balls instead.
  float pull      = 1.0f;
};
void liftNeck(Sculpt& s, Mesh& mesh);  // positions -= neck
void layNeck(Sculpt& s, Mesh& mesh);   // positions += neck
// Eases both necks `rate` (0..1) of the way to their targets (to nothing unless `on`).
// Returns the narrowest gap from a to b within reach (1e30 if none); *changed says whether
// either ball has, or had, a neck (so it needs its frame refreshed).
float updateNeck(Sculpt& a, Sculpt& b, Mesh& mesh, glm::vec3 aCentre, glm::vec3 bCentre, float radius, bool on,
                 const NeckShape& shape, float rate, bool* changed);

// a's vertices along the line where it runs into b, the neck's visible edge: outside b by
// less than `band` (at least the vertex spacing), with a neighbour inside it. Empty while the
// two don't overlap. Call with the neck laid.
std::vector<std::uint32_t> neckRim(const Sculpt& a, const Mesh& mesh, const Sculpt& b, glm::vec3 bCentre, float bRadius,
                                   float band);

// A walk on the ball's surface from its vertex `start` (local), up to `steps` steps of `step`
// metres, each heading along `heading` as it lies in the surface there: the points passed,
// with their tray uv. It stops early where the surface can't be found again.
struct SurfacePoint {
  glm::vec3 at{0.0f};
  glm::vec2 uv{0.0f};
};
std::vector<SurfacePoint> surfaceWalk(const Sculpt& s, const Mesh& mesh, std::uint32_t start, glm::vec3 heading,
                                      float step, int steps);

// The cross-fade at the join of two balls (the room pass blends in the other ball's marbling
// and its shading normal, room.vert / room_body.glsl), per vertex of a:
//  - at: the tray point of b's surface nearest it (xy: from b's nearest vertex, stepped along
//    its tangent frame), how much of b to show there (z: `strength` / 2 on b's surface,
//    fading to 0 by `width` from it) and b's surface id (w);
//  - normal: b's normal there (xyz) and how much of it to shade with (w: z times `shade`).
//    Where the two meet, both sides are then shaded with the same half-and-half normal, so
//    the light doesn't break along the crease.
// Call with the neck laid and the frames refreshed.
struct JoinBlend {
  glm::vec4 at{0.0f};
  glm::vec4 normal{0.0f};
};
void blendAcross(const Sculpt& a, const Mesh& mesh, const Sculpt& b, float width, float strength, float bSurface,
                 float shade, std::vector<JoinBlend>& out);

// The bridge between two joined balls: a tube of its own mesh from one ball's surface to the
// other's, where they touch, so the two run together as one surface without either ball
// moving (the neck pulled them into each other). Its axis is the way from a's nearest point to
// b's (their normals there); each ball's surface facing the other is laid out as heights
// along it, over the plane across it through the middle (a height map). Round the axis, at
// each of BRIDGE_SEGMENTS angles, the bridge is a rolling-ball fillet: the arc of a circle of
// radius `radius` that touches both surfaces in the wedge between them (a Hermite curve,
// tangent to both), so it fills the corner where they meet with no crease: a neck between
// two round balls, a meniscus flaring out onto a ball from an arm's tip. Each half carries its own ball's marbling on from the rim (its
// tray uv continued along the curve through the triangle's own uv map) and cross-fades to the
// other's: at the rim as the ball itself is (its blendAcross weight and tray point), half and
// half in the middle. The ink bulge (tangent.w) fades out from the rim.
//
// Drawn as two halves: a's surface for the first, b's for the second (each is the room pass's
// drawSurface()).
inline constexpr std::uint32_t BRIDGE_SEGMENTS = 64;  // round the axis
inline constexpr std::uint32_t BRIDGE_RINGS    = 6;   // each half: from its ball's rim (ring 0) to the middle
inline constexpr std::uint32_t BRIDGE_HALF     = (BRIDGE_RINGS + 1) * BRIDGE_SEGMENTS;  // vertices a half
struct BridgeShape {
  float radius = 0.04f;  // metres: the fillet's rolling ball
  float reach  = 0.25f;  // metres: the rims are at most this far from the axis
  float pinch = 0.0f;   // 0..1: how far in the waist is drawn (pulled apart, the bridge thins)
};
struct BridgeEnd {
  glm::vec3     at{0.0f};
  std::uint32_t vertex = 0;  // the ball's vertex nearest it (local)
};
struct Bridge {
  bool                   ok = false;
  glm::vec3              axis{0.0f}, middle{0.0f};  // axis: from a to b
  float                  gap = 0.0f;                // the narrowest, on the height maps
  std::vector<BridgeEnd> a, b;                      // per segment: where it leaves each ball
  std::vector<Vertex>    vertices;                  // a's half, then b's (BRIDGE_HALF each)
  std::vector<JoinBlend> blend;                     //   and their cross-fade (room.vert)
};
// blendA, blendB: the balls' own cross-fades (blendAcross, per vertex of each, or null). False,
// and nothing to draw, where no rim is found all round.
bool makeBridge(const Sculpt& a, const Sculpt& b, const Mesh& mesh, const JoinBlend* blendA, const JoinBlend* blendB,
                float aSurface, float bSurface, const BridgeShape& shape, Bridge& out);
// The bridge's triangles: a's half, then b's (bridgeIndices().size() / 2 each).
std::vector<std::uint32_t> bridgeIndices();

// b's vertex nearest to point (local index), by brute force.
std::uint32_t nearestVertex(const Sculpt& b, const Mesh& mesh, glm::vec3 point);

// One step of surface tension: each free vertex's offset from round moves `rate` (0..1) of
// the way to its neighbours' mean. Back within 0.01 mm of round, the ball is round exactly.
void tension(Sculpt& s, Mesh& mesh, float rate);

// Eases the ball back towards round: each vertex keeps `keep` (0..1) of its offset. Back
// within 0.01 mm of round, it is round again exactly.
void settle(Sculpt& s, Mesh& mesh, float keep);

// Recomputes the moved vertices' normals (area weighted, welded) and tangents (along u).
void refreshFrame(Sculpt& s, Mesh& mesh);

// The largest distance of a vertex from its rest position, metres.
float maxOffset(const Sculpt& s, const Mesh& mesh);

#endif
