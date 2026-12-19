#include "renderer/vulkan.hpp"

#define VMA_IMPLEMENTATION
#include <vma/vk_mem_alloc.h>

static Vulkan* v;

/* --- Helper Functions --- */

static void bindless_slots_init(BindlessSlotAllocator* a,
                                MemoryArena*           arena,
                                uint32_t               capacity) {
  a->capacity   = capacity;
  a->free_count = capacity;
  a->free_stack = (uint32_t*)mem_arena_alloc(arena, capacity * sizeof(uint32_t),
                                             alignof(uint32_t));

  // Fill so index 0 is popped first (stack pops from the end)
  for (uint32_t i = 0; i < capacity; i++) {
    a->free_stack[i] = capacity - 1 - i;
  }
}

static uint32_t bindless_alloc(BindlessSlotAllocator* a) {
  ASSERT(a->free_count > 0, "bindless slots exhausted");
  return a->free_stack[--a->free_count];
}

static void bindless_free(BindlessSlotAllocator* a, uint32_t slot) {
  ASSERT(a->free_count < a->capacity, "bindless slot double free");
  a->free_stack[a->free_count++] = slot;
}

static VkCommandBuffer _vk_begin_once(void) {
  VkCommandBufferAllocateInfo ai = {
      .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool        = v->frames[0].cmd_pool,
      .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = 1,
  };
  VkCommandBuffer cb;
  vkAllocateCommandBuffers(v->dev, &ai, &cb);
  VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
  };
  vkBeginCommandBuffer(cb, &bi);
  return cb;
}

static void _vk_end_once(VkCommandBuffer cb) {
  vkEndCommandBuffer(cb);
  VkSubmitInfo si = {.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                     .commandBufferCount = 1,
                     .pCommandBuffers    = &cb};
  vkQueueSubmit(v->queue, 1, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(v->queue);
  vkFreeCommandBuffers(v->dev, v->frames[0].cmd_pool, 1, &cb);
}

/* ==============================================================================
 * Instance / Debug Messenger
 * ==============================================================================
 */

VKAPI_ATTR VkBool32 VKAPI_CALL
_vk_debug_cb(VkDebugUtilsMessageSeverityFlagBitsEXT      sev,
             VkDebugUtilsMessageTypeFlagsEXT             type,
             const VkDebugUtilsMessengerCallbackDataEXT* data,
             void*                                       ud) {
  (void)ud;

  const char* type_str = "[VK-Unknown]";
  if (type & VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT)
    type_str = "[VK-General]";
  if (type & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT)
    type_str = "[VK-Validation]";
  if (type & VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT)
    type_str = "[VK-Performance]";

  if (sev & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
    ERROR_FAIL("%s %s", type_str, data->pMessage);
  } else if (sev & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                    VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
                    VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT)) {
    LOG_INF("%s %s", type_str, data->pMessage);
  }

  /* Returning VK_TRUE would abort the call that triggered this message. */
  return VK_FALSE;
}

static VkDebugUtilsMessengerCreateInfoEXT _vk_debug_messenger_ci(void) {
  return (VkDebugUtilsMessengerCreateInfoEXT){
      .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
      .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
      .messageType     = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
      .pfnUserCallback = _vk_debug_cb,
  };
}

#ifdef DEBUG
static bool _vk_validation_layer_available(MemoryArena* temp) {
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp);

  uint32_t count = 0;
  vkEnumerateInstanceLayerProperties(&count, NULL);
  VkLayerProperties* props =
      mem_arena_alloc_array(temp, VkLayerProperties, count);
  vkEnumerateInstanceLayerProperties(&count, props);

  bool found = false;
  for (uint32_t i = 0; i < count; i++) {
    if (strcmp(props[i].layerName, "VK_LAYER_KHRONOS_validation") == 0) {
      found = true;
      break;
    }
  }

  mem_arena_restore(mem_cp);
  return found;
}
#endif

static void _vk_create_instance(MemoryArena* temp, const VkEnvironment* env) {
  const char* final_exts[64];
  uint32_t    final_count = 0;

  uint32_t           env_exts_count = 0;
  char const* const* env_exts       = env->get_env_exts_fn(&env_exts_count);
  for (uint32_t i = 0; i < env_exts_count; i++)
    final_exts[final_count++] = env_exts[i];

#ifdef DEBUG
  bool has_validation = _vk_validation_layer_available(temp);
  if (has_validation)
    final_exts[final_count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
  else
    LOG_INF(
        "VK_LAYER_KHRONOS_validation not found, running without validation.");
#endif

  ASSERT(final_count <= 64, "Too many instance extensions.");

  const char* layers[]    = {"VK_LAYER_KHRONOS_validation"};
  uint32_t    layer_count = 0;
#ifdef DEBUG
  if (has_validation)
    layer_count = 1;
#endif

  VkApplicationInfo app_info = {
      .sType      = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .apiVersion = _VK_REQUIRED_VERSION,
  };

#ifdef DEBUG
  VkDebugUtilsMessengerCreateInfoEXT dbg_ci = _vk_debug_messenger_ci();
#endif

  VkInstanceCreateInfo ci = {
      .sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo        = &app_info,
      .enabledExtensionCount   = final_count,
      .ppEnabledExtensionNames = final_exts,
      .enabledLayerCount       = layer_count,
      .ppEnabledLayerNames     = layers,
#ifdef DEBUG
      .pNext = has_validation ? (const void*)&dbg_ci : NULL,
#endif
  };

  VK_CHECK(vkCreateInstance(&ci, NULL, &v->instance));

#ifdef DEBUG
  if (has_validation) {
    PFN_vkCreateDebugUtilsMessengerEXT create_fn =
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
            v->instance, "vkCreateDebugUtilsMessengerEXT");
    if (create_fn)
      VK_CHECK(create_fn(v->instance, &dbg_ci, NULL, &v->debug_messenger));
  }
#endif
}

static void _vk_destroy_instance(void) {
  VK_ASSERT_NOT_NULL(v->instance);

  if (v->debug_messenger != VK_NULL_HANDLE) {
    PFN_vkDestroyDebugUtilsMessengerEXT destroy_fn =
        (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
            v->instance, "vkDestroyDebugUtilsMessengerEXT");
    if (destroy_fn)
      destroy_fn(v->instance, v->debug_messenger, NULL);
    v->debug_messenger = VK_NULL_HANDLE;
  }

  vkDestroyInstance(v->instance, NULL);
  v->instance = VK_NULL_HANDLE;
}

/* ==============================================================================
 * Surface
 * ==============================================================================
 */

static void _vk_create_surface(const VkEnvironment* env) {
  v->surface = (VkSurfaceKHR)env->create_surface_fn(v->instance, env->window);
  VK_ASSERT_NOT_NULL(v->surface);
}

static void _vk_destroy_surface(void) {
  vkDestroySurfaceKHR(v->instance, v->surface, NULL);
  v->surface = VK_NULL_HANDLE;
}

/* ==============================================================================
 * Physical / Logical Device
 * ==============================================================================
 */

