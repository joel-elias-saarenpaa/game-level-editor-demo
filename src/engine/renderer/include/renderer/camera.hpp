#pragma once

#include "renderer/projection.hpp"
#include "renderer/renderer_types.hpp"

ViewProjectionInfo orbit_camera_to_view_info(const Camera* cam);

void               update_fly_camera(Camera*   camera,
                                     glm::vec2 move_input,
                                     glm::vec2 look_input,
                                     bool      is_camera_down,
                                     bool      is_camera_up,
                                     bool      is_camera_fast,
                                     float     dt);
ViewProjectionInfo fly_camera_to_view_info(const Camera* cam);
