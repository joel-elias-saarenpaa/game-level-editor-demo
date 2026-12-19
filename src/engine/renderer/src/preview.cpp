#include "renderer/preview.hpp"

#include "renderer/vulkan.hpp"
#include "resources/resources.hpp"

void create_preview_resources(Resources* r, RenderResources* rr) {
  ShaderResource* shader = get_shader(r, ASSET_SHADERS_PREVIEW);

  RendererVkPipelineInfo pipeline_info = {
      .shader    = &shader->vk_shader,
      .topology  = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
      .cull_mode = VK_CULL_MODE_NONE,
      .blend =
          {
              .blendEnable = VK_FALSE,
              .colorWriteMask =
                  VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                  VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
          },
      .depth_test        = true, // Must match depth buffer format
      .depth_write       = true,
      .depth_compare     = VK_COMPARE_OP_LESS,
      .color_formats     = {VK_FORMAT_R8G8B8A8_UNORM}, // Standard depth compare
      .num_color_formats = 1,
      .depth_format      = VK_FORMAT_D32_SFLOAT,
  };
  vk_create_pipeline(&pipeline_info, &rr->preview_pipeline);

  RendererVkImageInfo depth_info = {
      .width  = PREVIEW_SIZE_PX,
      .height = PREVIEW_SIZE_PX,
      .format = VK_FORMAT_D32_SFLOAT,
  };
  vk_create_depth_image(&depth_info, &rr->preview_depth_image);
  RendererVkViewInfo dv = {.img    = &rr->preview_depth_image,
                           .format = VK_FORMAT_D32_SFLOAT};
  vk_create_depth_view(&dv, &rr->preview_depth_view);
}

void destroy_preview_resources(RenderResources* r) {
  vk_destroy_pipeline(&r->preview_pipeline);

  vk_destroy_depth_view(&r->preview_depth_view);
  vk_destroy_depth_image(&r->preview_depth_image);
}
