#include "utils/Painter.h"

#include <glm/geometric.hpp>

#include <algorithm>

// The brush's strokes from the curve's last point to `to`: one, or a comb's tines, each
// shifted along the comb's axis.
static void addStrokes(std::vector<Stroke>& out, const Painter& painter, glm::vec2 to,
                       const PaintSettings& settings)
{
  std::uint32_t n = std::max<std::uint32_t>(settings.tines, 1);
  float         gap = n > 1 ? 2.0f * settings.radius / static_cast<float>(n - 1) : 0.0f;
  glm::vec2     axis = painter.axis;
  if (n > 1 && !painter.hasAxis) {
    // Until the first segment fixes it, the axis follows the piece being drawn.
    glm::vec2 d = to - painter.last;
    if (glm::length(d) > 0.0f) axis = glm::vec2(-d.y, d.x) / glm::length(d);
  }
  for (std::uint32_t k = 0; k < n; ++k) {
    glm::vec2 offset = n > 1 ? (static_cast<float>(k) * gap - settings.radius) * axis : glm::vec2(0.0f);
    Stroke    s{};
    s.a       = painter.last + offset;
    s.b       = to + offset;
    s.r       = n > 1 ? settings.tineShare * gap : settings.radius;
    s.surface = painter.surface;
    s.brush   = settings.brush;
    out.push_back(s);
  }
}

// The first segment of a comb's curve fixes its axis, at right angles to that segment.
static void fixAxis(Painter& painter, glm::vec2 to) {
  glm::vec2 d = to - painter.last;
  if (painter.hasAxis || glm::length(d) <= 0.0f) return;
  painter.axis    = glm::vec2(-d.y, d.x) / glm::length(d);
  painter.hasAxis = true;
}

PaintStep paint(Painter& painter, const BrushSample& brush, const PaintSettings& settings) {
  PaintStep step{};

  // The curve ends on release, when the brush leaves its surface, or when it jumps a seam.
  // While the button is still down, a new curve starts where the brush is now.
  if (painter.active) {
    bool sameTray = brush.hit && brush.surface == painter.surface && !brush.jumped;
    if (brush.down && sameTray) {
      float travel = glm::length(brush.uv - painter.last);
      if (travel >= settings.segment) {
        fixAxis(painter, brush.uv);
        addStrokes(step.committed, painter, brush.uv, settings);
        painter.last = brush.uv;
      } else if (travel > 0.0f) {
        addStrokes(step.tails, painter, brush.uv, settings);
      }
      return step;
    }
    // Released on the surface: keep the last piece unless it is too short to see.
    if (!brush.down && sameTray && glm::length(brush.uv - painter.last) >= settings.minStroke) {
      fixAxis(painter, brush.uv);
      addStrokes(step.committed, painter, brush.uv, settings);
    }
    painter.active = false;
    step.ended     = true;
  }

  if (brush.down && brush.hit && !painter.active) {
    painter.active  = true;
    painter.surface = brush.surface;
    painter.last    = brush.uv;
    painter.hasAxis = false;
    step.started    = true;
  }
  return step;
}

std::size_t lastCurveStart(const std::vector<Stroke>& strokes) {
  std::size_t i = strokes.size();
  if (i == 0) return 0;
  --i;
  while (i > 0) {
    const Stroke& before = strokes[i - 1];
    const Stroke& here   = strokes[i];
    if (here.brush != BRUSH_SEGMENT || before.brush != here.brush ||
        before.surface != here.surface || before.b != here.a)
      break;
    --i;
  }
  return i;
}
