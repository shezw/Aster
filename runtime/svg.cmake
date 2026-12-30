# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
add_library(aster_svg_geometry STATIC "${aster_root}/src/svg/shapes.c"
  "${aster_root}/src/svg/transform.c" "${aster_root}/src/svg/bounds.c")
target_link_libraries(aster_svg_geometry PUBLIC aster_geometry PRIVATE m)
target_include_directories(aster_svg_geometry PRIVATE "${aster_pixel_kernels}")
target_compile_options(aster_svg_geometry PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_svg_geometry PROPERTIES C_EXTENSIONS OFF)
add_executable(aster_svg_geometry_test "${aster_root}/tests/svg_geometry_test.c")
target_link_libraries(aster_svg_geometry_test PRIVATE aster_svg_geometry aster_posix)
target_include_directories(aster_svg_geometry_test PRIVATE "${aster_root}/src/svg")
target_compile_options(aster_svg_geometry_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_svg_geometry COMMAND aster_svg_geometry_test)
set(aster_svg_fixtures "${CMAKE_CURRENT_BINARY_DIR}/svg-geometry-fixtures")
add_custom_command(OUTPUT "${aster_svg_fixtures}/ready" "${aster_svg_fixtures}/svg_cases.h"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_svg_geometry_fixtures.py"
    "${aster_root}/tests/svg_geometry_cases.json" "${aster_svg_fixtures}"
  DEPENDS "${aster_root}/tests/make_svg_geometry_fixtures.py" "${aster_root}/tests/svg_geometry_cases.json" VERBATIM)
add_custom_target(aster_svg_fixtures DEPENDS "${aster_svg_fixtures}/ready" "${aster_svg_fixtures}/svg_cases.h")
add_executable(aster_svg_render_test "${aster_root}/tests/svg_render_test.c")
target_link_libraries(aster_svg_render_test PRIVATE aster_svg_geometry aster_graphics aster_posix)
target_include_directories(aster_svg_render_test PRIVATE "${aster_root}/src/svg" "${aster_svg_fixtures}")
target_compile_options(aster_svg_render_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_svg_render_test aster_svg_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" backend_upper)
  if(ASTER_BACKEND_${backend_upper})
    add_test(NAME aster_svg_render_${backend} COMMAND aster_svg_render_test "${backend}"
      "${CMAKE_CURRENT_BINARY_DIR}/svg-${backend}.argb" "${CMAKE_CURRENT_BINARY_DIR}/svg-${backend}.json")
  endif()
endforeach()
