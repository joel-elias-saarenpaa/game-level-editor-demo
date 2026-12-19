set(HEADERS
  include/resources/resource_types.hpp
  include/resources/resources.hpp
)

set(SOURCES
  src/resources.cpp
)

# ---- Public surface: headers only, safe to link from anywhere ----
add_library(resources_types INTERFACE ${HEADERS})
target_include_directories(resources_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# Forward any public deps the HEADERS need here:
target_link_libraries(resources_types INTERFACE
    core_types
    renderer_types
    asset_registry
    physics_types
    # Vulkan::Vulkan   # vulkan.hpp
    # SDL3::SDL3       # sdl_vulkan.hpp
    # imgui::imgui     # imgui_vulkan.hpp
)

# ---- Implementation: compiled once, pulled into engine.dll ----
add_library(resources STATIC ${SOURCES})
target_link_libraries(resources PRIVATE
    resources_types
    core
    asset_registry
    fastgltf::fastgltf
    simdjson::simdjson
    # glm::glm
)
# Private impl-only deps/includes go here if needed:
# target_include_directories(renderer PRIVATE ...)

