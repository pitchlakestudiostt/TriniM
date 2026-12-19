cmake_minimum_required(VERSION 3.27)
project(TriniM VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "TriniM is 64-bit only")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Mirror every built binary into <repo-root>/bin/ so you can double-click them from
# Explorer without going through build/msvc-release/bin.
set(TRINIM_BIN_DIR ${CMAKE_SOURCE_DIR}/bin)
file(MAKE_DIRECTORY ${TRINIM_BIN_DIR})
function(trinim_mirror_target target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${TRINIM_BIN_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:${target}> "${TRINIM_BIN_DIR}/"
    VERBATIM
  )
endfunction()

if(MSVC)
  add_compile_options(/W4 /permissive- /Zc:preprocessor /EHsc /utf-8 /MP)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# ---- tomlplusplus (header-only) ----
FetchContent_Declare(
  tomlplusplus
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG v3.4.0
)
FetchContent_MakeAvailable(tomlplusplus)

# ---- nlohmann/json (header-only) ----
FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

# ---- MinHook — the detour library used by TriniHook's render hooks ----
FetchContent_Declare(
  minhook
  GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
  GIT_TAG v1.3.4
)
set(MINHOOK_SKIP_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(minhook)

add_subdirectory(shared)
add_subdirectory(components)
add_subdirectory(server)
add_subdirectory(client)
add_subdirectory(adapters/vodka/TriniHook)
# The launcher is a Tauri app (Rust + React) under launcher/. Build it with pnpm/tauri,
# not CMake. See docs/BUILD.md.
