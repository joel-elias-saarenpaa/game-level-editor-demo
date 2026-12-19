#include "editor/editor.hpp"
#include "editor/console.hpp"
#include "editor/file_ui.hpp"
#include "editor/find_ui.hpp"
#include "editor/import_ui.hpp"
#include "editor/shortcuts.hpp"
#include "renderer/camera.hpp"
#include "renderer/cube.hpp"
#include "renderer/grid.hpp"
#include "renderer/mesh.hpp"
#include "renderer/renderer_types.hpp"

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <cr.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <cstdio>

static bool ray_vs_bbox(Ray              ray,
                        glm::vec3        bbox_min,
                        glm::vec3        bbox_max,
                        const glm::mat4& T,
                        RayHit*          out) {
  glm::mat4 inv_T = glm::inverse(T);

  // ray into local space; dir is NOT normalized so t is the same in both spaces
  glm::vec3 lo = glm::vec3(inv_T * glm::vec4(ray.origin, 1.0f));
  glm::vec3 ld = glm::vec3(inv_T * glm::vec4(ray.dir, 0.0f));

  float t_near    = -1e30f;
  float t_far     = 1e30f;
  int   near_axis = 0, far_axis = 0;
  float near_sign = -1.0f, far_sign = 1.0f;

  for (int i = 0; i < 3; i++) {
    if (fabsf(ld[i]) < 1e-8f) {
      // parallel to slab: miss if origin is outside it
      if (lo[i] < bbox_min[i] || lo[i] > bbox_max[i])
        return false;
      continue;
    }

    float inv_d = 1.0f / ld[i];
    float t0    = (bbox_min[i] - lo[i]) * inv_d;
    float t1    = (bbox_max[i] - lo[i]) * inv_d;
    float s0    = -1.0f; // min face -> outward normal is -axis
    float s1    = 1.0f;

    if (t0 > t1) {
      float tmp = t0;
      t0        = t1;
      t1        = tmp;
      tmp       = s0;
      s0        = s1;
      s1        = tmp;
    }

    if (t0 > t_near) {
      t_near    = t0;
      near_axis = i;
      near_sign = s0;
    }
    if (t1 < t_far) {
      t_far    = t1;
      far_axis = i;
      far_sign = s1;
    }

    if (t_near > t_far)
      return false;
  }

  if (t_far < 0.0f)
    return false; // box behind ray

  float t;
  int   axis;
  float sign;
  if (t_near >= 0.0f) {
    t    = t_near;
    axis = near_axis;
    sign = near_sign;
  } else {
    t    = t_far;
    axis = far_axis;
    sign = far_sign;
  } // origin inside box

  glm::vec3 local_n(0.0f);
  local_n[axis] = sign;

  out->pos    = ray.origin + ray.dir * t;
  out->normal = glm::normalize(glm::transpose(glm::mat3(inv_T)) * local_n);
  return true;
}

static bool ray_vs_triangle(const Ray&       ray,
                            const glm::vec3& v0,
                            const glm::vec3& v1,
                            const glm::vec3& v2,
                            TriangleHit*     hit,
                            bool             cull_backface = false,
                            float            eps           = 1e-8f) {
  const glm::vec3 e1 = v1 - v0;
  const glm::vec3 e2 = v2 - v0;

  const glm::vec3 p   = glm::cross(ray.dir, e2);
  const float     det = glm::dot(e1, p);

  if (cull_backface) {
    if (det < eps)
      return false;
  } else {
    if (glm::abs(det) < eps)
      return false;
  }

  const float     invDet = 1.0f / det;
  const glm::vec3 s      = ray.origin - v0;

  const float u = glm::dot(s, p) * invDet;
  if (u < 0.0f || u > 1.0f)
    return false;

  const glm::vec3 q = glm::cross(s, e1);
  const float     v = glm::dot(ray.dir, q) * invDet;
  if (v < 0.0f || u + v > 1.0f)
    return false;

  const float t = glm::dot(e2, q) * invDet;
  if (t < 0.0f)
    return false;

  hit->t  = t;
  hit->uv = glm::vec2(u, v);
  return true;
}

