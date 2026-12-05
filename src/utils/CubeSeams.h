#ifndef __CUBE_SEAMS_H_INCLUDED__
#define __CUBE_SEAMS_H_INCLUDED__

#include "utils/Stroke.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

// The cube-sphere's net (Mesh.cpp, cubeSphere()) and its seams. shaders/cube_seams.glsl holds
// the same tables; checkCubeSeams() derives them from CUBE_FACES and throws if they differ.
//
// The net lays six faces out as squares of side pi * r / 2: the middle row is faces 0-3, +Y
// (4) sits above face 3 and -Y (5) below it. Where two faces touch in the net they touch on
// the sphere too; the net's other seven edges are seams. Across a seam the two faces are
// still glued, only elsewhere in the net: turned a multiple of 90 degrees and shifted, a
// rigid map of the tray. With that map a seam is as good as an edge inside the net: a
// stroke near it reaches across, and a point that drifts over it comes out on the other face.
//
// --opt seams=glued (the room's default; the ink ball needs it) turns this on for the sphere
// (setSeamlessSphere): the shaders
// then fold every point back onto its face, and a stroke on a face next to the point's across
// a seam is moved into the point's frame first. The stroke grid and the bake list a stroke in
// the cells and tiles its moved copies reach (seamImages).

// right and up are as seen from outside, so the pattern is not mirrored. Along the middle
// row each face's right edge is the next face's left edge; +Y's bottom edge and -Y's top
// edge are +Z's top and bottom edges.
struct CubeFace {
  glm::vec3 normal;
  glm::vec3 right;
  glm::vec3 up;
  glm::vec2 cell;  // column, row in the net
};
inline const std::array<CubeFace, 6> CUBE_FACES = {{
  { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, { 0, 1 } },
  { { 0, 0,-1 }, {-1, 0,  0 }, { 0, 1, 0 }, { 1, 1 } },
  { {-1, 0, 0 }, { 0, 0,  1 }, { 0, 1, 0 }, { 2, 1 } },
  { { 0, 0, 1 }, { 1, 0,  0 }, { 0, 1, 0 }, { 3, 1 } },
  { { 0, 1, 0 }, { 1, 0,  0 }, { 0, 0,-1 }, { 3, 0 } },
  { { 0,-1, 0 }, { 1, 0,  0 }, { 0, 0, 1 }, { 3, 2 } },
}};

// A seam's map from one face's frame into another's: turn by `turns` quarter turns
// counter-clockwise ((x, y) -> (-y, x) once), then shift by `shift` faces. turns < 0: the two
// faces need no map (the same face, touching inside the net, or opposite).
struct CubeSeam {
  int        turns = -1;
  glm::ivec2 shift{0};
};

// Edges of a face, in the net: 0 right (+x), 1 left, 2 bottom (+y), 3 top.
int       cubeNeighbour(int face, int edge);       // the face across that edge
CubeSeam  cubeSeam(int to, int from);              // maps face `from`'s frame into `to`'s
glm::vec2 cubeSeamMap(const CubeSeam& seam, glm::vec2 p, float side);  // p in tray metres
int       cubeFaceAt(glm::vec2 p, float side);     // the face whose square holds p, or -1
int       cubeNearestFace(glm::vec2 p, float side);
void      checkCubeSeams();                        // throws if the tables don't match CUBE_FACES

// The spheres whose seams are glued (bit s of mask: surface s), all of one size. Set once,
// before any grid is built or stroke marked for the bake.
struct SeamlessSphere {
  std::uint32_t mask = 0;
  float         side = 0.0f;  // a face's edge on the tray, metres
  bool glued(std::uint32_t surface) const { return surface < 32 && (mask >> surface & 1u) != 0u; }
};
void                  setSeamlessSphere(std::uint32_t mask, float side);
const SeamlessSphere& seamlessSphere();

// Points that start off the net (bake texels between the faces) within this many metres of
// their nearest face are moved in its frame; farther out no stroke moves them (mwUndo).
inline constexpr float CUBE_SEAM_BAND = 0.25f;  // CS_BAND in shaders/cube_seams.glsl

// Copies of a segment or drop stroke on a seamless sphere moved across each seam into the frame of
// the face beyond it, where they come within `reach` of that face or of the band around it.
// Appended to `out`; none for other strokes. A superset: every copy the shaders can evaluate
// is among them.
void seamImages(const Stroke& stroke, float reach, std::vector<Stroke>& out);

// Tray metres from the box [lo, hi] to the nearest face's square of the net (0 if they meet).
float netDistance(glm::vec2 lo, glm::vec2 hi, float side);

#endif
