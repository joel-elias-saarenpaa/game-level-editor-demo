#include "renderer/cube.hpp"
#include "renderer/vulkan.hpp"
#include "resources/resource_types.hpp"

const MeshVertex cube_vertices[] = {
    // Front face (+Z)
    {.pos    = {-0.5f, -0.5f, 0.5f},
     .normal = {0.0f, 0.0f, 1.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {0.5f, -0.5f, 0.5f},
     .normal = {0.0f, 0.0f, 1.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {0.5f, 0.5f, 0.5f},
     .normal = {0.0f, 0.0f, 1.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {-0.5f, 0.5f, 0.5f},
     .normal = {0.0f, 0.0f, 1.0f},
     .uv     = {0.0f, 1.0f}},

    // Back face (-Z)
    {.pos    = {0.5f, -0.5f, -0.5f},
     .normal = {0.0f, 0.0f, -1.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {-0.5f, -0.5f, -0.5f},
     .normal = {0.0f, 0.0f, -1.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {-0.5f, 0.5f, -0.5f},
     .normal = {0.0f, 0.0f, -1.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {0.5f, 0.5f, -0.5f},
     .normal = {0.0f, 0.0f, -1.0f},
     .uv     = {0.0f, 1.0f}},

    // Left face (-X)
    {.pos    = {-0.5f, -0.5f, -0.5f},
     .normal = {-1.0f, 0.0f, 0.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {-0.5f, -0.5f, 0.5f},
     .normal = {-1.0f, 0.0f, 0.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {-0.5f, 0.5f, 0.5f},
     .normal = {-1.0f, 0.0f, 0.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {-0.5f, 0.5f, -0.5f},
     .normal = {-1.0f, 0.0f, 0.0f},
     .uv     = {0.0f, 1.0f}},

    // Right face (+X)
    {.pos    = {0.5f, -0.5f, 0.5f},
     .normal = {1.0f, 0.0f, 0.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {0.5f, -0.5f, -0.5f},
     .normal = {1.0f, 0.0f, 0.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {0.5f, 0.5f, -0.5f},
     .normal = {1.0f, 0.0f, 0.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {0.5f, 0.5f, 0.5f},
     .normal = {1.0f, 0.0f, 0.0f},
     .uv     = {0.0f, 1.0f}},

    // Top face (+Y)
    {.pos    = {-0.5f, 0.5f, 0.5f},
     .normal = {0.0f, 1.0f, 0.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {0.5f, 0.5f, 0.5f},
     .normal = {0.0f, 1.0f, 0.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {0.5f, 0.5f, -0.5f},
     .normal = {0.0f, 1.0f, 0.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {-0.5f, 0.5f, -0.5f},
     .normal = {0.0f, 1.0f, 0.0f},
     .uv     = {0.0f, 1.0f}},

    // Bottom face (-Y)
    {.pos    = {-0.5f, -0.5f, -0.5f},
     .normal = {0.0f, -1.0f, 0.0f},
     .uv     = {0.0f, 0.0f}},
    {.pos    = {0.5f, -0.5f, -0.5f},
     .normal = {0.0f, -1.0f, 0.0f},
     .uv     = {1.0f, 0.0f}},
    {.pos    = {0.5f, -0.5f, 0.5f},
     .normal = {0.0f, -1.0f, 0.0f},
     .uv     = {1.0f, 1.0f}},
    {.pos    = {-0.5f, -0.5f, 0.5f},
     .normal = {0.0f, -1.0f, 0.0f},
     .uv     = {0.0f, 1.0f}},
};

const uint32_t cube_indices[] = {
    // Front face (+Z)
    0,
    2,
    3,
    0,
    1,
    2,
    // Back face (-Z)
    4,
    6,
    7,
    4,
    5,
    6,
    // Left face (-X)
    8,
    10,
    11,
    8,
    9,
    10,
    // Right face (+X)
    12,
    14,
    15,
    12,
    13,
    14,
    // Top face (+Y)
    16,
    18,
    19,
    16,
    17,
    18,
    // Bottom face (-Y)
    20,
    22,
    23,
    20,
    21,
    22,
};

void create_cube_mesh(MeshResource* mesh) {
  RendererVkBufferInfo cube_vert_info = {
      .data = cube_vertices,
      .size = sizeof(cube_vertices),
      .type = ENGINE_VK_BUFFER_STATIC,
  };
  vk_create_buffer(&cube_vert_info, &mesh->vk_vert_buf);

  RendererVkBufferInfo cube_indices_info = {
      .data = cube_indices,
      .size = sizeof(cube_indices),
      .type = ENGINE_VK_BUFFER_STATIC,
  };
  vk_create_buffer(&cube_indices_info, &mesh->vk_idx_buf);

  mesh->num_indices = 36;
}

void get_cube_draw_primitive(uint32_t material_idx, MeshPrimitive* out) {
  uint32_t vertex_offset = 0; // Starts at the beginning of the vertex buffer
  uint32_t vertex_count  = static_cast<uint32_t>(std::size(
      cube_vertices)); // or sizeof(cube_vertices) / sizeof(cube_vertices[0])

  uint32_t index_offset = 0; // Starts at the beginning of the index buffer
  uint32_t index_count  = static_cast<uint32_t>(std::size(
      cube_indices)); // or sizeof(cube_indices) / sizeof(cube_indices[0])

  *out = {
      .material_idx  = material_idx,
      .vertex_offset = vertex_offset,
      .vertex_count  = vertex_count,
      .index_offset  = index_offset,
      .index_count   = index_count,
  };
}
