#include "utils/Sculpt.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>

namespace {

constexpr float POISSON   = 0.45f;  // nearly incompressible: a pulled arm thins at its neck
constexpr float SECOND    = 2.0f;   // the bi-scale Kelvinlet's outer radius, in eps
constexpr float MAX_STEP  = 0.2f;   // longest step of a drag, in eps
constexpr float WELD_GRID = 1e5f;   // rest positions this close (1/WELD_GRID m) are one point
constexpr float ROUND_M   = 1e-5f;  // settle(), tension(): this close to round is round
constexpr int   HALVINGS  = 3;      // a step over the limits is halved this often before the pull stops

// Per triangle: its normal (area weighted, unnormalized) and its largest edge stretch, squared.
void measure(const Sculpt& s, const Vertex* v, std::vector<glm::vec3>& normal, std::vector<float>& stretch) {
  std::size_t n = s.triangles.size() / 3;
  normal.resize(n);
  stretch.resize(n);
  for (std::size_t t = 0; t < n; ++t) {
    glm::vec3 a = v[s.triangles[3 * t]].pos, b = v[s.triangles[3 * t + 1]].pos, c = v[s.triangles[3 * t + 2]].pos;
    normal[t]   = glm::cross(b - a, c - a);
    glm::vec3 r = s.restEdges[t];  // squared
    stretch[t]  = std::max({ glm::dot(b - a, b - a) / r.x, glm::dot(c - b, c - b) / r.y, glm::dot(a - c, a - c) / r.z });
  }
}

// Copies of a vertex on the seams take their welded one's position.
void snapWelded(const Sculpt& s, Vertex* v) {
  for (std::uint32_t i = 0; i < s.rest.size(); ++i)
    if (s.weld[i] != i) v[i].pos = v[s.weld[i]].pos;
}

float smoothstep(float e0, float e1, float x) {
  float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

// The regularized Kelvinlet (with a = 1, b = a / (4 (1 - nu)), the force f):
//   u(r) = [ (a - b) / r_e I + b / r_e^3 r r^T + a e^2 / (2 r_e^3) I ] f,  r_e = sqrt(|r|^2 + e^2)
// at radius e1 = eps minus the same at e2 = SECOND eps. At r = 0 that is
// (1.5 a - b) (1 / e1 - 1 / e2) f, which is set to `step`: the point `at` moves by exactly it.
void kelvinlet(Sculpt& s, Vertex* v, glm::vec3 at, glm::vec3 step, float eps) {
  ++s.version;
  const float a = 1.0f, b = a / (4.0f * (1.0f - POISSON));
  const float e1 = eps, e2 = SECOND * eps;
  const float centre = (1.5f * a - b) * (1.0f / e1 - 1.0f / e2);
  glm::vec3   f      = step / centre;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) {
    if (s.weld[i] != i || s.freedom[i] <= 0.0f) continue;
    glm::vec3& p  = v[i].pos;
    glm::vec3  r  = p - at;
    float      r2 = glm::dot(r, r);
    float      q1 = 1.0f / std::sqrt(r2 + e1 * e1), q2 = 1.0f / std::sqrt(r2 + e2 * e2);
    float      c1 = q1 * q1 * q1, c2 = q2 * q2 * q2;
    float      iso = (a - b) * (q1 - q2) + 0.5f * a * (e1 * e1 * c1 - e2 * e2 * c2);
    glm::vec3  u   = iso * f + b * (c1 - c2) * glm::dot(r, f) * r;
    p += s.freedom[i] * u;
  }
  snapWelded(s, v);
}

// A vertex of one ball near the other: its signed distance from the other's surface
// (outside positive) and the other's outward normal there.
struct Near {
  std::uint32_t vertex;
  float         d;
  glm::vec3     n;
};
constexpr float NEAR_CELL  = 0.04f;  // metres: the grid's cells
constexpr float NEAR_MAX   = 0.12f;  // metres: the furthest nearSurface() looks
constexpr int   NEAR_RINGS = static_cast<int>(NEAR_MAX / NEAR_CELL + 0.5f);  // the most rings of cells a lookup scans

std::size_t cellIndex(const NearGrid& g, glm::ivec3 c) {
  return (static_cast<std::size_t>(c.z) * g.dims.y + c.y) * g.dims.x + c.x;
}

// b's grid (Sculpt::grid, NearGrid) from its positions vb: its vertices by cell (a counting
// sort), and per cell the ring of the nearest occupied cell, by NEAR_RINGS dilations of one
// cell, each three passes along the axes.
void buildGrid(const Sculpt& b, const Vertex* vb) {
  NearGrid& g = b.grid;
  g.lo = glm::vec3(1e30f);
  g.hi = glm::vec3(-1e30f);
  for (std::uint32_t j = 0; j < b.rest.size(); ++j) {
    g.lo = glm::min(g.lo, vb[j].pos);
    g.hi = glm::max(g.hi, vb[j].pos);
  }
  g.dims            = glm::ivec3(glm::floor((g.hi - g.lo) / NEAR_CELL)) + 1;
  std::size_t cells = static_cast<std::size_t>(g.dims.x) * g.dims.y * g.dims.z;
  std::vector<std::uint32_t> where(b.rest.size(), UINT32_MAX);  // each welded vertex's cell
  g.start.assign(cells + 1, 0u);
  for (std::uint32_t j = 0; j < b.rest.size(); ++j)
    if (b.weld[j] == j) {
      glm::ivec3 c = glm::clamp(glm::ivec3(glm::floor((vb[j].pos - g.lo) / NEAR_CELL)), glm::ivec3(0), g.dims - 1);
      ++g.start[(where[j] = static_cast<std::uint32_t>(cellIndex(g, c))) + 1];
    }
  for (std::size_t c = 0; c < cells; ++c) g.start[c + 1] += g.start[c];
  g.items.resize(g.start[cells]);
  std::vector<std::uint32_t> fill(g.start.begin(), g.start.end() - 1);
  for (std::uint32_t j = 0; j < b.rest.size(); ++j)
    if (where[j] != UINT32_MAX) g.items[fill[where[j]]++] = j;

  std::vector<std::uint8_t> cur(cells), tmp(cells);
  g.ring.assign(cells, 255);
  for (std::size_t c = 0; c < cells; ++c)
    if (g.start[c + 1] > g.start[c]) {
      cur[c]    = 1;
      g.ring[c] = 0;
    }
  const int         nx = g.dims.x, ny = g.dims.y, nz = g.dims.z;
  const std::size_t sx = 1, sy = static_cast<std::size_t>(nx), sz = static_cast<std::size_t>(nx) * ny;
  for (int step = 1; step <= NEAR_RINGS; ++step) {
    for (int axis = 0; axis < 3; ++axis) {
      std::size_t st = axis == 0 ? sx : axis == 1 ? sy : sz;
      int         n  = axis == 0 ? nx : axis == 1 ? ny : nz;
      for (int z = 0; z < nz; ++z)
        for (int y = 0; y < ny; ++y)
          for (int x = 0; x < nx; ++x) {
            std::size_t c = z * sz + y * sy + x;
            int         k = axis == 0 ? x : axis == 1 ? y : z;
            tmp[c] = cur[c] | (k > 0 ? cur[c - st] : 0) | (k + 1 < n ? cur[c + st] : 0);
          }
      cur.swap(tmp);
    }
    for (std::size_t c = 0; c < cells; ++c)
      if (cur[c] && g.ring[c] == 255) g.ring[c] = static_cast<std::uint8_t>(step);
  }
  g.version = b.version;
}

// b's vertex nearest to p, from its grid, or -1 if none can be within `range`.
std::int64_t nearestInGrid(const Sculpt& b, const Vertex* vb, glm::vec3 p, float range) {
  const NearGrid& g  = b.grid;
  glm::ivec3      c  = glm::ivec3(glm::floor((p - g.lo) / NEAR_CELL));
  glm::ivec3      cc = glm::clamp(c, glm::ivec3(0), g.dims - 1);  // outside: no nearer to b than this
  // The nearest of b's vertices is at least (ring - 1) cells away (clamping c onto the grid
  // only brings it nearer to every occupied cell).
  int first = g.ring[cellIndex(g, cc)];
  if (first == 255 || (first - 1) * NEAR_CELL > range) return -1;
  first = std::max(first, 1);
  float        best  = 1e30f;
  std::int64_t found = -1;
  // The cells within `ring` of c, minus those within `inner` (already looked at).
  auto scan = [&](int ring, int inner) {
    glm::ivec3 from = glm::max(c - ring, glm::ivec3(0)), to = glm::min(c + ring, g.dims - 1);
    for (int z = from.z; z <= to.z; ++z)
      for (int y = from.y; y <= to.y; ++y)
        for (int x = from.x; x <= to.x; ++x) {
          if (std::abs(x - c.x) <= inner && std::abs(y - c.y) <= inner && std::abs(z - c.z) <= inner) continue;
          std::size_t cell = cellIndex(g, glm::ivec3(x, y, z));
          for (std::uint32_t k = g.start[cell]; k < g.start[cell + 1]; ++k) {
            std::uint32_t j  = g.items[k];
            float         dd = glm::dot(vb[j].pos - p, vb[j].pos - p);
            if (dd < best) {
              best  = dd;
              found = j;
            }
          }
        }
  };
  // Anything outside the block of `ring` cells around c is over `ring` cells away, so a
  // vertex found within that is the nearest; otherwise, while the range reaches further,
  // the next ring too.
  scan(first, -1);
  for (int ring = first + 1;
       ring <= NEAR_RINGS && best > (ring - 1) * (ring - 1) * NEAR_CELL * NEAR_CELL && range > (ring - 1) * NEAR_CELL;
       ++ring)
    scan(ring, ring - 1);
  return found;
}

// a's free vertices within `range` (<= NEAR_MAX) of b's surface. While b is round its surface
// is its sphere (exact); once shaped, it is its vertices, each with its normal (a point is
// inside where it is behind the nearest one), found in its grid.
std::vector<Near> nearSurface(const Sculpt& a, const Vertex* va, const Sculpt& b, const Vertex* vb,
                              glm::vec3 bCentre, float bRadius, float range) {
  if (b.shaped && b.grid.version != b.version) buildGrid(b, vb);
  // b's bounds, padded: a's vertices outside can't be near.
  glm::vec3 lo = b.shaped ? b.grid.lo : bCentre - glm::vec3(bRadius);
  glm::vec3 hi = b.shaped ? b.grid.hi : bCentre + glm::vec3(bRadius);
  lo -= glm::vec3(range + NEAR_CELL);
  hi += glm::vec3(range + NEAR_CELL);

  std::vector<Near> out;
  for (std::uint32_t i = 0; i < a.rest.size(); ++i) {
    glm::vec3 p = va[i].pos;
    if (a.weld[i] != i || a.freedom[i] <= 0.0f) continue;
    if (!glm::all(glm::greaterThanEqual(p, lo)) || !glm::all(glm::lessThanEqual(p, hi))) continue;
    float     d = 0.0f;
    glm::vec3 n(0.0f);
    if (!b.shaped) {
      glm::vec3 r   = p - bCentre;
      float     len = glm::length(r);
      if (!(len > 1e-9f)) continue;
      n = r / len;
      d = len - bRadius;
    } else {
      std::int64_t j = nearestInGrid(b, vb, p, range);
      if (j < 0) continue;  // nothing of b near
      n = vb[j].normal;
      d = glm::dot(p - vb[j].pos, n);
    }
    if (d < range) out.push_back({ i, d, n });
  }
  return out;
}

// Back within ROUND_M of round, the ball is round exactly.
void roundIfClose(Sculpt& s, Mesh& mesh) {
  if (maxOffset(s, mesh) >= ROUND_M) return;
  std::copy(s.rest.begin(), s.rest.end(), mesh.vertices.begin() + s.first);
  s.shaped = false;
}

// Adds sign * neck to the positions (liftNeck, layNeck).
void offsetByNeck(Sculpt& s, Mesh& mesh, float sign) {
  if (s.neck.empty()) return;
  Vertex* v = mesh.vertices.data() + s.first;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) v[i].pos += sign * s.neck[i];
  ++s.version;
}

}  // namespace

