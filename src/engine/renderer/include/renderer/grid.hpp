#pragma once

#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

void create_grid_resources(Resources* r, RenderResources* rr);
void destroy_grid_resources(RenderResources* r);

struct GridRenderInfo {
  glm::mat4 view;
  glm::mat4 proj;
  glm::vec3 camera_pos;

  // Tunables — defaults match the shader header.
  float plane_y          = 0.0f;
  float grid_size        = 0.5f;
  float major_every      = 8.0f;
  float line_width_axis  = 0.04f;
  float line_width_major = 0.025f;
  float line_width_minor = 0.012f;
  float fade_near        = 30.0f;
  float fade_far         = 120.0f;

  glm::vec4 axis_color_x = glm::vec4(0.90f, 0.25f, 0.30f, 1.00f);
  glm::vec4 axis_color_z = glm::vec4(0.30f, 0.55f, 0.90f, 1.00f);
  glm::vec4 major_color  = glm::vec4(0.42f, 0.47f, 0.55f, 0.55f);
  glm::vec4 minor_color  = glm::vec4(0.35f, 0.40f, 0.48f, 0.22f);
};
void render_grid(Renderer* r, GridRenderInfo* info);
