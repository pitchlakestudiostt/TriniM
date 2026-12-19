add_library(TriniHook SHARED
  src/dllmain.cpp
  src/pipe_server.cpp
  src/game_bridge.cpp
  src/d3d_overlay.cpp
)

set_target_properties(TriniHook PROPERTIES
  OUTPUT_NAME "TriniHook"
  PREFIX ""
  CXX_STANDARD 20
  CXX_STANDARD_REQUIRED ON
)

target_include_directories(TriniHook PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TriniHook PRIVATE
  trinim_shared
  minhook
)

if(MSVC)
  target_compile_options(TriniHook PRIVATE /W4 /WX /GR- /EHsc)
  target_compile_definitions(TriniHook PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
  )
endif()

# Give the DLL a well-known subsystem so the vodka mods loader is happy.
set_target_properties(TriniHook PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS OFF)

trinim_mirror_target(TriniHook)