// Returns the closest hit t (world-space units, since the local ray's dir is
// not normalized) of a world-space ray against every triangle of the mesh.
static bool ray_vs_mesh(const Ray&          ray,
                        const MeshResource* mr,
                        const glm::mat4&    world_m,
                        float*              out_t) {
  const MeshVertex* vertices = (const MeshVertex*)mr->vk_vert_buf.mapped;
  const uint32_t*   indices  = (const uint32_t*)mr->vk_idx_buf.mapped;
  if (!vertices)
    return false;

  // World ray -> mesh-local space
  const glm::mat4 inv_m = glm::inverse(world_m);
  Ray             lr;
  lr.origin = glm::vec3(inv_m * glm::vec4(ray.origin, 1.0f));
  lr.dir    = glm::vec3(inv_m * glm::vec4(ray.dir, 0.0f)); // not normalized

  bool  any  = false;
  float best = FLT_MAX;

  auto test = [&](uint32_t a, uint32_t b, uint32_t c) {
    TriangleHit h = {};
    if (ray_vs_triangle(lr, vertices[a].pos, vertices[b].pos, vertices[c].pos,
                        &h) &&
        h.t < best) {
      best = h.t;
      any  = true;
    }
  };

  for (uint32_t pi = 0; pi < mr->num_primitives; pi++) {
    const MeshPrimitive& prim = mr->primitives[pi];

    if (indices && prim.index_count > 0) {
      for (uint32_t i = 0; i + 2 < prim.index_count; i += 3) {
        test(prim.vertex_offset + indices[prim.index_offset + i + 0],
             prim.vertex_offset + indices[prim.index_offset + i + 1],
             prim.vertex_offset + indices[prim.index_offset + i + 2]);
      }
    } else {
      for (uint32_t i = 0; i + 2 < prim.vertex_count; i += 3) {
        test(prim.vertex_offset + i, prim.vertex_offset + i + 1,
             prim.vertex_offset + i + 2);
      }
    }
  }

  if (any)
    *out_t = best;
  return any;
}

static void text_ellipsis(const char* text, float max_w) {
  if (ImGui::CalcTextSize(text).x <= max_w) {
    ImGui::TextUnformatted(text);
    return;
  }

  const float avail = max_w - ImGui::CalcTextSize("...").x;
  const char* end   = text; // end of the longest prefix that fits
  const char* p     = text;

  while (*p) {
    // advance one UTF-8 codepoint
    const char* next = p + 1;
    while ((*next & 0xC0) == 0x80)
      next++;

    if (ImGui::CalcTextSize(text, next).x > avail)
      break;
    end = p = next;
  }

  char buf[256];
  snprintf(buf, sizeof(buf), "%.*s...", (int)(end - text), text);
  ImGui::TextUnformatted(buf);
}

void editor_init(EditorContext* ctx) {
  MemoryArenas a = ctx->arenas;
  Editor*      e = ctx->editor;
  Renderer*    r = ctx->renderer;

  // Init Renderer
  {
    r->camera.fly = {
        .position  = {0.0f, 2.0f, 20.0f},
        .front     = {0.0f, 0.0f, -1.0f},
        .up        = {0.0f, 1.0f, 0.0f},
        .right     = {1.0f, 0.0f, 0.0f},
        .world_up  = {0.0f, 1.0f, 0.0f},
        .yaw       = -1.5707963f, // -90 deg (facing -Z)
        .pitch     = 0.0f,
        .min_pitch = -1.50f,
        .max_pitch = 1.50f,
    };
  }

  // Init Editor
  {
    e->is_request_app_quit = false;
    e->is_show_imgui_demo  = false;
    e->is_simulate_game    = false;

    e->active_file.is_ui_want_open = false;
    nodes_init(&e->active_file.nodes);

    e->import_ui.open = true;

    init_shortcuts(e);
    console_init();
    // console_capture_stdout();

    e->imguizmo_op   = ImGuizmo::TRANSLATE;
    e->imguizmo_mode = ImGuizmo::LOCAL;
  }
}

void editor_shut(EditorContext* ctx) {
  MemoryArenas arenas = ctx->arenas;
  Editor*      editor = ctx->editor;

  // console_release_stdout();
  console_shutdown();
  nodes_shut(&editor->active_file.nodes);
}

