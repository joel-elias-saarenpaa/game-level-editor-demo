#include "renderer/materials.hpp"
#include "renderer/vulkan.hpp"

void create_material_resources(RenderResources* r) {
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &r->frames[i];

    RendererVkBufferInfo material_buffer_info = {
        .data = NULL,
        .size = sizeof(GPU_Material) * MAX_MATERIALS,
        .type = ENGINE_VK_BUFFER_DYNAMIC,
    };
    vk_create_buffer(&material_buffer_info, &frame->material_buffer);

    for (size_t i = 0; i < MAX_MATERIALS; i++) {
      frame->materials[i]      = {};
      frame->materials[i].type = MATERIAL_TYPE_NONE;
    }
    frame->num_materials = 0;
  }
}

void destroy_material_resources(RenderResources* r) {
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    RenderResources::Frame* frame = &r->frames[i];
    vk_destroy_buffer(&frame->material_buffer);
  }
}
