# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
include("${CMAKE_CURRENT_LIST_DIR}/dependencies.cmake")
aster_dependency(quickjs)
aster_dependency(html5lib_tests)
set(aster_html "${aster_root}/src/html")
function(aster_apply_desktop_stack target)
  if(ASTER_DESKTOP_ENABLE AND NOT MCU_OPTIMIZE AND NOT CMAKE_CROSSCOMPILING)
    if(APPLE)
      # Reserve a 16 MiB main-thread native stack (virtual reservation, demand-paged)
      # to leave room for native frames beyond the QuickJS guard.
      target_link_options(${target} PRIVATE "-Wl,-stack_size,0x1000000")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      target_link_options(${target} PRIVATE "-Wl,-z,stack-size=16777216")
    endif()
  endif()
endfunction()
set(aster_html_generated "${CMAKE_CURRENT_BINARY_DIR}/html-generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aster_root}/tools/prepare_html_entities.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_html_entities.py"
  "${ASTER_DEPENDENCY_CACHE}/html-entities.json" "${aster_html_generated}/html_entities.inc"
  COMMAND_ERROR_IS_FATAL ANY)
add_library(aster_html STATIC "${aster_root}/src/dom/image_candidates.c" "${aster_html}/buffer.c" "${aster_html}/input.c"
  "${aster_root}/src/resource/web_url.c" "${aster_root}/src/resource/web_url_host.c"
  "${aster_root}/src/resource/web_url_domain.c" "${aster_root}/src/resource/data_url.c"
  "${aster_html}/tokenizer.c" "${aster_html}/entities.c"
  "${aster_html}/construction.c" "${aster_html}/formatting.c" "${aster_html}/foreign.c"
  "${aster_html}/doctype.c" "${aster_html}/body.c" "${aster_html}/tree.c"
  "${aster_html}/table.c" "${aster_html}/parser.c"
  "${aster_root}/src/dom/direction.c" "${aster_root}/src/dom/document.c" "${aster_root}/src/dom/live_range.c" "${aster_root}/src/dom/range_contents.c" "${aster_root}/src/dom/node_iterator.c" "${aster_root}/src/dom/rendered_text.c" "${aster_root}/src/dom/dialog.c" "${aster_root}/src/dom/details.c" "${aster_root}/src/dom/mutation.c" "${aster_root}/src/dom/attributes.c" "${aster_root}/src/dom/controls.c" "${aster_root}/src/dom/select.c" "${aster_root}/src/dom/form.c" "${aster_root}/src/dom/named.c" "${aster_root}/src/dom/edit.c" "${aster_root}/src/dom/temporal.c" "${aster_root}/src/dom/editor_commands.c" "${aster_root}/src/dom/number.c" "${aster_root}/src/dom/namespace.c"
  "${aster_root}/src/dom/image.c" "${aster_root}/src/dom/image_resource.c" "${aster_root}/src/dom/canvas.c" "${aster_root}/src/dom/load.c" "${aster_root}/src/dom/serialize.c" "${aster_root}/src/dom/resource.c" "${aster_root}/src/dom/adopt.c" "${aster_root}/src/dom/shadow_tree.c" "${aster_root}/src/dom/manual_slot.c" "${aster_root}/src/dom/submission.c" "${aster_root}/src/dom/validation.c" "${aster_root}/src/dom/pattern.c" "${aster_root}/src/dom/navigation.c" "${aster_root}/src/dom/location.c" "${aster_root}/src/dom/window_open.c")
if(ENABLE_IFRAME)
  target_sources(aster_html PRIVATE "${aster_root}/src/dom/iframe.c")
endif()
if(ENABLE_SHARED_ASTER)
  target_link_libraries(aster_html PUBLIC aster aster_bitmap aster_canvas PRIVATE aster_icu_bidi_properties)
else()
  target_link_libraries(aster_html PUBLIC aster aster_bitmap aster_canvas PRIVATE aster_dtoa aster_unicode aster_icu_bidi_properties)
endif()
target_include_directories(aster_html SYSTEM PRIVATE "${aster_quickjs_source}")
target_include_directories(aster_html PRIVATE "${aster_html_generated}" "${aster_html}"
  "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_html PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_compile_definitions(aster_html PRIVATE ASTER_WEBP_ENABLE=$<BOOL:${WEBP_ENABLE}>)
set_target_properties(aster_html PROPERTIES C_EXTENSIONS OFF)

set(aster_quickjs_generated "${CMAKE_CURRENT_BINARY_DIR}/quickjs-adapted")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aster_root}/tools/prepare_quickjs.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_quickjs.py"
  "${aster_quickjs_source}" "${aster_quickjs_generated}" COMMAND_ERROR_IS_FATAL ANY)
add_library(aster_dtoa STATIC "${aster_quickjs_source}/dtoa.c" "${aster_quickjs_generated}/cutils.c")
target_include_directories(aster_dtoa SYSTEM PRIVATE "${aster_quickjs_source}")
target_compile_options(aster_dtoa PRIVATE -fwrapv -funsigned-char)
target_link_libraries(aster_dtoa PRIVATE m)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aster_root}/tools/prepare_regexp.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_regexp.py"
  "${aster_quickjs_source}" "${aster_quickjs_generated}" COMMAND_ERROR_IS_FATAL ANY)