static bool _vk_device_is_usable(VkPhysicalDevice     dev,
                                 const VkEnvironment* env,
                                 bool*                out_supports_bresenham) {
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(dev, &props);
  if (props.apiVersion < _VK_REQUIRED_VERSION)
    return false;

  VkPhysicalDeviceLineRasterizationFeaturesEXT line_feat = {
      .sType =
          VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT,
  };
  VkPhysicalDeviceRobustness2FeaturesEXT robustness2_feat = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT,
      .pNext = &line_feat,
  };
  VkPhysicalDeviceVulkan12Features feat12 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
      .pNext = &robustness2_feat,
  };
  VkPhysicalDeviceVulkan13Features feat13 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext = &feat12,
  };
  VkPhysicalDeviceFeatures2 feat2 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &feat13,
  };
  vkGetPhysicalDeviceFeatures2(dev, &feat2);

  if (!robustness2_feat.nullDescriptor) {
    return false;
  }

  if (!line_feat.bresenhamLines) {
    // fall back to VK_LINE_RASTERIZATION_MODE_DEFAULT_EXT, or handle
    // differently
    LOG_ERR("NO BRESENHAMLINES SUPPORT");
  }

  if (out_supports_bresenham)
    *out_supports_bresenham = line_feat.bresenhamLines;

  if (!feat12.bufferDeviceAddress || !feat12.descriptorIndexing ||
      !feat12.timelineSemaphore || !feat13.dynamicRendering ||
      !feat13.synchronization2 || !feat13.shaderDemoteToHelperInvocation)
    return false;

  uint32_t ext_count = 0;
  vkEnumerateDeviceExtensionProperties(dev, NULL, &ext_count, NULL);
  if (ext_count == 0)
    return false;
  VkExtensionProperties ext_props[256];
  ext_count = ext_count > 256 ? 256 : ext_count;
  vkEnumerateDeviceExtensionProperties(dev, NULL, &ext_count, ext_props);

  bool has_swapchain   = false;
  bool has_robustness2 = false;

  for (uint32_t i = 0; i < ext_count; i++) {
    if (strcmp(ext_props[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ==
        0) {
      has_swapchain = true;
    }
    if (strcmp(ext_props[i].extensionName,
               VK_EXT_ROBUSTNESS_2_EXTENSION_NAME) == 0) {
      has_robustness2 = true;
    }
  }

  if (!has_swapchain || !has_robustness2)
    return false;

  uint32_t qcount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, NULL);
  VkQueueFamilyProperties qprops[64];
  qcount = qcount > 64 ? 64 : qcount;
  vkGetPhysicalDeviceQueueFamilyProperties(dev, &qcount, qprops);

  for (uint32_t i = 0; i < qcount; i++) {
    if (!(qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
      continue;
    if (env->get_presnt_support_fn(v->instance, dev, i))
      return true;
  }
  return false;
}

static uint32_t _vk_device_score(VkPhysicalDevice dev) {
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(dev, &props);

  uint32_t score = 0;
  if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
    score += 1000;
  else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
    score += 100;

  VkPhysicalDeviceMemoryProperties mem;
  vkGetPhysicalDeviceMemoryProperties(dev, &mem);
  for (uint32_t i = 0; i < mem.memoryHeapCount; i++) {
    if (mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
      score += (uint32_t)(mem.memoryHeaps[i].size / (1024 * 1024));
  }
  return score;
}

static void _vk_select_physical_device(MemoryArena*         temp,
                                       const VkEnvironment* env) {
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp);

  uint32_t count = 0;
  VK_CHECK(vkEnumeratePhysicalDevices(v->instance, &count, NULL));
  if (count == 0)
    ERROR_FAIL("No Vulkan-capable GPUs found.");

  VkPhysicalDevice* devs = mem_arena_alloc_array(temp, VkPhysicalDevice, count);
  VK_CHECK(vkEnumeratePhysicalDevices(v->instance, &count, devs));

  VkPhysicalDevice best                    = VK_NULL_HANDLE;
  uint32_t         best_score              = 0;
  bool             best_supports_bresenham = false;

  for (uint32_t i = 0; i < count; i++) {
    bool supports_bresenham = false;
    if (!_vk_device_is_usable(devs[i], env, &supports_bresenham))
      continue;
    uint32_t s = _vk_device_score(devs[i]);
    if (best == VK_NULL_HANDLE || s > best_score) {
      best_score              = s;
      best                    = devs[i];
      best_supports_bresenham = supports_bresenham;
    }
  }

  if (best == VK_NULL_HANDLE)
    ERROR_FAIL(
        "No GPU supports Vulkan 1.3 with the required bindless/BDA features.");

  v->phys_dev                 = best;
  v->supports_bresenham_lines = best_supports_bresenham;

  mem_arena_restore(mem_cp);
}

static void _vk_create_logical_device(MemoryArena* temp) {
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp);

  uint32_t qcount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(v->phys_dev, &qcount, NULL);
  VkQueueFamilyProperties* qprops =
      mem_arena_alloc_array(temp, VkQueueFamilyProperties, qcount);
  vkGetPhysicalDeviceQueueFamilyProperties(v->phys_dev, &qcount, qprops);

  v->queue_family = _VK_INVALID_QUEUE_FAMILY;
  for (uint32_t i = 0; i < qcount; i++) {
    if (!(qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
      continue;
    VkBool32 present = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(v->phys_dev, i, v->surface, &present);
    if (present) {
      v->queue_family = i;
      break;
    }
  }
  ASSERT(v->queue_family != _VK_INVALID_QUEUE_FAMILY,
         "No graphics+present queue family found.");

  float                   prio = 1.0f;
  VkDeviceQueueCreateInfo qci  = {
      .sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = v->queue_family,
      .queueCount       = 1,
      .pQueuePriorities = &prio,
  };

  VkPhysicalDeviceFeatures base_features = {
      .samplerAnisotropy  = VK_TRUE,
      .shaderInt64        = VK_TRUE,
      .robustBufferAccess = VK_TRUE,
      .multiDrawIndirect  = VK_TRUE,
  };

  VkPhysicalDeviceLineRasterizationFeaturesEXT line_feat = {
      .sType =
          VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT,
      .bresenhamLines = v->supports_bresenham_lines ? VK_TRUE : VK_FALSE,
  };

  VkPhysicalDeviceRobustness2FeaturesEXT robustness2_feat = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT,
      .pNext = &line_feat,
      .robustBufferAccess2 =
          VK_TRUE, // Optional: stricter bounds checking on buffers
      .robustImageAccess2 =
          VK_TRUE, // Optional: stricter bounds checking on images
      .nullDescriptor =
          VK_TRUE, // Optional: allows VK_NULL_HANDLE in descriptor sets
  };

  VkPhysicalDeviceVulkan12Features feat12 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
      .pNext = &robustness2_feat,
      .bufferDeviceAddress                          = VK_TRUE,
      .descriptorIndexing                           = VK_TRUE,
      .shaderSampledImageArrayNonUniformIndexing    = VK_TRUE,
      .runtimeDescriptorArray                       = VK_TRUE,
      .descriptorBindingPartiallyBound              = VK_TRUE,
      .descriptorBindingVariableDescriptorCount     = VK_TRUE,
      .descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
      .timelineSemaphore                            = VK_TRUE,
  };

  VkPhysicalDeviceVulkan11Features feat11 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
      .pNext = &feat12,
      .shaderDrawParameters = VK_TRUE,
  };

  VkPhysicalDeviceVulkan13Features feat13 = {
      .sType            = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext            = &feat11,
      .synchronization2 = VK_TRUE,
      .dynamicRendering = VK_TRUE,
      .shaderDemoteToHelperInvocation = VK_TRUE,
  };

  VkPhysicalDeviceFeatures2 feat2 = {
      .sType    = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext    = &feat13,
      .features = base_features,
  };

  const char* dev_exts[] = {
      VK_KHR_SWAPCHAIN_EXTENSION_NAME,
      VK_EXT_ROBUSTNESS_2_EXTENSION_NAME,
      VK_EXT_LINE_RASTERIZATION_EXTENSION_NAME,
  };

  VkDeviceCreateInfo dci = {
      .sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext                   = &feat2,
      .queueCreateInfoCount    = 1,
      .pQueueCreateInfos       = &qci,
      .enabledExtensionCount   = 3,
      .ppEnabledExtensionNames = dev_exts,
  };

  VK_CHECK(vkCreateDevice(v->phys_dev, &dci, NULL, &v->dev));
  vkGetDeviceQueue(v->dev, v->queue_family, 0, &v->queue);

  mem_arena_restore(mem_cp);
}

static void _vk_destroy_logical_device(void) {
  vkDestroyDevice(v->dev, NULL);
  v->dev = VK_NULL_HANDLE;
}

/* ==============================================================================
 * VMA
 * ==============================================================================
 */

static void _vk_create_vma(void) {
  VmaVulkanFunctions vk_fns = {
      .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
      .vkGetDeviceProcAddr   = vkGetDeviceProcAddr,
  };
  VmaAllocatorCreateInfo ci = {
      .flags            = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
      .physicalDevice   = v->phys_dev,
      .device           = v->dev,
      .instance         = v->instance,
      .pVulkanFunctions = &vk_fns,
      .vulkanApiVersion = _VK_REQUIRED_VERSION,
  };
  VK_CHECK(vmaCreateAllocator(&ci, &v->vma));
}

static void _vk_destroy_vma(void) {
  vmaDestroyAllocator(v->vma);
  v->vma = VK_NULL_HANDLE;
}

/* ==============================================================================
 * Swapchain
 * ==============================================================================
 */

static VkSurfaceFormatKHR _vk_pick_surface_format(MemoryArena* temp) {
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp);

  uint32_t count = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(v->phys_dev, v->surface, &count, NULL);
  if (count == 0)
    ERROR_FAIL("Surface reports zero formats.");

  VkSurfaceFormatKHR* formats =
      mem_arena_alloc_array(temp, VkSurfaceFormatKHR, count);
  vkGetPhysicalDeviceSurfaceFormatsKHR(v->phys_dev, v->surface, &count,
                                       formats);

  VkSurfaceFormatKHR chosen = formats[0];
  for (uint32_t i = 0; i < count; i++) {
    if (formats[i].format == VK_FORMAT_R8G8B8A8_UNORM &&
        formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      chosen = formats[i];
      break;
    }
  }

  mem_arena_restore(mem_cp);
  return chosen;
}

static VkPresentModeKHR _vk_pick_present_mode(MemoryArena* temp,
                                              VkVsync      vsync) {
  MemoryArenaCheckpoint mem_cp = mem_arena_checkpoint(temp);

  uint32_t count = 0;
  vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys_dev, v->surface, &count,
                                            NULL);
  VkPresentModeKHR* modes =
      mem_arena_alloc_array(temp, VkPresentModeKHR, count);
  vkGetPhysicalDeviceSurfacePresentModesKHR(v->phys_dev, v->surface, &count,
                                            modes);

  VkPresentModeKHR preferred;
  switch (vsync) {
  case VK_VSYNC_OFF:
    preferred = VK_PRESENT_MODE_IMMEDIATE_KHR;
    break;
  case VK_VSYNC_ADAPTIVE:
    preferred = VK_PRESENT_MODE_MAILBOX_KHR;
    break;
  case VK_VSYNC_ON:
  default:
    preferred = VK_PRESENT_MODE_FIFO_KHR;
    break;
  }

  VkPresentModeKHR chosen = VK_PRESENT_MODE_FIFO_KHR; /* Always supported. */
  for (uint32_t i = 0; i < count; i++) {
    if (modes[i] == preferred) {
      chosen = preferred;
      break;
    }
  }

  mem_arena_restore(mem_cp);

  return chosen;
}