// Reads the fly camera input via ImGui and feeds update_fly_camera.
// Only pumps input when the viewport has focus — i.e. when the user is
// not typing into an ImGui text field and not hovering an interactive
// panel that wants the mouse.
// Returns true if the camera is actively being moved this frame (i.e.
// RMB is held and the viewport has focus). The caller assigns this to
// editor->is_move_camera.
// --- ImGui-only fly camera ------------------------------------------------
static bool update_fly_camera_imgui(Editor*   editor,
                                    Camera*   camera,
                                    glm::vec2 mouse_delta,
                                    float     dt) {
  ImGuiIO& io = ImGui::GetIO();

  constexpr ImGuiMouseButton kLookButton = ImGuiMouseButton_Right;

  // Latch: start only when RMB goes down over the viewport,
  // keep going until RMB is released.
  if (ImGui::IsMouseClicked(kLookButton) && editor->is_viewport_hovered) {
    editor->is_camera_captured = true;
  }
  if (!ImGui::IsMouseDown(kLookButton)) {
    editor->is_camera_captured = false;
  }

  const bool active = editor->is_camera_captured;

  glm::vec2 move_input     = {0.0f, 0.0f};
  glm::vec2 look_input     = {0.0f, 0.0f};
  bool      is_camera_down = false;
  bool      is_camera_up   = false;
  bool      is_camera_fast = false;

  if (active) {
    // --- Movement (WASD) ---------------------------------------------
    if (ImGui::IsKeyDown(ImGuiKey_W))
      move_input.y += 1.0f;
    if (ImGui::IsKeyDown(ImGuiKey_S))
      move_input.y -= 1.0f;
    if (ImGui::IsKeyDown(ImGuiKey_D))
      move_input.x += 1.0f;
    if (ImGui::IsKeyDown(ImGuiKey_A))
      move_input.x -= 1.0f;

    // --- Vertical (Space / Ctrl) -------------------------------------
    if (ImGui::IsKeyDown(ImGuiKey_Space))
      is_camera_up = true;
    if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl))
      is_camera_down = true;

    // --- Speed (Shift) -----------------------------------------------
    if (ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
        ImGui::IsKeyDown(ImGuiKey_RightShift)) {
      is_camera_fast = true;
    }

    // --- Look --------------------------------------------------------
    // Delta is already in pixels; scale to taste.
    constexpr float kMouseSensitivity = 1.0f;
    look_input.x                      = mouse_delta.x * kMouseSensitivity;
    look_input.y                      = -mouse_delta.y * kMouseSensitivity;
  }

  update_fly_camera(camera, move_input, look_input, is_camera_down,
                    is_camera_up, is_camera_fast, dt);

  return active;
}

