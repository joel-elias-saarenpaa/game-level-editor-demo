#include "nodes/nodes.hpp"

#include "core/debug.hpp"
#include "renderer/mesh.hpp"
#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

void nodes_init(Nodes* nodes) {
  ASSERT(nodes, "nodes_init: nodes is null");
  if (!nodes)
    return;
  if (nodes->is_init)
    return;

  pool_init(&nodes->hierarchy);
  pool_init(&nodes->empties);
  pool_init(&nodes->lights);
  pool_init(&nodes->static_meshes);
  pool_init(&nodes->player);

  nodes->is_init = true;
}

void nodes_shut(Nodes* nodes) {
  ASSERT(nodes, "nodes_shut: nodes is null");
  if (!nodes)
    return;
  if (!nodes->is_init)
    return;

  pool_shut(&nodes->static_meshes);
  pool_shut(&nodes->lights);
  pool_shut(&nodes->empties);
  pool_shut(&nodes->hierarchy);
  pool_shut(&nodes->player);

  nodes->is_init = false;
}

void calculate_node_world_transform_recursive(Nodes*         nodes,
                                              NodeHandle     h,
                                              HierarchyNode& n) {
  Transform&  lt = n.local_transform;
  glm::mat4x4 local_transform =
      glm::translate(glm::mat4(1.0f), lt.local_position) *
      glm::mat4_cast(glm::quat(glm::radians(lt.local_euler_degrees))) *
      glm::scale(glm::mat4(1.0f), lt.local_scale);

  glm::mat4x4 model_world_matrix = glm::identity<glm::mat4x4>();
  if (is_valid(n.parent)) {
    glm::mat4x4 parent_world_transform =
        pool_get(&nodes->hierarchy, n.parent)->computed_world_transform;
    model_world_matrix = parent_world_transform * local_transform;
  } else {
    model_world_matrix = local_transform;
  }

  n.computed_world_transform = model_world_matrix;

  if (is_valid(n.first_child)) {
    NodeHandle child = n.first_child;
    while (is_valid(child)) {
      HierarchyNode* cn = pool_get(&nodes->hierarchy, child);
      if (!cn)
        break;
      NodeHandle next = cn->next_sibling;
      calculate_node_world_transform_recursive(nodes, child, *cn);
      child = next;
    }
  }
}

void update_transform_hierarchy(Nodes* nodes) {
  pool_for_each(&nodes->hierarchy, [&](NodeHandle h, HierarchyNode& n) {
    if (!is_valid(n.parent)) // roots only
      calculate_node_world_transform_recursive(nodes, h, n);
  });

  // Move static bodies to match the transforms
  pool_for_each(&nodes->hierarchy, [&](NodeHandle h, HierarchyNode& n) {
    if (n.type == NodeType::STATIC_MESH) {
      StaticMeshData* sm = pool_get(&nodes->static_meshes, n.payload);

      glm::mat4 t = n.computed_world_transform;

      glm::vec3 pos = glm::vec3(t[3]);
      glm::quat rot = glm::quat_cast(t);

      set_body_transform(&sm->physics_body, pos, rot);
    }
  });
}

void link_child(Nodes* nodes, NodeHandle parent, NodeHandle h) {
  HierarchyNode* n = pool_get(&nodes->hierarchy, h);
  ASSERT(n, "link_child: invalid child handle");
  if (!n)
    return;

  n->parent       = parent;
  n->prev_sibling = INVALID_NODE_HANDLE;
  n->next_sibling = INVALID_NODE_HANDLE;
  n->first_child  = INVALID_NODE_HANDLE; // child starts with no children

  if (!is_valid(parent))
    return; // root

  HierarchyNode* p = pool_get(&nodes->hierarchy, parent);
  ASSERT(p, "link_child: invalid parent handle");
  if (!p)
    return;

  if (!is_valid(p->first_child)) {
    p->first_child = h;
    return;
  }

  // Walk to the last sibling and append.
  NodeHandle c = p->first_child;
  for (;;) {
    HierarchyNode* cn = pool_get(&nodes->hierarchy, c);
    ASSERT(cn, "link_child: corrupt sibling chain");
    if (!cn || !is_valid(cn->next_sibling))
      break;
    c = cn->next_sibling;
  }

  HierarchyNode* last = pool_get(&nodes->hierarchy, c);
  last->next_sibling  = h;
  n->prev_sibling     = c;
}

NodeHandle
add_node(Nodes* nodes, NodeType type, NodeHandle parent, glm::vec3 position) {
  NodeHandle h = pool_create(&nodes->hierarchy);
  if (!is_valid(h)) {
    ASSERT(false, "add_node: hierarchy pool exhausted");
    return INVALID_NODE_HANDLE;
  }

  HierarchyNode* n = pool_get(&nodes->hierarchy, h);
  ASSERT(n, "add_node: fresh handle did not resolve");
  if (!n)
    return INVALID_NODE_HANDLE;

  // `pool_create` placement-new'd HierarchyNode{}, so NSDMIs already ran
  // (name = "", is_instance = false). Set everything else explicitly.
  n->type                     = type;
  n->local_transform          = Transform{};
  n->computed_world_transform = {};
  n->parent       = INVALID_NODE_HANDLE; // link_child overwrites, but
  n->first_child  = INVALID_NODE_HANDLE; // keep the node self-consistent
  n->next_sibling = INVALID_NODE_HANDLE; // if anything early-returns.
  n->prev_sibling = INVALID_NODE_HANDLE;
  n->payload      = INVALID_NODE_HANDLE;
  snprintf(n->name, sizeof(n->name), "%s", "New Node");

  n->local_transform.local_position = position;

  switch (type) {
  case NodeType::EMPTY:
    n->payload = pool_create(&nodes->empties);
    if (!is_valid(n->payload)) {
      ASSERT(false, "add_node: empties pool exhausted");
      pool_destroy(&nodes->hierarchy, h);
      return INVALID_NODE_HANDLE;
    }
    break;
  case NodeType::LIGHT:
    n->payload = pool_create(&nodes->lights);
    if (!is_valid(n->payload)) {
      ASSERT(false, "add_node: lights pool exhausted");
      pool_destroy(&nodes->hierarchy, h);
      return INVALID_NODE_HANDLE;
    }
    break;
  case NodeType::STATIC_MESH:
    n->payload = pool_create(&nodes->static_meshes);
    if (!is_valid(n->payload)) {
      ASSERT(false, "add_node: static_meshes pool exhausted");
      pool_destroy(&nodes->hierarchy, h);
      return INVALID_NODE_HANDLE;
    }
    break;
  case NodeType::PLAYER:
    n->payload = pool_create(&nodes->player);
    if (!is_valid(n->payload)) {
      ASSERT(false, "add_node: player pool exhausted");
      pool_destroy(&nodes->hierarchy, h);
      return INVALID_NODE_HANDLE;
    }
    break;
  }

  link_child(nodes, parent, h);

  // f->dirty = true;
  ASSERT(is_valid(h), "");
  return h;
}

PlayerData* get_player(Nodes* n) {
  ASSERT(n, "");
  return n->player.count > 0 ? &n->player.data[0] : nullptr;
}
