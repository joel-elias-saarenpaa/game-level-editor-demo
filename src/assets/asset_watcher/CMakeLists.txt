add_executable(asset_watcher src/asset_watcher.cpp)

target_link_libraries(asset_watcher PRIVATE
  cli11
  efsw::efsw
)

# 1. Copy the executable
add_custom_command(TARGET asset_watcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:asset_watcher>
        ${CMAKE_SOURCE_DIR}/tools/
)

# 2. Copy all required runtime DLLs (including efsw.dll)
add_custom_command(TARGET asset_watcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_RUNTIME_DLLS:asset_watcher>
        ${CMAKE_SOURCE_DIR}/tools/
    COMMAND_EXPAND_LISTS
)
