set(HEADERS
  include/renderer/camera.hpp
  include/renderer/cube.hpp
  include/renderer/grid.hpp
  include/renderer/imgui_vulkan.hpp
  include/renderer/render_debug.hpp
  include/renderer/definitions.hpp
  include/renderer/materials.hpp
  include/renderer/mesh.hpp
  include/renderer/preview.hpp
  include/renderer/projection.hpp
  include/renderer/render_passes.hpp
  include/renderer/renderer_types.hpp
  include/renderer/renderer.hpp
  include/renderer/sdl_vulkan.hpp
  include/renderer/sorting.hpp
  include/renderer/vulkan.hpp
)

set(SOURCES
  src/camera.cpp
  src/cube.cpp
  src/grid.cpp
  src/imgui_vulkan.cpp
  src/render_debug.cpp
  src/materials.cpp
  src/mesh.cpp
  src/preview.cpp
  src/projection.cpp
  src/render_passes.cpp
  src/renderer.cpp
  src/sdl_vulkan.cpp
  src/sorting.cpp
  src/vulkan.cpp
)

# ---- Public surface: headers only, safe to link from anywhere ----
add_library(renderer_types INTERFACE ${HEADERS})
target_include_directories(renderer_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# Forward any public deps the HEADERS need here:
target_link_libraries(renderer_types INTERFACE
    core_types
    resources_types
    Vulkan::Vulkan   # vulkan.hpp
    SDL3::SDL3       # sdl_vulkan.hpp

    # TODO: Only link if debug:
    imgui::imgui     # imgui_vulkan.hpp
    imguizmo::imguizmo
)

# ---- Implementation: compiled once, pulled into engine.dll ----
add_library(renderer STATIC ${SOURCES})
target_link_libraries(renderer PRIVATE
    renderer_types
    core
    glm::glm
    asset_registry
    GPUOpen::VulkanMemoryAllocator
)
# Private impl-only deps/includes go here if needed:
# target_include_directories(renderer PRIVATE ...)

