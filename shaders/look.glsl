#ifndef LOOK_GLSL_INCLUDED
#define LOOK_GLSL_INCLUDED

// The studio look of mode 0 (--opt shading=studio, the default): the marbling under a warm key
// light, a cool fill, sky and floor-bounce ambient, ambient occlusion from the room's own
// shape, a filmic tone curve and a soft vignette. --opt shading=plain keeps the original flat
// diffuse shading, which the evaluation and the Python comparisons are measured with.

#include <params.glsl>

// The room as a signed distance field, inside positive (src/imc.cpp buildRoom; keep in step).
const float LK_ROOM       = 8.0;                    // ROOM
const float LK_ARC_R      = 5.656854;               // ROOM / 2 * sqrt(2): the curved wall
const vec2  LK_PILLAR     = vec2(2.4, -2.2);        // PILLAR_AT.xz
const float LK_PILLAR_R   = 0.35;
const vec2  LK_PEDESTAL   = vec2(-1.6, -1.2);       // PEDESTAL_AT.xz
const float LK_PEDESTAL_R = 0.3;
const float LK_PEDESTAL_H = 1.0;
const vec3  LK_SPHERE     = vec3(-1.6, 1.384166, -1.2);  // on the pedestal, sunk by sqrt(r^2 - (0.32)^2)
const float LK_SPHERE_R   = 0.5;
const float LK_BALL2      = -1.2;                   // the second ball (--opt balls=2) stands this far along x (BALL2_SHIFT)
const uint  LK_BALL_ID    = 4u;                     // the balls' surface ids in the room with props
const uint  LK_BALL2_ID   = 7u;

float lkRoomDistance(vec3 p) {
  // The balls scene (u.scene.x = 2): the two balls float in a void, so only they occlude.
  if (u.scene.x > 1.5) {
    float d = 1e9;
    for (int k = 0; k < 2; ++k) {
      vec3 at = k == 0 ? vec3(0.0) : vec3(LK_BALL2, 0.0, 0.0);
      uint id = k == 0 ? LK_BALL_ID : LK_BALL2_ID;
      if (!(drawSurface() == id && ((uint(u.look2.z + 0.5) >> id) & 1u) != 0u))
        d = min(d, length(p - LK_SPHERE - at) - LK_SPHERE_R);
    }
    return d;
  }
  float d = p.y;                                  // floor
  d = min(d, p.z + 0.5 * LK_ROOM);                // back wall
  d = min(d, p.x + 0.5 * LK_ROOM);                // left wall
  d = min(d, LK_ARC_R - length(p.xz));            // curved wall
  if (u.look.y > 0.5) {
    d = min(d, length(p.xz - LK_PILLAR) - LK_PILLAR_R);
    // The balls on their pedestals (look2.w of them: the second stands LK_BALL2 along x).
    for (int k = 0; k < int(u.look2.w + 0.5) && k < 2; ++k) {
      vec3 at = k == 0 ? vec3(0.0) : vec3(LK_BALL2, 0.0, 0.0);
      vec2 q  = vec2(length(p.xz - LK_PEDESTAL - at.xz) - LK_PEDESTAL_R, abs(p.y - 0.5 * LK_PEDESTAL_H) - 0.5 * LK_PEDESTAL_H);
      d = min(d, min(max(q.x, q.y), 0.0) + length(max(q, 0.0)));
      // A sculpted ball (look2.z: the shaped balls' surface ids as a mask) has left the round
      // one: on the ball itself the round one would shade its pulled arms and dents, so it is
      // left out there (a round ball doesn't occlude itself, so this costs the round case nothing).
      uint id = k == 0 ? LK_BALL_ID : LK_BALL2_ID;
      if (!(drawSurface() == id && ((uint(u.look2.z + 0.5) >> id) & 1u) != 0u))
        d = min(d, length(p - LK_SPHERE - at) - LK_SPHERE_R);
    }
    // One ball unless look2.w says two (look2.w is 0 in a room without the balls' count set).
    if (u.look2.w < 0.5) d = min(d, length(p - LK_SPHERE) - LK_SPHERE_R);
  }
  return d;
}

