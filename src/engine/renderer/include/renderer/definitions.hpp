#pragma once

#define PREVIEW_SIZE_PX 128
#define PREVIEW_PADDING 1.15f // 15% margin around the mesh

#define FRAMES_IN_FLIGHT 2
#define MAX_SWAPCHAIN_IMAGES 8

#define MAX_IMAGES 128
#define MAX_VIEWS 128
#define MAX_SAMPLERS 128

#define MAX_MESHES 128
#define MAX_VERTICES_PER_MESH 16384
#define MAX_INDICES_PER_MESH 16384

#define MAX_SHADERS 128
#define MAX_PIPELINES 128

#define MAX_MESH_PRIMITIVE_INSTANCES 16384 // per frame
#define MAX_MESH_PRIMITIVES_PER_MESH 32
#define MAX_RENDER_COMMANDS 128

#define MAX_MATERIALS MAX_MESH_PRIMITIVE_INSTANCES // per frame
#define MAX_MATERIAL_PARAMS 32
#define INVALID_MATERIAL_HASH 0

#define MAX_DEBUG_LINE_VERTS 65536
#define MAX_DEBUG_TRI_VERTS 65536

// pass separates opaque/transparent into contiguous regions
// they never interleave with each other in the sorted array.
#define BATCH_KEY_MASK 0xFFFFFFFF00000000ULL

#define MAX_OPAQUE_BATCHES 128
#define MAX_TRANSP_BATCHES 128
