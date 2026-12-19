#pragma once

// IWYU pragma: begin_exports
#include "nodes/components.hpp"
#include "nodes/node_types.hpp"
#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"
// IWYU pragma: end_exports

void nodes_init(Nodes* nodes);
void nodes_shut(Nodes* nodes);

void update_transform_hierarchy(Nodes* nodes);

void link_child(Nodes* nodes, NodeHandle parent, NodeHandle h);
NodeHandle
add_node(Nodes* nodes, NodeType type, NodeHandle parent, glm::vec3 position);

PlayerData* get_player(Nodes* n);