static void
_vk_create_swapchain(MemoryArena* temp, VkVsync vsync, uint32_t w, uint32_t h) {
  ASSERT(w > 0 && h > 0, "Swapchain extent must be non-zero.");

  VkSurfaceCapabilitiesKHR caps;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v->phys_dev, v->surface, &caps);

  VkSurfaceFormatKHR fmt  = _vk_pick_surface_format(temp);
  VkPresentModeKHR   mode = _vk_pick_present_mode(temp, vsync);

  v->sc_format = fmt.format;
  v->sc_extent = (caps.currentExtent.width == UINT32_MAX) ? (VkExtent2D){w, h}
                                                          : caps.currentExtent;

  uint32_t img_count = caps.minImageCount + 1;
  if (caps.maxImageCount > 0 && img_count > caps.maxImageCount)
    img_count = caps.maxImageCount;
  if (img_count > MAX_SWAPCHAIN_IMAGES)
    img_count = MAX_SWAPCHAIN_IMAGES;
  v->sc_min_image_count = img_count;

  VkSwapchainCreateInfoKHR sci = {
      .sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
      .surface          = v->surface,
      .minImageCount    = img_count,
      .imageFormat      = v->sc_format,
      .imageColorSpace  = fmt.colorSpace,
      .imageExtent      = v->sc_extent,
      .imageArrayLayers = 1,
      .imageUsage =
          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
      .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .preTransform     = caps.currentTransform,
      .compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
      .presentMode      = mode,
      .clipped          = VK_TRUE,
  };
  VK_CHECK(vkCreateSwapchainKHR(v->dev, &sci, NULL, &v->swapchain));

  uint32_t sc_count = 0;
  vkGetSwapchainImagesKHR(v->dev, v->swapchain, &sc_count, NULL);
  ASSERT(sc_count <= MAX_SWAPCHAIN_IMAGES,
         "Swapchain image count exceeds MAX_SWAPCHAIN_IMAGES.");

  VkImage sc_images[MAX_SWAPCHAIN_IMAGES];
  vkGetSwapchainImagesKHR(v->dev, v->swapchain, &sc_count, sc_images);
  v->sc_image_count = sc_count;

  VkSemaphoreCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  v->image_avail = mem_arena_alloc_array(v->sc_arena, VkSemaphore, sc_count);
  v->render_done = mem_arena_alloc_array(v->sc_arena, VkSemaphore, sc_count);

  for (uint32_t i = 0; i < sc_count; i++) {
    RendererVkImage img = {
        .vk_image     = sc_images[i],
        .vma_alloc    = VK_NULL_HANDLE,
        .vk_format    = v->sc_format,
        .vk_layout    = VK_IMAGE_LAYOUT_UNDEFINED,
        .vk_extent    = {v->sc_extent.width, v->sc_extent.height, 1},
        .is_swapchain = true,
    };
    v->sc_image_handles[i] = img;

    VkImageViewCreateInfo vi = {
        .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image            = sc_images[i],
        .viewType         = VK_IMAGE_VIEW_TYPE_2D,
        .format           = v->sc_format,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    RendererVkView view = {
        .image_handle = &v->sc_image_handles[i],
    };
    VK_CHECK(vkCreateImageView(v->dev, &vi, NULL, &view.vk_view));
    v->sc_view_handles[i] = view;

    VK_CHECK(vkCreateSemaphore(v->dev, &si, NULL, &v->image_avail[i]));
    VK_CHECK(vkCreateSemaphore(v->dev, &si, NULL, &v->render_done[i]));
  }
}

static void _vk_destroy_swapchain(void) {
  for (uint32_t i = 0; i < v->sc_image_count; i++) {
    vkDestroySemaphore(v->dev, v->image_avail[i], NULL);
    vkDestroySemaphore(v->dev, v->render_done[i], NULL);
    v->image_avail[i] = VK_NULL_HANDLE;
    v->render_done[i] = VK_NULL_HANDLE;

    RendererVkView view = v->sc_view_handles[i];
    vkDestroyImageView(v->dev, view.vk_view, NULL);
  }
  v->sc_image_count = 0;

  vkDestroySwapchainKHR(v->dev, v->swapchain, NULL);
  v->swapchain = VK_NULL_HANDLE;

  mem_arena_clear(v->sc_arena);
}

static void _vk_recreate_swapchain(void) {
  vkDeviceWaitIdle(v->dev);

  // If minimized, idle until window is no longer minimized
  int w, h;
  v->env.get_framebuffer_size_fn(v->env.window, &w, &h);
  while (w <= 0 || h <= 0) {
    v->env.get_framebuffer_size_fn(v->env.window, &w, &h);
  }

  if (v->swapchain != VK_NULL_HANDLE) {
    _vk_destroy_swapchain();
  }
  _vk_create_swapchain(v->arenas.temp, v->vsync, w, h);

  LOG_INF("RECREATING SWAPCHAIN");
}

/* ==============================================================================
 * Per-frame sync + command resources
 * ==============================================================================
 */

static void _vk_create_frame_sync_resources(void) {
  VkFenceCreateInfo fi = {
      .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT,
  };
  VkCommandPoolCreateInfo pi = {
      .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = v->queue_family,
  };

  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    VK_CHECK(vkCreateFence(v->dev, &fi, NULL, &v->frames[i].in_flight));

    VK_CHECK(vkCreateCommandPool(v->dev, &pi, NULL, &v->frames[i].cmd_pool));
    VkCommandBufferAllocateInfo ai = {
        .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool        = v->frames[i].cmd_pool,
        .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VK_CHECK(vkAllocateCommandBuffers(v->dev, &ai, &v->frames[i].cmd));
  }
}

static void _vk_destroy_frame_sync_resources(void) {
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    vkDestroyCommandPool(v->dev, v->frames[i].cmd_pool, NULL);
    vkDestroyFence(v->dev, v->frames[i].in_flight, NULL);
    v->frames[i].cmd_pool  = VK_NULL_HANDLE;
    v->frames[i].cmd       = VK_NULL_HANDLE;
    v->frames[i].in_flight = VK_NULL_HANDLE;
  }
}

static void _vk_create_timeline_semaphore(void) {
  VkSemaphoreTypeCreateInfo type_ci = {
      .sType         = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
      .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
      .initialValue  = 0,
  };
  VkSemaphoreCreateInfo si = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
      .pNext = &type_ci,
  };
  VK_CHECK(vkCreateSemaphore(v->dev, &si, NULL, &v->timeline_sema));
  v->timeline_value = 0;
}

static void _vk_destroy_timeline_semaphore(void) {
  vkDestroySemaphore(v->dev, v->timeline_sema, NULL);
  v->timeline_sema = VK_NULL_HANDLE;
}

/* ==============================================================================
 * Bindless descriptor pool / layout / set
 * ==============================================================================
 */

static void _vk_create_descriptor_resources(uint32_t max_images,
                                            uint32_t max_samplers) {
  VkDescriptorPoolSize pool_sizes[] = {
      {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, max_images},
      {VK_DESCRIPTOR_TYPE_SAMPLER, max_samplers},
  };
  VkDescriptorPoolCreateInfo pool_ci = {
      .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .flags         = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
      .maxSets       = 1,
      .poolSizeCount = 2,
      .pPoolSizes    = pool_sizes,
  };
  VK_CHECK(vkCreateDescriptorPool(v->dev, &pool_ci, NULL, &v->descriptor_pool));

  VkDescriptorSetLayoutBinding bindings[] = {
      {
          .binding         = 0,
          .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
          .descriptorCount = max_images,
          .stageFlags      = VK_SHADER_STAGE_ALL,
      },
      {
          .binding         = 1,
          .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLER,
          .descriptorCount = max_samplers,
          .stageFlags      = VK_SHADER_STAGE_ALL,
      },
  };

  VkDescriptorBindingFlags bindless_flags =
      VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
      VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
  VkDescriptorBindingFlags flags_array[] = {bindless_flags, bindless_flags};

  VkDescriptorSetLayoutBindingFlagsCreateInfo flags_ci = {
      .sType =
          VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
      .bindingCount  = 2,
      .pBindingFlags = flags_array,
  };
  VkDescriptorSetLayoutCreateInfo layout_ci = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .pNext = &flags_ci,
      .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
      .bindingCount = 2,
      .pBindings    = bindings,
  };
  VK_CHECK(
      vkCreateDescriptorSetLayout(v->dev, &layout_ci, NULL, &v->global_layout));

  VkDescriptorSetAllocateInfo set_ai = {
      .sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
      .descriptorPool     = v->descriptor_pool,
      .descriptorSetCount = 1,
      .pSetLayouts        = &v->global_layout,
  };
  VK_CHECK(vkAllocateDescriptorSets(v->dev, &set_ai, &v->global_set));
}

