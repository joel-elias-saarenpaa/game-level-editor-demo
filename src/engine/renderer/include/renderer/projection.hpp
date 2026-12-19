#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

glm::mat4x4 get_ui_proj_m(uint32_t window_w, uint32_t window_h);
glm::mat4x4 get_ui_view_m(void);

typedef struct {
  glm::vec3 pos, fwd, up;
} ViewProjectionInfo;
glm::mat4x4 get_view_m(const ViewProjectionInfo* info);

typedef struct {
  float width;
  float height;
  float clip_near;
  float clip_far;
  float view_height;
} OrthographicProjectionInfo;
glm::mat4x4 get_ortho_proj_m(const OrthographicProjectionInfo* info);

typedef struct {
  float width;
  float height;
  float clip_near;
  float clip_far;
  float fovy_deg;
} PerspectiveProjectionInfo;
glm::mat4x4 get_persp_proj_m(const PerspectiveProjectionInfo* info);

glm::mat4x4 get_glm_mvp(glm::mat4x4 model, glm::mat4x4 view, glm::mat4x4 proj);
