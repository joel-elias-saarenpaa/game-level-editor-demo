#version 460

#extension GL_EXT_buffer_reference2        : require
#extension GL_EXT_scalar_block_layout      : require
#extension GL_ARB_gpu_shader_int64         : require
#extension GL_ARB_shader_draw_parameters   : require

struct DebugVertex {
    vec3 pos;
    uint color;   // packed RGBA8
};

layout(buffer_reference, scalar, buffer_reference_align = 4) readonly buffer DebugVertexBuffer {
    DebugVertex verts[];
};

layout(buffer_reference, scalar, buffer_reference_align = 8)
readonly buffer DebugRoot {
  mat4 viewProj;
  uint64_t vertices_ptr;
};
layout(push_constant) uniform PC { uint64_t root; } pc;

layout(location = 0) out vec4 fragColor;

void main() {
  DebugRoot data = DebugRoot(pc.root);
  DebugVertexBuffer vb = DebugVertexBuffer(data.vertices_ptr);
  DebugVertex v = vb.verts[gl_VertexIndex];

  gl_Position = data.viewProj * vec4(v.pos, 1.0);

  // Unpack color (0xRRGGBBAA) to vec4
  fragColor = vec4(
      float((v.color >> 24) & 0xFF) / 255.0,
      float((v.color >> 16) & 0xFF) / 255.0,
      float((v.color >> 8)  & 0xFF) / 255.0,
      float(v.color & 0xFF) / 255.0
  );
}
