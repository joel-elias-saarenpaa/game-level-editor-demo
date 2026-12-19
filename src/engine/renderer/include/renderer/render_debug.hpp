#pragma once

#include "renderer/renderer_types.hpp"
#include "resources/resource_types.hpp"

void create_debug_resources(Resources* r, RenderResources* rr);
void destroy_debug_resources(RenderResources* r);

void render_debug_data(Renderer* r, glm::mat4x4 view_proj);
