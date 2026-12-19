add_library(asset_registry_generator STATIC
  src/asset_registry_generator.cpp
  include/asset_registry_generator/asset_registry_generator.hpp
)
target_include_directories(asset_registry_generator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(asset_registry_generator_app
  src/asset_registry_generator_app.cpp
)
target_link_libraries(asset_registry_generator_app PRIVATE
  asset_registry_generator
  cli11
)
# Copy executable after build completes
add_custom_command(TARGET asset_registry_generator_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:asset_registry_generator_app>
        ${CMAKE_SOURCE_DIR}/tools/
)

