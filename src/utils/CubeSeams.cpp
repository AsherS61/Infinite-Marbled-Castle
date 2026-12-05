#include "utils/CubeSeams.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

// Copied into shaders/cube_seams.glsl; checkCubeSeams() derives both from CUBE_FACES.
static const int NEIGHBOURS[6][4] = {
  { 1, 3, 5, 4 }, { 2, 0, 5, 4 }, { 3, 1, 5, 4 }, { 0, 2, 5, 4 }, { 0, 2, 3, 1 }, { 0, 2, 1, 3 },
};
// SEAMS[to][from] = { turns, shift x, shift y }.
static const int SEAMS[6][6][3] = {
  { { -1, 0, 0 }, { -1, 0, 0 }, { -1, 0, 0 }, {  0, -4, 0 }, {  1, 1, -3 }, {  3, -2, 6 } },
  { { -1, 0, 0 }, { -1, 0, 0 }, { -1, 0, 0 }, { -1,  0, 0 }, {  2, 5,  1 }, {  2,  5, 5 } },
  { { -1, 0, 0 }, { -1, 0, 0 }, { -1, 0, 0 }, { -1,  0, 0 }, {  3, 2,  4 }, {  1,  5, -1 } },
  { {  0, 4, 0 }, { -1, 0, 0 }, { -1, 0, 0 }, { -1,  0, 0 }, { -1, 0,  0 }, { -1,  0, 0 } },
  { {  3, 3, 1 }, {  2, 5, 1 }, {  1, 4, -2 }, { -1, 0, 0 }, { -1, 0,  0 }, { -1,  0, 0 } },
  { {  1, 6, 2 }, {  2, 5, 5 }, {  3, 1, 5 }, { -1,  0, 0 }, { -1, 0,  0 }, { -1,  0, 0 } },
};

int cubeNeighbour(int face, int edge) {
  return NEIGHBOURS[face][edge];
}

CubeSeam cubeSeam(int to, int from) {
  if (to < 0 || from < 0 || to > 5 || from > 5) return {};
  const int* s = SEAMS[to][from];
  return { s[0], glm::ivec2(s[1], s[2]) };
}

static glm::vec2 turn(int turns, glm::vec2 p) {
  switch (turns & 3) {
    case 1: return { -p.y, p.x };
    case 2: return -p;
    case 3: return { p.y, -p.x };
    default: return p;
  }
}

glm::vec2 cubeSeamMap(const CubeSeam& seam, glm::vec2 p, float side) {
  if (seam.turns < 0) return p;
  return turn(seam.turns, p) + glm::vec2(seam.shift) * side;
}

int cubeFaceAt(glm::vec2 p, float side) {
  glm::vec2 c = glm::floor(p / side);
  for (int f = 0; f < 6; ++f)
    if (c == CUBE_FACES[f].cell) return f;
  return -1;
}

static float squareDistance(glm::vec2 n, int face) {
  glm::vec2 d = glm::abs(n - (CUBE_FACES[face].cell + 0.5f)) - 0.5f;
  return glm::length(glm::max(d, glm::vec2(0.0f)));
}

int cubeNearestFace(glm::vec2 p, float side) {
  int f = cubeFaceAt(p, side);
  if (f >= 0) return f;
  glm::vec2 n    = p / side;
  int       best = 0;
  for (int g = 1; g < 6; ++g)
    if (squareDistance(n, g) < squareDistance(n, best)) best = g;
  return best;
}

void checkCubeSeams() {
  // A point of face f at net position (x, y) inside its square is the cube point
  // n + right (2x - 1) + up (1 - 2y).
  auto net = [](int f, glm::vec3 v) {
    const CubeFace& c = CUBE_FACES[f];
    return c.cell + glm::vec2((glm::dot(v, c.right) + 1.0f) / 2.0f, (1.0f - glm::dot(v, c.up)) / 2.0f);
  };
  const glm::vec2 offsets[4] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
  auto close = [](glm::vec2 a, glm::vec2 b) { return glm::length(a - b) < 1e-4f; };
  for (int to = 0; to < 6; ++to) {
    const CubeFace& t = CUBE_FACES[to];
    for (int e = 0; e < 4; ++e) {
      int from = NEIGHBOURS[to][e];
      glm::vec3 n = CUBE_FACES[from].normal;
      if (!close(glm::vec2(glm::dot(n, t.right), -glm::dot(n, t.up)), offsets[e]))
        throw std::runtime_error("cube seams: face " + std::to_string(to) + " edge " + std::to_string(e) +
                                 " has the wrong neighbour");
    }
    for (int from = 0; from < 6; ++from) {
      CubeSeam s = cubeSeam(to, from);
      bool adjacent = to != from && std::fabs(glm::dot(t.normal, CUBE_FACES[from].normal)) < 0.5f;
      bool inNet    = adjacent && glm::length(t.cell - CUBE_FACES[from].cell) < 1.01f;
      if (!adjacent || inNet) {
        if (s.turns >= 0) throw std::runtime_error("cube seams: a map where no seam is");
        continue;
      }
      if (s.turns < 0) throw std::runtime_error("cube seams: a seam without a map");
      // The shared edge's corners land on themselves, and `from`'s centre lands beside `to`.
      glm::vec3 a = t.normal + CUBE_FACES[from].normal;
      glm::vec3 c = glm::cross(t.normal, CUBE_FACES[from].normal);
      glm::vec3 fn = CUBE_FACES[from].normal;
      glm::vec2 beside = t.cell + 0.5f + glm::vec2(glm::dot(fn, t.right), -glm::dot(fn, t.up));
      bool ok = close(cubeSeamMap(s, net(from, a + c), 1.0f), net(to, a + c)) &&
                close(cubeSeamMap(s, net(from, a - c), 1.0f), net(to, a - c)) &&
                close(cubeSeamMap(s, CUBE_FACES[from].cell + 0.5f, 1.0f), beside);
      if (!ok)
        throw std::runtime_error("cube seams: the map from face " + std::to_string(from) + " to " +
                                 std::to_string(to) + " is wrong");
    }
  }
}

