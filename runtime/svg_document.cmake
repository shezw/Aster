# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Document geometry is usable by script without a view or drawing target.
add_library(aster_svg_document STATIC
  "${aster_root}/src/svg/scene.c" "${aster_root}/src/svg/viewport.c"
  "${aster_root}/src/svg/walk.c" "${aster_root}/src/svg/reference.c"
  "${aster_root}/src/svg/shape.c"
  "${aster_root}/src/svg/query.c")
target_link_libraries(aster_svg_document PUBLIC aster_css PRIVATE aster_svg_geometry)
target_include_directories(aster_svg_document PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_svg_document PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_svg_document PROPERTIES C_EXTENSIONS OFF)
target_link_libraries(aster_script PRIVATE aster_svg_document)
add_executable(aster_svg_query_test "${aster_root}/tests/svg_query_test.c")
target_link_libraries(aster_svg_query_test PRIVATE aster_svg_document aster_script aster_posix)
target_include_directories(aster_svg_query_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_svg_query_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_svg_document_query COMMAND aster_svg_query_test "${aster_root}/tests/svg_detached.js")
add_test(NAME aster_svg_document_dependency_audit COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/audit_document.py"
  "$<TARGET_FILE:aster_svg_document>" "${aster_root}")

# Only drawing consumers link paint-server/clip/backend adapters.
add_library(aster_svg_drawing STATIC "${aster_root}/src/svg/render.c"
  "${aster_root}/src/svg/paint_server.c" "${aster_root}/src/svg/clip.c")
target_link_libraries(aster_svg_drawing PUBLIC aster_svg_document PRIVATE aster_graphics)
target_include_directories(aster_svg_drawing PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_svg_drawing PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_svg_drawing PROPERTIES C_EXTENSIONS OFF)
if(XML_ENABLE)
  target_sources(aster_svg_drawing PRIVATE "${aster_root}/src/svg/canvas.c")
endif()
