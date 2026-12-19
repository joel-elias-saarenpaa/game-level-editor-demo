cmake_minimum_required(VERSION 3.23...4.3)

project(env_test
  VERSION 1.0
  DESCRIPTION ""
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_C_COMPILER_FORCED FALSE)
set(CMAKE_CXX_COMPILER_FORCED TRUE)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(DEVELOPMENT_MODE ON)
else()
    set(DEVELOPMENT_MODE OFF)
endif()

find_package(Jolt CONFIG REQUIRED)
#target_link_libraries(main PRIVATE Jolt::Jolt)
find_package(simdjson CONFIG REQUIRED)
#target_link_libraries(main PRIVATE simdjson::simdjson)
find_package(efsw CONFIG REQUIRED)
#target_link_libraries(main PRIVATE efsw::efsw)
find_package(fastgltf CONFIG REQUIRED)
#target_link_libraries(main PRIVATE fastgltf::fastgltf)
add_compile_definitions(
  GLM_FORCE_RADIANS
  GLM_FORCE_DEPTH_ZERO_TO_ONE
  GLM_FORCE_LEFT_HANDED
)
find_package(glm CONFIG REQUIRED)
#target_link_libraries(main PRIVATE glm::glm)
find_package(SDL3 CONFIG REQUIRED)
#target_link_libraries(main PRIVATE SDL3::SDL3)
find_package(Stb REQUIRED)
#target_include_directories(main PRIVATE ${Stb_INCLUDE_DIR})
find_package(Vulkan REQUIRED)
#target_link_libraries(main PRIVATE Vulkan::Vulkan)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
#target_link_libraries(main PRIVATE Vulkan::Vulkan GPUOpen::VulkanMemoryAllocator)
find_package(imgui CONFIG REQUIRED)
#target_link_libraries(main PRIVATE imgui::imgui)
find_package(imguizmo CONFIG REQUIRED)
#target_link_libraries(main PRIVATE imguizmo::imguizmo)
find_path(CR_INCLUDE_DIRS "cr.h")
# target_include_directories(main PRIVATE ${CR_INCLUDE_DIRS})

add_subdirectory(ext)
add_subdirectory(src/core)
add_subdirectory(src/assets)
add_subdirectory(src/engine)
add_subdirectory(src/game)
add_subdirectory(src/editor)
add_subdirectory(src/app)
