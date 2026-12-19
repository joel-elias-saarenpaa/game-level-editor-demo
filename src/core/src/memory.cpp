#include "core/memory.hpp"
#include "core/debug.hpp"

#include <cstdlib>

#define OUT_OF_BOUNDS()                                                        \
  do {                                                                         \
    LOG_ERR("ARENA OUT_OF_BOUNDS");                                            \
    BREAK();                                                                   \
    ERROR_FAIL("ARENA OUT_OF_BOUNDS");                                         \
  } while (0)

MemoryArena* mem_arena_create(size_t size) {
  MemoryArena* a = (MemoryArena*)malloc(sizeof(MemoryArena));
  if (!a)
    return NULL;

  a->ptr = (char*)malloc(size);
  if (!a->ptr)
    return NULL;

  a->size  = size;
  a->index = 0;
  return a;
}

void mem_arena_destroy(MemoryArena* a) {
  ASSERT(a, "ARENA NOT FOUND");
  ASSERT(a->ptr, "ARENA->PTR NOT FOUND");
  if (!a)
    return;
  free(a->ptr);
  free(a);
}

void* mem_arena_alloc(MemoryArena* a, size_t size, uint16_t alignment) {
  ASSERT(a, "ARENA NOT FOUND");
  ASSERT(size > 0, "ARENA SIZE <= 0");
  ASSERT(alignment > 0, "ARENA ALIGNMENT <= 0");

  if (!a || !a->ptr || size == 0)
    return NULL;

  size_t current_addr = (size_t)(a->ptr + a->index);
  size_t aligned_addr =
      (current_addr + (alignment - 1)) & ~(size_t)(alignment - 1);
  size_t offset = aligned_addr - current_addr;
  size_t start  = a->index + offset;

  if (start >= a->size || a->size - start < size) {

    double mb_binary_a = (double)a->size / (1024.0 * 1024.0);
    // 1. Binary conversion (1024 * 1024)
    double mb_binary = (double)size / (1024.0 * 1024.0);
    // 2. Decimal conversion (1000 * 1000)
    // double mb_decimal = (double)size / (1000.0 * 1000.0);

    // printf("Original Bytes: %lld\n", bytes);
    // printf("Binary MB (Base-2):   %.2f MB\n", mb_binary);
    // printf("Decimal MB (Base-10): %.2f MB\n", mb_decimal);
    LOG_WAR("ARENA BUFFER OVERFLOW, SIZE: %.2f MB, WHERE ARENA WAS: %.2f MB",
            mb_binary, mb_binary_a);
    OUT_OF_BOUNDS();
    return NULL;
  }

  a->index  = start + size;
  void* out = a->ptr + start;
  memset(out, 0, size);
  return out;
}

void mem_arena_clear(MemoryArena* a) {
  ASSERT(a, "ARENA NOT FOUND");
  if (!a)
    return;

#ifdef DEBUG
  if (a->index > 0)
    memset(a->ptr, 0xCC, a->index);
#endif

  a->index = 0;
}

MemoryArenaCheckpoint mem_arena_checkpoint(MemoryArena* a) {
  ASSERT(a, "ARENA NOT FOUND");
  return (MemoryArenaCheckpoint){.arena            = a,
                                 .checkpoint_index = a ? a->index : 0};
}

void mem_arena_restore(MemoryArenaCheckpoint temp) {
  ASSERT(temp.arena, "ARENA NOT FOUND");

  if (!temp.arena || temp.checkpoint_index > temp.arena->index) {
    LOG_WAR("ARENA MARK NOT FOUND");
    return;
  }

#ifdef DEBUG
  size_t bytes = temp.arena->index - temp.checkpoint_index;
  if (bytes > 0)
    memset(temp.arena->ptr + temp.checkpoint_index, 0xCC, bytes);
#endif

  temp.arena->index = temp.checkpoint_index;
}

typedef union BlockHeader {
  size_t size; // total size of the block (including header)
  struct {
    size_t            size;
    struct FreeBlock* next;
  } free_block;
} BlockHeader;

typedef struct FreeBlock {
  size_t            size; // size of this free block (including header)
  struct FreeBlock* next;
} FreeBlock;