Sculpt makeSculpt(const Mesh& mesh, std::uint32_t firstIndex, std::uint32_t indexCount) {
  if (indexCount == 0 || firstIndex + indexCount > mesh.indices.size())
    throw std::runtime_error("makeSculpt: the index range is outside the mesh");
  Sculpt        s{};
  std::uint32_t lo = UINT32_MAX, hi = 0;
  for (std::uint32_t i = firstIndex; i < firstIndex + indexCount; ++i) {
    lo = std::min(lo, mesh.indices[i]);
    hi = std::max(hi, mesh.indices[i]);
  }
  s.first = lo;
  s.rest.assign(mesh.vertices.begin() + lo, mesh.vertices.begin() + hi + 1);
  for (std::uint32_t i = firstIndex; i < firstIndex + indexCount; ++i) s.triangles.push_back(mesh.indices[i] - lo);

  std::map<std::tuple<long, long, long>, std::uint32_t> seen;
  s.weld.resize(s.rest.size());
  s.freedom.resize(s.rest.size());
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) {
    glm::vec3 p = s.rest[i].pos * WELD_GRID;
    auto key    = std::make_tuple(std::lround(p.x), std::lround(p.y), std::lround(p.z));
    s.weld[i]   = seen.emplace(key, i).first->second;
    // Held where it sits in the pedestal, as room.vert fades the bulge there.
    s.freedom[i] = smoothstep(-0.75f, -0.45f, s.rest[i].normal.y);
  }
  float wind = 0.0f;
  for (std::size_t t = 0; t + 2 < s.triangles.size(); t += 3) {
    const Vertex& a = s.rest[s.triangles[t]];
    const Vertex& b = s.rest[s.triangles[t + 1]];
    const Vertex& c = s.rest[s.triangles[t + 2]];
    wind += glm::dot(glm::cross(b.pos - a.pos, c.pos - a.pos), a.normal);
  }
  s.orient = wind >= 0.0f ? 1.0f : -1.0f;

  // Rest edge lengths (floored, so a degenerate rest triangle can't divide by zero) and each
  // welded vertex's welded neighbours.
  std::vector<std::set<std::uint32_t>> rings(s.rest.size());
  for (std::size_t t = 0; t + 2 < s.triangles.size(); t += 3) {
    glm::vec3 p[3];
    for (int k = 0; k < 3; ++k) p[k] = s.rest[s.triangles[t + k]].pos;
    s.restEdges.push_back(glm::max(glm::vec3(glm::dot(p[1] - p[0], p[1] - p[0]), glm::dot(p[2] - p[1], p[2] - p[1]),
                                             glm::dot(p[0] - p[2], p[0] - p[2])),
                                   glm::vec3(1e-12f)));
    for (int k = 0; k < 3; ++k) {
      std::uint32_t a = s.weld[s.triangles[t + k]], b = s.weld[s.triangles[t + (k + 1) % 3]];
      if (a == b) continue;
      rings[a].insert(b);
      rings[b].insert(a);
    }
  }
  s.ringStart.push_back(0);
  for (const auto& r : rings) {
    s.ring.insert(s.ring.end(), r.begin(), r.end());
    s.ringStart.push_back(static_cast<std::uint32_t>(s.ring.size()));
  }
  return s;
}

