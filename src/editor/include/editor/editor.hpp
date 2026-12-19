#pragma once

#include "core/memory.hpp"
#include "editor/editor_types.hpp"
#include "game/game.hpp"
#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

#include <SDL3/SDL_video.h>

// NOTE: Remember to add more space in arenas when in debug mode using Editor

struct EditorContext {
  MemoryArenas arenas;
  Editor*      editor;
  Game*        game;
  Renderer*    renderer;
  SDL_Window*  window;
  Resources*   resources;

  float dt;
};

void editor_init(EditorContext* ctx);
void editor_shut(EditorContext* ctx);
void editor_update(EditorContext* ctx);
