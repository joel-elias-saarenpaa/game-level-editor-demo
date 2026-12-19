set(HEADERS
  include/asset_registry/asset_registry.hpp
)
set(SOURCES
  src/asset_registry.cpp
)
add_library(asset_registry STATIC ${SOURCES} ${HEADERS})
target_include_directories(asset_registry PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
