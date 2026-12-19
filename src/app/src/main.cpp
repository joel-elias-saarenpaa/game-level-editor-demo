#if DEBUG
#include "app/source_watcher.hpp"

#define CR_HOST
#include "app/app_types.hpp"

#include <atomic>
#include <filesystem>
#else
#include "app/app.hpp"
#endif

#if DEBUG

static std::atomic<bool> REBUILD_REQUESTED{false};
static void              on_src_file_changed(void) {
  LOG_INF("REBUILD_REQUESTED");
  REBUILD_REQUESTED = true;
}

static void rebuild_plugin() {
  namespace fs = std::filesystem;

  const fs::path prev = fs::current_path();
  fs::current_path(PROJECT_ROOT_DIR_PATH); // dir containing CMakePresets.json

  std::system("cmake --build --preset build-windows-debug --target app_guest");

  fs::current_path(prev);
}
#endif

int main(void) {
  MemoryArenas arenas = {};
  arenas.global       = mem_arena_create(sizeof(App) + MB(256));
  arenas.frame        = mem_arena_create(MB(64));
  arenas.temp         = mem_arena_create(MB(32));

  App* app = mem_arena_alloc_type(arenas.global, App);
  app      = new (app) App(); // init default values

  app->arenas = arenas;

#if DEBUG
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS*) -> LONG {
    LOG_ERR("UNHANDLED EXCEPTION ENCOUNTERED");
    TerminateProcess(GetCurrentProcess(), 1);
    return EXCEPTION_EXECUTE_HANDLER;
  });

  LOG_INF("RUNNING DEBUG APP BUILD");

  bool is_verbose_watcher = true;
  start_source_watcher(is_verbose_watcher, on_src_file_changed);

  cr_plugin app_dll = {};
  app_dll.userdata  = app;

  LOG_INF("APP_MODULE_PATH: %s", APP_MODULE_PATH);

  cr_plugin_open(app_dll, APP_MODULE_PATH);
  LOG_INF("cr_plugin_open: ctx=%p after=%d", (void*)&app_dll, app_dll.version);

  while (app->state.is_running) {
    if (REBUILD_REQUESTED.exchange(false)) {
      rebuild_plugin();
    }

    int rc =
        cr_plugin_update(app_dll); // cr detects the .dll change and reloads

    if (app_dll.failure != CR_NONE && app_dll.failure != CR_USER) {
      LOG_ERR("Guest crashed (failure=%d), exiting host", (int)app_dll.failure);
      break;
    }
    if (rc < 0) {
      LOG_ERR("cr_plugin_update failed (%d), exiting host", rc);
      break;
    }
  }

  cr_plugin_close(app_dll);

  stop_source_file_watcher();
#else
  app_init(app);
  while (app->state.is_running) {
    app_update(app);
  }
  app_shut(app);
#endif

  mem_arena_destroy(arenas.global);
  mem_arena_destroy(arenas.frame);
  mem_arena_destroy(arenas.temp);
  return 0;
}
