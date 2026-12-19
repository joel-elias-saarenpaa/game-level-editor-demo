#pragma once

#include "core/data_structures.hpp"
#include "nodes/components.hpp"
#include "physics/physics.hpp"

typedef PoolHandle          NodeHandle;
static constexpr PoolHandle INVALID_NODE_HANDLE = INVALID_POOL_HANDLE;

struct EmptyData {
  // Nothing
};

struct LightData {
  glm::vec3 color_rgb = {1.0f, 1.0f, 1.0f};
  float     intensity = 1.0f;
  float     range     = 7.0f;
};

struct StaticMeshData {
  PoolHandle  mesh_resource_handle;
  PhysicsBody physics_body;
};

struct PlayerData {
  JPH::Ref<JPH::CharacterVirtual> character;
  glm::vec3                       external_velocity;
};

enum class NodeType : uint8_t {
  EMPTY,
  LIGHT,
  STATIC_MESH,
  PLAYER,
};

struct HierarchyNode {
  Transform   local_transform;
  glm::mat4x4 computed_world_transform;

  NodeHandle parent;
  NodeHandle first_child;
  NodeHandle next_sibling;
  NodeHandle prev_sibling;

  NodeType   type;
  NodeHandle payload;

  char name[32]    = "";
  bool is_instance = false;
};

struct Nodes {
  bool                       is_init;
  Pool<HierarchyNode, 4096>  hierarchy;
  Pool<EmptyData, 1024>      empties;
  Pool<LightData, 1024>      lights;
  Pool<StaticMeshData, 1024> static_meshes;
  Pool<PlayerData, 1>        player;
};
