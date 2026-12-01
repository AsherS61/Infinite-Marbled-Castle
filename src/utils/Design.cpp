#include "utils/Design.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

void addRakes(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 tray, int along,
              float pitch, float r, float offset) {
  glm::vec2 dir    = along == 0 ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
  float     across = along == 0 ? tray.y : tray.x;
  // One line past each edge too: a line still moves the paint a pitch away.
  for (int k = -1; offset + k * pitch <= across + pitch; ++k) {
    float     c = offset + k * pitch;
    glm::vec2 a = along == 0 ? glm::vec2(0.0f, c) : glm::vec2(c, 0.0f);
    Stroke    s{};
    s.a       = a;
    s.b       = a + (k % 2 == 0 ? dir : -dir);
    s.r       = r;
    s.surface = surface;
    s.brush   = BRUSH_LINE;
    out.push_back(s);
  }
}

void addComb(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 dir, float r, float gap) {
  Stroke s{};
  s.a       = glm::vec2(0.0f);
  s.b       = dir;
  s.r       = r;
  s.surface = surface;
  s.brush   = BRUSH_NONPAREIL;
  s.extra   = gap;
  out.push_back(s);
}

void addSpiral(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 centre, float outer,
               float turns, float r, bool clockwise) {
  // Radius shrinks linearly with angle; chords stay short against the local curvature.
  float     total = glm::two_pi<float>() * turns;
  float     inner = 2.0f * r;
  float     theta = 0.0f;
  glm::vec2 last{};
  bool      first = true;
  while (true) {
    float rad = outer * (1.0f - theta / total);
    if (rad < inner) break;
    float     a = clockwise ? -theta : theta;
    glm::vec2 p = centre + rad * glm::vec2(std::cos(a), std::sin(a));
    if (!first) {
      Stroke s{};
      s.a       = last;
      s.b       = p;
      s.r       = r;
      s.surface = surface;
      s.brush   = BRUSH_SEGMENT;
      out.push_back(s);
    }
    first = false;
    last  = p;
    theta += std::min(0.08f, 0.4f * rad) / rad;
  }
}

static const char* RECIPES[] = { "chevron", "nonpareil", "feather", "swirl" };

bool isRecipe(const std::string& name) {
  return std::find(std::begin(RECIPES), std::end(RECIPES), name) != std::end(RECIPES);
}

// lowbias32 (as in mixwell_paint.glsl): placements are the same on every platform.
static float unitHash(std::uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return static_cast<float>(x >> 8) * (1.0f / 16777216.0f);
}

void addRecipe(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 tray,
               const std::string& name, std::uint32_t seed, float scale) {
  const float k = scale;
  // Every recipe starts with strong rakes along u, which streak the ground's cells into
  // bands. The others then rake along v, half a pitch over, pulling each band into a V.
  addRakes(out, surface, tray, 0, 0.5f * k, 0.2f * k);
  if (name != "swirl") addRakes(out, surface, tray, 1, 0.5f * k, 0.1f * k, 0.25f * k);
  if (name == "chevron") return;

  if (name == "nonpareil" || name == "feather") addComb(out, surface, { 0.0f, 1.0f }, 0.012f * k, 0.04f * k);
  // Feather: a light rake back across the combed lines bends them into plumes.
  if (name == "feather") addRakes(out, surface, tray, 0, 0.6f * k, 0.06f * k, 0.3f * k);

  if (name == "swirl") {
    // The bands, wound into about one swirl per 2.5 k^2 square metres, on a jittered grid,
    // turning alternate ways.
    float cell = std::sqrt(2.5f) * k;
    int   nx   = std::max(1, static_cast<int>(std::round(tray.x / cell)));
    int   ny   = std::max(1, static_cast<int>(std::round(tray.y / cell)));
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        std::uint32_t h = seed * 7919u + static_cast<std::uint32_t>(j * nx + i) * 2u;
        glm::vec2     c((i + 0.3f + 0.4f * unitHash(h)) * tray.x / nx,
                        (j + 0.3f + 0.4f * unitHash(h + 1u)) * tray.y / ny);
        addSpiral(out, surface, c, 0.6f * k, 3.0f, 0.1f * k, (i + j) % 2 == 0);
      }
    }
  }
}