bool gripAt(const Sculpt& s, const Mesh& mesh, glm::vec3 origin, glm::vec3 dir, Grip& grip, float& t) {
  bool found = false;
  for (std::uint32_t tri = 0; 3 * tri + 2 < s.triangles.size(); ++tri) {
    glm::vec3 a = mesh.vertices[s.first + s.triangles[3 * tri]].pos;
    glm::vec3 b = mesh.vertices[s.first + s.triangles[3 * tri + 1]].pos;
    glm::vec3 c = mesh.vertices[s.first + s.triangles[3 * tri + 2]].pos;
    // Moller-Trumbore, as raycast() does.
    glm::vec3 e1  = b - a, e2 = c - a;
    glm::vec3 p   = glm::cross(dir, e2);
    float     det = glm::dot(e1, p);
    if (std::fabs(det) < 1e-12f) continue;
    float     inv = 1.0f / det;
    glm::vec3 o   = origin - a;
    float     w1  = glm::dot(o, p) * inv;
    if (w1 < 0.0f || w1 > 1.0f) continue;
    glm::vec3 q   = glm::cross(o, e1);
    float     w2  = glm::dot(dir, q) * inv;
    if (w2 < 0.0f || w1 + w2 > 1.0f) continue;
    float     d   = glm::dot(e2, q) * inv;
    if (d <= 0.0f || (found && d >= t)) continue;
    found         = true;
    t             = d;
    grip.triangle = tri;
    grip.weights  = glm::vec3(1.0f - w1 - w2, w1, w2);
  }
  return found;
}

