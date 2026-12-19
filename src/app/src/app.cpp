#include "app/app_types.hpp"

#include "renderer/renderer.hpp"
#include "renderer/sdl_vulkan.hpp"

#include "resources/resources.hpp"

#if DEBUG
#include "renderer/imgui_vulkan.hpp"
#include <imgui_impl_sdl3.h>
#endif

#if DEBUG

static void app_load_dll(App* app) {
  // MemoryArenas arenas = app->arenas;
  App::SDL* sdl = &app->sdl;

  Renderer* renderer = &app->renderer;
  {
    // Set static render backend ctx ptr
    vk_set_context(&renderer->v);

    // Set static ImGui backend ctx ptrs
    const VkEnvironment& sdl_vk_env = get_sdl_vk_env(sdl->window);
    init_imgui_vulkan_sdl(&renderer->v, sdl_vk_env, &app->imgui_ctx,
                          &app->imgui_fonts);
  }
}

static void app_unload_dll(App* app) {
  Renderer* renderer = &app->renderer;
  shut_imgui_vulkan_sdl(&renderer->v);
}

#endif

void app_init(App* app) {
  MemoryArenas arenas    = app->arenas;
  App::State*  state     = &app->state;
  App::SDL*    sdl       = &app->sdl;
  Renderer*    renderer  = &app->renderer;
  Resources*   resources = &app->resources;
  Game*        game      = &app->game;

  // Init State
  {
    state->is_running = true;
    state->t0         = time_now();
  }

  // Init SDL
  {
    SDL_InitFlags sdl_init_flags = 0;
    sdl_init_flags |= SDL_INIT_VIDEO;
    sdl_init_flags |= SDL_INIT_AUDIO;
    sdl_init_flags |= SDL_INIT_EVENTS;
    sdl_init_flags |= SDL_INIT_GAMEPAD;

    if (!SDL_Init(sdl_init_flags))
      ERROR_FAIL(SDL_GetError());

    SDL_WindowFlags w_flags = 0;
    w_flags |= SDL_WINDOW_HIDDEN;
    w_flags |= SDL_WINDOW_VULKAN;
    w_flags |= SDL_WINDOW_RESIZABLE;
    w_flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;

    const char* w_title  = "Title";
    int         w_width  = 1600;
    int         w_height = 900;

    float main_window_scale =
        SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    ASSERT(main_window_scale > 0, "");
    sdl->window = SDL_CreateWindow(w_title, w_width * main_window_scale,
                                   w_height * main_window_scale, w_flags);
    if (!sdl->window)
      ERROR_FAIL(SDL_GetError());

    SDL_WarpMouseInWindow(sdl->window, w_width / 2.0f, w_height / 2.0f);
  }

  // Init Renderer
  {
    const VkEnvironment&   sdl_vk_env         = get_sdl_vk_env(sdl->window);
    const RendererInitInfo renderer_init_info = {
        .limits =
            {
                .frame_bump_size = MB(256),
                .max_images      = 128,
                .max_samplers    = 32,
            },
        .environment = sdl_vk_env,
        .vsync       = VK_VSYNC_OFF,
    };
    init_renderer(arenas, renderer, &renderer_init_info);

#if DEBUG
    init_imgui_vulkan_sdl(&renderer->v, sdl_vk_env, &app->imgui_ctx,
                          &app->imgui_fonts);
#endif
  }

  // Init Physics
  {
    init_physics(arenas);
  }

  // Init Resources
  {
    init_resources(arenas, resources, renderer);
  }

  // Init Game
  {
    game->renderer     = renderer;
    game->resources    = resources;
    game->sdl_window   = sdl->window;
    game->elapsed_time = 0;
    game_init(arenas, game);
  }

#if DEBUG
  // Editor
  {
    Editor*        editor     = &app->editor;
    EditorContext* editor_ctx = &app->editor_ctx;

    editor_ctx->arenas    = arenas;
    editor_ctx->editor    = editor;
    editor_ctx->game      = game;
    editor_ctx->renderer  = renderer;
    editor_ctx->window    = sdl->window;
    editor_ctx->resources = resources;
    editor_ctx->dt        = state->dt;

    editor_init(editor_ctx);
  }
#endif
}

void app_shut(App* app) {
  MemoryArenas arenas    = app->arenas;
  App::State*  state     = &app->state;
  Renderer*    renderer  = &app->renderer;
  App::SDL*    sdl       = &app->sdl;
  Resources*   resources = &app->resources;
  Game*        game      = &app->game;

#if DEBUG
  // Editor
  {
    EditorContext* editor_ctx = &app->editor_ctx;
    editor_ctx->dt            = state->dt;

    editor_shut(editor_ctx);
  }
#endif

  // Game
  {
    game_shut(arenas, game);
  }

  // Resources
  {
    shut_resources(resources, renderer);
  }

  // Physics
  {
    shut_physics();
  }

  // Renderer
  {
#if DEBUG
    shut_imgui_vulkan_sdl(&renderer->v);
#endif

    renderer_shut(renderer);
  }

  // SDL
  {
    SDL_DestroyWindow(sdl->window);
    SDL_Quit();
  }
}

