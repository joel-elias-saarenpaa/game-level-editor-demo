#include "renderer/imgui_vulkan.hpp"
#include "renderer/renderer.hpp"

// https://github.com/ocornut/imgui/blob/master/examples/example_sdl3_vulkan/main.cpp

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

static void _vk_create_imgui_resources(Vulkan* v) {
  VkDescriptorPoolSize sizes[] = {
      {VK_DESCRIPTOR_TYPE_SAMPLER, 1000},
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000},
      {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000},
      {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000},
      {VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000},
      {VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000},
  };
  VkDescriptorPoolCreateInfo create_info = {
      .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
      .maxSets       = 1000,
      .poolSizeCount = 11,
      .pPoolSizes    = sizes,
  };
  VK_CHECK(vkCreateDescriptorPool(v->dev, &create_info, NULL, &v->imgui_pool));
}

// SDL_WindowFlags window_flags =
//    SDL_WINDOW_VULKAN |
//    SDL_WINDOW_RESIZABLE |
//    SDL_WINDOW_HIDDEN |
//    SDL_WINDOW_HIGH_PIXEL_DENSITY;
//
// float main_scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
//
// SDL_Window* window =
//    SDL_CreateWindow("Dear ImGui SDL3+Vulkan example",
//      (int)(1280 * main_scale), (int)(800 * main_scale), window_flags);
void init_imgui_vulkan_sdl(Vulkan*        v,
                           VkEnvironment  env,
                           ImGuiContext** ctx,
                           ImFontAtlas**  font) {
  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  *ctx = ImGui::CreateContext();
  ImGui::SetCurrentContext(*ctx);
  ImGuiIO& io = ImGui::GetIO();
  *font       = ImGui::GetIO().Fonts;
  UNUSED(io);
  io.ConfigFlags &=
      ~ImGuiConfigFlags_NavEnableKeyboard; // Disable Keyboard Controls
  // io.ConfigFlags |=
  //     ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
  // io.ConfigFlags |=
  //     ImGuiConfigFlags_NavEnableGamepad; // Enable Gamepad Controls

  // Setup Dear ImGui style
  ImGui::StyleColorsDark();
  // ImGui::StyleColorsLight();

  // Setup scaling
  float main_scale = 1.0f;
  env.get_window_scale_fn(env.window, &main_scale);

  ImGuiStyle& style = ImGui::GetStyle();
  style.ScaleAllSizes(
      main_scale); // Bake a fixed style scale. (until we have a solution for dynamic style scaling, changing this requires resetting Style + calling this again)
  style.FontScaleDpi =
      main_scale; // Set initial font scale. (in docking branch: using io.ConfigDpiScaleFonts=true automatically overrides this for every window depending on the current monitor)
  style.FontScaleMain = main_scale;

  _vk_create_imgui_resources(v);

  ImGui_ImplSDL3_InitForVulkan((SDL_Window*)env.window);
  ImGui_ImplVulkan_InitInfo init = {};
  init.ApiVersion                = _VK_REQUIRED_VERSION;

  init.Instance       = v->instance;
  init.PhysicalDevice = v->phys_dev;
  init.Device         = v->dev;
  init.QueueFamily    = v->queue_family;
  init.Queue          = v->queue;
  init.DescriptorPool = v->imgui_pool;
  init.MinImageCount  = v->sc_min_image_count;
  init.ImageCount     = v->sc_image_count;

  // Dynamic rendering — your engine uses vkCmdBeginRendering
  init.UseDynamicRendering = true;
  init.PipelineInfoMain.PipelineRenderingCreateInfo =
      (VkPipelineRenderingCreateInfo){
          .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
          .colorAttachmentCount    = 1,
          .pColorAttachmentFormats = &v->sc_format,
          .depthAttachmentFormat   = VK_FORMAT_UNDEFINED,
      };
  init.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

  // init_info.Instance                     = g_Instance;
  // init_info.PhysicalDevice               = g_PhysicalDevice;
  // init_info.Device                       = g_Device;
  // init_info.QueueFamily                  = g_QueueFamily;
  // init_info.Queue                        = g_Queue;
  // init_info.PipelineCache                = g_PipelineCache;
  // init_info.DescriptorPool               = g_DescriptorPool;
  // init_info.MinImageCount                = g_MinImageCount;
  // init_info.ImageCount                   = wd->ImageCount;
  // init_info.Allocator                    = g_Allocator;
  // init_info.PipelineInfoMain.RenderPass  = wd->RenderPass;
  // init_info.PipelineInfoMain.Subpass     = 0;
  // init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
  // init_info.CheckVkResultFn              = check_vk_result;

  ImGui_ImplVulkan_Init(&init);
  // ImGui_ImplVulkan_CreateFontsTexture();

  // Load Fonts
  // - If fonts are not explicitly loaded, Dear ImGui will select an embedded font: either AddFontDefaultVector() or AddFontDefaultBitmap().
  //   This selection is based on (style.FontSizeBase * style.FontScaleMain * style.FontScaleDpi) reaching a small threshold.
  // - You can load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
  // - If a file cannot be loaded, AddFont functions will return a nullptr. Please handle those errors in your code (e.g. use an assertion, display an error and quit).
  // - Read 'docs/FONTS.md' for more instructions and details.
  // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use FreeType for higher quality font rendering.
  // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
  //style.FontSizeBase = 20.0f;
  //io.Fonts->AddFontDefaultVector();
  //io.Fonts->AddFontDefaultBitmap();
  //io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf");
  //io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf");
  //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf");
  //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf");
  //ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf");
  //IM_ASSERT(font != nullptr);
}

void shut_imgui_vulkan_sdl(Vulkan* v) {
  vkDeviceWaitIdle(v->dev);

  ImGui_ImplVulkan_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();

  vkDestroyDescriptorPool(v->dev, v->imgui_pool, NULL);
}

void resize_imgui(Vulkan* v) {
  ImGui_ImplVulkan_SetMinImageCount(v->sc_min_image_count);
}
