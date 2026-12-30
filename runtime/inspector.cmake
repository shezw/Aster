# Aster | A S T E R | Remote Inspector build rules | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com

add_library(aster_inspector STATIC
  "${aster_root}/src/inspector/inspector.c"
  "${aster_root}/src/inspector/inspector_json.c"
  "${aster_root}/src/inspector/inspector_dom.c"
  "${aster_root}/src/inspector/inspector_layers.c"
  "${aster_root}/src/inspector/inspector_memory.c"
  "${aster_root}/src/inspector/inspector_prof.c"
  "${aster_root}/src/inspector/inspector_page.c"
  "${aster_root}/src/inspector/inspector_resources.c"
  "${aster_root}/src/inspector/inspector_app.c"
  "${aster_root}/src/inspector/inspector_overlay.c"
  "${aster_root}/src/inspector/inspector_hotreload.c")
target_include_directories(aster_inspector
  PUBLIC "${aster_root}/include"
  PRIVATE
    "${aster_root}/src/inspector"
    "${aster_root}/src/core"
    "${aster_root}/src/view"
    "${aster_root}/src/css"
    "${aster_root}/src/dom"
    "${aster_root}/src/html"
    "${aster_root}/src/resource"
    "${aster_root}/src/graphics"
    "${aster_root}/src/script"
    "${aster_root}/src/net"
    "${aster_root}/platform/meditation")
target_link_libraries(aster_inspector
  PUBLIC aster_view aster_script aster_meditation
  PRIVATE aster_quickjs)
set_target_properties(aster_inspector PROPERTIES C_EXTENSIONS OFF)
target_compile_options(aster_inspector PRIVATE -Wall -Wextra -Wpedantic -Werror)

if(TARGET aster_posix)
  set(_aster_ins_ui_src "${aster_root}/src/inspector/ui/devtools.html")
  set(_aster_ins_ui_c "${CMAKE_CURRENT_BINARY_DIR}/inspector_ui_data.c")
  add_custom_command(
    OUTPUT "${_aster_ins_ui_c}"
    COMMAND "${CMAKE_COMMAND}"
      "-DINPUT=${_aster_ins_ui_src}"
      "-DOUTPUT=${_aster_ins_ui_c}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_inspector_ui.cmake"
    DEPENDS "${_aster_ins_ui_src}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_inspector_ui.cmake"
    COMMENT "Embedding Aster Web DevTools UI"
    VERBATIM)
  add_library(aster_inspector_posix STATIC
    "${aster_root}/platform/posix/inspector_posix.c"
    "${_aster_ins_ui_c}")
  target_include_directories(aster_inspector_posix
    PUBLIC "${aster_root}/platform/posix" "${aster_root}/include"
    PRIVATE "${aster_root}/src/core")
  target_link_libraries(aster_inspector_posix PUBLIC aster_inspector aster_posix)
  target_compile_options(aster_inspector_posix PRIVATE -Wall -Wextra -Wpedantic -Werror)

  if(TARGET aster_view_demo)
    target_link_libraries(aster_view_demo PRIVATE aster_inspector aster_inspector_posix)
    if(NOT ASTER_HEADLESS_ONLY)
      target_sources(aster_view_demo PRIVATE "${aster_root}/host/devtools_window.c")
    endif()
  endif()

  add_executable(aster_inspector_unit_test "${aster_root}/tests/inspector_unit_test.c")
  target_link_libraries(aster_inspector_unit_test PRIVATE aster_inspector aster_posix)
  target_include_directories(aster_inspector_unit_test PRIVATE
    "${aster_root}/src/inspector"
    "${aster_root}/src/core"
    "${aster_root}/src/view"
    "${aster_root}/src/css"
    "${aster_root}/src/dom"
    "${aster_root}/src/html"
    "${aster_root}/src/resource"
    "${aster_root}/src/graphics"
    "${aster_root}/platform/meditation")
  target_compile_options(aster_inspector_unit_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_inspector_unit_test aster_text_fixtures)
  add_test(NAME aster_inspector_unit COMMAND aster_inspector_unit_test "${aster_text_fixtures}/app")

  if(TARGET aster_view_demo)
    foreach(backend IN ITEMS roman cairo thorvg)
      string(TOUPPER "${backend}" upper_backend)
      if(ASTER_BACKEND_${upper_backend})
        add_test(NAME aster_remote_inspector_${backend}
          COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/remote_inspector.py"
            "$<TARGET_FILE:aster_view_demo>" "${backend}" "${aster_text_fixtures}/app")
      endif()
    endforeach()
  endif()
endif()
