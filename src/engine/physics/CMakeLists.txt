set(HEADERS
  include/physics/physics.hpp
)

set(SOURCES
  src/physics.cpp
)

# ---- Public surface: headers only, safe to link from anywhere ----
add_library(physics_types INTERFACE ${HEADERS})
target_include_directories(physics_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# Forward any public deps the HEADERS need here:
target_link_libraries(physics_types INTERFACE
    core_types
    renderer_types
    Jolt::Jolt
    glm::glm
)

# ---- Implementation: compiled once, pulled into engine.dll ----
add_library(physics STATIC ${SOURCES})
target_link_libraries(physics PRIVATE
    physics_types
    core
    renderer
    Jolt::Jolt
    glm::glm
)
# target_include_directories(physics PRIVATE ...)  # if impl-only includes are needed
