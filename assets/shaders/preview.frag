#version 460

#extension GL_EXT_buffer_reference2     : require
#extension GL_EXT_scalar_block_layout   : require
#extension GL_ARB_gpu_shader_int64      : require
#extension GL_EXT_nonuniform_qualifier  : require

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

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_wpos;
layout(location = 0) out vec4 frag_color;

void main() {
  PreviewMeshRoot data = PreviewMeshRoot(pc.root);
  float time = data.time;

  vec3 n = normalize(v_normal);

  const vec3 light_dir = normalize(vec3(-0.5, 0.8, 0.6));

  const vec3  base_color = vec3(0.8);
  const float ambient    = 0.25;

  float ndl = max(dot(n, light_dir), 0.0);
  vec3  lit = base_color * (ambient + (1.0 - ambient) * ndl);

  // // Stripe parameters
  // const vec3  stripe_dir    = normalize(vec3(1.0, 1.0, 0.0)); // direction the stripes progress along (object space)
  // const float stripe_freq   = 4.0;    // stripes per object-space unit
  // const float stripe_speed  = 0.5;    // scroll speed (cycles per second)
  // const float stripe_duty   = 0.5;    // fraction of each period that's "on"
  // const float stripe_soft   = 0.02;   // edge softness
  // const vec3  stripe_color  = vec3(1.0, 0.6, 0.1);
  // const float stripe_alpha  = 0.6;
  //
  // float t = dot(v_wpos, stripe_dir) * stripe_freq - time * stripe_speed;
  // float f = fract(t);
  // // smooth-edged band
  // float stripes = smoothstep(0.0, stripe_soft, f) *
  //        (1.0 - smoothstep(stripe_duty, stripe_duty + stripe_soft, f));
  //
  // vec3 col = mix(lit, stripe_color, stripes * stripe_alpha);

  frag_color = vec4(lit, 1.0);
}
