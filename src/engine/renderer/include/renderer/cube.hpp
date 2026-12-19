#pragma once

#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

extern const MeshVertex cube_vertices[];
extern const uint32_t   cube_indices[];

void create_cube_mesh(MeshResource* mesh);

void get_cube_draw_primitive(uint32_t material_idx, MeshPrimitive* out);
