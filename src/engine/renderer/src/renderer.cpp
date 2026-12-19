#include "renderer/renderer.hpp"
#include "renderer/cube.hpp"
#include "renderer/grid.hpp"
#include "renderer/materials.hpp"
#include "renderer/mesh.hpp"
#include "renderer/render_debug.hpp"
#include "renderer/render_passes.hpp"
#include "renderer/sorting.hpp"
#include "renderer/vulkan.hpp"

#if DEBUG
#include "renderer/imgui_vulkan.hpp"
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <ImGuizmo.h>

#endif

#include <algorithm>

#include <glm/ext/matrix_transform.hpp>

void init_renderer(MemoryArenas            arenas,
                   Renderer*               renderer,
                   const RendererInitInfo* info) {
  VkInitInfo vk_init_info = {
      .arenas = arenas,
      .env    = info->environment,
      .vsync  = info->vsync,
      .limits = info->limits,
  };
  vk_init(&vk_init_info, &renderer->v);

  renderer->last_sc_extent = {0, 0}; // force recreate swapchain on first frame
}

void renderer_shut(Renderer* renderer) {
  for (uint32_t i = 0; i < renderer->resources.num_cached_pipelines; i++) {
    vk_destroy_pipeline(&renderer->resources.cached_pipelines[i]);
  }

  vk_shut();
}

typedef struct {
  uint64_t instances_ptr;
  uint64_t materials_ptr;
  uint64_t draws_ptr;
} MeshRoot;

typedef struct {
  glm::mat4x4 view_proj;
  uint64_t    vertex_buffer;
} DebugRoot;

typedef struct {
  glm::mat4x4 mvp;
  glm::mat4x4 model;
  uint64_t    vertices_ptr;
  uint64_t    indices_ptr;
  uint32_t    vertex_offset;
  uint32_t    index_offset;
  uint32_t    index_count;
  float       time;
} PreviewRoot;

