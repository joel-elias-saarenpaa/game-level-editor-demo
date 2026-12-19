#include "core/files.hpp"
#include "core/debug.hpp"

#include <stb_image.h>

void* load_texture_file(const char* filepath,
                        int*        x,
                        int*        y,
                        int*        ch,
                        int         desired_channels) {
  FILE* file = fopen(filepath, "rb");
  if (!file) {
    LOG_ERR("Failed to open texture file: %s", filepath);
    return NULL; // Safe to return; no allocations made yet
  }

  // Determine file size
  fseek(file, 0, SEEK_END);
  long filesize = ftell(file);
  if (filesize < 0) {
    LOG_ERR("Failed to query file size: %s", filepath);
    fclose(file);
    return NULL;
  }
  rewind(file);

  int*  channels_in_file = ch;
  void* img =
      stbi_load_from_file(file, x, y, channels_in_file, desired_channels);

  LOG_INF("Loaded texture file: %s", filepath);

  return img;
}

void free_texture_file(void* ptr) {
  stbi_image_free(ptr);
}

/**
 * Reads a SPIR-V binary file using your Arena allocator and custom logging.
 *
 * Safe against unaligned pointers, handles out-of-memory crashes gracefully,
 * and tracks performance/I/O events through your TRACE and DEBUG APIs.
 */
uint32_t*
read_spv_file(MemoryArena* temp_arena, const char* filename, size_t* out_size) {
  // Validate caller invariants (Programmer Error -> Crash immediately)
  ASSERT(temp_arena != NULL, "Arena pointer cannot be NULL");
  ASSERT(filename != NULL, "Filename pointer cannot be NULL");
  ASSERT(out_size != NULL, "Output size pointer cannot be NULL");

  // Save the arena index so we can roll back allocations on runtime failure
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp_arena);

  FILE* file = fopen(filename, "rb");
  if (!file) {
    LOG_ERR("Failed to open shader file: %s", filename);
    return NULL; // Safe to return; no allocations made yet
  }

  // Determine file size
  fseek(file, 0, SEEK_END);
  long filesize = ftell(file);
  if (filesize < 0) {
    LOG_ERR("Failed to query file size: %s", filename);
    fclose(file);
    return NULL;
  }
  rewind(file);

  // Validate standard SPIR-V 4-byte boundaries
  if (filesize % 4 != 0) {
    LOG_WAR("SPIR-V file size (%ld) is not a multiple of 4 bytes: %s", filesize,
            filename);
    fclose(file);
    return NULL;
  }

  size_t word_count = (size_t)filesize / sizeof(uint32_t);

  // Allocate correctly aligned memory from your Arena
  uint32_t* buffer = mem_arena_alloc_array(temp_arena, uint32_t, word_count);
  if (!buffer) {
    // Arena OOM is a fatal engine-level failure. Raise a hard ERROR_FAIL.
    ERROR_FAIL(
        "Arena allocator exhausted! Failed to allocate %ld bytes for: %s",
        filesize, filename);
    fclose(file);
    return NULL;
  }

  // Read binary data directly into the newly allocated aligned buffer
  size_t bytes_read = fread(buffer, 1, filesize, file);
  fclose(file);

  if (bytes_read != (size_t)filesize) {
    LOG_ERR("I/O mismatch: only read %zu of %ld bytes from %s", bytes_read,
            filesize, filename);

    // ROLLBACK: Wipes our allocated memory from the arena as if it never
    // happened
    mem_arena_restore(mem_cp);
    return NULL;
  }

  // Output the size in bytes (as Vulkan expects it)
  *out_size = (size_t)filesize;

  // Log the success status using your custom logger
  LOG_INF("Loaded shader '%s' successfully (%zu bytes, 4-byte aligned)",
          filename, *out_size);

  return buffer;
}
