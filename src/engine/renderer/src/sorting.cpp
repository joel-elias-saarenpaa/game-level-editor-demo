#include "renderer/sorting.hpp"

uint32_t depth_to_sortable_bits(float depth) {
  uint32_t bits = 0;
  memcpy(&bits, &depth, sizeof(bits));
  // flip all bits if negative, flip just the sign bit if positive
  uint32_t mask = -(int32_t)(bits >> 31) | 0x80000000u;
  return bits ^ mask;
}

// Everything that has the same layer, gets sorted by depth.
// This can be used to layer UI elements in a painters algorithm way.
// If we are writing depth information, the draw call gets ordered by layer, but
// the fragment gets draw based on the vertex depth. This means the layer
// ordering will ultimately be ignored.
uint64_t make_sort_key_opaque(uint8_t  layer,
                              uint16_t pipeline_id,
                              uint32_t depth_bits,
                              bool     writes_depth) {
  uint64_t key = 0;
  key |= (uint64_t)PASS_OPAQUE << 60; // 4 bits
  key |= (uint64_t)layer
         << 52; // 8 bits — always dominant, painter's-algorithm guarantee

  if (writes_depth) {
    // depth test resolves correctness; order below layer is pure perf tuning
    key |= (uint64_t)pipeline_id << 36; // 16 bits: maximize batch runs
    key |= (uint64_t)depth_bits << 4;   // 32 bits: early-Z tiebreak
  } else {
    // no depth resolution; draw order IS the correctness mechanism
    key |= (uint64_t)depth_bits
           << 20; // 32 bits: dominant, acts as manual paint order
    key |= (uint64_t)pipeline_id << 4; // 16 bits: tiebreak only, batching
  }
  return key;
}

uint64_t make_sort_key_background_opaque(uint8_t  layer,
                                         uint16_t pipeline_id,
                                         uint32_t depth_bits,
                                         bool     writes_depth) {
  uint64_t key = 0;
  key |= (uint64_t)PASS_BACKGROUND << 60; // Bits 60..63 = 0
  key |= (uint64_t)layer << 52;

  if (writes_depth) {
    key |= (uint64_t)pipeline_id << 36;
    key |= (uint64_t)depth_bits << 4;
  } else {
    key |= (uint64_t)depth_bits << 20;
    key |= (uint64_t)pipeline_id << 4;
  }
  return key;
}

// Example:
//   // Fire particles use additive blending -> commutative, batch for speed
//   make_sort_key_transparent(layer, depth, fire_pipeline_id,
//   /*order_independent_blend=*/true);
//
//   // Glass pane uses standard alpha blending -> order-dependent, must be
//   back-to-front make_sort_key_transparent(layer, depth, glass_pipeline_id,
//   /*order_independent_blend=*/false);
//
// order_independent_blend: whether the blend equation is commutative, i.e.
// whether drawing A-then-B produces the same pixel color as B-then-A.
//   - Standard alpha blending (src*srcAlpha + dst*(1-srcAlpha)) is NOT
//     commutative: swap the draw order of two overlapping surfaces and you
//     get a different result. There's no depth test to fall back on here
//     (depth write is off for blended transparents), so draw order is the
//     only thing enforcing correctness -> depth must dominate the sort key.
//   - Additive/screen/min/max blending IS commutative: A+B == B+A regardless
//     of draw order, so the result is correct no matter how draws are
//     sorted -> free to sort by pipeline_id instead and batch for throughput.
uint64_t make_sort_key_transparent(uint8_t  layer,
                                   uint32_t depth_bits_back_to_front,
                                   uint16_t pipeline_id,
                                   bool     order_independent_blend) {
  uint64_t key = 0;
  key |= (uint64_t)PASS_TRANSPARENT << 60;
  key |= (uint64_t)layer << 52; // always dominant, same guarantee as opaque

  if (order_independent_blend) {
    // additive / screen / min / max — commutative, result doesn't depend on
    // draw order, so batch for throughput instead
    key |= (uint64_t)pipeline_id << 36; // dominant: maximize batch runs
    key |= (uint64_t)depth_bits_back_to_front << 4; // tiebreak only
  } else {
    // standard alpha blend — order-dependent, must stay back-to-front
    key |= (uint64_t)depth_bits_back_to_front << 20; // dominant: correctness
    key |= (uint64_t)pipeline_id << 4;               // tiebreak only
  }
  return key;
}

uint64_t batch_key_of(uint64_t sort_key) {
  return sort_key & BATCH_KEY_MASK; // pass | layer | pipeline_id only
}

// int comp(const void* a, const void* b) {
//   const uint64_t key_a = ((RenderCommand*)a)->key;
//   const uint64_t key_b = ((RenderCommand*)b)->key;
//   if (key_a < key_b)
//     return -1;
//   if (key_a > key_b)
//     return 1;
//   return 0;
// }

// void sort_commands(RenderCommand* commands, uint32_t num_commands) {
//   qsort(commands, num_commands, sizeof(RenderCommand), comp);
// }

bool is_opaque(uint64_t sort_key) {
  return sort_key >> 60 == PASS_OPAQUE;
}

bool is_background(uint64_t sort_key) {
  return (sort_key >> 60) == PASS_BACKGROUND;
}

bool is_transparent(uint64_t sort_key) {
  return sort_key >> 60 == PASS_TRANSPARENT;
}

bool is_cursor(uint64_t sort_key) {
  return sort_key >> 52 == LAYER_CURSOR;
}
