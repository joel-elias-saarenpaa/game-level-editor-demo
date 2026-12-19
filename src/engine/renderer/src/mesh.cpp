#include "renderer/mesh.hpp"

#include "renderer/vulkan.hpp"
#include "resources/resources.hpp"

void create_mesh_resources(Resources* r, RenderResources* rr) {
  ShaderResource* shader = get_shader(r, ASSET_SHADERS_MESH);
  rr->mesh_shader_ref    = &shader->vk_shader;

  RendererVkPipelineInfo mesh_pipeline_info = {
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
  vk_create_pipeline(&mesh_pipeline_info, &rr->mesh_pipeline);

  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &rr->frames[i];

    RendererVkBufferInfo buffer_info = {
        .data = NULL,
        .size = sizeof(MeshPrimitiveInstance) * MAX_RENDER_COMMANDS,
        .type = ENGINE_VK_BUFFER_DYNAMIC,
    };
    vk_create_buffer(&buffer_info, &frame->draw_instance_buffer);

    for (uint32_t i = 0; i < MAX_OPAQUE_BATCHES; i++) {
      DrawBatch* b = &frame->opaque_batches[i];

      RendererVkBufferInfo draw_buffer_info = {
          .data = NULL,
          .size = sizeof(MeshPrimitiveDrawInfo) * MAX_RENDER_COMMANDS,
          .type = ENGINE_VK_BUFFER_DYNAMIC,
      };
      vk_create_buffer(&draw_buffer_info, &b->draw_info_buffer);

      RendererVkBufferInfo indirect_cmd_buffer_info = {
          .data  = NULL,
          .size  = sizeof(VkDrawIndirectCommand) * MAX_RENDER_COMMANDS,
          .type  = ENGINE_VK_BUFFER_DYNAMIC,
          .flags = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
      };
      vk_create_buffer(&indirect_cmd_buffer_info, &b->indirect_cmds_buffer);
    }

    for (uint32_t i = 0; i < MAX_TRANSP_BATCHES; i++) {
      DrawBatch* b = &frame->transp_batches[i];

      RendererVkBufferInfo draw_buffer_info = {
          .data = NULL,
          .size = sizeof(MeshPrimitiveDrawInfo) * MAX_RENDER_COMMANDS,
          .type = ENGINE_VK_BUFFER_DYNAMIC,
      };
      vk_create_buffer(&draw_buffer_info, &b->draw_info_buffer);

      RendererVkBufferInfo indirect_cmd_buffer_info = {
          .data  = NULL,
          .size  = sizeof(VkDrawIndirectCommand) * MAX_RENDER_COMMANDS,
          .type  = ENGINE_VK_BUFFER_DYNAMIC,
          .flags = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
      };
      vk_create_buffer(&indirect_cmd_buffer_info, &b->indirect_cmds_buffer);
    }
  }
}

void destroy_mesh_resources(RenderResources* r) {
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &r->frames[i];

    for (uint32_t i = 0; i < MAX_OPAQUE_BATCHES; i++) {
      DrawBatch* b = &frame->opaque_batches[i];
      vk_destroy_buffer(&b->draw_info_buffer);
      vk_destroy_buffer(&b->indirect_cmds_buffer);
    }
    for (uint32_t i = 0; i < MAX_TRANSP_BATCHES; i++) {
      DrawBatch* b = &frame->transp_batches[i];
      vk_destroy_buffer(&b->draw_info_buffer);
      vk_destroy_buffer(&b->indirect_cmds_buffer);
    }

    vk_destroy_buffer(&frame->draw_instance_buffer);
  }

  vk_destroy_pipeline(&r->mesh_pipeline);
}

static VkCullModeFlags to_vk_cull(CullMode cull) {
  switch (cull) {
  case CULL_NONE:
    return VK_CULL_MODE_NONE;
  case CULL_BACK:
    return VK_CULL_MODE_BACK_BIT;
  case CULL_FRONT:
    return VK_CULL_MODE_FRONT_BIT;
  case CULL_COUNT:
    break;
  }
  ASSERT(false, "bad cull mode");
  return VK_CULL_MODE_BACK_BIT;
}

