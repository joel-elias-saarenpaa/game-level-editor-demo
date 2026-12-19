set(HEADERS
  include/core/core.hpp
  include/core/data_structures.hpp
  include/core/debug.hpp
  include/core/definitions.hpp
  include/core/files.hpp
  include/core/memory.hpp
  include/core/time.hpp
)
set(SOURCES
  src/data_structures.cpp
  src/debug.cpp
  src/files.cpp
  src/memory.cpp
  src/time.cpp
  src/stb.cpp
)

# ---- Public surface: headers only, safe to link from anywhere ----
add_library(core_types INTERFACE ${HEADERS})
target_include_directories(core_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# Forward any public deps the HEADERS need here, e.g.:
# target_link_libraries(core_types INTERFACE glm::glm)
# target_include_directories(core_types INTERFACE ${Stb_INCLUDE_DIR})  # only if a public header includes stb

# ---- Implementation: compiled once, pulled into engine.dll ----
add_library(core STATIC ${SOURCES})
target_link_libraries(core PRIVATE
    core_types
    # private impl deps go here:
    # ...
)
target_include_directories(core PRIVATE
    ${Stb_INCLUDE_DIR}     # stb.cpp is the only thing that needs this — keep it private
)
