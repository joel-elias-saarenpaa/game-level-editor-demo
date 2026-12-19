#pragma once

#include "core/data_structures.hpp"
#include "core/memory.hpp"
#include "renderer/definitions.hpp"
#include "renderer/projection.hpp"

#include <vma/vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

static const char* vk_result_str(VkResult r) {
  switch (r) {
#define CASE(x)                                                                \
  case x:                                                                      \
    return #x
    CASE(VK_SUCCESS);
    CASE(VK_NOT_READY);
    CASE(VK_TIMEOUT);
    CASE(VK_EVENT_SET);
    CASE(VK_EVENT_RESET);
    CASE(VK_INCOMPLETE);
    CASE(VK_ERROR_OUT_OF_HOST_MEMORY);
    CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY);
    CASE(VK_ERROR_INITIALIZATION_FAILED);
    CASE(VK_ERROR_DEVICE_LOST);
    CASE(VK_ERROR_MEMORY_MAP_FAILED);
    CASE(VK_ERROR_LAYER_NOT_PRESENT);
    CASE(VK_ERROR_EXTENSION_NOT_PRESENT);
    CASE(VK_ERROR_FEATURE_NOT_PRESENT);
    CASE(VK_ERROR_INCOMPATIBLE_DRIVER);
    CASE(VK_ERROR_TOO_MANY_OBJECTS);
    CASE(VK_ERROR_FORMAT_NOT_SUPPORTED);
    CASE(VK_ERROR_FRAGMENTED_POOL);
    CASE(VK_ERROR_UNKNOWN);
    CASE(VK_ERROR_VALIDATION_FAILED);
    CASE(VK_ERROR_OUT_OF_POOL_MEMORY);
    CASE(VK_ERROR_INVALID_EXTERNAL_HANDLE);
    CASE(VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS);
    CASE(VK_ERROR_FRAGMENTATION);
    CASE(VK_PIPELINE_COMPILE_REQUIRED);
    CASE(VK_ERROR_NOT_PERMITTED);
    CASE(VK_ERROR_SURFACE_LOST_KHR);
    CASE(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR);
    CASE(VK_SUBOPTIMAL_KHR);
    CASE(VK_ERROR_OUT_OF_DATE_KHR);
    CASE(VK_ERROR_INCOMPATIBLE_DISPLAY_KHR);
    CASE(VK_ERROR_INVALID_SHADER_NV);
    CASE(VK_ERROR_IMAGE_USAGE_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_VIDEO_PICTURE_LAYOUT_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_VIDEO_PROFILE_OPERATION_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_VIDEO_PROFILE_FORMAT_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_VIDEO_PROFILE_CODEC_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_VIDEO_STD_VERSION_NOT_SUPPORTED_KHR);
    CASE(VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT);
    CASE(VK_ERROR_PRESENT_TIMING_QUEUE_FULL_EXT);
    CASE(VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT);
    CASE(VK_THREAD_IDLE_KHR);
    CASE(VK_THREAD_DONE_KHR);
    CASE(VK_OPERATION_DEFERRED_KHR);
    CASE(VK_OPERATION_NOT_DEFERRED_KHR);
    CASE(VK_ERROR_INVALID_VIDEO_STD_PARAMETERS_KHR);
    CASE(VK_ERROR_COMPRESSION_EXHAUSTED_EXT);
    CASE(VK_INCOMPATIBLE_SHADER_BINARY_EXT);
    CASE(VK_PIPELINE_BINARY_MISSING_KHR);
    CASE(VK_ERROR_NOT_ENOUGH_SPACE_KHR);
#undef CASE
  default:
    return "VK_RESULT_UNKNOWN";
  }
}

#define VK_CHECK(x)                                                            \
  do {                                                                         \
    VkResult _r = (x);                                                         \
    if (_r != VK_SUCCESS) {                                                    \
      ERROR_FAIL("%s (%d)", vk_result_str(_r), (int)_r);                       \
    }                                                                          \
  } while (0)

#define VK_ASSERT_NOT_NULL(handle)                                             \
  ASSERT((handle) != VK_NULL_HANDLE, #handle " is VK_NULL_HANDLE at %s:%d",    \
         __FILE__, __LINE__)

