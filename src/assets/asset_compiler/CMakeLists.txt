add_executable(asset_compiler src/asset_compiler.cpp)

target_link_libraries(asset_compiler PRIVATE
 cli11
)

# Copy executable after build completes
add_custom_command(TARGET asset_compiler POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:asset_compiler>
        ${CMAKE_SOURCE_DIR}/tools/
)