glm::vec3 gripPoint(const Sculpt& s, const Mesh& mesh, const Grip& grip) {
  glm::vec3 p(0.0f);
  for (int k = 0; k < 3; ++k) p += grip.weights[k] * mesh.vertices[s.first + s.triangles[3 * grip.triangle + k]].pos;
  return p;
}

Grip gripOf(const Sculpt& s, const Mesh& mesh, std::uint32_t triangle, glm::vec3 point) {
  glm::vec3 a = mesh.vertices[s.first + s.triangles[3 * triangle]].pos;
  glm::vec3 b = mesh.vertices[s.first + s.triangles[3 * triangle + 1]].pos;
  glm::vec3 c = mesh.vertices[s.first + s.triangles[3 * triangle + 2]].pos;
  // Barycentric weights of the point projected onto the triangle's plane.
  glm::vec3 e1 = b - a, e2 = c - a, d = point - a;
  float     d11 = glm::dot(e1, e1), d12 = glm::dot(e1, e2), d22 = glm::dot(e2, e2);
  float     den = d11 * d22 - d12 * d12;
  Grip      grip{};
  grip.triangle = triangle;
  if (!(std::fabs(den) > 0.0f)) {
    grip.weights = glm::vec3(1.0f, 0.0f, 0.0f);
    return grip;
  }
  float w1 = (d22 * glm::dot(d, e1) - d12 * glm::dot(d, e2)) / den;
  float w2 = (d11 * glm::dot(d, e2) - d12 * glm::dot(d, e1)) / den;
  grip.weights = glm::vec3(1.0f - w1 - w2, w1, w2);
  return grip;
}

