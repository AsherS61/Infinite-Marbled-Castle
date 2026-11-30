#include "utils/Painter.h"

#include <glm/geometric.hpp>

static Stroke segmentStroke(const Painter& painter, glm::vec2 to, const PaintSettings& settings) {
  Stroke s{};
  s.a       = painter.last;
  s.b       = to;
  s.r       = settings.radius;
  s.surface = painter.surface;
  s.brush   = settings.brush;
  return s;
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
        step.committed.push_back(segmentStroke(painter, brush.uv, settings));
        painter.last = brush.uv;
      } else if (travel > 0.0f) {
        step.hasTail = true;
        step.tail    = segmentStroke(painter, brush.uv, settings);
      }
      return step;
    }
    // Released on the surface: keep the last piece unless it is too short to see.
    if (!brush.down && sameTray && glm::length(brush.uv - painter.last) >= settings.minStroke)
      step.committed.push_back(segmentStroke(painter, brush.uv, settings));
    painter.active = false;
    step.ended     = true;
  }

  if (brush.down && brush.hit && !painter.active) {
    painter.active  = true;
    painter.surface = brush.surface;
    painter.last    = brush.uv;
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