static void _vk_destroy_descriptor_resources(void) {
  vkDestroyDescriptorSetLayout(v->dev, v->global_layout, NULL);
  vkDestroyDescriptorPool(v->dev, v->descriptor_pool, NULL);
  v->global_layout   = VK_NULL_HANDLE;
  v->global_set      = VK_NULL_HANDLE;
  v->descriptor_pool = VK_NULL_HANDLE;
}

static void _vk_create_bump_allocators(uint32_t bump_size) {
  for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
    VkBufferCreateInfo bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size  = bump_size,
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
    };
    VmaAllocationCreateInfo aci = {
        .usage = VMA_MEMORY_USAGE_CPU_TO_GPU,
        .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
    };
    VmaAllocationInfo alloc_info;
    VK_CHECK(vmaCreateBuffer(v->vma, &bci, &aci, &v->frames[i].bump_buf,
                             &v->frames[i].bump_alloc, &alloc_info));
    v->frames[i].bump_cpu_ptr = alloc_info.pMappedData;

    VkBufferDeviceAddressInfo bda = {
        .sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = v->frames[i].bump_buf};
    v->frames[i].bump_gpu_addr = vkGetBufferDeviceAddress(v->dev, &bda);
    v->frames[i].bump_offset   = 0;
  }

  v->bump_size = bump_size;
}

static void _vk_destroy_bump_allocators(void) {
  for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
    vmaDestroyBuffer(v->vma, v->frames[i].bump_buf, v->frames[i].bump_alloc);
    v->frames[i].bump_buf      = VK_NULL_HANDLE;
    v->frames[i].bump_alloc    = VK_NULL_HANDLE;
    v->frames[i].bump_cpu_ptr  = NULL;
    v->frames[i].bump_gpu_addr = 0;
  }
}

void vk_init(const VkInitInfo* info, Vulkan* _v) {
  v = _v;

  v->env    = info->env;
  v->arenas = info->arenas;
  v->vsync  = info->vsync;

  v->vk_arena = mem_arena_create(MB(32));
  v->sc_arena = mem_arena_create(MB(32));

  bindless_slots_init(&v->view_slots, v->vk_arena, info->limits.max_images);
  bindless_slots_init(&v->sampler_slots, v->vk_arena,
                      info->limits.max_samplers);

  /* Instance + surface */
  _vk_create_instance(info->arenas.temp, &info->env);
  _vk_create_surface(&info->env);

  /* Device */
  _vk_select_physical_device(info->arenas.temp, &info->env);
  _vk_create_logical_device(info->arenas.temp);
  _vk_create_vma();

  /* Bindless descriptors: sizes must match the bindless slot allocator
   * capacities set up above (view_slots / sampler_slots). */
  VkResourceLimits limits = info->limits;
  limits.max_images       = limits.max_images > 0 ? limits.max_images : 4096;
  limits.max_samplers     = limits.max_samplers > 0 ? limits.max_samplers : 128;
  _vk_create_descriptor_resources(limits.max_images, limits.max_samplers);

  _vk_create_bump_allocators(info->limits.frame_bump_size);

  /* Presentation */

  int w, h;
  v->env.get_framebuffer_size_fn(v->env.window, &w, &h);
  while (w <= 0 || h <= 0) {
    v->env.get_framebuffer_size_fn(v->env.window, &w, &h);
  }
  _vk_create_swapchain(info->arenas.temp, info->vsync, (uint32_t)w,
                       (uint32_t)h);
  _vk_create_frame_sync_resources();
  _vk_create_timeline_semaphore();

  /* Default resources */
  // uint32_t            magenta          = 0xFFFF00FF;
  uint32_t            white            = 0xFFFFFFFF;
  RendererVkImageInfo default_img_info = {
      .data   = &white,
      .size   = sizeof(white),
      .width  = 1,
      .height = 1,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
  };
  vk_create_image(&default_img_info, &v->default_image);

  RendererVkSamplerInfo default_sampler_info = {
      .min_filter  = VK_FILTER_NEAREST,
      .mag_filter  = VK_FILTER_NEAREST,
      .mipmap_mode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
      // .address_mode   = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .address_mode   = VK_SAMPLER_ADDRESS_MODE_REPEAT,
      .compare_op     = VK_COMPARE_OP_NEVER,
      .compare_enable = false,
  };

  // RendererVkSamplerInfo default_sampler_info = {
  //     .min_filter     = VK_FILTER_LINEAR,
  //     .mag_filter     = VK_FILTER_LINEAR,
  //     .mipmap_mode    = VK_SAMPLER_MIPMAP_MODE_LINEAR,
  //     .address_mode   = VK_SAMPLER_ADDRESS_MODE_REPEAT,
  //     .compare_op     = VK_COMPARE_OP_NEVER,
  //     .compare_enable = false,
  // };
  vk_create_sampler(&default_sampler_info, &v->default_sampler);

  RendererVkViewInfo default_view_info = {.img = &v->default_image};
  vk_create_view(&default_view_info, &v->default_view);
}

void vk_shut() {
  if (!v)
    return;
  vkDeviceWaitIdle(v->dev);

  vk_destroy_image(&v->default_image);
  vk_destroy_view(&v->default_view);
  vk_destroy_sampler(&v->default_sampler);

  _vk_destroy_descriptor_resources();
  _vk_destroy_timeline_semaphore();
  _vk_destroy_frame_sync_resources();
  _vk_destroy_swapchain();
  _vk_destroy_bump_allocators();
  _vk_destroy_vma();
  _vk_destroy_logical_device();
  _vk_destroy_surface();
  _vk_destroy_instance();

  v = NULL;
}

void vk_set_context(Vulkan* _v) {
  v = _v;
}

/* --- API Implementations --- */

VkBumpAlloc vk_bump_alloc(uint32_t size, uint32_t align) {
  VkFrame* f   = &v->frames[v->frame_idx];
  uint32_t off = (f->bump_offset + align - 1) & ~(align - 1);

  ASSERT(off + size <= v->bump_size, "Bump allocator exhausted.");

  f->bump_offset = off + size;
  VkBumpAlloc alloc =
      (VkBumpAlloc){(uint8_t*)f->bump_cpu_ptr + off, f->bump_gpu_addr + off};

  ASSERT(alloc.gpu_addr, "vk_bump_alloc: alloc.gpu_addr is null");

  return alloc;
}

void vk_bump_reset(void) {
  v->frames[v->frame_idx].bump_offset = 0;
}

void vk_create_buffer(const RendererVkBufferInfo* info, RendererVkBuffer* out) {
  ASSERT(info->size > 0, "TRIED TO CREATE BUFFER WITH SIZE <= 0");
  if (info->size <= 0)
    return;

  out->size = info->size;

  if (info->type == ENGINE_VK_BUFFER_DYNAMIC) {
    // Host-visible, mapped for the buffer's entire lifetime — no staging,
    // no per-update command buffer. Trades a little bandwidth on non-ReBAR
    // discrete GPUs for zero per-frame submission cost, which is the right
    // trade for small, frequently-rewritten data like glyph instances.
    VkBufferCreateInfo bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size  = info->size,
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | info->flags,
    };
    VmaAllocationCreateInfo aci = {
        .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                 VMA_ALLOCATION_CREATE_MAPPED_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO,
    };
    VmaAllocationInfo alloc_info;
    VK_CHECK(vmaCreateBuffer(v->vma, &bci, &aci, &out->vk_buf, &out->vma_alloc,
                             &alloc_info));
    out->mapped = alloc_info.pMappedData;

    VkBufferDeviceAddressInfo bda = {
        .sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = out->vk_buf,
    };
    out->vk_addr = vkGetBufferDeviceAddress(v->dev, &bda);

    if (info->data)
      memcpy(out->mapped, info->data, info->size);
    return;
  }

  // STATIC path:
  out->mapped            = NULL;
  VkBufferCreateInfo bci = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size  = info->size,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_DST_BIT |
               VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | info->flags,
  };
  VmaAllocationCreateInfo aci = {.usage = VMA_MEMORY_USAGE_GPU_ONLY};
  VK_CHECK(
      vmaCreateBuffer(v->vma, &bci, &aci, &out->vk_buf, &out->vma_alloc, NULL));

  VkBufferDeviceAddressInfo bda = {
      .sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
      .buffer = out->vk_buf,
  };
  out->vk_addr = vkGetBufferDeviceAddress(v->dev, &bda);

  if (info->data) {
    VkBufferCreateInfo stg_bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size  = info->size,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
    };
    VmaAllocationCreateInfo stg_aci = {
        .usage = VMA_MEMORY_USAGE_CPU_ONLY,
        .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
    };
    VkBuffer          stg_buf;
    VmaAllocation     stg_alloc;
    VmaAllocationInfo stg_info;
    VK_CHECK(vmaCreateBuffer(v->vma, &stg_bci, &stg_aci, &stg_buf, &stg_alloc,
                             &stg_info));
    memcpy(stg_info.pMappedData, info->data, info->size);
    VkCommandBuffer cb = _vk_begin_once();
    VkBufferCopy    cp = {0, 0, info->size};
    vkCmdCopyBuffer(cb, stg_buf, out->vk_buf, 1, &cp);
    _vk_end_once(cb);
    vmaDestroyBuffer(v->vma, stg_buf, stg_alloc);
  }
}

