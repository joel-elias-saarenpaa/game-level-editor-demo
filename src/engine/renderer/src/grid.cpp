#include "renderer/grid.hpp"

#include "renderer/vulkan.hpp"
#include "resources/resources.hpp"

void create_grid_resources(Resources* r, RenderResources* rr) {
  ShaderResource* shader = get_shader(r, ASSET_SHADERS_GRID);

  RendererVkPipelineInfo grid_pipeline_info = {
      .shader    = &shader->vk_shader,
      .topology  = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
      .cull_mode = VK_CULL_MODE_NONE,
      .blend =
          {
              .blendEnable         = VK_TRUE,
              .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
              .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
              .colorBlendOp        = VK_BLEND_OP_ADD,
              .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
              .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
              .alphaBlendOp        = VK_BLEND_OP_ADD,
              .colorWriteMask =
                  VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                  VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
          },
      .depth_test        = true,  // transparent pass = true
      .depth_write       = false, // transparent pass = false
      .depth_compare     = VK_COMPARE_OP_LESS_OR_EQUAL,
      .color_formats     = {VK_FORMAT_R8G8B8A8_UNORM},
      .num_color_formats = 1,
      .depth_format      = VK_FORMAT_D32_SFLOAT,
  };
  vk_create_pipeline(&grid_pipeline_info, &rr->grid_pipeline);
}

void destroy_grid_resources(RenderResources* r) {
  vk_destroy_pipeline(&r->grid_pipeline);
}

// Must match the GLSL GridParams exactly under scalar block layout.
// Layout: mat4 (64) + 6 * vec4 (96) + 8 * float (32) = 192 bytes, 16-aligned.
struct GridParams {
  glm::mat4 inv_view_proj;
  glm::mat4 view_proj;
  glm::vec4 camera_pos;
  glm::vec4 axis_color_x;
  glm::vec4 axis_color_z;
  glm::vec4 major_color;
  glm::vec4 minor_color;
  float     plane_y;
  float     grid_size;
  float     major_every;
  float     line_width_axis;
  float     line_width_major;
  float     line_width_minor;
  float     fade_near;
  float     fade_far;
  float     viewport_w;
  float     viewport_h;
};

void render_grid(Renderer* r, GridRenderInfo* info) {
  RenderResources::Frame* frame     = &r->resources.frames[vk_get_frame_idx()];
  RenderResources*        resources = &r->resources;
  (void)frame; // unused for now; the draw pass reads editor.grid_addr

  // 16-byte alignment: glm::mat4 / glm::vec4 are alignas(16).
  VkBumpAlloc alloc  = vk_bump_alloc(sizeof(GridParams), 16);
  GridParams* params = (GridParams*)alloc.cpu_ptr;

  params->inv_view_proj    = glm::inverse(info->proj * info->view);
  params->view_proj        = info->proj * info->view;
  params->camera_pos       = glm::vec4(info->camera_pos, 1.0f);
  params->axis_color_x     = info->axis_color_x;
  params->axis_color_z     = info->axis_color_z;
  params->major_color      = info->major_color;
  params->minor_color      = info->minor_color;
  params->plane_y          = info->plane_y;
  params->grid_size        = info->grid_size;
  params->major_every      = info->major_every;
  params->line_width_axis  = info->line_width_axis;
  params->line_width_major = info->line_width_major;
  params->line_width_minor = info->line_width_minor;
  params->fade_near        = info->fade_near;
  params->fade_far         = info->fade_far;
  params->viewport_w       = r->last_sc_extent.width;
  params->viewport_h       = r->last_sc_extent.height;

#if DEBUG
  resources->editor.grid_addr    = alloc.gpu_addr;
  resources->editor.is_draw_grid = true;
#endif
}