struct PhysicsTiming {
  float    fixed_dt;            // Fixed physics timestep
  float    accumulator;         // Time accumulator
  float    max_frame_time;      // Maximum frame time (prevents spiral of death)
  int      max_steps;           // Maximum physics steps per frame
  float    interpolation_alpha; // For render interpolation (0-1)
  uint64_t step_count;          // Total physics steps executed
};

static PhysicsTiming physics_timing = {
    .fixed_dt            = 1.0f / 60.0f,
    .accumulator         = 0.0f,
    .max_frame_time      = 0.25f,
    .max_steps           = 5,
    .interpolation_alpha = 0.0f,
    .step_count          = 0,
};

static void update_physics(float dt) {
  // Clamp dt to prevent physics explosion
  dt = std::min(dt, physics_timing.max_frame_time);

  // Accumulate time
  physics_timing.accumulator += dt;

  // Execute fixed timestep physics
  int steps_executed = 0;

  while (physics_timing.accumulator >= physics_timing.fixed_dt &&
         steps_executed < physics_timing.max_steps) {
    physics_step(physics_timing.fixed_dt, 1);
    physics_timing.accumulator -= physics_timing.fixed_dt;
    steps_executed++;
    physics_timing.step_count++;
  }

  // If we hit max steps, clamp accumulator to prevent spiral of death
  if (steps_executed >= physics_timing.max_steps) {
    physics_timing.accumulator =
        std::min(physics_timing.accumulator, physics_timing.fixed_dt);
  }

  // Calculate interpolation alpha for rendering
  physics_timing.interpolation_alpha =
      physics_timing.accumulator / physics_timing.fixed_dt;
}

void app_update(App* app) {
  MemoryArenas arenas    = app->arenas;
  App::State*  state     = &app->state;
  App::SDL*    sdl       = &app->sdl;
  Renderer*    renderer  = &app->renderer;
  Resources*   resources = &app->resources;

  // Begin frame
  {
    // Calculate dt
    double t0 = state->t0;
    double t1 = time_now();
    float  dt = static_cast<float>(t1 - t0);

    state->dt = dt;
    state->t0 = t1;

    // Show window after first few frames
    if (state->frame_idx == 2)
      SDL_ShowWindow(sdl->window);

#if DEBUG
    update_previews(resources);
    begin_new_imgui_frame(renderer);
#endif
  }

  // Update frame
  {
    UserGameInput input = {};

    // Process SDL events
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
      case SDL_EVENT_QUIT: {
        state->is_running = false;
        break;
      }
      case SDL_EVENT_KEY_DOWN: {
        switch (e.key.key) {
        case SDLK_ESCAPE: {
          state->is_running = false;
          break;
        }
        case SDLK_F1: {
          SDL_WindowFlags flags = SDL_GetWindowFlags(sdl->window);
          SDL_SetWindowFullscreen(sdl->window,
                                  !(flags & SDL_WINDOW_FULLSCREEN));
          break;
        }
        case SDLK_1: {
          input.is_show_debug = !input.is_show_debug;
        } break;
        }
        break; // SDL_EVENT_KEY_DOWN
      }

      case SDL_EVENT_MOUSE_MOTION: {
        input.look += glm::vec2(e.motion.xrel, -e.motion.yrel);
        input.is_mouse_input = true;
        break;
      }
      case SDL_EVENT_MOUSE_WHEEL: {
        // e->wheel.y > 0 is scroll up, e->wheel.y < 0 is scroll down
        input.zoom = -e.wheel.y;
        break;
      }

      case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)
          input.is_jump_down = true;
        break;
      }

      case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)
          input.is_jump_down = false;
        break;
      }
      }

#if DEBUG
      ImGui_ImplSDL3_ProcessEvent(&e);
#endif
    }

    // Read SDL keyboard state to UserGameInput
    {
      const bool* keys = SDL_GetKeyboardState(NULL);

      // Movement
      glm::vec2 move_input = {0.0f, 0.0f};

      if (keys[SDL_SCANCODE_W])
        move_input.y += 1.0f;
      if (keys[SDL_SCANCODE_S])
        move_input.y -= 1.0f;
      if (keys[SDL_SCANCODE_A])
        move_input.x -= 1.0f;
      if (keys[SDL_SCANCODE_D])
        move_input.x += 1.0f;

      // Normalize if magnitude > 1
      float magnitude_sq = glm::dot(move_input, move_input);
      if (magnitude_sq > 1.0f) {
        move_input *= 1.0f / std::sqrt(magnitude_sq);
      }

      // Accumulate with gamepad input (already normalized)
      input.move += move_input;
      if (glm::dot(input.move, input.move) > 1.0f) {
        input.move = glm::normalize(input.move);
      }

      // Actions
      if (keys[SDL_SCANCODE_SPACE]) {
        input.is_jump_down = true;
        input.camera_up    = true;
      }

      if (keys[SDL_SCANCODE_C]) {
        input.camera_down = true;
      }

      if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) {
        input.camera_fast = true;
      }
    }