bool grab(Sculpt& s, Mesh& mesh, const Grip& grip, glm::vec3 delta, float eps, float maxStretch,
          const std::function<void()>& afterStep) {
  float len = glm::length(delta);
  if (!(len > 0.0f) || !(eps > 0.0f)) return true;
  int         left      = std::max(1, static_cast<int>(std::ceil(len / (MAX_STEP * eps))));  // full steps to go
  Vertex*     v         = mesh.vertices.data() + s.first;
  std::vector<glm::vec3> normal, after, saved(s.rest.size());
  std::vector<float>     stretch, stretchAfter;
  measure(s, v, normal, stretch);
  const float limit2 = maxStretch * maxStretch;
  glm::vec3 remaining = delta;
  float     scale     = 1.0f;  // of a full step: halved when a step goes over the limits
  bool      whole     = true;  // every step went the whole way
  while (left > 0) {
    for (std::uint32_t i = 0; i < s.rest.size(); ++i) saved[i] = v[i].pos;
    glm::vec3 at   = gripPoint(s, mesh, grip);
    glm::vec3 step = scale * remaining / static_cast<float>(left);
    kelvinlet(s, v, at, step, eps);
    if (afterStep) afterStep();
    // Kept only if no triangle turned over and none stretched past the limit further than
    // it already was (tension may have left one there).
    measure(s, v, after, stretchAfter);
    bool ok = true;
    for (std::size_t t = 0; ok && t < after.size(); ++t)
      ok = glm::dot(after[t], normal[t]) > 0.0f && (stretchAfter[t] <= limit2 || stretchAfter[t] <= stretch[t] + 1e-4f);
    if (!ok) {
      for (std::uint32_t i = 0; i < s.rest.size(); ++i) v[i].pos = saved[i];
      ++s.version;
      scale *= 0.5f;
      if (scale < 1.0f / static_cast<float>(1 << HALVINGS)) return false;  // at the limit: the pull stops here
      continue;
    }
    // Kept. A shortened step drops the rest of its way (the grip lags behind and the next
    // frame pulls again), so a step costs at most HALVINGS + 1 tries.
    s.shaped = true;
    normal.swap(after);
    stretch.swap(stretchAfter);
    remaining -= remaining / static_cast<float>(left);  // the full step's share, taken or dropped
    whole      = whole && scale >= 1.0f;
    scale      = 1.0f;
    --left;
  }
  return whole;
}

