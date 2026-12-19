#version 460
#extension GL_EXT_buffer_reference2      : require
#extension GL_EXT_scalar_block_layout    : require
#extension GL_ARB_gpu_shader_int64       : require

struct GridParams {
  mat4  inv_view_proj;
  vec4  camera_pos;
  vec4  axis_color_x;
  vec4  axis_color_z;
  vec4  major_color;
  vec4  minor_color;
  float plane_y;
  float grid_size;
  float major_every;
  float line_width_axis;
  float line_width_major;
  float line_width_minor;
  float fade_near;
  float fade_far;
  float viewport_w;
  float viewport_h;
};

layout(buffer_reference, scalar, buffer_reference_align = 16)
readonly buffer GridRoot { GridParams params; };

layout(push_constant) uniform PC { uint64_t root; } pc;

// layout(location = 0) out vec3 v_near_point;
// layout(location = 1) out vec3 v_far_point;

layout(location = 0) out vec2 v_ndc;

void main() {
  vec2 pos = vec2(float((gl_VertexIndex << 1) & 2),
                  float( gl_VertexIndex       & 2));
  vec2 ndc = pos * 2.0 - 1.0;

  v_ndc = ndc;              // stays in [-1,3]-ish range, but that's fine —
                             // it's not being unprojected before interpolation
  gl_Position = vec4(ndc, 0.0, 1.0);
}

// void main() {
//   GridRoot   data = GridRoot(pc.root);
//   GridParams p    = data.params;
//
//   // Fullscreen triangle: gl_VertexIndex 0,1,2 -> NDC (-1,-1),(3,-1),(-1,3)
//   vec2 pos = vec2(float((gl_VertexIndex << 1) & 2),
//                   float( gl_VertexIndex       & 2));
//   vec2 ndc = pos * 2.0 - 1.0;
//
//   // Unproject NDC at near/far depth to get the view ray endpoints.
//   vec4 near_h = p.inv_view_proj * vec4(ndc, 0.0, 1.0);
//   vec4 far_h  = p.inv_view_proj * vec4(ndc, 1.0, 1.0);
//
//   v_near_point = near_h.xyz / near_h.w;
//   v_far_point  = far_h.xyz  / far_h.w;
//
//   gl_Position = vec4(ndc, 0.0, 1.0);
// }
