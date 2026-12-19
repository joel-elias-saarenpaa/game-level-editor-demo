#pragma once

#include "resources/resource_types.hpp"

void init_resources(MemoryArenas arenas,
                    Resources*   resources,
                    Renderer*    renderer);
void shut_resources(Resources* resources, Renderer* renderer);

ShaderResource* get_shader(Resources* r, asset_shader_id id);
