#version 460
#extension GL_EXT_buffer_reference2        : require
#extension GL_EXT_scalar_block_layout      : require
#extension GL_ARB_gpu_shader_int64         : require
#extension GL_ARB_shader_draw_parameters   : require

layout(buffer_reference, scalar, buffer_reference_align = 4)
readonly buffer IndexBuffer { uint idx[]; };

#define VERTEX_STRIDE 32ul
layout(buffer_reference, scalar, buffer_reference_align = 4)
readonly buffer MeshVertex { float pos[3]; float normal[3]; float uv[2]; };

layout(buffer_reference, scalar, buffer_reference_align = 16)
readonly buffer PreviewMeshRoot {
  mat4 mvp;
  mat4 model;
  uint64_t vertices_ptr;
  uint64_t indices_ptr;
  uint     vertex_offset;
  uint     index_offset;
  uint     index_count;
  float    time;
};

layout(push_constant) uniform PC { uint64_t root; } pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec3 v_wpos;

void main() {
  PreviewMeshRoot data = PreviewMeshRoot(pc.root);

  // vertexCount in the indirect command == di.index_count, so this
  // should always hold; guard kept cheap in case of a bad draw entry.
  uint local_idx = uint(gl_VertexIndex);
  if (local_idx >= data.index_count) {
    gl_Position = vec4(0.0);
    return;
  }

  IndexBuffer ib = IndexBuffer(data.indices_ptr);
  uint vi = ib.idx[data.index_offset + local_idx] + data.vertex_offset;

  MeshVertex v = MeshVertex(data.vertices_ptr + uint64_t(vi) * VERTEX_STRIDE);

  vec4 vpos = vec4(v.pos[0], v.pos[1], v.pos[2], 1.0);
  gl_Position = data.mvp * vpos;
  v_wpos = (data.model * vpos).xyz; 

  mat3 normal_matrix = transpose(inverse(mat3(data.model)));
  v_normal = normalize(normal_matrix * vec3(v.normal[0], v.normal[1], v.normal[2]));
  v_uv = vec2(v.uv[0], v.uv[1]);

}