Contact pushOut(Sculpt& a, Mesh& mesh, const Sculpt& b, glm::vec3 bCentre, float bRadius, float gap, float soft) {
  Contact       out{};
  Vertex*       va   = mesh.vertices.data() + a.first;
  const Vertex* vb   = mesh.vertices.data() + b.first;
  std::vector<Near> near = nearSurface(a, va, b, vb, bCentre, bRadius, gap);
  if (near.empty()) return out;
  const Near* deepest = &near[0];
  for (const Near& k : near)
    if (k.d < deepest->d) deepest = &k;
  out.touching = true;
  out.vertex   = deepest->vertex;
  out.depth    = -deepest->d;
  // Softly: the deepest point is pushed out with a Kelvinlet of radius `soft`, so the ball
  // around it gives way smoothly, as a press on a soft ball would; what is still inside after
  // that (little) goes straight out.
  if (soft > 0.0f) {
    kelvinlet(a, va, va[deepest->vertex].pos, deepest->n * (gap - deepest->d), soft);
    near = nearSurface(a, va, b, vb, bCentre, bRadius, gap);
  }
  ++a.version;
  for (const Near& k : near) va[k.vertex].pos += k.n * ((gap - k.d) * a.freedom[k.vertex]);
  snapWelded(a, va);
  a.shaped = true;
  return out;
}

void liftNeck(Sculpt& s, Mesh& mesh) { offsetByNeck(s, mesh, -1.0f); }
void layNeck(Sculpt& s, Mesh& mesh) { offsetByNeck(s, mesh, 1.0f); }

