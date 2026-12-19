#version 460

#extension GL_EXT_buffer_reference2     : require
#extension GL_EXT_scalar_block_layout   : require
#extension GL_ARB_gpu_shader_int64      : require
#extension GL_EXT_nonuniform_qualifier  : require

// Layout: 4 uints of header + 8 vec4 params + 1 tint = 4*4 + 8*16 + 16 = 160 bytes
// Round to 176 for alignment headroom.
struct Material {
  // Header — every material has these
  uint type;         // MAT_LIT, MAT_WATER, MAT_FLAME, ...
  uint albedo_idx;
  uint normal_idx;
  uint sampler_idx;

  // Per-type parameters. Each type interprets these freely.
  vec4 p[8];

  // Common tint, multiplied into the final color
  vec4 tint;
};

layout(buffer_reference, scalar, buffer_reference_align = 16)
readonly buffer MaterialBuffer { Material materials[]; };

layout(buffer_reference, scalar, buffer_reference_align = 8)
readonly buffer MeshRoot {
  uint64_t instances_ptr;
  uint64_t materials_ptr;
  uint64_t draws_ptr;
};

layout(push_constant) uniform PC { uint64_t root; } pc;

layout(set = 0, binding = 0) uniform texture2D textures[];
layout(set = 0, binding = 1) uniform sampler samplers[];

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec3 v_normal;
layout(location = 2) flat in uint v_material_idx;

layout(location = 0) out vec4 frag_color;

const uint MAT_NONE  = 0;
const uint MAT_LIT   = 1;
const uint MAT_WATER = 2;
const uint MAT_FLAME = 3;
const uint MAT_UNLIT = 4;

vec4 get_albedo_rgba(Material m, vec2 uv){
  return texture(
    nonuniformEXT(sampler2D(textures[m.albedo_idx], samplers[m.sampler_idx])),
    uv
  ).rgba;
}

vec3 get_normal_rgb(Material m, vec2 uv){
  return texture(
    nonuniformEXT(sampler2D(textures[m.normal_idx], samplers[m.sampler_idx])),
    uv
  ).rgb;
}

vec4 shade_lit(Material m, vec2 uv) {
  vec4 base = get_albedo_rgba(m, uv);
  vec3 N    = get_normal_rgb(m, uv);
  vec3 L    = normalize(vec3(-1.0, 1.0, -0.5));
  float NdotL = max(dot(N, L), 0.0);
  float lighting = 0.5 + 0.5 * NdotL;
  return base * m.tint * lighting;
}

vec4 shade_water(Material m, vec2 uv) {
  vec4 base = get_albedo_rgba(m, uv);
  vec2  flowDir = m.p[0].xy;
  float waveH   = m.p[0].z;
  float t       = m.p[0].w;
  float ripple  = sin(dot(uv, flowDir) * 8.0 + t * 2.0) * waveH;
  vec3  shaded  = base.rgb * m.tint.rgb + ripple;
  return vec4(shaded, base.a);
}

vec4 shade_flame(Material m, vec2 uv) {
  vec4 base = get_albedo_rgba(m, uv);
  float turbulence = m.p[0].x;
  float heat       = m.p[0].y;
  float flicker    = sin(uv.y * 20.0 + turbulence * 10.0) * 0.5 + 0.5;
  vec3  col        = mix(base.rgb, m.tint.rgb, flicker * heat);
  return vec4(col, base.a * heat);
}

vec4 shade_unlit(Material m, vec2 uv) {
  vec4 base = get_albedo_rgba(m, uv);
  return base * m.tint;
}

vec4 shade_fake_lit(Material m, vec3 normal){
  vec3 n = normalize(normal);

  const vec3 light_dir = normalize(vec3(-0.5, 0.8, 0.6));

  const vec3  base_color = vec3(0.8);
  const float ambient    = 0.25;

  float ndl     = max(dot(n, light_dir), 0.0);
  vec3  lit     = base_color * (ambient + (1.0 - ambient) * ndl);

  return vec4(lit.rgb, 1.0) * m.tint;
}

void main() {
  MeshRoot data = MeshRoot(pc.root);
  Material m = MaterialBuffer(data.materials_ptr).materials[v_material_idx];

  vec4 color = vec4(1,1,1,1);
  switch (m.type) {
    case MAT_NONE:  color = shade_fake_lit(m, v_normal); break;
    case MAT_LIT:   color = shade_lit  (m, v_uv); break;
    case MAT_WATER: color = shade_water(m, v_uv); break;
    case MAT_FLAME: color = shade_flame(m, v_uv); break;
    case MAT_UNLIT: color = shade_unlit(m, v_uv); break;
    default:        break;
  }

  frag_color = color;
}