configure_file("${aster_root}/src/core/regexp_env.h" "${aster_quickjs_generated}/regexp_env.h" COPYONLY)
add_library(aster_unicode STATIC "${aster_quickjs_generated}/libunicode.c" "${aster_quickjs_generated}/libregexp.c")
target_include_directories(aster_unicode SYSTEM PRIVATE "${aster_quickjs_source}")
target_compile_options(aster_unicode PRIVATE -fwrapv -funsigned-char)
target_link_libraries(aster_unicode PRIVATE aster_dtoa)
set(ASTER_JS_ENGINE "XJS" CACHE STRING "JavaScript engine backend: XJS or QUICKJS")
set_property(CACHE ASTER_JS_ENGINE PROPERTY STRINGS XJS QUICKJS)
set(ASTER_XJS_ROOT "" CACHE PATH "Path to XJS project root when ASTER_JS_ENGINE=XJS")
if(ASTER_JS_ENGINE STREQUAL "XJS")
  if(ASTER_XJS_ROOT AND EXISTS "${ASTER_XJS_ROOT}/include/xjs.h")
    set(aster_xjs_dir "${ASTER_XJS_ROOT}")
  else()
    get_filename_component(_aster_xjs_sibling "${aster_root}/../../language-cx/projects/xjs" ABSOLUTE)
    get_filename_component(_aster_xjs_adj "${aster_root}/../xjs" ABSOLUTE)
    if(EXISTS "${_aster_xjs_sibling}/src/xjs.c")
      set(aster_xjs_dir "${_aster_xjs_sibling}")
    elseif(EXISTS "${_aster_xjs_adj}/src/xjs.c")
      set(aster_xjs_dir "${_aster_xjs_adj}")
    else()
      aster_dependency(xjs)
      set(aster_xjs_dir "${aster_xjs_source}")
    endif()
  endif()
  set(ASTER_XJS_HOST_LIB "" CACHE FILEPATH "Optional prebuilt native XJS archive for compiling Aster builtins")
  set(ASTER_XJS_TARGET_LIB "" CACHE FILEPATH "Optional prebuilt XJS archive for the Aster runtime")
  set(_aster_xjs_target_sources
    "${aster_xjs_dir}/bridge/qjs_compat/xjs_qjs_shim.c"
    "${aster_xjs_dir}/bridge/qjs_compat/xjs_aster_hooks.c"
    "${aster_xjs_dir}/src/xjs_stdlib.c"
    "${aster_xjs_dir}/src/xjs_stdlib_extra.c")
  if(ASTER_XJS_TARGET_LIB)
    if(NOT EXISTS "${ASTER_XJS_TARGET_LIB}")
      message(FATAL_ERROR "Missing ASTER_XJS_TARGET_LIB: ${ASTER_XJS_TARGET_LIB}")
    endif()
    if(CMAKE_CROSSCOMPILING AND ASTER_XJS_HOST_LIB)
      get_filename_component(_host_path "${ASTER_XJS_HOST_LIB}" REALPATH)
      get_filename_component(_target_path "${ASTER_XJS_TARGET_LIB}" REALPATH)
      if(_host_path STREQUAL _target_path)
        message(FATAL_ERROR "Cross builds require distinct ASTER_XJS_HOST_LIB and ASTER_XJS_TARGET_LIB archives")
      endif()
    endif()
  elseif(EXISTS "${aster_xjs_dir}/src/xjs.c")
    list(APPEND _aster_xjs_target_sources "${aster_xjs_dir}/src/xjs.c")
  else()
    message(FATAL_ERROR "XJS C11 source ${aster_xjs_dir}/src/xjs.c not found and ASTER_XJS_TARGET_LIB not set")
  endif()
  if(ENABLE_SHARED_ASTER)
    add_library(aster_quickjs SHARED ${_aster_xjs_target_sources})
    set_target_properties(aster_quickjs PROPERTIES
      OUTPUT_NAME "qjs"
      BUILD_WITH_INSTALL_RPATH ON
      INSTALL_RPATH "$ORIGIN")
  else()
    add_library(aster_quickjs STATIC ${_aster_xjs_target_sources})
  endif()
  target_include_directories(aster_quickjs BEFORE PUBLIC "${aster_xjs_dir}/bridge/qjs_compat")
  # The QuickJS VERSION file shadows libc++ <version> on case-insensitive volumes.
  target_include_directories(aster_quickjs SYSTEM PUBLIC "$<$<COMPILE_LANGUAGE:C>:${aster_quickjs_source}>")
  target_include_directories(aster_quickjs PRIVATE
    "${aster_xjs_dir}/include" "${aster_xjs_dir}/src" "${aster_root}/src/script" "${aster_root}/src/core" "${aster_quickjs_generated}")
  target_compile_definitions(aster_quickjs PRIVATE
    _GNU_SOURCE ASTER_USE_REGEXP_ENV=1 XJS_ASTER_EMBED=1 XJS_NO_JIT=1)
  set_source_files_properties("${aster_xjs_dir}/src/xjs_stdlib_extra.c" PROPERTIES
    COMPILE_DEFINITIONS XJS_WITH_REGEXP=1)
  target_compile_definitions(aster_quickjs PUBLIC ASTER_JS_ENGINE_XJS=1)
  target_compile_options(aster_quickjs PRIVATE -fwrapv -funsigned-char)
  if(ASTER_XJS_TARGET_LIB)
    target_link_libraries(aster_quickjs PUBLIC "${ASTER_XJS_TARGET_LIB}")
  endif()
  if(ENABLE_SHARED_ASTER)
    if(APPLE)
      target_link_libraries(aster_quickjs PRIVATE "-Wl,-force_load" "$<TARGET_FILE:aster_dtoa>" "-Wl,-force_load" "$<TARGET_FILE:aster_unicode>" aster_dtoa aster_unicode m)
    else()
      target_compile_options(aster_dtoa PRIVATE -ffunction-sections -fdata-sections)
      target_compile_options(aster_unicode PRIVATE -ffunction-sections -fdata-sections)
      target_compile_options(aster_quickjs PRIVATE -ffunction-sections -fdata-sections)
      target_link_libraries(aster_quickjs PRIVATE "-Wl,--whole-archive" aster_dtoa aster_unicode "-Wl,--no-whole-archive" m)
      target_link_options(aster_quickjs PRIVATE "-Wl,--allow-shlib-undefined" "-Wl,--gc-sections" "-Wl,-Bsymbolic-functions")
    endif()
    target_link_libraries(aster_html PRIVATE aster_quickjs)
  else()
    target_link_libraries(aster_quickjs PRIVATE m aster aster_dtoa aster_unicode)
  endif()
  file(STRINGS "${aster_quickjs_source}/VERSION" aster_quickjs_version LIMIT_COUNT 1)