namespace {

// How much of the ink bulge is calmed at each vertex around the neck (targets as neckSide
// finds them, over the vertices `active`): fully within calmIn of its middle (the weighted
// mean of where it holds), fading out by calmOut. The two balls' bulges would part and dent
// the join, light ink rising and dark sinking.
std::vector<float> calmAround(const Sculpt& s, const Vertex* v, const std::vector<glm::vec4>& target,
                              const std::vector<std::uint32_t>& active, const NeckShape& shape) {
  std::vector<float> calm(s.rest.size(), 0.0f);
  glm::vec3          centre(0.0f);
  float              weight = 0.0f;
  for (std::uint32_t i : active) {
    centre += target[i].w * v[i].pos;
    weight += target[i].w;
  }
  if (weight > 0.0f) {
    centre /= weight;
    for (std::uint32_t i = 0; i < s.rest.size(); ++i)
      if (s.weld[i] == i) calm[i] = 1.0f - smoothstep(shape.calmIn, shape.calmOut, glm::length(v[i].pos - centre));
  }
  return calm;
}

// One ball's side of the neck: the target offsets from its list of vertices near the other
// (Near), smoothed over the mesh, and its neck and pin eased `rate` of the way to them.
// Returns whether it has any neck.
bool neckSide(Sculpt& s, const Vertex* v, const std::vector<Near>& near, const NeckShape& shape, float rate) {
  std::size_t n = s.rest.size();
  if (s.neck.empty()) {
    s.neck.assign(n, glm::vec3(0.0f));
    s.pin.assign(n, 0.0f);
  }
  // The target: a vertex whose gap to the other is h rises by (h + overlap) / 2 * w,
  // w = 1 - smoothstep(plateau, reach, h): fully (the two overlap by `overlap`) where
  // h <= plateau, not at all past reach. The gap left, h s - overlap (1 - s), rises steadily
  // with h, so the two surfaces part smoothly, with no fold. It rises along its own normal,
  // as a meniscus does: the other's normals swing round fast at an arm's tip, and following
  // them crumpled this side.
  std::vector<glm::vec4> target(n, glm::vec4(0.0f));  // xyz offset, w its weight
  std::vector<std::uint8_t>  mark(n, 0);
  std::vector<std::uint32_t> active;
  for (const Near& k : near) {
    float w = (1.0f - smoothstep(shape.plateau, shape.reach, k.d)) * s.freedom[k.vertex];
    if (w <= 0.0f) continue;
    glm::vec3 up = glm::normalize(v[k.vertex].normal);
    if (glm::dot(up, -k.n) < 0.0f) continue;  // facing away from the other: not part of the neck
    target[k.vertex] = glm::vec4(up * (0.5f * (k.d + shape.overlap) * w), w);
    mark[k.vertex]   = 1;
    active.push_back(k.vertex);
  }
  // Smoothed: each pass takes in one more ring of neighbours and averages each vertex with
  // them (the nearest-vertex distances to a shaped ball are piecewise, and the plateau's edge
  // would otherwise show).
  std::vector<glm::vec4> next;
  for (int pass = 0; pass < shape.smoothing && !active.empty(); ++pass) {
    std::size_t count = active.size();
    for (std::size_t a = 0; a < count; ++a)
      for (std::uint32_t r = s.ringStart[active[a]]; r < s.ringStart[active[a] + 1]; ++r) {
        std::uint32_t j = s.ring[r];
        if (!mark[j] && s.freedom[j] > 0.0f) {
          mark[j] = 1;
          active.push_back(j);
        }
      }
    next.resize(active.size());
    for (std::size_t a = 0; a < active.size(); ++a) {
      std::uint32_t i = active[a], from = s.ringStart[i], to = s.ringStart[i + 1];
      glm::vec4     mean(0.0f);
      for (std::uint32_t r = from; r < to; ++r) mean += target[s.ring[r]];
      next[a] = to > from ? 0.5f * target[i] + 0.5f * mean / static_cast<float>(to - from) : target[i];
    }
    for (std::size_t a = 0; a < active.size(); ++a) target[active[a]] = next[a] * s.freedom[active[a]];
  }
  std::vector<float> calm = calmAround(s, v, target, active, shape);
  if (s.calm.empty()) s.calm.assign(n, 0.0f);
  // Eased towards the target; what has all but gone is gone exactly.
  bool any = false;
  for (std::uint32_t i = 0; i < n; ++i) {
    if (s.weld[i] != i) continue;
    glm::vec3 t(target[i]);
    s.neck[i] += rate * (t - s.neck[i]);
    s.pin[i]  += rate * (target[i].w - s.pin[i]);
    s.calm[i] += rate * (calm[i] - s.calm[i]);
    if (target[i].w == 0.0f && calm[i] == 0.0f && glm::dot(s.neck[i], s.neck[i]) < 1e-12f && s.calm[i] < 1e-4f) {
      s.neck[i] = glm::vec3(0.0f);
      s.pin[i]  = 0.0f;
      s.calm[i] = 0.0f;
    }
    any = any || s.pin[i] > 0.0f || s.calm[i] > 0.0f || s.neck[i] != glm::vec3(0.0f);
  }
  for (std::uint32_t i = 0; i < n; ++i)
    if (s.weld[i] != i) {
      s.neck[i] = s.neck[s.weld[i]];
      s.pin[i]  = s.pin[s.weld[i]];
      s.calm[i] = s.calm[s.weld[i]];
    }
  if (any) s.shaped = true;
  return any;
}

}  // namespace

float updateNeck(Sculpt& a, Sculpt& b, Mesh& mesh, glm::vec3 aCentre, glm::vec3 bCentre, float radius, bool on,
                 const NeckShape& shape, float rate, bool* changed) {
  Vertex*           va    = mesh.vertices.data() + a.first;
  Vertex*           vb    = mesh.vertices.data() + b.first;
  float             reach = std::min(shape.reach, NEAR_MAX);
  std::vector<Near> nearA = nearSurface(a, va, b, vb, bCentre, radius, reach);
  float             gap   = 1e30f;
  for (const Near& k : nearA) gap = std::min(gap, k.d);
  std::vector<Near> nearB;
  if (on) nearB = nearSurface(b, vb, a, va, aCentre, radius, reach);
  else nearA.clear();
  bool hadA = !a.neck.empty() && a.shaped, hadB = !b.neck.empty() && b.shaped;
  bool anyA = (on || hadA) && neckSide(a, va, nearA, shape, rate);
  bool anyB = (on || hadB) && neckSide(b, vb, nearB, shape, rate);
  if (changed) *changed = anyA || anyB || hadA || hadB;
  return gap;
}

