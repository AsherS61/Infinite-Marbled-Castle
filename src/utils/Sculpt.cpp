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

bool grab(Sculpt& s, Mesh& mesh, const Grip& grip, glm::vec3 delta, float eps, float maxStretch) {
  float len = glm::length(delta);
  if (!(len > 0.0f) || !(eps > 0.0f)) return true;
  // The regularized Kelvinlet (with a = 1, b = a / (4 (1 - nu)), the force f):
  //   u(r) = [ (a - b) / r_e I + b / r_e^3 r r^T + a e^2 / (2 r_e^3) I ] f,  r_e = sqrt(|r|^2 + e^2)
  // at radius e1 = eps minus the same at e2 = SECOND eps. At r = 0 that is
  // (1.5 a - b) (1 / e1 - 1 / e2) f, which is set to the step.
  const float a = 1.0f, b = a / (4.0f * (1.0f - POISSON));
  const float e1 = eps, e2 = SECOND * eps;
  const float centre = (1.5f * a - b) * (1.0f / e1 - 1.0f / e2);
  int         left   = std::max(1, static_cast<int>(std::ceil(len / (MAX_STEP * eps))));  // full steps to go
  Vertex*     v      = mesh.vertices.data() + s.first;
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
    glm::vec3 f    = step / centre;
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
    // Kept only if no triangle turned over and none stretched past the limit further than
    // it already was (tension may have left one there).
    measure(s, v, after, stretchAfter);
    bool ok = true;
    for (std::size_t t = 0; ok && t < after.size(); ++t)
      ok = glm::dot(after[t], normal[t]) > 0.0f && (stretchAfter[t] <= limit2 || stretchAfter[t] <= stretch[t] + 1e-4f);
    if (!ok) {
      for (std::uint32_t i = 0; i < s.rest.size(); ++i) v[i].pos = saved[i];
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

void tension(Sculpt& s, Mesh& mesh, float rate) {
  if (!s.shaped) return;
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
    v[i].pos = s.rest[i].pos + offset[i] + rate * s.freedom[i] * (mean - offset[i]);
  }
  snapWelded(s, v);
  if (maxOffset(s, mesh) < ROUND_M) {
    std::copy(s.rest.begin(), s.rest.end(), v);
    s.shaped = false;
  }
}

void settle(Sculpt& s, Mesh& mesh, float keep) {
  if (!s.shaped) return;
  keep = std::clamp(keep, 0.0f, 1.0f);
  for (std::uint32_t i = 0; i < s.rest.size(); ++i) {
    glm::vec3& p = mesh.vertices[s.first + i].pos;
    p            = s.rest[i].pos + keep * (p - s.rest[i].pos);
  }
  for (std::uint32_t i = 0; i < s.rest.size(); ++i)
    if (s.weld[i] != i) mesh.vertices[s.first + i].pos = mesh.vertices[s.first + s.weld[i]].pos;
  if (maxOffset(s, mesh) < ROUND_M) {
    std::copy(s.rest.begin(), s.rest.end(), mesh.vertices.begin() + s.first);
    s.shaped = false;
  }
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
    v[i].tangent = glm::vec4(glm::normalize(t), s.rest[i].tangent.w);
  }
}

float maxOffset(const Sculpt& s, const Mesh& mesh) {
  float most = 0.0f;
  for (std::uint32_t i = 0; i < s.rest.size(); ++i)
    most = std::max(most, glm::length(mesh.vertices[s.first + i].pos - s.rest[i].pos));
  return most;
}