// void vk_create_buffer(const RendererVkBufferInfo* info, RendererVkBuffer*
// out) {
//   ASSERT(info->size > 0, "TRIED TO CREATE BUFFER WITH SIZE <= 0");
//   if (info->size <= 0) {
//     return;
//   }
//
//   VkBufferCreateInfo bci = {
//       .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
//       .size  = info->size,
//       .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT |
//                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
//                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
//   };
//   VmaAllocationCreateInfo aci = {
//       .usage = VMA_MEMORY_USAGE_GPU_ONLY,
//   };
//   VK_CHECK(
//       vmaCreateBuffer(v->vma, &bci, &aci, &out->vk_buf, &out->vma_alloc,
//       NULL));
//
//   VkBufferDeviceAddressInfo bda = {
//       .sType  = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
//       .buffer = out->vk_buf,
//   };
//   out->vk_addr = vkGetBufferDeviceAddress(v->dev, &bda);
//
//   if (info->data) {
//     VkBufferCreateInfo stg_bci = {
//         .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
//         .size  = info->size,
//         .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
//     };
//     VmaAllocationCreateInfo stg_aci = {
//         .usage = VMA_MEMORY_USAGE_CPU_ONLY,
//         .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
//     };
//     VkBuffer          stg_buf;
//     VmaAllocation     stg_alloc;
//     VmaAllocationInfo stg_info;
//     VK_CHECK(vmaCreateBuffer(v->vma, &stg_bci, &stg_aci, &stg_buf,
//     &stg_alloc,
//                              &stg_info));
//     memcpy(stg_info.pMappedData, info->data, info->size);
//
//     VkCommandBuffer cb = _vk_begin_once();
//     VkBufferCopy    cp = {0, 0, info->size};
//     vkCmdCopyBuffer(cb, stg_buf, out->vk_buf, 1, &cp);
//     _vk_end_once(cb);
//     vmaDestroyBuffer(v->vma, stg_buf, stg_alloc);
//   }
// }

void vk_destroy_buffer(RendererVkBuffer* buffer) {
  vkDeviceWaitIdle(v->dev);
  vmaDestroyBuffer(v->vma, buffer->vk_buf, buffer->vma_alloc);
}

// Writes `size` bytes into `buffer` at `offset`, no allocation, no command
// buffer, no GPU sync. Only valid on ENGINE_VK_BUFFER_DYNAMIC buffers.
void vk_update_buffer(RendererVkBuffer* buffer,
                      const void*       data,
                      size_t            size,
                      size_t            offset) {
  ASSERT(buffer->mapped != NULL,
         "vk_update_buffer called on a STATIC (unmapped) buffer");
  ASSERT(offset + size <= buffer->size,
         "vk_update_buffer write exceeds buffer size");
  if (!buffer->mapped || offset + size > buffer->size)
    return;

  memcpy((uint8_t*)buffer->mapped + offset, data, size);
}

void vk_create_image(const RendererVkImageInfo* info, RendererVkImage* out) {
  VkImageCreateInfo ici = {
      .sType       = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType   = VK_IMAGE_TYPE_2D,
      .format      = info->format,
      .extent      = {info->width, info->height, 1},
      .mipLevels   = 1,
      .arrayLayers = 1,
      .samples     = VK_SAMPLE_COUNT_1_BIT,
      .tiling      = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
  };
  VmaAllocationCreateInfo aci = {
      .usage = VMA_MEMORY_USAGE_GPU_ONLY,
  };
  VK_CHECK(vmaCreateImage(v->vma, &ici, &aci, &out->vk_image, &out->vma_alloc,
                          NULL));

  out->vk_format    = info->format;
  out->vk_extent    = ici.extent;
  out->is_swapchain = false;

  if (info->data) {
    VkBufferCreateInfo stg_bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size  = info->size,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
    };
    VmaAllocationCreateInfo stg_aci = {
        .usage = VMA_MEMORY_USAGE_CPU_ONLY,
        .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
    };
    VkBuffer          stg_buf;
    VmaAllocation     stg_alloc;
    VmaAllocationInfo stg_info;
    VK_CHECK(vmaCreateBuffer(v->vma, &stg_bci, &stg_aci, &stg_buf, &stg_alloc,
                             &stg_info));
    memcpy(stg_info.pMappedData, info->data, info->size);

    VkCommandBuffer cb = _vk_begin_once();

    VkImageMemoryBarrier2 to_transfer = {
        .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask     = VK_PIPELINE_STAGE_2_NONE,
        .srcAccessMask    = 0,
        .dstStageMask     = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
        .dstAccessMask    = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .image            = out->vk_image,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkDependencyInfo dep1 = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                             .imageMemoryBarrierCount = 1,
                             .pImageMemoryBarriers    = &to_transfer};
    vkCmdPipelineBarrier2(cb, &dep1);

    VkBufferImageCopy region = {
        .bufferOffset      = 0,
        .bufferRowLength   = 0,
        .bufferImageHeight = 0,
        .imageSubresource  = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageOffset       = {0, 0, 0},
        .imageExtent       = {info->width, info->height, 1}};
    vkCmdCopyBufferToImage(cb, stg_buf, out->vk_image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    VkImageMemoryBarrier2 to_shader = {
        .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask     = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
        .srcAccessMask    = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        .dstAccessMask    = VK_ACCESS_2_SHADER_READ_BIT,
        .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .image            = out->vk_image,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkDependencyInfo dep2 = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                             .imageMemoryBarrierCount = 1,
                             .pImageMemoryBarriers    = &to_shader};
    vkCmdPipelineBarrier2(cb, &dep2);

    _vk_end_once(cb);
    vmaDestroyBuffer(v->vma, stg_buf, stg_alloc);

    out->vk_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  } else {
    out->vk_layout = VK_IMAGE_LAYOUT_UNDEFINED;
  }
}

void vk_destroy_image(RendererVkImage* image) {
  vkDeviceWaitIdle(v->dev);
  if (!image->is_swapchain)
    vmaDestroyImage(v->vma, image->vk_image, image->vma_alloc);
}

void vk_create_depth_image(const RendererVkImageInfo* info,
                           RendererVkImage*           out) {
  VkImageCreateInfo ici = {
      .sType       = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType   = VK_IMAGE_TYPE_2D,
      .format      = info->format,
      .extent      = {info->width, info->height, 1},
      .mipLevels   = 1,
      .arrayLayers = 1,
      .samples     = VK_SAMPLE_COUNT_1_BIT,
      .tiling      = VK_IMAGE_TILING_OPTIMAL,
      .usage       = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                     VK_IMAGE_USAGE_SAMPLED_BIT,
  };
  VmaAllocationCreateInfo aci = {
      .usage = VMA_MEMORY_USAGE_GPU_ONLY,
  };
  VK_CHECK(vmaCreateImage(v->vma, &ici, &aci, &out->vk_image, &out->vma_alloc,
                          NULL));

  out->vk_format    = VK_FORMAT_D32_SFLOAT;
  out->vk_extent    = ici.extent;
  out->is_swapchain = false;
  out->vk_layout    = VK_IMAGE_LAYOUT_UNDEFINED;
}

void vk_destroy_depth_image(RendererVkImage* image) {
  if (image->vk_image == VK_NULL_HANDLE) {
    return;
  }

  vkDeviceWaitIdle(v->dev);
  if (!image->is_swapchain)
    vmaDestroyImage(v->vma, image->vk_image, image->vma_alloc);
}

void vk_create_view(const RendererVkViewInfo* info, RendererVkView* out) {
  VkImageViewCreateInfo vi = {
      .sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image    = info->img->vk_image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format   = info->format ? info->format : info->img->vk_format,
      .subresourceRange =
          {
              VK_IMAGE_ASPECT_COLOR_BIT,
              .baseMipLevel   = 0,
              .levelCount     = 1,
              .baseArrayLayer = 0,
              .layerCount     = 1,
          },
  };
  VK_CHECK(vkCreateImageView(v->dev, &vi, NULL, &out->vk_view));

  out->image_handle   = info->img;
  out->bindless_index = bindless_alloc(&v->view_slots);

  /* Bindless Update */
  VkDescriptorImageInfo d_info = {
      .imageView   = out->vk_view,
      .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
  };
  VkWriteDescriptorSet write = {
      .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
      .dstSet          = v->global_set,
      .dstBinding      = 0,
      .dstArrayElement = out->bindless_index,
      .descriptorCount = 1,
      .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
      .pImageInfo      = &d_info,
  };
  vkUpdateDescriptorSets(v->dev, 1, &write, 0, NULL);
}

