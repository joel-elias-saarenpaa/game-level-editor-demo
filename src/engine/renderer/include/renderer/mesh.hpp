#pragma once

#include "resources/resource_types.hpp"

#include <glm/mat4x4.hpp>

void create_mesh_resources(Resources* r, RenderResources* rr);
void destroy_mesh_resources(RenderResources* r);

struct MeshPrimitiveRenderInfo {
  glm::mat4x4 view_proj_m;
  glm::mat4x4 model_m;

  MeshResource*       mesh;
  GPU_Material        material;
  MaterialPipelineKey pipeline_key;

  uint32_t vertex_offset;
  // uint32_t    vertex_count;
  uint32_t index_offset;
  uint32_t index_count;
};
void render_mesh_primitive(Renderer* r, const MeshPrimitiveRenderInfo* info);
