#include "renderer/sdl_vulkan.hpp"

#include <SDL3/SDL_vulkan.h>

static void get_window_scale(void* window, float* out_scale) {
  *out_scale =
      SDL_GetDisplayContentScale(SDL_GetDisplayForWindow((SDL_Window*)window));
}

static char const* const* get_env_exts(uint32_t* env_exts_count) {
  char const* const* env_exts =
      SDL_Vulkan_GetInstanceExtensions(env_exts_count);
  if (!env_exts)
    ERROR_FAIL(SDL_GetError());
  return env_exts;
}

static void* create_surface(void* vk_instance, void* window) {
  VkSurfaceKHR surface = NULL;

  if (!SDL_Vulkan_CreateSurface((SDL_Window*)window, (VkInstance)vk_instance,
                                NULL, &surface))
    ERROR_FAIL(SDL_GetError());
  return surface;
}

static bool get_presentation_support(void* vk_instance, void* dev, uint32_t i) {
  return SDL_Vulkan_GetPresentationSupport((VkInstance)vk_instance,
                                           (VkPhysicalDevice)dev, (Uint32)i);
}

static void get_framebuffer_size(void* window, int* out_w, int* out_h) {
  if (!SDL_GetWindowSizeInPixels((SDL_Window*)window, out_w, out_h)) {
    LOG_ERR("%s", SDL_GetError());
  }
}

VkEnvironment get_sdl_vk_env(void* sdl_window) {
  return (VkEnvironment){
      .window                  = sdl_window,
      .get_window_scale_fn     = get_window_scale,
      .get_env_exts_fn         = get_env_exts,
      .create_surface_fn       = create_surface,
      .get_presnt_support_fn   = get_presentation_support,
      .get_framebuffer_size_fn = get_framebuffer_size,
  };
}
