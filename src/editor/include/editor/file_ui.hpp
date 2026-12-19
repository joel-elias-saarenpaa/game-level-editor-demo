#pragma once

#include "editor/editor_types.hpp"

NodeHandle add_node(ActiveFile* f,
                    NodeType    type,
                    NodeHandle  parent,
                    glm::vec3   position = {0, 0, 0});
void       show_file_ui(ActiveFile* ui);
void       show_node_inspector(ActiveFile* ui);
void       update_file_ui_input(ActiveFile* ui);
