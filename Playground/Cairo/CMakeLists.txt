# Aster | A S T E R
# Playground/Cairo/CMakeLists.txt | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
if(NOT ASTER_HEADLESS_ONLY)
  find_package(SDL2 REQUIRED CONFIG)
endif()
find_package(Threads REQUIRED)
set(CAIRO_VENDOR "${CMAKE_BINARY_DIR}/deps/cairo")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_cairo.py"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/allocator_redirect.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/../ThorVG/src/profile.h")
set(cairo_prepare_options)
if(ASTER_DISABLE_AUTOVECTOR)
  list(APPEND cairo_prepare_options --disable-autovector)
endif()
if(ASTER_SYSTEM_BUILD_TOOLS)
  list(APPEND cairo_prepare_options --system-tools)
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_cairo.py"
  "${CMAKE_BINARY_DIR}" ${cairo_prepare_options} COMMAND_ERROR_IS_FATAL ANY)
set(PLAY_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/../ThorVG/src")
foreach(variant native profiled)
  set(vendor_build "${CAIRO_VENDOR}/${variant}-build")
  set(vendor_src "${CAIRO_VENDOR}/${variant}-source")
  add_library(cairo_${variant} STATIC IMPORTED)
  set_target_properties(cairo_${variant} PROPERTIES
    IMPORTED_LOCATION "${vendor_build}/src/libcairo.a"
    INTERFACE_INCLUDE_DIRECTORIES "${vendor_src}/src;${vendor_build}/src")
  add_library(pixman_${variant} STATIC IMPORTED)
  set_target_properties(pixman_${variant} PROPERTIES
    IMPORTED_LOCATION "${vendor_build}/subprojects/pixman/pixman/libpixman-1.a")
  add_executable(cairo_play_${variant}
    src/main.c src/scenes.c src/blur.c src/allocator_extra.c
    "${PLAY_COMMON}/profile.c" "${PLAY_COMMON}/host.c")
  target_include_directories(cairo_play_${variant} PRIVATE "${PLAY_COMMON}")
  target_link_libraries(cairo_play_${variant} PRIVATE
    cairo_${variant} pixman_${variant} Threads::Threads ${CMAKE_DL_LIBS} m)
  if(NOT ASTER_HEADLESS_ONLY)
    target_link_libraries(cairo_play_${variant} PRIVATE SDL2::SDL2)
  endif()
  target_compile_options(cairo_play_${variant} PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_definitions(cairo_play_${variant} PRIVATE ASTER_PROFILED=$<STREQUAL:${variant},profiled>)
  if(APPLE)
    target_link_options(cairo_play_${variant} PRIVATE -Wl,-dead_strip
      "-Wl,-map,${CMAKE_CURRENT_BINARY_DIR}/cairo_play_${variant}.map")
  else()
    target_link_options(cairo_play_${variant} PRIVATE -Wl,--gc-sections)
  endif()
endforeach()
add_test(NAME cairo_rendering_and_attribution COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify.py" "${CMAKE_CURRENT_BINARY_DIR}")
add_executable(cairo_blur_test src/blur_test.c src/blur.c)
add_test(NAME cairo_blur_reference COMMAND cairo_blur_test)
add_executable(cairo_lifecycle_test src/lifecycle_test.c src/scenes.c src/blur.c
  src/allocator_extra.c "${PLAY_COMMON}/profile.c")
target_include_directories(cairo_lifecycle_test PRIVATE "${PLAY_COMMON}")
target_compile_definitions(cairo_lifecycle_test PRIVATE ASTER_PROFILED=1)
target_link_libraries(cairo_lifecycle_test PRIVATE cairo_profiled pixman_profiled Threads::Threads ${CMAKE_DL_LIBS} m)
add_test(NAME cairo_repeated_lifecycles COMMAND cairo_lifecycle_test)
add_test(NAME cairo_allocator_symbol_audit COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/audit_allocators.py" "${CMAKE_BINARY_DIR}")
if(ASTER_BACKEND_THORVG)
  add_test(NAME single_frame_and_fixed_input COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools/single_frame.py" --build "${CMAKE_BINARY_DIR}" --verify)
endif()
