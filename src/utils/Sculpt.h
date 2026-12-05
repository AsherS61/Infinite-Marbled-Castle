#ifndef __SCULPT_H_INCLUDED__
#define __SCULPT_H_INCLUDED__

#include "utils/Mesh.h"

#include <cstdint>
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
bool grab(Sculpt& s, Mesh& mesh, const Grip& grip, glm::vec3 delta, float eps, float maxStretch);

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
