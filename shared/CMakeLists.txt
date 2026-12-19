add_library(trinim_shared INTERFACE)

target_include_directories(trinim_shared INTERFACE
  ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(trinim_shared INTERFACE
  tomlplusplus::tomlplusplus
  nlohmann_json::nlohmann_json
)

target_compile_features(trinim_shared INTERFACE cxx_std_20)
