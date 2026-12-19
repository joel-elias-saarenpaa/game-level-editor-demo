add_subdirectory(nodes)
add_subdirectory(physics)
add_subdirectory(renderer)
add_subdirectory(resources)

set(ENGINE_MODULES       nodes       physics       renderer       resources)
set(ENGINE_MODULE_TYPES  nodes_types physics_types renderer_types resources_types)

# ---- Public header surface of the engine ----
# Every consumer (app.exe and editor.dll) links this. It carries:
#   - all submodule headers
#   - all transitive public deps (glm, imgui, etc.)
#   - engine-wide ABI macros that MUST match between host and guest
add_library(engine_types INTERFACE)

target_link_libraries(engine_types INTERFACE
    ${ENGINE_MODULE_TYPES}
)

# Anything that affects struct layout or inline bodies must be identical
# in app.exe and editor.dll. Put those macros here, not on engine itself.
target_compile_definitions(engine_types INTERFACE
    ENGINE_DLL
    $<$<CONFIG:Debug>:DEBUG>
    $<$<CONFIG:Release>:NDEBUG>
)

# ---- Implementation ----
if (DEVELOPMENT_MODE)
  # Single shared library holding every submodule object.
  add_library(engine STATIC src/engine.cpp)

  target_compile_definitions(engine PRIVATE ENGINE_BUILD)

  # Private: the compiled objects go into engine.dll and nowhere else.
  # WHOLE_ARCHIVE is correct *only* because we do NOT also propagate
  # the static submodules to consumers.
  target_link_libraries(engine PRIVATE
        engine_types
        "$<LINK_LIBRARY:WHOLE_ARCHIVE,${ENGINE_MODULES}>"
    )

  # Public: consumers get the header surface + the DLL itself.
  target_link_libraries(engine PUBLIC
        engine_types
    )

else()
  # Release: no DLL. Aggregate headers + static impls into one interface.
  add_library(engine INTERFACE)
  target_link_libraries(engine INTERFACE
  engine_types
        ${ENGINE_MODULES}
    )
endif()
