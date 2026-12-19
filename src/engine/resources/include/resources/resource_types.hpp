#pragma once

#include "asset_registry/asset_registry.hpp"
#include "core/data_structures.hpp"
#include "physics/physics.hpp"
#include "renderer/renderer_types.hpp"

// Mesh GPU Primitive dedup
// Material dedup
// Texture Sampler Dedup
// Texture Dedup?

struct ImageResource {
  PoolHandle     handle;
  asset_image_id enum_id; // referenced by code
  const char*    str_id;  // referenced by other serialized resources

  RendererVkImage vk_image;
  RendererVkView  vk_view;

  uint32_t width;
  uint32_t height;
  uint32_t channels;
};

struct ShaderResource {
  PoolHandle      handle;
  asset_shader_id enum_id; // referenced by code
  const char*     str_id;  // referenced by other serialized resources

  RendererVkShader vk_shader;
};

struct MeshResource {
  PoolHandle handle;
  // asset_gltf_id enum_id; // meshes are sub-objects from gltf-files
  char str_id[64]; // referenced by other serialized resources

  RendererVkBuffer vk_vert_buf;
  uint32_t         num_vertices;
  RendererVkBuffer vk_idx_buf;
  uint32_t         num_indices; // 0 = no idx buffer

  MeshPrimitive primitives[MAX_MESH_PRIMITIVES_PER_MESH];
  uint32_t      num_primitives;

  glm::vec3 bbox_min, bbox_max;

  PhysicsBody physics_body;
  bool        is_physics_body_dynamic = false;

#if DEBUG
  VkDescriptorSet preview_imgui_tex = VK_NULL_HANDLE;
  RendererVkImage preview_vk_image;
  RendererVkView  preview_vk_view;
  uint32_t        preview_width_px;
  uint32_t        preview_height_px;
  const uint32_t  preview_channels = 4;
  uint64_t        preview_root_gpu_addr;
#endif
};

struct MaterialResource {
  PoolHandle handle;
  // asset_mesh_id enum_id; // referenced by code
  const char* str_id; // referenced by other serialized resources

  asset_shader_id shader_id;
  GPU_Material    gpu_material;
};

struct Resources {
  Pool<ImageResource, MAX_IMAGES>       image_pool;
  Pool<ShaderResource, MAX_SHADERS>     shader_pool;
  Pool<MeshResource, MAX_MESHES>        mesh_pool;
  Pool<MaterialResource, MAX_MATERIALS> material_pool;

  // Engine defaults (no asset_*_id)
  MeshResource*     cube_mesh;
  MaterialResource* default_material;
};
