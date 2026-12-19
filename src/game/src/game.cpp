#include "game/game.hpp"
#include "asset_registry/asset_registry.hpp"
#include "core/memory.hpp"
#include "nodes/nodes.hpp"
#include "renderer/camera.hpp"
#include "renderer/cube.hpp"
#include "renderer/mesh.hpp"
#include "renderer/projection.hpp"
#include "renderer/render_debug.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <simdjson.h>

#include <stb_image.h>

void game_init(MemoryArenas arenas, Game* game) {
  Renderer*        renderer  = game->renderer;
  RenderResources* resources = &renderer->resources;
  Camera*          camera    = &renderer->camera;
  Nodes*           nodes     = &game->nodes;
  nodes_init(nodes);

  camera->orbit = {
      .position  = {0, 0, 0},
      .target    = {0, 0, 0},
      .distance  = 3.0f,
      .yaw       = 0,
      .pitch     = 0,
      .min_pitch = -1.5f,
      .max_pitch = 1.5f,
  };
}

void game_shut(MemoryArenas arenas, Game* game) {
  Nodes* nodes = &game->nodes;
  if (nodes->is_init)
    nodes_shut(nodes);
}

void game_update(MemoryArenas arenas, Game* game, float dt) {
  Renderer*      renderer  = game->renderer;
  Resources*     resources = game->resources;
  Camera*        camera    = &renderer->camera;
  UserGameInput* input     = &game->input;
  Nodes*         nodes     = &game->nodes;
  PlayerData*    player    = get_player(nodes);

  ASSERT(player, "");
  if (!player) {
    return;
  }

  const glm::vec2 look_input = input->look;

  const uint32_t render_w = (uint32_t)renderer->last_sc_extent.width;
  const uint32_t render_h = (uint32_t)renderer->last_sc_extent.height;

  if (render_w <= 0 || render_h <= 0)
    return;

  camera->orbit.distance += input->zoom;

  const float look_input_magnitude = glm::length(look_input);
  if (look_input_magnitude > FLT_EPSILON) {
    const float invert = -1.0f;

    const float mouse_sens = 0.001f;               // radians per pixel
    const float pad_sens   = glm::pi<float>() * 2; // radians per second
    const float scale      = input->is_mouse_input ? mouse_sens : pad_sens * dt;

    camera->orbit.yaw += look_input.x * scale * invert;
    camera->orbit.pitch =
        glm::clamp(camera->orbit.pitch + look_input.y * scale * invert,
                   camera->orbit.min_pitch, camera->orbit.max_pitch);
  }

  camera->orbit.target =
      get_character_position(player->character) + glm::vec3{0, 0.5f, 0};
  camera->view_info      = orbit_camera_to_view_info(camera);
  glm::mat4x4 cam_view_m = get_view_m(&camera->view_info);

  PerspectiveProjectionInfo perspective_info = {
      .width     = static_cast<float>(render_w),
      .height    = static_cast<float>(render_h),
      .clip_near = 0.01f,
      .clip_far  = 1000.0f,
      .fovy_deg  = 60.0f,
  };
  glm::mat4x4 cam_proj_m      = get_persp_proj_m(&perspective_info);
  glm::mat4   cam_view_proj_m = cam_proj_m * cam_view_m;

  update_transform_hierarchy(nodes);

  // Render nodes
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

        GPU_Material        material = {};
        MaterialPipelineKey key      = {};
        key.set_blend(BlendMode::BLEND_OPAQUE);
        key.set_cull(CullMode::CULL_BACK);
        key.set_color(ColorFormat::COLOR_FMT_RGBA8_UNORM);
        key.set_depth(DepthFormat::DEPTH_FMT_D32);
        key.depth_test  = true;
        key.depth_write = true;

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

  // if (player) {
  //   glm::mat4 player_model_m = get_character_transform(player->character);
  //   player_model_m = glm::translate(player_model_m, {0, -(0.4375f + 0.35f), 0});
  //   // TODO: Render player
  // }

  render_debug_data(renderer, cam_view_proj_m);
  render_physics_debug(renderer);
}