void vk_destroy_view(RendererVkView* view) {
  if (view->vk_view == VK_NULL_HANDLE) {
    return;
  }

  vkDeviceWaitIdle(v->dev);

  vkDestroyImageView(v->dev, view->vk_view, NULL);
  bindless_free(&v->view_slots, view->bindless_index);

  view->vk_view        = VK_NULL_HANDLE;
  view->bindless_index = 0;
  view->image_handle   = VK_NULL_HANDLE;

  // // Stomp the now-free slot with the default/dummy view so any stale
  // // shader-side index reads something obviously-wrong instead of
  // // undefined/freed memory.
  // VkDescriptorImageInfo d_info = {
  //     .imageView   = v->default_view.vk_view,
  //     .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
  // };
  // VkWriteDescriptorSet write = {
  //     .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
  //     .dstSet          = v->global_set,
  //     .dstBinding      = 0,
  //     .dstArrayElement = view->bindless_index,
  //     .descriptorCount = 1,
  //     .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
  //     .pImageInfo      = &d_info,
  // };
  // vkUpdateDescriptorSets(v->dev, 1, &write, 0, NULL);
}

void vk_create_depth_view(const RendererVkViewInfo* info, RendererVkView* out) {
  VkImageViewCreateInfo vi = {
      .sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image    = info->img->vk_image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format   = info->format ? info->format : info->img->vk_format,
      .subresourceRange =
          {
              VK_IMAGE_ASPECT_DEPTH_BIT,
              .baseMipLevel   = 0,
              .levelCount     = 1,
              .baseArrayLayer = 0,
              .layerCount     = 1,
          },
  };
  VK_CHECK(vkCreateImageView(v->dev, &vi, NULL, &out->vk_view));
  out->image_handle   = info->img;
  out->bindless_index = 0;
}

void vk_destroy_depth_view(RendererVkView* view) {
  if (view->vk_view == VK_NULL_HANDLE) {
    return;
  }
  vkDeviceWaitIdle(v->dev);
  vkDestroyImageView(v->dev, view->vk_view, NULL);

  view->vk_view        = VK_NULL_HANDLE;
  view->bindless_index = 0;
  view->image_handle   = VK_NULL_HANDLE;
}

RendererVkView vk_get_swapchain_view(void) {
  return v->sc_view_handles[v->sc_img_idx];
}

VkExtent2D vk_get_swapchain_extent(void) {
  return v->sc_extent;
}

void vk_create_sampler(const RendererVkSamplerInfo* info,
                       RendererVkSampler*           out) {
  VkSamplerCreateInfo si = {
      .sType         = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter     = info->mag_filter,
      .minFilter     = info->min_filter,
      .mipmapMode    = info->mipmap_mode,
      .addressModeU  = info->address_mode,
      .addressModeV  = info->address_mode,
      .addressModeW  = info->address_mode,
      .compareEnable = info->compare_enable ? VK_TRUE : VK_FALSE,
      .compareOp     = info->compare_op,
  };
  VK_CHECK(vkCreateSampler(v->dev, &si, NULL, &out->vk_sampler));

  out->bindless_index = bindless_alloc(&v->sampler_slots);

  VkDescriptorImageInfo d_info = {.sampler = out->vk_sampler};
  VkWriteDescriptorSet  write  = {
      .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
      .dstSet          = v->global_set,
      .dstBinding      = 1,
      .dstArrayElement = out->bindless_index,
      .descriptorCount = 1,
      .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLER,
      .pImageInfo      = &d_info,
  };
  vkUpdateDescriptorSets(v->dev, 1, &write, 0, NULL);
}

void vk_destroy_sampler(RendererVkSampler* sampler) {
  vkDeviceWaitIdle(v->dev);
  vkDestroySampler(v->dev, sampler->vk_sampler, NULL);
  bindless_free(&v->sampler_slots, sampler->bindless_index);
}

uint32_t vk_get_sampler_index(const RendererVkSampler* sampler) {
  return sampler->bindless_index;
}

uint32_t vk_get_default_view_index(void) {
  return v->default_view.bindless_index;
}

RendererVkSampler vk_get_default_sampler(void) {
  return v->default_sampler;
}

uint32_t vk_get_default_sampler_index(void) {
  return v->default_sampler.bindless_index;
}

uint32_t vk_get_view_slot_count(void) {
  return v->view_slots.capacity - v->view_slots.free_count;
}

uint32_t vk_get_sampler_slot_count(void) {
  return v->sampler_slots.capacity - v->sampler_slots.free_count;
}

static VkShaderModule _create_shader_module(const uint32_t* spirv,
                                            size_t          size) {
  VkShaderModuleCreateInfo ci = {
      .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = size,
      .pCode    = spirv};
  VkShaderModule mod;
  VK_CHECK(vkCreateShaderModule(v->dev, &ci, NULL, &mod));
  return mod;
}

void vk_create_shader(const RendererVkShaderInfo* info, RendererVkShader* out) {
  memset(out, 0, sizeof(*out));

  if (info->cs_spirv) {
    out->cs         = _create_shader_module(info->cs_spirv, info->cs_size);
    out->is_compute = true;
  } else if (info->fs_spirv && info->vs_spirv) {
    out->vs        = _create_shader_module(info->vs_spirv, info->vs_size);
    out->fs        = _create_shader_module(info->fs_spirv, info->fs_size);
    out->stages[0] = (VkPipelineShaderStageCreateInfo){
        .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage  = VK_SHADER_STAGE_VERTEX_BIT,
        .module = out->vs,
        .pName  = "main"};
    out->stages[1] = (VkPipelineShaderStageCreateInfo){
        .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage  = VK_SHADER_STAGE_FRAGMENT_BIT,
        .module = out->fs,
        .pName  = "main"};
    out->stage_count = 2;
  } else {
    LOG_WAR("INVALID SHADER CREATE INFO");
  }
  out->push_constant_size = info->push_constant_size;
}

void vk_destroy_shader(RendererVkShader* shader) {
  vkDeviceWaitIdle(v->dev);
  if (shader->vs)
    vkDestroyShaderModule(v->dev, shader->vs, NULL);
  if (shader->fs)
    vkDestroyShaderModule(v->dev, shader->fs, NULL);
  if (shader->cs)
    vkDestroyShaderModule(v->dev, shader->cs, NULL);
}

void vk_create_pipeline(const RendererVkPipelineInfo* info,
                        RendererVkPipeline*           out) {

  memset(out, 0, sizeof(*out));
  RendererVkPipeline*     p  = out;
  const RendererVkShader* sh = info->shader;

  ASSERT(sh, "SHADER WAS NULL WHEN CREATING PIPELINE");

  bool has_pushconstants = sh->push_constant_size > 0;

  VkPushConstantRange        pc  = {.stageFlags = VK_SHADER_STAGE_ALL,
                                    .offset     = 0,
                                    .size       = sh->push_constant_size};
  VkPipelineLayoutCreateInfo pli = {
      .sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .flags                  = 0,
      .setLayoutCount         = 1,
      .pSetLayouts            = &v->global_layout,
      .pushConstantRangeCount = (uint32_t)(has_pushconstants ? 1 : 0),
      .pPushConstantRanges    = has_pushconstants ? &pc : NULL};

  VK_CHECK(vkCreatePipelineLayout(v->dev, &pli, NULL, &p->vk_layout));

  if (sh->is_compute) {
    VkComputePipelineCreateInfo cpi = {
        .sType  = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage  = {.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                   .stage  = VK_SHADER_STAGE_COMPUTE_BIT,
                   .module = sh->cs,
                   .pName  = "main"},
        .layout = p->vk_layout};
    VK_CHECK(vkCreateComputePipelines(v->dev, VK_NULL_HANDLE, 1, &cpi, NULL,
                                      &p->vk_pipeline));
    p->is_compute = true;
  } else {
    VkPipelineVertexInputStateCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = info->topology};
    VkPipelineViewportStateCreateInfo vp = {
        .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount  = 1};
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode    = info->cull_mode,
        .frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth   = 1.0f};
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineDepthStencilStateCreateInfo ds = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable  = info->depth_test,
        .depthWriteEnable = info->depth_write,
        .depthCompareOp   = info->depth_compare};
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = info->num_color_formats,
        .pAttachments    = &info->blend};
    VkDynamicState                   dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                                     VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn          = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates    = dyn_states};
    VkPipelineRenderingCreateInfo ri = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount    = info->num_color_formats,
        .pColorAttachmentFormats = info->color_formats,
        .depthAttachmentFormat   = info->depth_format};

    VkGraphicsPipelineCreateInfo gpi = {
        .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext               = &ri,
        .stageCount          = sh->stage_count,
        .pStages             = sh->stages,
        .pVertexInputState   = &vi,
        .pInputAssemblyState = &ia,
        .pViewportState      = &vp,
        .pRasterizationState = &rs,
        .pMultisampleState   = &ms,
        .pDepthStencilState  = &ds,
        .pColorBlendState    = &cb,
        .pDynamicState       = &dyn,
        .layout              = p->vk_layout};
    VK_CHECK(vkCreateGraphicsPipelines(v->dev, VK_NULL_HANDLE, 1, &gpi, NULL,
                                       &p->vk_pipeline));
  }
}

