#include "renderer/render_debug.hpp"

#include "renderer/vulkan.hpp"
#include "resources/resources.hpp"

void create_debug_resources(Resources* r, RenderResources* rr) {
  ShaderResource* shader = get_shader(r, ASSET_SHADERS_DEBUG);

  RendererVkPipelineInfo debug_line_pipeline_info = {
      .shader    = &shader->vk_shader,
      .topology  = VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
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
      .depth_compare     = VK_COMPARE_OP_LESS,
      .color_formats     = {VK_FORMAT_R8G8B8A8_UNORM}, // Standard depth compare
      .num_color_formats = 1,
      .depth_format      = VK_FORMAT_D32_SFLOAT,
  };
  vk_create_pipeline(&debug_line_pipeline_info, &rr->debug_line_pipeline);

  RendererVkPipelineInfo debug_tri_pipeline_info = {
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
      .depth_compare     = VK_COMPARE_OP_LESS,
      .color_formats     = {VK_FORMAT_R8G8B8A8_UNORM},
      .num_color_formats = 1,
      .depth_format      = VK_FORMAT_D32_SFLOAT,
  };
  vk_create_pipeline(&debug_tri_pipeline_info, &rr->debug_triagle_pipeline);

  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &rr->frames[i];

    RendererVkBufferInfo debug_line_vert_buffer_info = {
        .data = NULL,
        .size = sizeof(DebugLineVertex) * MAX_DEBUG_LINE_VERTS,
        .type = ENGINE_VK_BUFFER_DYNAMIC,
    };
    vk_create_buffer(&debug_line_vert_buffer_info,
                     &frame->debug.line_vertex_buffer);

    RendererVkBufferInfo debug_tri_vert_buffer_info = {
        .data = NULL,
        .size = sizeof(DebugTriangleVertex) * MAX_DEBUG_TRI_VERTS,
        .type = ENGINE_VK_BUFFER_DYNAMIC,
    };
    vk_create_buffer(&debug_tri_vert_buffer_info,
                     &frame->debug.triangle_vertex_buffer);
  }
}

void destroy_debug_resources(RenderResources* r) {
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &r->frames[i];
    vk_destroy_buffer(&frame->debug.line_vertex_buffer);
    vk_destroy_buffer(&frame->debug.triangle_vertex_buffer);
  }

  // vk_destroy_shader(&r->debug_shader);
  vk_destroy_pipeline(&r->debug_line_pipeline);
  vk_destroy_pipeline(&r->debug_triagle_pipeline);
}

void render_debug_data(Renderer* r, glm::mat4x4 view_proj) {
  const uint32_t          frame_idx = vk_get_frame_idx();
  RenderResources::Frame* frame     = &r->resources.frames[frame_idx];

  frame->debug.render          = true;
  frame->debug.debug_view_proj = view_proj;
}
