#ifndef __MESH_H_INCLUDED__
#define __MESH_H_INCLUDED__

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Vertex {
  glm::vec3 pos;
  glm::vec3 normal;
  glm::vec2 uv;
  glm::vec4 tangent;
};

static_assert(sizeof(Vertex) == 48,            "Vertex must be 48 bytes, as meshLayout() says");
static_assert(offsetof(Vertex, pos)     ==  0, "pos must start at byte 0");
static_assert(offsetof(Vertex, normal)  == 12, "normal must start at byte 12");
static_assert(offsetof(Vertex, uv)      == 24, "uv must start at byte 24");
static_assert(offsetof(Vertex, tangent) == 32, "tangent must start at byte 32");

struct Mesh {
  std::vector<Vertex>        vertices;
  std::vector<std::uint32_t> indices;
};

Mesh plane(float size, float uvScale, std::uint32_t segments = 1);

Mesh uvSphere(std::uint32_t rings, std::uint32_t segments, float radius = 1.0f);

inline constexpr std::array<const char*, 6> CUBE_FACE_NAMES = {
  "+X", "-X", "+Y", "-Y", "+Z", "-Z"
};
Mesh atlasCube(const std::array<glm::vec4, 6>& islandRects, float size = 1.0f);

Mesh quad(float width = 1.0f, float height = 1.0f);

// The inside of a cylinder section around the y axis, centred on -z and facing the axis.
// uv is unrolled by arc length, in the same units as radius and height.
Mesh arcWall(float radius, float angle, float height, std::uint32_t segments);

// The outside of a closed cylinder around the y axis, y from 0 to height, no caps.
// uv is unrolled by arc length (v down from the top, as in arcWall), so the tray is
// 2*pi*radius x height metres. The u seam faces -z.
Mesh cylinder(float radius, float height, std::uint32_t segments);

// A sphere built from a cube: each face is a segments x segments grid, pushed onto the sphere
// with an equal-angle (tan) mapping, so the pattern does not pinch at the poles.
// uv is a cross-shaped net in metres. Each face is a square of side s = radius * pi / 2:
//   row 0:                   +Y
//   row 1:   +X   -Z   -X   +Z
//   row 2:                   -Y
// so the tray is 4s x 3s. Wherever two faces touch in the net they also touch on the sphere
// and their uv agrees along the edge; the only seams are the net's outer edges.
Mesh cubeSphere(float radius, std::uint32_t segments);
glm::vec2 cubeSphereUV(float radius, glm::vec3 dir);  // tray uv at a direction, as cubeSphere() maps it

Mesh transformed(const Mesh& mesh, const glm::mat4& m);

struct RayHit {
  float         t        = 0.0f;  // distance along the (unit) ray
  std::uint32_t triangle = 0;     // which triangle: its first index is 3 * triangle
  glm::vec2     uv{0.0f};         // interpolated vertex uv at the hit
};

// Nearest triangle the ray hits in front of origin, both faces counted.
bool raycast(const Mesh& mesh, glm::vec3 origin, glm::vec3 dir, RayHit& hit);

std::uint32_t append(Mesh& into, const Mesh& more);

#endif
