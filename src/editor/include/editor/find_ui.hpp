#pragma once

#include "editor/editor_types.hpp"

void open_find_ui(Editor* editor, FindUI* ui, FindItemKind filter);
void show_find_ui(Editor* e);
void find_ui_clear_outputs(FindUI* ui);
