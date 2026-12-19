#pragma once

#include "renderer/renderer_types.hpp"

#include <imgui.h>

void init_imgui_vulkan_sdl(Vulkan*        v,
                           VkEnvironment  env,
                           ImGuiContext** ctx,
                           ImFontAtlas**  font);
void shut_imgui_vulkan_sdl(Vulkan* v);
void resize_imgui(Vulkan* v);
