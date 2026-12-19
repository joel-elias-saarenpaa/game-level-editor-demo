#pragma once

#include <glm/glm.hpp>

struct Transform {
  glm::mat4x4 computed_matrix;
  glm::vec3   local_position      = {0.0f, 0.0f, 0.0f};
  glm::vec3   local_euler_degrees = {0.0f, 0.0f, 0.0f};
  glm::vec3   local_scale         = {1.0f, 1.0f, 1.0f};
};
