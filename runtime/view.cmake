# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
add_library(aster_view STATIC
  "${aster_root}/src/view/background_resources.c"
  "${aster_root}/src/view/background_sample.c" "${aster_root}/src/view/compositor.c" "${aster_root}/src/view/group_backing.c" "${aster_root}/src/view/aster_cache.c" "${aster_root}/src/view/layer_compositor.c" "${aster_root}/src/view/paint_cache.c" "${aster_root}/src/view/motion_layer.c" "${aster_root}/src/view/layer_content.c"
  "${aster_root}/src/view/background_minify.c"
  "${aster_root}/src/view/background_paint.c" "${aster_root}/src/view/background_bands.c"
  "${aster_root}/src/view/background_fragment.c"
  "${aster_root}/src/view/shadow.c"
  "${aster_root}/src/view/outline.c"
  "${aster_root}/src/view/border.c"
  "${aster_root}/src/view/text_shadow.c"
  "${aster_root}/src/view/touch_pan.c" "${aster_root}/src/view/scroll_physics.c"
  "${aster_root}/src/view/scrollbar.c" "${aster_root}/src/view/ui.c" "${aster_root}/src/view/ui_paint.c"
  "${aster_root}/src/view/ui_theme.c"
  "${aster_root}/src/view/filter_layer.c"
  "${aster_root}/src/view/float_layout.c"
  "${aster_root}/src/view/canvas_text.c"
  "${aster_root}/src/view/font_family.c"
  "${aster_root}/src/view/image.c" "${aster_root}/src/view/range.c" "${aster_root}/src/view/spin.c" "${aster_root}/src/view/select.c" "${aster_root}/src/view/media_control.c"
  "${aster_root}/src/view/fonts.c" "${aster_root}/src/view/web_fonts.c" "${aster_root}/src/view/box.c"
  "${aster_root}/src/view/view.c" "${aster_root}/src/view/intersection.c" "${aster_root}/src/view/window.c" "${aster_root}/src/view/tree.c" "${aster_root}/src/view/content.c" "${aster_root}/src/view/damage.c"
  "${aster_root}/src/view/ellipsis.c" "${aster_root}/src/view/paragraph.c" "${aster_root}/src/view/document_selection.c" "${aster_root}/src/view/range_geometry.c" "${aster_root}/src/view/intrinsic.c"
  "${aster_root}/src/view/field_picker.c" "${aster_root}/src/view/control.c" "${aster_root}/src/view/editor.c" "${aster_root}/src/view/composition.c" "${aster_root}/src/view/layout.c" "${aster_root}/src/view/paint.c" "${aster_root}/src/view/paint_color.c" "${aster_root}/src/view/geometry.c" "${aster_root}/src/view/hit.c" "${aster_root}/src/view/focus.c" "${aster_root}/src/view/input.c" "${aster_root}/src/view/metrics.c" "${aster_root}/src/view/scroll.c" "${aster_root}/src/view/scroll_events.c" "${aster_root}/src/view/scroll_anchor.c"
  "${aster_root}/src/view/transform.c" "${aster_root}/src/view/stack.c" "${aster_root}/src/view/position.c" "${aster_root}/src/view/sticky.c" "${aster_root}/src/view/flex.c" "${aster_root}/src/view/flex_resolve.c" "${aster_root}/src/view/grid.c" "${aster_root}/src/view/grid_place.c"
  "${aster_root}/src/view/table.c" "${aster_root}/src/view/clip_shape.c")
if(BACKDROP_FILTER_ENABLE)
  target_sources(aster_view PRIVATE "${aster_root}/src/view/backdrop.c")
endif()
if(SVG_ENABLE AND XML_ENABLE)
  target_sources(aster_view PRIVATE "${aster_root}/src/view/background_vector.c")
endif()
if(ENABLE_IFRAME)
  target_sources(aster_view PRIVATE "${aster_root}/src/view/iframe_view.c")