void editor_update(EditorContext* ctx) {
  MemoryArenas arenas     = ctx->arenas;
  Editor*      editor     = ctx->editor;
  Game*        game       = ctx->game;
  SDL_Window*  sdl_window = ctx->window;
  Renderer*    renderer   = ctx->renderer;
  Resources*   resources  = ctx->resources;
  const float  dt         = ctx->dt;

  // Begin frame
  editor->is_request_app_quit             = false;
  editor->is_move_camera                  = false;
  renderer->resources.editor.is_draw_grid = false;

  if (ImGui::IsKeyPressed(ImGuiKey_Tab)) {
    editor->is_simulate_game = !editor->is_simulate_game;

    if (!editor->is_simulate_game) {
      SDL_SetWindowRelativeMouseMode(ctx->window, false);
      SDL_ShowCursor();

      ASSERT(game, "");
      ASSERT(game->nodes.is_init, "");
      PlayerData* player = get_player(&game->nodes);
      if (player) {
        ASSERT(player->character, "");
        editor->last_player_pos = get_character_position(player->character);
        editor->last_player_rot = get_character_rotation(player->character);
        destroy_character(player->character);
        player = nullptr;
      }
    }

    if (editor->is_simulate_game) {
      SDL_SetWindowRelativeMouseMode(ctx->window, true);
      SDL_HideCursor();

      // Copy initial state to simulation
      game->nodes = editor->active_file.nodes;

      glm::vec3      player_pos = {0, 1, 0};
      NodeHandle     handle     = add_node(&game->nodes, NodeType::PLAYER,
                                           /*no parent=*/INVALID_NODE_HANDLE,
                                           /*position=*/player_pos);
      HierarchyNode* hn         = pool_get(&game->nodes.hierarchy, handle);
      ASSERT(hn, "");
      PlayerData* player = pool_get(&game->nodes.player, hn->payload);
      ASSERT(player, "");
      create_character(player->character, player_pos, glm::quat(1.0f, 0, 0, 0));

      player->external_velocity = {0, 0, 0};
      ASSERT(player->character, "");
      set_character_position(player->character, editor->last_player_pos);
      set_character_rotation(player->character, editor->last_player_rot);
    }
  }

  if (editor->is_simulate_game) {
    return;
  }

  Camera*        camera     = &renderer->camera;
  const uint32_t render_w   = (uint32_t)renderer->last_sc_extent.width;
  const uint32_t render_h   = (uint32_t)renderer->last_sc_extent.height;
  const bool     has_extent = render_w > 0 && render_h > 0;

  ViewProjectionInfo view_info       = {{0, 0, 0}, {0, 0, -1}, {0, 1, 0}};
  glm::mat4          cam_proj_m      = glm::mat4(1);
  glm::mat4          cam_view_m      = glm::mat4(1);
  glm::mat4          cam_view_proj_m = glm::mat4(1);

  const float grid_size = 0.5f;

  const bool is_snap_input = ImGui::IsKeyDown(ImGuiKey_LeftCtrl);

  if (has_extent) {
    // Update camera
    {
      float mdx = 0.0f, mdy = 0.0f;
      SDL_GetRelativeMouseState(&mdx, &mdy);
      glm::vec2 mouse_delta = {mdx, mdy};

      editor->is_move_camera =
          update_fly_camera_imgui(editor, camera, mouse_delta, dt);

      if (editor->is_move_camera) {
        if (!editor->is_relative_mouse_applied) {
          editor->is_relative_mouse_applied = true;
          SDL_GetGlobalMouseState(&editor->last_mouse_state.x,
                                  &editor->last_mouse_state.y);
          SDL_SetWindowRelativeMouseMode(sdl_window, true);
          SDL_HideCursor();
        }
      } else if (editor->is_relative_mouse_applied) {
        editor->is_relative_mouse_applied = false;
        SDL_SetWindowRelativeMouseMode(sdl_window, false);
        SDL_WarpMouseGlobal(editor->last_mouse_state.x,
                            editor->last_mouse_state.y);
        SDL_ShowCursor();
      }
    }

    view_info  = fly_camera_to_view_info(camera);
    cam_view_m = get_view_m(&view_info);

    PerspectiveProjectionInfo perspective_info = {
        .width     = static_cast<float>(render_w),
        .height    = static_cast<float>(render_h),
        .clip_near = 0.01f,
        .clip_far  = 1000.0f,
        .fovy_deg  = 60.0f,
    };
    cam_proj_m = get_persp_proj_m(&perspective_info);

    cam_view_proj_m = cam_proj_m * cam_view_m;
  }

  // ImGui viewport backdrop
  {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##viewport_backdrop", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollWithMouse);

    // Selection Transform Gizmo
    {
      if (is_valid(editor->active_file.selected_node)) {
        HierarchyNode* hn = pool_get(&editor->active_file.nodes.hierarchy,
                                     editor->active_file.selected_node);

        // Switch operation with keys
        if (ImGui::IsKeyPressed(ImGuiKey_W))
          editor->imguizmo_op = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E))
          editor->imguizmo_op = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R))
          editor->imguizmo_op = ImGuizmo::SCALE;

        // Tell ImGuizmo where to draw
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(); // draw into current ImGui window
        ImVec2 pos  = ImGui::GetWindowPos();
        ImVec2 size = ImGui::GetWindowSize();
        ImGuizmo::SetRect(pos.x, pos.y, size.x, size.y);

        if (editor->imguizmo_mode == ImGuizmo::LOCAL) {
          // view/proj/model are float[16], column-major (OpenGL layout)
          Transform& lt = hn->local_transform;
          glm::mat4  m =
              glm::translate(glm::mat4(1.0f), lt.local_position) *
              glm::mat4_cast(glm::quat(glm::radians(lt.local_euler_degrees))) *
              glm::scale(glm::mat4(1.0f), lt.local_scale);

          glm::mat4 gizmo_proj = glm::perspectiveRH_NO(
              glm::radians(60.0f), (float)render_w / (float)render_h, 0.01f,
              1000.0f);

          float snap_values[3] = {0, 0, 0};
          switch (editor->imguizmo_op) {
          case ImGuizmo::TRANSLATE:
            snap_values[0] = snap_values[1] = snap_values[2] =
                grid_size; // world units
            break;
          case ImGuizmo::ROTATE:
            snap_values[0] = snap_values[1] = snap_values[2] = 15.0f; // degrees
            break;
          case ImGuizmo::SCALE:
            snap_values[0] = snap_values[1] = snap_values[2] =
                0.1f; // scale step
            break;
          default:
            break;
          }

          ImGuizmo::Manipulate(glm::value_ptr(cam_view_m),
                               glm::value_ptr(gizmo_proj), editor->imguizmo_op,
                               editor->imguizmo_mode, glm::value_ptr(m),
                               nullptr, // deltaMatrix
                               is_snap_input ? snap_values : nullptr);

          if (ImGuizmo::IsUsing()) {
            lt.local_position = glm::vec3(m[3]);

            if (is_snap_input && editor->imguizmo_op == ImGuizmo::TRANSLATE) {
              lt.local_position =
                  glm::round(lt.local_position / grid_size) * grid_size;
            }

            glm::vec3 scale = {glm::length(glm::vec3(m[0])),
                               glm::length(glm::vec3(m[1])),
                               glm::length(glm::vec3(m[2]))};
            lt.local_scale  = scale;

            glm::mat3 rot_m(glm::vec3(m[0]) / scale.x,
                            glm::vec3(m[1]) / scale.y,
                            glm::vec3(m[2]) / scale.z);

            lt.local_euler_degrees =
                glm::degrees(glm::eulerAngles(glm::quat_cast(rot_m)));
          }
        }
      }
    }

    editor->is_viewport_hovered =
        ImGui::IsWindowHovered() && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing();

    // Mesh Placement Preview
    {
      MeshPlacementPreview* preview = &editor->mesh_placement_preview;
      preview->active               = false;

      const ImRect drop_rect(
          vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y));
      if (ImGui::BeginDragDropTargetCustom(drop_rect,
                                           ImGui::GetID("##viewport_drop"))) {
        const ImGuiPayload* p = ImGui::AcceptDragDropPayload(
            "MESH_HANDLE", ImGuiDragDropFlags_AcceptBeforeDelivery |
                               ImGuiDragDropFlags_AcceptNoDrawDefaultRect);

        if (p) {
          PoolHandle mesh_handle = *(const PoolHandle*)p->Data;

          // Mouse to viewport-local pixels
          const ImVec2 mouse_pos_px = ImGui::GetMousePos();

          const ImVec2 mouse_ndc = {
              ((mouse_pos_px.x - vp->Pos.x) / vp->Size.x) * 2.0f - 1.0f,
              ((mouse_pos_px.y - vp->Pos.y) / vp->Size.y) * 2.0f - 1.0f};

          const float nx = mouse_ndc.x;
          const float ny = mouse_ndc.y;

          glm::mat4 inv_vp = glm::inverse(cam_proj_m * cam_view_m);
          // z=0 near for Vulkan; use -1 for GL-style
          glm::vec4 near_p = inv_vp * glm::vec4(nx, ny, 0.0f, 1.0f);
          glm::vec4 far_p  = inv_vp * glm::vec4(nx, ny, 1.0f, 1.0f);
          near_p /= near_p.w;
          far_p /= far_p.w;
          Ray ray = {
              glm::vec3(near_p),
              glm::normalize(glm::vec3(far_p) - glm::vec3(near_p)),
          };

          RayHit floor_hit    = {};
          bool   is_floor_hit = false;
          if (fabs(ray.dir.y) > 1e-6f) {
            float t = -ray.origin.y / ray.dir.y;
            if (t > 0) {
              floor_hit.pos    = ray.origin + ray.dir * t;
              floor_hit.normal = {0, 1, 0};
              is_floor_hit     = true;
            }
          }

          if (is_floor_hit) {
            preview->mesh   = mesh_handle;
            preview->hit    = floor_hit;
            preview->active = true;

            if (is_snap_input) {
              preview->pos = glm::round(floor_hit.pos / grid_size) * grid_size;
            } else {
              preview->pos = floor_hit.pos;
            }

            // Place mesh
            if (p->IsDelivery()) {
              NodeHandle handle =
                  add_node(&editor->active_file.nodes, NodeType::STATIC_MESH,
                           /*no parent=*/INVALID_NODE_HANDLE,
                           /*position=*/preview->pos);
              HierarchyNode* hn =
                  pool_get(&editor->active_file.nodes.hierarchy, handle);
              StaticMeshData* sm = pool_get(
                  &editor->active_file.nodes.static_meshes, hn->payload);

              // Set mesh handle
              {
                sm->mesh_resource_handle = preview->mesh;
              }

              // Create physics body
              {
                MemoryArenaCheckpoint cp = mem_arena_checkpoint(arenas.temp);

                MeshResource* mr =
                    pool_get(&resources->mesh_pool, preview->mesh);

                const MeshVertex* vertices =
                    (MeshVertex*)mr->vk_vert_buf.mapped;
                const uint32_t* indices = (uint32_t*)mr->vk_idx_buf.mapped;
                ASSERT(vertices && indices, "");

                uint32_t total_verts = 0, total_idx = 0;
                for (uint32_t i = 0; i < mr->num_primitives; i++) {
                  total_verts += mr->primitives[i].vertex_count;
                  total_idx += mr->primitives[i].index_count;
                }

                JPH::Float3* jolt_vertices = mem_arena_alloc_array(
                    arenas.temp, JPH::Float3, total_verts);
                uint32_t num_jolt_verts = 0;

                JPH::IndexedTriangle* jolt_triangles = mem_arena_alloc_array(
                    arenas.temp, JPH::IndexedTriangle, total_idx / 3);
                uint32_t num_jolt_tris = 0;

                for (uint32_t i = 0; i < mr->num_primitives; i++) {
                  MeshPrimitive* prim                = &mr->primitives[i];
                  size_t         current_vertex_base = num_jolt_verts;

                  // Transform local vertex positions into world space using the node matrix
                  for (uint32_t vi = 0; vi < prim->vertex_count; ++vi) {
                    uint32_t         global_v_idx = prim->vertex_offset + vi;
                    const glm::vec3& pos          = vertices[global_v_idx].pos;

                    jolt_vertices[num_jolt_verts++] =
                        JPH::Float3(pos.x, pos.y, pos.z);
                  }

                  // Build triangles offsetting by the newly added batch base
                  for (uint32_t ii = 0; ii < prim->index_count; ii += 3) {
                    uint32_t i0 = indices[prim->index_offset + ii + 0] +
                                  current_vertex_base;
                    uint32_t i1 = indices[prim->index_offset + ii + 1] +
                                  current_vertex_base;
                    uint32_t i2 = indices[prim->index_offset + ii + 2] +
                                  current_vertex_base;

                    jolt_triangles[num_jolt_tris++] =
                        JPH::IndexedTriangle(i0, i1, i2);
                  }
                }

                JPH::VertexList jph_vert_list(num_jolt_verts);
                for (uint32_t i = 0; i < num_jolt_verts; i++) {
                  jph_vert_list[i] = jolt_vertices[i];
                }

                JPH::IndexedTriangleList jph_tris_list(num_jolt_tris);
                for (uint32_t i = 0; i < num_jolt_tris; i++) {
                  jph_tris_list[i] = jolt_triangles[i];
                }

                glm::mat4 transform = glm::mat4(1);
                create_static_shape(&sm->physics_body, &jph_vert_list,
                                    &jph_tris_list, transform);

                mem_arena_restore(cp);
              }

              editor->active_file.selected_node = handle;
              preview->active                   = false;
            }
          }
        }
        ImGui::EndDragDropTarget();
      }

      // Render mesh placement preview
      if (preview->active) {
        MeshResource* m = pool_get(&resources->mesh_pool, preview->mesh);
        ASSERT(m, "");

        glm::mat4 model_m = glm::mat4(1);
        model_m           = glm::translate(preview->pos);

        for (uint32_t i = 0; i < m->num_primitives; i++) {
          MeshPrimitive* p = &m->primitives[i];
          ASSERT(p, "");

          GPU_Material material = {
              .tint = {0, 1, 0, 0.5f},
          };

          MaterialPipelineKey key = {};
          key.set_blend(BlendMode::BLEND_ALPHA);
          key.set_cull(CullMode::CULL_BACK);
          key.set_color(ColorFormat::COLOR_FMT_RGBA8_UNORM);
          key.set_depth(DepthFormat::DEPTH_FMT_D32);
          key.depth_test  = true;
          key.depth_write = false;

          MeshPrimitiveRenderInfo primitive_render_info = {
              .view_proj_m   = cam_view_proj_m,
              .model_m       = model_m,
              .mesh          = m,
              .material      = material,
              .pipeline_key  = key,
              .vertex_offset = p->vertex_offset,
              .index_offset  = p->index_offset,
              .index_count   = p->index_count,
          };
          render_mesh_primitive(renderer, &primitive_render_info);
        }
      }
    }

    // Select mesh from scene
    {
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
          editor->is_viewport_hovered) {
        const ImVec2 mouse_pos_px = ImGui::GetMousePos();
        const float  nx =
            ((mouse_pos_px.x - vp->Pos.x) / vp->Size.x) * 2.0f - 1.0f;
        const float ny =
            ((mouse_pos_px.y - vp->Pos.y) / vp->Size.y) * 2.0f - 1.0f;

        glm::mat4 inv_vp = glm::inverse(cam_proj_m * cam_view_m);
        glm::vec4 near_p = inv_vp * glm::vec4(nx, ny, 0.0f, 1.0f);
        glm::vec4 far_p  = inv_vp * glm::vec4(nx, ny, 1.0f, 1.0f);
        near_p /= near_p.w;
        far_p /= far_p.w;
        Ray ray = {
            glm::vec3(near_p),
            glm::normalize(glm::vec3(far_p) - glm::vec3(near_p)),
        };

        NodeHandle closest_node = INVALID_NODE_HANDLE;
        float      closest_t    = FLT_MAX;

        pool_for_each(
            &editor->active_file.nodes.hierarchy,
            [&](NodeHandle h, HierarchyNode& n) {
              if (n.type != NodeType::STATIC_MESH)
                return;

              StaticMeshData* sm =
                  pool_get(&editor->active_file.nodes.static_meshes, n.payload);
              ASSERT(sm, "");
              MeshResource* mr =
                  pool_get(&resources->mesh_pool, sm->mesh_resource_handle);
              ASSERT(mr, "");

              // Cheap bbox early-out
              RayHit box_hit;
              if (!ray_vs_bbox(ray, mr->bbox_min, mr->bbox_max,
                               n.computed_world_transform, &box_hit))
                return;

              // Exact test; keep the nearest triangle hit across all nodes
              float t;
              if (ray_vs_mesh(ray, mr, n.computed_world_transform, &t) &&
                  t < closest_t) {
                closest_t    = t;
                closest_node = h;
              }
            });

        editor->active_file.selected_node = closest_node;
      }
    }
    ImGui::End();
  }

  // Render nodes
  {
    Nodes* nodes = &editor->active_file.nodes;
    update_transform_hierarchy(nodes);

    // Render
    pool_for_each(&nodes->hierarchy, [&](NodeHandle h, HierarchyNode& n) {
      if (n.type == NodeType::STATIC_MESH) {
        StaticMeshData* sm = pool_get(&nodes->static_meshes, n.payload);

        MeshResource* mr =
            pool_get(&resources->mesh_pool, sm->mesh_resource_handle);
        ASSERT(mr, "");

        const glm::mat4x4& model_world_matrix = n.computed_world_transform;

        for (uint32_t i = 0; i < mr->num_primitives; i++) {
          MeshPrimitive* p = &mr->primitives[i];
          ASSERT(p, "");

          NodeHandle selected_node = editor->active_file.selected_node;

          GPU_Material        material = {};
          MaterialPipelineKey key      = {};
          key.set_blend(BlendMode::BLEND_OPAQUE);
          key.set_cull(CullMode::CULL_BACK);
          key.set_color(ColorFormat::COLOR_FMT_RGBA8_UNORM);
          key.set_depth(DepthFormat::DEPTH_FMT_D32);
          key.depth_test  = true;
          key.depth_write = true;

          if (is_valid(selected_node) && selected_node.index == h.index &&
              selected_node.generation == h.generation) {
            material.tint = {1, 0, 0, 0.5f};
            key.set_blend(BlendMode::BLEND_ALPHA);
            key.set_cull(CullMode::CULL_BACK);
            key.set_color(ColorFormat::COLOR_FMT_RGBA8_UNORM);
            key.set_depth(DepthFormat::DEPTH_FMT_D32);
            key.depth_test  = true;
            key.depth_write = false;
          }

          MeshPrimitiveRenderInfo primitive_render_info = {
              .view_proj_m   = cam_view_proj_m,
              .model_m       = model_world_matrix,
              .mesh          = mr,
              .material      = material,
              .pipeline_key  = key,
              .vertex_offset = p->vertex_offset,
              .index_offset  = p->index_offset,
              .index_count   = p->index_count,
          };
          render_mesh_primitive(renderer, &primitive_render_info);
        }
      }
    });
  }

  // Render last player
  {
    MeshResource* mr = resources->cube_mesh;
    ASSERT(mr, "");

    glm::mat4 model_m =
        glm::translate(glm::mat4(1.0f), editor->last_player_pos);
    model_m = glm::scale(model_m, {1, 2, 1});
    model_m *= glm::mat4_cast(editor->last_player_rot);

    MeshPrimitive p;
    get_cube_draw_primitive(0, &p);

    GPU_Material material = {};
    material.tint         = {1.0f, 0, 0, 0.1f};
    material.type         = MaterialType::MATERIAL_TYPE_NONE;

    MaterialPipelineKey key = {};
    key.set_blend(BlendMode::BLEND_ALPHA);
    key.set_cull(CullMode::CULL_NONE);
    key.set_color(ColorFormat::COLOR_FMT_RGBA8_UNORM);
    key.set_depth(DepthFormat::DEPTH_FMT_D32);
    key.depth_test  = true;
    key.depth_write = false;

    MeshPrimitiveRenderInfo primitive_render_info = {
        .view_proj_m   = cam_view_proj_m,
        .model_m       = model_m,
        .mesh          = mr,
        .material      = material,
        .pipeline_key  = key,
        .vertex_offset = p.vertex_offset,
        .index_offset  = p.index_offset,
        .index_count   = p.index_count,
    };
    render_mesh_primitive(renderer, &primitive_render_info);
  }

  if (has_extent) {
    // Render Grid
    {
      GridRenderInfo grid_render_info = {};
      grid_render_info.view           = cam_view_m;
      grid_render_info.proj           = cam_proj_m;
      grid_render_info.camera_pos     = view_info.pos;

      grid_render_info.plane_y          = 0.0f;
      grid_render_info.grid_size        = grid_size;
      grid_render_info.major_every      = 10.0f;
      grid_render_info.line_width_axis  = 0.10f;
      grid_render_info.line_width_major = 0.005f;
      grid_render_info.line_width_minor = 0.001f;
      grid_render_info.fade_near        = 10.0f;
      grid_render_info.fade_far         = 300.0f;

      grid_render_info.axis_color_x = glm::vec4(0.86f, 0.30f, 0.32f, 1.00f);
      grid_render_info.axis_color_z = glm::vec4(0.32f, 0.56f, 0.90f, 1.00f);
      grid_render_info.major_color  = glm::vec4(0.50f, 0.55f, 0.62f, 0.65f);
      grid_render_info.minor_color  = glm::vec4(0.38f, 0.42f, 0.50f, 0.28f);

      render_grid(renderer, &grid_render_info);
    }
  }

  // Render previews
  {
    const ImGuiPayload* p = ImGui::GetDragDropPayload();

    if (p && p->IsDataType("MESH_HANDLE")) {
      PoolHandle    h = *(const PoolHandle*)p->Data;
      MeshResource* m = pool_get(&resources->mesh_pool, h);

      if (m && m->preview_imgui_tex != VK_NULL_HANDLE) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 sz((float)m->preview_width_px * 0.5f,
                        (float)m->preview_height_px * 0.5f);
        const ImVec2 a(mouse.x + 12.0f, mouse.y + 12.0f);
        const ImVec2 b(a.x + sz.x, a.y + sz.y);

        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddImage((ImTextureID)(uintptr_t)m->preview_imgui_tex, a, b);
      }
    }

    if (!editor->is_move_camera && !p) {
      ImGui::Begin("Mesh Previews");

      const float window_w = ImGui::GetContentRegionAvail().x;
      const float spacing  = ImGui::GetStyle().ItemSpacing.x;
      float       cursor_x = 0.0f;
      uint32_t    index    = 0;

      pool_for_each(&resources->mesh_pool, [&](PoolHandle h, MeshResource& m) {
        if (m.preview_imgui_tex == VK_NULL_HANDLE || m.num_vertices < 3 ||
            m.preview_width_px == 0 || m.preview_height_px == 0) {
          return;
        }

        const ImVec2 size((float)m.preview_width_px,
                          (float)m.preview_height_px);

        // Wrap to the next row if this preview doesn't fit
        if (cursor_x > 0.0f && cursor_x + size.x > window_w) {
          cursor_x = 0.0f;
        } else if (cursor_x > 0.0f) {
          ImGui::SameLine();
        }

        ImGui::PushID((int)index);
        ImGui::BeginGroup();

        const ImVec2 img_pos = ImGui::GetCursorScreenPos();
        ImGui::Image((ImTextureID)(uintptr_t)m.preview_imgui_tex, size);

        // Overlay a button on the image to give it an ID
        ImGui::SetCursorScreenPos(img_pos);
        ImGui::InvisibleButton("##drag", size);

        if (ImGui::BeginDragDropSource(
                ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
          ImGui::SetDragDropPayload("MESH_HANDLE", &h, sizeof(PoolHandle));
          ImGui::EndDragDropSource();
        }

        // Tooltip must be checked on the button, before the label moves the cursor
        const bool hovered = ImGui::IsItemHovered();

        ImGui::EndGroup();
        ImGui::PopID();

        if (hovered && !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
          ImGui::SetTooltip("%s [%u]\n%u verts", m.str_id, index,
                            m.num_vertices);
        }

        cursor_x += size.x + spacing;
        index++;
      });

      ImGui::End();
    }
  }
}
