# Aster | A S T E R
# Playground/ThorVG/CMakeLists.txt | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
find_package(Python3 REQUIRED COMPONENTS Interpreter)
if(NOT ASTER_HEADLESS_ONLY)
  find_package(SDL2 REQUIRED CONFIG)
endif()
find_package(Threads REQUIRED)
set(TVG_VENDOR "${CMAKE_BINARY_DIR}/deps")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_thorvg.py" "${TVG_VENDOR}"
  COMMAND_ERROR_IS_FATAL ANY
)
set(TVG_NATIVE "${TVG_VENDOR}/thorvg-b004a778f53a5df61f06be45748761ae42c52dda")
set(TVG_PROFILED "${TVG_VENDOR}/thorvg-profiled")
file(CONFIGURE OUTPUT "${TVG_VENDOR}/config.h" CONTENT
"#pragma once\n#define THORVG_VERSION_STRING \"1.1.2\"\n#define THORVG_CPU_ENGINE_SUPPORT 1\n#define THORVG_CAPI_BINDING_SUPPORT 1\n")
# Deliberately use the scalar CPU renderer, no threads/loaders/JS/file I/O/SIMD.
# Raw pixels are always enabled by upstream.
foreach(variant native profiled)
  if(variant STREQUAL "native")
    set(tvg_root "${TVG_NATIVE}")
  else()
    set(tvg_root "${TVG_PROFILED}")
  endif()
  file(GLOB tvg_sources CONFIGURE_DEPENDS
    "${tvg_root}/src/common/*.cpp"
    "${tvg_root}/src/renderer/*.cpp"
    "${tvg_root}/src/renderer/cpu_engine/*.cpp"
    "${tvg_root}/src/loaders/raw/*.cpp")
  list(APPEND tvg_sources "${tvg_root}/src/bindings/capi/tvgCapi.cpp")
  add_library(thorvg_${variant} STATIC ${tvg_sources})
  target_link_libraries(thorvg_${variant} PUBLIC Threads::Threads)
  target_include_directories(thorvg_${variant} SYSTEM PUBLIC "${tvg_root}/src/bindings/capi")
  target_include_directories(thorvg_${variant} PRIVATE
    "${tvg_root}/inc" "${tvg_root}/src/common" "${tvg_root}/src/renderer"
    "${tvg_root}/src/renderer/cpu_engine" "${tvg_root}/src/loaders"
    "${tvg_root}/src/loaders/raw" "${TVG_VENDOR}" "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_definitions(thorvg_${variant} PUBLIC TVG_STATIC)
  target_compile_options(thorvg_${variant} PRIVATE
    -O3 -fno-exceptions -fno-rtti -fno-math-errno -ffunction-sections -fdata-sections)
  add_executable(thorvg_play_${variant}
    src/main.c src/scenes.c src/profile.c src/host.c)
  target_link_libraries(thorvg_play_${variant} PRIVATE thorvg_${variant} m)
  if(NOT ASTER_HEADLESS_ONLY)
    target_link_libraries(thorvg_play_${variant} PRIVATE SDL2::SDL2)
  endif()
  target_compile_options(thorvg_play_${variant} PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_definitions(thorvg_play_${variant} PRIVATE
    ASTER_PROFILED=$<STREQUAL:${variant},profiled>)
  if(APPLE)
    target_link_options(thorvg_play_${variant} PRIVATE -Wl,-dead_strip
      "-Wl,-map,${CMAKE_CURRENT_BINARY_DIR}/thorvg_play_${variant}.map")
  else()
    target_link_options(thorvg_play_${variant} PRIVATE -Wl,--gc-sections)
  endif()
endforeach()
add_executable(profile_test src/profile_test.c src/profile.c)
target_link_libraries(profile_test PRIVATE Threads::Threads)
target_include_directories(profile_test PRIVATE src)
add_test(NAME allocator_accounting COMMAND profile_test)
add_test(NAME rendering_and_attribution
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify.py"
    "${CMAKE_CURRENT_BINARY_DIR}")
