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
constexpr float BLEND_MARGIN = 0.04f;   // metres past blendAcross's width its tray points are still found
constexpr float BLEND_PATCH  = 0.025f;  // metres: about the vertex spacing (32 segments a face)
constexpr float FILLET_TAPER = 0.05f;  // metres from the neck's axis the fillet's push takes to reach its full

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
  // The neck's axis, for the fillet: through the middle of the part that meets the other, the
  // mean way to it there.
  glm::vec3 axis(0.0f), middle(0.0f);
  float     meets = 0.0f;
  for (const Near& k : near)
    if (k.d < shape.plateau) {
      axis   -= k.n;
      middle += v[k.vertex].pos;
      meets  += 1.0f;
    }
  axis = glm::dot(axis, axis) > 1e-12f ? glm::normalize(axis) : glm::vec3(0.0f);
  if (meets > 0.0f) middle /= meets;
  for (const Near& k : near) {
    float w = (1.0f - smoothstep(shape.plateau, shape.reach, k.d)) * s.freedom[k.vertex];
    if (w <= 0.0f) continue;
    glm::vec3 up = glm::normalize(v[k.vertex].normal);
    // Facing away from the other: not part of the neck. It fades out as the surface turns
    // away (cut off there, the fillet left a ridge along the line), judged by the round
    // ball's normal: the shape's own is turned by the fillet, which then cut itself back.
    w *= smoothstep(-0.15f, 0.25f, glm::dot(s.rest[k.vertex].normal, -k.n));
    if (w <= 0.0f) continue;
    glm::vec3 offset = up * (0.5f * (k.d + shape.overlap) * w * shape.pull);
    // The fillet: out from the neck's axis, square in what's left of the gap.
    float left = 1.0f - std::clamp((k.d - shape.plateau) / std::max(shape.filletGap - shape.plateau, 1e-4f), 0.0f, 1.0f);
    if (shape.fillet > 0.0f && left > 0.0f && meets > 0.0f) {
      // Out from the axis; less near it, so the middle of the join, hidden inside, doesn't tear.
      glm::vec3 out = v[k.vertex].pos - middle;
      out          -= glm::dot(out, axis) * axis;
      float     r   = glm::length(out);
      if (r > 1e-6f)
        offset += out / r * (shape.fillet * shape.pull * left * left * std::min(r / FILLET_TAPER, 1.0f) * s.freedom[k.vertex]);
    }
    target[k.vertex] = glm::vec4(offset, w);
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

std::vector<std::uint32_t> neckRim(const Sculpt& a, const Mesh& mesh, const Sculpt& b, glm::vec3 bCentre, float bRadius,
                                   float band) {
  const Vertex*      va   = mesh.vertices.data() + a.first;
  const Vertex*      vb   = mesh.vertices.data() + b.first;
  std::vector<Near>  near = nearSurface(a, va, b, vb, bCentre, bRadius, std::min(band, NEAR_MAX));
  std::vector<float> gap(a.rest.size(), 1e30f);
  for (const Near& k : near) gap[k.vertex] = k.d;
  std::vector<std::uint32_t> rim;
  for (const Near& k : near) {
    if (k.d < 0.0f) continue;
    for (std::uint32_t r = a.ringStart[k.vertex]; r < a.ringStart[k.vertex + 1]; ++r)
      if (gap[a.ring[r]] < 0.0f) {
        rim.push_back(k.vertex);
        break;
      }
  }
  return rim;
}

std::vector<SurfacePoint> surfaceWalk(const Sculpt& s, const Mesh& mesh, std::uint32_t start, glm::vec3 heading,
                                      float step, int steps) {
  // Each point is found by a ray down the last normal onto the ball, from a little above it.
  // It starts on the vertex itself: projected, a point at a join (where the normal is unsure)
  // could come down on the far side of the ball, and the first point has none before it to
  // be checked against.
  const float               lift = 2.0f * step;
  const Vertex&             v0   = mesh.vertices[s.first + start];
  std::vector<SurfacePoint> out{ SurfacePoint{ v0.pos, v0.uv } };
  glm::vec3                 n = glm::normalize(v0.normal);
  glm::vec3                 d = heading - n * glm::dot(heading, n);
  if (!(glm::dot(d, d) > 1e-12f)) return out;
  glm::vec3 q = v0.pos + step * glm::normalize(d);
  for (int k = 1; k <= steps; ++k) {
    Grip  grip{};
    float t = 0.0f;
    if (!gripAt(s, mesh, q + lift * n, -n, grip, t)) break;
    SurfacePoint p{};
    p.at = q + (lift - t) * n;
    glm::vec3 normal(0.0f);
    for (int i = 0; i < 3; ++i) {
      const Vertex& v = mesh.vertices[s.first + s.triangles[3 * grip.triangle + i]];
      p.uv   += grip.weights[i] * v.uv;
      normal += grip.weights[i] * v.normal;
    }
    // Further than a step or two: the ray came down on another part of the ball (an arm).
    if (glm::length(p.at - out.back().at) > 3.0f * step) break;
    out.push_back(p);
    if (glm::dot(normal, normal) > 1e-12f) n = glm::normalize(normal);
    d = heading - n * glm::dot(heading, n);
    if (!(glm::dot(d, d) > 1e-12f)) break;
    q = p.at + step * glm::normalize(d);
  }
  return out;
}

void blendAcross(const Sculpt& a, const Mesh& mesh, const Sculpt& b, float width, float strength, float bSurface,
                 float shade, std::vector<JoinBlend>& out) {
  out.assign(a.rest.size(), JoinBlend{ glm::vec4(0.0f, 0.0f, 0.0f, bSurface), glm::vec4(0.0f) });
  if (!b.shaped || !(strength > 0.0f)) return;
  const Vertex* va = mesh.vertices.data() + a.first;
  const Vertex* vb = mesh.vertices.data() + b.first;
  if (b.grid.version != b.version) buildGrid(b, vb);
  // The tray point is found a little past where the blend ends, so a triangle that has any
  // of it has its tray point at every corner.
  float     range = std::min(width + BLEND_MARGIN, NEAR_MAX);
  glm::vec3 lo    = b.grid.lo - glm::vec3(range + NEAR_CELL);  // b's bounds, padded: a's vertices outside can't be near
  glm::vec3 hi    = b.grid.hi + glm::vec3(range + NEAR_CELL);
  for (std::uint32_t i = 0; i < a.rest.size(); ++i) {
    if (a.weld[i] != i) continue;
    if (!glm::all(glm::greaterThanEqual(va[i].pos, lo)) || !glm::all(glm::lessThanEqual(va[i].pos, hi))) continue;
    std::int64_t j = nearestInGrid(b, vb, va[i].pos, range);
    if (j < 0) continue;
    const Vertex& q = vb[j];
    glm::vec3     n = glm::normalize(q.normal);
    glm::vec3     t = glm::vec3(q.tangent) - n * glm::dot(n, glm::vec3(q.tangent));
    if (!(glm::dot(t, t) > 1e-12f)) continue;
    t                 = glm::normalize(t);
    glm::vec3 along_v = -glm::cross(n, t);  // as room.vert: down the face
    glm::vec3 d       = va[i].pos - q.pos;
    if (glm::length(d) > range) continue;
    glm::vec2 uv      = q.uv + glm::vec2(glm::dot(d, t), glm::dot(d, along_v));
    // How far from b's surface: across it where the point is over the vertex's own patch,
    // else straight to the vertex.
    float h       = glm::dot(d, n);
    float lateral = glm::length(d - h * n);
    float dist    = lateral < BLEND_PATCH ? std::fabs(h) : glm::length(d);
    float w = 0.5f * strength * (1.0f - smoothstep(0.0f, width, dist));
    out[i]  = JoinBlend{ glm::vec4(uv, w, bSurface), glm::vec4(n, shade * w) };
  }
  for (std::uint32_t i = 0; i < a.rest.size(); ++i)
    if (a.weld[i] != i) out[i] = out[a.weld[i]];
}

namespace {

constexpr float BRIDGE_CELL    = 0.006f;  // metres: the height maps' cells
constexpr float BRIDGE_DEPTH   = 0.3f;    // metres either side of the middle a surface is looked for
constexpr float BRIDGE_JUMP    = 0.02f;   // metres: a rim search stops where a height jumps this much in a step (onto another part of the ball)

// One ball's surface facing the other as heights along the axis over the plane across it:
// per cell, key = side * height of the nearest surface to the other (a: side +1, the
// highest; b: -1, the lowest) and its triangle.
struct HeightMap {
  int                       n    = 0;
  float                     half = 0.0f;  // metres: it spans [-half, half] both ways
  std::vector<float>        key;
  std::vector<std::int32_t> tri;
};

struct Across {
  glm::vec3 middle, e1, e2, axis;
  glm::vec3 local(glm::vec3 p) const {
    glm::vec3 d = p - middle;
    return glm::vec3(glm::dot(d, e1), glm::dot(d, e2), glm::dot(d, axis));
  }
};

int cellAt(const HeightMap& m, float x, float y) {
  int i = static_cast<int>(std::floor((x + m.half) / BRIDGE_CELL));
  int j = static_cast<int>(std::floor((y + m.half) / BRIDGE_CELL));
  if (i < 0 || j < 0 || i >= m.n || j >= m.n) return -1;
  return j * m.n + i;
}

// Barycentric weights of (x, y) in the triangle's projection; false if it is degenerate.
bool weights2(const glm::vec3 p[3], float x, float y, glm::vec3& w) {
  float den = (p[1].y - p[2].y) * (p[0].x - p[2].x) + (p[2].x - p[1].x) * (p[0].y - p[2].y);
  if (!(std::fabs(den) > 1e-12f)) return false;
  w.x = ((p[1].y - p[2].y) * (x - p[2].x) + (p[2].x - p[1].x) * (y - p[2].y)) / den;
  w.y = ((p[2].y - p[0].y) * (x - p[2].x) + (p[0].x - p[2].x) * (y - p[2].y)) / den;
  w.z = 1.0f - w.x - w.y;
  return true;
}

void triangleLocal(const Sculpt& s, const Vertex* v, const Across& f, std::int32_t t, glm::vec3 p[3]) {
  for (int k = 0; k < 3; ++k) p[k] = f.local(v[s.triangles[3 * t + k]].pos);
}

void heightMap(const Sculpt& s, const Vertex* v, const Across& f, float side, float reach, HeightMap& m) {
  m.half = reach + 2.0f * BRIDGE_CELL;
  m.n    = static_cast<int>(std::ceil(2.0f * m.half / BRIDGE_CELL));
  m.key.assign(static_cast<std::size_t>(m.n) * m.n, -1e30f);
  m.tri.assign(static_cast<std::size_t>(m.n) * m.n, -1);
  for (std::int32_t t = 0; 3 * t + 2 < static_cast<std::int32_t>(s.triangles.size()); ++t) {
    glm::vec3 p[3];
    triangleLocal(s, v, f, t, p);
    float lo = std::min({ p[0].z, p[1].z, p[2].z }) * side, hi = std::max({ p[0].z, p[1].z, p[2].z }) * side;
    if (side < 0.0f) std::swap(lo, hi);
    if (hi < -BRIDGE_DEPTH || lo > BRIDGE_DEPTH) continue;
    // Facing the other ball only.
    glm::vec3 a = v[s.triangles[3 * t]].pos, b = v[s.triangles[3 * t + 1]].pos, c = v[s.triangles[3 * t + 2]].pos;
    if (!(side * glm::dot(s.orient * glm::cross(b - a, c - a), f.axis) > 0.0f)) continue;
    float x0 = std::min({ p[0].x, p[1].x, p[2].x }), x1 = std::max({ p[0].x, p[1].x, p[2].x });
    float y0 = std::min({ p[0].y, p[1].y, p[2].y }), y1 = std::max({ p[0].y, p[1].y, p[2].y });
    if (x1 < -m.half || x0 > m.half || y1 < -m.half || y0 > m.half) continue;
    int i0 = std::max(0, static_cast<int>(std::floor((x0 + m.half) / BRIDGE_CELL - 0.5f)));
    int i1 = std::min(m.n - 1, static_cast<int>(std::ceil((x1 + m.half) / BRIDGE_CELL - 0.5f)));
    int j0 = std::max(0, static_cast<int>(std::floor((y0 + m.half) / BRIDGE_CELL - 0.5f)));
    int j1 = std::min(m.n - 1, static_cast<int>(std::ceil((y1 + m.half) / BRIDGE_CELL - 0.5f)));
    for (int j = j0; j <= j1; ++j)
      for (int i = i0; i <= i1; ++i) {
        float     x = (static_cast<float>(i) + 0.5f) * BRIDGE_CELL - m.half;
        float     y = (static_cast<float>(j) + 0.5f) * BRIDGE_CELL - m.half;
        glm::vec3 w;
        if (!weights2(p, x, y, w) || w.x < -1e-5f || w.y < -1e-5f || w.z < -1e-5f) continue;
        float key = side * (w.x * p[0].z + w.y * p[1].z + w.z * p[2].z);
        std::size_t c2 = static_cast<std::size_t>(j) * m.n + i;
        if (key > m.key[c2]) {
          m.key[c2] = key;
          m.tri[c2] = t;
        }
      }
  }
}

// Where the ball's surface facing the other is over (x, y), exactly: the nearest of the
// triangles of the cells around. False if none covers it.
bool surfaceAt(const Sculpt& s, const Vertex* v, const Across& f, const HeightMap& m, float side, float x, float y,
               std::int32_t& tri, glm::vec3& w) {
  int c = cellAt(m, x, y);
  if (c < 0) return false;
  int   ci = c % m.n, cj = c / m.n;
  float best = -1e30f;
  bool  found = false;
  for (int dj = -1; dj <= 1; ++dj)
    for (int di = -1; di <= 1; ++di) {
      int i = ci + di, j = cj + dj;
      if (i < 0 || j < 0 || i >= m.n || j >= m.n) continue;
      std::int32_t t = m.tri[static_cast<std::size_t>(j) * m.n + i];
      if (t < 0) continue;
      glm::vec3 p[3], q;
      triangleLocal(s, v, f, t, p);
      if (!weights2(p, x, y, q) || q.x < -1e-4f || q.y < -1e-4f || q.z < -1e-4f) continue;
      float key = side * (q.x * p[0].z + q.y * p[1].z + q.z * p[2].z);
      if (key > best) {
        best  = key;
        tri   = t;
        w     = glm::clamp(q, 0.0f, 1.0f) / std::max(q.x + q.y + q.z, 1e-6f);
        found = true;
      }
    }
  return found;
}

// A bridge end: the point, its frame, tray point and cross-fade, all interpolated in the
// triangle; dir: the way into the bridge, and uvDir the tray step a metre along it takes.
struct End {
  glm::vec3     at, normal, dir;
  glm::vec4     tangent;
  glm::vec2     uv, uvDir;
  JoinBlend     blend{};
  bool          blended = false;  // all three corners have a cross-fade
  std::uint32_t vertex  = 0;
};

End endAt(const Sculpt& s, const Vertex* v, const JoinBlend* blend, std::int32_t t, glm::vec3 w) {
  End           e{};
  std::uint32_t i[3] = { s.triangles[3 * t], s.triangles[3 * t + 1], s.triangles[3 * t + 2] };
  e.at      = w.x * v[i[0]].pos + w.y * v[i[1]].pos + w.z * v[i[2]].pos;
  e.normal  = glm::normalize(w.x * v[i[0]].normal + w.y * v[i[1]].normal + w.z * v[i[2]].normal);
  e.tangent = w.x * v[i[0]].tangent + w.y * v[i[1]].tangent + w.z * v[i[2]].tangent;
  e.uv      = w.x * v[i[0]].uv + w.y * v[i[1]].uv + w.z * v[i[2]].uv;
  e.vertex  = w.x >= w.y && w.x >= w.z ? i[0] : (w.y >= w.z ? i[1] : i[2]);
  if (blend) {
    e.blended = blend[i[0]].at.z > 0.0f && blend[i[1]].at.z > 0.0f && blend[i[2]].at.z > 0.0f;
    e.blend.at     = w.x * blend[i[0]].at + w.y * blend[i[1]].at + w.z * blend[i[2]].at;
    e.blend.normal = w.x * blend[i[0]].normal + w.y * blend[i[1]].normal + w.z * blend[i[2]].normal;
    e.blend.at.w   = blend[i[0]].at.w;
  }
  return e;
}

// The tray step a metre along d takes in triangle t (its own affine uv map, least squares).
glm::vec2 uvAlong(const Sculpt& s, const Vertex* v, std::int32_t t, glm::vec3 d) {
  const Vertex& a  = v[s.triangles[3 * t]];
  const Vertex& b  = v[s.triangles[3 * t + 1]];
  const Vertex& c  = v[s.triangles[3 * t + 2]];
  glm::vec3     e1 = b.pos - a.pos, e2 = c.pos - a.pos;
  float         g11 = glm::dot(e1, e1), g12 = glm::dot(e1, e2), g22 = glm::dot(e2, e2);
  float         det = g11 * g22 - g12 * g12;
  if (!(std::fabs(det) > 1e-14f)) return glm::vec2(0.0f);
  float r1 = glm::dot(e1, d), r2 = glm::dot(e2, d);
  float al = (g22 * r1 - g12 * r2) / det, be = (g11 * r2 - g12 * r1) / det;
  return al * (b.uv - a.uv) + be * (c.uv - a.uv);
}

}  // namespace

std::vector<std::uint32_t> bridgeIndices() {
  std::vector<std::uint32_t> out;
  const std::uint32_t        N = BRIDGE_SEGMENTS;
  for (std::uint32_t h = 0; h < 2; ++h)
    for (std::uint32_t j = 0; j < BRIDGE_RINGS; ++j)
      for (std::uint32_t i = 0; i < N; ++i) {
        std::uint32_t base = h * BRIDGE_HALF;
        std::uint32_t v00 = base + j * N + i, v01 = base + j * N + (i + 1) % N;
        std::uint32_t v10 = v00 + N, v11 = v01 + N;
        out.insert(out.end(), { v00, v10, v11, v00, v11, v01 });
      }
  return out;
}

bool makeBridge(const Sculpt& a, const Sculpt& b, const Mesh& mesh, const JoinBlend* blendA, const JoinBlend* blendB,
                float aSurface, float bSurface, const BridgeShape& shape, Bridge& out) {
  out.ok = false;
  const Vertex* va = mesh.vertices.data() + a.first;
  const Vertex* vb = mesh.vertices.data() + b.first;
  if (b.grid.version != b.version) buildGrid(b, vb);
  // The nearest pair of vertices; the axis is the way their normals face each other.
  glm::vec3     lo = b.grid.lo - glm::vec3(NEAR_MAX + NEAR_CELL), hi = b.grid.hi + glm::vec3(NEAR_MAX + NEAR_CELL);
  float         nearest = 1e30f;
  std::uint32_t ia      = 0;
  std::int64_t  jb      = -1;
  for (std::uint32_t i = 0; i < a.rest.size(); ++i) {
    if (a.weld[i] != i) continue;
    glm::vec3 p = va[i].pos;
    if (!glm::all(glm::greaterThanEqual(p, lo)) || !glm::all(glm::lessThanEqual(p, hi))) continue;
    std::int64_t j = nearestInGrid(b, vb, p, NEAR_MAX);
    if (j < 0) continue;
    float d = glm::length(p - vb[j].pos);
    if (d < nearest) {
      nearest = d;
      ia      = i;
      jb      = j;
    }
  }
  if (jb < 0) return false;
  glm::vec3 axis = va[ia].normal - vb[jb].normal;
  if (!(glm::dot(axis, axis) > 1e-8f)) axis = vb[jb].pos - va[ia].pos;
  if (!(glm::dot(axis, axis) > 1e-12f)) return false;
  Across f{};
  f.axis   = glm::normalize(axis);
  f.middle = 0.5f * (va[ia].pos + vb[jb].pos);
  f.e1     = glm::normalize(glm::cross(f.axis, std::fabs(f.axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
  f.e2     = glm::cross(f.axis, f.e1);
  HeightMap ma, mb;
  heightMap(a, va, f, 1.0f, shape.reach, ma);
  heightMap(b, vb, f, -1.0f, shape.reach, mb);
  // The narrowest gap over the maps (b's height less a's).
  float g0 = 1e30f;
  for (std::size_t c = 0; c < ma.key.size(); ++c)
    if (ma.tri[c] >= 0 && mb.tri[c] >= 0) g0 = std::min(g0, -mb.key[c] - ma.key[c]);
  if (!(g0 < 1e29f)) return false;
  // Each angle's rims: a rolling-ball fillet. In the half-plane of the axis and the angle's
  // way out from it, the two surfaces are profiles (heights over the distance out); a circle
  // of radius rho that touches both sits in the wedge between them, and the bridge runs round
  // its arc from where it touches a to where it touches b. Its centre is where the profiles,
  // each offset by rho into the gap, cross, the first crossing out from the axis. Between two
  // round balls that is a neck all round; from an arm's tip to a ball's side it flares out
  // onto the ball, as a meniscus does. Pulled further apart than the circle spans, it is
  // widened to span the gap.
  const std::uint32_t N   = BRIDGE_SEGMENTS;
  float               rho = std::max(shape.radius, 0.55f * g0);
  std::vector<float>  rimA(N, -1.0f), rimB(N, -1.0f);
  int                 steps = static_cast<int>(shape.reach / BRIDGE_CELL);
  std::vector<float>  za, zb;
  std::vector<glm::vec2> oa, ob;  // the offset profiles, (out, height)
  for (std::uint32_t i = 0; i < N; ++i) {
    float th = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
    float cx = std::cos(th), cy = std::sin(th);
    za.clear();
    zb.clear();
    for (int k = 0; k <= steps; ++k) {
      float r = static_cast<float>(k) * BRIDGE_CELL;
      int   c = cellAt(ma, r * cx, r * cy);
      if (c < 0 || ma.tri[c] < 0 || mb.tri[c] < 0) break;
      float ha = ma.key[c], hb = -mb.key[c];
      if (k > 0 && (std::fabs(ha - za.back()) > BRIDGE_JUMP || std::fabs(hb - zb.back()) > BRIDGE_JUMP)) break;
      za.push_back(ha);
      zb.push_back(hb);
    }
    int n = static_cast<int>(za.size());
    if (n < 4) continue;
    oa.assign(n, glm::vec2(0.0f));
    ob.assign(n, glm::vec2(0.0f));
    for (int k = 0; k < n; ++k) {
      int       k0 = std::max(k - 1, 0), k1 = std::min(k + 1, n - 1);
      float     dr = static_cast<float>(k1 - k0) * BRIDGE_CELL;
      glm::vec2 na = glm::normalize(glm::vec2(-(za[k1] - za[k0]), dr));  // out of a, into the gap
      glm::vec2 nb = glm::normalize(glm::vec2(zb[k1] - zb[k0], -dr));     // out of b, into the gap
      float     r  = static_cast<float>(k) * BRIDGE_CELL;
      oa[k]        = glm::vec2(r, za[k]) + rho * na;
      ob[k]        = glm::vec2(r, zb[k]) + rho * nb;
    }
    // The first crossing of the offset profiles out from the axis.
    float best = 1e30f, ta = 0.0f, tb = 0.0f;
    int   ka = -1, kb = -1;
    // An offset moves a point at most rho out or in, so only segments that many cells apart
    // (both ways, and one more) can cross.
    int window = static_cast<int>(std::ceil(2.0f * rho / BRIDGE_CELL)) + 2;
    for (int p = 0; p + 1 < n; ++p) {
      if (oa[p].x - rho > best) break;  // further out than the crossing found, for good
      for (int q = std::max(0, p - window); q + 1 < n && q <= p + window; ++q) {
        glm::vec2 d1 = oa[p + 1] - oa[p], d2 = ob[q + 1] - ob[q], w = ob[q] - oa[p];
        float     den = d1.x * d2.y - d1.y * d2.x;
        if (std::fabs(den) < 1e-12f) continue;
        float u = (w.x * d2.y - w.y * d2.x) / den, v = (w.x * d1.y - w.y * d1.x) / den;
        if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) continue;
        float r = oa[p].x + u * d1.x;
        if (r < best) {
          best = r;
          ka   = p;
          ta   = u;
          kb   = q;
          tb   = v;
        }
      }
    }
    if (ka < 0) continue;
    rimA[i] = (static_cast<float>(ka) + ta) * BRIDGE_CELL;  // where the circle touches each
    rimB[i] = (static_cast<float>(kb) + tb) * BRIDGE_CELL;
  }
  // Angles with no fillet (a profile cut short) take their neighbours'; none at all, no bridge.
  for (std::vector<float>* rim : { &rimA, &rimB }) {
    std::vector<float>& r = *rim;
    if (std::all_of(r.begin(), r.end(), [](float x) { return x < 0.0f; })) return false;
    for (int pass = 0; pass < static_cast<int>(N); ++pass) {
      bool missing = false;
      for (std::uint32_t i = 0; i < N; ++i)
        if (r[i] < 0.0f) {
          float l = r[(i + N - 1) % N], h = r[(i + 1) % N];
          if (l >= 0.0f || h >= 0.0f) r[i] = l >= 0.0f && h >= 0.0f ? 0.5f * (l + h) : std::max(l, h);
          else missing = true;
        }
      if (!missing) break;
    }
    // Smoothed round the axis, so each rim is a smooth curve on its ball.
    for (int pass = 0; pass < 4; ++pass) {
      std::vector<float> next(N);
      for (std::uint32_t i = 0; i < N; ++i) next[i] = 0.25f * r[(i + N - 1) % N] + 0.5f * r[i] + 0.25f * r[(i + 1) % N];
      r = next;
    }
  }
  // The ends, exactly on the balls (pulled in a cell at a time where the smoothing put one
  // off a surface).
  std::vector<End> ea(N), eb(N);
  for (std::uint32_t i = 0; i < N; ++i) {
    float     th  = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
    float     cx  = std::cos(th), cy = std::sin(th);
    glm::vec3 out = cx * f.e1 + cy * f.e2;
    // The way the curve runs (from a to b) at each end: along the surface, in the plane of
    // the axis and `out`. The arc runs in from a's rim and out to b's: of the surface's two
    // ways in that plane, a's end takes the one that goes in (or, level, towards b) and b's
    // the one that goes out (or on away from a). Taken as the axis projected onto the
    // surface, it flipped where a surface faces the axis square on.
    auto runs = [&](glm::vec3 n, float inward) {
      glm::vec2 np(glm::dot(n, out), glm::dot(n, f.axis));  // (out, axis)
      np        = glm::dot(np, np) > 1e-12f ? glm::normalize(np) : glm::vec2(0.0f, 1.0f);
      glm::vec2 t(-np.y, np.x);  // one of the two
      if (inward * t.x + 1e-3f * t.y < 0.0f) t = -t;
      return glm::normalize(t.x * out + t.y * f.axis);
    };
    for (int side = 0; side < 2; ++side) {
      const Sculpt&    s    = side == 0 ? a : b;
      const Vertex*    v    = side == 0 ? va : vb;
      const HeightMap& m    = side == 0 ? ma : mb;
      float            sign = side == 0 ? 1.0f : -1.0f;
      End&             e    = side == 0 ? ea[i] : eb[i];
      bool             found = false;
      for (float r = (side == 0 ? rimA : rimB)[i]; r >= 0.0f && !found; r -= BRIDGE_CELL) {
        std::int32_t t = -1;
        glm::vec3    w;
        if (!surfaceAt(s, v, f, m, sign, r * cx, r * cy, t, w)) continue;
        e       = endAt(s, v, side == 0 ? blendA : blendB, t, w);
        e.dir   = runs(e.normal, side == 0 ? -1.0f : 1.0f);
        e.uvDir = uvAlong(s, v, t, side == 0 ? e.dir : -e.dir);
        found   = true;
      }
      if (!found) return false;
    }
  }
  // The curves, at 2 * BRIDGE_RINGS + 1 points from a's rim (t = 0) to b's (t = 1).
  const std::uint32_t    K = 2 * BRIDGE_RINGS + 1;
  std::vector<glm::vec3> pos(N * K), normal(N * K);
  std::vector<float>     along(N * K);  // metres from a's rim along the curve
  std::vector<float>     total(N);
  for (std::uint32_t i = 0; i < N; ++i) {
    // A circular arc's Hermite tangents: the chord over cos^2 of a quarter of the turn.
    glm::vec3 pa = ea[i].at, pb = eb[i].at;
    float     turn = std::acos(std::clamp(glm::dot(ea[i].dir, eb[i].dir), -1.0f, 1.0f));
    float     L    = glm::length(pb - pa) / std::max(std::pow(std::cos(0.25f * turn), 2.0f), 0.25f);
    for (std::uint32_t k = 0; k < K; ++k) {
      float     t   = static_cast<float>(k) / static_cast<float>(K - 1);
      float     t2  = t * t, t3 = t2 * t;
      glm::vec3 p   = (2 * t3 - 3 * t2 + 1) * pa + (t3 - 2 * t2 + t) * L * ea[i].dir + (-2 * t3 + 3 * t2) * pb +
                    (t3 - t2) * L * eb[i].dir;
      glm::vec3 q   = p - f.middle;
      float     ax  = glm::dot(q, f.axis);
      p             = f.middle + ax * f.axis + (q - ax * f.axis) * (1.0f - shape.pinch * std::sin(3.14159265f * t));
      pos[i * K + k] = p;
      along[i * K + k] = k == 0 ? 0.0f : along[i * K + k - 1] + glm::length(p - pos[i * K + k - 1]);
    }
    total[i] = along[i * K + K - 1];
  }
  for (std::uint32_t i = 0; i < N; ++i)
    for (std::uint32_t k = 0; k < K; ++k) {
      glm::vec3 n;
      if (k == 0) n = ea[i].normal;
      else if (k == K - 1) n = eb[i].normal;
      else {
        glm::vec3 round = pos[((i + 1) % N) * K + k] - pos[((i + N - 1) % N) * K + k];
        glm::vec3 run   = pos[i * K + k + 1] - pos[i * K + k - 1];
        n               = glm::cross(run, round);
        glm::vec3 q     = pos[i * K + k] - f.middle;
        glm::vec3 out   = q - glm::dot(q, f.axis) * f.axis;  // away from the axis
        if (glm::dot(n, out) < 0.0f) n = -n;
        n = glm::dot(n, n) > 1e-20f ? glm::normalize(n) : glm::normalize(out);
      }
      normal[i * K + k] = n;
    }
  // The two halves.
  out.vertices.assign(2 * BRIDGE_HALF, Vertex{});
  out.blend.assign(2 * BRIDGE_HALF, JoinBlend{});
  out.a.resize(N);
  out.b.resize(N);
  for (std::uint32_t i = 0; i < N; ++i) {
    out.a[i] = { ea[i].at, ea[i].vertex };
    out.b[i] = { eb[i].at, eb[i].vertex };
    for (std::uint32_t h = 0; h < 2; ++h) {
      const End& own   = h == 0 ? ea[i] : eb[i];
      const End& other = h == 0 ? eb[i] : ea[i];
      for (std::uint32_t j = 0; j <= BRIDGE_RINGS; ++j) {
        std::uint32_t k     = h == 0 ? j : K - 1 - j;
        float         fromOwn   = h == 0 ? along[i * K + k] : total[i] - along[i * K + k];
        float         fromOther = total[i] - fromOwn;
        float         mid   = smoothstep(0.0f, 1.0f, static_cast<float>(j) / static_cast<float>(BRIDGE_RINGS));  // 0 at the rim, 1 in the middle
        Vertex&       vtx   = out.vertices[h * BRIDGE_HALF + j * N + i];
        vtx.pos     = pos[i * K + k];
        vtx.normal  = normal[i * K + k];
        vtx.uv      = own.uv + fromOwn * own.uvDir;
        // The bulge fades out from the rim.
        vtx.tangent = glm::vec4(glm::vec3(own.tangent), own.tangent.w * (1.0f - smoothstep(0.0f, 0.5f, mid)));
        glm::vec2 otherUV = other.uv + fromOther * other.uvDir;
        glm::vec2 rimUV   = own.blended ? glm::vec2(own.blend.at) : otherUV;
        float     rimW    = own.blended ? own.blend.at.z : 0.0f;
        JoinBlend& jb     = out.blend[h * BRIDGE_HALF + j * N + i];
        jb.at     = glm::vec4(glm::mix(rimUV, otherUV, mid), rimW + (0.5f - rimW) * mid, h == 0 ? bSurface : aSurface);
        jb.normal = glm::vec4(glm::vec3(own.blend.normal), own.blended ? own.blend.normal.w * (1.0f - mid) : 0.0f);
      }
    }
  }
  out.axis   = f.axis;
  out.middle = f.middle;
  out.gap    = g0;
  out.ok     = true;
  return true;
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
