# Aster | A S T E R | host-compiled Web bindings | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
set(ASTER_BUILTIN_DEBUG_INFO "LINES" CACHE STRING "Builtin JS metadata: LINES, FULL or NONE")
set_property(CACHE ASTER_BUILTIN_DEBUG_INFO PROPERTY STRINGS LINES FULL NONE)
if(NOT ASTER_BUILTIN_DEBUG_INFO MATCHES "^(LINES|FULL|NONE)$")
  message(FATAL_ERROR "ASTER_BUILTIN_DEBUG_INFO must be LINES, FULL or NONE")
endif()

find_program(ASTER_HOST_CC NAMES cc clang gcc NO_CMAKE_FIND_ROOT_PATH REQUIRED)
set(aster_builtin_dir "${CMAKE_CURRENT_BINARY_DIR}/builtins/${ASTER_BUILTIN_DEBUG_INFO}")
file(MAKE_DIRECTORY "${aster_builtin_dir}")
set(aster_builtin_compiler "${CMAKE_CURRENT_BINARY_DIR}/builtins/aster-compile-builtin")
set(host_qjs_sources "${aster_root}/tools/compile_builtin.c"
  "${aster_quickjs_generated}/quickjs.c" "${aster_quickjs_generated}/libregexp.c"
  "${aster_quickjs_generated}/libunicode.c" "${aster_quickjs_generated}/cutils.c"
  "${aster_quickjs_source}/dtoa.c")
file(GLOB host_qjs_headers "${aster_quickjs_source}/*.h")
add_custom_command(OUTPUT "${aster_builtin_compiler}"
  COMMAND "${ASTER_HOST_CC}" -std=gnu11 -O1 -fwrapv -funsigned-char -D_GNU_SOURCE
    -DASTER_QJS_HOST_COMPILER -DCONFIG_LAZY_COMPILE=0 "-DCONFIG_VERSION=\"${aster_quickjs_version}\""
    "-I${aster_quickjs_source}" "-I${aster_root}/src/script"
    ${host_qjs_sources} -lm -o "${aster_builtin_compiler}.tmp"
  COMMAND "${CMAKE_COMMAND}" -E rename "${aster_builtin_compiler}.tmp" "${aster_builtin_compiler}"
  DEPENDS ${host_qjs_sources} ${host_qjs_headers} "${aster_quickjs_generated}/regexp_env.h" "${aster_root}/src/script/qjs_modules.h"
    "${aster_root}/src/script/qjs_storage.inc" "${aster_root}/src/script/qjs_clone.inc" "${aster_root}/src/script/qjs_encoding.inc" "${aster_root}/src/script/qjs_encoding.h"
  COMMENT "Building native QuickJS compiler for Aster builtins" VERBATIM)
add_custom_target(aster_script_compiler DEPENDS "${aster_builtin_compiler}")
set_property(TARGET aster_script_compiler PROPERTY ASTER_COMPILER_PATH "${aster_builtin_compiler}")
add_dependencies(aster_script aster_script_compiler)

target_include_directories(aster_script PRIVATE "${aster_builtin_dir}")
if(CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
  target_compile_definitions(aster_script PRIVATE ASTER_BUILTIN_ROM_DATA=1)
endif()
function(aster_builtin name source)
  set(blob "${aster_builtin_dir}/${name}_bytecode.inc")
  add_custom_command(OUTPUT "${blob}"
    COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_script.py"
      "${aster_builtin_compiler}" "${source}" "${blob}" "${name}" "${ASTER_BUILTIN_DEBUG_INFO}"
    DEPENDS "${aster_builtin_compiler}" "${source}" "${aster_root}/tools/prepare_script.py"
    COMMENT "Compiling Aster builtin ${name}" VERBATIM)
  target_sources(aster_script PRIVATE "${blob}")
endfunction()

# Emit a private C header for a firmware-owned, classic application script.
function(aster_precompile_classic target source logical_name symbol profile)
  if(NOT profile MATCHES "^(LINES|FULL|NONE)$" OR NOT symbol MATCHES "^[a-zA-Z_][a-zA-Z_0-9]*$")
    message(FATAL_ERROR "Invalid classic script metadata profile or C symbol")
  endif()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  get_target_property(compiler aster_script_compiler ASTER_COMPILER_PATH)
  set(driver "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/prepare_script.py")
  set(opt_flags)
  set(opt_deps)
  if(ASTER_PRECOMPILE_JS_OPT)
    list(APPEND opt_flags --optimize)
    list(APPEND opt_deps "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/js_o2_opt.mjs")
    string(SHA256 identity "${source}|${logical_name}|O2")
  else()
    string(SHA256 identity "${source}|${logical_name}")
  endif()
  set(directory "${CMAKE_CURRENT_BINARY_DIR}/precompiled/${target}/${profile}/${identity}")
  set(blob "${directory}/${symbol}_bytecode.inc")
  add_custom_command(OUTPUT "${blob}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
    COMMAND "${Python3_EXECUTABLE}" "${driver}" ${opt_flags} "${compiler}" "${source}" "${blob}"
            "${symbol}" "${profile}" "${logical_name}"
    DEPENDS "${compiler}" "${driver}" "${source}" ${opt_deps}
    COMMENT "Precompiling application script ${logical_name} (${profile})" VERBATIM)
  add_dependencies(${target} aster_script_compiler)
  target_sources(${target} PRIVATE "${blob}")
  target_include_directories(${target} PRIVATE "${directory}")
endfunction()
