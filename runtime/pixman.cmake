# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Scalar Pixman for a target that does not build Cairo. Use the same pinned
# sources, allocator and implementation chain as the Cairo subproject.
set(aster_pixman_dir "${CMAKE_BINARY_DIR}/deps/pixman-aster")
set(aster_pixman_config "${CMAKE_CURRENT_BINARY_DIR}/pixman-config")
file(MAKE_DIRECTORY "${aster_pixman_config}")
set(PIXMAN_VERSION_MAJOR 0)
set(PIXMAN_VERSION_MINOR 46)
set(PIXMAN_VERSION_MICRO 4)
configure_file("${aster_pixman_dir}/pixman-version.h.in" "${aster_pixman_config}/pixman-version.h" @ONLY)
file(CONFIGURE OUTPUT "${aster_pixman_config}/pixman-config.h" CONTENT [=[
#pragma once
#define TLS _Thread_local
#define SIZEOF_LONG __SIZEOF_LONG__
#define PACKAGE "pixman"
#define HAVE_BUILTIN_CLZ 1
#define TOOLCHAIN_SUPPORTS_ATTRIBUTE_CONSTRUCTOR 1
]=])
# Match the mandatory scalar source list in upstream pixman/meson.build.
set(aster_pixman_sources pixman.c pixman-access.c pixman-access-accessors.c pixman-arm.c
  pixman-bits-image.c pixman-combine32.c pixman-combine-float.c pixman-conical-gradient.c
  pixman-edge.c pixman-edge-accessors.c pixman-fast-path.c pixman-filter.c pixman-glyph.c
  pixman-general.c pixman-gradient-walker.c pixman-image.c pixman-implementation.c
  pixman-linear-gradient.c pixman-matrix.c pixman-mips.c pixman-noop.c pixman-ppc.c
  pixman-radial-gradient.c pixman-region16.c pixman-region32.c pixman-region64f.c
  pixman-riscv.c pixman-solid-fill.c pixman-timer.c pixman-trap.c pixman-utils.c pixman-x86.c)
list(TRANSFORM aster_pixman_sources PREPEND "${aster_pixman_dir}/")
add_library(aster_pixman_vendor STATIC ${aster_pixman_sources})
target_include_directories(aster_pixman_vendor SYSTEM PUBLIC "${aster_pixman_config}" "${aster_pixman_dir}")
target_include_directories(aster_pixman_vendor PRIVATE "${aster_root}/include" "${aster_gfx}")
target_compile_definitions(aster_pixman_vendor PRIVATE HAVE_CONFIG_H)
if(aster_xtensa_rows)
  target_compile_definitions(aster_pixman_vendor PRIVATE ASTER_XTENSA_ROWS=1)
endif()
target_compile_options(aster_pixman_vendor PRIVATE -O3 -fno-strict-aliasing -ffunction-sections -fdata-sections
  -include "${aster_gfx}/allocator_redirect.h")
if(ESP_PLATFORM)
  target_compile_options(aster_pixman_vendor PRIVATE -Wno-unused-local-typedefs)
endif()
