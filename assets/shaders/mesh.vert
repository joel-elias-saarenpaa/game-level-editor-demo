#version 460
#extension GL_EXT_buffer_reference2        : require
#extension GL_EXT_scalar_block_layout      : require
#extension GL_ARB_gpu_shader_int64         : require
#extension GL_ARB_shader_draw_parameters   : require

struct MeshPrimitiveInstance {
  mat4 mvp;
  mat4 model;
  uint material_idx;
  vec3 _pad;
};

layout(buffer_reference, scalar, buffer_reference_align = 16)
readonly buffer MeshBuffer { MeshPrimitiveInstance meshes[]; };

layout(buffer_reference, scalar, buffer_reference_align = 4)
readonly buffer IndexBuffer { uint idx[]; };

#define VERTEX_STRIDE 32ul
layout(buffer_reference, scalar, buffer_reference_align = 4)
readonly buffer MeshVertex { float pos[3]; float normal[3]; float uv[2]; };

// One entry per draw call (per unique mesh), indexed by gl_DrawIDARB.
// This replaces the old per-instance vertex/index offset fields.
struct DrawInfo {
  uint64_t vertices_ptr;
  uint64_t indices_ptr;
  uint     vertex_offset;
  uint     index_offset;
  uint     index_count;
  uint     _pad;   // keep 32 bytes total, 8-byte aligned
};

layout(buffer_reference, scalar, buffer_reference_align = 8)
readonly buffer DrawInfoBuffer { DrawInfo draws[]; };

layout(buffer_reference, scalar, buffer_reference_align = 8)
readonly buffer MeshRoot {
  uint64_t instances_ptr;
  uint64_t materials_ptr;
  uint64_t draws_ptr;
};

layout(push_constant) uniform PC { uint64_t root; } pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec3 v_normal;
layout(location = 2) flat out uint v_material_idx;

void main() {
  MeshRoot data = MeshRoot(pc.root);

  DrawInfoBuffer db = DrawInfoBuffer(data.draws_ptr);
  DrawInfo       di = db.draws[gl_DrawIDARB];

  MeshBuffer mb = MeshBuffer(data.instances_ptr);
  MeshPrimitiveInstance m = mb.meshes[gl_InstanceIndex];

  // vertexCount in the indirect command == di.index_count, so this
  // should always hold; guard kept cheap in case of a bad draw entry.
  uint local_idx = uint(gl_VertexIndex);
  if (local_idx >= di.index_count) {
    gl_Position = vec4(0.0);
    return;
  }

  IndexBuffer ib = IndexBuffer(di.indices_ptr);
  uint vi = ib.idx[di.index_offset + local_idx] + di.vertex_offset;

  MeshVertex v = MeshVertex(di.vertices_ptr + uint64_t(vi) * VERTEX_STRIDE);
  gl_Position = m.mvp * vec4(v.pos[0], v.pos[1], v.pos[2], 1.0);

  mat3 normal_matrix = transpose(inverse(mat3(m.model)));
  v_normal = normalize(normal_matrix * vec3(v.normal[0], v.normal[1], v.normal[2]));

  v_uv           = vec2(v.uv[0], v.uv[1]);
  v_material_idx = m.material_idx;
}
