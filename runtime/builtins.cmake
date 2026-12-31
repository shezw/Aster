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
if(ASTER_JS_ENGINE STREQUAL "XJS")
  if(ASTER_XJS_HOST_LIB)
    if(NOT EXISTS "${ASTER_XJS_HOST_LIB}")
      message(FATAL_ERROR "Missing ASTER_XJS_HOST_LIB: ${ASTER_XJS_HOST_LIB}")
    endif()
    set(_aster_xjs_host_link "${ASTER_XJS_HOST_LIB}")
  else()
    set(_aster_xjs_host_link "${CMAKE_CURRENT_BINARY_DIR}/builtins/xjs_host.o")
    file(GLOB _aster_xjs_core_deps "${aster_xjs_dir}/src/core/*" "${aster_xjs_dir}/include/*.h")
    add_custom_command(OUTPUT "${_aster_xjs_host_link}"
      COMMAND "${ASTER_HOST_CC}" -std=c11 -O2 -fwrapv -D_GNU_SOURCE -DXJS_NO_JIT=1
        "-I${aster_xjs_dir}/include" "-I${aster_xjs_dir}/src"
        -c "${aster_xjs_dir}/src/xjs.c" -o "${_aster_xjs_host_link}"
      DEPENDS "${aster_xjs_dir}/src/xjs.c" ${_aster_xjs_core_deps}
      COMMENT "Building native host XJS core object for Aster builtins" VERBATIM)
  endif()
  # Native and cross builds use the same standard library factories.
  # Generate them with the host library before compiling the target adapter.
  set(xjs_stdlib_compiler "${CMAKE_CURRENT_BINARY_DIR}/builtins/xjs-compile-stdlib")
  set(xjs_stdlib_blob "${aster_builtin_dir}/xjs_stdlib_xjb.inc")
  add_custom_command(OUTPUT "${xjs_stdlib_blob}"
    COMMAND "${ASTER_HOST_CC}" -std=c11 -O1 "-I${aster_xjs_dir}/include" "-I${aster_xjs_dir}/src"
      "${aster_xjs_dir}/bridge/qjs_compat/compile_stdlib.c" "${_aster_xjs_host_link}" -lm -o "${xjs_stdlib_compiler}"
    COMMAND "${xjs_stdlib_compiler}" "${xjs_stdlib_blob}.tmp"
    COMMAND "${CMAKE_COMMAND}" -E rename "${xjs_stdlib_blob}.tmp" "${xjs_stdlib_blob}"
    DEPENDS "${_aster_xjs_host_link}" "${aster_xjs_dir}/include/xjs.h"
      "${aster_xjs_dir}/bridge/qjs_compat/compile_stdlib.c" "${aster_xjs_dir}/src/xjs_stdlib_scripts.h"
    BYPRODUCTS "${xjs_stdlib_compiler}" COMMENT "Compiling XJS standard library bytecode" VERBATIM)
  target_sources(aster_quickjs PRIVATE "${xjs_stdlib_blob}")
  target_include_directories(aster_quickjs PRIVATE "${aster_builtin_dir}")
  target_compile_definitions(aster_quickjs PRIVATE XJS_STDLIB_XJB=1)
  set(host_qjs_sources "${aster_root}/tools/compile_builtin.c"
    "${aster_xjs_dir}/bridge/qjs_compat/xjs_qjs_shim.c"
    "${aster_xjs_dir}/bridge/qjs_compat/xjs_aster_hooks.c"
    "${aster_xjs_dir}/src/xjs_stdlib.c"
    "${aster_xjs_dir}/src/xjs_stdlib_extra.c"
    "${aster_quickjs_generated}/libregexp.c"
    "${aster_quickjs_generated}/libunicode.c"
    "${aster_quickjs_generated}/cutils.c"
    "${aster_quickjs_source}/dtoa.c")
  add_custom_command(OUTPUT "${aster_builtin_compiler}"
    COMMAND "${ASTER_HOST_CC}" -std=gnu11 -O1 -fwrapv -funsigned-char -D_GNU_SOURCE
      -DASTER_QJS_HOST_COMPILER -DASTER_USE_REGEXP_ENV=1 -DXJS_NO_JIT=1 -DXJS_WITH_REGEXP=1
      "-I${aster_xjs_dir}/bridge/qjs_compat" "-I${aster_xjs_dir}/include"
      "-I${aster_quickjs_source}" "-I${aster_quickjs_generated}"
      "-I${aster_root}/src/script" "-I${aster_root}/src/core"
      ${host_qjs_sources} "${_aster_xjs_host_link}" -lm -o "${aster_builtin_compiler}.tmp"
    COMMAND "${CMAKE_COMMAND}" -E rename "${aster_builtin_compiler}.tmp" "${aster_builtin_compiler}"
    DEPENDS ${host_qjs_sources} "${_aster_xjs_host_link}" "${aster_quickjs_generated}/regexp_env.h"
      "${aster_xjs_dir}/src/xjs_stdlib_scripts.h" "${aster_xjs_dir}/include/xjs.h"
      "${aster_xjs_dir}/src/xjs_iterator.inc" "${aster_xjs_dir}/src/xjs_date.inc"
      "${aster_xjs_dir}/src/xjs_atomics.inc" "${aster_xjs_dir}/src/xjs_uint8.inc"
      "${aster_xjs_dir}/include/xjs_stdlib.h"
      "${aster_xjs_dir}/bridge/qjs_compat/xjs_qjs_internal.h" "${aster_xjs_dir}/bridge/qjs_compat/quickjs.h"
      "${aster_xjs_dir}/bridge/qjs_compat/xjs_embed_alloc.h"
      "${aster_root}/src/script/qjs_modules.h" "${aster_root}/src/script/qjs_encoding.h"
    COMMENT "Building native XJS compiler for Aster builtins" VERBATIM)
else()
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
endif()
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
