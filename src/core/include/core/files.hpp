#pragma once

#include "core/memory.hpp"

void* load_texture_file(const char* filepath,
                        int*        x,
                        int*        y,
                        int*        ch,
                        int         desired_channels);

void free_texture_file(void* ptr);

uint32_t*
read_spv_file(MemoryArena* temp_arena, const char* filename, size_t* out_size);
