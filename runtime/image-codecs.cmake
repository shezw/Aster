# Aster | PNG and JPEG decoders | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
aster_dependency(zlib)
aster_dependency(libpng)
aster_dependency(libjpeg_turbo)

if(ASTER_USE_EXTERNAL_ZLIB)
  aster_find_external_library(aster_ext_zlib_lib ASTER_EXTERNAL_ZLIB_LIBRARY NAMES z)
  aster_find_external_include(aster_ext_zlib_inc ASTER_EXTERNAL_ZLIB_INCLUDE_DIR
    HEADER_NAMES zlib.h FALLBACK "${aster_zlib_source}")
  add_library(aster_zlib_external SHARED IMPORTED)
  set_target_properties(aster_zlib_external PROPERTIES
    IMPORTED_LOCATION "${aster_ext_zlib_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${aster_ext_zlib_inc}")
endif()

if(ASTER_USE_EXTERNAL_PNG)
  aster_find_external_library(aster_ext_png_lib ASTER_EXTERNAL_PNG_LIBRARY NAMES png16 png)
  set(png_headers "${CMAKE_CURRENT_BINARY_DIR}/png-headers")
  file(READ "${aster_libpng_source}/scripts/pnglibconf.h.prebuilt" png_config)
  file(CONFIGURE OUTPUT "${png_headers}/pnglibconf.h" CONTENT "${png_config}" @ONLY)
  aster_find_external_include(aster_ext_png_inc ASTER_EXTERNAL_PNG_INCLUDE_DIR
    HEADER_NAMES png.h PATH_SUFFIXES libpng16 FALLBACK "${aster_libpng_source}")
  add_library(aster_png SHARED IMPORTED)
  set_target_properties(aster_png PROPERTIES
    IMPORTED_LOCATION "${aster_ext_png_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${aster_ext_png_inc};${png_headers}")
  if(TARGET aster_zlib_external)
    set_property(TARGET aster_png APPEND PROPERTY INTERFACE_LINK_LIBRARIES aster_zlib_external)
  endif()
else()
  # Private inflate implementation. Z_PREFIX isolates it from platform zlib.
  set(zlib_sources adler32.c crc32.c inflate.c inffast.c inftrees.c zutil.c)
  list(TRANSFORM zlib_sources PREPEND "${aster_zlib_source}/")
  add_library(aster_png_inflate STATIC ${zlib_sources})
  target_compile_definitions(aster_png_inflate PUBLIC Z_PREFIX PRIVATE Z_SOLO)
  target_include_directories(aster_png_inflate PUBLIC "${aster_zlib_source}")

  set(png_sources png.c pngerror.c pngget.c pngmem.c pngpread.c pngread.c pngrio.c
      pngrtran.c pngrutil.c pngset.c pngtrans.c arm/arm_init.c arm/filter_neon_intrinsics.c
      arm/palette_neon_intrinsics.c intel/intel_init.c intel/filter_sse2_intrinsics.c
      powerpc/powerpc_init.c powerpc/filter_vsx_intrinsics.c mips/mips_init.c
      mips/filter_mmi_inline_assembly.c mips/filter_msa_intrinsics.c
      loongarch/loongarch_lsx_init.c loongarch/filter_lsx_intrinsics.c
      riscv/riscv_init.c riscv/filter_rvv_intrinsics.c)
  list(TRANSFORM png_sources PREPEND "${aster_libpng_source}/")
  set(png_headers "${CMAKE_CURRENT_BINARY_DIR}/png-headers")
  file(READ "${aster_libpng_source}/scripts/pnglibconf.h.prebuilt" png_config)
  string(REGEX REPLACE "#define PNG_(WRITE[A-Z0-9_]*|SIMPLIFIED_[A-Z0-9_]*|STDIO|CONSOLE_IO|SAVE_INT_32)_SUPPORTED" "" png_config "${png_config}")
  file(CONFIGURE OUTPUT "${png_headers}/pnglibconf.h" CONTENT "${png_config}" @ONLY)
  add_library(aster_png STATIC ${png_sources})
  target_include_directories(aster_png PUBLIC "${png_headers}" "${aster_libpng_source}")
  target_link_libraries(aster_png PRIVATE aster_png_inflate m)
endif()