elseif(ENABLE_SHARED_ASTER)
  add_library(aster_quickjs SHARED "${aster_quickjs_generated}/quickjs.c")
  set_target_properties(aster_quickjs PROPERTIES
    OUTPUT_NAME "qjs"
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN")
  target_include_directories(aster_quickjs SYSTEM PUBLIC "${aster_quickjs_source}")
  target_include_directories(aster_quickjs PRIVATE "${aster_root}/src/script" "${aster_root}/include")
  file(STRINGS "${aster_quickjs_source}/VERSION" aster_quickjs_version LIMIT_COUNT 1)
  target_compile_definitions(aster_quickjs PRIVATE _GNU_SOURCE CONFIG_VERSION="${aster_quickjs_version}")
  if(ASTER_DESKTOP_ENABLE AND NOT MCU_OPTIMIZE)
    target_compile_definitions(aster_quickjs PRIVATE CONFIG_LAZY_COMPILE=1)
  else()
    target_compile_definitions(aster_quickjs PRIVATE CONFIG_LAZY_COMPILE=0)
  endif()
  target_compile_options(aster_quickjs PRIVATE -fwrapv -funsigned-char)
  if(APPLE)
    target_link_libraries(aster_quickjs PRIVATE "-Wl,-force_load" "$<TARGET_FILE:aster_dtoa>" "-Wl,-force_load" "$<TARGET_FILE:aster_unicode>" aster_dtoa aster_unicode m)
  else()
    target_compile_options(aster_dtoa PRIVATE -ffunction-sections -fdata-sections)
    target_compile_options(aster_unicode PRIVATE -ffunction-sections -fdata-sections)
    target_compile_options(aster_quickjs PRIVATE -ffunction-sections -fdata-sections)
    target_link_libraries(aster_quickjs PRIVATE "-Wl,--whole-archive" aster_dtoa aster_unicode "-Wl,--no-whole-archive" m)
    target_link_options(aster_quickjs PRIVATE "-Wl,--allow-shlib-undefined" "-Wl,--gc-sections" "-Wl,-Bsymbolic-functions")
  endif()
  target_link_libraries(aster_html PRIVATE aster_quickjs)
else()
  add_library(aster_quickjs STATIC "${aster_quickjs_generated}/quickjs.c")
  target_include_directories(aster_quickjs SYSTEM PUBLIC "${aster_quickjs_source}")
  target_include_directories(aster_quickjs PRIVATE "${aster_root}/src/script")
  file(STRINGS "${aster_quickjs_source}/VERSION" aster_quickjs_version LIMIT_COUNT 1)
  target_compile_definitions(aster_quickjs PRIVATE _GNU_SOURCE CONFIG_VERSION="${aster_quickjs_version}")
  if(ASTER_DESKTOP_ENABLE AND NOT MCU_OPTIMIZE)
    target_compile_definitions(aster_quickjs PRIVATE CONFIG_LAZY_COMPILE=1)
  else()
    target_compile_definitions(aster_quickjs PRIVATE CONFIG_LAZY_COMPILE=0)
  endif()
  target_compile_options(aster_quickjs PRIVATE -fwrapv -funsigned-char)
  target_link_libraries(aster_quickjs PRIVATE m aster aster_dtoa aster_unicode)
endif()
if(ASTER_PBT_JIT_ENABLE)
  add_library(aster_pbt_natv STATIC
    "${aster_root}/src/script/pbt_natv_rt.c"
    "${aster_root}/src/script/pbt_emit_arm64.c"
    "${aster_root}/src/script/pbt_emit_arm32.c"
    "${aster_root}/src/script/pbt_emit_x86_64.c"
    "${aster_root}/src/script/pbt_emit_riscv64.c"
    "${aster_root}/src/script/pbt_emit_riscv32.c")
  set(_aster_pbt_compiler_lib aster_pbt_natv)
else()
  add_library(aster_pbt_natv STATIC
    "${aster_root}/src/script/pbt_natv_rt.c")
  if(NOT CMAKE_CROSSCOMPILING)
    add_library(aster_pbt_natv_compiler STATIC
      "${aster_root}/src/script/pbt_natv_rt.c"
      "${aster_root}/src/script/pbt_emit_arm64.c"
      "${aster_root}/src/script/pbt_emit_arm32.c"
      "${aster_root}/src/script/pbt_emit_x86_64.c"
      "${aster_root}/src/script/pbt_emit_riscv64.c"
      "${aster_root}/src/script/pbt_emit_riscv32.c")
    target_compile_definitions(aster_pbt_natv_compiler PRIVATE ASTER_PBT_JIT_COMPILER_FORCE=1)
    target_include_directories(aster_pbt_natv_compiler PUBLIC "${aster_root}/src/script" "${aster_root}/src/core")
    target_include_directories(aster_pbt_natv_compiler SYSTEM PRIVATE "${aster_quickjs_source}")
    target_link_libraries(aster_pbt_natv_compiler PUBLIC aster aster_quickjs)
    target_compile_options(aster_pbt_natv_compiler PRIVATE -Wall -Wextra -Werror)
    set(_aster_pbt_compiler_lib aster_pbt_natv_compiler)
  endif()
endif()
target_include_directories(aster_pbt_natv PUBLIC "${aster_root}/src/script" "${aster_root}/src/core")
target_include_directories(aster_pbt_natv SYSTEM PRIVATE "${aster_quickjs_source}")
target_link_libraries(aster_pbt_natv PUBLIC aster aster_quickjs)
target_compile_options(aster_pbt_natv PRIVATE -Wall -Wextra -Werror)
if(NOT CMAKE_CROSSCOMPILING)
  add_executable(aster-compile-pbt "${aster_root}/tools/compile_pbt.c")
  target_link_libraries(aster-compile-pbt PRIVATE ${_aster_pbt_compiler_lib} aster aster_quickjs)
  target_include_directories(aster-compile-pbt PRIVATE "${aster_root}/include" "${aster_root}/src/script" "${aster_root}/src/core")
  target_include_directories(aster-compile-pbt SYSTEM PRIVATE "${aster_quickjs_source}")
  target_compile_options(aster-compile-pbt PRIVATE -Wall -Wextra -Wpedantic -Werror)
  set_target_properties(aster-compile-pbt PROPERTIES C_EXTENSIONS OFF)

  add_executable(aster_pbt_wire_test "${aster_root}/tests/pbt_wire_test.c")
  target_link_libraries(aster_pbt_wire_test PRIVATE aster)
  target_include_directories(aster_pbt_wire_test PRIVATE "${aster_root}/include")
  target_compile_options(aster_pbt_wire_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  set_target_properties(aster_pbt_wire_test PROPERTIES C_EXTENSIONS OFF)
  add_test(NAME aster_pbt_wire COMMAND aster_pbt_wire_test)

  if(ASTER_JS_ENGINE STREQUAL "QUICKJS")
    add_executable(aster_pbt_natv_test "${aster_root}/tests/pbt_natv_test.c")
    target_link_libraries(aster_pbt_natv_test PRIVATE ${_aster_pbt_compiler_lib} aster aster_quickjs)
    target_include_directories(aster_pbt_natv_test PRIVATE "${aster_root}/include" "${aster_root}/src/script" "${aster_root}/src/core")
    target_include_directories(aster_pbt_natv_test SYSTEM PRIVATE "${aster_quickjs_source}")
    target_compile_options(aster_pbt_natv_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    set_target_properties(aster_pbt_natv_test PROPERTIES C_EXTENSIONS OFF)
    add_test(NAME aster_pbt_natv COMMAND aster_pbt_natv_test)
    set(_aster_natv_test_arg "$<TARGET_FILE:aster_pbt_natv_test>")
  else()
    set(_aster_natv_test_arg "NONE")
  endif()

  add_test(NAME aster_accel_toolchain COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/accel_toolchain_test.py"
    "${CMAKE_CURRENT_BINARY_DIR}" "${_aster_natv_test_arg}" "${aster_root}")
endif()
option(ASTER_DESKTOP_JSC_EVAL "Build optional macOS JavaScriptCore desktop engine evaluation target (desktop-only)" OFF)
if(ASTER_DESKTOP_JSC_EVAL AND APPLE AND NOT MCU_OPTIMIZE AND NOT CMAKE_CROSSCOMPILING)
  find_library(ASTER_JSC_FRAMEWORK JavaScriptCore REQUIRED)
  add_executable(aster_desktop_jsc_eval "${aster_root}/tests/desktop_jsc_eval.c")
  target_link_libraries(aster_desktop_jsc_eval PRIVATE aster_pbt_natv aster_quickjs aster_posix "${ASTER_JSC_FRAMEWORK}")
  target_include_directories(aster_desktop_jsc_eval PRIVATE "${aster_root}/include" "${aster_root}/src/script" "${aster_root}/src/core")
  target_include_directories(aster_desktop_jsc_eval SYSTEM PRIVATE "${aster_quickjs_source}")
  target_compile_options(aster_desktop_jsc_eval PRIVATE -Wall -Wextra -Werror)
endif()

add_library(aster_script STATIC "${aster_root}/src/script/encoding.c" "${aster_root}/src/script/base64.c" "${aster_root}/src/script/link.c"
  "${aster_root}/src/script/runtime.c"
  "${aster_root}/src/script/custom_elements.c" "${aster_root}/src/script/observer.c" "${aster_root}/src/script/wrapper.c" "${aster_root}/src/script/dom.c" "${aster_root}/src/script/node_mutation.c" "${aster_root}/src/script/shadow_tree.c" "${aster_root}/src/script/dialog.c"
  "${aster_root}/src/script/tasks.c" "${aster_root}/src/script/frames.c" "${aster_root}/src/script/web_animations.c" "${aster_root}/src/script/web_effect_binding.c" "${aster_root}/src/script/resize_observer.c" "${aster_root}/src/script/intersection_observer.c" "${aster_root}/src/script/font_set.c" "${aster_root}/src/script/font_binding.c" "${aster_root}/src/script/events.c" "${aster_root}/src/script/event_dispatch.c" "${aster_root}/src/script/event_data.c" "${aster_root}/src/script/input.c" "${aster_root}/src/script/controls.c" "${aster_root}/src/script/select.c" "${aster_root}/src/script/named.c" "${aster_root}/src/script/attributes.c" "${aster_root}/src/script/modules.c"
  "${aster_root}/src/script/dataset.c" "${aster_root}/src/script/module_graph.c" "${aster_root}/src/script/import_map.c" "${aster_root}/src/script/module_integrity.c" "${aster_root}/src/script/crypto.c" "${aster_root}/src/script/image.c" "${aster_root}/src/script/loading.c" "${aster_root}/src/script/namespace.c" "${aster_root}/src/script/geometry.c" "${aster_root}/src/script/caret_position.c" "${aster_root}/src/script/scroll.c" "${aster_root}/src/script/documents.c" "${aster_root}/src/script/editor_commands.c" "${aster_root}/src/script/window.c" "${aster_root}/src/script/navigator_plugins.c" "${aster_root}/src/script/ui.c" "${aster_root}/src/script/slot.c" "${aster_root}/src/script/media_apis.c")

include("${CMAKE_CURRENT_LIST_DIR}/builtins.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/intl.cmake")
if(ASTER_DESKTOP_ENABLE AND NOT MCU_OPTIMIZE AND (APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  target_sources(aster_script PRIVATE "${aster_root}/platform/posix/script_stack.c")
  target_compile_definitions(aster_script PRIVATE ASTER_SCRIPT_NATIVE_STACK=1)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(aster_script PRIVATE Threads::Threads)
  endif()
endif()
target_sources(aster_script PRIVATE "${aster_root}/src/script/tree_walker.c" "${aster_root}/src/script/node_iterator.c" "${aster_root}/src/script/live_range.c" "${aster_root}/src/script/storage.c" "${aster_root}/src/script/history.c" "${aster_root}/src/script/media_query.c" "${aster_root}/src/script/user_timing.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/playback.c" "${aster_root}/src/script/text_tracks.c" "${aster_root}/src/script/performance_observer.c" "${aster_root}/src/script/server_timing.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/url.c" "${aster_root}/src/script/url_params.c")
foreach(part IN ITEMS web web_animations abort geometry resize_observer intersection_observer font_set documents input controls select attributes window ui matrix canvas url_params
    network_base form_data network_body fetch)
  aster_builtin(${part} "${aster_root}/src/script/${part}.js")
endforeach()
if(SVG_ENABLE AND ASTER_BUILD_GRAPHICS)
  target_sources(aster_script PRIVATE "${aster_root}/src/script/svg.c")
  aster_builtin(svg "${aster_root}/src/script/svg.js")
endif()
if(ENABLE_IFRAME)
  target_sources(aster_script PRIVATE "${aster_root}/src/script/iframe_bridge.c")
endif()
target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas.c" "${aster_root}/src/script/canvas_path.c" "${aster_root}/src/script/canvas_image.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas_gradient.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas_pattern.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas_text.c")
target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas_identity.c")

if(TARGET aster_tls_tfpsacrypto)
  target_compile_definitions(aster_script PRIVATE ASTER_MODULE_DIGEST=1)
endif()
target_link_libraries(aster_script PUBLIC aster_html PRIVATE aster_pbt_natv aster_quickjs)
target_compile_definitions(aster_script PRIVATE ASTER_CSS3D_ENABLE=$<BOOL:${CSS3D_ENABLE}>)
target_include_directories(aster_script PRIVATE "${aster_html}" "${aster_html_generated}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_script PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_module_engine_test "${aster_root}/tests/module_engine_test.c")
target_link_libraries(aster_module_engine_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_module_engine_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_module_engine_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_module_engine COMMAND aster_module_engine_test)
add_executable(aster_modern_js_runtime_test "${aster_root}/tests/modern_js_runtime_test.c")
target_link_libraries(aster_modern_js_runtime_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_modern_js_runtime_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_modern_js_runtime_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_modern_js_runtime COMMAND aster_modern_js_runtime_test)
add_executable(aster_import_map_memory_test "${aster_root}/tests/import_map_memory_test.c")
target_link_libraries(aster_import_map_memory_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_import_map_memory_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_html}" "${aster_root}/src/core")
add_test(NAME aster_import_map_memory COMMAND aster_import_map_memory_test)
add_test(NAME aster_import_map_packages COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/import_map_modules.py"
  "$<TARGET_FILE:aster_document>" "$<IF:$<TARGET_EXISTS:aster_tls_tfpsacrypto>,ON,OFF>")
add_executable(aster_crypto_digest_test "${aster_root}/tests/crypto_digest_test.c")
target_link_libraries(aster_crypto_digest_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_crypto_digest_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_html}" "${aster_root}/src/core")
target_compile_options(aster_crypto_digest_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_crypto_digest_test PROPERTIES C_EXTENSIONS OFF)
if(TARGET aster_tls_tfpsacrypto)
  target_compile_definitions(aster_crypto_digest_test PRIVATE ASTER_TEST_DIGEST=1)
endif()
add_test(NAME aster_crypto_digest_native COMMAND aster_crypto_digest_test)
add_test(NAME aster_subtle_digest_web COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/subtle_digest.py"
  "$<TARGET_FILE:aster_document>" "$<IF:$<TARGET_EXISTS:aster_tls_tfpsacrypto>,ON,OFF>")
set(import_map_cache "${ASTER_DEPENDENCY_CACHE}/wpt-import-maps")
set(import_vector_manifest "${aster_root}/tests/import-maps-vectors-corpus.json")
add_test(NAME aster_import_map_vectors_prepare COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${import_map_cache}" "${import_vector_manifest}")
set_tests_properties(aster_import_map_vectors_prepare PROPERTIES FIXTURES_SETUP import_map_vectors)
add_test(NAME aster_import_map_vectors COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/import_map_vectors.py"
  "$<TARGET_FILE:aster_document>" "${import_map_cache}" "${CMAKE_CURRENT_BINARY_DIR}/import-map-vectors.json")
set_tests_properties(aster_import_map_vectors PROPERTIES FIXTURES_REQUIRED import_map_vectors)
add_executable(aster_web_url_test "${aster_root}/tests/web_url_test.c")
target_link_libraries(aster_web_url_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_web_url_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_html}" "${aster_root}/src/core")
target_compile_options(aster_web_url_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_web_url_memory COMMAND aster_web_url_test)
add_executable(aster_custom_element_test "${aster_root}/tests/custom_element_test.c")
target_link_libraries(aster_custom_element_test PRIVATE aster_script aster_posix)
target_compile_options(aster_custom_element_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_custom_element_reactions COMMAND aster_custom_element_test)
add_executable(aster_history_state_test "${aster_root}/tests/history_state_test.c")
target_link_libraries(aster_history_state_test PRIVATE aster_script aster_quickjs aster_posix)
target_include_directories(aster_history_state_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_html}" "${aster_root}/src/core" "${aster_root}/src/css")
target_compile_options(aster_history_state_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_history_state COMMAND aster_history_state_test)
add_test(NAME aster_structured_clone COMMAND aster_history_state_test clone)
add_test(NAME aster_live_media_queries COMMAND aster_history_state_test media)
set(aster_wpt_history "${ASTER_DEPENDENCY_CACHE}/wpt-history-state")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_history}" "${aster_root}/tests/history-state-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_history_state_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_wpt_history}" "${CMAKE_CURRENT_BINARY_DIR}/history-state-wpt.json"
  --manifest "${aster_root}/tests/history-state-corpus.json" --async-tests)
foreach(corpus IN ITEMS live-range live-selection)
  set(aster_range_cache "${ASTER_DEPENDENCY_CACHE}/wpt-${corpus}")
  set(aster_range_manifest "${aster_root}/tests/${corpus}-corpus.json")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${aster_range_cache}" "${aster_range_manifest}" COMMAND_ERROR_IS_FATAL ANY)
  set(aster_range_args "")
  if(corpus STREQUAL "live-range")
    list(APPEND aster_range_args --compare-known-failures "${aster_root}/tests/live-range-known-failures.json")
  endif()
  add_test(NAME aster_${corpus}_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document>" "${aster_range_cache}" "${CMAKE_CURRENT_BINARY_DIR}/${corpus}-wpt.json"
    --manifest "${aster_range_manifest}" --stack-limit 4194304 ${aster_range_args})
endforeach()
set(aster_wpt_url "${ASTER_DEPENDENCY_CACHE}/wpt-url-bindings")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_url}" "${aster_root}/tests/url-bindings-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_web_url_vectors COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/url_vectors.py"
  aster "$<TARGET_FILE:aster_document>" "${aster_wpt_url}" "${CMAKE_CURRENT_BINARY_DIR}/web-url-vectors.json")
add_test(NAME aster_web_url_domains COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/url_vectors.py"
  aster "$<TARGET_FILE:aster_document>" "${aster_wpt_url}" "${CMAKE_CURRENT_BINARY_DIR}/web-url-domains.json"
  --domains --compare-known-failures "${aster_root}/tests/url-domains-known-failures.json")
add_test(NAME aster_web_url_bindings COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_wpt_url}" "${CMAKE_CURRENT_BINARY_DIR}/web-url-bindings.json"
  --manifest "${aster_root}/tests/url-bindings-corpus.json" --stack-limit 4194304
  --compare-known-failures "${aster_root}/tests/url-bindings-known-failures.json")
if(NET_ENABLE AND HTTP_ENABLE)
  if(NOT CMAKE_CROSSCOMPILING)
    if(XML_ENABLE)
      set(iterator_manifest "${aster_root}/tests/node-iterator-corpus.json")
      set(iterator_cache "${ASTER_DEPENDENCY_CACHE}/wpt-node-iterator")
      execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
        "${iterator_cache}" "${iterator_manifest}" COMMAND_ERROR_IS_FATAL ANY)
      add_test(NAME aster_node_iterator_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
        "${iterator_manifest}" "${iterator_cache}" "$<TARGET_FILE:aster_document>"
        "${CMAKE_CURRENT_BINARY_DIR}/node-iterator-wpt.json" --jobs 2)
    endif()
    set(clipboard_manifest "${aster_root}/tests/editor-clipboard-corpus.json")
    set(clipboard_cache "${ASTER_DEPENDENCY_CACHE}/wpt-editor-clipboard")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${clipboard_cache}" "${clipboard_manifest}" COMMAND_ERROR_IS_FATAL ANY)
    add_test(NAME aster_editor_clipboard_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${clipboard_manifest}" "${clipboard_cache}" "$<TARGET_FILE:aster_document>"
      "${CMAKE_CURRENT_BINARY_DIR}/editor-clipboard-wpt.json"
      --compare-known-failures "${aster_root}/tests/editor-clipboard-known-failures.json")
    set(rendered_text_manifest "${aster_root}/tests/rendered-text-corpus.json")
    set(rendered_text_cache "${ASTER_DEPENDENCY_CACHE}/wpt-rendered-text")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${rendered_text_cache}" "${rendered_text_manifest}" COMMAND_ERROR_IS_FATAL ANY)
    add_test(NAME aster_html_rendered_text_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${rendered_text_manifest}" "${rendered_text_cache}" "$<TARGET_FILE:aster_document>"
      "${CMAKE_CURRENT_BINARY_DIR}/rendered-text-wpt.json" --jobs 3
      --compare-known-failures "${aster_root}/tests/rendered-text-known-failures.json")
    set(aster_encoding_manifest "${aster_root}/tests/encoding-unicode-corpus.json")
    set(aster_encoding_cache "${ASTER_DEPENDENCY_CACHE}/wpt-encoding-unicode")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${aster_encoding_cache}" "${aster_encoding_manifest}" COMMAND_ERROR_IS_FATAL ANY)
    add_test(NAME aster_unicode_encoding_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${aster_encoding_manifest}" "${aster_encoding_cache}" "$<TARGET_FILE:aster_document>"
      "${CMAKE_CURRENT_BINARY_DIR}/unicode-encoding-wpt.json" --jobs 4)
    set(aster_base64_manifest "${aster_root}/tests/base64-corpus.json")
    set(aster_base64_cache "${ASTER_DEPENDENCY_CACHE}/wpt-base64")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${aster_base64_cache}" "${aster_base64_manifest}" COMMAND_ERROR_IS_FATAL ANY)
    add_test(NAME aster_base64_window_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/window_wpt.py"
      "${aster_base64_manifest}" "${aster_base64_cache}" "$<TARGET_FILE:aster_document>"
      "${CMAKE_CURRENT_BINARY_DIR}/base64-window-wpt.json")
  endif()
  add_executable(aster_module_graph_test "${aster_root}/tests/module_graph_test.c")
  target_link_libraries(aster_module_graph_test PRIVATE aster_script aster_quickjs aster_posix_net)
  target_include_directories(aster_module_graph_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
  target_compile_options(aster_module_graph_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_module_remote COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/module_remote.py" "$<TARGET_FILE:aster_document>" "$<TARGET_FILE:aster_module_graph_test>" "$<IF:$<TARGET_EXISTS:aster_tls_tfpsacrypto>,ON,OFF>")
endif()
add_executable(aster_document "${aster_root}/host/document.c")
target_link_libraries(aster_document PRIVATE aster_script aster_posix)
aster_apply_desktop_stack(aster_document)
add_test(NAME aster_unicode_encoding COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/text_encoding.py"
  "$<TARGET_FILE:aster_document>")
if(XML_ENABLE)
  add_test(NAME aster_node_equality COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/node_equality.py"
    "$<TARGET_FILE:aster_document>")
endif()
if((APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT ESP_PLATFORM)
  set(_aster_posix_storage_default ON)
  if(MCU_OPTIMIZE)
    set(_aster_posix_storage_default OFF)
  endif()
  option(ASTER_POSIX_STORAGE "Use the platform SQLite library for durable desktop Web Storage" ${_aster_posix_storage_default})
endif()
option(ASTER_INDEXED_DB "Build Web IndexedDB for hosts that supply a database provider" ${ASTER_POSIX_STORAGE})
if(ASTER_INDEXED_DB)
  target_compile_definitions(aster_quickjs PRIVATE ASTER_INDEXED_DB=1)
  target_compile_definitions(aster_script PUBLIC ASTER_INDEXED_DB=1)
  target_sources(aster_script PRIVATE "${aster_root}/src/script/indexed_db.c")
  aster_builtin(indexed_db "${aster_root}/src/script/indexed_db.js")
endif()
if(ASTER_POSIX_STORAGE AND (APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT ESP_PLATFORM)
  find_package(SQLite3 3.24 REQUIRED)
  add_library(aster_posix_storage STATIC "${aster_root}/platform/posix/storage.c")
  target_link_libraries(aster_posix_storage PUBLIC aster_posix PRIVATE SQLite::SQLite3)
  target_compile_definitions(aster_posix_storage INTERFACE ASTER_DESKTOP_STORAGE=1)
  target_compile_options(aster_posix_storage PRIVATE -Wall -Wextra -Wpedantic -Werror)
  target_link_libraries(aster_document PRIVATE aster_posix_storage)
  if(ASTER_INDEXED_DB)
    target_sources(aster_posix_storage PRIVATE "${aster_root}/platform/posix/indexed_db.c")
    target_compile_definitions(aster_posix_storage PUBLIC ASTER_INDEXED_DB=1)
    add_executable(aster_indexed_db_store_test "${aster_root}/tests/indexed_db_store_test.c")
    target_compile_options(aster_indexed_db_store_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_link_libraries(aster_indexed_db_store_test PRIVATE aster_posix_storage)
    add_test(NAME aster_indexed_db_store COMMAND aster_indexed_db_store_test)
    set(aster_idb_test_stack "")
    if(ASTER_SANITIZE)
      set(aster_idb_test_stack --stack-limit 2097152)
    endif()
    add_test(NAME aster_indexed_db_web COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/indexed_db_web.py"
      "$<TARGET_FILE:aster_document>" ${aster_idb_test_stack})
  endif()
  add_test(NAME aster_durable_storage COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/storage_profile.py"
    "$<TARGET_FILE:aster_document>")
endif()
target_compile_options(aster_document PRIVATE -Wall -Wextra -Wpedantic -Werror)
set(aster_document_test_stack "")
if(ASTER_SANITIZE)
  set(aster_document_test_stack --stack-limit 1048576)
endif()
add_test(NAME aster_document_host COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/document_host.py" "$<TARGET_FILE:aster_document>"
  "${aster_root}/examples/document" "${aster_root}/tools/pack.py" ${aster_document_test_stack})
set_tests_properties(aster_document_host PROPERTIES
  ENVIRONMENT "ASTER_TEST_BUILTIN_DEBUG_INFO=${ASTER_BUILTIN_DEBUG_INFO}")
add_test(NAME aster_canvas_without_renderer COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/canvas_no_renderer.py" "$<TARGET_FILE:aster_document>")
add_test(NAME aster_document_dependency_audit COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/audit_document.py" "$<TARGET_FILE:aster_html>" "$<TARGET_FILE:aster_script>"
  "$<TARGET_FILE:aster_quickjs>" "$<TARGET_FILE:aster_dtoa>" "$<TARGET_FILE:aster_unicode>" "${aster_root}")
add_executable(aster_engine_test_host "${aster_root}/host/document.c" "${aster_root}/tests/engine_hooks.c")
target_compile_definitions(aster_engine_test_host PRIVATE ASTER_SCRIPT_ENGINE_TEST=1 ASTER_SYSTEM_INTL=$<BOOL:${ASTER_SYSTEM_INTL}>)
target_link_libraries(aster_engine_test_host PRIVATE aster_script aster_posix aster_quickjs)
target_include_directories(aster_engine_test_host PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/script")
target_compile_options(aster_engine_test_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
aster_apply_desktop_stack(aster_engine_test_host)
add_test(NAME aster_element_part COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/element_part.py" "$<TARGET_FILE:aster_engine_test_host>")
if(ASTER_JS_ENGINE STREQUAL "QUICKJS")
  add_test(NAME aster_quickjs_regression COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/quickjs_regression.py" "$<TARGET_FILE:aster_engine_test_host>" "${aster_quickjs_source}")
endif()
add_executable(aster_disclosure_lifetime_test "${aster_root}/tests/disclosure_lifetime_test.c")
target_include_directories(aster_disclosure_lifetime_test PRIVATE "${aster_root}/src/html" "${aster_root}/src/core" "${aster_root}/src/dom")
target_link_libraries(aster_disclosure_lifetime_test PRIVATE aster_html aster_posix)
target_compile_options(aster_disclosure_lifetime_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_disclosure_lifetime COMMAND aster_disclosure_lifetime_test)
add_executable(aster_manual_slot_test "${aster_root}/tests/manual_slot_test.c")
target_include_directories(aster_manual_slot_test PRIVATE "${aster_root}/src/html" "${aster_root}/src/core" "${aster_root}/src/dom")
target_link_libraries(aster_manual_slot_test PRIVATE aster_html aster_posix)
target_compile_options(aster_manual_slot_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_manual_slot_lifetime COMMAND aster_manual_slot_test)

add_executable(aster_document_test "${aster_root}/tests/document_test.c")
target_link_libraries(aster_document_test PRIVATE aster_script aster_posix)
# The QuickJS native stack guard also measures compiler-instrumented C frames.
target_compile_definitions(aster_document_test PRIVATE ASTER_TEST_STACK_LIMIT=$<IF:$<BOOL:${ASTER_SANITIZE}>,4194304,1048576>)
target_compile_options(aster_document_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_document_lifecycle COMMAND aster_document_test "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
add_executable(aster_document_load_test "${aster_root}/tests/document_load_test.c")
target_link_libraries(aster_document_load_test PRIVATE aster_html aster_posix)
target_compile_options(aster_document_load_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_document_async_load COMMAND aster_document_load_test "${CMAKE_CURRENT_BINARY_DIR}/fixtures/app")
if(NET_ENABLE AND HTTP_ENABLE)
  add_test(NAME aster_document_remote_policy COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/document_remote.py"
    "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/fixtures" "${aster_root}/examples/document")
endif()
if(NET_ENABLE AND HTTP_ENABLE)
  if(XML_ENABLE)
    set(domain_corpus "${ASTER_DEPENDENCY_CACHE}/wpt-document-domain")
    add_test(NAME aster_document_domain_sources COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
      "${domain_corpus}" "${aster_root}/tests/document-domain-corpus.json")
    set_tests_properties(aster_document_domain_sources PROPERTIES FIXTURES_SETUP domain_sources)
    add_test(NAME aster_document_domain COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/modern_web/document_domain.py"
      "$<TARGET_FILE:aster_document>" "${domain_corpus}" "${CMAKE_CURRENT_BINARY_DIR}/document-domain.json")
    set_tests_properties(aster_document_domain PROPERTIES FIXTURES_REQUIRED domain_sources)
  endif()
  add_executable(aster_script_remote_test "${aster_root}/tests/script_remote_test.c")
  target_link_libraries(aster_script_remote_test PRIVATE aster_script aster_posix aster_posix_net aster_quickjs)
  target_include_directories(aster_script_remote_test PRIVATE "${aster_root}/src/script" "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_script_remote_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_script_remote COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/script_remote.py"
    "$<TARGET_FILE:aster_document>" "$<TARGET_FILE:aster_script_remote_test>")
endif()
add_executable(aster_tokenizer_runner "${aster_root}/tests/tokenizer_runner.c")
target_link_libraries(aster_tokenizer_runner PRIVATE aster_html aster_posix aster_quickjs)
target_include_directories(aster_tokenizer_runner PRIVATE "${aster_html}")
target_compile_options(aster_tokenizer_runner PRIVATE -Wall -Wextra -Werror)
add_test(NAME aster_html_tokenizer_conformance COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/html_tokenizer.py" "$<TARGET_FILE:aster_tokenizer_runner>"
  "${aster_html5lib_tests_source}/tokenizer" "${CMAKE_CURRENT_BINARY_DIR}/tokenizer-results.json")
add_executable(aster_document_runner "${aster_root}/tests/document_runner.c")
target_link_libraries(aster_document_runner PRIVATE aster_script aster_posix aster_quickjs)
target_include_directories(aster_document_runner PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_document_runner PRIVATE -Wall -Wextra -Werror)
set(aster_wpt_html "${ASTER_DEPENDENCY_CACHE}/wpt-html-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_html_tests.py" "${aster_wpt_html}"
  COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_html_tree_conformance COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/html_tree.py" "$<TARGET_FILE:aster_document_runner>"
  "${aster_wpt_html}" "${CMAKE_CURRENT_BINARY_DIR}/tree-results.json")

add_executable(aster_script_initialization_test "${aster_root}/tests/script_initialization_test.c")
target_link_libraries(aster_script_initialization_test PRIVATE aster_script aster_posix)
target_compile_definitions(aster_script_initialization_test PRIVATE
  ASTER_TEST_BUILTIN_SOURCE=$<STREQUAL:${ASTER_BUILTIN_DEBUG_INFO},FULL>
  ASTER_TEST_BUILTIN_LINES=$<NOT:$<STREQUAL:${ASTER_BUILTIN_DEBUG_INFO},NONE>>)
target_compile_options(aster_script_initialization_test PRIVATE -Wall -Wextra -Werror)
add_test(NAME aster_script_initialization COMMAND aster_script_initialization_test)

if(NOT ESP_PLATFORM AND NOT CMAKE_CROSSCOMPILING)
  add_executable(aster_script_budget_test "${aster_root}/tests/script_budget_test.c")
  target_link_libraries(aster_script_budget_test PRIVATE aster_script aster_posix)
  find_package(Threads REQUIRED)
  target_link_libraries(aster_script_budget_test PRIVATE Threads::Threads)
  target_compile_options(aster_script_budget_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  aster_apply_desktop_stack(aster_script_budget_test)
  add_test(NAME aster_script_budget COMMAND aster_script_budget_test)
endif()
add_executable(aster_classic_bytecode_test "${aster_root}/tests/classic_bytecode_test.c")
aster_precompile_classic(aster_classic_bytecode_test "${aster_root}/tests/classic-bytecode/classic_script.js"
  classic_script.js classic_probe LINES)
target_link_libraries(aster_classic_bytecode_test PRIVATE aster_script aster_posix)
target_compile_options(aster_classic_bytecode_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(aster_classic_bytecode_test PRIVATE ASTER_TEST_STACK_LIMIT=$<IF:$<BOOL:${ASTER_SANITIZE}>,1048576,0>)
add_test(NAME aster_classic_bytecode COMMAND aster_classic_bytecode_test "${aster_root}/tests/classic-bytecode")

option(XML_ENABLE "Build XML DOM, Expat parsing and serialization" ON)
target_compile_definitions(aster_html PUBLIC XML_ENABLE=$<BOOL:${XML_ENABLE}>)
if(XML_ENABLE)
  include("${CMAKE_CURRENT_LIST_DIR}/xml.cmake")
  if(SVG_ENABLE AND ASTER_BUILD_GRAPHICS)
    target_sources(aster_html PRIVATE "${aster_root}/src/svg/document.c")
  endif()
else()
  set(aster_xml_off_stack 262144)
  if(ASTER_SANITIZE)
    set(aster_xml_off_stack 2097152)
  endif()
  add_test(NAME aster_xml_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/xml_off.py"
    "$<TARGET_FILE:aster_document>" "$<TARGET_FILE:aster_html>" "$<TARGET_FILE:aster_script>" --stack-limit ${aster_xml_off_stack})
endif()

if(NOT SVG_ENABLE OR NOT ASTER_BUILD_GRAPHICS OR NOT XML_ENABLE)
  set(aster_svg_disabled_args "")
  if(NOT SVG_ENABLE OR NOT ASTER_BUILD_GRAPHICS)
    list(APPEND aster_svg_disabled_args --no-svg-interfaces)
  endif()
  add_test(NAME aster_svg_image_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/svg_image_disabled.py" "$<TARGET_FILE:aster_document>" ${aster_svg_disabled_args})
endif()
add_executable(aster_edit_test "${aster_root}/tests/edit_test.c")
target_link_libraries(aster_edit_test PRIVATE aster_script aster_posix)
target_include_directories(aster_edit_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_edit_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
set(aster_edit_stack 262144)
if(ASTER_SANITIZE)
  set(aster_edit_stack 1048576)
endif()
target_compile_definitions(aster_edit_test PRIVATE ASTER_TEST_STACK_LIMIT=${aster_edit_stack})
add_test(NAME aster_edit_lifecycle COMMAND aster_edit_test)
add_test(NAME aster_edit_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/controls-results.json" --suite controls --stack-limit ${aster_edit_stack})

set(aster_form_stack 262144)
if(ASTER_SANITIZE)
  set(aster_form_stack 4194304)
endif()
add_test(NAME aster_form_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/forms-results.json" --suite forms --stack-limit ${aster_form_stack})
add_test(NAME aster_progress_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/progress-results.json" --suite progress --stack-limit ${aster_form_stack})

add_test(NAME aster_numeric_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/numeric-results.json" --suite numeric --stack-limit ${aster_form_stack})
add_executable(aster_number_test "${aster_root}/tests/number_test.c")
target_link_libraries(aster_number_test PRIVATE aster_html aster_posix)
target_include_directories(aster_number_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_number_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_number_native COMMAND aster_number_test)
add_executable(aster_pattern_test "${aster_root}/tests/pattern_test.c")
target_link_libraries(aster_pattern_test PRIVATE aster_html aster_posix)
target_include_directories(aster_pattern_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_pattern_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_pattern_native COMMAND aster_pattern_test)


add_test(NAME aster_select_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/select-results.json" --suite select --stack-limit ${aster_form_stack})

add_executable(aster_select_test "${aster_root}/tests/select_test.c")
target_link_libraries(aster_select_test PRIVATE aster_script aster_posix)
target_include_directories(aster_select_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_select_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_compile_definitions(aster_select_test PRIVATE ASTER_TEST_STACK_LIMIT=${aster_form_stack})
add_test(NAME aster_select_lifecycle COMMAND aster_select_test)

add_test(NAME aster_attribute_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/attributes-results.json" --suite attributes --stack-limit ${aster_form_stack})

add_executable(aster_attribute_test "${aster_root}/tests/attribute_test.c")
target_link_libraries(aster_attribute_test PRIVATE aster_script aster_posix)
target_include_directories(aster_attribute_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_attribute_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_compile_definitions(aster_attribute_test PRIVATE ASTER_TEST_STACK_LIMIT=${aster_form_stack})
add_test(NAME aster_attribute_lifecycle COMMAND aster_attribute_test)
add_test(NAME aster_window_names COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/window-results.json" --suite window --stack-limit ${aster_form_stack})

set(aster_wpt_attributes "${ASTER_DEPENDENCY_CACHE}/wpt-attributes")
set(aster_wpt_select "${ASTER_DEPENDENCY_CACHE}/wpt-select")
set(aster_wpt_storage "${ASTER_DEPENDENCY_CACHE}/wpt-storage")
foreach(suite IN ITEMS attributes select storage)
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
    "${aster_wpt_${suite}}" "${aster_root}/tests/${suite}-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
endforeach()
add_test(NAME aster_storage_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_wpt_storage}" "${CMAKE_CURRENT_BINARY_DIR}/storage-wpt.json"
  --manifest "${aster_root}/tests/storage-corpus.json" --stack-limit ${aster_form_stack})
set(aster_wpt_hidden "${ASTER_DEPENDENCY_CACHE}/wpt-hidden-049a18c650baf0c98541fa043188514f7452c08b")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_wpt_tests.py"
  "${aster_wpt_hidden}" "${aster_root}/tests/hidden-corpus.json" COMMAND_ERROR_IS_FATAL ANY)
add_test(NAME aster_html_hidden_reflection COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
  "$<TARGET_FILE:aster_document>" "${aster_wpt_hidden}" "${CMAKE_CURRENT_BINARY_DIR}/hidden-wpt.json"
  --manifest "${aster_root}/tests/hidden-corpus.json" --stack-limit ${aster_form_stack})
# These complete upstream suites also exercise new Document() and PI nodes.
# Keep their full assertions gated with the optional XML DOM surface.
if(XML_ENABLE)
  add_test(NAME aster_attribute_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document>" "${aster_wpt_attributes}" "${CMAKE_CURRENT_BINARY_DIR}/attributes-wpt.json"
    --manifest "${aster_root}/tests/attributes-corpus.json" --stack-limit ${aster_form_stack})
  add_test(NAME aster_select_wpt COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom_wpt.py"
    "$<TARGET_FILE:aster_document>" "${aster_wpt_select}" "${CMAKE_CURRENT_BINARY_DIR}/select-wpt.json"
    --manifest "${aster_root}/tests/select-corpus.json" --stack-limit ${aster_form_stack})
endif()

add_executable(aster_frame_test "${aster_root}/tests/frame_test.c")
target_link_libraries(aster_frame_test PRIVATE aster_script aster_posix aster_quickjs)
target_include_directories(aster_frame_test PRIVATE "${aster_root}/src/script" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_frame_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_animation_frames COMMAND aster_frame_test)

add_executable(aster_script_turn_budget_test "${aster_root}/tests/script_turn_budget_test.c")
target_link_libraries(aster_script_turn_budget_test PRIVATE aster_script aster_posix)
target_compile_definitions(aster_script_turn_budget_test PRIVATE ASTER_TEST_STACK_LIMIT=$<IF:$<BOOL:${ASTER_SANITIZE}>,4194304,1048576>)
target_compile_options(aster_script_turn_budget_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_script_turn_budget_test PROPERTIES C_EXTENSIONS OFF)
add_test(NAME aster_script_turn_budget COMMAND aster_script_turn_budget_test)
add_test(NAME aster_script_turn_budget_cli COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/script_turn_budget_cli.py" "$<TARGET_FILE:aster_document>" ${aster_document_test_stack})

add_executable(aster_latency_scheduling_test "${aster_root}/tests/latency_scheduling_test.c")
target_link_libraries(aster_latency_scheduling_test PRIVATE aster_script aster_posix)
target_compile_definitions(aster_latency_scheduling_test PRIVATE ASTER_TEST_STACK_LIMIT=$<IF:$<BOOL:${ASTER_SANITIZE}>,4194304,1048576>)
target_compile_options(aster_latency_scheduling_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_latency_scheduling_test PROPERTIES C_EXTENSIONS OFF)
add_test(NAME aster_latency_scheduling COMMAND aster_latency_scheduling_test "${CMAKE_CURRENT_BINARY_DIR}/latency-scheduling-tmp")

add_test(NAME aster_frame_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/frame-results.json" --suite frames --stack-limit ${aster_form_stack})

add_executable(aster_image_resource_test "${aster_root}/tests/image_resource_test.c")
target_link_libraries(aster_image_resource_test PRIVATE aster_css aster_posix)
target_include_directories(aster_image_resource_test PRIVATE "${aster_root}/src/css" "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_image_resource_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_image_resource_test aster_image_fixtures)
foreach(source app store.astp deflate.astp)
  add_test(NAME aster_image_resource_${source} COMMAND aster_image_resource_test "${aster_image_fixtures}/${source}")
endforeach()
add_executable(aster_dom_image_test "${aster_root}/tests/dom_image_test.c")
target_link_libraries(aster_dom_image_test PRIVATE aster_script aster_posix)
target_include_directories(aster_dom_image_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
target_compile_options(aster_dom_image_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_compile_definitions(aster_dom_image_test PRIVATE ASTER_TEST_STACK_LIMIT=${aster_form_stack})
add_dependencies(aster_dom_image_test aster_image_fixtures)
foreach(source app store.astp deflate.astp)
  add_test(NAME aster_dom_image_${source} COMMAND aster_dom_image_test "${aster_image_fixtures}/${source}")
endforeach()

# ASan Debug frames in QuickJS inflate native event + promise checkpoint stacks;
# release validation separately retains the 256 KiB runtime stack limit.
set(aster_image_test_stack 262144)
if(ASTER_SANITIZE)
  set(aster_image_test_stack 2097152)
endif()
add_test(NAME aster_image_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/images.py"
  "$<TARGET_FILE:aster_document>" "${aster_image_fixtures}/app" "${CMAKE_CURRENT_BINARY_DIR}/image-results.json"
  --stack-limit ${aster_image_test_stack})
if(NET_ENABLE AND HTTP_ENABLE)
  add_executable(aster_image_remote_test "${aster_root}/tests/image_remote_test.c")
  target_link_libraries(aster_image_remote_test PRIVATE aster_html aster_posix aster_posix_net)
  target_include_directories(aster_image_remote_test PRIVATE "${aster_html}" "${aster_root}/src/dom" "${aster_root}/src/core")
  target_compile_options(aster_image_remote_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_dependencies(aster_image_remote_test aster_image_fixtures)
  add_test(NAME aster_image_remote COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/image_remote.py"
    "$<TARGET_FILE:aster_document>" "$<TARGET_FILE:aster_image_remote_test>" "${aster_image_fixtures}/app")
endif()

if(EMB_ENABLE)
  aster_builtin(emb "${emb_generated}/emb.js")
  target_sources(aster_script PRIVATE "${aster_root}/src/script/emb.c")
  target_include_directories(aster_script PRIVATE "${aster_root}/src/emb")
endif()
if(EMB_ENABLE AND EMB_MOCK_ENABLE)
  add_executable(aster_emb_document "${aster_root}/host/document.c")
  target_compile_definitions(aster_emb_document PRIVATE ASTER_EMB_DEMO=1)
  target_link_libraries(aster_emb_document PRIVATE aster_script aster_posix aster_emb_mock)
  target_compile_options(aster_emb_document PRIVATE -Wall -Wextra -Wpedantic -Werror)

  add_executable(aster_emb_script_test "${aster_root}/tests/emb_script_test.c")
  target_link_libraries(aster_emb_script_test PRIVATE aster_script aster_posix aster_emb_mock)
  target_compile_options(aster_emb_script_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_emb_script COMMAND aster_emb_script_test)
endif()
if(NOT EMB_ENABLE)
  add_test(NAME aster_emb_disabled COMMAND "${Python3_EXECUTABLE}"
    "${aster_root}/tests/emb_off.py" "$<TARGET_FILE:aster_document>"
    "$<TARGET_FILE:aster>" "$<TARGET_FILE:aster_script>")
endif()

target_sources(aster_script PRIVATE "${aster_root}/src/script/network.c" "${aster_root}/src/script/form_data.c" "${aster_root}/src/script/fetch.c")
if(NET_ENABLE)
  target_include_directories(aster_script PRIVATE "${aster_root}/src/net" "${aster_llhttp_source}/include")
endif()
if(NET_ENABLE AND HTTP_ENABLE)
  aster_builtin(xhr "${aster_root}/src/script/xhr.js")
  target_sources(aster_script PRIVATE "${aster_root}/src/script/xhr.c")
endif()
if(NET_ENABLE AND WEBSOCKET_ENABLE)
  aster_builtin(websocket "${aster_root}/src/script/websocket.js")
  target_sources(aster_script PRIVATE "${aster_root}/src/script/websocket.c")
endif()
if(ASTER_RTC_ENABLE)
  aster_builtin(webrtc "${aster_root}/src/script/webrtc.js")
  target_sources(aster_script PRIVATE "${aster_root}/src/script/webrtc.c")
endif()

if(NET_ENABLE)
  foreach(host IN ITEMS aster_document aster_emb_document aster_engine_test_host)
    if(TARGET ${host})
      target_compile_definitions(${host} PRIVATE ASTER_NETWORK_HOST=1)
      target_link_libraries(${host} PRIVATE aster_posix_net)
    endif()
  endforeach()
endif()
add_test(NAME aster_network_javascript COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/network_script.py" "$<TARGET_FILE:aster_document>"
  "$<IF:$<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${HTTP_ENABLE}>>,ON,OFF>"
  "$<IF:$<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${WEBSOCKET_ENABLE}>>,ON,OFF>"
  "$<IF:$<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${TLS_ENABLE}>>,ON,OFF>")
if(NET_ENABLE AND HTTP_ENABLE)
  add_executable(aster_network_script_test "${aster_root}/tests/network_script_test.c")
  target_link_libraries(aster_network_script_test PRIVATE aster_script aster_posix)
  target_include_directories(aster_network_script_test PRIVATE "${aster_root}/src/core")
  target_compile_options(aster_network_script_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_network_script_lifecycle COMMAND aster_network_script_test)
endif()
if(NET_ENABLE AND HTTP_ENABLE AND WEBSOCKET_ENABLE)
  add_test(NAME aster_network_demo COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/network_demo.py" "$<TARGET_FILE:aster_document>")
endif()
# NET OFF inspects Aster link inputs as well as the final executable: Linux
# Clang ASan supplies weak socket interceptors even when no caller exists.
set(aster_document_audit_inputs
  "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/aster_document.dir/__/host/document.c.o"
  "$<TARGET_FILE:aster_posix>" "$<TARGET_FILE:aster_quickjs>" "$<TARGET_FILE:aster_css>"
  "$<TARGET_FILE:aster_html>" "$<TARGET_FILE:aster_bitmap>" "$<TARGET_FILE:aster_dtoa>"
  "$<TARGET_FILE:aster>" "$<TARGET_FILE:aster_miniz>" "$<TARGET_FILE:aster_icu_bidi_properties>")
if(TARGET aster_expat)
  list(APPEND aster_document_audit_inputs "$<TARGET_FILE:aster_expat>")
endif()
add_test(NAME aster_network_script_audit COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/audit_network_script.py" "$<TARGET_FILE:aster_script>"
  "$<TARGET_FILE:aster_document>" "${NET_ENABLE}" "${WEBSOCKET_ENABLE}" ${aster_document_audit_inputs})
