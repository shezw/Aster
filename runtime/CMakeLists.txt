# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Preserve the selected profile when reconfiguring a build made with the old spelling.
if(DEFINED MCU_OPTMIZE)
  message(DEPRECATION "MCU_OPTMIZE was renamed to MCU_OPTIMIZE. Update your CMake configuration.")
  if(NOT DEFINED MCU_OPTIMIZE)
    set(MCU_OPTIMIZE "${MCU_OPTMIZE}" CACHE BOOL "Enable MCU performance optimizations with reduced rendering fidelity")
  endif()
  unset(MCU_OPTMIZE CACHE)
endif()
option(MCU_OPTIMIZE "Enable MCU performance optimizations with reduced rendering fidelity" OFF)
set(_aster_desktop_default OFF)
if((APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT MCU_OPTIMIZE AND NOT ESP_PLATFORM AND NOT CMAKE_CROSSCOMPILING AND NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
  set(_aster_desktop_default ON)
endif()
option(ASTER_DESKTOP_ENABLE "Enable Desktop-tier conditional capabilities (mutually exclusive with MCU_OPTIMIZE)" ${_aster_desktop_default})
if(MCU_OPTIMIZE AND ASTER_DESKTOP_ENABLE)
  message(FATAL_ERROR "MCU_OPTIMIZE and ASTER_DESKTOP_ENABLE are mutually exclusive tiers; disable one explicitly.")
endif()
if(MCU_OPTIMIZE)
  if(ENABLE_IFRAME)
    message(WARNING "ENABLE_IFRAME is not supported when MCU_OPTIMIZE=ON; forcing ENABLE_IFRAME=OFF.")
  endif()
  set(ENABLE_IFRAME OFF CACHE BOOL "Compile optional HTML iframe browsing context support" FORCE)
endif()
set(aster_desktop_codec_default ON)
if(MCU_OPTIMIZE OR ESP_PLATFORM OR CMAKE_SYSTEM_NAME STREQUAL "Generic")
  set(aster_desktop_codec_default OFF)
endif()
option(WOFF2_ENABLE "Decode WOFF2 web fonts with the bundled Brotli decoder" ${aster_desktop_codec_default})
set(aster_http_brotli_default ${aster_desktop_codec_default})
if(MCU_OPTIMIZE)
  set(aster_http_brotli_default OFF)
endif()
option(ASTER_HTTP_BROTLI "Decode Brotli (br) HTTP responses with the bundled Brotli decoder" ${aster_http_brotli_default})
option(WEBP_ENABLE "Decode still WebP images" ${aster_desktop_codec_default})
set(ASTER_JS_ENGINE "XJS" CACHE STRING "JavaScript engine backend: XJS or QUICKJS")
set_property(CACHE ASTER_JS_ENGINE PROPERTY STRINGS XJS QUICKJS)
set(aster_pbt_jit_default OFF)
if(ASTER_JS_ENGINE STREQUAL "QUICKJS")
  set(aster_pbt_jit_default ${aster_desktop_codec_default})
endif()
option(ASTER_PBT_JIT_ENABLE "Compile on-device multi-arch PBT JIT emitters into runtime" ${aster_pbt_jit_default})
if(ASTER_JS_ENGINE STREQUAL "XJS" AND ASTER_PBT_JIT_ENABLE)
  set(ASTER_PBT_JIT_ENABLE OFF CACHE BOOL "Compile on-device multi-arch PBT JIT emitters into runtime" FORCE)
endif()
option(ENABLE_CMD_CONSOLE "Build the local JavaScript console in the desktop host" OFF)
message(STATUS "Aster layering: JS=${ASTER_JS_ENGINE}, ASTER_DESKTOP_ENABLE=${ASTER_DESKTOP_ENABLE}, MCU_OPTIMIZE=${MCU_OPTIMIZE}, ENABLE_IFRAME=${ENABLE_IFRAME}, WOFF2=${WOFF2_ENABLE}, WEBP=${WEBP_ENABLE}, PBT_JIT=${ASTER_PBT_JIT_ENABLE}")
include("${CMAKE_CURRENT_SOURCE_DIR}/external_libs.cmake")
include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(aster_miniz_source
  URL https://github.com/richgel999/miniz/archive/refs/tags/3.0.2.tar.gz
  URL_HASH SHA256=c4b4c25a4eb81883448ff8924e6dba95c800094a198dc9ce66a292ac2ef8e018
  SOURCE_SUBDIR aster-no-upstream-build)
FetchContent_MakeAvailable(aster_miniz_source)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/miniz_export.h" CONTENT
  "/* Aster | A S T E R | generated static miniz configuration */\n#define MINIZ_EXPORT\n")
add_library(aster_miniz STATIC
  "${aster_miniz_source_SOURCE_DIR}/miniz.c"
  "${aster_miniz_source_SOURCE_DIR}/miniz_tinfl.c"
  "${aster_miniz_source_SOURCE_DIR}/miniz_zip.c")
target_include_directories(aster_miniz SYSTEM PUBLIC
  "${aster_miniz_source_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(aster_miniz PUBLIC MINIZ_NO_STDIO
  MINIZ_NO_DEFLATE_APIS MINIZ_NO_ZLIB_APIS
  MINIZ_NO_TIME MINIZ_NO_MALLOC)

set(aster_root "${CMAKE_CURRENT_SOURCE_DIR}/..")
add_library(aster STATIC
  "${aster_root}/src/core/runtime.c" "${aster_root}/src/core/sync.c"
  "${aster_root}/src/core/event.c"
  "${aster_root}/src/core/input.c"
  "${aster_root}/src/core/deferred.c"
  "${aster_root}/src/core/pbt_wire.c"
  "${aster_root}/src/core/media.c"
  "${aster_root}/src/emb/ring.c"
  "${aster_root}/src/resource/resource.c"
  "${aster_root}/src/resource/url.c" "${aster_root}/src/resource/load.c"
  "${aster_root}/src/graphics/vendor_memory.c")
target_include_directories(aster PUBLIC "${aster_root}/include"
  PRIVATE "${aster_root}/src/core" "${aster_root}/src/graphics")
target_link_libraries(aster PRIVATE aster_miniz)
set_target_properties(aster PROPERTIES C_EXTENSIONS OFF)
# ESP-IDF can add the runtime directly under its own project.
include("${CMAKE_CURRENT_LIST_DIR}/version.cmake")
if(NOT DEFINED ASTER_MAX_FPS OR ASTER_MAX_FPS STREQUAL "")
  set(ASTER_MAX_FPS 120)
endif()
if(NOT ASTER_MAX_FPS MATCHES "^[1-9][0-9]*$" OR ASTER_MAX_FPS GREATER 1000)
  message(FATAL_ERROR "ASTER_MAX_FPS must be an integer between 1 and 1000 (got '${ASTER_MAX_FPS}')")
endif()
if(NOT DEFINED ASTER_FIXED_JS_FRAMES OR ASTER_FIXED_JS_FRAMES STREQUAL "")
  set(ASTER_FIXED_JS_FRAMES 0)
endif()
string(TOUPPER "${ASTER_FIXED_JS_FRAMES}" aster_fixed_js_upper)
if(aster_fixed_js_upper STREQUAL "MAX")
  set(aster_fixed_js_def "0xFFFFu")
elseif(aster_fixed_js_upper MATCHES "^(0|1|5|10|30|60|90|120)$")
  set(aster_fixed_js_def "${aster_fixed_js_upper}u")
else()
  message(FATAL_ERROR "ASTER_FIXED_JS_FRAMES must be 0 (follow), 1, 5, 10, 30, 60, 90, 120, or MAX (got '${ASTER_FIXED_JS_FRAMES}')")
endif()
target_compile_definitions(aster PRIVATE ASTER_RUNTIME_VERSION="${ASTER_RUNTIME_VERSION}"
  ASTER_PROFILE_NAME="${ASTER_PROFILE_NORMALIZED}")
target_compile_definitions(aster PUBLIC MCU_OPTIMIZE=$<BOOL:${MCU_OPTIMIZE}>
  ASTER_DESKTOP_ENABLE=$<BOOL:${ASTER_DESKTOP_ENABLE}>
  ASTER_PBT_JIT_ENABLE=$<BOOL:${ASTER_PBT_JIT_ENABLE}>
  ASTER_BACKEND_ROMAN_COMPILED=$<BOOL:${ASTER_BACKEND_ROMAN}>
  ASTER_BACKEND_CAIRO_COMPILED=$<BOOL:${ASTER_BACKEND_CAIRO}>
  ASTER_BACKEND_THORVG_COMPILED=$<BOOL:${ASTER_BACKEND_THORVG}>
  ASTER_BACKEND_GPU_COMPILED=$<BOOL:${ASTER_BACKEND_GPU}>
  ASTER_WOFF2_COMPILED=$<BOOL:${WOFF2_ENABLE}>
  ASTER_WEBP_COMPILED=$<BOOL:${WEBP_ENABLE}>
  ASTER_MAX_FPS=${ASTER_MAX_FPS}u
  ASTER_FIXED_JS_FRAMES=${aster_fixed_js_def}
  NET_ENABLE=$<BOOL:${NET_ENABLE}>
  HTTP_ENABLE=$<BOOL:${HTTP_ENABLE}> WEBSOCKET_ENABLE=$<BOOL:${WEBSOCKET_ENABLE}> TLS_ENABLE=$<BOOL:${TLS_ENABLE}>)
target_compile_definitions(aster PUBLIC EMB_ENABLE=$<BOOL:${EMB_ENABLE}> ASTER_RTC_ENABLE=$<BOOL:${ASTER_RTC_ENABLE}> BACKDROP_FILTER_ENABLE=$<BOOL:${BACKDROP_FILTER_ENABLE}> ENABLE_IFRAME=$<BOOL:${ENABLE_IFRAME}>)
if(ASTER_RTC_ENABLE)
  target_sources(aster PRIVATE "${aster_root}/src/core/rtc.c")
endif()
target_compile_options(aster PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_library(aster_posix STATIC
  "${aster_root}/platform/posix/posix.c"
  "${aster_root}/platform/posix/input_source.c")
if(NET_ENABLE)
  target_sources(aster_posix PRIVATE "${aster_root}/platform/posix/udp.c")
endif()
target_include_directories(aster_posix PUBLIC "${aster_root}/platform/posix")
target_link_libraries(aster_posix PUBLIC aster)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(Threads REQUIRED)
  target_link_libraries(aster_posix PRIVATE Threads::Threads)
endif()
target_compile_options(aster_posix PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_host "${aster_root}/host/main.c")
target_link_libraries(aster_host PRIVATE aster_posix)
target_compile_options(aster_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(aster_input_test "${aster_root}/tests/input_test.c")
target_link_libraries(aster_input_test PRIVATE aster_posix)
target_compile_options(aster_input_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_input_replay COMMAND aster_input_test)
add_executable(aster_deferred_test "${aster_root}/tests/deferred_test.c")
target_link_libraries(aster_deferred_test PRIVATE aster_posix)
target_include_directories(aster_deferred_test PRIVATE "${aster_root}/src/core")
target_compile_options(aster_deferred_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_deferred_completions COMMAND aster_deferred_test)
if(NOT ESP_PLATFORM AND NOT CMAKE_CROSSCOMPILING)
  find_package(Threads REQUIRED)
  add_executable(aster_sync_test "${aster_root}/tests/sync_test.c")
  target_link_libraries(aster_sync_test PRIVATE aster_posix Threads::Threads)
  target_include_directories(aster_sync_test PRIVATE "${aster_root}/src/core")
  target_compile_options(aster_sync_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_sync COMMAND aster_sync_test)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
if((NET_ENABLE AND HTTP_ENABLE AND ASTER_HTTP_BROTLI) OR WOFF2_ENABLE)
  include("${CMAKE_CURRENT_SOURCE_DIR}/dependencies.cmake")
  aster_dependency(brotli)
  file(GLOB aster_brotli_sources "${aster_brotli_source}/c/common/*.c" "${aster_brotli_source}/c/dec/*.c")
  add_library(aster_brotli STATIC ${aster_brotli_sources})
  target_include_directories(aster_brotli PUBLIC "${aster_brotli_source}/c/include"
    PRIVATE "${aster_root}/src/graphics" "${aster_root}/include")
  target_compile_options(aster_brotli PRIVATE -include "${aster_root}/src/graphics/allocator_redirect.h")
  target_link_libraries(aster_brotli PRIVATE aster)
endif()
if(NET_ENABLE)
  include("${CMAKE_CURRENT_SOURCE_DIR}/net.cmake")
endif()
if(ASTER_RTC_ENABLE AND NET_ENABLE AND TLS_ENABLE)
  include("${CMAKE_CURRENT_SOURCE_DIR}/rtc.cmake")
else()
  target_compile_definitions(aster PUBLIC ASTER_RTC_BUILTIN_ENABLE=0)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/media_options.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/emb_options.cmake")
if(EMB_ENABLE)
  include("${CMAKE_CURRENT_SOURCE_DIR}/emb.cmake")
endif()
add_executable(aster_resource_load_test "${aster_root}/tests/resource_load_test.c")
target_link_libraries(aster_resource_load_test PRIVATE aster_posix)
target_include_directories(aster_resource_load_test PRIVATE "${aster_root}/src/core")
if(NET_ENABLE AND HTTP_ENABLE)
  target_link_libraries(aster_resource_load_test PRIVATE aster_posix_net)
endif()
target_compile_options(aster_resource_load_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_resource_loading COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/resource_load.py"
  "$<TARGET_FILE:aster_resource_load_test>" "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
option(ASTER_BUILD_DOCUMENT "Build the Aster document and script modules" ON)
option(ASTER_BUILD_GRAPHICS "Build the formal Aster graphics adapters" ON)
set(aster_desktop_console OFF)
if(ENABLE_CMD_CONSOLE AND ASTER_BUILD_DOCUMENT AND ASTER_BUILD_GRAPHICS)
  set(aster_desktop_console ON)
endif()
set(aster_inspector_enabled OFF)
if(ASTER_INSPECTOR_ENABLE AND ASTER_BUILD_DOCUMENT AND ASTER_BUILD_GRAPHICS)
  set(aster_inspector_enabled ON)
endif()
set(aster_enable_3d_effective OFF)
set(aster_webgl_effective OFF)
set(aster_webgpu_effective OFF)
if(ENABLE_3D AND ASTER_BUILD_GRAPHICS)
  if(WEBGL_ENABLE OR WEBGPU_ENABLE OR CSS3D_ENABLE)
    set(aster_enable_3d_effective ON)
  endif()
  if(WEBGL_ENABLE)
    set(aster_webgl_effective ON)
  endif()
  if(WEBGPU_ENABLE)
    set(aster_webgpu_effective ON)
  endif()
endif()
target_compile_definitions(aster PUBLIC
  ENABLE_CMD_CONSOLE=$<BOOL:${aster_desktop_console}>
  ASTER_INSPECTOR_ENABLE=$<BOOL:${aster_inspector_enabled}>
  ASTER_ENABLE_3D=$<BOOL:${aster_enable_3d_effective}>
  ASTER_WEBGL_ENABLE=$<BOOL:${aster_webgl_effective}>
  ASTER_WEBGPU_ENABLE=$<BOOL:${aster_webgpu_effective}>
  ASTER_CSS3D_ENABLE=$<BOOL:${CSS3D_ENABLE}>
  SVG_ENABLE=$<AND:$<BOOL:${SVG_ENABLE}>,$<BOOL:${ASTER_BUILD_GRAPHICS}>>)
if(ASTER_BUILD_DOCUMENT OR ASTER_BUILD_GRAPHICS)
  include("${CMAKE_CURRENT_SOURCE_DIR}/image.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/bidi_properties.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/geometry.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/canvas.cmake")
endif()
if(ASTER_BUILD_DOCUMENT)
  include("${CMAKE_CURRENT_SOURCE_DIR}/document.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/css.cmake")
endif()
if(ASTER_BUILD_GRAPHICS)
  include("${CMAKE_CURRENT_SOURCE_DIR}/graphics.cmake")
endif()
if(ASTER_BUILD_DOCUMENT AND ASTER_BUILD_GRAPHICS)
  if(SVG_ENABLE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/svg_document.cmake")
  endif()
  include("${CMAKE_CURRENT_SOURCE_DIR}/view.cmake")
endif()
if(ASTER_BUILD_GRAPHICS)
  include("${CMAKE_CURRENT_SOURCE_DIR}/web3d.cmake")
endif()
if(ASTER_BUILD_DOCUMENT AND ASTER_BUILD_GRAPHICS)
  if(aster_inspector_enabled)
    include("${CMAKE_CURRENT_SOURCE_DIR}/inspector.cmake")
  else()
    get_property(aster_ins_audit_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    set(aster_ins_audit_sources "ASTER_INSPECTOR_ENABLE=OFF\n")
    foreach(aster_ins_audit_target IN LISTS aster_ins_audit_targets)
      get_target_property(aster_ins_target_sources "${aster_ins_audit_target}" SOURCES)
      foreach(aster_ins_source IN LISTS aster_ins_target_sources)
        string(APPEND aster_ins_audit_sources "${aster_ins_audit_target}: ${aster_ins_source}\n")
      endforeach()
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/inspector-disabled-sources.txt" CONTENT "${aster_ins_audit_sources}")
    set(aster_ins_audit_files "$<TARGET_FILE:aster>" "$<TARGET_FILE:aster_view>" "$<TARGET_FILE:aster_script>")
    if(TARGET aster_view_demo)
      list(APPEND aster_ins_audit_files "$<TARGET_FILE:aster_view_demo>")
    endif()
    add_test(NAME aster_inspector_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/audit_inspector_disabled.py"
      "${CMAKE_CURRENT_BINARY_DIR}/inspector-disabled-sources.txt"
      "$<IF:$<TARGET_EXISTS:aster_view_demo>,$<TARGET_FILE:aster_view_demo>,->"
      "${aster_range_fixtures}/app"
      ${aster_ins_audit_files})
  endif()
endif()
# RK pixel-quality probe; GNU ld wraps only these test-process calls.
if(TARGET aster_view_background_test AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND ASTER_BACKEND_CAIRO AND ASTER_BACKEND_THORVG)
  add_executable(aster_gradient_aa_probe EXCLUDE_FROM_ALL "${aster_root}/tests/gradient_aa_probe.c" "${aster_root}/tests/gradient_area_oracle.c")
  target_link_libraries(aster_gradient_aa_probe PRIVATE aster_view aster_posix aster_cairo_vendor aster_thorvg_vendor)
  target_include_directories(aster_gradient_aa_probe PRIVATE "${aster_root}/src/view" "${aster_root}/src/css" "${aster_root}/src/dom" "${aster_root}/src/core" "${aster_root}/src/html")
  target_link_options(aster_gradient_aa_probe PRIVATE -Wl,--wrap=cairo_set_antialias -Wl,--wrap=cairo_set_source -Wl,--wrap=tvg_swcanvas_create)
endif()
if(ASTER_BUILD_GRAPHICS AND NOT SVG_ENABLE)
  # Keep a configure-time source manifest as well as checking linked symbols:
  # an unused static archive could otherwise hide accidentally compiled SVG.
  get_property(aster_svg_audit_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  set(aster_svg_audit_sources "SVG_ENABLE=OFF\n")
  foreach(aster_svg_audit_target IN LISTS aster_svg_audit_targets)
    get_target_property(aster_svg_target_sources "${aster_svg_audit_target}" SOURCES)
    foreach(aster_svg_source IN LISTS aster_svg_target_sources)
      string(APPEND aster_svg_audit_sources "${aster_svg_audit_target}: ${aster_svg_source}\n")
    endforeach()
  endforeach()
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/svg-disabled-sources.txt" CONTENT "${aster_svg_audit_sources}")
  set(aster_svg_audit_files "$<TARGET_FILE:aster_graphics>")
  if(TARGET aster_css)
    list(APPEND aster_svg_audit_files "$<TARGET_FILE:aster_css>")
  endif()
  if(TARGET aster_script)
    list(APPEND aster_svg_audit_files "$<TARGET_FILE:aster_script>" "$<TARGET_FILE:aster_document>")
  endif()
  if(TARGET aster_view)
    list(APPEND aster_svg_audit_files "$<TARGET_FILE:aster_view>" "$<TARGET_FILE:aster_document_view>")
  endif()
  add_test(NAME aster_svg_disabled COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/audit_svg_disabled.py"
    "${CMAKE_CURRENT_BINARY_DIR}/svg-disabled-sources.txt" ${aster_svg_audit_files})
endif()
set(fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
add_custom_command(OUTPUT "${fixture_dir}/ready"
  COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/make_fixtures.py" "${fixture_dir}"
  DEPENDS "${aster_root}/tests/make_fixtures.py" VERBATIM)
add_custom_target(aster_fixtures DEPENDS "${fixture_dir}/ready")
add_dependencies(aster_resource_load_test aster_fixtures)
if(TARGET aster_css_document_style_test)
  add_dependencies(aster_css_document_style_test aster_fixtures)
endif()
if(TARGET aster_document_test)
  add_dependencies(aster_document_test aster_fixtures)
  add_dependencies(aster_document_load_test aster_fixtures)
endif()
add_executable(aster_core_test "${aster_root}/tests/core_test.c")
target_link_libraries(aster_core_test PRIVATE aster_posix)
target_compile_definitions(aster_core_test PRIVATE ASTER_TEST_VERSION="${ASTER_RUNTIME_VERSION}")
target_compile_options(aster_core_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_dependencies(aster_core_test aster_fixtures)
add_test(NAME aster_core_resources_budget COMMAND aster_core_test "${fixture_dir}")
if(ASTER_AUDIO_SOLUTION_LEVEL GREATER_EQUAL 2)
  add_executable(aster_audio_mixer_test "${aster_root}/tests/audio_mixer_test.c")
  target_link_libraries(aster_audio_mixer_test PRIVATE aster_posix m)
  target_compile_options(aster_audio_mixer_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_audio_mixer COMMAND aster_audio_mixer_test)
endif()
add_test(NAME aster_host_directory COMMAND aster_host --app "${fixture_dir}/app")
add_test(NAME aster_host_package COMMAND aster_host --app "${fixture_dir}/app.astp")
add_test(NAME aster_pack_tool COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tools/pack.py" "${fixture_dir}/app" "${fixture_dir}/packed.astp")
set_tests_properties(aster_pack_tool PROPERTIES FIXTURES_SETUP packed_app)
add_test(NAME aster_host_packed COMMAND aster_host --app "${fixture_dir}/packed.astp")
set_tests_properties(aster_host_packed PROPERTIES FIXTURES_REQUIRED packed_app)
add_test(NAME aster_core_dependency_audit COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/audit_core.py" "$<TARGET_FILE:aster>"
  "$<TARGET_FILE:aster_miniz>" "$<TARGET_FILE:aster_host>")
target_compile_definitions(aster PRIVATE
  ASTER_XML_COMPILED=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${XML_ENABLE}>>
  ASTER_SYSTEM_INTL_COMPILED=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${ASTER_SYSTEM_INTL}>>
  ASTER_INDEXED_DB_COMPILED=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${ASTER_INDEXED_DB}>>)
add_executable(aster_budget_profile_test "${aster_root}/tests/budget_profile_test.c")
target_link_libraries(aster_budget_profile_test PRIVATE aster_posix)
target_compile_definitions(aster_budget_profile_test PRIVATE
  ASTER_TEST_PROFILE_NAME="${ASTER_PROFILE_NORMALIZED}"
  ASTER_TEST_XML_ENABLE=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${XML_ENABLE}>>
  ASTER_TEST_SYSTEM_INTL=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${ASTER_SYSTEM_INTL}>>
  ASTER_TEST_INDEXED_DB=$<AND:$<BOOL:${ASTER_BUILD_DOCUMENT}>,$<BOOL:${ASTER_INDEXED_DB}>>)
target_compile_options(aster_budget_profile_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_budget_profile COMMAND aster_budget_profile_test)
set(_aster_pruning_manifest "${CMAKE_CURRENT_BINARY_DIR}/profile-pruning-manifest.json")
set(_aster_pruning_targets "")
foreach(_t aster aster_host aster_graphics aster_text aster_html aster_css aster_script aster_pbt_natv aster_view aster_view_demo)
  if(TARGET "${_t}")
    list(APPEND _aster_pruning_targets "${_t}=$<TARGET_FILE:${_t}>")
  endif()
endforeach()
file(GENERATE OUTPUT "${_aster_pruning_manifest}" CONTENT
  "{\n  \"profile\": \"${ASTER_PROFILE_NORMALIZED}\",\n  \"options\": {\n    \"ASTER_DESKTOP_ENABLE\": $<BOOL:${ASTER_DESKTOP_ENABLE}>,\n    \"MCU_OPTIMIZE\": $<BOOL:${MCU_OPTIMIZE}>,\n    \"ASTER_HEADLESS_ONLY\": $<BOOL:${ASTER_HEADLESS_ONLY}>,\n    \"ASTER_BACKEND_ROMAN\": $<BOOL:${ASTER_BACKEND_ROMAN}>,\n    \"ASTER_BACKEND_CAIRO\": $<BOOL:${ASTER_BACKEND_CAIRO}>,\n    \"ASTER_BACKEND_THORVG\": $<BOOL:${ASTER_BACKEND_THORVG}>,\n    \"ASTER_BACKEND_GPU\": $<BOOL:${ASTER_BACKEND_GPU}>,\n    \"SVG_ENABLE\": $<AND:$<BOOL:${SVG_ENABLE}>,$<BOOL:${ASTER_BUILD_GRAPHICS}>>,\n    \"ENABLE_IFRAME\": $<BOOL:${ENABLE_IFRAME}>,\n    \"XML_ENABLE\": $<AND:$<BOOL:${XML_ENABLE}>,$<BOOL:${ASTER_BUILD_DOCUMENT}>>,\n    \"NET_ENABLE\": $<BOOL:${NET_ENABLE}>,\n    \"HTTP_ENABLE\": $<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${HTTP_ENABLE}>>,\n    \"WEBSOCKET_ENABLE\": $<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${WEBSOCKET_ENABLE}>>,\n    \"TLS_ENABLE\": $<AND:$<BOOL:${NET_ENABLE}>,$<BOOL:${TLS_ENABLE}>>,\n    \"WOFF2_ENABLE\": $<BOOL:${WOFF2_ENABLE}>,\n    \"WEBP_ENABLE\": $<BOOL:${WEBP_ENABLE}>,\n    \"BACKDROP_FILTER_ENABLE\": $<BOOL:${BACKDROP_FILTER_ENABLE}>,\n    \"ASTER_SYSTEM_INTL\": $<AND:$<BOOL:${ASTER_SYSTEM_INTL}>,$<BOOL:${ASTER_BUILD_DOCUMENT}>>,\n    \"ASTER_POSIX_STORAGE\": $<AND:$<BOOL:${ASTER_POSIX_STORAGE}>,$<BOOL:${ASTER_BUILD_DOCUMENT}>>,\n    \"ASTER_INDEXED_DB\": $<AND:$<BOOL:${ASTER_INDEXED_DB}>,$<BOOL:${ASTER_BUILD_DOCUMENT}>>,\n    \"EMB_ENABLE\": $<BOOL:${EMB_ENABLE}>,\n    \"ASTER_RTC_ENABLE\": $<BOOL:${ASTER_RTC_ENABLE}>,\n    \"ASTER_INSPECTOR_ENABLE\": $<BOOL:${aster_inspector_enabled}>,\n    \"ENABLE_CMD_CONSOLE\": $<BOOL:${aster_desktop_console}>,\n    \"ASTER_PBT_JIT_ENABLE\": $<BOOL:${ASTER_PBT_JIT_ENABLE}>,\n    \"ASTER_AUDIO_SOLUTION\": ${ASTER_AUDIO_SOLUTION_LEVEL},\n    \"ASTER_VIDEO_SOLUTION\": ${ASTER_VIDEO_SOLUTION_LEVEL}\n  }\n}\n")
add_test(NAME aster_profile_pruning_audit COMMAND "${Python3_EXECUTABLE}"
  "${aster_root}/tests/audit_profile_pruning.py" "${_aster_pruning_manifest}" ${_aster_pruning_targets})
if(ENABLE_SHARED_ASTER)
  include("${CMAKE_CURRENT_SOURCE_DIR}/shared.cmake")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/install.cmake")
