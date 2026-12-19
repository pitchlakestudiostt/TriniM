add_executable(trinim_server
  src/main.cpp
  src/config.cpp
  src/cfg.cpp
  src/manifest.cpp
  src/net.cpp
  src/resources.cpp
)
set_target_properties(trinim_server PROPERTIES OUTPUT_NAME "trinim-server")

target_include_directories(trinim_server PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(trinim_server PRIVATE
  trinim_shared
)

if(WIN32)
  target_link_libraries(trinim_server PRIVATE ws2_32)
endif()

if(MSVC)
  target_compile_options(trinim_server PRIVATE /W4 /WX)
endif()

trinim_mirror_target(trinim_server)
