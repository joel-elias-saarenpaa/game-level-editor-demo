#version 460
#extension GL_EXT_buffer_reference2      : require
#extension GL_EXT_scalar_block_layout    : require
#extension GL_ARB_gpu_shader_int64       : require

struct GridParams {
  mat4  inv_view_proj;
  mat4  view_proj; 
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

// layout(location = 0) in  vec3 v_near_point;
// layout(location = 1) in  vec3 v_far_point;
layout(location = 0) out vec4 frag_color;

layout(location = 0) in vec2 v_ndc;

// Anti-aliased grid layer.
//
//   uv        : world-space coordinate on the plane (xz)
//   cell_size : cell size in world units
//   line_w    : desired line width in world units
//
// Returns coverage in [0, 1] for this pixel.
// Technique from Ben Golus, "The Best Darn Grid Shader (Yet)":
// fwidth-based AA plus saturate(line_w / draw_w) so distant cells converge
// to their average coverage instead of saturating to full line color.
// float grid_layer(vec2 uv, float cell_size, float line_w) {
//   vec2 cell_uv = uv / cell_size;
//
//   // Per-axis derivatives. These diverge dramatically at grazing angles:
//   // one axis becomes huge (looking along the lines), the other stays small.
//   vec2 deriv = fwidth(cell_uv);
//
//   // Distance to nearest line, per-axis.
//   vec2 dist_to_line = abs(fract(cell_uv - 0.5) - 0.5);
//
//   // Half-width in cell units.
//   float half_w_cells = (line_w * 0.5) / cell_size;
//
//   // Per-axis draw width: never thinner than the pixel footprint.
//   vec2 draw_w = max(vec2(half_w_cells), deriv);
//
//   // Per-axis AA.
//   vec2 line_aa = deriv * 0.5;
//
//   // Per-axis coverage. Ascending edges everywhere.
//   vec2 lines = 1.0 - smoothstep(draw_w - line_aa, draw_w + line_aa, dist_to_line);
//
//   // Per-axis convergence to average coverage. Only kicks in when the
//   // pixel footprint exceeds the cell — i.e. at distance or at grazing.
//   lines = mix(lines, vec2(half_w_cells),
//               clamp(deriv * 2.0 - 1.0, 0.0, 1.0));
//
//   return max(lines.x, lines.y);
// }

// line_width_px: desired on-screen thickness, in pixels — constant from any angle.
float grid_layer(vec2 uv, float cell_size, float line_width_px) {
  vec2 cell_uv = uv / cell_size;
  vec2 deriv   = fwidth(cell_uv);              // cell-units covered per pixel, per axis
  vec2 dist    = abs(fract(cell_uv - 0.5) - 0.5);

  // Half-width in cell units so the line is always `line_width_px` pixels
  // wide on screen, regardless of view angle — this is the key change.
  vec2 half_w = deriv * (line_width_px * 0.5);
  vec2 aa     = deriv * 0.5;

  vec2 lines = 1.0 - smoothstep(half_w - aa, half_w + aa, dist);

  // Still needed: once line spacing itself goes sub-pixel (deriv > 1 cell),
  // converge to average coverage to avoid moiré/aliasing near the horizon.
  vec2 duty = clamp(half_w * 2.0, 0.0, 1.0);
  lines = mix(lines, duty, clamp(deriv - 1.0, 0.0, 1.0));

  return max(lines.x, lines.y);
}

// Coverage of a single line running along a world axis.
//   coord      : signed distance from the axis, world units
//   half_width : half the line width, world units
// float axis_line(float coord, float half_width) {
//   float aa = fwidth(coord);
//   return 1.0 - smoothstep(half_width - aa, half_width + aa, abs(coord));
// }
float axis_line(float coord, float width_px) {
  float deriv  = fwidth(coord);
  float half_w = deriv * (width_px * 0.5);
  float aa     = deriv * 0.5;
  return 1.0 - smoothstep(half_w - aa, half_w + aa, abs(coord));
}

void main() {
  GridRoot   data = GridRoot(pc.root);
  GridParams p    = data.params;

  vec4 near_h = p.inv_view_proj * vec4(v_ndc, 0.0, 1.0);
  vec4 far_h  = p.inv_view_proj * vec4(v_ndc, 1.0, 1.0);

  vec3 v_near_point = near_h.xyz / near_h.w;
  vec3 v_far_point  = far_h.xyz  / far_h.w;

  float denom = v_far_point.y - v_near_point.y;

  // avoid div-by-zero without branching before derivative use
  float safe_denom = abs(denom) < 1e-6
      ? (denom >= 0.0 ? 1e-6 : -1e-6)
      : denom;

  float t = (p.plane_y - v_near_point.y) / safe_denom;
  float t_safe = max(t, 0.0); // clamp instead of discarding

  vec3 world_pos = v_near_point + t_safe * (v_far_point - v_near_point);
  vec2 uv        = world_pos.xz;

  // frag_color = vec4(fract(world_pos.xz * 0.1), 0.0, 1.0);
  // return;

  float dist = length(world_pos - p.camera_pos.xyz);
  float fade = 1.0 - clamp((dist - p.fade_near) / (p.fade_far - p.fade_near), 0.0, 1.0);

  // --- all fwidth-using work happens here, unconditionally ---
  // float minor  = grid_layer(uv, p.grid_size,                 p.line_width_minor);
  // float major  = grid_layer(uv, p.grid_size * p.major_every, p.line_width_major);
  // float axis_x = axis_line(uv.y, p.line_width_axis * 0.5);
  // float axis_z = axis_line(uv.x, p.line_width_axis * 0.5);
  float minor  = grid_layer(uv, p.grid_size,                 0.5 /* px */);
  float major  = grid_layer(uv, p.grid_size * p.major_every, 1.0 /* px */);
  float axis_x = axis_line(uv.y, 1.0 /* px */);
  float axis_z = axis_line(uv.x, 1.0 /* px */);

  // Combined axis coverage, used to mask the grid out from underneath.
  float axis_cov = max(axis_x, axis_z);

  float minor_a = minor * p.minor_color.a * (1.0 - axis_cov);
  float major_a = major * p.major_color.a * (1.0 - axis_cov);
  float axis_z_a = axis_z * p.axis_color_z.a;
  float axis_x_a = axis_x * p.axis_color_x.a;

  // Composite in priority order: minor, major, then axes on top.
  vec3  best_c = p.minor_color.rgb;
  float best_a = minor_a;

  float a;
  a = major_a;  best_c = mix(best_c, p.major_color.rgb,  a); best_a = a + best_a * (1.0 - a);
  a = axis_z_a; best_c = mix(best_c, p.axis_color_z.rgb, a); best_a = a + best_a * (1.0 - a);
  a = axis_x_a; best_c = mix(best_c, p.axis_color_x.rgb, a); best_a = a + best_a * (1.0 - a);

  // --- now it's safe to reject invalid pixels ---
  float valid = step(1e-6, abs(denom)) * step(0.0, t) * fade;
  if (valid <= 0.0) discard;

  frag_color = vec4(best_c, best_a * valid);

  // world_pos is on the plane (y == p.plane_y), so this is the true depth of
  // the surface the grid represents at this pixel.
  vec4 clip = p.view_proj * vec4(world_pos, 1.0);
  gl_FragDepth = clip.z / clip.w;   // Vulkan NDC z is already [0,1]
}