#if DEBUG
    EditorContext* editor_ctx = &app->editor_ctx;

    // Editor
    {
      editor_ctx->dt = state->dt;
      editor_update(editor_ctx);
    }

    // Game
    {
      if (editor_ctx->editor->is_simulate_game) {

        Game* game  = &app->game;
        game->input = input;

        game_physics_step(arenas, game, state->dt);
        update_physics(state->dt);
        game_update(arenas, game, state->dt);
      }
    }
#else
    // Game
    {
      Game* game = &app->game;
      game_physics_step(arenas, game, state->dt);
      update_physics(state->dt);
      game_update(arenas, game, state->dt);
    }
#endif
  }

  // End frame
  {
#if DEBUG
    render_imgui(renderer);
#endif

    // Render
    render(renderer, resources, state->elapsed_time);

    // Update timing
    state->elapsed_time += state->dt;
    state->frame_idx++;

    // Calculate FPS
    state->frame_time_end = time_now();
    float frame_dt =
        static_cast<float>(state->frame_time_end - state->frame_time_start);
    if (frame_dt > 0.0f) {
      float current_fps = 1.0f / frame_dt;
      state->fps_smooth = (state->fps_smooth == 0.0f)
                              ? current_fps
                              : state->fps_smooth * state->fps_smoothing +
                                    current_fps * (1.0f - state->fps_smoothing);
    }

    // Clear frame arena
    mem_arena_clear(arenas.frame);
  }
}

#if DEBUG

CR_EXPORT int cr_main(cr_plugin* cr_ctx, cr_op operation) {
  ASSERT(cr_ctx, "");

  ASSERT(cr_ctx->userdata, "INVALID CR USERDATA");
  App* app = (App*)cr_ctx->userdata;
  ASSERT(app, "INVALID APP POINTER");

  // LOG_INF("cr_main op=%d ctx=%p version=%d app_dll_ver=%d", operation,
  //         (void*)cr_ctx, cr_ctx->version, app->app_dll_ver);

  if (cr_ctx->version < app->app_dll_ver) {
    switch (operation) {
    case CR_LOAD:
      LOG_WAR("CR_LOAD: CR_CONTEXT VERSION IS SMALLER THAN STORED APP DLL "
              "VERSION");
      break;
    case CR_STEP:
      LOG_WAR("CR_STEP: CR_CONTEXT VERSION IS SMALLER THAN STORED APP DLL "
              "VERSION");
      break;
    case CR_UNLOAD:
      LOG_WAR("CR_UNLOAD: CR_CONTEXT VERSION IS SMALLER THAN STORED APP DLL "
              "VERSION");
      break;
    case CR_CLOSE:
      LOG_WAR("CR_CLOSE: CR_CONTEXT VERSION IS SMALLER THAN STORED APP DLL "
              "VERSION");
      break;
    }
    return 0;
  }

  app->app_dll_ver = cr_ctx->version;

  // g_version = ctx->version;
  // g_failure = ctx->failure;

  switch (operation) {
  case CR_LOAD:
    LOG_INF("CR_LOAD: APP_DLL_VERSION: %u", app->app_dll_ver);
    if (app->app_dll_ver == 1) {
      app_init(app);
    } else if (app->app_dll_ver > 1) {
      app_load_dll(app);
    }

    // LOG_INF("imgui ctx = %p", (void*)app->imgui_ctx);
    // LOG_INF("current = %p, backend = %p", (void*)ImGui::GetCurrentContext(),
    //         ImGui::GetCurrentContext() ? ImGui::GetIO().BackendRendererUserData
    //                                    : nullptr);
    return 0;
  case CR_UNLOAD:
    LOG_INF("CR_UNLOAD: APP_DLL_VERSION: %u", app->app_dll_ver);
    app_unload_dll(app);
    return 0;
  case CR_CLOSE:
    LOG_INF("CR_CLOSE: APP_DLL_VERSION: %u", app->app_dll_ver);
    app_shut(app);
    return 0;
  case CR_STEP:
    // LOG_INF("CR_STEP: APP_DLL_VERSION: %u", APP_DLL_VERSION);
    app_update(app);
    return 0;
  }

  return 0;
}
#endif
