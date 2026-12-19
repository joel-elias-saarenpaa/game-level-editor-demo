set(HEADERS
  include/game/game.hpp
)
set(SOURCES
  src/game.cpp
)

add_library(game_types INTERFACE ${HEADERS})
target_include_directories(game_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_library(game STATIC ${SOURCES})

target_link_libraries(game PRIVATE
  game_types
  engine_types
  asset_registry
  SDL3::SDL3
  glm::glm
  fastgltf::fastgltf
  simdjson::simdjson
)
