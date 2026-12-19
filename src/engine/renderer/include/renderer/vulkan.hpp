#pragma once

#include "core/core.hpp"
#include "renderer/renderer_types.hpp"

typedef struct {
  MemoryArenas     arenas;
  VkEnvironment    env;
  VkVsync          vsync;
  VkResourceLimits limits;
} VkInitInfo;
void vk_init(const VkInitInfo* info, Vulkan* _v);
void vk_shut(void);
void vk_set_context(Vulkan* _v);

/* Bump Allocator */
typedef struct {
  void*    cpu_ptr;
  uint64_t gpu_addr;
} VkBumpAlloc;

VkBumpAlloc vk_bump_alloc(uint32_t size, uint32_t align);
void        vk_bump_reset(void);

/* Buffers */
typedef enum {
  ENGINE_VK_BUFFER_STATIC, // GPU-only, set once at creation (your current path)
  ENGINE_VK_BUFFER_DYNAMIC, // host-visible, persistently mapped, updated often
} RendererVkBufferType;
typedef struct {
  const void*          data;
  size_t               size;
  RendererVkBufferType type;
  VkBufferUsageFlags   flags;
} RendererVkBufferInfo;
void vk_create_buffer(const RendererVkBufferInfo* info, RendererVkBuffer* out);
void vk_destroy_buffer(RendererVkBuffer* buffer);
void vk_update_buffer(RendererVkBuffer* buffer,
                      const void*       data,
                      size_t            size,
                      size_t            offset);

/* Images & Views */
typedef struct {
  const void* data;
  size_t      size;
  uint32_t    width;
  uint32_t    height;
  VkFormat    format;
} RendererVkImageInfo;
void vk_create_image(const RendererVkImageInfo* info, RendererVkImage* out);
void vk_destroy_image(RendererVkImage* image);

void vk_create_depth_image(const RendererVkImageInfo* info,
                           RendererVkImage*           out);
void vk_destroy_depth_image(RendererVkImage* image);

typedef struct {
  RendererVkImage* img;
  VkFormat         format; // Optional override, otherwise inherits
} RendererVkViewInfo;
void vk_create_view(const RendererVkViewInfo* info, RendererVkView* out);
void vk_destroy_view(RendererVkView* view);

void vk_create_depth_view(const RendererVkViewInfo* info, RendererVkView* out);
void vk_destroy_depth_view(RendererVkView* view);

/* Swapchain Interop */
// Returns the view handle for the current frame's swapchain image.
// You can pass this directly to RendererVkColorAttachment.
RendererVkView vk_get_swapchain_view(void);
VkExtent2D     vk_get_swapchain_extent(void);

/* Samplers */
typedef struct {
  VkFilter             min_filter;
  VkFilter             mag_filter;
  VkSamplerMipmapMode  mipmap_mode;
  VkSamplerAddressMode address_mode;
  VkCompareOp          compare_op;
  bool                 compare_enable;
} RendererVkSamplerInfo;
void              vk_create_sampler(const RendererVkSamplerInfo* info,
                                    RendererVkSampler*           out);
void              vk_destroy_sampler(RendererVkSampler* sampler);
uint32_t          vk_get_sampler_index(const RendererVkSampler* sampler);
uint32_t          vk_get_default_view_index(void);
RendererVkSampler vk_get_default_sampler(void);
uint32_t          vk_get_default_sampler_index(void);
uint32_t          vk_get_view_slot_count(void);
uint32_t          vk_get_sampler_slot_count(void);

/* Shaders */
typedef struct {
  const uint32_t* vs_spirv;
  size_t          vs_size;
  const uint32_t* fs_spirv;
  size_t          fs_size;
  const uint32_t* cs_spirv;
  size_t          cs_size;
  uint32_t        push_constant_size;
} RendererVkShaderInfo;
void vk_create_shader(const RendererVkShaderInfo* info, RendererVkShader* out);
void vk_destroy_shader(RendererVkShader* shader);

/* Pipelines */
typedef struct {
  const RendererVkShader*             shader;
  VkPrimitiveTopology                 topology;
  VkCullModeFlags                     cull_mode;
  VkPipelineColorBlendAttachmentState blend;
  bool                                depth_test;
  bool                                depth_write;
  VkCompareOp                         depth_compare;
  VkFormat                            color_formats[8];
  uint32_t                            num_color_formats;
  VkFormat                            depth_format;
} RendererVkPipelineInfo;
void vk_create_pipeline(const RendererVkPipelineInfo* info,
                        RendererVkPipeline*           out);
void vk_destroy_pipeline(RendererVkPipeline* pipeline);

void vk_create_line_pipeline(const RendererVkPipelineInfo* info,
                             RendererVkPipeline*           out);
void vk_destroy_line_pipeline(RendererVkPipeline* pipeline);

/* Unified Rendering */
void     vk_begin_frame(void);
void     vk_end_frame(void);
uint32_t vk_get_frame_idx(void);

typedef struct {
  const RendererVkView* view;
  VkAttachmentLoadOp    load_op;
  VkAttachmentStoreOp   store_op;
  VkClearColorValue     clear_color;
} RendererVkColorAttachment;

typedef struct {
  const RendererVkView*    view;
  VkAttachmentLoadOp       load_op;
  VkAttachmentStoreOp      store_op;
  VkClearDepthStencilValue clear_value;
} RendererVkDepthAttachment;

typedef struct {
  RendererVkColorAttachment colors[8];
  uint32_t                  num_colors;
  RendererVkDepthAttachment depth;
  bool                      has_depth;

  uint32_t pos_x;
  uint32_t pos_y;
  uint32_t width;
  uint32_t height;
} RendererVkRenderInfo;

void vk_begin_render(const RendererVkRenderInfo* info);
void vk_end_render(void);

void vk_begin_compute(void);
void vk_end_compute(void);

/* Dispatch & Draw */
typedef struct {
  RendererVkPipeline* pipeline;
  uint64_t            root_addr;
  uint32_t            group_x;
  uint32_t            group_y;
  uint32_t            group_z;
} RendererVkDispatchInfo;
void vk_dispatch(const RendererVkDispatchInfo* info);

typedef struct {
  RendererVkPipeline* pipeline;
  uint64_t            root_addr;
  // uint32_t            vertex_count;
  // uint32_t            instance_count;
  // // uint32_t            first_vertex;
  // uint32_t first_instance;

  uint32_t index_count;
  uint32_t instance_count;
  int32_t  first_index;
  int32_t  vertex_offset;
  uint32_t first_instance;

} RendererVkDrawIndexedInfo;
void vk_draw_indexed(const RendererVkDrawIndexedInfo* info);

typedef struct {
  RendererVkPipeline* pipeline;
  uint64_t            root_addr;
  uint32_t            vertex_count;
  uint32_t            instance_count;
  uint32_t            first_vertex;
  uint32_t            first_instance;
} RendererVkDrawInfo;
void vk_draw(const RendererVkDrawInfo* info);

typedef struct {
  RendererVkPipeline* pipeline;
  uint64_t            root_addr;
  RendererVkBuffer*   indirect_buffer;
  VkDeviceSize        indirect_offset;
  uint32_t            draw_count;
  uint32_t            stride;
} RendererVkDrawIndirectInfo;
void vk_draw_indirect(const RendererVkDrawIndirectInfo* info);

VkCommandBuffer vk_current_cmd(void);
bool            vk_frame_is_skipped(void);