void game_physics_step(MemoryArenas arenas, Game* game, float dt) {
  Renderer*      renderer = game->renderer;
  Camera*        camera   = &renderer->camera;
  UserGameInput* input    = &game->input;
  Nodes*         nodes    = &game->nodes;
  PlayerData*    player   = get_player(nodes);

  ASSERT(player, "");
  if (!player) {
    return;
  }

  glm::vec3 player_input_velocity = {0, 0, 0};
  glm::vec3 player_input_move_dir = {0, 0, 0};
  float     player_move_magnitude = 0;

  const float move_input_magnitude = sqrtf(glm::dot(input->move, input->move));
  if (move_input_magnitude > FLT_EPSILON) {
    glm::vec3 view_forward_xz = camera->view_info.fwd;
    view_forward_xz.y         = 0.0f;
    if (glm::length(view_forward_xz) > FLT_EPSILON)
      view_forward_xz = glm::normalize(view_forward_xz);

    glm::vec3 view_right_xz = glm::cross(view_forward_xz, glm::vec3(0, 1, 0));

    glm::vec3 move_forward = view_forward_xz * input->move.y;
    glm::vec3 move_right   = view_right_xz * input->move.x;
    player_input_move_dir  = move_forward + move_right;

    player_move_magnitude =
        sqrtf(glm::dot(player_input_move_dir, player_input_move_dir));
    if (player_move_magnitude > FLT_EPSILON) {
      player_input_move_dir.y = 0;
      player_input_move_dir   = glm::normalize(player_input_move_dir);

      const float player_move_speed = 5.0f; // World units per second
      player_input_velocity =
          player_input_move_dir * (move_input_magnitude * player_move_speed);
    }
  }

  player_input_velocity.y = 0;

  const float gravity_strength     = 30.0f;
  glm::vec3   player_ground_normal = {
      player->character->GetGroundNormal().GetX(),
      player->character->GetGroundNormal().GetY(),
      player->character->GetGroundNormal().GetZ(),
  };

  glm::vec3 player_world_up = {
      player->character->GetUp().GetX(),
      player->character->GetUp().GetY(),
      player->character->GetUp().GetZ(),
  };

  JPH::Vec3 jph_ground_pos    = player->character->GetGroundPosition();
  glm::vec3 player_ground_pos = {jph_ground_pos.GetX(), jph_ground_pos.GetY(),
                                 jph_ground_pos.GetZ()};

  JPH::Vec3 jph_char_pos    = player->character->GetPosition();
  glm::vec3 player_char_pos = {jph_char_pos.GetX(), jph_char_pos.GetY(),
                               jph_char_pos.GetZ()};

  // The ground must be strictly below the character's base (accounting for capsule radius/half-height)
  float foot_threshold =
      0.6f; // Adjust based on your capsule dimensions (capsule_half_height + radius)
  bool is_below_feet =
      (player_char_pos.y - player_ground_pos.y) >= foot_threshold;

  bool is_grounded = player->character->GetGroundState() ==
                         JPH::CharacterVirtual::EGroundState::OnGround &&
                     glm::dot(player_ground_normal, player_world_up) > 0.7f &&
                     is_below_feet;

  if (is_grounded) {
    // Reset downward velocity when grounded
    if (player->external_velocity.y < 0.0f) {
      player->external_velocity.y = 0.0f;
    }

    if (input->is_jump_down) {
      player->external_velocity.y = 10.0f; // Upward jump impulse velocity
    }
  } else {
    // Accumulate gravity over time when the character is airborne
    player->external_velocity.y += -gravity_strength * dt;
  }

  glm::vec3 total_velocity = player_input_velocity + player->external_velocity;

  glm::vec3 player_input_velocity_xz = player_input_velocity;
  player_input_velocity_xz.y         = 0.0f;

  glm::quat current_rotation = get_character_rotation(player->character);
  glm::quat target_rotation  = current_rotation;
  if (glm::length(player_input_velocity_xz) > FLT_EPSILON) {
    glm::vec3 direction = glm::normalize(player_input_velocity_xz);
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    target_rotation = glm::quatLookAt(direction, up);
  }

  // glm::vec3   velocity   = get_character_velocity(player->character);
  const float turn_speed = 12.0f;
  float       t = 1.0f - expf(-turn_speed * dt); // frame-rate independent

  glm::quat new_rotation =
      glm::normalize(glm::slerp(current_rotation, target_rotation, t));

  set_character_rotation(player->character, new_rotation);

  // Pass gravity directly into Jolt's CharacterVirtual::Update instead of sZero()
  move_character(player->character, total_velocity,
                 glm::vec3(0.0f, gravity_strength, 0.0f), dt);
}