static VkPipelineColorBlendAttachmentState to_vk_blend(BlendMode blend) {
  VkPipelineColorBlendAttachmentState s = {};
  s.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  s.colorBlendOp   = VK_BLEND_OP_ADD;
  s.alphaBlendOp   = VK_BLEND_OP_ADD;

  switch (blend) {
  case BLEND_OPAQUE:
  case BLEND_MASK:
    s.blendEnable = VK_FALSE;
    return s;

  case BLEND_ALPHA:
    s.blendEnable         = VK_TRUE;
    s.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    s.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    s.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    s.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    return s;

  case BLEND_PREMULT:
    s.blendEnable         = VK_TRUE;
    s.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    s.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    s.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    s.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    return s;

  case BLEND_ADDITIVE:
    s.blendEnable         = VK_TRUE;
    s.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    s.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    s.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    s.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    return s;

  case BLEND_COUNT:
    break;
  }
  ASSERT(false, "bad blend mode");
  return s;
}

static VkFormat to_vk_color_format(ColorFormat f) {
  switch (f) {
  case COLOR_FMT_RGBA8_UNORM:
    return VK_FORMAT_R8G8B8A8_UNORM;
  case COLOR_FMT_RGBA8_SRGB:
    return VK_FORMAT_R8G8B8A8_SRGB;
  case COLOR_FMT_BGRA8_UNORM:
    return VK_FORMAT_B8G8R8A8_UNORM;
  case COLOR_FMT_BGRA8_SRGB:
    return VK_FORMAT_B8G8R8A8_SRGB;
  case COLOR_FMT_RGBA16F:
    return VK_FORMAT_R16G16B16A16_SFLOAT;
  case COLOR_FMT_COUNT:
    break;
  }
  ASSERT(false, "bad color format");
  return VK_FORMAT_UNDEFINED;
}

static VkFormat to_vk_depth_format(DepthFormat f) {
  switch (f) {
  case DEPTH_FMT_NONE:
    return VK_FORMAT_UNDEFINED;
  case DEPTH_FMT_D16:
    return VK_FORMAT_D16_UNORM;
  case DEPTH_FMT_D32:
    return VK_FORMAT_D32_SFLOAT;
  case DEPTH_FMT_D24_S8:
    return VK_FORMAT_D24_UNORM_S8_UINT;
  case DEPTH_FMT_D32_S8:
    return VK_FORMAT_D32_SFLOAT_S8_UINT;
  case DEPTH_FMT_COUNT:
    break;
  }
  ASSERT(false, "bad depth format");
  return VK_FORMAT_UNDEFINED;
}

// Reverse mappings: build the key from the actual render target formats
static ColorFormat from_vk_color_format(VkFormat f) {
  switch (f) {
  case VK_FORMAT_R8G8B8A8_UNORM:
    return COLOR_FMT_RGBA8_UNORM;
  case VK_FORMAT_R8G8B8A8_SRGB:
    return COLOR_FMT_RGBA8_SRGB;
  case VK_FORMAT_B8G8R8A8_UNORM:
    return COLOR_FMT_BGRA8_UNORM;
  case VK_FORMAT_B8G8R8A8_SRGB:
    return COLOR_FMT_BGRA8_SRGB;
  case VK_FORMAT_R16G16B16A16_SFLOAT:
    return COLOR_FMT_RGBA16F;
  default:
    break;
  }
  ASSERT(false, "unsupported color format");
  return COLOR_FMT_COUNT;
}

