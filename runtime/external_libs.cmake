# Aster | A S T E R | Pre-built / pre-configured external shared libraries | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
#
# Allows Aster to link against pre-built or system-provided shared libraries
# (e.g. libcairo.so, libpixman-1.so, libfreetype.so, libpng16.so, libjpeg.so,
# libz.so, libexpat.so on embedded Linux targets like RK3506) instead of
# compiling vendored static copies.

set(ASTER_EXTERNAL_LIB_DIR "" CACHE PATH "Directory containing pre-built target shared libraries (.so)")
set(ASTER_EXTERNAL_INCLUDE_DIR "" CACHE PATH "Optional directory containing pre-built target library headers")
option(ASTER_USE_EXTERNAL_LIBS "Use pre-built/system shared libraries for supported third-party dependencies" OFF)

option(ASTER_USE_EXTERNAL_CAIRO "Link against an external/prebuilt libcairo shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_PIXMAN "Link against an external/prebuilt libpixman-1 shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_FREETYPE "Link against an external/prebuilt libfreetype shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_PNG "Link against an external/prebuilt libpng shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_ZLIB "Link against an external/prebuilt libz shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_JPEG "Link against an external/prebuilt libjpeg-turbo shared library" ${ASTER_USE_EXTERNAL_LIBS})
option(ASTER_USE_EXTERNAL_EXPAT "Link against an external/prebuilt libexpat shared library" ${ASTER_USE_EXTERNAL_LIBS})

set(ASTER_EXTERNAL_JPEG_LIB_VERSION "80" CACHE STRING "JPEG_LIB_VERSION ABI of external libjpeg (e.g. 80 for libjpeg.so.8, 62 for libjpeg.so.62)")

if(ASTER_EXTERNAL_LIB_DIR AND EXISTS "${ASTER_EXTERNAL_LIB_DIR}")
  # Allow GNU ld to resolve transitive DT_NEEDED shared libs (e.g. librga.so.2,
  # libfontconfig.so.1, libbz2.so.1.0) during cross-linking without baking host paths,
  # and allow target-newer glibc symbols referenced only by prebuilt target .so files.
  add_link_options("LINKER:-rpath-link,${ASTER_EXTERNAL_LIB_DIR}" "LINKER:--allow-shlib-undefined")
endif()

function(aster_find_external_library out_var cache_name)
  set(options)
  set(oneValueArgs)
  set(multiValueArgs NAMES)
  cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

  set(${cache_name} "${${cache_name}}" CACHE FILEPATH "Pre-built external library path for ${cache_name}")
  if(${cache_name} AND EXISTS "${${cache_name}}")
    set(${out_var} "${${cache_name}}" PARENT_SCOPE)
    return()
  endif()

  set(_found "")
  if(ASTER_EXTERNAL_LIB_DIR AND EXISTS "${ASTER_EXTERNAL_LIB_DIR}")
    foreach(_name IN LISTS ARG_NAMES)
      foreach(_cand
        "${ASTER_EXTERNAL_LIB_DIR}/lib${_name}.so"
        "${ASTER_EXTERNAL_LIB_DIR}/lib${_name}${CMAKE_SHARED_LIBRARY_SUFFIX}"
        "${ASTER_EXTERNAL_LIB_DIR}/${_name}")
        if(EXISTS "${_cand}")
          set(_found "${_cand}")
          break()
        endif()
      endforeach()
      if(_found)
        break()
      endif()
      file(GLOB _so_matches "${ASTER_EXTERNAL_LIB_DIR}/lib${_name}.so.*")
      list(SORT _so_matches)
      if(_so_matches)
        list(GET _so_matches 0 _found)
        break()
      endif()
    endforeach()
  endif()
  if(NOT _found)
    find_library(_found NAMES ${ARG_NAMES})
  endif()
  if(NOT _found)
    message(FATAL_ERROR "External library for ${cache_name} (names: ${ARG_NAMES}) not found. "
      "Set ${cache_name} or ASTER_EXTERNAL_LIB_DIR.")
  endif()
  set(${cache_name} "${_found}" CACHE FILEPATH "Pre-built external library path for ${cache_name}" FORCE)
  set(${out_var} "${_found}" PARENT_SCOPE)
  unset(_found CACHE)
endfunction()

function(aster_find_external_include out_var cache_name)
  set(options)
  set(oneValueArgs FALLBACK)
  set(multiValueArgs HEADER_NAMES PATH_SUFFIXES)
  cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

  set(${cache_name} "${${cache_name}}" CACHE PATH "Header directory for ${cache_name}")
  if(${cache_name} AND EXISTS "${${cache_name}}")
    set(${out_var} "${${cache_name}}" PARENT_SCOPE)
    return()
  endif()

  set(_inc "")
  if(ASTER_EXTERNAL_INCLUDE_DIR AND EXISTS "${ASTER_EXTERNAL_INCLUDE_DIR}")
    foreach(_hdr IN LISTS ARG_HEADER_NAMES)
      if(EXISTS "${ASTER_EXTERNAL_INCLUDE_DIR}/${_hdr}")
        set(_inc "${ASTER_EXTERNAL_INCLUDE_DIR}")
        break()
      endif()
      foreach(_suf IN LISTS ARG_PATH_SUFFIXES)
        if(EXISTS "${ASTER_EXTERNAL_INCLUDE_DIR}/${_suf}/${_hdr}")
          set(_inc "${ASTER_EXTERNAL_INCLUDE_DIR}/${_suf}")
          break()
        endif()
      endforeach()
      if(_inc)
        break()
      endif()
    endforeach()
  endif()
  if(NOT _inc AND NOT CMAKE_CROSSCOMPILING)
    find_path(_inc NAMES ${ARG_HEADER_NAMES} PATH_SUFFIXES ${ARG_PATH_SUFFIXES})
  endif()
  if(NOT _inc AND ARG_FALLBACK)
    set(_inc "${ARG_FALLBACK}")
  endif()
  if(NOT _inc)
    message(FATAL_ERROR "External headers for ${cache_name} (${ARG_HEADER_NAMES}) not found. "
      "Set ${cache_name} or ASTER_EXTERNAL_INCLUDE_DIR.")
  endif()
  set(${cache_name} "${_inc}" CACHE PATH "Header directory for ${cache_name}" FORCE)
  set(${out_var} "${_inc}" PARENT_SCOPE)
  unset(_inc CACHE)
endfunction()
