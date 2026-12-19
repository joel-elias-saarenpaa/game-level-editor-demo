set(HEADERS
  include/nodes/components.hpp
  include/nodes/node_types.hpp
  include/nodes/nodes.hpp
)
set(SOURCES
  src/nodes.cpp
)

# ---- Public surface: headers only, safe to link from anywhere ----
add_library(nodes_types INTERFACE ${HEADERS})
target_include_directories(nodes_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# Forward any public deps the HEADERS need here:
target_link_libraries(nodes_types INTERFACE
    core_types
    glm::glm
    renderer_types
    resources_types
    physics_types
)

# ---- Implementation: compiled once, pulled into engine.dll ----
add_library(nodes STATIC ${SOURCES})
target_link_libraries(nodes PRIVATE
    nodes_types
    core
)
# target_include_directories(nodes PRIVATE ...)  # if impl-only includes are needed
