#pragma once

#include "renderer/renderer_types.hpp"

uint32_t depth_to_sortable_bits(float depth);

uint64_t make_sort_key_background_opaque(uint8_t  layer,
                                         uint16_t pipeline_id,
                                         uint32_t depth_bits,
                                         bool     writes_depth);

uint64_t make_sort_key_opaque(uint8_t  layer,
                              uint16_t pipeline_id,
                              uint32_t depth_bits,
                              bool     writes_depth);

uint64_t make_sort_key_transparent(uint8_t  layer,
                                   uint32_t depth_bits_back_to_front,
                                   uint16_t pipeline_id,
                                   bool     order_independent_blend);

uint64_t batch_key_of(uint64_t sort_key);

// void sort_commands(RenderCommand* commands, uint32_t num_commands);

bool is_background(uint64_t sort_key);
bool is_opaque(uint64_t sort_key);
bool is_transparent(uint64_t sort_key);
bool is_cursor(uint64_t sort_key);