#define VK_ASSERT_NULL(handle)                                                 \
  ASSERT((handle) == VK_NULL_HANDLE,                                           \
         #handle " is not VK_NULL_HANDLE at %s:%d", __FILE__, __LINE__)

typedef char const* const* (*GetEnvironmentExtensionsFn)(
    uint32_t* env_exts_count);
typedef void* (*CreateSurfaceFn)(void* vk_instance, void* window);
typedef bool (*GetPresentationSupportFn)(void*    vk_instance,
                                         void*    dev,
                                         uint32_t i);
typedef void (*GetFramebufferSizeFn)(void* window, int* out_w, int* out_h);
typedef void (*GetWindowScaleFn)(void* window, float* out_scale);

typedef enum {
  VK_VSYNC_OFF,
  VK_VSYNC_ON,
  VK_VSYNC_ADAPTIVE,
} VkVsync;

struct CameraOrbit {
  glm::vec3 position;
  glm::vec3 target;    // usually player position (+ height offset)
  float     distance;  // orbit radius
  float     yaw;       // radians, horizontal angle
  float     pitch;     // radians, vertical angle
  float     min_pitch; // e.g. -1.2f (~-70°), stop before looking straight down
  float     max_pitch; // e.g.  1.2f (~70°), stop before flipping over the top
};

struct CameraFly {
  glm::vec3 position{0.0f, 0.0f, 3.0f};
  glm::vec3 front{0.0f, 0.0f, -1.0f};
  glm::vec3 up{0.0f, 1.0f, 0.0f};
  glm::vec3 right{1.0f, 0.0f, 0.0f};
  glm::vec3 world_up{0.0f, 1.0f, 0.0f};

  // Orientation (in radians)
  float yaw       = -1.5707963f; // -90 deg, pointing along -Z
  float pitch     = 0.0f;
  float min_pitch = -1.50f; // ~-86 deg
  float max_pitch = 1.50f;  // ~86 deg
};

typedef struct {
  CameraOrbit        orbit;
  CameraFly          fly;
  ViewProjectionInfo view_info;
} Camera;

typedef struct {
  VkBuffer        vk_buf;
  VmaAllocation   vma_alloc;
  VkDeviceAddress vk_addr;
  void*           mapped; // NULL for STATIC buffers, valid pointer for DYNAMIC
  size_t          size;
} RendererVkBuffer;

typedef struct {
  VkImage       vk_image;
  VmaAllocation vma_alloc;
  VkFormat      vk_format;
  VkImageLayout vk_layout;
  VkExtent3D    vk_extent;
  bool          is_swapchain;
} RendererVkImage;

typedef struct {
  VkImageView      vk_view;
  RendererVkImage* image_handle;
  uint32_t         bindless_index;
} RendererVkView;

typedef struct {
  VkSampler vk_sampler;
  uint32_t  bindless_index;
} RendererVkSampler;

typedef struct {
  VkShaderModule                  vs, fs, cs;
  VkPipelineShaderStageCreateInfo stages[2];
  uint32_t                        stage_count;
  bool                            is_compute;
  uint32_t                        push_constant_size;
} RendererVkShader;

typedef struct {
  VkPipeline       vk_pipeline;
  VkPipelineLayout vk_layout;
  bool             is_compute;
} RendererVkPipeline;

typedef enum {
  PASS_BACKGROUND  = 0,
  PASS_OPAQUE      = 1,
  PASS_TRANSPARENT = 2,
  PASS_POSTPROCESS = 3,
  // up to 15
} PassID;

typedef enum {
  LAYER_BACKGROUND = 0,
  LAYER_WORLD      = 1,
  LAYER_UI         = 2,
  LAYER_CURSOR     = 3,
  // up to 15
} LayerID;

enum MaterialType : uint32_t {
  MATERIAL_TYPE_NONE,
  MATERIAL_TYPE_LIT,
  MATERIAL_TYPE_WATER,
  MATERIAL_TYPE_FLAME,
  MATERIAL_TYPE_UNLIT,
};

typedef struct {
  MaterialType type        = MATERIAL_TYPE_NONE;
  uint32_t     albedo_idx  = 0;
  uint32_t     normal_idx  = 0;
  uint32_t     sampler_idx = 0;

  // Per-type parameters. Each type interprets these freely.
  glm::vec4 p[8] = {};

  // Common tint, multiplied into the final color
  glm::vec4 tint = {1, 1, 1, 1};
} GPU_Material;

typedef struct {
  GPU_Material material;
  size_t       hash;
} HashedMaterial;

enum BlendMode : uint8_t {
  BLEND_OPAQUE = 0,
  BLEND_MASK,
  BLEND_ALPHA,
  BLEND_PREMULT,
  BLEND_ADDITIVE,
  BLEND_COUNT
};

enum CullMode : uint8_t {
  CULL_NONE = 0,
  CULL_BACK,
  CULL_FRONT,
  CULL_COUNT,
};

enum DepthFormat : uint8_t {
  DEPTH_FMT_NONE = 0, // no depth attachment
  DEPTH_FMT_D16,
  DEPTH_FMT_D32,
  DEPTH_FMT_D24_S8,
  DEPTH_FMT_D32_S8,
  DEPTH_FMT_COUNT
};

enum ColorFormat : uint8_t {
  COLOR_FMT_RGBA8_UNORM = 0, // your preview targets
  COLOR_FMT_RGBA8_SRGB,
  COLOR_FMT_BGRA8_UNORM, // typical swapchain formats
  COLOR_FMT_BGRA8_SRGB,
  COLOR_FMT_RGBA16F,
  COLOR_FMT_COUNT
};

static_assert(BLEND_COUNT <= (1 << 3), "BlendMode doesn't fit in blend_bits");
static_assert(CULL_COUNT <= (1 << 2), "CullMode doesn't fit in cull_bits");
static_assert(COLOR_FMT_COUNT <= (1 << 8),
              "ColorFormat doesn't fit in color_fmt");
static_assert(DEPTH_FMT_COUNT <= (1 << 8),
              "DepthFormat doesn't fit in depth_fmt");

struct MaterialPipelineKey {
  uint32_t blend_bits : 3;
  uint32_t cull_bits : 2;
  uint32_t depth_write : 1;
  uint32_t depth_test : 1;
  uint32_t color_fmt : 8;
  uint32_t depth_fmt : 8;
  uint32_t _pad : 9;

  BlendMode blend() const {
    return (BlendMode)blend_bits;
  }
  CullMode cull() const {
    return (CullMode)cull_bits;
  }
  ColorFormat color() const {
    return (ColorFormat)color_fmt;
  }
  DepthFormat depth() const {
    return (DepthFormat)depth_fmt;
  }

  void set_blend(BlendMode b) {
    ASSERT(b < BLEND_COUNT, "");
    blend_bits = b;
  }
  void set_cull(CullMode c) {
    ASSERT(c < CULL_COUNT, "");
    cull_bits = c;
  }
  void set_color(ColorFormat f) {
    ASSERT(f < COLOR_FMT_COUNT, "");
    color_fmt = f;
  }
  void set_depth(DepthFormat f) {
    ASSERT(f < DEPTH_FMT_COUNT, "");
    depth_fmt = f;
  }

  uint32_t pack() const {
    return (uint32_t)blend_bits | ((uint32_t)cull_bits << 3) |
           ((uint32_t)depth_write << 5) | ((uint32_t)depth_test << 6) |
           ((uint32_t)color_fmt << 7) | ((uint32_t)depth_fmt << 15);
  }

  bool operator==(const MaterialPipelineKey& o) const {
    return pack() == o.pack();
  }
  bool operator!=(const MaterialPipelineKey& o) const {
    return pack() != o.pack();
  }

  bool is_transparent() {
    // OPAQUE and MASK (alpha-tested) write depth and are order-independent
    return blend() >= BLEND_ALPHA;
  }
};
static_assert(sizeof(MaterialPipelineKey) == 4);

typedef struct {
  glm::vec3 pos;
  glm::vec3 normal;
  glm::vec2 uv;
} MeshVertex;

struct MeshPrimitiveInstance {
  glm::mat4x4 mvp;
  glm::mat4x4 model;
  uint32_t    material_idx;
  glm::vec3   _pad;
};

struct MeshPrimitiveDrawInfo {
  uint64_t vertices_ptr;
  uint64_t indices_ptr;
  uint32_t vertex_offset;
  uint32_t index_offset;
  uint32_t index_count;
  uint32_t _pad; // keep 32 bytes total, 8-byte aligned
};

struct MeshPrimitiveDrawCall {
  MeshPrimitiveDrawInfo info;
  uint32_t first_instance; // where this mesh's instances start in the sorted
                           // instance buffer
  uint32_t instance_count; // how many consecutive instances use this mesh
};

struct MeshPrimitive {
  uint32_t material_idx;
  uint32_t vertex_offset;
  uint32_t vertex_count;
  uint32_t index_offset;
  uint32_t index_count;
};

typedef struct {
  MeshPrimitiveDrawInfo draw_infos[MAX_RENDER_COMMANDS];
  VkDrawIndirectCommand indirect_cmds[MAX_RENDER_COMMANDS];
  uint32_t              num_draws;

  RendererVkBuffer draw_info_buffer;
  RendererVkBuffer indirect_cmds_buffer;

  uint32_t pipeline_idx;
} DrawBatch;

struct DebugLineVertex {
  float    x, y, z; // position
  uint32_t color;   // packed RGBA8 (or use your own format)
};

struct DebugTriangleVertex {
  float    x, y, z;
  uint32_t color;
};

// Add to RenderResources
#if DEBUG
struct DebugRenderData {
  // Lines
  RendererVkBuffer line_vertex_buffer; // dynamic
  uint32_t         num_line_vertices;  // actual count used this frame
  // Triangles
  RendererVkBuffer triangle_vertex_buffer;
  uint32_t         num_triangle_vertices;
  // Text
  // ...

  glm::mat4x4 debug_view_proj;
  bool        render;
};
#endif

struct RenderResources {
  RendererVkPipeline  cached_pipelines[MAX_PIPELINES];
  MaterialPipelineKey cached_pipeline_keys[MAX_PIPELINES];
  uint32_t            num_cached_pipelines;

  RendererVkImage depth_image;
  RendererVkView  depth_view;
  VkExtent2D      depth_extent;

  uint32_t cube_mesh_idx;

  RendererVkShader*  mesh_shader_ref;
  RendererVkPipeline mesh_pipeline;

  RendererVkPipeline preview_pipeline;
  RendererVkImage    preview_depth_image;
  RendererVkView     preview_depth_view;

  RendererVkImage image;
  RendererVkView  view;

  // RendererVkShader   grid_shader;
  RendererVkPipeline grid_pipeline;

#if DEBUG
  struct Editor {
    bool     is_draw_grid;
    uint64_t grid_addr;
  } editor;
#endif

  // RendererVkShader   debug_shader;
  RendererVkPipeline debug_line_pipeline;
  RendererVkPipeline debug_triagle_pipeline;

  // Needs a better indexing system, like the one that vk images and descriptors
  // use, so that meshes can be deleted at runtime also needs a system to check
  // if a mesh is already deleted or exists

  struct Frame {
    RendererVkBuffer material_buffer;
    GPU_Material     materials[MAX_MATERIALS];
    uint32_t         num_materials;

    RendererVkBuffer      draw_instance_buffer;
    MeshPrimitiveInstance draw_instances[MAX_RENDER_COMMANDS];
    MeshPrimitiveDrawInfo draw_infos[MAX_RENDER_COMMANDS];
    uint32_t              draw_pipelines[MAX_RENDER_COMMANDS];
    uint32_t              num_draws;
    uint32_t              idx_permutation[MAX_RENDER_COMMANDS];

    MeshPrimitiveDrawCall sorted_draw_calls[MAX_RENDER_COMMANDS];
    uint32_t              num_sorted_draw_calls;

    DrawBatch opaque_batches[MAX_OPAQUE_BATCHES];
    uint32_t  num_opaque_batches;
    DrawBatch transp_batches[MAX_TRANSP_BATCHES];
    uint32_t  num_transp_batches;

#if DEBUG
    DebugRenderData debug;
#endif
  } frames[FRAMES_IN_FLIGHT];
};

typedef struct {
  uint32_t frame_bump_size;

  // uint32_t max_buffers;   // Unused: buffers are caller-owned, no pool
  // exists.
  uint32_t max_images;   // Used to size the bindless image descriptor array.
  uint32_t max_samplers; // Used to size the bindless sampler descriptor array.
  // uint32_t max_shaders;   // Unused: shaders are caller-owned, no pool
  // exists. uint32_t max_pipelines; // Unused: pipelines are caller-owned, no
  // pool exists.
} VkResourceLimits;

typedef struct {
  void*                      window;
  GetWindowScaleFn           get_window_scale_fn;
  GetEnvironmentExtensionsFn get_env_exts_fn;
  CreateSurfaceFn            create_surface_fn;
  GetPresentationSupportFn   get_presnt_support_fn;
  GetFramebufferSizeFn       get_framebuffer_size_fn;
} VkEnvironment;

static const uint32_t _VK_REQUIRED_VERSION     = VK_API_VERSION_1_3;
static const uint32_t _VK_INVALID_QUEUE_FAMILY = UINT32_MAX;

typedef struct {
  uint32_t* free_stack;
  uint32_t  free_count;
  uint32_t  capacity;
} BindlessSlotAllocator;

typedef struct {
  VkCommandPool   cmd_pool;
  VkCommandBuffer cmd;

  VkFence         in_flight;
  VkBuffer        bump_buf;
  VmaAllocation   bump_alloc;
  void*           bump_cpu_ptr;
  VkDeviceAddress bump_gpu_addr;
  uint32_t        bump_offset;
} VkFrame;

typedef struct {
  MemoryArenas  arenas;
  VkEnvironment env;
  VkVsync       vsync;

  MemoryArena* vk_arena;
  MemoryArena* sc_arena;

  VkInstance               instance;
  VkDebugUtilsMessengerEXT debug_messenger;
  VkPhysicalDevice         phys_dev;
  VkDevice                 dev;
  VkQueue                  queue;
  uint32_t                 queue_family;
  VkSurfaceKHR             surface;

  bool supports_bresenham_lines;

  VkSwapchainKHR swapchain;
  uint32_t       sc_image_count;
  VkFormat       sc_format;
  VkExtent2D     sc_extent;
  uint32_t       sc_img_idx;
  VkSemaphore*   image_avail; // sc_count
  VkSemaphore*   render_done; // sc_count
  uint32_t       sc_min_image_count;

  RendererVkImage sc_image_handles[MAX_SWAPCHAIN_IMAGES];
  RendererVkView  sc_view_handles[MAX_SWAPCHAIN_IMAGES];

  VkFrame  frames[FRAMES_IN_FLIGHT];
  uint32_t frame_idx;

  VkSemaphore timeline_sema;
  uint64_t    timeline_value;

  RendererVkImage   default_image;
  RendererVkView    default_view;
  RendererVkSampler default_sampler;

  VkDescriptorPool      descriptor_pool;
  VkDescriptorSetLayout global_layout;
  VkDescriptorSet       global_set;
  VmaAllocator          vma;

  VkDescriptorPool imgui_pool;

  BindlessSlotAllocator view_slots;
  BindlessSlotAllocator sampler_slots;

  uint32_t bump_size;

  bool skip_frame;
  bool recreate_swapchain;

  /* Tracks color attachments from the render pass currently in flight,
   * so vk_end_render can transition them to SHADER_READ_ONLY_OPTIMAL
   * automatically without the caller having to remember to do it. */
  RendererVkImage* current_color_images[8];
  uint32_t         current_num_colors;

  RendererVkImage* current_depth_image;
  bool             has_depth;

} Vulkan;

typedef struct {
  Vulkan          v;
  RenderResources resources;
  Camera          camera;
  VkExtent2D      last_sc_extent;

  bool render_imgui;
} Renderer;
