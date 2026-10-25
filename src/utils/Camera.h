#ifndef __CAMERA_H_INCLUDED__
#define __CAMERA_H_INCLUDED__

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

inline glm::mat4 perspectiveReversedZ(float fovyRadians, float aspect, float zNear, float zFar) {
  glm::mat4 proj = glm::perspective(fovyRadians, aspect, zFar, zNear);
  proj[1][1] *= -1.0f;
  return proj;
}

struct OrbitCamera {
  glm::vec3 target{0.0f};
  float     yaw         = 0.0f;
  float     pitch       = 0.0f;
  float     distance    = 3.0f;
  float     minDistance = 0.2f;
  float     maxDistance = 500.0f;

  glm::vec3 eye() const {
    return target + distance * glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                          std::cos(pitch) * std::cos(yaw));
  }

  glm::mat4 view() const { return glm::lookAt(eye(), target, glm::vec3(0.0f, 1.0f, 0.0f)); }

  static OrbitCamera looking(glm::vec3 eye, glm::vec3 target) {
    OrbitCamera cam{};
    glm::vec3   d = eye - target;
    cam.target    = target;
    cam.distance  = glm::length(d);
    cam.pitch     = std::asin(std::clamp(d.y / cam.distance, -1.0f, 1.0f));
    cam.yaw       = std::atan2(d.x, d.z);
    cam.minDistance = std::min(cam.minDistance, cam.distance);
    cam.maxDistance = std::max(cam.maxDistance, cam.distance);
    return cam;
  }

  void orbit(float dx, float dy) {
    yaw  -= dx * 0.005f;
    pitch = std::clamp(pitch + dy * 0.005f, -1.55f, 1.55f);
  }

  void zoom(float notches) {
    distance = std::clamp(distance * std::pow(0.9f, notches), minDistance, maxDistance);
  }
};

struct FlyCamera {
  glm::vec3 position{0.0f, 1.6f, 0.0f};
  float     yaw   = 0.0f;
  float     pitch = 0.0f;
  float     speed = 5.0f;  // metres a second; Shift runs at 3x

  glm::vec3 forward() const {
    return glm::vec3(-std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                     -std::cos(pitch) * std::cos(yaw));
  }

  glm::vec3 right() const { return glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)); }

  glm::vec3 eye() const { return position; }

  glm::mat4 view() const {
    return glm::lookAt(position, position + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
  }

  static FlyCamera looking(glm::vec3 eye, glm::vec3 target) {
    FlyCamera cam{};
    glm::vec3 d  = glm::normalize(target - eye);
    cam.position = eye;
    cam.pitch    = std::asin(std::clamp(d.y, -1.0f, 1.0f));
    cam.yaw      = std::atan2(-d.x, -d.z);
    return cam;
  }

  void look(float dx, float dy) {
    yaw  -= dx * 0.002f;
    pitch = std::clamp(pitch - dy * 0.002f, -1.55f, 1.55f);
  }

  // move.x right, move.y up, move.z forward; walking stays level whatever the pitch.
  void walk(glm::vec3 move, float seconds) {
    glm::vec3 flat(-std::sin(yaw), 0.0f, -std::cos(yaw));
    position += (right() * move.x + glm::vec3(0.0f, 1.0f, 0.0f) * move.y + flat * move.z) *
                speed * seconds;
  }
};

#endif