std::uint32_t nearestVertex(const Sculpt& b, const Mesh& mesh, glm::vec3 point) {
  std::uint32_t best = 0;
  float         dist = 1e30f;
  for (std::uint32_t i = 0; i < b.rest.size(); ++i) {
    glm::vec3 d  = mesh.vertices[b.first + i].pos - point;
    float     dd = glm::dot(d, d);
    if (dd < dist) {
      dist = dd;
      best = i;
    }
  }
  return best;
}

void tension(Sculpt& s, Mesh& mesh, float rate) {
  if (!s.shaped) return;
  ++s.version;
  rate = std::clamp(rate, 0.0f, 1.0f);
  Vertex*                v = mesh.vertices.data() + s.first;
  std::vector<glm::vec3> offset(s.rest.size());
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) offset[i] = v[i].pos - s.rest[i].pos;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) {
    std::uint32_t from = s.ringStart[i], to = s.ringStart[i + 1];
    if (s.weld[i] != i || from == to) continue;
    glm::vec3 mean(0.0f);
    for (std::uint32_t j = from; j < to; ++j) mean += offset[s.ring[j]];
    mean /= static_cast<float>(to - from);
    float hold = s.pin.empty() ? 0.0f : s.pin[i];  // the neck holds its part (updateNeck)
    v[i].pos = s.rest[i].pos + offset[i] + rate * s.freedom[i] * (1.0f - hold) * (mean - offset[i]);
  }
  snapWelded(s, v);
  roundIfClose(s, mesh);
}

void settle(Sculpt& s, Mesh& mesh, float keep) {
  if (!s.shaped) return;
  ++s.version;
  keep      = std::clamp(keep, 0.0f, 1.0f);
  Vertex* v = mesh.vertices.data() + s.first;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) v[i].pos = s.rest[i].pos + keep * (v[i].pos - s.rest[i].pos);
  snapWelded(s, v);
  roundIfClose(s, mesh);
}

void refreshFrame(Sculpt& s, Mesh& mesh) {
  Vertex* v = mesh.vertices.data() + s.first;
  if (!s.shaped) {
    std::copy(s.rest.begin(), s.rest.end(), v);
    return;
  }
  std::vector<glm::vec3> normal(s.rest.size(), glm::vec3(0.0f)), tangent(s.rest.size(), glm::vec3(0.0f));
  for (std::size_t t = 0; t + 2 < s.triangles.size(); t += 3) {
    std::uint32_t i0 = s.triangles[t], i1 = s.triangles[t + 1], i2 = s.triangles[t + 2];
    glm::vec3     e1 = v[i1].pos - v[i0].pos, e2 = v[i2].pos - v[i0].pos;
    glm::vec3     n  = s.orient * glm::cross(e1, e2);  // area weighted
    normal[s.weld[i0]] += n;
    normal[s.weld[i1]] += n;
    normal[s.weld[i2]] += n;
    // Tangent along u: the edge vectors solved against their uv steps.
    glm::vec2 d1 = v[i1].uv - v[i0].uv, d2 = v[i2].uv - v[i0].uv;
    float     det = d1.x * d2.y - d2.x * d1.y;
    if (std::fabs(det) < 1e-12f) continue;
    glm::vec3 tu = (e1 * d2.y - e2 * d1.y) / det;
    tangent[i0] += tu;
    tangent[i1] += tu;
    tangent[i2] += tu;
  }
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) {
    glm::vec3 n = normal[s.weld[i]];
    n           = glm::dot(n, n) > 0.0f ? glm::normalize(n) : s.rest[i].normal;
    glm::vec3 t = tangent[i] - n * glm::dot(n, tangent[i]);
    if (!(glm::dot(t, t) > 1e-20f)) t = glm::vec3(s.rest[i].tangent) - n * glm::dot(n, glm::vec3(s.rest[i].tangent));
    v[i].normal  = n;
    // tangent.w: how much of the ink bulge the vertex takes (room.vert); none in the neck,
    // where the two balls' bulges would part the join.
    v[i].tangent = glm::vec4(glm::normalize(t), s.calm.empty() ? s.rest[i].tangent.w : 1.0f - s.calm[i]);
  }
}

float maxOffset(const Sculpt& s, const Mesh& mesh) {
  float most = 0.0f;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i)
    most = std::max(most, glm::length(mesh.vertices[s.first + i].pos - s.rest[i].pos));
  return most;
}
