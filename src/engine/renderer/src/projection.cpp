#include "renderer/projection.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

glm::mat4 get_ui_proj_m(uint32_t w, uint32_t h) {
  // Pixel-space orthographic: (0,0) = top-left of the screen,
  // (width,height) = bottom-right.
  return glm::orthoRH_ZO(0.0f, static_cast<float>(w), // left, right
                         0.0f, static_cast<float>(h), // bottom, top
                         -1.0f, 1.0f                  // near, far
  );
}

glm::mat4 get_ui_view_m(void) {
  return glm::mat4(1.0f);
}

glm::mat4 get_glm_mvp(glm::mat4 model, glm::mat4 view, glm::mat4 proj) {
  // GLM uses standard operator* for matrix multiplication (Column-Major order)
  return proj * view * model;
}

glm::mat4 get_view_m(const ViewProjectionInfo* info) {
  glm::vec3 center = info->pos + info->fwd;
  return glm::lookAtRH(info->pos, center, info->up);
}

glm::mat4 get_ortho_proj_m(const OrthographicProjectionInfo* info) {
  float aspect     = info->width / info->height;
  float view_width = info->view_height * aspect;

  float left   = -view_width / 2.0f;
  float right  = view_width / 2.0f;
  float bottom = -info->view_height / 2.0f;
  float top    = info->view_height / 2.0f;

  glm::mat4 proj = glm::orthoRH_ZO(left, right, bottom, top, info->clip_near,
                                   info->clip_far);

  // Vulkan Y-flip (if enabled):
  proj[1][1] *= -1.0f;

  return proj;
}

glm::mat4 get_persp_proj_m(const PerspectiveProjectionInfo* info) {
  float aspect =
      static_cast<float>(info->width) / static_cast<float>(info->height);
  float fovy_rad = glm::radians(info->fovy_deg);

  glm::mat4 proj =
      glm::perspectiveRH_ZO(fovy_rad, aspect, info->clip_near, info->clip_far);

  // Vulkan NDC has +Y pointing down, flip column 1 row 1 to compensate
  proj[1][1] *= -1.0f;

  return proj;
}
