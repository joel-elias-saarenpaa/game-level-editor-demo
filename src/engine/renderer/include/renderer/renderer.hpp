#pragma once

#include "core/core.hpp"
#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

typedef struct {
  VkResourceLimits limits;
  VkEnvironment    environment;
  VkVsync          vsync;
} RendererInitInfo;
void init_renderer(MemoryArenas            arenas,
                   Renderer*               renderer,
                   const RendererInitInfo* info);
void renderer_shut(Renderer* r);

void update_previews(Resources* resources);
void begin_new_imgui_frame(Renderer* r);
void render_imgui(Renderer* r);

void render(Renderer* renderer, Resources* resources, float t);
