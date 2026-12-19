set(HEADERS
  include/editor/console.hpp
  include/editor/editor.hpp
  include/editor/editor_types.hpp
  include/editor/file_ui.hpp
  include/editor/find_ui.hpp
  include/editor/import_ui.hpp
  include/editor/imgui.hpp
  include/editor/shortcuts.hpp
)

# App should link against editor_types only
add_library(editor_types INTERFACE ${HEADERS})
target_include_directories(editor_types INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(editor_types INTERFACE
    glm::glm
    imgui::imgui
    imguizmo::imguizmo
)

set(SOURCES
  src/console.cpp
  src/editor.cpp
  src/file_ui.cpp
  src/find_ui.cpp
  src/import_ui.cpp
  src/imgui.cpp
  src/shortcuts.cpp
)

add_library(editor STATIC ${SOURCES} ${HEADERS})

target_include_directories(editor PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(editor PRIVATE
  editor_types
  game_types
  engine
  imgui::imgui
  imguizmo::imguizmo
)