static SeamlessSphere g_seamless{};

void setSeamlessSphere(std::uint32_t mask, float side) {
  checkCubeSeams();
  g_seamless = { mask, side };
}

const SeamlessSphere& seamlessSphere() {
  return g_seamless;
}

// Distance from the segment a-b to the square of face f, in tray metres (0 if they touch).
static float segmentSquare(glm::vec2 a, glm::vec2 b, int f, float side) {
  glm::vec2 lo = CUBE_FACES[f].cell * side;
  glm::vec2 hi = lo + side;
  auto pointBox = [&](glm::vec2 p) { return glm::length(glm::max(glm::max(lo - p, p - hi), glm::vec2(0.0f))); };
  auto pointSegment = [&](glm::vec2 p) {
    glm::vec2 ab = b - a;
    float     l2 = glm::dot(ab, ab);
    float     t  = l2 > 0.0f ? glm::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + t * ab));
  };
  // Liang-Barsky: does the segment cross the square?
  glm::vec2 d    = b - a;
  float     tmin = 0.0f, tmax = 1.0f;
  bool      hits = true;
  for (int axis = 0; axis < 2 && hits; ++axis) {
    if (std::fabs(d[axis]) < 1e-12f) {
      hits = a[axis] >= lo[axis] && a[axis] <= hi[axis];
      continue;
    }
    float t0 = (lo[axis] - a[axis]) / d[axis], t1 = (hi[axis] - a[axis]) / d[axis];
    if (t0 > t1) std::swap(t0, t1);
    tmin = std::max(tmin, t0);
    tmax = std::min(tmax, t1);
    hits = tmin <= tmax;
  }
  if (hits) return 0.0f;
  // Both convex: otherwise the closest points are a segment end or a square corner.
  float best = std::min(pointBox(a), pointBox(b));
  for (glm::vec2 c : { lo, hi, glm::vec2(lo.x, hi.y), glm::vec2(hi.x, lo.y) }) best = std::min(best, pointSegment(c));
  return best;
}

float netDistance(glm::vec2 lo, glm::vec2 hi, float side) {
  float best = std::numeric_limits<float>::max();
  for (const CubeFace& f : CUBE_FACES) {
    glm::vec2 flo = f.cell * side;
    glm::vec2 gap = glm::max(glm::max(flo - hi, lo - (flo + side)), glm::vec2(0.0f));
    best          = std::min(best, glm::length(gap));
  }
  return best;
}

void seamImages(const Stroke& stroke, float reach, std::vector<Stroke>& out) {
  const SeamlessSphere& s = g_seamless;
  if (!s.glued(stroke.surface) || (stroke.brush != BRUSH_SEGMENT && stroke.brush != BRUSH_DROP)) return;
  // The shaders take a stroke to be on the face nearest its midpoint. Near an edge or a
  // corner that is a close call, so copy it from every face it comes within reach of.
  for (int from = 0; from < 6; ++from) {
    if (segmentSquare(stroke.a, stroke.b, from, s.side) > reach) continue;
    for (int to = 0; to < 6; ++to) {
      CubeSeam seam = cubeSeam(to, from);
      if (seam.turns < 0) continue;
      Stroke image = stroke;
      image.a      = cubeSeamMap(seam, stroke.a, s.side);
      image.b      = cubeSeamMap(seam, stroke.b, s.side);
      if (segmentSquare(image.a, image.b, to, s.side) <= reach + CUBE_SEAM_BAND) out.push_back(image);
    }
  }
}
