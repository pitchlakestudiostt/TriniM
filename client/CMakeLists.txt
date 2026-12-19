add_executable(trinim_client
  src/main.cpp
  src/cli.cpp
  src/net.cpp
  src/pipe_client.cpp
)
set_target_properties(trinim_client PROPERTIES OUTPUT_NAME "trinim-client")

target_include_directories(trinim_client PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(trinim_client PRIVATE
  trinim_shared
)

if(WIN32)
  target_link_libraries(trinim_client PRIVATE ws2_32)
endif()

if(MSVC)
  target_compile_options(trinim_client PRIVATE /W4 /WX)
endif()

trinim_mirror_target(trinim_client)