endif()
add_executable(aster_view_text_shadow_test "${aster_root}/tests/view_text_shadow_test.c")
target_link_libraries(aster_view_text_shadow_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_text_shadow_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_text_shadow_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_text_shadow_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_text_shadow_${backend} COMMAND aster_view_text_shadow_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
add_executable(aster_view_shadow_test "${aster_root}/tests/view_shadow_test.c")
target_link_libraries(aster_view_shadow_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_shadow_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_shadow_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_shadow_test aster_text_fixtures)
set(aster_shadow_fixtures "${CMAKE_CURRENT_BINARY_DIR}/shadow-fixtures")
add_custom_command(OUTPUT "${aster_shadow_fixtures}/app/index.html" "${aster_shadow_fixtures}/app.astp"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_shadow_fixtures.py" "${aster_shadow_fixtures}" "${aster_text_fixtures}/app"
  DEPENDS "${aster_root}/tests/make_shadow_fixtures.py" "${aster_root}/tools/pack.py"
    "${aster_root}/examples/css-shadows/index.html" "${aster_root}/examples/css-shadows/app.js" aster_text_fixtures)
add_custom_target(aster_shadow_fixtures ALL DEPENDS "${aster_shadow_fixtures}/app/index.html" "${aster_shadow_fixtures}/app.astp")
set(aster_text_shadow_fixtures "${CMAKE_CURRENT_BINARY_DIR}/text-shadow-fixtures")
add_custom_command(OUTPUT "${aster_text_shadow_fixtures}/app/index.html" "${aster_text_shadow_fixtures}/app.astp"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_shadow_fixtures.py" "${aster_text_shadow_fixtures}" "${aster_text_fixtures}/app" css-text-shadows
  DEPENDS "${aster_root}/tests/make_shadow_fixtures.py" "${aster_root}/tools/pack.py"
    "${aster_root}/examples/css-text-shadows/index.html" "${aster_root}/examples/css-text-shadows/app.js" aster_text_fixtures)
add_custom_target(aster_text_shadow_fixtures ALL DEPENDS "${aster_text_shadow_fixtures}/app/index.html" "${aster_text_shadow_fixtures}/app.astp")
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_shadow_${backend} COMMAND aster_view_shadow_test "${aster_text_fixtures}/app" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/shadow-${backend}.argb")
  endif()
endforeach()
add_executable(aster_view_range_test "${aster_root}/tests/view_range_test.c")
target_link_libraries(aster_view_range_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_range_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_range_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_range_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_range_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_range_${backend} COMMAND aster_view_range_test "${aster_text_fixtures}/app" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/range-${backend}.argb")
  endif()
endforeach()
target_link_libraries(aster_view PUBLIC aster_css aster_text PRIVATE aster_quickjs)
if(SVG_ENABLE)
  target_sources(aster_view PRIVATE "${aster_root}/src/svg/hit.c")
  add_executable(aster_svg_scene_test "${aster_root}/tests/svg_scene_test.c")
  target_link_libraries(aster_svg_scene_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_scene_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_scene_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_scene_test aster_text_fixtures)
  add_executable(aster_svg_input_test "${aster_root}/tests/svg_input_test.c")
  target_link_libraries(aster_svg_input_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_input_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_input_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_input_test aster_text_fixtures)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_svg_scene_${backend} COMMAND aster_svg_scene_test "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_svg_input_${backend} COMMAND aster_svg_input_test "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_svg_hit_math_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_hit_reference.py"
        --native "$<TARGET_FILE:aster_svg_scene_test>" --assets "${aster_text_fixtures}/app"
        --output "${CMAKE_CURRENT_BINARY_DIR}/svg-hit-math-${backend}" --backend "${backend}" --oracle-only)
      add_test(NAME aster_svg_ctm_${backend} COMMAND aster_svg_scene_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/svg_ctm.js")
      add_test(NAME aster_svg_points_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_points_reference.py"
        --native "$<TARGET_FILE:aster_svg_scene_test>" --assets "${aster_text_fixtures}/app"
        --output "${CMAKE_CURRENT_BINARY_DIR}/svg-points-${backend}" --backend "${backend}")
      add_test(NAME aster_svg_bbox_${backend} COMMAND aster_svg_scene_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/svg_bbox.js")
      add_test(NAME aster_svg_detached_${backend} COMMAND aster_svg_scene_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/svg_detached.js")
      add_test(NAME aster_svg_values_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_values_reference.py"
        --native "$<TARGET_FILE:aster_svg_scene_test>" --assets "${aster_text_fixtures}/app"
        --output "${CMAKE_CURRENT_BINARY_DIR}/svg-values-${backend}" --backend "${backend}")
    endif()
  endforeach()
  if(XML_ENABLE)
    set(aster_svg_image_fixtures "${CMAKE_CURRENT_BINARY_DIR}/svg-image-fixtures")
    file(GLOB aster_svg_image_assets CONFIGURE_DEPENDS "${aster_root}/examples/svg-images/*")
    add_custom_command(OUTPUT "${aster_svg_image_fixtures}/ready"
      COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_svg_image_fixtures.py" "${aster_text_fixtures}/app" "${aster_svg_image_fixtures}"
      DEPENDS "${aster_root}/tests/make_svg_image_fixtures.py" ${aster_svg_image_assets} aster_text_fixtures VERBATIM)
    add_custom_target(aster_svg_image_fixtures DEPENDS "${aster_svg_image_fixtures}/ready")
    add_executable(aster_svg_image_test "${aster_root}/tests/svg_image_test.c")
    target_link_libraries(aster_svg_image_test PRIVATE aster_view aster_script aster_posix)
    target_include_directories(aster_svg_image_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core" "${aster_root}/src/css")
    target_compile_options(aster_svg_image_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_dependencies(aster_svg_image_test aster_svg_image_fixtures)
    if(NET_ENABLE AND HTTP_ENABLE)
      add_executable(aster_svg_image_remote_test "${aster_root}/tests/svg_image_remote_test.c")
      target_link_libraries(aster_svg_image_remote_test PRIVATE aster_view aster_posix aster_posix_net)
      target_include_directories(aster_svg_image_remote_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
      target_compile_options(aster_svg_image_remote_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
      add_dependencies(aster_svg_image_remote_test aster_svg_image_fixtures)
      set(aster_svg_image_backends "")
      foreach(backend roman cairo thorvg)
        string(TOUPPER "${backend}" backend_upper)
        if(ASTER_BACKEND_${backend_upper})
          list(APPEND aster_svg_image_backends "${backend}")
        endif()
      endforeach()
      add_test(NAME aster_svg_image_remote COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_image_remote.py"
        "$<TARGET_FILE:aster_document>" "$<TARGET_FILE:aster_svg_image_remote_test>" "${aster_svg_image_fixtures}/app" ${aster_svg_image_backends})
    endif()
    foreach(backend roman cairo thorvg)
      string(TOUPPER "${backend}" backend_upper)
      if(ASTER_BACKEND_${backend_upper})
        foreach(source app store.astp deflate.astp)
          add_test(NAME aster_svg_image_${backend}_${source} COMMAND aster_svg_image_test "${aster_svg_image_fixtures}/${source}" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/svg-image-${backend}-${source}.argb")
        endforeach()
      endif()
    endforeach()
  endif()
  target_sources(aster_view PRIVATE "${aster_root}/src/svg/view.c")
  target_link_libraries(aster_view PRIVATE aster_svg_drawing aster_svg_geometry)
  add_executable(aster_svg_inline_test "${aster_root}/tests/svg_inline_test.c")
  target_link_libraries(aster_svg_inline_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_inline_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_inline_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_inline_test aster_text_fixtures)
  add_executable(aster_svg_use_view_test "${aster_root}/tests/svg_use_view_test.c")
  target_link_libraries(aster_svg_use_view_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_use_view_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_use_view_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_use_view_test aster_text_fixtures)
  add_executable(aster_svg_gradient_view_test "${aster_root}/tests/svg_gradient_view_test.c")
  target_link_libraries(aster_svg_gradient_view_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_gradient_view_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_gradient_view_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_gradient_view_test aster_text_fixtures)
  add_executable(aster_svg_clip_view_test "${aster_root}/tests/svg_clip_view_test.c")
  target_link_libraries(aster_svg_clip_view_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_svg_clip_view_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_clip_view_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_clip_view_test aster_text_fixtures)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_svg_gradient_view_${backend} COMMAND aster_svg_gradient_view_test "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_svg_clip_view_${backend} COMMAND aster_svg_clip_view_test "${aster_text_fixtures}/app" "${backend}")
    endif()
  endforeach()
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_svg_inline_${backend} COMMAND aster_svg_inline_test "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_svg_use_view_${backend} COMMAND aster_svg_use_view_test "${aster_text_fixtures}/app" "${backend}")
    endif()
  endforeach()
endif()
target_include_directories(aster_view PRIVATE "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom")
target_compile_definitions(aster_view PRIVATE ASTER_CSS3D_ENABLE=$<BOOL:${CSS3D_ENABLE}> ASTER_BACKEND_ROMAN=$<BOOL:${ASTER_BACKEND_ROMAN}> ASTER_BACKEND_CAIRO=$<BOOL:${ASTER_BACKEND_CAIRO}> ASTER_BACKEND_THORVG=$<BOOL:${ASTER_BACKEND_THORVG}> ASTER_BACKEND_GPU=$<BOOL:${ASTER_BACKEND_GPU}>)
target_compile_options(aster_view PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_view PROPERTIES C_EXTENSIONS OFF)
if(NOT SVG_ENABLE)
  add_executable(aster_svg_disabled_test "${aster_root}/tests/svg_disabled_test.c")
  target_link_libraries(aster_svg_disabled_test PRIVATE aster_view aster_posix)
  target_include_directories(aster_svg_disabled_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_svg_disabled_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_svg_disabled_test aster_text_fixtures)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_svg_disabled_page_${backend} COMMAND aster_svg_disabled_test "${aster_text_fixtures}/app" "${backend}")
    endif()
  endforeach()
endif()
add_test(NAME aster_view_dependency_audit COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/audit_document.py"
  "$<TARGET_FILE:aster_view>" "${aster_root}")
add_executable(aster_view_fonts_test "${aster_root}/tests/view_fonts_test.c")
target_link_libraries(aster_view_fonts_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_fonts_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html")
target_compile_options(aster_view_fonts_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_fonts_test aster_text_fixtures)
add_test(NAME aster_view_fonts COMMAND aster_view_fonts_test "${aster_text_fixtures}/app")
add_executable(aster_view_box_runner "${aster_root}/tests/view_box_runner.c")
target_link_libraries(aster_view_box_runner PRIVATE aster_view aster_posix)
target_include_directories(aster_view_box_runner PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html")
target_compile_options(aster_view_box_runner PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_view_box_sizing COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_boxes.py"
  "$<TARGET_FILE:aster_view_box_runner>" "${CMAKE_CURRENT_BINARY_DIR}/view-box-results.json")
add_executable(aster_view_runner "${aster_root}/tests/view_runner.c")
target_link_libraries(aster_view_runner PRIVATE aster_view aster_posix)
target_compile_options(aster_view_runner PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_runner aster_text_fixtures)
add_executable(aster_document_view "${aster_root}/host/document.c")
target_link_libraries(aster_document_view PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_document_view PRIVATE -Wall -Wextra -Wpedantic -Werror)
aster_apply_desktop_stack(aster_document_view)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_document_view PRIVATE ASTER_SANITIZED_HOST=1)
endif()
if(ASTER_BACKEND_ROMAN)
  target_compile_definitions(aster_document_view PRIVATE ASTER_DOCUMENT_VIEW=1 ASTER_DOCUMENT_VIEW_BACKEND=ASTER_ROMAN)
elseif(ASTER_BACKEND_CAIRO)
  target_compile_definitions(aster_document_view PRIVATE ASTER_DOCUMENT_VIEW=1 ASTER_DOCUMENT_VIEW_BACKEND=ASTER_CAIRO)
else()
  target_compile_definitions(aster_document_view PRIVATE ASTER_DOCUMENT_VIEW=1 ASTER_DOCUMENT_VIEW_BACKEND=ASTER_THORVG)
endif()
add_dependencies(aster_document_view aster_text_fixtures)
if(NET_ENABLE AND HTTP_ENABLE)
  set(import_window_manifest "${aster_root}/tests/import-maps-window-corpus.json")
  set(import_window_cache "${ASTER_DEPENDENCY_CACHE}/wpt-import-maps-window")
  add_test(NAME aster_import_map_window_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${import_window_cache}" "${import_window_manifest}")
  set_tests_properties(aster_import_map_window_prepare PROPERTIES FIXTURES_SETUP import_map_window)
  add_test(NAME aster_import_map_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
    "${import_window_manifest}" "${import_window_cache}" "$<TARGET_FILE:aster_document_view>"
    "${CMAKE_CURRENT_BINARY_DIR}/import-map-window.json" --fonts "${aster_text_fixtures}/app")
  set_tests_properties(aster_import_map_window_wpt PROPERTIES FIXTURES_REQUIRED import_map_window)
  if(TARGET aster_tls_tfpsacrypto)
    set(modulepreload_manifest "${aster_root}/tests/modulepreload-window-corpus.json")
    set(modulepreload_cache "${ASTER_DEPENDENCY_CACHE}/wpt-modulepreload-window")
    add_test(NAME aster_modulepreload_window_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${modulepreload_cache}" "${modulepreload_manifest}")
    set_tests_properties(aster_modulepreload_window_prepare PROPERTIES FIXTURES_SETUP modulepreload_window)
    add_test(NAME aster_modulepreload_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${modulepreload_manifest}" "${modulepreload_cache}" "$<TARGET_FILE:aster_document_view>"
      "${CMAKE_CURRENT_BINARY_DIR}/modulepreload-window.json" --fonts "${aster_text_fixtures}/app")
    set_tests_properties(aster_modulepreload_window_wpt PROPERTIES FIXTURES_REQUIRED modulepreload_window)
  endif()
  set(layer_manifest "${aster_root}/tests/cascade-layers-corpus.json")
  set(layer_cache "${ASTER_DEPENDENCY_CACHE}/wpt-cascade-layers")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${layer_cache}" "${layer_manifest}" COMMAND_ERROR_IS_FATAL ANY)
  add_test(NAME aster_css_layer_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
    "${layer_manifest}" "${layer_cache}" "$<TARGET_FILE:aster_document_view>"
    "${CMAKE_CURRENT_BINARY_DIR}/cascade-layer-wpt.json" --fonts "${aster_text_fixtures}/app")
endif()
add_test(NAME aster_temporal_calendar COMMAND aster_document --app "${aster_root}/tests/modern_web/temporal_calendar"
  --run-ms 0 --stack-limit 4194304)
set_tests_properties(aster_temporal_calendar PROPERTIES PASS_REGULAR_EXPRESSION "TEMPORAL CALENDAR 2497 dates passed")
set(aster_show_picker_manifest "${aster_root}/tests/show-picker-corpus.json")
set(aster_show_picker_cache "${ASTER_DEPENDENCY_CACHE}/wpt-show-picker-049a18c650baf0c98541fa043188514f7452c08b")
add_test(NAME aster_show_picker_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_show_picker_cache}" "${aster_show_picker_manifest}")
set_tests_properties(aster_show_picker_prepare PROPERTIES FIXTURES_SETUP show_picker_wpt)
set(aster_temporal_manifest "${aster_root}/tests/temporal-corpus.json")
set(aster_temporal_cache "${ASTER_DEPENDENCY_CACHE}/wpt-temporal-049a18c650baf0c98541fa043188514f7452c08b")
add_test(NAME aster_temporal_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_temporal_cache}" "${aster_temporal_manifest}")
set_tests_properties(aster_temporal_prepare PROPERTIES FIXTURES_SETUP temporal_wpt)
add_test(NAME aster_temporal_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_temporal_cache}" "${CMAKE_CURRENT_BINARY_DIR}/temporal-wpt.json"
  --manifest "${aster_temporal_manifest}" --stack-limit 4194304)
set_tests_properties(aster_temporal_wpt PROPERTIES FIXTURES_REQUIRED temporal_wpt)
set(aster_wpt_numeric "${ASTER_DEPENDENCY_CACHE}/wpt-numeric-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_numeric}" "${aster_root}/tests/numeric-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_numeric_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_wpt_numeric}" "${CMAKE_CURRENT_BINARY_DIR}/numeric-wpt.json"
  --manifest "${aster_root}/tests/numeric-corpus.json" --stack-limit 4194304)
set(aster_resize_profile_args "")
if(NOT SVG_ENABLE OR NOT XML_ENABLE)
  list(APPEND aster_resize_profile_args --without-svg)
endif()
add_test(NAME aster_resize_observer COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/resize-observer-results.json" --suite resize_observer ${aster_resize_profile_args} --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_test(NAME aster_view_grid COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/grid-results.json" --suite grid --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_executable(aster_grid_fault_test "${aster_root}/tests/grid_fault_test.c")
target_link_libraries(aster_grid_fault_test PRIVATE aster_view aster_posix)
target_include_directories(aster_grid_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_grid_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_grid_fault COMMAND aster_grid_fault_test)
add_test(NAME aster_view_box_metrics COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/boxmetrics-results.json"
  --suite boxmetrics --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_test(NAME aster_css_font_shorthand COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/css-font-results.json"
  --suite css_font --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_test(NAME aster_computed_style_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/computedstyle-results.json"
  --suite computedstyle --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_test(NAME aster_document_ownership_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/documents-results.json"
  --suite documents --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
set(aster_wpt_geometry "${ASTER_DEPENDENCY_CACHE}/wpt-geometry-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_geometry}" "${aster_root}/tests/geometry-corpus.json"
  COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_geometry_view_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_geometry}" "${CMAKE_CURRENT_BINARY_DIR}/geometry-view-wpt.json"
  --manifest "${aster_root}/tests/geometry-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_executable(aster_view_test "${aster_root}/tests/view_test.c")
target_link_libraries(aster_view_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_test aster_text_fixtures)
add_executable(aster_view_script_test "${aster_root}/tests/view_script_test.c")
target_link_libraries(aster_view_script_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_view_script_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_script_test aster_text_fixtures)
add_executable(aster_ime_clipboard_test "${aster_root}/tests/ime_clipboard_test.c")
target_link_libraries(aster_ime_clipboard_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_ime_clipboard_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_ime_clipboard_test aster_text_fixtures)
add_executable(aster_spatial_focus_test "${aster_root}/tests/spatial_focus_test.c")
target_link_libraries(aster_spatial_focus_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_spatial_focus_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_spatial_focus_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_ime_clipboard_${backend} COMMAND aster_ime_clipboard_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_spatial_focus_${backend} COMMAND aster_spatial_focus_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
set(_aster_flow_backend "$<IF:$<BOOL:${ASTER_BACKEND_ROMAN}>,roman,$<IF:$<BOOL:${ASTER_BACKEND_CAIRO}>,cairo,thorvg>>")
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_view_script_roman COMMAND aster_view_script_test "${aster_text_fixtures}/app" roman)
  add_test(NAME aster_view_roman COMMAND aster_view_test "${aster_text_fixtures}/app" roman)
  add_test(NAME aster_view_flex_roman COMMAND aster_view_test "${aster_text_fixtures}/app" roman flex)
  add_test(NAME aster_view_inline_roman COMMAND aster_view_test "${aster_text_fixtures}/app" roman inline)
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_view_script_cairo COMMAND aster_view_script_test "${aster_text_fixtures}/app" cairo)
  add_test(NAME aster_view_cairo COMMAND aster_view_test "${aster_text_fixtures}/app" cairo)
  add_test(NAME aster_view_flex_cairo COMMAND aster_view_test "${aster_text_fixtures}/app" cairo flex)
  add_test(NAME aster_view_inline_cairo COMMAND aster_view_test "${aster_text_fixtures}/app" cairo inline)
endif()
if(ASTER_BACKEND_ROMAN OR ASTER_BACKEND_CAIRO OR ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_flow COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-flow-results.json"
    --backend "${_aster_flow_backend}")
  add_test(NAME aster_view_flex_geometry COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-flex-results.json"
    --corpus "${aster_root}/tests/view-flex-corpus.json" --backend "${_aster_flow_backend}")
  add_test(NAME aster_view_fragments COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-fragments-results.json"
    --corpus "${aster_root}/tests/view-fragments-corpus.json" --fragments --backend "${_aster_flow_backend}")
  add_test(NAME aster_view_inline_geometry COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-inline-edges-results.json"
    --corpus "${aster_root}/tests/view-inline-edges-corpus.json" --fragments --backend "${_aster_flow_backend}")
endif()
set(aster_view_fixtures "${CMAKE_CURRENT_BINARY_DIR}/view-fixtures")
add_custom_command(OUTPUT "${aster_view_fixtures}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_view_fixtures}"
    "${aster_root}/examples/view-flow" "${aster_text_fixtures}/app"
  DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
    "${aster_root}/examples/view-flow/index.html" "${aster_root}/examples/view-flow/app.css" "${aster_root}/examples/view-flow/app.js" VERBATIM)
add_custom_target(aster_view_fixtures DEPENDS "${aster_view_fixtures}/ready")
# Resource-only fixture is also used by the headless interaction probe.
set(aster_range_fixtures "${CMAKE_CURRENT_BINARY_DIR}/range-fixtures")
add_custom_command(OUTPUT "${aster_range_fixtures}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_range_fixtures}"
    "${aster_root}/examples/range-controls" "${aster_text_fixtures}/app"
  DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
    "${aster_root}/examples/range-controls/index.html" "${aster_root}/examples/range-controls/app.css" "${aster_root}/examples/range-controls/app.js" VERBATIM)
add_custom_target(aster_range_fixtures DEPENDS "${aster_range_fixtures}/ready")
add_library(aster_meditation STATIC "${aster_root}/platform/meditation/meditation.c"
  "${aster_root}/platform/meditation/png.c" "${aster_miniz_source_SOURCE_DIR}/miniz_tdef.c")
target_include_directories(aster_meditation PUBLIC "${aster_root}/platform/meditation" "${aster_root}/include"
  PRIVATE "${aster_miniz_source_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(aster_meditation PRIVATE MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ARCHIVE_APIS MINIZ_NO_ZLIB_APIS MINIZ_NO_MALLOC)
target_link_libraries(aster_meditation INTERFACE "$<LINK_ONLY:aster_miniz>")

if(TARGET aster_posix)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_range_render_comparison COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_range_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_range_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/range-render")
  endif()
  add_executable(aster_view_demo "${aster_root}/host/view_demo.c" "${aster_root}/host/pages.c")
  add_custom_command(TARGET aster_view_demo POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E create_symlink "$<TARGET_FILE_NAME:aster_view_demo>" "$<TARGET_FILE_DIR:aster_view_demo>/aster"
    VERBATIM)
  set(console_fonts NotoSans-Regular.ttf NotoNaskhArabic-Regular.ttf NotoSansCJKsc-Regular.otf noto-cjk-LICENSE.txt noto-fonts-LICENSE.txt)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" name)
    if(ASTER_BACKEND_${name})
      add_test(NAME aster_frame_trace_region_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/frame_trace_region.py" "$<TARGET_FILE:aster_view_demo>" "${backend}" "${aster_text_fixtures}/app")
      add_test(NAME aster_latency_host_cli_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/latency_host_cli.py" "$<TARGET_FILE:aster_view_demo>" "${backend}")
    endif()
  endforeach()
  if(aster_desktop_console)
    target_sources(aster_view_demo PRIVATE "${aster_root}/host/console.c")
    target_link_libraries(aster_view_demo PRIVATE aster_quickjs)
    # libedit adds line editing and session history on TTYs. Pipes and minimal
    # desktop builds use the same command handler with ordinary POSIX input.
    include(CheckIncludeFile)
    if(APPLE)
      check_include_file("readline/readline.h" aster_has_edit_header)
    else()
      check_include_file("editline/readline.h" aster_has_edit_header)
    endif()
    find_library(aster_edit_library NAMES edit)
    if(aster_has_edit_header AND aster_edit_library)
      target_compile_definitions(aster_view_demo PRIVATE ASTER_CONSOLE_LIBEDIT=1)
      target_link_libraries(aster_view_demo PRIVATE "${aster_edit_library}")
    endif()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/console-index.html"
      CONTENT "<!doctype html><html><head><title>Aster Console</title></head><body></body></html>\n")
    list(TRANSFORM console_fonts PREPEND "${aster_text_fixtures}/app/" OUTPUT_VARIABLE font_sources)
    add_custom_command(TARGET aster_view_demo POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:aster_view_demo>/console-app"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/console-index.html" "$<TARGET_FILE_DIR:aster_view_demo>/console-app/index.html"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${font_sources} "$<TARGET_FILE_DIR:aster_view_demo>/console-app"
      VERBATIM)
    add_test(NAME aster_desktop_console COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/desktop_console.py" "$<TARGET_FILE:aster_view_demo>")
    foreach(backend IN ITEMS roman cairo thorvg)
      string(TOUPPER "${backend}" name)
      if(ASTER_BACKEND_${name})
        add_test(NAME aster_meditation_capture_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/meditation_capture.py" "$<TARGET_FILE:aster_view_demo>" "${backend}")
      endif()
    endforeach()
    if(NET_ENABLE AND HTTP_ENABLE)
      add_test(NAME aster_navigation_source_http COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/navigation_response.py" "$<TARGET_FILE:aster_view_demo>")
      if(ASTER_INSPECTOR_ENABLE AND NOT MCU_OPTIMIZE)
        foreach(backend IN ITEMS roman cairo thorvg)
          string(TOUPPER "${backend}" name)
          if(ASTER_BACKEND_${name})
            add_test(NAME aster_view_spa_workflow_${backend} COMMAND "${Python3_EXECUTABLE}"
              "${aster_root}/tests/view_spa_workflow.py" "$<TARGET_FILE:aster_view_demo>" "${backend}"
              "$<TARGET_FILE_DIR:aster_view_demo>/console-app" "${aster_root}/tools")
          endif()
        endforeach()
      endif()
    endif()
  else()
    # Remove only files produced by a previous enabled build in the same tree.
    # Keep this per target configuration (Debug/Release may be built separately).
    list(TRANSFORM console_fonts PREPEND "$<TARGET_FILE_DIR:aster_view_demo>/console-app/" OUTPUT_VARIABLE staged_fonts)
    add_custom_command(TARGET aster_view_demo POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E rm -f "${CMAKE_CURRENT_BINARY_DIR}/console-index.html"
        "$<TARGET_FILE_DIR:aster_view_demo>/console-app/index.html" ${staged_fonts} VERBATIM)
    add_test(NAME aster_desktop_console_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/desktop_console.py"
      "$<TARGET_FILE:aster_view_demo>" --disabled "${aster_range_fixtures}/app")
  endif()
  if(NET_ENABLE AND HTTP_ENABLE)
    add_test(NAME aster_navigation_referrer COMMAND "${Python3_EXECUTABLE}"
      "${aster_root}/tests/modern_web/navigation_referrer.py" "$<TARGET_FILE:aster_view_demo>"
      --app "${aster_range_fixtures}/app")
  endif()
  add_dependencies(aster_view_demo aster_range_fixtures)
  target_link_libraries(aster_view_demo PRIVATE aster_view aster_script aster_meditation aster_posix)
  if(TARGET aster_sdl)
    target_link_libraries(aster_view_demo PRIVATE aster_sdl)
  else()
    target_compile_definitions(aster_view_demo PRIVATE ASTER_MEDITATION_ONLY=1)
  endif()
  if(TARGET aster_posix_storage)
    target_link_libraries(aster_view_demo PRIVATE aster_posix_storage)
  endif()
  if(EMB_ENABLE AND EMB_MOCK_ENABLE)
    target_compile_definitions(aster_view_demo PRIVATE ASTER_EMB_DEMO=1)
    target_link_libraries(aster_view_demo PRIVATE aster_emb_mock)
  endif()
  target_compile_options(aster_view_demo PRIVATE -Wall -Wextra -Wpedantic -Werror)
  aster_apply_desktop_stack(aster_view_demo)
  if(ASTER_SANITIZE)
    target_compile_definitions(aster_view_demo PRIVATE ASTER_SANITIZED_HOST=1)
  endif()
  foreach(backend IN ITEMS roman cairo thorvg)
    string(TOUPPER "${backend}" upper_backend)
    if(ASTER_BACKEND_${upper_backend})
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_pending_navigation_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/pending_navigation.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${backend}")
      endif()
      if(SVG_ENABLE)
        add_test(NAME aster_input_state_scope_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/input_state_scope.py" "${backend}" "$<TARGET_FILE:aster_view_demo>"
          "${CMAKE_CURRENT_BINARY_DIR}/input-state-scope-${backend}" --fonts "${aster_text_fixtures}/app" --no-png)
      endif()
      add_test(NAME aster_data_url_scripts_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/data_scripts.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}" --digests "$<IF:$<TARGET_EXISTS:aster_tls_tfpsacrypto>,ON,OFF>")
      add_test(NAME aster_window_content_handlers_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/window_handlers.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_search_history_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/search_history.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${backend}")
        add_test(NAME aster_window_runtime_errors_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/runtime_errors.py" aster "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${backend}")
      endif()
      add_test(NAME aster_document_visibility_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/document_visibility.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_relational_selectors_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/relational_selectors.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_subtle_digest_page_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/subtle_digest.py" --view "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}" "$<IF:$<TARGET_EXISTS:aster_tls_tfpsacrypto>,ON,OFF>")
    endif()
  endforeach()
  add_dependencies(aster_view_demo aster_view_fixtures)
endif()
if(NOT ASTER_HEADLESS_ONLY)
  set(inline_image_options)
  if(SVG_ENABLE AND XML_ENABLE)
    list(APPEND inline_image_options --svg)
  endif()
  if(NOT NET_ENABLE OR NOT HTTP_ENABLE)
    list(APPEND inline_image_options --local-only)
  endif()
  foreach(backend IN ITEMS roman cairo thorvg)
    string(TOUPPER "${backend}" upper_backend)
    if(ASTER_BACKEND_${upper_backend})
      add_test(NAME aster_table_geometry_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/table_geometry.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_cascade_layer_paint_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/cascade_layer_paint.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_virtual_plane_clip_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/virtual_plane_clip.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_line_alignment_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/line_alignment.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_attribute_cascade_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/attribute_cascade.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_binary_palette_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/binary_palette.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/binary-palette-${backend}" --backend "${backend}")
      add_test(NAME aster_custom_element_surface_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/custom_elements.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/custom-element-${backend}" --backend "${backend}")
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_coded_page_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/coded_page.py" "${backend}" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/coded-page-${backend}")
      endif()
      if(WEBP_ENABLE)
        add_test(NAME aster_webp_surfaces_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/webp_surfaces.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${backend}")
      endif()
      add_test(NAME aster_ellipsis_pixels_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/ellipsis_pixels.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_window_box_trace_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/viewport_boxes.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_inline_image_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/inline_images.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" --backend "${backend}" ${inline_image_options})
      add_test(NAME aster_input_task_batch_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/input_task_batch.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      set(script_route_modes directory package)
      if(NET_ENABLE AND HTTP_ENABLE)
        list(APPEND script_route_modes http)
      endif()
      foreach(mode IN LISTS script_route_modes)
        add_test(NAME aster_script_route_${backend}_${mode} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/script_route.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/script-route-${backend}-${mode}"
          --mode "${mode}" --backend "${backend}" --headless)
      endforeach()
      add_test(NAME aster_script_windows_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/script_windows.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_related_documents_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/page_lifecycle.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_storage_navigation_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/storage_navigation.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${backend}")
        if(TARGET aster_posix_storage)
          add_test(NAME aster_storage_profile_navigation_${backend} COMMAND "${Python3_EXECUTABLE}"
            "${aster_root}/tests/modern_web/storage_navigation.py" "$<TARGET_FILE:aster_view_demo>"
            "${aster_text_fixtures}/app" "${backend}" --durable)
        endif()
        add_test(NAME aster_desktop_resource_limit_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/large_resources.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" --backend "${backend}")
        if(TLS_ENABLE)
          add_test(NAME aster_pending_tls_${backend} COMMAND "${Python3_EXECUTABLE}"
            "${aster_root}/tests/modern_web/pending_tls.py" "$<TARGET_FILE:aster_view_demo>"
            "${aster_text_fixtures}/app" "${backend}")
          add_test(NAME aster_persistent_styles_${backend} COMMAND "${Python3_EXECUTABLE}"
            "${aster_root}/tests/modern_web/persistent_styles.py" "$<TARGET_FILE:aster_view_demo>"
            "${aster_text_fixtures}/app" "${backend}")
        endif()
        add_test(NAME aster_cors_preflight_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/cors_preflight.py" aster "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/cors-preflight-${backend}" --view "${backend}")
        add_test(NAME aster_link_catalog_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/link_catalog.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/link-catalog-${backend}" --backend "${backend}")
        add_test(NAME aster_document_resource_queue_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/resource_pressure.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" --backend "${backend}")
      endif()
    endif()
  endforeach()
  add_dependencies(aster_view_demo aster_text_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_render_comparison COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_view_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}")
  endif()
endif()
if(ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_script_thorvg COMMAND aster_view_script_test "${aster_text_fixtures}/app" thorvg)
  add_test(NAME aster_view_thorvg COMMAND aster_view_test "${aster_text_fixtures}/app" thorvg)
  add_test(NAME aster_view_flex_thorvg COMMAND aster_view_test "${aster_text_fixtures}/app" thorvg flex)
  add_test(NAME aster_view_inline_thorvg COMMAND aster_view_test "${aster_text_fixtures}/app" thorvg inline)
endif()

add_test(NAME aster_view_scroll_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/scroll-results.json"
  --suite scroll --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_executable(aster_view_scroll_test "${aster_root}/tests/view_scroll_test.c")
target_link_libraries(aster_view_scroll_test PRIVATE aster_view aster_posix)
target_compile_options(aster_view_scroll_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_scroll_test aster_text_fixtures)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_view_scroll_roman COMMAND aster_view_scroll_test "${aster_text_fixtures}/app" roman)
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_view_scroll_cairo COMMAND aster_view_scroll_test "${aster_text_fixtures}/app" cairo)
endif()
if(ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_scroll_thorvg COMMAND aster_view_scroll_test "${aster_text_fixtures}/app" thorvg)
endif()

add_test(NAME aster_scroll_methods_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/scroll-methods-results.json"
  --suite scroll_methods --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_executable(aster_scroll_events_test "${aster_root}/tests/scroll_events_test.c")
target_link_libraries(aster_scroll_events_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_scroll_events_test PRIVATE "${aster_root}/src/core")
target_compile_options(aster_scroll_events_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_scroll_events_test aster_text_fixtures)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_scroll_events_roman COMMAND aster_scroll_events_test "${aster_text_fixtures}/app" roman)
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_scroll_events_cairo COMMAND aster_scroll_events_test "${aster_text_fixtures}/app" cairo)
endif()
if(ASTER_BACKEND_THORVG)
  add_test(NAME aster_scroll_events_thorvg COMMAND aster_scroll_events_test "${aster_text_fixtures}/app" thorvg)
endif()

add_test(NAME aster_scroll_events_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/scroll-events-results.json"
  --suite scroll_events --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)

add_test(NAME aster_scroll_quirks_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/scroll-quirks-results.json"
  --suite scroll_quirks --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)

add_test(NAME aster_scroll_promises_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/scroll-promises-results.json"
  --suite scroll_promises --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)

add_executable(aster_scroll_promises_test "${aster_root}/tests/scroll_promises_test.c")
target_link_libraries(aster_scroll_promises_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_scroll_promises_test PRIVATE "${aster_root}/src/core")
target_compile_options(aster_scroll_promises_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_scroll_promises_test aster_text_fixtures)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_scroll_promises_roman COMMAND aster_scroll_promises_test "${aster_text_fixtures}/app" roman)
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_scroll_promises_cairo COMMAND aster_scroll_promises_test "${aster_text_fixtures}/app" cairo)
endif()
if(ASTER_BACKEND_THORVG)
  add_test(NAME aster_scroll_promises_thorvg COMMAND aster_scroll_promises_test "${aster_text_fixtures}/app" thorvg)
endif()

add_test(NAME aster_interaction_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/interaction-results.json"
  --suite interaction --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)

add_executable(aster_view_input_test "${aster_root}/tests/view_input_test.c")
add_executable(aster_view_ui_test "${aster_root}/tests/view_ui_test.c")
target_link_libraries(aster_view_ui_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_ui_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_ui_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_ui_test aster_text_fixtures)
add_executable(aster_view_filter_test "${aster_root}/tests/view_filter_test.c")
target_link_libraries(aster_view_filter_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_filter_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_filter_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_filter_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_ui_fault_${backend} COMMAND aster_view_ui_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_filter_fault_${backend} COMMAND aster_view_filter_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_float_fault_${backend} COMMAND aster_view_test "${aster_text_fixtures}/app" "${backend}" float)
    if(BACKDROP_FILTER_ENABLE)
      add_test(NAME aster_view_backdrop_fault_${backend} COMMAND aster_view_filter_test "${aster_text_fixtures}/app" "${backend}" --backdrop)
      if(TARGET aster_view_demo)
        add_test(NAME aster_view_backdrop_pixels_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/backdrop_view.py"
          "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      endif()
    endif()
    if(TARGET aster_view_demo)
      add_test(NAME aster_default_ui_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/default_ui.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_view_float_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/float_view.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_view_filter_pixels_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/filter_view.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
    endif()
  endif()
endforeach()
add_executable(aster_editor_commands_test "${aster_root}/tests/editor_commands_test.c")
target_link_libraries(aster_editor_commands_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_editor_commands_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_editor_commands_test aster_text_fixtures)
add_executable(aster_spa_dom_interaction_test "${aster_root}/tests/spa_dom_interaction_test.c")
target_link_libraries(aster_spa_dom_interaction_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_spa_dom_interaction_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_spa_dom_interaction_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_spa_dom_interaction_test aster_text_fixtures)
foreach(backend IN ITEMS roman cairo thorvg)
  string(TOUPPER "${backend}" upper_backend)
  if(ASTER_BACKEND_${upper_backend})
    add_test(NAME aster_editor_commands_${backend} COMMAND aster_editor_commands_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_spa_dom_interaction_${backend} COMMAND aster_spa_dom_interaction_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
target_link_libraries(aster_view_input_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_input_test PRIVATE "${aster_root}/src/core")
target_compile_options(aster_view_input_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_editor_commands_test PRIVATE ASTER_TEST_SANITIZED=1)
  target_compile_definitions(aster_spa_dom_interaction_test PRIVATE ASTER_TEST_SANITIZED=1)
  target_compile_definitions(aster_view_input_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_input_test aster_text_fixtures)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_view_input_roman COMMAND aster_view_input_test "${aster_text_fixtures}/app" roman)
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_view_input_cairo COMMAND aster_view_input_test "${aster_text_fixtures}/app" cairo)
endif()
if(ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_input_thorvg COMMAND aster_view_input_test "${aster_text_fixtures}/app" thorvg)
endif()

add_executable(aster_view_classic_scrollbar_test "${aster_root}/tests/view_classic_scrollbar_test.c")
target_link_libraries(aster_view_classic_scrollbar_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_classic_scrollbar_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_classic_scrollbar_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_classic_scrollbar_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_classic_scrollbar_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_classic_scrollbar_${backend} COMMAND aster_view_classic_scrollbar_test "${aster_text_fixtures}/app" "${backend}")
    if(TARGET aster_view_demo)
      add_test(NAME aster_classic_scrollbars_meditation_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/classic_scrollbars.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
    endif()
  endif()
endforeach()

if(NOT ASTER_HEADLESS_ONLY)
  set(aster_input_fixtures "${CMAKE_CURRENT_BINARY_DIR}/input-fixtures")
  add_custom_command(OUTPUT "${aster_input_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_input_fixtures}"
      "${aster_root}/examples/input-actions" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/input-actions/index.html" "${aster_root}/examples/input-actions/app.css" "${aster_root}/examples/input-actions/app.js" VERBATIM)
  add_custom_target(aster_input_fixtures DEPENDS "${aster_input_fixtures}/ready")
  add_dependencies(aster_view_demo aster_input_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_input_render_comparison COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_input_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_input_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/input-render")
  endif()
endif()

if(SVG_ENABLE AND TARGET aster_view_demo)
  set(aster_svg_input_fixtures "${CMAKE_CURRENT_BINARY_DIR}/svg-input-fixtures")
  add_custom_command(OUTPUT "${aster_svg_input_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_svg_input_fixtures.py"
      "${aster_svg_input_fixtures}" "${aster_text_fixtures}/app"
    DEPENDS "${aster_root}/tests/make_svg_input_fixtures.py" "${aster_root}/tools/pack.py"
      "${aster_root}/examples/svg-input/index.html" "${aster_root}/examples/svg-input/README.md"
      "${aster_text_fixtures}/ready" VERBATIM)
  add_custom_target(aster_svg_input_fixtures DEPENDS "${aster_svg_input_fixtures}/ready")
  add_dependencies(aster_svg_input_fixtures aster_text_fixtures)
  add_dependencies(aster_view_demo aster_svg_input_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_svg_input_application COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_input_app.py"
      --binary "$<TARGET_FILE:aster_view_demo>" --fixtures "${aster_svg_input_fixtures}"
      --output "${CMAKE_CURRENT_BINARY_DIR}/svg-input-application")
  endif()
endif()

add_executable(aster_view_control_test "${aster_root}/tests/view_control_test.c")
target_link_libraries(aster_view_control_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_control_test PRIVATE "${aster_root}/src/core" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/css" "${aster_root}/src/view" "${aster_root}/src/graphics")
target_compile_options(aster_view_control_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_control_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_control_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_controls_${backend} COMMAND aster_view_control_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

if(NOT ASTER_HEADLESS_ONLY)
  set(aster_control_fixtures "${CMAKE_CURRENT_BINARY_DIR}/control-fixtures")
  add_custom_command(OUTPUT "${aster_control_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_control_fixtures}"
      "${aster_root}/examples/text-controls" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/text-controls/index.html" "${aster_root}/examples/text-controls/app.css" "${aster_root}/examples/text-controls/app.js" VERBATIM)
  add_custom_target(aster_control_fixtures DEPENDS "${aster_control_fixtures}/ready")
  add_dependencies(aster_view_demo aster_control_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_control_render_comparison COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_control_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_control_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/control-render")
  endif()
endif()

add_executable(aster_view_form_test "${aster_root}/tests/view_form_test.c")
target_link_libraries(aster_view_form_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_form_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_form_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_form_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_form_test aster_text_fixtures)
if(TARGET aster_view_demo)
  set(aster_wpt_number_edit "${ASTER_DEPENDENCY_CACHE}/wpt-number-edit-049a18c650baf0c98541fa043188514f7452c08b")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_number_edit}" "${aster_root}/tests/number-edit-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
  configure_file("${aster_root}/tests/modern_web/logical_box.html" "${aster_text_fixtures}/app/logical_box.html" COPYONLY)
endif()
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_progress_${backend} COMMAND aster_view_form_test "${aster_text_fixtures}/app" "${backend}" --progress)
    add_test(NAME aster_view_input_buttons_${backend} COMMAND aster_view_form_test "${aster_text_fixtures}/app" "${backend}" --buttons)
    add_test(NAME aster_view_submissions_${backend} COMMAND aster_view_form_test "${aster_text_fixtures}/app" "${backend}" --submissions)
    if(TARGET aster_view_demo)
      add_test(NAME aster_media_group_paint_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/media_group_paint.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_border_styles_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/border_styles.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_logical_box_${backend} COMMAND aster_view_demo --meditation --app "${aster_text_fixtures}/app"
        --backend "${backend}" --entry logical_box.html --frames 1)
      set_tests_properties(aster_logical_box_${backend} PROPERTIES PASS_REGULAR_EXPRESSION "LOGICAL_BOX_OK"
        FAIL_REGULAR_EXPRESSION "exceptions=[1-9];status=[^o]")
      add_test(NAME aster_radio_validation_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/radio_validation.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_constraint_feedback_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/constraint_feedback.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_placeholder_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/placeholder.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_input_focus_feedback_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/input_focus_feedback.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      set_tests_properties(aster_input_focus_feedback_${backend} PROPERTIES LABELS "budget-8")
      add_test(NAME aster_number_edit_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/number_edit.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_show_picker_wpt_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/show_picker_wpt.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}" "${aster_show_picker_cache}" "${CMAKE_CURRENT_BINARY_DIR}/picker-wpt-${backend}")
      set_tests_properties(aster_show_picker_wpt_${backend} PROPERTIES FIXTURES_REQUIRED show_picker_wpt)
      add_test(NAME aster_show_picker_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/show_picker.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_picker_activation_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/picker_activation.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_temporal_values_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/temporal_values.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_value_fields_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/value_fields.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/value-fields-${backend}")
      add_test(NAME aster_number_spin_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/number_spin.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_numeric_form_feedback_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/numeric_form_feedback.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      set_tests_properties(aster_numeric_form_feedback_${backend} PROPERTIES LABELS "budget-8")
      add_test(NAME aster_web_forms_integration_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/web_forms_integration.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      set_tests_properties(aster_web_forms_integration_${backend} PROPERTIES LABELS "budget-8")
      add_test(NAME aster_number_edit_wpt_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/number_edit_wpt.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}" "${aster_wpt_number_edit}")
      add_test(NAME aster_validity_selectors_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/validity_selectors.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_file_control_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/file_control.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
    endif()
    add_test(NAME aster_view_links_${backend} COMMAND aster_view_form_test "${aster_text_fixtures}/app" "${backend}" --links)
    add_test(NAME aster_view_forms_${backend} COMMAND aster_view_form_test "${aster_text_fixtures}/app" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/forms-${backend}.argb")
  endif()
endforeach()

if(NOT ASTER_HEADLESS_ONLY)
  set(aster_ui_fixtures "${CMAKE_CURRENT_BINARY_DIR}/default-ui-fixtures")
  add_custom_command(OUTPUT "${aster_ui_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_alpha_fixtures.py" "${aster_ui_fixtures}"
      "${aster_root}/examples/default-ui" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_alpha_fixtures.py" "${aster_root}/tools/pack.py" "${aster_root}/examples/default-ui/index.html" VERBATIM)
  add_custom_target(aster_default_ui_fixtures DEPENDS "${aster_ui_fixtures}/ready")
  add_dependencies(aster_view_demo aster_default_ui_fixtures)
  set(aster_progress_fixtures "${CMAKE_CURRENT_BINARY_DIR}/progress-fixtures")
  add_custom_command(OUTPUT "${aster_progress_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_progress_fixtures}"
      "${aster_root}/examples/progress" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py" "${aster_root}/examples/progress/index.html" VERBATIM)
  add_custom_target(aster_progress_fixtures DEPENDS "${aster_progress_fixtures}/ready")
  add_dependencies(aster_view_demo aster_progress_fixtures)
  set(aster_form_fixtures "${CMAKE_CURRENT_BINARY_DIR}/form-fixtures")
  add_custom_command(OUTPUT "${aster_form_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_form_fixtures}"
      "${aster_root}/examples/form-controls" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/form-controls/index.html" "${aster_root}/examples/form-controls/app.css" "${aster_root}/examples/form-controls/app.js" VERBATIM)
  add_custom_target(aster_form_fixtures DEPENDS "${aster_form_fixtures}/ready")
  add_dependencies(aster_view_demo aster_form_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_form_render_comparison COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_form_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_form_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/form-render")
  endif()
endif()

add_executable(aster_view_select_test "${aster_root}/tests/view_select_test.c")
target_link_libraries(aster_view_select_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_select_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_select_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_select_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_select_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_select_${backend} COMMAND aster_view_select_test "${aster_text_fixtures}/app" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/select-${backend}.argb")
  endif()
endforeach()

if(NOT ASTER_HEADLESS_ONLY)
  set(aster_select_fixtures "${CMAKE_CURRENT_BINARY_DIR}/select-fixtures")
  add_custom_command(OUTPUT "${aster_select_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_select_fixtures}"
      "${aster_root}/examples/select-controls" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/select-controls/index.html" "${aster_root}/examples/select-controls/app.css" "${aster_root}/examples/select-controls/app.js")
  add_custom_target(aster_select_fixtures DEPENDS "${aster_select_fixtures}/ready")
  add_dependencies(aster_view_demo aster_select_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_select_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_select_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_select_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/select-render")
  endif()
endif()

add_executable(aster_view_position_test "${aster_root}/tests/view_position_test.c")
target_link_libraries(aster_view_position_test PRIVATE aster_view aster_posix)
target_compile_options(aster_view_position_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_position_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_position_${backend} COMMAND aster_view_position_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
if(ASTER_BACKEND_ROMAN OR ASTER_BACKEND_CAIRO OR ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_position_geometry COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-position-results.json"
    --corpus "${aster_root}/tests/view-position-corpus.json" --backend "${_aster_flow_backend}")
endif()
add_test(NAME aster_positioning_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/positioning-results.json"
  --suite positioning --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
set(aster_wpt_position "${ASTER_DEPENDENCY_CACHE}/wpt-position-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_position}" "${aster_root}/tests/positioning-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_positioning_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_position}" "${CMAKE_CURRENT_BINARY_DIR}/positioning-wpt.json"
  --manifest "${aster_root}/tests/positioning-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
if(NOT ASTER_HEADLESS_ONLY)
  set(aster_position_fixtures "${CMAKE_CURRENT_BINARY_DIR}/position-fixtures")
  add_custom_command(OUTPUT "${aster_position_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_position_fixtures}"
      "${aster_root}/examples/position-lab" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/position-lab/index.html" "${aster_root}/examples/position-lab/app.css" "${aster_root}/examples/position-lab/app.js" VERBATIM)
  add_custom_target(aster_position_fixtures DEPENDS "${aster_position_fixtures}/ready")
  add_dependencies(aster_view_demo aster_position_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_positioning_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_position_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_position_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/position-render")
  endif()
endif()

add_executable(aster_view_stack_test "${aster_root}/tests/view_stack_test.c")
target_link_libraries(aster_view_stack_test PRIVATE aster_view aster_posix)
target_compile_options(aster_view_stack_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_stack_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_stack_${backend} COMMAND aster_view_stack_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_stack_pixels_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_stack.py"
      "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/stack-pixels-${backend}.json" --backend "${backend}")
  endif()
endforeach()
add_test(NAME aster_stacking_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/stacking-results.json"
  --suite stacking --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
if(NOT ASTER_HEADLESS_ONLY)
  set(aster_stack_fixtures "${CMAKE_CURRENT_BINARY_DIR}/stack-fixtures")
  add_custom_command(OUTPUT "${aster_stack_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_stack_fixtures}"
      "${aster_root}/examples/stack-lab" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/stack-lab/index.html" "${aster_root}/examples/stack-lab/app.css" "${aster_root}/examples/stack-lab/app.js" VERBATIM)
  add_custom_target(aster_stack_fixtures DEPENDS "${aster_stack_fixtures}/ready")
  add_dependencies(aster_view_demo aster_stack_fixtures)
endif()
if(NOT ASTER_HEADLESS_ONLY AND ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
  add_test(NAME aster_stacking_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_stack_render.py"
    "$<TARGET_FILE:aster_view_demo>" "${aster_stack_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/stack-render")
endif()

add_test(NAME aster_transform_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/transforms-results.json"
  --suite transforms --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
if(ASTER_BACKEND_ROMAN OR ASTER_BACKEND_CAIRO OR ASTER_BACKEND_THORVG)
  add_test(NAME aster_view_transform_geometry COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_flow.py"
    "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/view-transform-results.json"
    --corpus "${aster_root}/tests/view-transform-corpus.json" --fragments --backend "${_aster_flow_backend}")
endif()
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_transform_pixels_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_stack.py"
      "$<TARGET_FILE:aster_view_runner>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/transform-pixels-${backend}.json"
      --backend "${backend}" --corpus "${aster_root}/tests/view-transform-pixels.json")
  endif()
endforeach()
set(aster_wpt_transforms "${ASTER_DEPENDENCY_CACHE}/wpt-transforms-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_transforms}" "${aster_root}/tests/transforms-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_transforms_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_transforms}" "${CMAKE_CURRENT_BINARY_DIR}/transforms-wpt.json"
  --manifest "${aster_root}/tests/transforms-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_test(NAME aster_media_failure_local COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/media_failure.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
add_test(NAME aster_text_track_lifecycle COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/media_failure.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" --tracks)
if(NET_ENABLE AND HTTP_ENABLE)
  add_test(NAME aster_promise_rejection_origins COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/promise_rejection_origins.py"
    aster "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/promise-rejection-origins.json" --fonts "${aster_text_fixtures}/app")
  set(tracks_corpus "${ASTER_DEPENDENCY_CACHE}/wpt-text-tracks")
  set(tracks_manifest "${aster_root}/tests/text-tracks-corpus.json")
  add_test(NAME aster_text_track_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${tracks_corpus}" "${tracks_manifest}")
  set_tests_properties(aster_text_track_prepare PROPERTIES FIXTURES_SETUP text_track_corpus)
  add_test(NAME aster_text_track_window COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
    "${tracks_manifest}" "${tracks_corpus}" "$<TARGET_FILE:aster_document_view>"
    "${CMAKE_CURRENT_BINARY_DIR}/text-tracks.json" --fonts "${aster_text_fixtures}/app")
  set_tests_properties(aster_text_track_window PROPERTIES FIXTURES_REQUIRED text_track_corpus)
  add_test(NAME aster_media_failure_network COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/media_failure.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" --network)
  set(media_corpus "${ASTER_DEPENDENCY_CACHE}/wpt-media-failure")
  set(media_manifest "${aster_root}/tests/media-failure-corpus.json")
  add_test(NAME aster_media_failure_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${media_corpus}" "${media_manifest}")
  set_tests_properties(aster_media_failure_prepare PROPERTIES FIXTURES_SETUP media_failure_corpus)
  add_test(NAME aster_media_failure_window COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
    "${media_manifest}" "${media_corpus}" "$<TARGET_FILE:aster_document_view>"
    "${CMAKE_CURRENT_BINARY_DIR}/media-failure.json" --fonts "${aster_text_fixtures}/app")
  set_tests_properties(aster_media_failure_window PROPERTIES FIXTURES_REQUIRED media_failure_corpus)
endif()
set(aster_wpt_dom_matrix "${ASTER_DEPENDENCY_CACHE}/wpt-dom-matrix")
add_test(NAME aster_dom_matrix_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_dom_matrix}" "${aster_root}/tests/dom-matrix-corpus.json")
set_tests_properties(aster_dom_matrix_wpt_prepare PROPERTIES FIXTURES_SETUP dom_matrix_corpus)
add_test(NAME aster_dom_matrix_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_dom_matrix}" "${CMAKE_CURRENT_BINARY_DIR}/dom-matrix-wpt.json"
  --manifest "${aster_root}/tests/dom-matrix-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304
  --compare-known-failures "${aster_root}/tests/dom-matrix-known-failures.json")
set_tests_properties(aster_dom_matrix_wpt PROPERTIES FIXTURES_REQUIRED dom_matrix_corpus)
add_executable(aster_view_transform_test "${aster_root}/tests/view_transform_test.c")
target_link_libraries(aster_view_transform_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_view_transform_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_transform_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_transform_${backend} COMMAND aster_view_transform_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
if(NOT ASTER_HEADLESS_ONLY)
  set(aster_transform_fixtures "${CMAKE_CURRENT_BINARY_DIR}/transform-fixtures")
  add_custom_command(OUTPUT "${aster_transform_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_transform_fixtures}"
      "${aster_root}/examples/transform-lab" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/transform-lab/index.html" "${aster_root}/examples/transform-lab/app.css" "${aster_root}/examples/transform-lab/app.js" VERBATIM)
  add_custom_target(aster_transform_fixtures DEPENDS "${aster_transform_fixtures}/ready")
  add_dependencies(aster_view_demo aster_transform_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_transform_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_transform_render.py"
      "$<TARGET_FILE:aster_view_demo>" "${aster_transform_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/transform-render")
  endif()
endif()

add_executable(aster_view_transition_test "${aster_root}/tests/view_transition_test.c")
target_link_libraries(aster_view_transition_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_transition_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_transition_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_view_compositor_test "${aster_root}/tests/view_compositor_test.c")
target_link_libraries(aster_view_compositor_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_compositor_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_compositor_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_view_layer_compositor_test "${aster_root}/tests/view_layer_compositor_test.c")
target_link_libraries(aster_view_layer_compositor_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_layer_compositor_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_layer_compositor_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_view_long_scroll_test "${aster_root}/tests/view_long_scroll_test.c")
target_link_libraries(aster_view_long_scroll_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_long_scroll_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_long_scroll_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_view_persistent_tree_test "${aster_root}/tests/view_persistent_tree_test.c")
target_link_libraries(aster_view_persistent_tree_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_persistent_tree_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_persistent_tree_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_visual_viewport_test "${aster_root}/tests/visual_viewport_test.c")
target_link_libraries(aster_visual_viewport_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_visual_viewport_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_visual_viewport_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_visual_viewport_test aster_text_fixtures)
add_executable(aster_display_density_test "${aster_root}/tests/display_density_test.c")
target_link_libraries(aster_display_density_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_display_density_test PRIVATE "${aster_root}/src/text" "${aster_root}/src/core" "${aster_gfx}" "${aster_xfont_dir}/include")
target_compile_options(aster_display_density_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_display_density_test aster_text_fixtures)
add_dependencies(aster_view_compositor_test aster_text_fixtures)
add_dependencies(aster_view_layer_compositor_test aster_text_fixtures)
add_dependencies(aster_view_long_scroll_test aster_text_fixtures)
add_dependencies(aster_view_persistent_tree_test aster_text_fixtures)
add_dependencies(aster_view_transition_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_visual_viewport_${backend} COMMAND aster_visual_viewport_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_display_density_${backend} COMMAND aster_display_density_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_transitions_${backend} COMMAND aster_view_transition_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_compositor_${backend} COMMAND aster_view_compositor_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_layer_compositor_${backend} COMMAND aster_view_layer_compositor_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_long_scroll_${backend} COMMAND aster_view_long_scroll_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_view_persistent_tree_${backend} COMMAND aster_view_persistent_tree_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

if(TARGET aster_view_demo)
  set(aster_motion_fixtures "${CMAKE_CURRENT_BINARY_DIR}/motion-fixtures")
  add_custom_command(OUTPUT "${aster_motion_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_motion_fixtures}"
      "${aster_root}/examples/motion-lab" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/motion-lab/index.html" "${aster_root}/examples/motion-lab/app.css" "${aster_root}/examples/motion-lab/app.js" VERBATIM)
  add_custom_target(aster_motion_fixtures DEPENDS "${aster_motion_fixtures}/ready")
  add_dependencies(aster_view_demo aster_motion_fixtures)
endif()

if(TARGET aster_motion_fixtures)
  add_executable(aster_view_motion_demo_test "${aster_root}/tests/view_motion_demo_test.c")
  target_link_libraries(aster_view_motion_demo_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_view_motion_demo_test PRIVATE "${aster_root}/src/core")
  target_compile_options(aster_view_motion_demo_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_view_motion_demo_test aster_motion_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_motion_demo_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_motion_render.py"
      "$<TARGET_FILE:aster_view_motion_demo_test>" "${aster_motion_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/motion-render")
  endif()
endif()

add_executable(aster_view_color_test "${aster_root}/tests/view_color_test.c")
target_link_libraries(aster_view_color_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_color_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core" "${aster_root}/src/graphics")
target_compile_options(aster_view_color_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_color_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_colors_${backend} COMMAND aster_view_color_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

add_executable(aster_view_animation_test "${aster_root}/tests/view_animation_test.c")
target_link_libraries(aster_view_animation_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_animation_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_animation_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_animation_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_animations_${backend} COMMAND aster_view_animation_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

if(TARGET aster_view_demo)
  set(aster_keyframes_fixtures "${CMAKE_CURRENT_BINARY_DIR}/keyframes-fixtures")
  add_custom_command(OUTPUT "${aster_keyframes_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_view_fixtures.py" "${aster_keyframes_fixtures}"
      "${aster_root}/examples/keyframes-lab" "${aster_text_fixtures}/app"
    DEPENDS aster_text_fixtures "${aster_root}/tests/make_view_fixtures.py"
      "${aster_root}/examples/keyframes-lab/index.html" "${aster_root}/examples/keyframes-lab/app.css" "${aster_root}/examples/keyframes-lab/app.js" VERBATIM)
  add_custom_target(aster_keyframes_fixtures DEPENDS "${aster_keyframes_fixtures}/ready")
  add_dependencies(aster_view_demo aster_keyframes_fixtures)
  add_executable(aster_view_keyframes_demo_test "${aster_root}/tests/view_keyframes_demo_test.c")
  target_link_libraries(aster_view_keyframes_demo_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_view_keyframes_demo_test PRIVATE "${aster_root}/src/core")
  target_compile_options(aster_view_keyframes_demo_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_view_keyframes_demo_test aster_keyframes_fixtures)
  if(ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
    add_test(NAME aster_keyframes_demo_render COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/view_keyframes_render.py"
      "$<TARGET_FILE:aster_view_keyframes_demo_test>" "${aster_keyframes_fixtures}" "${CMAKE_CURRENT_BINARY_DIR}/keyframes-render")
  endif()
endif()

set(aster_image_view_fixtures "${CMAKE_CURRENT_BINARY_DIR}/image-view-fixtures")
if(NET_ENABLE AND HTTP_ENABLE)
  foreach(cookie_task IN ITEMS cookie_session cookie_origins)
    add_test(NAME aster_web_${cookie_task} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/${cookie_task}.py"
      aster "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/${cookie_task}.json")
  endforeach()
  set(aster_wpt_navigator "${ASTER_DEPENDENCY_CACHE}/wpt-navigator")
  add_test(NAME aster_navigator_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${aster_wpt_navigator}" "${aster_root}/tests/navigator-corpus.json")
  set_tests_properties(aster_navigator_wpt_prepare PROPERTIES FIXTURES_SETUP navigator_corpus)
  add_test(NAME aster_navigator_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_wpt_navigator}" "${CMAKE_CURRENT_BINARY_DIR}/navigator-wpt.json"
    --manifest "${aster_root}/tests/navigator-corpus.json" --http --async-tests --stack-limit 4194304
    --fonts "${aster_text_fixtures}/app" --compare-known-failures "${aster_root}/tests/navigator-known-failures.json")
  set_tests_properties(aster_navigator_wpt PROPERTIES FIXTURES_REQUIRED navigator_corpus)
  add_test(NAME aster_navigator_http COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/navigator_profile.py"
    aster "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/navigator-profile.json" --language zh-CN)
endif()
if(NET_ENABLE AND HTTP_ENABLE AND XML_ENABLE)
  set(aster_wpt_location "${ASTER_DEPENDENCY_CACHE}/wpt-location")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${aster_wpt_location}" "${aster_root}/tests/location-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
  add_test(NAME aster_location_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_wpt_location}" "${CMAKE_CURRENT_BINARY_DIR}/location-wpt.json"
    --manifest "${aster_root}/tests/location-corpus.json" --http --async-tests --stack-limit 4194304
    --fonts "${aster_text_fixtures}/app" --compare-known-failures "${aster_root}/tests/location-known-failures.json")
endif()
if(XML_ENABLE)
  set(aster_wpt_observer "${ASTER_DEPENDENCY_CACHE}/wpt-mutation-observer")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${aster_wpt_observer}" "${aster_root}/tests/mutation-observer-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
  add_test(NAME aster_mutation_observer_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_wpt_observer}" "${CMAKE_CURRENT_BINARY_DIR}/mutation-observer-wpt.json"
    --manifest "${aster_root}/tests/mutation-observer-corpus.json" --async-tests --stack-limit 4194304
    --fonts "${aster_text_fixtures}/app"
    --compare-known-failures "${aster_root}/tests/mutation-observer-known-failures.json")
endif()
set(aster_wpt_object_fit "${ASTER_DEPENDENCY_CACHE}/wpt-object-fit-049a18c650baf0c98541fa043188514f7452c08b")
set(aster_wpt_overscroll "${ASTER_DEPENDENCY_CACHE}/wpt-overscroll")
add_test(NAME aster_overscroll_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_overscroll}" "${aster_root}/tests/overscroll-corpus.json")
set_tests_properties(aster_overscroll_wpt_prepare PROPERTIES FIXTURES_SETUP overscroll_corpus)
add_test(NAME aster_overscroll_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_overscroll}" "${CMAKE_CURRENT_BINARY_DIR}/overscroll-wpt.json"
  --manifest "${aster_root}/tests/overscroll-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
set_tests_properties(aster_overscroll_wpt PROPERTIES FIXTURES_REQUIRED overscroll_corpus)
add_test(NAME aster_dialog_lifecycle COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/dialog_lifecycle.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
set(aster_wpt_dialog "${ASTER_DEPENDENCY_CACHE}/wpt-dialog")
add_test(NAME aster_dialog_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_dialog}" "${aster_root}/tests/dialog-corpus.json")
set_tests_properties(aster_dialog_wpt_prepare PROPERTIES FIXTURES_SETUP dialog_corpus)
add_test(NAME aster_dialog_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_dialog}" "${CMAKE_CURRENT_BINARY_DIR}/dialog-wpt.json"
  --manifest "${aster_root}/tests/dialog-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
set_tests_properties(aster_dialog_wpt PROPERTIES FIXTURES_REQUIRED dialog_corpus)
set(aster_wpt_timing "${ASTER_DEPENDENCY_CACHE}/wpt-user-timing")
add_test(NAME aster_user_timing_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_timing}" "${aster_root}/tests/user-timing-corpus.json")
set_tests_properties(aster_user_timing_wpt_prepare PROPERTIES FIXTURES_SETUP timing_corpus)
add_test(NAME aster_user_timing_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_timing}" "${CMAKE_CURRENT_BINARY_DIR}/user-timing-wpt.json"
  --manifest "${aster_root}/tests/user-timing-corpus.json" --stack-limit ${aster_form_stack} --fonts "${aster_text_fixtures}/app")
set_tests_properties(aster_user_timing_wpt PROPERTIES FIXTURES_REQUIRED timing_corpus)
set(aster_wpt_crypto "${ASTER_DEPENDENCY_CACHE}/wpt-crypto")
add_test(NAME aster_crypto_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_crypto}" "${aster_root}/tests/crypto-corpus.json")
set_tests_properties(aster_crypto_wpt_prepare PROPERTIES FIXTURES_SETUP crypto_corpus)
add_test(NAME aster_crypto_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_crypto}" "${CMAKE_CURRENT_BINARY_DIR}/crypto-wpt.json"
  --manifest "${aster_root}/tests/crypto-corpus.json" --fonts "${aster_text_fixtures}/app")
set_tests_properties(aster_crypto_wpt PROPERTIES FIXTURES_REQUIRED crypto_corpus)
add_executable(aster_crypto_scripting_test "${aster_root}/tests/crypto_scripting_test.c")
target_link_libraries(aster_crypto_scripting_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_crypto_scripting_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
foreach(backend IN ITEMS roman cairo thorvg)
  string(TOUPPER "${backend}" backend_option)
  if(ASTER_BACKEND_${backend_option})
    add_test(NAME aster_crypto_scripting_${backend} COMMAND aster_crypto_scripting_test "${aster_text_fixtures}/app" ${backend})
    if(TARGET aster_view_demo)
      add_test(NAME aster_scroll_into_view_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/scroll_anchoring.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" ${backend} --fixture scroll_into_view)
      add_test(NAME aster_scroll_anchoring_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/scroll_anchoring.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" ${backend})
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_loading_fragment_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/loading_fragment.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" ${backend})
        add_test(NAME aster_performance_observer_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/performance_observer.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" ${backend})
        add_test(NAME aster_resource_timing_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/resource_timing.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/resource-timing-${backend}" --backend ${backend})
      endif()
      if(XML_ENABLE)
        add_test(NAME aster_document_collections_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/document_collections.py" "$<TARGET_FILE:aster_view_demo>"
          "${aster_text_fixtures}/app" --backend ${backend})
      endif()
      add_test(NAME aster_repository_interfaces_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/repository_interfaces.py" "$<TARGET_FILE:aster_view_demo>"
        "${aster_text_fixtures}/app" --backend ${backend})
    endif()
  endif()
endforeach()
set(aster_wpt_grid_definition "${ASTER_DEPENDENCY_CACHE}/wpt-grid-definition")
add_test(NAME aster_grid_definition_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_grid_definition}" "${aster_root}/tests/grid-definition-corpus.json")
set_tests_properties(aster_grid_definition_wpt_prepare PROPERTIES FIXTURES_SETUP grid_definition_corpus)
add_test(NAME aster_grid_definition_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
  "${aster_root}/tests/grid-definition-corpus.json" "${aster_wpt_grid_definition}"
  "$<TARGET_FILE:aster_document_view>" "${CMAKE_CURRENT_BINARY_DIR}/grid-definition-wpt.json"
  --fonts "${aster_text_fixtures}/app" --compare-known-failures "${aster_root}/tests/grid-definition-known-failures.json")
set_tests_properties(aster_grid_definition_wpt PROPERTIES FIXTURES_REQUIRED grid_definition_corpus)
set(aster_wpt_ellipsis "${ASTER_DEPENDENCY_CACHE}/wpt-ellipsis")
add_test(NAME aster_ellipsis_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_ellipsis}" "${aster_root}/tests/ellipsis-corpus.json")
set_tests_properties(aster_ellipsis_wpt_prepare PROPERTIES FIXTURES_SETUP ellipsis_corpus)
add_test(NAME aster_ellipsis_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_ellipsis}" "${CMAKE_CURRENT_BINARY_DIR}/ellipsis-wpt.json"
  --manifest "${aster_root}/tests/ellipsis-corpus.json" --fonts "${aster_text_fixtures}/app"
  --compare-known-failures "${aster_root}/tests/ellipsis-known-failures.json")
set_tests_properties(aster_ellipsis_wpt PROPERTIES FIXTURES_REQUIRED ellipsis_corpus)
set(aster_wpt_sticky "${ASTER_DEPENDENCY_CACHE}/wpt-sticky")
add_test(NAME aster_sticky_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_sticky}" "${aster_root}/tests/sticky-corpus.json")
set_tests_properties(aster_sticky_wpt_prepare PROPERTIES FIXTURES_SETUP sticky_corpus)
add_test(NAME aster_sticky_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_sticky}" "${CMAKE_CURRENT_BINARY_DIR}/sticky-wpt.json"
  --manifest "${aster_root}/tests/sticky-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304
  --compare-known-failures "${aster_root}/tests/sticky-known-failures.json")
set_tests_properties(aster_sticky_wpt PROPERTIES FIXTURES_REQUIRED sticky_corpus)
set(aster_wpt_outline "${ASTER_DEPENDENCY_CACHE}/wpt-outline")
add_test(NAME aster_outline_wpt_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_outline}" "${aster_root}/tests/outline-corpus.json")
set_tests_properties(aster_outline_wpt_prepare PROPERTIES FIXTURES_SETUP outline_corpus)
add_test(NAME aster_outline_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_outline}" "${CMAKE_CURRENT_BINARY_DIR}/outline-wpt.json"
  --manifest "${aster_root}/tests/outline-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304
  --compare-known-failures "${aster_root}/tests/outline-known-failures.json")
set_tests_properties(aster_outline_wpt PROPERTIES FIXTURES_REQUIRED outline_corpus)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py" "${aster_wpt_object_fit}" "${aster_root}/tests/object-fit-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_object_fit_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document_view>" "${aster_wpt_object_fit}" "${CMAKE_CURRENT_BINARY_DIR}/object-fit-wpt.json"
  --manifest "${aster_root}/tests/object-fit-corpus.json" --fonts "${aster_text_fixtures}/app" --stack-limit 4194304)
add_custom_command(OUTPUT "${aster_image_view_fixtures}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_image_view_fixtures.py" "${aster_image_view_fixtures}" "${aster_image_fixtures}/app" "${aster_text_fixtures}/app"
  DEPENDS "${aster_root}/tests/make_image_view_fixtures.py" "${aster_image_fixtures}/ready" "${aster_text_fixtures}/ready" VERBATIM)
add_custom_target(aster_image_view_fixtures DEPENDS "${aster_image_view_fixtures}/ready")
add_dependencies(aster_image_view_fixtures aster_image_fixtures aster_text_fixtures)
add_executable(aster_responsive_image_test "${aster_root}/tests/responsive_image_test.c")
target_link_libraries(aster_responsive_image_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_responsive_image_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_responsive_image_test aster_image_view_fixtures)
add_executable(aster_view_image_test "${aster_root}/tests/view_image_test.c")
target_link_libraries(aster_view_image_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_image_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_compile_options(aster_view_image_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_image_test aster_image_view_fixtures)
add_executable(aster_view_background_test "${aster_root}/tests/view_background_test.c" "${aster_root}/tests/gradient_gallery.c" "${aster_root}/tests/gradient_area_oracle.c")
target_link_libraries(aster_view_background_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_background_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_compile_options(aster_view_background_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_background_test aster_image_view_fixtures)
add_executable(aster_view_background_sample_test "${aster_root}/tests/view_background_sample_test.c" "${aster_root}/tests/gradient_area_oracle.c")
target_link_libraries(aster_view_background_sample_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_background_sample_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_compile_options(aster_view_background_sample_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_view_background_sample COMMAND aster_view_background_sample_test roman)
  if(ASTER_BACKEND_CAIRO)
    add_test(NAME aster_view_background_sample_cairo COMMAND aster_view_background_sample_test cairo)
  endif()
  if(ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_background_sample_thorvg COMMAND aster_view_background_sample_test thorvg)
  endif()
elseif(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_view_background_sample COMMAND aster_view_background_sample_test cairo)
  if(ASTER_BACKEND_THORVG)
    add_test(NAME aster_view_background_sample_thorvg COMMAND aster_view_background_sample_test thorvg)
  endif()
else()
  add_test(NAME aster_view_background_sample COMMAND aster_view_background_sample_test thorvg)
endif()
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    foreach(source app app.astp)
      add_test(NAME aster_responsive_image_${backend}_${source} COMMAND aster_responsive_image_test "${aster_image_view_fixtures}/${source}" "${backend}")
      add_test(NAME aster_view_image_${backend}_${source} COMMAND aster_view_image_test "${aster_image_view_fixtures}/${source}" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/image-${backend}-${source}.argb")
      add_test(NAME aster_view_background_${backend}_${source} COMMAND aster_view_background_test "${aster_image_view_fixtures}/${source}" "${backend}")
    endforeach()
  endif()
endforeach()
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_image_layout_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/images.py"
      "$<TARGET_FILE:aster_document_view>" "${aster_image_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/image-layout-${backend}.json"
      --layout --backend "${backend}" --fonts "${aster_text_fixtures}/app" --stack-limit ${aster_image_test_stack})
  endif()
endforeach()

set(aster_alpha_fixtures "${CMAKE_CURRENT_BINARY_DIR}/alpha-fixtures")
file(GLOB aster_alpha_sources CONFIGURE_DEPENDS "${aster_root}/examples/alpha-dashboard/*.html" "${aster_root}/examples/alpha-dashboard/*.css" "${aster_root}/examples/alpha-dashboard/*.js" "${aster_root}/examples/alpha-dashboard/*.png")
add_custom_command(OUTPUT "${aster_alpha_fixtures}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_alpha_fixtures.py" "${aster_alpha_fixtures}" "${aster_root}/examples/alpha-dashboard" "${aster_text_fixtures}/app"
  DEPENDS ${aster_alpha_sources} "${aster_root}/tests/make_alpha_fixtures.py" "${aster_root}/tools/pack.py" "${aster_text_fixtures}/ready" VERBATIM)
add_custom_target(aster_alpha_fixtures DEPENDS "${aster_alpha_fixtures}/ready")
add_dependencies(aster_alpha_fixtures aster_text_fixtures)
add_executable(aster_alpha_application_test "${aster_root}/tests/alpha_application_test.c")
target_link_libraries(aster_alpha_application_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_alpha_application_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html")
target_compile_options(aster_alpha_application_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_alpha_application_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_alpha_application_test aster_alpha_fixtures)
add_executable(aster_alpha_memory_probe "${aster_root}/tests/alpha_memory_probe.c")
target_link_libraries(aster_alpha_memory_probe PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_alpha_memory_probe PRIVATE "${aster_root}/src/view" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html")
target_compile_options(aster_alpha_memory_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_alpha_memory_probe PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_alpha_memory_probe aster_alpha_fixtures)
add_executable(aster_interaction_probe "${aster_root}/tests/interaction_probe.c")
add_executable(aster_view_offscreen_test "${aster_root}/tests/view_offscreen_test.c")
add_executable(aster_canvas_web_test "${aster_root}/tests/canvas_web_test.c")
add_executable(aster_canvas_gradient_test "${aster_root}/tests/canvas_gradient_test.c")
add_executable(aster_canvas_pattern_test "${aster_root}/tests/canvas_pattern_test.c")
add_executable(aster_canvas_pattern_probe "${aster_root}/tests/canvas_pattern_probe.c")
target_include_directories(aster_canvas_pattern_probe PRIVATE "${aster_root}/src/core" "${aster_root}/src/canvas")
target_link_libraries(aster_canvas_pattern_probe PRIVATE aster_canvas aster_graphics aster_posix)
target_compile_options(aster_canvas_pattern_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_include_directories(aster_canvas_pattern_test PRIVATE "${aster_root}/src/core" "${aster_root}/src/canvas")
target_link_libraries(aster_canvas_pattern_test PRIVATE aster_canvas aster_graphics aster_posix)
target_compile_options(aster_canvas_pattern_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_include_directories(aster_canvas_gradient_test PRIVATE "${aster_root}/src/core" "${aster_root}/src/canvas")
target_link_libraries(aster_canvas_gradient_test PRIVATE aster_canvas aster_graphics aster_posix)
target_compile_options(aster_canvas_gradient_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_canvas_web_fault_test "${aster_root}/tests/canvas_web_fault_test.c")
add_executable(aster_canvas_text_fault_test "${aster_root}/tests/canvas_text_fault_test.c")
target_include_directories(aster_canvas_text_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_text_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_text_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_text_fault_test aster_text_fixtures)
add_executable(aster_canvas_text_lifecycle_test "${aster_root}/tests/canvas_text_lifecycle_test.c")
target_include_directories(aster_canvas_text_lifecycle_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_text_lifecycle_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_text_lifecycle_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_text_lifecycle_test aster_text_fixtures)
add_executable(aster_canvas_text_probe "${aster_root}/tests/canvas_text_probe.c")
target_include_directories(aster_canvas_text_probe PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_text_probe PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_text_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_text_probe aster_text_fixtures)
add_executable(aster_canvas_composite_probe "${aster_root}/tests/canvas_composite_probe.c")
target_include_directories(aster_canvas_composite_probe PRIVATE "${aster_root}/src/core" "${aster_root}/src/canvas")
target_link_libraries(aster_canvas_composite_probe PRIVATE aster_canvas aster_graphics aster_posix)
target_compile_options(aster_canvas_composite_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_canvas_composite_fault_test "${aster_root}/tests/canvas_composite_fault_test.c")
target_include_directories(aster_canvas_composite_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_composite_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_composite_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_composite_fault_test aster_text_fixtures)
add_executable(aster_canvas_context_fault_test "${aster_root}/tests/canvas_context_fault_test.c")
target_include_directories(aster_canvas_context_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_context_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_context_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_context_fault_test aster_text_fixtures)
add_executable(aster_canvas_gradient_fault_test "${aster_root}/tests/canvas_gradient_fault_test.c")
target_include_directories(aster_canvas_gradient_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_gradient_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_gradient_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_gradient_fault_test aster_text_fixtures)
add_executable(aster_canvas_clip_test "${aster_root}/tests/canvas_clip_test.c")
target_include_directories(aster_canvas_clip_test PRIVATE "${aster_root}/src/canvas")
target_link_libraries(aster_canvas_clip_test PRIVATE aster_graphics aster_canvas aster_posix)
target_compile_options(aster_canvas_clip_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_include_directories(aster_canvas_web_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_web_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_web_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_web_fault_test aster_text_fixtures)
set(aster_canvas_fixtures "${CMAKE_CURRENT_BINARY_DIR}/canvas-fixtures")
add_custom_command(OUTPUT "${aster_canvas_fixtures}/app/index.html" "${aster_canvas_fixtures}/app.astp"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_canvas_fixtures.py" "${aster_canvas_fixtures}" "${aster_text_fixtures}/app"
  DEPENDS "${aster_root}/tests/make_canvas_fixtures.py" "${aster_root}/tools/pack.py"
    "${aster_root}/examples/canvas-basic/index.html" "${aster_root}/examples/canvas-basic/app.js" aster_text_fixtures)
add_custom_target(aster_canvas_fixtures ALL DEPENDS "${aster_canvas_fixtures}/app/index.html" "${aster_canvas_fixtures}/app.astp")
target_include_directories(aster_canvas_web_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_web_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_web_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_web_test aster_text_fixtures)
set(aster_canvas_image_fixtures "${CMAKE_CURRENT_BINARY_DIR}/canvas-image-fixtures")
add_custom_command(OUTPUT "${aster_canvas_image_fixtures}/app/index.html" "${aster_canvas_image_fixtures}/app.astp"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_canvas_image_fixtures.py" "${aster_canvas_image_fixtures}" "${aster_text_fixtures}/app"
  DEPENDS "${aster_root}/tests/make_canvas_image_fixtures.py" "${aster_root}/tools/pack.py"
    "${aster_root}/tests/assets/jpeg/baseline.jpg" "${aster_root}/tests/assets/jpeg/progressive.jpg"
    "${aster_root}/tests/assets/jpeg/baseline.rgba" aster_text_fixtures)
add_custom_target(aster_canvas_image_fixtures DEPENDS "${aster_canvas_image_fixtures}/app/index.html" "${aster_canvas_image_fixtures}/app.astp")
add_dependencies(aster_canvas_web_test aster_canvas_image_fixtures)
add_executable(aster_canvas_dash_test "${aster_root}/tests/canvas_dash_test.c")
target_link_libraries(aster_canvas_dash_test PRIVATE aster_view aster_posix)
target_compile_options(aster_canvas_dash_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_canvas_dash_fault_test "${aster_root}/tests/canvas_dash_fault_test.c")
target_include_directories(aster_canvas_dash_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_dash_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_dash_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_dash_fault_test aster_text_fixtures)
add_executable(aster_canvas_image_fault_test "${aster_root}/tests/canvas_image_fault_test.c")
target_include_directories(aster_canvas_image_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_image_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_image_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_image_fault_test aster_canvas_image_fixtures)
add_executable(aster_canvas_pattern_fault_test "${aster_root}/tests/canvas_pattern_fault_test.c")
target_include_directories(aster_canvas_pattern_fault_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_canvas_pattern_fault_test PRIVATE aster_view aster_script aster_posix)
target_compile_options(aster_canvas_pattern_fault_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_canvas_pattern_fault_test aster_canvas_image_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_canvas_web_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_web.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-web-${backend}.json")
    add_test(NAME aster_canvas_composite_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_composite.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-composite-${backend}.json")
    add_test(NAME aster_canvas_composite_tiles_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_composite_tiles.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-composite-tiles-${backend}.json")
    add_test(NAME aster_canvas_composite_fault_${backend} COMMAND aster_canvas_composite_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_context_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_context.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-context-${backend}.json")
    add_test(NAME aster_canvas_dash_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_dash.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-dash-${backend}.json")
    add_test(NAME aster_canvas_dash_native_${backend} COMMAND aster_canvas_dash_test "${backend}")
    add_test(NAME aster_canvas_dash_fault_${backend} COMMAND aster_canvas_dash_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_dash_text_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_dash_text.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-dash-text-${backend}.json" --text)
    add_test(NAME aster_canvas_context_fault_${backend} COMMAND aster_canvas_context_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_gradient_${backend} COMMAND aster_canvas_gradient_test "${backend}")
    add_test(NAME aster_canvas_gradient_fault_${backend} COMMAND aster_canvas_gradient_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_gradients_web_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_gradients.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-gradients-${backend}.json")
    add_test(NAME aster_canvas_patterns_web_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_patterns.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-patterns-${backend}.json")
    add_test(NAME aster_canvas_text_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_text.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-text-${backend}.json" --text)
    add_test(NAME aster_canvas_text_fault_${backend} COMMAND aster_canvas_text_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_text_lifecycle_${backend} COMMAND aster_canvas_text_lifecycle_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_text_lifecycle_package_${backend} COMMAND aster_canvas_text_lifecycle_test "${aster_text_fixtures}/app.astp" "${backend}")
    add_test(NAME aster_canvas_text_controls_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_text_controls.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-text-controls-${backend}.json")
    add_test(NAME aster_canvas_pattern_${backend} COMMAND aster_canvas_pattern_test "${backend}")
    add_test(NAME aster_canvas_pattern_fault_${backend} COMMAND aster_canvas_pattern_fault_test "${aster_canvas_image_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_path_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_path.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-path-${backend}.json")
    add_test(NAME aster_canvas_objects_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_objects.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-objects-${backend}.json")
    add_test(NAME aster_canvas_draw_image_web_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_draw_image.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-draw-image-${backend}.json")
    foreach(source app app.astp)
      add_test(NAME aster_canvas_composite_sources_${backend}_${source} COMMAND aster_canvas_web_test "${aster_canvas_image_fixtures}/${source}" "${backend}" "${aster_root}/tests/canvas_composite_sources.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-composite-sources-${backend}-${source}.json")
      add_test(NAME aster_canvas_loaded_images_${backend}_${source} COMMAND aster_canvas_web_test "${aster_canvas_image_fixtures}/${source}" "${backend}" "${aster_root}/tests/canvas_loaded_images.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-loaded-images-${backend}-${source}.json")
      add_test(NAME aster_canvas_pattern_images_${backend}_${source} COMMAND aster_canvas_web_test "${aster_canvas_image_fixtures}/${source}" "${backend}" "${aster_root}/tests/canvas_pattern_images.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-pattern-images-${backend}-${source}.json")
    endforeach()
    add_test(NAME aster_canvas_clip_${backend} COMMAND aster_canvas_clip_test "${backend}")
    add_test(NAME aster_canvas_clip_web_${backend} COMMAND aster_canvas_web_test "${aster_text_fixtures}/app" "${backend}" "${aster_root}/tests/canvas_clip.js" "${CMAKE_CURRENT_BINARY_DIR}/canvas-clip-${backend}.json")
    add_test(NAME aster_canvas_web_fault_${backend} COMMAND aster_canvas_web_fault_test "${aster_text_fixtures}/app" "${backend}")
    add_test(NAME aster_canvas_image_fault_${backend} COMMAND aster_canvas_image_fault_test "${aster_canvas_image_fixtures}/app" "${backend}")
  endif()
endforeach()
target_include_directories(aster_view_offscreen_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
target_link_libraries(aster_view_offscreen_test PRIVATE aster_view aster_canvas aster_posix)
target_compile_options(aster_view_offscreen_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_offscreen_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" backend_upper)
  if(ASTER_BACKEND_${backend_upper})
    add_test(NAME aster_view_offscreen_${backend} COMMAND aster_view_offscreen_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
add_executable(aster_update_pipeline_test "${aster_root}/tests/update_pipeline_test.c")
target_link_libraries(aster_update_pipeline_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_update_pipeline_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html")
add_dependencies(aster_update_pipeline_test aster_alpha_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_update_pipeline_${backend} COMMAND aster_update_pipeline_test "${aster_alpha_fixtures}/app" "${backend}")
    add_test(NAME aster_update_flex_rows_${backend} COMMAND aster_update_pipeline_test "${aster_alpha_fixtures}/app" "${backend}" flex-rows)
  endif()
endforeach()
add_executable(aster_view_window_test "${aster_root}/tests/view_window_test.c")
target_link_libraries(aster_view_window_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_window_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html")
add_dependencies(aster_view_window_test aster_alpha_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_window_${backend} COMMAND aster_view_window_test "${aster_alpha_fixtures}/app" "${backend}")
  endif()
endforeach()
target_link_libraries(aster_interaction_probe PRIVATE aster_view aster_script aster_posix)
if(TARGET aster_sdl)
  target_link_libraries(aster_interaction_probe PRIVATE aster_sdl)
  target_compile_definitions(aster_interaction_probe PRIVATE ASTER_PROBE_SDL=1)
endif()
target_include_directories(aster_interaction_probe PRIVATE "${aster_root}/src/view" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/css" "${aster_root}/src/html")
target_compile_options(aster_interaction_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_interaction_probe PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_interaction_probe aster_alpha_fixtures aster_range_fixtures)

foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    if(NOT ASTER_SANITIZE)
      add_test(NAME aster_alpha_stress_${backend}
        COMMAND aster_alpha_application_test "${aster_alpha_fixtures}/app.astp" "${backend}" --stress 8)
      set_tests_properties(aster_alpha_stress_${backend} PROPERTIES LABELS "alpha-stress;budget-8")
    endif()
    foreach(budget 8 16)
      foreach(source app app.astp)
        add_test(NAME aster_alpha_application_${backend}_${budget}_${source}
          COMMAND aster_alpha_application_test "${aster_alpha_fixtures}/${source}" "${backend}" "${CMAKE_CURRENT_BINARY_DIR}/alpha-${backend}-${budget}-${source}.argb" "${budget}")
        set_tests_properties(aster_alpha_application_${backend}_${budget}_${source} PROPERTIES LABELS "alpha-integration;budget-${budget}")
      endforeach()
    endforeach()
  endif()
endforeach()

add_executable(aster_view_visibility_test "${aster_root}/tests/view_visibility_test.c")
target_link_libraries(aster_view_visibility_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_visibility_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_visibility_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_visibility_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    if(TARGET aster_view_demo)
      if(NET_ENABLE AND HTTP_ENABLE)
        add_test(NAME aster_css_mask_pixels_${backend} COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/modern_web/mask_pixels.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      endif()
      add_test(NAME aster_aspect_ratio_geometry_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/aspect_ratio_geometry.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_disclosure_frame_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/disclosure_frame.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_manual_slot_frame_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/manual_slot_frame.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
    endif()
    if(TARGET aster_view_demo)
      add_test(NAME aster_html_direction_frame_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/direction.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app"
        "${aster_text_fixtures}/app/NotoSans-Regular.ttf" "${backend}")
    endif()
    add_test(NAME aster_view_visibility_${backend} COMMAND aster_view_visibility_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

if(NET_ENABLE)
  foreach(host IN ITEMS aster_document_view aster_view_demo)
    if(TARGET ${host})
      target_compile_definitions(${host} PRIVATE ASTER_NETWORK_HOST=1)
      target_link_libraries(${host} PRIVATE aster_posix_net)
    endif()
  endforeach()
endif()
if(NET_ENABLE AND HTTP_ENABLE AND ASTER_POSIX_HTTP_CACHE AND TARGET aster_view_demo)
  foreach(backend IN ITEMS roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_network_file_cache_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/file_cache.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_load_navigation_regression_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/load_navigation_regression.py" "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
    endif()
  endforeach()
endif()
if(NET_ENABLE AND HTTP_ENABLE AND ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG AND TARGET aster_document_view)
  add_test(NAME aster_css_remote_geometry COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/css_remote.py"
    "$<TARGET_FILE:aster_document_view>" --view "${aster_text_fixtures}/app/NotoSans-Regular.ttf")
endif()
if(NOT ASTER_HEADLESS_ONLY)
  set(aster_image_formats_fixtures "${CMAKE_CURRENT_BINARY_DIR}/image-formats-fixtures")
  add_custom_command(OUTPUT "${aster_image_formats_fixtures}/ready"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_image_formats_fixtures.py"
      "${aster_image_formats_fixtures}" "${aster_image_fixtures}/app" "${aster_text_fixtures}/app"
    DEPENDS "${aster_root}/tests/make_image_formats_fixtures.py" "${aster_root}/tools/pack.py"
      "${aster_image_fixtures}/ready" "${aster_text_fixtures}/ready"
      "${aster_root}/examples/image-formats/index.html" "${aster_root}/examples/image-formats/app.css"
      "${aster_root}/examples/image-formats/app.js" VERBATIM)
  add_custom_target(aster_image_formats_fixtures DEPENDS "${aster_image_formats_fixtures}/ready")
  add_dependencies(aster_image_formats_fixtures aster_image_fixtures aster_text_fixtures)
  add_dependencies(aster_view_demo aster_image_formats_fixtures)
endif()

add_executable(aster_view_web_fonts_test "${aster_root}/tests/view_web_fonts_test.c")
target_link_libraries(aster_view_web_fonts_test PRIVATE aster_view aster_posix)
target_include_directories(aster_view_web_fonts_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_view_web_fonts_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_web_fonts_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    foreach(source app app.astp)
      add_test(NAME aster_view_web_fonts_${backend}_${source} COMMAND aster_view_web_fonts_test "${aster_text_fixtures}/${source}" "${backend}")
    endforeach()
  endif()
endforeach()

set(aster_icon_fixtures "${CMAKE_CURRENT_BINARY_DIR}/font-icon-fixtures")
add_custom_command(OUTPUT "${aster_icon_fixtures}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_font_icon_fixtures.py" "${aster_icon_fixtures}" "${aster_text_fixtures}/app"
  DEPENDS aster_text_fixtures "${aster_text_fixtures}/ready"
    "${aster_root}/tests/make_font_icon_fixtures.py" "${aster_root}/examples/font-icons/index.html"
    "${aster_root}/examples/font-icons/app.js" "${aster_root}/examples/font-icons/styles/app.css"
    "${aster_root}/examples/font-icons/styles/icons.css" VERBATIM)
add_custom_target(aster_font_icon_fixtures DEPENDS "${aster_icon_fixtures}/ready")
if(TARGET aster_view_demo)
  add_dependencies(aster_view_demo aster_font_icon_fixtures)
endif()

if(TARGET aster_document_view)
  add_test(NAME aster_document_caret_position COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/caret_position.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
  if(NET_ENABLE AND HTTP_ENABLE AND WOFF2_ENABLE AND NOT MCU_OPTIMIZE AND NOT CMAKE_CROSSCOMPILING)
    set(aster_range_manifest "${aster_root}/tests/range-geometry-corpus.json")
    set(aster_range_cache "${ASTER_DEPENDENCY_CACHE}/wpt-caret-geometry")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${aster_range_cache}" "${aster_range_manifest}" COMMAND_ERROR_IS_FATAL ANY)
    add_test(NAME aster_range_geometry_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${aster_range_manifest}" "${aster_range_cache}" "$<TARGET_FILE:aster_document_view>"
      "${CMAKE_CURRENT_BINARY_DIR}/range-geometry-wpt.json" --fonts "${aster_text_fixtures}/app" --jobs 3)
  endif()
  add_test(NAME aster_document_font_ready_local COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/font_ready_local.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
  if(WOFF2_ENABLE AND NOT MCU_OPTIMIZE)
    add_test(NAME aster_document_woff2_local COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/font_ready_local.py"
      "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" woff2)
  elseif(NOT WOFF2_ENABLE AND NOT MCU_OPTIMIZE)
    add_test(NAME aster_document_woff2_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/font_ready_local.py"
      "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" woff2-off)
  endif()
endif()
if(NET_ENABLE AND HTTP_ENABLE)
  if(TARGET aster_document_view)
    add_test(NAME aster_document_font_ready COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/font_ready.py"
      document "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/font-ready")
    if(WOFF2_ENABLE AND NOT MCU_OPTIMIZE)
      add_test(NAME aster_document_font_registration COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/font_ready.py"
        document "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/font-registration" --registration)
      foreach(outlines ttf otf)
        add_test(NAME aster_document_woff2_${outlines} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/font_ready.py"
          document "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/woff2-${outlines}" --woff2 ${outlines})
      endforeach()
    endif()
  endif()
  add_executable(aster_font_display_test "${aster_root}/tests/font_display_test.c")
  target_link_libraries(aster_font_display_test PRIVATE aster_view aster_posix aster_posix_net)
  target_include_directories(aster_font_display_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_font_display_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_font_display_test aster_text_fixtures)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      foreach(source app app.astp)
        add_test(NAME aster_font_display_${backend}_${source} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/font_display.py"
          "$<TARGET_FILE:aster_font_display_test>" "${aster_text_fixtures}/${source}" "${backend}")
      endforeach()
    endif()
  endforeach()
  add_executable(aster_web_fonts_remote_test "${aster_root}/tests/web_fonts_remote_test.c")
  target_link_libraries(aster_web_fonts_remote_test PRIVATE aster_view aster_posix aster_posix_net)
  target_include_directories(aster_web_fonts_remote_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_web_fonts_remote_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_web_fonts_remote_test aster_text_fixtures)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_web_fonts_remote_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/web_fonts_remote.py" "$<TARGET_FILE:aster_web_fonts_remote_test>" "${aster_text_fixtures}/app" "${backend}")
      if(TLS_ENABLE)
        add_test(NAME aster_web_fonts_https_${backend} COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/web_fonts_https.py" "$<TARGET_FILE:aster_web_fonts_remote_test>" "${aster_text_fixtures}/app" "${backend}")
      endif()
    endif()
  endforeach()
endif()

if(NOT NET_ENABLE AND TARGET aster_view_demo)
  set(aster_view_local_inputs
    "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/aster_view_demo.dir/__/host/view_demo.c.o"
    "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/aster_view_demo.dir/__/host/pages.c.o")
  foreach(library IN ITEMS aster aster_posix aster_sdl aster_view aster_text aster_graphics
      aster_html aster_css aster_bitmap aster_quickjs aster_dtoa aster_miniz
      aster_icu_bidi aster_icu_bidi_properties aster_unibreak aster_expat aster_cairo_vendor aster_pixman_vendor aster_thorvg_vendor)
    if(TARGET ${library})
      list(APPEND aster_view_local_inputs "$<TARGET_FILE:${library}>")
    endif()
  endforeach()
  add_test(NAME aster_view_local_network_audit COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/audit_network_script.py" "$<TARGET_FILE:aster_script>"
    "$<TARGET_FILE:aster_view_demo>" OFF OFF ${aster_view_local_inputs})
endif()

add_executable(aster_font_demand_test "${aster_root}/tests/font_demand_test.c")
target_link_libraries(aster_font_demand_test PRIVATE aster_view aster_posix)
target_include_directories(aster_font_demand_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_font_demand_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_font_demand_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    foreach(source app app.astp)
      add_test(NAME aster_font_demand_${backend}_${source} COMMAND aster_font_demand_test "${aster_text_fixtures}/${source}" "${backend}")
    endforeach()
  endif()
endforeach()

add_executable(aster_generated_content_test "${aster_root}/tests/generated_content_test.c")
target_link_libraries(aster_generated_content_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_generated_content_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_generated_content_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_generated_content_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    foreach(source app app.astp)
      add_test(NAME aster_generated_content_${backend}_${source} COMMAND aster_generated_content_test "${aster_text_fixtures}/${source}" "${backend}")
    endforeach()
  endif()
endforeach()

add_executable(aster_view_aster_hints_test "${aster_root}/tests/view_aster_hints_test.c")
target_link_libraries(aster_view_aster_hints_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_aster_hints_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/html" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_view_aster_hints_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_aster_hints_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_aster_hints_${backend} COMMAND aster_view_aster_hints_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()

add_executable(aster_view_effects_test "${aster_root}/tests/view_effects_test.c")
target_link_libraries(aster_view_effects_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_effects_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_effects_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_view_effects_test aster_text_fixtures)
if(ASTER_BACKEND_ROMAN)
  add_test(NAME aster_view_effects_roman COMMAND aster_view_effects_test "${aster_text_fixtures}/app")
endif()
if(ASTER_BACKEND_CAIRO)
  add_test(NAME aster_view_effects_cairo COMMAND aster_view_effects_test "${aster_text_fixtures}/app")
endif()
if((ASTER_BACKEND_ROMAN OR ASTER_BACKEND_CAIRO OR ASTER_BACKEND_THORVG) AND NOT CMAKE_CROSSCOMPILING)
  add_executable(aster_media_e2e_test "${aster_root}/tests/media_e2e_test.c")
  target_link_libraries(aster_media_e2e_test PRIVATE aster_view aster_script aster_posix m)
  target_compile_options(aster_media_e2e_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_media_e2e_test aster_text_fixtures)
  add_test(NAME aster_media_e2e COMMAND aster_media_e2e_test "${aster_text_fixtures}/app")
endif()
if((ASTER_BACKEND_ROMAN OR ASTER_BACKEND_CAIRO OR ASTER_BACKEND_THORVG) AND NOT CMAKE_CROSSCOMPILING AND ASTER_VIDEO_SOLUTION_LEVEL GREATER_EQUAL 1)
  add_executable(aster_live_stream_emb_test "${aster_root}/tests/live_stream_emb_test.c")
  target_link_libraries(aster_live_stream_emb_test PRIVATE aster_view aster_script aster_posix m)
  target_compile_options(aster_live_stream_emb_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_live_stream_emb_test aster_text_fixtures)
  add_test(NAME aster_live_stream_emb_e2e COMMAND aster_live_stream_emb_test "${aster_text_fixtures}/app")
  if(ASTER_RTC_ENABLE)
    add_executable(aster_webrtc_sdk_e2e_test "${aster_root}/tests/webrtc_sdk_e2e_test.c")
    target_link_libraries(aster_webrtc_sdk_e2e_test PRIVATE aster_view aster_script aster_posix m)
    target_compile_options(aster_webrtc_sdk_e2e_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_dependencies(aster_webrtc_sdk_e2e_test aster_text_fixtures)
    add_test(NAME aster_webrtc_sdk_e2e COMMAND aster_webrtc_sdk_e2e_test "${aster_text_fixtures}/app")
    if(NET_ENABLE AND TLS_ENABLE)
      add_executable(aster_rtc_builtin_udp_e2e_test "${aster_root}/tests/rtc_builtin_udp_e2e_test.c")
      target_link_libraries(aster_rtc_builtin_udp_e2e_test PRIVATE aster_view aster_script aster_posix m)
      target_compile_options(aster_rtc_builtin_udp_e2e_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
      add_dependencies(aster_rtc_builtin_udp_e2e_test aster_text_fixtures)
      add_test(NAME aster_rtc_builtin_udp_e2e COMMAND aster_rtc_builtin_udp_e2e_test "${aster_text_fixtures}/app")
      if(HTTP_ENABLE AND WEBSOCKET_ENABLE)
        add_executable(aster_realtime_protocols_e2e_test "${aster_root}/tests/realtime_protocols_e2e_test.c")
        target_link_libraries(aster_realtime_protocols_e2e_test PRIVATE aster_view aster_script aster_posix_net m)
        target_compile_options(aster_realtime_protocols_e2e_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
        add_dependencies(aster_realtime_protocols_e2e_test aster_text_fixtures)
        add_test(NAME aster_realtime_protocols_e2e COMMAND "${Python3_EXECUTABLE}"
          "${aster_root}/tests/realtime_protocols_e2e.py"
          "$<TARGET_FILE:aster_realtime_protocols_e2e_test>" "${aster_text_fixtures}/app")
      endif()
    endif()
  endif()
endif()

if(TARGET aster_document_view)
  add_test(NAME aster_shadow_part_cascade COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/modern_web/shadow_part_cascade.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
  add_test(NAME aster_declarative_shadow_nesting COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/modern_web/declarative_shadow_nesting.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
  add_test(NAME aster_web_animation_playback COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/modern_web/web_animation_playback.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
  add_test(NAME aster_platform_messaging_files COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/modern_web/platform_messaging_files.py"
    "$<TARGET_FILE:aster_document_view>" "${aster_text_fixtures}/app")
endif()
if(TARGET aster_view_demo)
  foreach(backend IN ITEMS roman cairo thorvg)
    string(TOUPPER "${backend}" backend_name)
    if(ASTER_BACKEND_${backend_name})
      add_test(NAME aster_web_animation_pixels_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/web_animation_pixels.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_text_decoration_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/text_decoration.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_state_pseudo_internals_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/state_pseudo_internals.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_css_alignment_ui_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/css_alignment_ui.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_container_contain_scheme_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/container_contain_scheme.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_motion_bold_html_interfaces_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/motion_bold_html_interfaces.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_conic_gradient_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/conic_gradient.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
      add_test(NAME aster_choice_appearance_${backend} COMMAND "${Python3_EXECUTABLE}"
        "${aster_root}/tests/modern_web/choice_appearance.py"
        "$<TARGET_FILE:aster_view_demo>" "${aster_text_fixtures}/app" "${backend}")
    endif()
  endforeach()
endif()
add_executable(aster_view_choice_appearance_test "${aster_root}/tests/view_choice_appearance_test.c")
target_link_libraries(aster_view_choice_appearance_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_choice_appearance_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_choice_appearance_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_choice_appearance_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_choice_appearance_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_choice_appearance_${backend} COMMAND aster_view_choice_appearance_test "${aster_text_fixtures}/app" "${backend}")
    set_tests_properties(aster_view_choice_appearance_${backend} PROPERTIES LABELS "budget-8")
  endif()
endforeach()
add_executable(aster_dfps_test "${aster_root}/tests/dfps_test.c")
target_link_libraries(aster_dfps_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_dfps_test PRIVATE "${aster_root}/src/core")
target_compile_options(aster_dfps_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_dfps_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_dfps_${backend} COMMAND aster_dfps_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
add_executable(aster_view_layout_hit_consistency_test "${aster_root}/tests/view_layout_hit_consistency_test.c")
target_link_libraries(aster_view_layout_hit_consistency_test PRIVATE aster_view aster_script aster_posix)
target_include_directories(aster_view_layout_hit_consistency_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_view_layout_hit_consistency_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(ASTER_SANITIZE)
  target_compile_definitions(aster_view_layout_hit_consistency_test PRIVATE ASTER_TEST_SANITIZED=1)
endif()
add_dependencies(aster_view_layout_hit_consistency_test aster_text_fixtures)
foreach(backend roman cairo thorvg)
  string(TOUPPER "${backend}" upper)
  if(ASTER_BACKEND_${upper})
    add_test(NAME aster_view_layout_hit_consistency_${backend} COMMAND aster_view_layout_hit_consistency_test "${aster_text_fixtures}/app" "${backend}")
  endif()
endforeach()
if(ENABLE_IFRAME)
  add_executable(aster_iframe_test "${aster_root}/tests/iframe_test.c")
  target_link_libraries(aster_iframe_test PRIVATE aster_view aster_script aster_posix)
  target_include_directories(aster_iframe_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
  target_compile_options(aster_iframe_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  foreach(backend roman cairo thorvg)
    string(TOUPPER "${backend}" upper)
    if(ASTER_BACKEND_${upper})
      add_test(NAME aster_iframe_${backend} COMMAND aster_iframe_test "${backend}")
    endif()
  endforeach()
endif()
if(CSS3D_ENABLE)
  add_executable(aster_css3d_transform_test "${aster_root}/tests/css3d_transform_test.c")
  target_link_libraries(aster_css3d_transform_test PRIVATE aster_view aster_script aster_posix m)
  target_include_directories(aster_css3d_transform_test PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
  target_compile_options(aster_css3d_transform_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_css3d_transform_test aster_text_fixtures)
  if(ASTER_BACKEND_ROMAN)
    add_test(NAME aster_css3d_transform_roman COMMAND aster_css3d_transform_test "${aster_text_fixtures}/app" roman)
  endif()
endif()