// Ambient occlusion: how much nearer the room is than open space would be, at five points
// out along the normal (0.1 to 0.5 m), nearer points counting more.
float lkOcclusion(vec3 p, vec3 n) {
  float occ = 0.0;
  float w   = 1.0;
  for (int i = 1; i <= 5; ++i) {
    float h = 0.1 * float(i);
    occ += w * max(h - lkRoomDistance(p + n * h), 0.0);
    w *= 0.6;
  }
  return clamp(1.0 - u.look.z * 2.2 * occ, 0.0, 1.0);
}

// Narkowicz's fit of the ACES filmic curve.
vec3 lkTonemap(vec3 x) {
  return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// Raised ink: the paint stands up from the surface in proportion to its luminance (light
// inks and veins a little proud), so ink boundaries catch the light as small ridges. The
// normal is bumped with the surface gradient from screen-space derivatives (Mikkelsen 2010),
// which needs no tangent frame. The same height step spans more surface per pixel further
// away, so the relief fades with distance by itself.
vec3 lkRelief(vec3 n, vec3 p, vec3 albedo) {
  float h    = u.look2.x * dot(albedo, vec3(0.2126, 0.7152, 0.0722));
  vec3  dpdx = dFdxFine(p);
  vec3  dpdy = dFdyFine(p);
  vec3  r1   = cross(dpdy, n);
  vec3  r2   = cross(n, dpdx);
  float det  = dot(dpdx, r1);
  if (abs(det) < 1e-12) return n;
  vec3 grad = sign(det) * (dFdxFine(h) * r1 + dFdyFine(h) * r2);
  return normalize(abs(det) * n - grad);
}

// Linear albedo at world point p with normal n -> linear colour, before the sRGB encode.
vec3 studioShade(vec3 albedo, vec3 p, vec3 n) {
  vec3 v = normalize(u.eye.xyz - p);
  // Meshes are two-sided: light the side we see. Which side that is comes from the triangle
  // itself; a smooth normal can lean past the outline on the side we see (the ink ball's
  // bulges), and flipped it would light that rim from inside the ball, black. Leaned back
  // instead, to just facing us.
  vec3 g = cross(dFdx(p), dFdy(p));
  if (dot(g, v) < 0.0) g = -g;
  if (dot(n, g) < 0.0) n = -n;
  float nv = dot(n, v);
  if (nv < 0.0) n = normalize(n - 1.01 * nv * v);
  vec3 nGeom = n;
  n = lkRelief(n, p, albedo);

  vec3  key   = normalize(u.light.xyz);
  vec3  fillL = normalize(vec3(-key.x, 0.35, -key.z));
  float ao    = lkOcclusion(p, nGeom);

  const vec3 KEY_COLOR    = vec3(1.00, 0.90, 0.76);
  const vec3 FILL_COLOR   = vec3(0.62, 0.74, 1.00);
  const vec3 SKY_COLOR    = vec3(0.60, 0.68, 0.80);
  const vec3 BOUNCE_COLOR = vec3(0.55, 0.45, 0.36);

  vec3 light = KEY_COLOR * 1.05 * max(dot(n, key), 0.0) * mix(1.0, ao, 0.5)
             + FILL_COLOR * 0.35 * max(dot(n, fillL), 0.0) * ao
             + mix(BOUNCE_COLOR, SKY_COLOR, 0.5 + 0.5 * n.y) * 0.55 * ao;
  // A soft glint of the key light, as on glossy ink: it is what makes the relief read.
  vec3  halfway = normalize(key + v);
  float glint   = u.look2.y * pow(max(dot(n, halfway), 0.0), 48.0) * max(dot(nGeom, key), 0.0);
  vec3 c = lkTonemap(albedo * light * 1.25 + KEY_COLOR * glint);

  // Vignette: a gentle darkening towards the corners of the frame.
  vec2  s = (gl_FragCoord.xy / u.resolution - 0.5) * vec2(u.resolution.x / u.resolution.y, 1.0);
  c *= 1.0 - u.look.w * smoothstep(0.35, 1.0, length(s));
  return c;
}

#endif