void vk_destroy_pipeline(RendererVkPipeline* pipeline) {
  vkDeviceWaitIdle(v->dev);
  vkDestroyPipelineLayout(v->dev, pipeline->vk_layout, NULL);
  vkDestroyPipeline(v->dev, pipeline->vk_pipeline, NULL);
}

void vk_create_line_pipeline(const RendererVkPipelineInfo* info,
                             RendererVkPipeline*           out) {
  memset(out, 0, sizeof(*out));
  RendererVkPipeline*     p  = out;
  const RendererVkShader* sh = info->shader;

  ASSERT(sh, "SHADER WAS NULL WHEN CREATING PIPELINE");

  bool has_pushconstants = sh->push_constant_size > 0;

  VkPushConstantRange        pc  = {.stageFlags = VK_SHADER_STAGE_ALL,
                                    .offset     = 0,
                                    .size       = sh->push_constant_size};
  VkPipelineLayoutCreateInfo pli = {
      .sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .flags                  = 0,
      .setLayoutCount         = 1,
      .pSetLayouts            = &v->global_layout,
      .pushConstantRangeCount = (uint32_t)(has_pushconstants ? 1 : 0),
      .pPushConstantRanges    = has_pushconstants ? &pc : NULL};

  VK_CHECK(vkCreatePipelineLayout(v->dev, &pli, NULL, &p->vk_layout));

  VkPipelineVertexInputStateCreateInfo vi = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia = {
      .sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
  };
  VkPipelineViewportStateCreateInfo vp = {
      .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1,
      .scissorCount  = 1};

  VkPipelineRasterizationLineStateCreateInfoEXT line_state = {
      .sType =
          VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_LINE_STATE_CREATE_INFO_EXT,
      .lineRasterizationMode = v->supports_bresenham_lines
                                   ? VK_LINE_RASTERIZATION_MODE_BRESENHAM_EXT
                                   : VK_LINE_RASTERIZATION_MODE_DEFAULT_EXT,
      .stippledLineEnable    = VK_FALSE,
  };

  VkPipelineRasterizationStateCreateInfo rs = {
      .sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .pNext       = &line_state,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode    = info->cull_mode,
      .frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE,
      .lineWidth   = 1.0f,
  };

  VkPipelineMultisampleStateCreateInfo ms = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
  VkPipelineDepthStencilStateCreateInfo ds = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable  = info->depth_test,
      .depthWriteEnable = info->depth_write,
      .depthCompareOp   = info->depth_compare};
  VkPipelineColorBlendStateCreateInfo cb = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = info->num_color_formats,
      .pAttachments    = &info->blend};
  VkDynamicState                   dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                                   VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn          = {
      .sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2,
      .pDynamicStates    = dyn_states};
  VkPipelineRenderingCreateInfo ri = {
      .sType                = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = info->num_color_formats,
      .pColorAttachmentFormats = info->color_formats,
      .depthAttachmentFormat   = info->depth_format};

  VkGraphicsPipelineCreateInfo gpi = {
      .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext               = &ri,
      .stageCount          = sh->stage_count,
      .pStages             = sh->stages,
      .pVertexInputState   = &vi,
      .pInputAssemblyState = &ia,
      .pViewportState      = &vp,
      .pRasterizationState = &rs,
      .pMultisampleState   = &ms,
      .pDepthStencilState  = &ds,
      .pColorBlendState    = &cb,
      .pDynamicState       = &dyn,
      .layout              = p->vk_layout};
  VK_CHECK(vkCreateGraphicsPipelines(v->dev, VK_NULL_HANDLE, 1, &gpi, NULL,
                                     &p->vk_pipeline));
}

void vk_destroy_line_pipeline(RendererVkPipeline* pipeline) {
  vkDeviceWaitIdle(v->dev);
  vkDestroyPipelineLayout(v->dev, pipeline->vk_layout, NULL);
  vkDestroyPipeline(v->dev, pipeline->vk_pipeline, NULL);
}

/* --- Rendering Commands --- */
void vk_begin_frame(void) {
  VkFrame* f = &v->frames[v->frame_idx];
  vkWaitForFences(v->dev, 1, &f->in_flight, VK_TRUE, UINT64_MAX);
  vkResetFences(v->dev, 1, &f->in_flight);

  vk_bump_reset();

  if (v->swapchain == VK_NULL_HANDLE) {
    _vk_recreate_swapchain();
  }

  VkResult result = vkAcquireNextImageKHR(v->dev, v->swapchain, UINT64_MAX,
                                          v->image_avail[v->frame_idx],
                                          VK_NULL_HANDLE, &v->sc_img_idx);
  if (result == VK_ERROR_OUT_OF_DATE_KHR) {
    // Completely out of date, cannot render this frame; recreate immediately.
    _vk_recreate_swapchain();
    v->skip_frame = true;
    return;
  } else if (result == VK_SUBOPTIMAL_KHR) {
    // SUBOPTIMAL means the image WAS successfully acquired.
    // We MUST let it render and present, then recreate afterwards.
    v->recreate_swapchain = true;
  } else if (result != VK_SUCCESS) {
    // Handle true acquisition failure...
    ERROR_FAIL("FAILED TO ACQUIRE SWAPCHAIN IMAGE");
  }

  if (result == VK_ERROR_OUT_OF_DATE_KHR) {
    v->skip_frame = true;
    _vk_recreate_swapchain();
  } else {
    vkResetCommandBuffer(f->cmd, 0);
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(f->cmd, &bi);
  }

  // // If result == VK_SUBOPTIMAL_KHR, we can render the frame and recreate the
  // // swapchain after, otherwise we must skip the frame and recreate
  // immediately if (result == VK_ERROR_OUT_OF_DATE_KHR) {
  //   v->skip_frame = true;
  //   _vk_recreate_swapchain();
  // } else {
  //   vkResetCommandBuffer(f->cmd, 0);
  //   VkCommandBufferBeginInfo bi = {
  //       .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
  //       .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  //   vkBeginCommandBuffer(f->cmd, &bi);
  // }

  // if (result != VK_SUCCESS) {
  //   v->skip_frame = true;
  //   _vk_recreate_swapchain();
  // } else {
  //   vkResetCommandBuffer(f->cmd, 0);
  //   VkCommandBufferBeginInfo bi = {
  //       .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
  //       .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  //   vkBeginCommandBuffer(f->cmd, &bi);
  // }
}

void vk_end_frame(void) {
  if (v->skip_frame) {
    v->skip_frame = false;
    return;
  }

  VkFrame* f = &v->frames[v->frame_idx];

  VkCommandBuffer cb = f->cmd;

  RendererVkImage* sc_img = &v->sc_image_handles[v->sc_img_idx];
  if (sc_img->vk_layout != VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) {
    VkImageMemoryBarrier2 to_present = {
        .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_2_NONE,
        .dstAccessMask    = 0,
        .oldLayout        = sc_img->vk_layout,
        .newLayout        = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .image            = sc_img->vk_image,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkDependencyInfo dep = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                            .imageMemoryBarrierCount = 1,
                            .pImageMemoryBarriers    = &to_present};
    vkCmdPipelineBarrier2(cb, &dep);
    sc_img->vk_layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
  }

  vkEndCommandBuffer(f->cmd);

  VkPipelineStageFlags wait_stage =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo si = {
      .sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO,
      .waitSemaphoreCount   = 1,
      .pWaitSemaphores      = &v->image_avail[v->frame_idx],
      .pWaitDstStageMask    = &wait_stage,
      .commandBufferCount   = 1,
      .pCommandBuffers      = &f->cmd,
      .signalSemaphoreCount = 1,
      .pSignalSemaphores    = &v->render_done[v->sc_img_idx],
  };
  VK_CHECK(vkQueueSubmit(v->queue, 1, &si, f->in_flight));

  VkPresentInfoKHR pi = {
      .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores    = &v->render_done[v->sc_img_idx],
      .swapchainCount     = 1,
      .pSwapchains        = &v->swapchain,
      .pImageIndices      = &v->sc_img_idx,
  };
  VkResult present_result = vkQueuePresentKHR(v->queue, &pi);
  (void)present_result;

  // At the end of your frame loop, post-presentation:
  if (v->recreate_swapchain) {
    vkDeviceWaitIdle(
        v->dev); // Ensure queue is completely done using old sync primitives
    _vk_recreate_swapchain();
    v->recreate_swapchain = false;
  }

  // if (present_result == VK_ERROR_OUT_OF_DATE_KHR ||
  //     present_result == VK_SUBOPTIMAL_KHR) {
  //   _vk_recreate_swapchain();
  // } else {
  //   VK_CHECK(present_result);
  // }

  v->frame_idx = (v->frame_idx + 1) % FRAMES_IN_FLIGHT;

#if DEBUG
  VkResult r = vkQueueWaitIdle(v->queue); // or a fence with a timeout
  if (r == VK_ERROR_DEVICE_LOST) {
    LOG_ERR("DEVICE LOST AFTER DRAW");
  }
#endif
}

