#include "renderer/render_passes.hpp"
#include "renderer/vulkan.hpp"

void create_render_pass_resources(RenderResources* r, uint32_t w, uint32_t h) {
  const VkFormat depth_format = VK_FORMAT_D32_SFLOAT;

  RendererVkImageInfo depth_image_info = {
      .data   = NULL,         // No initial data
      .size   = 0,            // Will be calculated from dimensions
      .width  = w,            // Must match your render target width
      .height = h,            // Must match your render target height
      .format = depth_format, // Depth format, not R8_UNORM!
  };
  vk_create_depth_image(&depth_image_info, &r->depth_image);

  RendererVkViewInfo depth_view_info = {
      .img    = &r->depth_image,
      .format = depth_format, // Must match image format
  };
  vk_create_depth_view(&depth_view_info, &r->depth_view);

  r->depth_extent = (VkExtent2D){w, h};
}

void destroy_render_pass_resources(RenderResources* r) {
  vk_destroy_depth_image(&r->depth_image);
  vk_destroy_depth_view(&r->depth_view);
}

void recreate_render_pass_resources(RenderResources* r,
                                    uint32_t         w,
                                    uint32_t         h) {
  destroy_render_pass_resources(r);
  create_render_pass_resources(r, w, h);
}