void update_previews(Resources* resources) {
#if DEBUG
  pool_for_each(&resources->mesh_pool, [&](PoolHandle h, MeshResource& m) {
    if (m.num_vertices < 3)
      return;

    if (m.preview_imgui_tex != VK_NULL_HANDLE) {
      return;
      // ImGui_ImplVulkan_RemoveTexture(m.preview_imgui_tex);
      // m.preview_imgui_tex = VK_NULL_HANDLE;
      // vk_destroy_view(&m.preview_vk_view);
      // vk_destroy_image(&m.preview_vk_image);
    }

    m.preview_width_px  = PREVIEW_SIZE_PX;
    m.preview_height_px = PREVIEW_SIZE_PX;

    RendererVkImageInfo info = {
        .data   = NULL,
        .size   = PREVIEW_SIZE_PX * PREVIEW_SIZE_PX * 4,
        .width  = PREVIEW_SIZE_PX,
        .height = PREVIEW_SIZE_PX,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
    };
    vk_create_image(&info, &m.preview_vk_image);

    RendererVkViewInfo view_info = {.img    = &m.preview_vk_image,
                                    .format = VK_FORMAT_R8G8B8A8_UNORM};
    vk_create_view(&view_info, &m.preview_vk_view);

    m.preview_imgui_tex = ImGui_ImplVulkan_AddTexture(
        vk_get_default_sampler().vk_sampler, m.preview_vk_view.vk_view,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  });
#endif
}

void begin_new_imgui_frame(Renderer* r) {
  UNUSED(r);
#if DEBUG
  ImGui_ImplVulkan_NewFrame();
  ImGui_ImplSDL3_NewFrame(); // Has to be called after vulkan new frame
  ImGui::NewFrame();

  ImGuizmo::BeginFrame();
#endif
}

void render_imgui(Renderer* r) {
  UNUSED(r);
#if DEBUG
  ImGui::Render();
  r->render_imgui = true;
#endif
}

static void draw_batches(RenderResources*        rr,
                         RenderResources::Frame* f,
                         DrawBatch*              batches,
                         uint32_t                count) {
  for (uint32_t i = 0; i < count; i++) {
    DrawBatch* b = &batches[i];

    VkBumpAlloc mesh_root_alloc = vk_bump_alloc(sizeof(MeshRoot), 8);
    MeshRoot*   mesh_root       = (MeshRoot*)mesh_root_alloc.cpu_ptr;
    mesh_root->materials_ptr    = f->material_buffer.vk_addr;
    mesh_root->instances_ptr    = f->draw_instance_buffer.vk_addr;
    mesh_root->draws_ptr        = b->draw_info_buffer.vk_addr;

    RendererVkDrawIndirectInfo info = {
        .pipeline        = &rr->cached_pipelines[b->pipeline_idx],
        .root_addr       = mesh_root_alloc.gpu_addr,
        .indirect_buffer = &b->indirect_cmds_buffer,
        .indirect_offset = 0,
        .draw_count      = b->num_draws,
        .stride          = sizeof(VkDrawIndirectCommand),
    };
    vk_draw_indirect(&info);
  }
}

static void build_draw_batches(RenderResources* rr, RenderResources::Frame* f) {
  const uint32_t n = f->num_draws;

  // index permutation (stable: ties broken by original index)

  // fill index permutation up to frame n
  for (uint32_t i = 0; i < n; i++)
    f->idx_permutation[i] = i;

  auto is_transparent = [&](uint32_t i) {
    return rr->cached_pipeline_keys[f->draw_pipelines[i]].is_transparent();
  };

  std::sort(
      f->idx_permutation, f->idx_permutation + n, [&](uint32_t a, uint32_t b) {
        bool ta = is_transparent(a);
        bool tb = is_transparent(b);

        // If other is not transparent
        if (ta != tb) {
          return ta < tb; // opaque first
        }

        // If other has different pipeline
        uint32_t pa = f->draw_pipelines[a];
        uint32_t pb = f->draw_pipelines[b];
        if (pa != pb) {
          return pa < pb; // group by pipeline
        }

        const MeshPrimitiveDrawInfo& da = f->draw_infos[a]; // group by mesh
        const MeshPrimitiveDrawInfo& db = f->draw_infos[b];
        if (da.vertices_ptr != db.vertices_ptr)
          return da.vertices_ptr < db.vertices_ptr;
        if (da.indices_ptr != db.indices_ptr)
          return da.indices_ptr < db.indices_ptr;
        if (da.vertex_offset != db.vertex_offset)
          return da.vertex_offset < db.vertex_offset;
        if (da.index_offset != db.index_offset)
          return da.index_offset < db.index_offset;
        return a < b;
      });

  // permute instances into the GPU instance buffer, build batches
  auto* gpu_instances = (MeshPrimitiveInstance*)f->draw_instance_buffer.mapped;

  f->num_opaque_batches = 0;
  f->num_transp_batches = 0;

  DrawBatch* current_batch                = nullptr;
  bool       is_current_batch_transparent = false;
  uint32_t   current_pipeline             = UINT32_MAX;
  uint32_t   previous_permutated_idx      = UINT32_MAX;

  for (uint32_t i = 0; i < n; i++) {
    const uint32_t permutated_i              = f->idx_permutation[i];
    const uint32_t permutated_pipeline       = f->draw_pipelines[permutated_i];
    const bool     is_permutated_transparent = is_transparent(permutated_i);

    gpu_instances[i] =
        f->draw_instances[permutated_i]; // sorted position == firstInstance

    // new batch whenever class or pipeline changes
    if (!current_batch ||
        is_permutated_transparent != is_current_batch_transparent ||
        permutated_pipeline != current_pipeline) {

      // select between opaque and transparent batch arrays
      if (is_permutated_transparent) {
        ASSERT(f->num_transp_batches < MAX_TRANSP_BATCHES,
               "TOO MANY TRANSP BATCHES");
        current_batch = &f->transp_batches[f->num_transp_batches++];
      } else {
        ASSERT(f->num_opaque_batches < MAX_OPAQUE_BATCHES,
               "TOO MANY OPAQUE BATCHES");
        current_batch = &f->opaque_batches[f->num_opaque_batches++];
      }

      // initialize batch
      current_batch->num_draws    = 0;
      current_batch->pipeline_idx = permutated_pipeline;

      // set iteration batch state
      is_current_batch_transparent = is_permutated_transparent;
      current_pipeline             = permutated_pipeline;
      previous_permutated_idx      = UINT32_MAX;
    }

    const MeshPrimitiveDrawInfo& info = f->draw_infos[permutated_i];

    // if same mesh as previous instance in this batch, just bump instanceCount
    bool same_mesh = false;
    if (previous_permutated_idx != UINT32_MAX) {
      const MeshPrimitiveDrawInfo& p = f->draw_infos[previous_permutated_idx];

      same_mesh = p.vertices_ptr == info.vertices_ptr &&
                  p.indices_ptr == info.indices_ptr &&
                  p.vertex_offset == info.vertex_offset &&
                  p.index_offset == info.index_offset;
    }

    if (same_mesh) {
      // bump instance count
      current_batch->indirect_cmds[current_batch->num_draws - 1]
          .instanceCount++;
    } else {
      // start new indirect command
      ASSERT(current_batch->num_draws < MAX_RENDER_COMMANDS, "batch overflow");
      current_batch->draw_infos[current_batch->num_draws] = info;
      current_batch
          ->indirect_cmds[current_batch->num_draws] = VkDrawIndirectCommand{
          .vertexCount =
              info.index_count, // vertex-pulling: 1 vertex invocation per index
          .instanceCount = 1,
          .firstVertex   = 0,
          .firstInstance = i,
      };
      current_batch->num_draws++;
    }

    previous_permutated_idx = permutated_i;
  }

  // upload per-batch data (buffers are persistently mapped / DYNAMIC)
  auto upload = [](DrawBatch* b) {
    vk_update_buffer(&b->draw_info_buffer, b->draw_infos,
                     sizeof(MeshPrimitiveDrawInfo) * b->num_draws, 0);
    vk_update_buffer(&b->indirect_cmds_buffer, b->indirect_cmds,
                     sizeof(VkDrawIndirectCommand) * b->num_draws, 0);
  };

  for (uint32_t i = 0; i < f->num_opaque_batches; i++)
    upload(&f->opaque_batches[i]);

  for (uint32_t i = 0; i < f->num_transp_batches; i++)
    upload(&f->transp_batches[i]);
}

void render(Renderer* renderer, Resources* resources, float t) {
  RenderResources* render_resources = &renderer->resources;

  vk_begin_frame();

  const uint32_t          frame_idx = vk_get_frame_idx();
  RenderResources::Frame* frame     = &renderer->resources.frames[frame_idx];

  // Upload all frame gpu materials
  {
    vk_update_buffer(&frame->material_buffer, frame->materials,
                     sizeof(GPU_Material) * frame->num_materials, 0);
  }

  // Sort, build batches and upload instance and draw data
  // Call draw_batches later to draw that info
  {
    build_draw_batches(render_resources, frame);
  }

  // Render Frame
  {
    const VkExtent2D&     sc_extent  = vk_get_swapchain_extent();
    const RendererVkView& sc_view    = vk_get_swapchain_view();
    const RendererVkView& depth_view = renderer->resources.depth_view;

    // Resize Views
    {
      if (!vk_frame_is_skipped() &&
          (sc_extent.width > 0 && sc_extent.height > 0)) {

        if (renderer->last_sc_extent.width != sc_extent.width ||
            renderer->last_sc_extent.height != sc_extent.height) {
          recreate_render_pass_resources(&renderer->resources, sc_extent.width,
                                         sc_extent.height);
#if DEBUG
          resize_imgui(&renderer->v);
#endif
          renderer->last_sc_extent = sc_extent;
        }
      }
    }

#if DEBUG
    // Render Off-screen Preview Targets
    {
      pool_for_each(&resources->mesh_pool, [&](PoolHandle h, MeshResource& m) {
        if (m.num_vertices < 3) {
          return;
        }

        // Preview Root
        {
          VkBumpAlloc preview_root_alloc =
              vk_bump_alloc(sizeof(PreviewRoot), 16);
          PreviewRoot* preview_root = (PreviewRoot*)preview_root_alloc.cpu_ptr;

          // Bounding sphere of the bbox
          const glm::vec3 center = (m.bbox_min + m.bbox_max) * 0.5f;
          float           radius = glm::length(m.bbox_max - m.bbox_min) * 0.5f;
          if (radius < 1e-4f)
            radius = 0.5f;

          // Ortho: size on screen is independent of distance, so just keep the sphere
          // between near and far.
          const float dist = radius * 2.0f;

          const ViewProjectionInfo view_info = {
              .pos = {0, 0, dist}, .fwd = {0, 0, -1}, .up = {0, 1, 0}};
          const glm::mat4x4 view = get_view_m(&view_info);

          OrthographicProjectionInfo ortho = {
              .width       = (float)PREVIEW_SIZE_PX,
              .height      = (float)PREVIEW_SIZE_PX,
              .clip_near   = 0.01f,
              .clip_far    = dist + radius * 2.0f,
              .view_height = radius * 2.0f *
                             PREVIEW_PADDING, // world units visible vertically
          };
          const glm::mat4x4 proj = get_ortho_proj_m(&ortho);

          glm::mat4x4 model = glm::mat4x4(1);
          model = glm::rotate(model, glm::radians(25.0f), glm::vec3(1, 0, 0));
          model = glm::rotate(model, glm::radians(-35.0f), glm::vec3(0, 1, 0));
          model = glm::translate(model, -center);

          preview_root->mvp   = proj * view * model;
          preview_root->model = model;

          preview_root->vertices_ptr  = m.vk_vert_buf.vk_addr;
          preview_root->indices_ptr   = m.vk_idx_buf.vk_addr;
          preview_root->vertex_offset = 0;
          preview_root->index_offset  = 0;
          preview_root->index_count   = m.num_indices;
          preview_root->time          = t;

          m.preview_root_gpu_addr = preview_root_alloc.gpu_addr;
        }

        // Renderer Preview
        {
          ASSERT(m.preview_vk_image.vk_image != VK_NULL_HANDLE, "");
          ASSERT(m.preview_vk_view.vk_view != VK_NULL_HANDLE, "");
          ASSERT(m.preview_width_px > 0, "");
          ASSERT(m.preview_height_px > 0, "");
          ASSERT(m.preview_root_gpu_addr != 0, "");
          ASSERT(m.num_vertices >= 3, "");

          RendererVkRenderInfo preview_render_info = {
              .colors     = {{
                  .view        = &m.preview_vk_view,
                  .load_op     = VK_ATTACHMENT_LOAD_OP_CLEAR,
                  .store_op    = VK_ATTACHMENT_STORE_OP_STORE,
                  .clear_color = {.float32 = {0.0f, 0.0f, 0.0f, 1.0f}},
              }},
              .num_colors = 1,
              .depth =
                  {
                      .view        = &render_resources->preview_depth_view,
                      .load_op     = VK_ATTACHMENT_LOAD_OP_CLEAR,
                      .store_op    = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                      .clear_value = {.depth = 1.0f, .stencil = 0},
                  },
              .has_depth = true,
              .pos_x     = 0,
              .pos_y     = 0,
              .width     = m.preview_width_px,
              .height    = m.preview_height_px,
          };
          vk_begin_render(&preview_render_info);

          RendererVkDrawInfo draw_info = {
              .pipeline       = &render_resources->preview_pipeline,
              .root_addr      = m.preview_root_gpu_addr,
              .vertex_count   = m.num_indices,
              .instance_count = 1,
              .first_vertex   = 0,
              .first_instance = 0,
          };
          vk_draw(&draw_info);

          vk_end_render();
        }
      });
    }
#endif

    // Render Opaque Pass
    {
      RendererVkRenderInfo opaque_pass_render_info = {
          .colors     = {{
              .view        = &sc_view,
              .load_op     = VK_ATTACHMENT_LOAD_OP_CLEAR,
              .store_op    = VK_ATTACHMENT_STORE_OP_STORE,
              .clear_color = {.float32 = {0.8f, 0.8f, 0.8f, 1.0f}},
              // .clear_color = {.float32 = {0.99f, 0.9f, 1.0f}},
              // .clear_color = {.float32 = {0.1f, 0.1f, 0.1f, 1.0f}},
              // .clear_color = {.float32 = {0.0f, 0.0f, 0.0f, 1.0f}},
          }},
          .num_colors = 1,
          .depth =
              {
                  .view = &depth_view,
                  .load_op =
                      VK_ATTACHMENT_LOAD_OP_CLEAR, // Clear depth at start
                  .store_op = VK_ATTACHMENT_STORE_OP_STORE, // Save depth for
                  // transparent pass
                  .clear_value = {.depth   = 1.0f,
                                  .stencil = 0}, // Clear to far plane
              },
          .has_depth = true,
          .pos_x     = 0,
          .pos_y     = 0,
          .width     = sc_extent.width,
          .height    = sc_extent.height,
      };
      vk_begin_render(&opaque_pass_render_info);

      draw_batches(render_resources, frame, frame->opaque_batches,
                   frame->num_opaque_batches);

      vk_end_render();
    }

    // Render Transparent Pass
    {
      RendererVkRenderInfo transparent_pass_render_info = {
          .colors     = {{
              .view     = &sc_view,
              .load_op  = VK_ATTACHMENT_LOAD_OP_LOAD,
              .store_op = VK_ATTACHMENT_STORE_OP_STORE,
          }},
          .num_colors = 1,
          .depth =
              {
                  .view    = &depth_view,
                  .load_op = VK_ATTACHMENT_LOAD_OP_LOAD, // Read depth from
                                                         // previous opaque pass
                  .store_op = VK_ATTACHMENT_STORE_OP_STORE,
              },
          .has_depth = true,
          .pos_x     = 0,
          .pos_y     = 0,
          .width     = sc_extent.width,
          .height    = sc_extent.height,
      };
      vk_begin_render(&transparent_pass_render_info);

      draw_batches(render_resources, frame, frame->transp_batches,
                   frame->num_transp_batches);

#if DEBUG
      if (frame->debug.render) {
        VkBumpAlloc debug_lines_root_alloc =
            vk_bump_alloc(sizeof(DebugRoot), 8);
        DebugRoot* debug_lines_root =
            (DebugRoot*)debug_lines_root_alloc.cpu_ptr;
        debug_lines_root->view_proj = frame->debug.debug_view_proj;
        debug_lines_root->vertex_buffer =
            frame->debug.line_vertex_buffer.vk_addr;

        VkBumpAlloc debug_tris_root_alloc = vk_bump_alloc(sizeof(DebugRoot), 8);
        DebugRoot*  debug_tris_root = (DebugRoot*)debug_tris_root_alloc.cpu_ptr;
        debug_tris_root->view_proj  = frame->debug.debug_view_proj;
        debug_tris_root->vertex_buffer =
            frame->debug.triangle_vertex_buffer.vk_addr;

        RendererVkDrawInfo debug_lines_draw_info = {
            .pipeline       = &render_resources->debug_line_pipeline,
            .root_addr      = debug_lines_root_alloc.gpu_addr,
            .vertex_count   = frame->debug.num_line_vertices,
            .instance_count = 1,
            .first_vertex   = 0,
            .first_instance = 0,
        };
        vk_draw(&debug_lines_draw_info);

        RendererVkDrawInfo debug_tris_draw_info = {
            .pipeline       = &render_resources->debug_triagle_pipeline,
            .root_addr      = debug_tris_root_alloc.gpu_addr,
            .vertex_count   = frame->debug.num_triangle_vertices,
            .instance_count = 1,
            .first_vertex   = 0,
            .first_instance = 0,
        };
        vk_draw(&debug_tris_draw_info);
      }

      if (renderer->resources.editor.is_draw_grid) {
        RendererVkDrawInfo editor_grid_draw_info = {
            .pipeline       = &render_resources->grid_pipeline,
            .root_addr      = render_resources->editor.grid_addr,
            .vertex_count   = 3, // fullscreen triangle
            .instance_count = 1,
            .first_vertex   = 0,
            .first_instance = 0,
        };
        vk_draw(&editor_grid_draw_info);
      }
#endif

      vk_end_render();
    }

#if DEBUG
    // Render ImGui Pass
    {
      if (renderer->render_imgui) {
        RendererVkRenderInfo imgui_pass_render_info = {
            .colors     = {{
                .view     = &sc_view,
                .load_op  = VK_ATTACHMENT_LOAD_OP_LOAD,
                .store_op = VK_ATTACHMENT_STORE_OP_STORE,
            }},
            .num_colors = 1,
            .has_depth  = false,
            .pos_x      = 0,
            .pos_y      = 0,
            .width      = sc_extent.width,
            .height     = sc_extent.height,
        };
        vk_begin_render(&imgui_pass_render_info);

        // vk draw call
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), vk_current_cmd());

        vk_end_render();
      }
    }
#endif
  }

  vk_end_frame();

  // Setup next frame
  {
    frame->num_opaque_batches    = 0;
    frame->num_transp_batches    = 0;
    frame->num_materials         = 0;
    frame->num_draws             = 0;
    frame->num_sorted_draw_calls = 0;
    frame->debug.render          = false;
    frame->debug.debug_view_proj = glm::mat4x4(1);
    renderer->render_imgui       = false;
  }
}