uint32_t vk_get_frame_idx(void) {
  return v->frame_idx;
}

void vk_begin_render(const RendererVkRenderInfo* info) {
  if (v->skip_frame) {
    return;
  }

  VkCommandBuffer cb = v->frames[v->frame_idx].cmd;

  VkImageMemoryBarrier2     barriers[9];
  uint32_t                  num_barriers = 0;
  VkRenderingAttachmentInfo color_attachments[8];

  v->current_num_colors = info->num_colors;
  v->has_depth          = info->has_depth;

  for (uint32_t i = 0; i < info->num_colors; i++) {
    const RendererVkView* view = info->colors[i].view;
    RendererVkImage*      img  = view->image_handle;

    v->current_color_images[i] = img;

    if (img->vk_layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
      barriers[num_barriers++] = (VkImageMemoryBarrier2){
          .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
          .srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                              VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
          .srcAccessMask    = VK_ACCESS_2_MEMORY_WRITE_BIT |
                              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
          .dstStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
          .dstAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                              VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT,
          .oldLayout        = img->vk_layout,
          .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          .image            = img->vk_image,
          .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
      img->vk_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    color_attachments[i] = (VkRenderingAttachmentInfo){
        .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView   = view->vk_view,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp      = info->colors[i].load_op,
        .storeOp     = info->colors[i].store_op,
        .clearValue  = {.color = info->colors[i].clear_color}};
  }
  VkRenderingAttachmentInfo depth_attachment = {};
  if (info->has_depth) {
    const RendererVkView* view = info->depth.view;
    RendererVkImage*      img  = view->image_handle;

    v->current_depth_image = img;

    if (img->vk_layout != VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL) {
      barriers[num_barriers++] = (VkImageMemoryBarrier2){
          .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
          .srcStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
          .srcAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
          .dstStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
          .dstAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
          .oldLayout        = img->vk_layout,
          .newLayout        = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
          .image            = img->vk_image,
          .subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
      img->vk_layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    }

    depth_attachment = (VkRenderingAttachmentInfo){
        .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView   = view->vk_view,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .loadOp      = info->depth.load_op,
        .storeOp     = info->depth.store_op,
        .clearValue  = {.depthStencil = info->depth.clear_value}};
  }

  if (num_barriers > 0) {
    VkDependencyInfo dep = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                            .imageMemoryBarrierCount = num_barriers,
                            .pImageMemoryBarriers    = barriers};
    vkCmdPipelineBarrier2(cb, &dep);
  }

  VkRenderingInfo ri = {
      .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
      .renderArea           = {{0, 0}, {info->width, info->height}},
      .layerCount           = 1,
      .colorAttachmentCount = info->num_colors,
      .pColorAttachments    = color_attachments,
      .pDepthAttachment     = info->has_depth ? &depth_attachment : NULL,
  };
  vkCmdBeginRendering(cb, &ri);

  VkViewport vp = {(float)info->pos_x,
                   (float)info->pos_y,
                   (float)info->width,
                   (float)info->height,
                   0.0f,
                   1.0f};
  VkRect2D   sc = {{0, 0}, {info->width, info->height}};
  vkCmdSetViewport(cb, 0, 1, &vp);
  vkCmdSetScissor(cb, 0, 1, &sc);
}

void vk_end_render(void) {
  if (v->skip_frame) {
    return;
  }

  VkCommandBuffer cb = v->frames[v->frame_idx].cmd;
  vkCmdEndRendering(cb);

  // Implicitly transition every non-swapchain color attachment from this
  // pass to SHADER_READ_ONLY_OPTIMAL. Swapchain images are skipped — they
  // go to PRESENT_SRC_KHR via vk_end_frame instead of being sampled.
  VkImageMemoryBarrier2 barriers[9];
  uint32_t              num_barriers = 0;

  for (uint32_t i = 0; i < v->current_num_colors; i++) {
    RendererVkImage* img = v->current_color_images[i];
    if (img->is_swapchain)
      continue;
    if (img->vk_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
      continue;

    barriers[num_barriers++] = (VkImageMemoryBarrier2){
        .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccessMask    = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        .oldLayout        = img->vk_layout,
        .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .image            = img->vk_image,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    img->vk_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }

  v->current_num_colors = 0;

  if (v->has_depth) {
    barriers[num_barriers++] = (VkImageMemoryBarrier2){
        .sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask     = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .srcAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
        .dstAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
        .oldLayout        = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .newLayout        = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .image            = v->current_depth_image->vk_image,
        .subresourceRange = {
            .aspectMask     = VK_IMAGE_ASPECT_DEPTH_BIT,
            .baseMipLevel   = 0,
            .levelCount     = 1,
            .baseArrayLayer = 0,
            .layerCount     = 1,
        }};
  }

  v->has_depth           = false;
  v->current_depth_image = NULL;

  if (num_barriers > 0) {
    VkDependencyInfo dep = {
        .sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = num_barriers,
        .pImageMemoryBarriers    = barriers,
    };
    vkCmdPipelineBarrier2(cb, &dep);
  }
}

void vk_begin_compute(void) {
  VkCommandBuffer cb = v->frames[v->frame_idx].cmd;

  VkMemoryBarrier2 mb = {.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                         .srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                         .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT |
                                          VK_ACCESS_2_MEMORY_READ_BIT,
                         .dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                         .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT |
                                          VK_ACCESS_2_SHADER_WRITE_BIT};
  VkDependencyInfo dep = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                          .memoryBarrierCount = 1,
                          .pMemoryBarriers    = &mb};
  vkCmdPipelineBarrier2(cb, &dep);
}

void vk_end_compute(void) {
  VkCommandBuffer cb = v->frames[v->frame_idx].cmd;

  VkMemoryBarrier2 mb = {.sType        = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                         .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                         .srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT,
                         .dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                         .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT |
                                          VK_ACCESS_2_MEMORY_WRITE_BIT};
  VkDependencyInfo dep = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                          .memoryBarrierCount = 1,
                          .pMemoryBarriers    = &mb};
  vkCmdPipelineBarrier2(cb, &dep);
}

void vk_dispatch(const RendererVkDispatchInfo* info) {
  if (v->skip_frame)
    return;

  VkCommandBuffer           cb = v->frames[v->frame_idx].cmd;
  const RendererVkPipeline* p  = info->pipeline;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p->vk_pipeline);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p->vk_layout, 0,
                          1, &v->global_set, 0, NULL);
  vkCmdPushConstants(cb, p->vk_layout, VK_SHADER_STAGE_ALL, 0, sizeof(uint64_t),
                     &info->root_addr);
  vkCmdDispatch(cb, info->group_x, info->group_y, info->group_z);
}

void vk_draw(const RendererVkDrawInfo* info) {
  if (v->skip_frame || v->recreate_swapchain)
    return;

  VkCommandBuffer           cb = v->frames[v->frame_idx].cmd;
  const RendererVkPipeline* p  = info->pipeline;

  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_pipeline);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_layout, 0,
                          1, &v->global_set, 0, NULL);

  // if (info->root_addr != 0)
  vkCmdPushConstants(cb, p->vk_layout, VK_SHADER_STAGE_ALL, 0, sizeof(uint64_t),
                     &info->root_addr);

  vkCmdDraw(cb, info->vertex_count, info->instance_count, info->first_vertex,
            info->first_instance);
}

void vk_draw_indexed(const RendererVkDrawIndexedInfo* info) {
  if (v->skip_frame || v->recreate_swapchain)
    return;

  VkCommandBuffer           cb = v->frames[v->frame_idx].cmd;
  const RendererVkPipeline* p  = info->pipeline;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_pipeline);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_layout, 0,
                          1, &v->global_set, 0, NULL);
  if (info->root_addr)
    vkCmdPushConstants(cb, p->vk_layout, VK_SHADER_STAGE_ALL, 0,
                       sizeof(uint64_t), &info->root_addr);

  vkCmdDrawIndexed(cb, info->index_count, info->instance_count,
                   info->first_index, info->vertex_offset,
                   info->first_instance);
}

void vk_draw_indirect(const RendererVkDrawIndirectInfo* info) {
  if (v->skip_frame || v->recreate_swapchain)
    return;

  VkCommandBuffer           cb = v->frames[v->frame_idx].cmd;
  const RendererVkPipeline* p  = info->pipeline;

  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_pipeline);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p->vk_layout, 0,
                          1, &v->global_set, 0, NULL);
  if (info->root_addr)
    vkCmdPushConstants(cb, p->vk_layout, VK_SHADER_STAGE_ALL, 0,
                       sizeof(uint64_t), &info->root_addr);

  vkCmdDrawIndirect(cb, info->indirect_buffer->vk_buf, info->indirect_offset,
                    info->draw_count, info->stride);
}

VkCommandBuffer vk_current_cmd(void) {
  return v->frames[v->frame_idx].cmd;
}

bool vk_frame_is_skipped(void) {
  return v->skip_frame;
}
