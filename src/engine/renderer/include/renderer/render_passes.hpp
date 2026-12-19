#pragma once

#include "renderer/render_passes.hpp"
#include "renderer/renderer_types.hpp"

void create_render_pass_resources(RenderResources* resources,
                                  uint32_t         w,
                                  uint32_t         h);

void destroy_render_pass_resources(RenderResources* resources);

void recreate_render_pass_resources(RenderResources* resources,
                                    uint32_t         w,
                                    uint32_t         h);