static DepthFormat from_vk_depth_format(VkFormat f) {
  switch (f) {
  case VK_FORMAT_UNDEFINED:
    return DEPTH_FMT_NONE;
  case VK_FORMAT_D16_UNORM:
    return DEPTH_FMT_D16;
  case VK_FORMAT_D32_SFLOAT:
    return DEPTH_FMT_D32;
  case VK_FORMAT_D24_UNORM_S8_UINT:
    return DEPTH_FMT_D24_S8;
  case VK_FORMAT_D32_SFLOAT_S8_UINT:
    return DEPTH_FMT_D32_S8;
  default:
    break;
  }
  ASSERT(false, "unsupported depth format");
  return DEPTH_FMT_COUNT;
}

static RendererVkPipelineInfo
make_mesh_pipeline_info(const RendererVkShader* shader,
                        MaterialPipelineKey     key) {
  RendererVkPipelineInfo info = {};

  info.shader    = shader;
  info.topology  = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  info.cull_mode = to_vk_cull(key.cull());
  info.blend     = to_vk_blend(key.blend());

  const bool has_depth = key.depth() != DEPTH_FMT_NONE;
  info.depth_test      = has_depth && key.depth_test;
  info.depth_write     = has_depth && key.depth_write;
  info.depth_compare   = VK_COMPARE_OP_LESS; // GREATER if reversed-Z
  info.depth_format    = to_vk_depth_format(key.depth());

  info.color_formats[0]  = to_vk_color_format(key.color());
  info.num_color_formats = 1;

  return info;
}

uint32_t get_or_create_mesh_pipeline(Renderer*           renderer,
                                     MaterialPipelineKey key) {
  RenderResources* resources = &renderer->resources;

  for (uint32_t i = 0; i < resources->num_cached_pipelines; i++) {
    MaterialPipelineKey cached_key = resources->cached_pipeline_keys[i];
    if (cached_key == key) {
      return i;
    }
  }

  uint32_t idx = renderer->resources.num_cached_pipelines++;
  ASSERT(idx < MAX_PIPELINES, "");

  // Cache pipeline
  ASSERT(resources->cached_pipelines[idx].vk_pipeline == VK_NULL_HANDLE,
         "VK_PIPELINE ALREADY EXISTS");
  RendererVkPipelineInfo mesh_pipeline_info =
      make_mesh_pipeline_info(resources->mesh_shader_ref, key);
  vk_create_pipeline(&mesh_pipeline_info, &resources->cached_pipelines[idx]);

  // Cache key
  resources->cached_pipeline_keys[idx] = key;

  return idx;
}

void render_mesh_primitive(Renderer* r, const MeshPrimitiveRenderInfo* info) {
  RenderResources::Frame* frame = &r->resources.frames[vk_get_frame_idx()];

  const uint32_t draw_idx = frame->num_draws++;
  if (draw_idx >= MAX_RENDER_COMMANDS) {
    LOG_WAR("DRAW_INFO_IDX >= MAX_RENDER_COMMANDS");
    return;
  }

  frame->draw_pipelines[draw_idx] =
      get_or_create_mesh_pipeline(r, info->pipeline_key);

  MeshPrimitiveInstance* primitive_instance = &frame->draw_instances[draw_idx];

  primitive_instance->mvp   = info->view_proj_m * info->model_m;
  primitive_instance->model = info->model_m;

  // mesh shader reads from frame->materials using primitive_instance->material_idx
  // each mesh gets an unique material instance
  uint32_t material_idx            = frame->num_materials++;
  frame->materials[material_idx]   = info->material;
  primitive_instance->material_idx = material_idx;

  primitive_instance->_pad = {0, 0, 0};

  MeshPrimitiveDrawInfo* draw_info = &frame->draw_infos[draw_idx];
  draw_info->vertices_ptr          = info->mesh->vk_vert_buf.vk_addr;
  draw_info->indices_ptr           = info->mesh->vk_idx_buf.vk_addr;
  draw_info->vertex_offset         = info->vertex_offset;
  draw_info->index_offset          = info->index_offset;
  draw_info->index_count           = info->index_count;
  draw_info->_pad                  = 0;
}

typedef struct {
  uint64_t instances_ptr;
  uint64_t materials_ptr;
  uint64_t draws_ptr;
} MeshRoot;
