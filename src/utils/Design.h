#ifndef __DESIGN_H_INCLUDED__
#define __DESIGN_H_INCLUDED__

#include "utils/Stroke.h"

#include <cstdint>
#include <string>
#include <vector>

// Ready-made marbling, made of ordinary strokes the way a marbler works a ground of ink:
// rake it back and forth one way (gel-git), rake it across, comb it, swirl it. The strokes
// go into the stroke list like painted ones, so every method draws, bakes and paints over
// them as usual.
//
// Rakes and combs are line and comb strokes (closed form per point, listed in every grid
// cell of their surface); swirls are chains of segment strokes, which cost more per pixel,
// so a design uses few of them.

// Line strokes every `pitch` metres across the whole tray, alternating direction. along = 0
// moves the paint along u (lines at fixed v), 1 along v (lines at fixed u).
void addRakes(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 tray, int along,
              float pitch, float r, float offset = 0.0f);
// One fine comb dragged along `dir` (tines `gap` apart): the nonpareil finish.
void addComb(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 dir, float r, float gap);
// A spiral drag from radius `outer` in to the centre over `turns` turns.
void addSpiral(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 centre, float outer,
               float turns, float r, bool clockwise);

// Named recipes over a whole tray: chevron, nonpareil, feather, swirl. `scale` multiplies
// every length in them (pitches, gaps, radii, swirl sizes): 1 is the original fine design,
// larger is bolder, with fewer, wider bands.
bool isRecipe(const std::string& name);
void addRecipe(std::vector<Stroke>& out, std::uint32_t surface, glm::vec2 tray,
               const std::string& name, std::uint32_t seed, float scale = 1.0f);

#endif
