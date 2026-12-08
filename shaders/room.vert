#version 450
#extension GL_GOOGLE_include_directive : require

#include <params.glsl>
#include <strokes.glsl>
#include <bake.glsl>
#include <mixwell_paint.glsl>
#include <mixwell_undo.glsl>

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;
layout(location = 4) in vec4 inBlend;        // the join's cross-fade (Sculpt.h blendAcross): other ball's tray point, weight, its surface
layout(location = 5) in vec4 inBlendNormal;  //   its normal there, and how much of it to shade with

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outBlend;

// The balls' bulge (u.inkball: x metres per unit of ink luminance, y the spheres' surface ids
// as a mask, z a cube face's edge on the tray, w segments across a face). The sphere
// rises where its ink is light and sinks where it is dark, around the ball's palette's mean
// luminance, so the ball keeps its size on average.
//
// The ink at a vertex is found the way the hybrid finds a pixel's: undo the recent strokes
// (the stirrers' live tails included, so the bulge follows them with no lag), then read the
// bake where the point lands. It is read blurred over a few vertices, so the bulge is soft
// (the colour, drawn per pixel, stays sharp): read at one vertex's footprint, ink edges step
// from one vertex to the next and the silhouette turns to a saw. Luminance is capped at about
// the brightest ink's, so the thin pale veins don't stand up as spikes.
//
// A vertex on a seam is in the mesh twice, once a face, with different tray points. Read in
// each face's frame the ink differs a little (other bake texels, other filtering), and the
// two copies would part in a hairline crack. So the height is read where the vertex is on
// the sphere: its taps are points on the sphere, around it in a frame fixed by its direction
// alone, and each is mapped to the tray by csUV, which gives every copy the same face.
// Through the glued seams (cube_seams.glsl) the ink runs on over them like anywhere else. The
// height fades to zero only on the low part of the ball that sits in the pedestal.
const float INK_LUMA_MEAN = 0.15;  // about the night palette's mean (mixwell_paint.glsl): mostly midnight, a quarter gold
const float INK_LUMA_CAP  = 0.5;   // about the gold ink's luminance
// The footprint is INK_BLUR spacings of a 64-segment face (4.9 cm) whatever the mesh
// (--opt ballsegments=, default 32), so a coarser ball keeps the same bulge.
const float INK_BLUR      = 4.0;
const float INK_BLUR_CUTS = 64.0;

// Ink luminance at tray point uv, the bake read over a footprint `blur` metres wide.
float inkLuma(vec2 uv, float blur) {
  uint baked = bakedCount();
  vec2 q     = mwUndo(uv, baked, strokeCount());
  vec3 ink   = bakeCovers(q) ? sampleBake(q, vec2(blur, 0.0), vec2(0.0, blur))
                             : mwBasePaint(mwUndo(q, 0u, baked));
  return min(dot(ink, vec3(0.2126, 0.7152, 0.0722)), INK_LUMA_CAP);
}

// Ink luminance at the sphere point d + x t + y b (sphere frame; t, b tangent at d; x, y metres).
float inkLumaAt(vec3 d, vec3 t, vec3 b, float x, float y, float r, float blur) {
  return inkLuma(csUV(normalize(d + (x * t + y * b) / r)), blur);
}

// Height above the sphere at d (before the pedestal fade), and its slope along t and b. The
// bake is blurred by its mips, but the recent strokes (a stirrer's fresh trail) are undone
// exactly at a point, so their sharp edges would step from vertex to vertex as a ridge; five
// taps across the footprint soften those too, and the four outer ones give the slope.
vec3 inkHeight(vec3 d, vec3 t, vec3 b) {
  float r    = csSide() * 2.0 / CS_PI;
  float blur = INK_BLUR * (csSide() / INK_BLUR_CUTS);
  float c    = inkLumaAt(d, t, b, 0.0, 0.0, r, blur);
  float xp   = inkLumaAt(d, t, b, blur, 0.0, r, blur);
  float xm   = inkLumaAt(d, t, b, -blur, 0.0, r, blur);
  float yp   = inkLumaAt(d, t, b, 0.0, blur, r, blur);
  float ym   = inkLumaAt(d, t, b, 0.0, -blur, r, blur);
  float luma = (2.0 * c + xp + xm + yp + ym) / 6.0;
  return u.inkball.x * vec3(luma - INK_LUMA_MEAN, (xp - xm) / (2.0 * blur), (yp - ym) / (2.0 * blur));
}

void main() {
  vec3 pos    = inPos;
  vec3 normal = inNormal;
  if (u.inkball.x != 0.0 && ((uint(u.inkball.y) >> drawSurface()) & 1u) != 0u) {
    vec3  n       = normalize(inNormal);
    vec3  t       = normalize(inTangent.xyz - n * dot(n, inTangent.xyz));  // along u
    vec3  b       = -cross(n, t);                                          // along v (down the face)
    // The same in the sphere's own frame, where the tray is defined: the direction from the
    // vertex's tray point, and its face's u and v there.
    vec2  uv      = inUV;
    int   face    = csFold(uv);
    vec3  d       = normalize(csPoint(uv));
    vec3  tl      = normalize(CS_RIGHT[face] - d * dot(d, CS_RIGHT[face]));
    vec3  bl      = -cross(d, tl);
    // The taps' frame, from the direction alone, so every copy of a vertex has the same one
    // (any fixed axis will do away from the poles; the bottom one sits in the pedestal).
    vec3  axis    = abs(d.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3  tc      = normalize(cross(axis, d));
    vec3  bc      = cross(d, tc);
    // Faded by where the vertex is on the round ball (the ball is only turned about y, so its
    // own frame's y is the world's), not by its normal, which a sculpted ball (Sculpt.h) turns.
    // Floating (the balls scene), nothing holds it: the whole ball bulges.
    float foot    = u.scene.x > 1.5 ? 1.0 : smoothstep(-0.75, -0.45, d.y);
    // inTangent.w: the share of the bulge the vertex takes (1; less in the neck between two
    // balls, Sculpt.h updateNeck, where the two bulges would part the join).
    vec3  h       = foot * clamp(inTangent.w, 0.0, 1.0) * inkHeight(d, tc, bc);  // height, slope along tc, bc
    pos    += n * h.x;
    // A height field's normal: tilted against the slope along tc and bc, then turned from the
    // sphere's frame to the world's through the vertex's own (d, tl, bl) -> (n, t, b).
    vec3 nl = normalize(d - h.y * tc - h.z * bc);
    normal  = normalize(dot(nl, d) * n + dot(nl, tl) * t + dot(nl, bl) * b);
  }
  // At the join of two balls, the shading normal leans to the other ball's (half on the line
  // where they meet), so the light runs on over the crease instead of breaking along it.
  if (inBlendNormal.w > 0.0) normal = normalize(mix(normalize(normal), normalize(inBlendNormal.xyz), clamp(inBlendNormal.w, 0.0, 0.5)));
  vec4 world  = u.model * vec4(pos, 1.0);
  outWorld    = world.xyz;
  outNormal   = mat3(u.model) * normal;
  outUV       = inUV;
  outBlend    = inBlend;
  gl_Position = u.proj * u.view * world;
}
