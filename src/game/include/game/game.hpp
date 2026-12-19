#pragma once

#include "core/core.hpp"
#include "nodes/node_types.hpp"
#include "physics/physics.hpp"
#include "renderer/renderer.hpp"

#include <SDL3/SDL_video.h>
#include <fastgltf/types.hpp>
#include <glm/vec2.hpp>

struct SceneObject {
  // glm::mat4x4 world_matrix;
  uint32_t    mesh_index;
  PhysicsBody physics_body;

  MeshPrimitive* primitives;
  uint32_t       num_primitives;
};

struct Scene {
  SceneObject* objects;
  uint32_t     num_objects;
};

struct UserGameInput {
  bool      is_mouse_input = false;
  float     zoom           = 0;
  glm::vec2 move           = {0, 0};
  glm::vec2 look           = {0, 0};
  bool      is_jump_down   = false;
  bool      camera_up      = false;
  bool      camera_down    = false;
  bool      camera_fast    = false;
  bool      is_show_debug  = false;
};

struct Game {
  SDL_Window*   sdl_window;
  Renderer*     renderer;
  Resources*    resources;
  UserGameInput input;
  Nodes         nodes;

  float elapsed_time;
  // float    dt;
  // float    fixed_physics_dt;
  // float    physics_alpha;
  // uint64_t physics_step_count;
};

void game_init(MemoryArenas arenas, Game* game);
void game_shut(MemoryArenas arenas, Game* game);

void game_update(MemoryArenas arenas, Game* game, float dt);
void game_physics_step(MemoryArenas arenas, Game* game, float dt);
