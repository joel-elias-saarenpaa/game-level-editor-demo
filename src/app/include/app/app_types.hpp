#pragma once

#include "core/core.hpp"
#include "game/game.hpp"
#include "resources/resource_types.hpp"

#if DEBUG
#include "editor/editor.hpp"

// #define CR_HOST // required in the host only and before including cr.h
#include <cr.h>

#include <imgui.h>
#endif

#include <SDL3/SDL_init.h>

struct App {
  MemoryArenas arenas;

  struct State {
    bool        is_running       = true;
    float       elapsed_time     = 0.0f;
    uint64_t    frame_idx        = 0;
    float       dt               = 0.0f;
    double      t0               = 0.0f;
    double      frame_time_start = 0.0f;
    double      frame_time_end   = 0.0f;
    float       fps_smooth       = 0.0f;
    const float fps_smoothing    = 0.95f;
  } state;

  struct SDL {
    SDL_Window* window;
  } sdl;

  Renderer renderer;

#if DEBUG
  unsigned int app_dll_ver = 0;

  Editor        editor;
  EditorContext editor_ctx;

  ImGuiContext* imgui_ctx   = nullptr;
  ImFontAtlas*  imgui_fonts = nullptr;
#endif

  Resources resources;

  Game game;
};
