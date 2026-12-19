#pragma once

#include "core/debug.hpp"

#include <cstdint>

struct PoolHandle {
  uint32_t index;
  uint32_t generation;
};

static constexpr PoolHandle INVALID_POOL_HANDLE = {UINT32_MAX, 0};

inline bool is_valid(PoolHandle h) {
  return h.index != INVALID_POOL_HANDLE.index;
}

// O(1) create, O(1) destroy, O(1) lookup
// stable indices, idx 7 is always slot 7
// generational checks to invalidate old handles, upon destruction
// fixed, contiguous, cache-friendly memory
// no malloc or new at runtime
//
// tradeoff is fixed capacity

template <typename T, uint32_t N> struct Pool {
  T        data[N];
  uint32_t generation[N];
  bool     alive[N];
  uint32_t free_list[N];
  uint32_t free_count;
  uint32_t count;
};

template <typename T, uint32_t N> void pool_init(Pool<T, N>* p) {
  static_assert(N > 0, "INVALID POOL N: N must be > 0");

  p->free_count = N;
  p->count      = 0;

  for (uint32_t i = 0; i < N; ++i) {
    p->generation[i] = 0;
    p->alive[i]      = false;
    p->free_list[i]  = N - 1 - i;
    // data[i] intentionally left untouched — placement new on create().
  }
}

// Optional: destroys all live objects and returns the pool to its initial
// state. Use on shutdown, or if you want to reuse the pool's storage.
// Does NOT free the pool's memory (it's inline, or in an arena).
template <typename T, uint32_t N> void pool_shut(Pool<T, N>* p) {
  for (uint32_t i = 0; i < N; ++i) {
    if (p->alive[i]) {
      p->data[i].~T();
      p->alive[i] = false;
    }
  }
  pool_init(p);
}

// -----------------------------------------------------------------------------
// Operations
// -----------------------------------------------------------------------------

template <typename T, uint32_t N> PoolHandle pool_create(Pool<T, N>* p) {
  ASSERT(N > 0, "INVALID POOL N, N == %u", (unsigned)N);
  ASSERT(p->free_count > 0, "POOL EXHAUSTED, free_count == %u", p->free_count);
  if (p->free_count == 0)
    return INVALID_POOL_HANDLE;

  uint32_t idx  = p->free_list[--p->free_count];
  p->alive[idx] = true;
  ++p->count;

  // Construct the object in-place. If T is trivially constructible, this
  // collapses to a no-op; for class types it runs the default constructor
  // so the slot isn't left holding a stale object from a previous destroy().
  new (&p->data[idx]) T();

  return {idx, p->generation[idx]};
}

template <typename T, uint32_t N>
void pool_destroy(Pool<T, N>* p, PoolHandle h) {
  if (h.index >= N)
    return; // out of range
  if (!p->alive[h.index])
    return; // already dead / stale
  if (p->generation[h.index] != h.generation)
    return; // stale handle

  p->data[h.index].~T();
  p->alive[h.index] = false;
  ++p->generation[h.index];
  p->free_list[p->free_count++] = h.index;
  --p->count;
}

template <typename T, uint32_t N> T* pool_get(Pool<T, N>* p, PoolHandle h) {
  if (h.index >= N)
    return nullptr;
  if (!p->alive[h.index])
    return nullptr;
  if (p->generation[h.index] != h.generation)
    return nullptr;
  return &p->data[h.index];
}

template <typename T, uint32_t N, typename F>
void pool_for_each(Pool<T, N>* p, F&& fn) {
  for (uint32_t i = 0; i < N; ++i) {
    if (p->alive[i])
      fn(PoolHandle{i, p->generation[i]}, p->data[i]);
  }
}
template <typename T, uint32_t N, typename F>
T* pool_get_where(Pool<T, N>* p, F&& fn) {
  for (uint32_t i = 0; i < N; ++i) {
    if (p->alive[i]) {
      if (fn(PoolHandle{i, p->generation[i]}, p->data[i])) {
        return p->data[i];
      }
    }
  }
  return nullptr;
}