struct FreeListArena {
  char*      ptr;       // backing memory
  size_t     size;      // total size of backing memory
  size_t     index;     // bump pointer offset
  FreeBlock* free_list; // sorted by address
};

static const size_t HEADER_SIZE = sizeof(BlockHeader); // or sizeof(FreeBlock)
static const size_t MIN_BLOCK_SIZE =
    sizeof(FreeBlock) + 1; // enough for a free block node

static inline size_t align_up(size_t value, size_t alignment) {
  return (value + (alignment - 1)) & ~(alignment - 1);
}

// Insert a free block into the list, coalescing adjacent blocks
static void insert_free_block(FreeListArena* arena, FreeBlock* block) {
  FreeBlock* prev = nullptr;
  FreeBlock* curr = arena->free_list;

  // Find insertion point (list is sorted by address)
  while (curr && (uintptr_t)curr < (uintptr_t)block) {
    prev = curr;
    curr = curr->next;
  }

  // Coalesce with next block if adjacent
  if (curr && (uintptr_t)block + block->size == (uintptr_t)curr) {
    block->size += curr->size;
    block->next = curr->next;
  } else {
    block->next = curr;
  }

  // Coalesce with previous block if adjacent
  if (prev && (uintptr_t)prev + prev->size == (uintptr_t)block) {
    prev->size += block->size;
    prev->next = block->next;
  } else {
    if (prev) {
      prev->next = block;
    } else {
      arena->free_list = block;
    }
  }
}

// Remove a block from the free list
static void
remove_free_block(FreeListArena* arena, FreeBlock* block, FreeBlock* prev) {
  if (prev) {
    prev->next = block->next;
  } else {
    arena->free_list = block->next;
  }
}

FreeListArena* freelist_arena_create(size_t size) {
  FreeListArena* arena = (FreeListArena*)malloc(sizeof(FreeListArena));
  if (!arena)
    return nullptr;

  arena->ptr = (char*)malloc(size);
  if (!arena->ptr) {
    free(arena);
    return nullptr;
  }

  arena->size      = size;
  arena->index     = 0;
  arena->free_list = nullptr;
  return arena;
}

void freelist_arena_destroy(FreeListArena* arena) {
  ASSERT(arena, "FREELIST ARENA NOT FOUND");
  ASSERT(arena->ptr, "FREELIST ARENA->PTR NOT FOUND");
  if (!arena)
    return;
  free(arena->ptr);
  free(arena);
}