if(ASTER_USE_EXTERNAL_JPEG)
  aster_find_external_library(aster_ext_jpeg_lib ASTER_EXTERNAL_JPEG_LIBRARY NAMES jpeg)
  set(jpeg_ext_headers "${CMAKE_CURRENT_BINARY_DIR}/jpeg-external-headers")
  file(MAKE_DIRECTORY "${jpeg_ext_headers}")
  file(CONFIGURE OUTPUT "${jpeg_ext_headers}/jconfig.h" CONTENT
"/* Aster | External libjpeg-turbo ABI configuration */
#define JPEG_LIB_VERSION ${ASTER_EXTERNAL_JPEG_LIB_VERSION}
#define LIBJPEG_TURBO_VERSION 2.1.5
#define LIBJPEG_TURBO_VERSION_NUMBER 2001005
#define C_ARITH_CODING_SUPPORTED 1
#define D_ARITH_CODING_SUPPORTED 1
#define MEM_SRCDST_SUPPORTED 1
#define BITS_IN_JSAMPLE 8
#define HAVE_STDDEF_H 1
#define HAVE_STDLIB_H 1
#define HAVE_UNSIGNED_CHAR 1
#define HAVE_UNSIGNED_SHORT 1
")
  aster_find_external_include(aster_ext_jpeg_inc ASTER_EXTERNAL_JPEG_INCLUDE_DIR
    HEADER_NAMES jpeglib.h FALLBACK "${aster_libjpeg_turbo_source}/src")
  add_library(aster_jpeg_vendor SHARED IMPORTED GLOBAL)
  set_target_properties(aster_jpeg_vendor PROPERTIES
    IMPORTED_LOCATION "${aster_ext_jpeg_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${jpeg_ext_headers};${aster_ext_jpeg_inc}")
else()
  # Upstream requires a separate CMake project. Use its native SIMD selection
  # and the same target compiler/ABI as Aster, including cross builds.
  set(jpeg_build "${CMAKE_CURRENT_BINARY_DIR}/libjpeg-turbo")
  set(jpeg_args -S "${aster_libjpeg_turbo_source}" -B "${jpeg_build}" -G "${CMAKE_GENERATOR}"
      "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}" "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
      "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}" "-DCMAKE_C_FLAGS_RELEASE=${CMAKE_C_FLAGS_RELEASE}"
      "-DCMAKE_POSITION_INDEPENDENT_CODE=ON" "-DCMAKE_BUILD_TYPE=Release"
      "-DCMAKE_PROJECT_INCLUDE=${CMAKE_CURRENT_LIST_DIR}/jpeg-allocator.cmake"
      -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF
      -DWITH_ARITH_DEC=OFF -DWITH_ARITH_ENC=OFF -DWITH_JAVA=OFF)
  foreach(v CMAKE_TOOLCHAIN_FILE CMAKE_OSX_SYSROOT CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET)
    if(${v})
      list(APPEND jpeg_args "-D${v}=${${v}}")
    endif()
  endforeach()
  if(CMAKE_CROSSCOMPILING)
    list(APPEND jpeg_args -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY)
  endif()
  if(ESP_PLATFORM)
    list(APPEND jpeg_args -DWITH_SIMD=OFF "-DASTER_JPEG_TARGET_PROCESSOR=${CONFIG_IDF_TARGET_ARCH}")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" ${jpeg_args} RESULT_VARIABLE jpeg_config_status
                  OUTPUT_VARIABLE jpeg_config_log ERROR_VARIABLE jpeg_config_err)
  if(NOT jpeg_config_status EQUAL 0)
    message(FATAL_ERROR "libjpeg-turbo configuration failed:\n${jpeg_config_log}\n${jpeg_config_err}")
  endif()
  set(jpeg_archive "${jpeg_build}/${CMAKE_STATIC_LIBRARY_PREFIX}jpeg${CMAKE_STATIC_LIBRARY_SUFFIX}")
  add_custom_target(aster_jpeg_vendor_build
    COMMAND "${CMAKE_COMMAND}" --build "${jpeg_build}" --config Release --target jpeg-static --parallel 4
    BYPRODUCTS "${jpeg_archive}" VERBATIM)
  add_library(aster_jpeg_vendor STATIC IMPORTED GLOBAL)
  set_target_properties(aster_jpeg_vendor PROPERTIES IMPORTED_LOCATION "${jpeg_archive}"
    INTERFACE_INCLUDE_DIRECTORIES "${jpeg_build};${aster_libjpeg_turbo_source}/src")
  add_dependencies(aster_jpeg_vendor aster_jpeg_vendor_build)
endif()
