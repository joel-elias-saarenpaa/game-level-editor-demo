add_library(app_types INTERFACE include/app/app_types.hpp)
target_include_directories(app_types INTERFACE
  include
)
target_link_libraries(app_types INTERFACE
  engine_types
  game_types
)

if (DEVELOPMENT_MODE)
  # LINK EDITOR TYPES TO APP TYPES
  target_link_libraries(app_types INTERFACE
    editor_types
  )

  # HOST EXE
  add_executable(app_host
    src/main.cpp
    src/source_watcher.cpp
    include/app/source_watcher.hpp
  )

  target_link_libraries(app_host PRIVATE
    core
    app_types
    SDL3::SDL3
    glm::glm
    efsw::efsw
  )

  target_include_directories(app_host PRIVATE
    ${CR_INCLUDE_DIRS}
  )

  # GUEST DLL
  add_library(app_guest MODULE
    src/app.cpp
  )

  target_include_directories(app_guest PRIVATE
    ${CR_INCLUDE_DIRS}
  )

  target_link_libraries(app_guest PRIVATE
    core
    app_types

    # Statically link editor + engine + game into app_guest
    editor
    engine
    game
  )

  # GUEST DEP TO HOST
  target_compile_definitions(app_host PRIVATE
    APP_MODULE_PATH="$<TARGET_FILE:app_guest>"
    SOURCE_DIR_PATH="${CMAKE_SOURCE_DIR}/src"
    PROJECT_ROOT_DIR_PATH="${CMAKE_SOURCE_DIR}"
  )

  add_dependencies(app_host app_guest)

else()
  # NO HOST OR GUEST, ONLY APP
  add_executable(app src/main.cpp src/app.cpp)

  target_link_libraries(app PRIVATE
    core
    app_types
    engine
    game
    SDL3::SDL3
    glm::glm
  )

  target_include_directories(app PRIVATE
    ${CR_INCLUDE_DIRS}
  )
endif()



