#include "renderer/camera.hpp"
#include <glm/glm.hpp>

ViewProjectionInfo orbit_camera_to_view_info(const Camera* cam) {
  float cp = std::cos(cam->orbit.pitch);
  float sp = std::sin(cam->orbit.pitch);
  float sy = std::sin(cam->orbit.yaw);
  float cy = std::cos(cam->orbit.yaw);

  glm::vec3 offset = {cam->orbit.distance * cp * sy, cam->orbit.distance * sp,
                      cam->orbit.distance * cp * cy};

  glm::vec3 pos = cam->orbit.target + offset;
  glm::vec3 fwd = glm::normalize(cam->orbit.target - pos);

  // Recompute up via cross products instead of hardcoding {0,1,0}
  // to avoid snapping/gimbal issues near the poles
  glm::vec3 world_up = {0.0f, 1.0f, 0.0f};
  glm::vec3 right    = glm::normalize(glm::cross(fwd, world_up));
  glm::vec3 up       = glm::cross(right, fwd);

  return ViewProjectionInfo{
      .pos = pos,
      .fwd = fwd,
      .up  = up,
  };
}

void update_fly_camera(Camera*   camera,
                       glm::vec2 move_input,
                       glm::vec2 look_input,
                       bool      is_camera_down,
                       bool      is_camera_up,
                       bool      is_camera_fast,
                       float     dt) {

  // 1. Process Look (Orientation)
  const float look_input_magnitude = glm::length(look_input);
  if (look_input_magnitude > FLT_EPSILON) {
    const float camera_look_sensitivity = 0.5f;

    const float camera_yaw_delta = look_input.x * camera_look_sensitivity * dt;
    const float camera_pitch_delta =
        look_input.y * camera_look_sensitivity * dt;

    camera->fly.yaw += camera_yaw_delta;
    camera->fly.pitch =
        glm::clamp(camera->fly.pitch + camera_pitch_delta,
                   camera->fly.min_pitch, camera->fly.max_pitch);
  }

  // 2. Process Movement (Position)
  const float move_input_magnitude = glm::length(move_input);
  if (move_input_magnitude > FLT_EPSILON || is_camera_up || is_camera_down) {
    // Derive forward and right vectors directly from current orientation
    float cp = std::cos(camera->fly.pitch);
    float sp = std::sin(camera->fly.pitch);
    float cy = std::cos(camera->fly.yaw);
    float sy = std::sin(camera->fly.yaw);

    glm::vec3 fwd   = glm::normalize(glm::vec3{cy * cp, sp, sy * cp});
    glm::vec3 right = glm::normalize(glm::cross(fwd, camera->fly.world_up));

    // Horizontal plane movement (forward/strafe)
    glm::vec3 move_dir = (fwd * move_input.y) + (right * move_input.x);

    // Vertical movement (fly up when jump is held)
    if (is_camera_down)
      move_dir -= camera->fly.world_up;
    if (is_camera_up)
      move_dir += camera->fly.world_up;

    if (glm::length(move_dir) > FLT_EPSILON) {
      move_dir          = glm::normalize(move_dir);
      const float speed = is_camera_fast ? 50.0f : 10.0f;
      camera->fly.position += move_dir * speed * dt;
    }
  }
}

ViewProjectionInfo fly_camera_to_view_info(const Camera* cam) {
  float cp = std::cos(cam->fly.pitch);
  float sp = std::sin(cam->fly.pitch);
  float cy = std::cos(cam->fly.yaw);
  float sy = std::sin(cam->fly.yaw);

  // Calculate forward vector from spherical coordinates
  glm::vec3 fwd = glm::normalize(glm::vec3{cy * cp, sp, sy * cp});

  // Recompute orthogonal basis vectors
  glm::vec3 right = glm::normalize(glm::cross(fwd, cam->fly.world_up));
  glm::vec3 up    = glm::cross(right, fwd);

  return ViewProjectionInfo{
      .pos = cam->fly.position,
      .fwd = fwd,
      .up  = up,
  };
}
