#pragma once

#include <stddef.h> // size_t
#include <stdint.h> // uintXX_t

#define mem_arena_alloc_type(arena, type)                                      \
  ((type*)mem_arena_alloc((arena), sizeof(type), _Alignof(type)))

#define mem_arena_alloc_array(arena, type, count)                              \
  ((type*)mem_arena_alloc((arena), sizeof(type) * (count), _Alignof(type)))

typedef struct {
  char*  ptr;
  size_t size;
  size_t index;
} MemoryArena;

typedef struct {
  MemoryArena* global;
  MemoryArena* frame;
  MemoryArena* temp;
} MemoryArenas;

// David Hanson's C Interfaces and Implementations (1996) kicked off the name
// "Arena". His arena module defined this save/restore behavior as Arena_mark
// and Arena_release. However, I think calling it a checkpoint describes its
// behavior more directly.
typedef struct {
  MemoryArena* arena;
  size_t       checkpoint_index;
} MemoryArenaCheckpoint;

MemoryArena* mem_arena_create(size_t size);
void         mem_arena_destroy(MemoryArena* a);
void*        mem_arena_alloc(MemoryArena* a, size_t size, uint16_t alignment);
void         mem_arena_clear(MemoryArena* a);

MemoryArenaCheckpoint mem_arena_checkpoint(MemoryArena* arena);
void                  mem_arena_restore(MemoryArenaCheckpoint temp);

typedef struct FreeListArena FreeListArena;

typedef struct FreeListArenaCheckpoint {
  FreeListArena* arena;
  size_t         checkpoint_index;
} FreeListArenaCheckpoint;

// Create/destroy
FreeListArena* freelist_arena_create(size_t size);
void           freelist_arena_destroy(FreeListArena* arena);

// Allocate/free
void* freelist_arena_alloc(FreeListArena* arena,
                           size_t         size,
                           uint16_t       alignment);
void  freelist_arena_free(FreeListArena* arena, void* ptr);

// Bulk reset
void freelist_arena_clear(FreeListArena* arena);

// Checkpoint/restore
FreeListArenaCheckpoint freelist_arena_checkpoint(FreeListArena* arena);
void freelist_arena_restore(FreeListArenaCheckpoint checkpoint);

// Typed allocation macros
#define freelist_arena_alloc_type(arena, type)                                 \
  ((type*)freelist_arena_alloc((arena), sizeof(type), _Alignof(type)))
#define freelist_arena_alloc_array(arena, type, count)                         \
  ((type*)freelist_arena_alloc((arena), sizeof(type) * (count), _Alignof(type)))
