#pragma once

#include <volk.h>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>

namespace ckmpm {

// Orbit camera around the domain centre (0.5, 0.5, 0.5) * L: left-drag to
// rotate, mouse wheel to zoom (the viewer adds keys and auto-rotate), Vulkan
// clip space (y down, z in [0, 1]).
struct OrbitCamera {
  static constexpr float kDefaultYaw = 0.45F;      // rad (~26 deg)
  static constexpr float kDefaultPitch = 0.30F;    // rad (~17 deg)
  static constexpr float kDefaultDistance = 1.9F;  // in units of domain
  static constexpr float kMinPitch = -1.48F;       // ~-85 deg
  static constexpr float kMaxPitch = 1.48F;        // ~+85 deg
  static constexpr float kMinDistance = 0.35F;
  static constexpr float kMaxDistance = 6.0F;
  static constexpr float kRotateSpeed = 0.006F;  // rad / pixel
  static constexpr float kZoomFactor = 0.9F;     // per wheel notch

  float yaw = kDefaultYaw;
  float pitch = kDefaultPitch;
  float distance = kDefaultDistance;
  bool dragging = false;

  void reset() {
    yaw = kDefaultYaw;
    pitch = kDefaultPitch;
    distance = kDefaultDistance;
  }

  void orbit(float dx, float dy) {
    yaw -= dx * kRotateSpeed;
    pitch = std::clamp(pitch + (dy * kRotateSpeed), kMinPitch, kMaxPitch);
  }

  // Turns by angles in radians (keyboard orbit, auto-rotate).
  void rotate(float d_yaw, float d_pitch) {
    yaw += d_yaw;
    pitch = std::clamp(pitch + d_pitch, kMinPitch, kMaxPitch);
  }

  void zoom(float wheel_y) {
    distance = std::clamp(distance * std::pow(kZoomFactor, wheel_y),
                          kMinDistance, kMaxDistance);
  }

  [[nodiscard]] glm::mat4 view_proj(double domain, VkExtent2D extent,
                                    float center_x_ndc = 0.0F) const {
    const auto l = static_cast<float>(domain);
    const glm::vec3 target = glm::vec3(0.5F) * l;
    const float cp = std::cos(pitch);
    const glm::vec3 offset(std::sin(yaw) * cp, std::sin(pitch),
                           std::cos(yaw) * cp);
    const glm::vec3 eye = target + (offset * (distance * l));
    const glm::mat4 view =
        glm::lookAt(eye, target, glm::vec3(0.0F, 1.0F, 0.0F));
    const float aspect =
        static_cast<float>(extent.width) / static_cast<float>(extent.height);
    glm::mat4 proj = glm::perspectiveRH_ZO(glm::radians(45.0F), aspect,
                                           0.01F * l, 20.0F * l);
    proj[1][1] *= -1.0F;
    // Shift projected centre right by center_x_ndc (in [-1, 1] NDC) so the
    // simulation centres in the free area right of the docked side panel.
    proj[2][0] -= center_x_ndc;
    return proj * view;
  }
};

}  // namespace ckmpm