void* freelist_arena_alloc(FreeListArena* arena,
                           size_t         size,
                           uint16_t       alignment) {
  ASSERT(arena, "FREELIST ARENA NOT FOUND");
  ASSERT(arena->ptr, "FREELIST ARENA->PTR NOT FOUND");
  ASSERT(size > 0, "FREELIST ARENA SIZE <= 0");
  ASSERT(alignment > 0, "FREELIST ARENA ALIGNMENT <= 0");

  if (!arena || !arena->ptr || size == 0)
    return nullptr;

  // Jolt requires at least 16-byte alignment for SSE/vector operations (Vec3)
  if (alignment < 16) {
    alignment = 16;
  }

  size_t overhead   = HEADER_SIZE + sizeof(void*) + (alignment - 1);
  size_t total_size = align_up(overhead + size, alignof(FreeBlock));
  if (total_size < MIN_BLOCK_SIZE)
    total_size = MIN_BLOCK_SIZE;

  // 1. Try to find a suitable free block
  FreeBlock* prev = nullptr;
  FreeBlock* curr = arena->free_list;
  while (curr) {
    ASSERT((uintptr_t)curr % alignof(FreeBlock) == 0, "Free block misaligned");
    if (curr->size >= total_size) {
      remove_free_block(arena, curr, prev);

      if (curr->size - total_size >= MIN_BLOCK_SIZE) {
        FreeBlock* remainder = (FreeBlock*)((char*)curr + total_size);
        ASSERT((uintptr_t)remainder % alignof(FreeBlock) == 0,
               "Remainder misaligned");
        remainder->size = curr->size - total_size;
        insert_free_block(arena, remainder);
        curr->size = total_size;
      } else {
        total_size = curr->size;
      }

      uintptr_t raw_addr             = (uintptr_t)curr;
      ((BlockHeader*)raw_addr)->size = total_size;

      uintptr_t min_user  = raw_addr + HEADER_SIZE + sizeof(void*);
      uintptr_t user_addr = align_up(min_user, alignment);

      ASSERT(user_addr % 16 == 0,
             "Allocation is not 16-byte aligned for Jolt SSE types!");

      *(void**)(user_addr - sizeof(void*)) = (void*)raw_addr;
      return (void*)user_addr;
    }
    prev = curr;
    curr = curr->next;
  }

  // 2. Bump allocate from the end
  size_t aligned_index = align_up(arena->index, alignof(FreeBlock));
  size_t start         = aligned_index;
  if (start >= arena->size || arena->size - start < total_size) {
    double mb_binary   = (double)total_size / (1024.0 * 1024.0);
    double mb_binary_a = (double)arena->size / (1024.0 * 1024.0);
    LOG_WAR("FREELIST ARENA BUFFER OVERFLOW, REQUESTED: %.2f MB, ARENA SIZE: "
            "%.2f MB",
            mb_binary, mb_binary_a);
    return nullptr;
  }

  arena->index                   = start + total_size;
  uintptr_t raw_addr             = (uintptr_t)(arena->ptr + start);
  ((BlockHeader*)raw_addr)->size = total_size;

  uintptr_t min_user  = raw_addr + HEADER_SIZE + sizeof(void*);
  uintptr_t user_addr = align_up(min_user, alignment);

  ASSERT(user_addr % 16 == 0,
         "Allocation is not 16-byte aligned for Jolt SSE types!");

  *(void**)(user_addr - sizeof(void*)) = (void*)raw_addr;
  return (void*)user_addr;
}

void freelist_arena_free(FreeListArena* arena, void* ptr) {
  ASSERT(arena, "FREELIST ARENA NOT FOUND");
  if (!arena || !ptr)
    return;

  void* raw_addr = *(void**)((uintptr_t)ptr - sizeof(void*));
  char* raw      = (char*)raw_addr;

  ASSERT(raw >= arena->ptr && raw < arena->ptr + arena->size,
         "FREELIST ARENA FREE: INVALID POINTER");
  ASSERT((uintptr_t)raw % alignof(BlockHeader) == 0,
         "FREELIST ARENA FREE: MISALIGNED HEADER");

  size_t block_size = ((BlockHeader*)raw)->size;
  ASSERT(block_size >= MIN_BLOCK_SIZE &&
             block_size <= arena->size - (raw - arena->ptr),
         "FREELIST ARENA FREE: CORRUPTED BLOCK SIZE");

  FreeBlock* block = (FreeBlock*)raw;
  block->size      = block_size;
  insert_free_block(arena, block);
}
void freelist_arena_clear(FreeListArena* arena) {
  ASSERT(arena, "FREELIST ARENA NOT FOUND");
  if (!arena)
    return;

#ifdef DEBUG
  if (arena->index > 0)
    memset(arena->ptr, 0xCC, arena->index);
#endif

  arena->index     = 0;
  arena->free_list = nullptr;
}

FreeListArenaCheckpoint freelist_arena_checkpoint(FreeListArena* arena) {
  ASSERT(arena, "FREELIST ARENA NOT FOUND");
  return (FreeListArenaCheckpoint){
      .arena = arena, .checkpoint_index = arena ? arena->index : 0};
}

void freelist_arena_restore(FreeListArenaCheckpoint checkpoint) {
  FreeListArena* arena = checkpoint.arena;
  ASSERT(arena, "FREELIST ARENA NOT FOUND");

  if (!arena || checkpoint.checkpoint_index > arena->index) {
    LOG_WAR("FREELIST ARENA MARK NOT FOUND");
    return;
  }

#ifdef DEBUG
  size_t bytes = arena->index - checkpoint.checkpoint_index;
  if (bytes > 0)
    memset(arena->ptr + checkpoint.checkpoint_index, 0xCC, bytes);
#endif

  arena->index     = checkpoint.checkpoint_index;
  arena->free_list = nullptr; // discard all free blocks beyond checkpoint
}
