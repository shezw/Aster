# Aster | A S T E R | Shared library packaging (libaster.so + libqjs.so) | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
#
# Activated when ENABLE_SHARED_ASTER=ON. Bundles Aster's modular C/C++ runtime
# libraries into libaster.so (linked dynamically against libqjs.so and any
# configured external system .so libraries) without modifying static target names.

set(aster_shared_archives
  aster
  aster_posix
)

foreach(_opt_target
  aster_bitmap
  aster_geometry
  aster_canvas
  aster_html
  aster_css
  aster_graphics
  aster_text
  aster_pbt_natv
  aster_script
  aster_view
  aster_svg_geometry
  aster_svg_document
  aster_svg_drawing
  aster_posix_net
  aster_posix_storage
  aster_emb_mock
  aster_meditation
  aster_inspector
  aster_inspector_posix
)
  if(TARGET "${_opt_target}")
    get_target_property(_t_type "${_opt_target}" TYPE)
    if(_t_type STREQUAL "STATIC_LIBRARY")
      list(APPEND aster_shared_archives "${_opt_target}")
    endif()
  endif()
endforeach()

# Static vendor support archives are linked normally (NOT --whole-archive) so
# unused internal vendor symbols are cleanly omitted.
set(aster_shared_vendor_libs)
foreach(_vendor_target
  aster_miniz
  aster_icu_bidi
  aster_icu_bidi_properties
  aster_unibreak
  aster_harfbuzz
  aster_thorvg_vendor
  aster_llhttp
  aster_png
  aster_png_inflate
  aster_expat
  webpdecoder
)
  if(TARGET "${_vendor_target}")
    get_target_property(_t_type "${_vendor_target}" TYPE)
    if(_t_type STREQUAL "STATIC_LIBRARY")
      list(APPEND aster_shared_vendor_libs "${_vendor_target}")
      if(NOT APPLE)
        target_compile_options("${_vendor_target}" PRIVATE -fvisibility=hidden)
      endif()
    endif()
  endif()
endforeach()

# Enable dead-code section GC across all shared-bundled archives on ELF targets.
# Keep -O3 on hot rendering/CSS/layout/script-binding targets, and use -Os on
# cold parser/SVG/vendor archives to cut cold flash read time without losing FPS.
set(aster_shared_size_opt_targets
  aster
  aster_posix
  aster_posix_net
  aster_posix_storage
  aster_emb_mock
  aster_html
  aster_text
  aster_svg_geometry
  aster_svg_document
  aster_svg_drawing
  aster_miniz
  aster_icu_bidi
  aster_icu_bidi_properties
  aster_unibreak
  aster_thorvg_vendor
  aster_llhttp
  aster_png
  aster_png_inflate
  aster_expat
  webpdecoder
)
if(NOT APPLE)
  foreach(_arch IN LISTS aster_shared_archives)
    target_compile_options("${_arch}" PRIVATE -ffunction-sections -fdata-sections)
  endforeach()
  foreach(_vendor IN LISTS aster_shared_vendor_libs)
    target_compile_options("${_vendor}" PRIVATE -ffunction-sections -fdata-sections)
  endforeach()
  foreach(_sz_target IN LISTS aster_shared_size_opt_targets)
    if(TARGET "${_sz_target}")
      get_target_property(_sz_type "${_sz_target}" TYPE)
      if(_sz_type STREQUAL "STATIC_LIBRARY")
        target_compile_options("${_sz_target}" PRIVATE $<$<CONFIG:Release>:-Os>)
      endif()
    endif()
  endforeach()
endif()

# Generate a tiny anchor translation unit so CMake drives the C++ linker cleanly
set(aster_shared_anchor "${CMAKE_CURRENT_BINARY_DIR}/aster_shared_anchor.cpp")
file(CONFIGURE OUTPUT "${aster_shared_anchor}" CONTENT
  "/* Aster | A S T E R | shared runtime anchor */\nextern \"C\" int aster_shared_abi_anchor(void) { return 1; }\n")

add_library(aster_shared SHARED "${aster_shared_anchor}")
set_target_properties(aster_shared PROPERTIES
  OUTPUT_NAME "aster"
  BUILD_WITH_INSTALL_RPATH ON
  INSTALL_RPATH "$ORIGIN"
)

target_include_directories(aster_shared PUBLIC
  "${aster_root}/include"
  "${aster_root}/platform/posix"
)

# Force-export all public Aster runtime symbols (aster_*) while hiding internal
# implementation and vendored symbols to shrink .dynsym/.dynstr/.rel.plt and
# allow --gc-sections to discard unreferenced internal functions/tables.
if(APPLE)
  foreach(_arch IN LISTS aster_shared_archives)
    target_link_libraries(aster_shared PRIVATE "-Wl,-force_load" "$<TARGET_FILE:${_arch}>" "${_arch}")
  endforeach()
  target_link_libraries(aster_shared PRIVATE ${aster_shared_vendor_libs})
else()
  set(aster_shared_version_script "${CMAKE_CURRENT_BINARY_DIR}/aster_shared.map")
  file(CONFIGURE OUTPUT "${aster_shared_version_script}" CONTENT
    "{\n  global:\n    aster_*;\n  local:\n    *;\n};\n")
  set_property(TARGET aster_shared APPEND PROPERTY LINK_DEPENDS "${aster_shared_version_script}")
  target_link_libraries(aster_shared PRIVATE
    "-Wl,--whole-archive"
    ${aster_shared_archives}
    "-Wl,--no-whole-archive"
    ${aster_shared_vendor_libs}
  )
  target_link_options(aster_shared PRIVATE
    "-Wl,--gc-sections"
    "-Wl,-Bsymbolic-functions"
    "-Wl,--version-script=${aster_shared_version_script}")
endif()

# Dynamic dependencies (libqjs.so + external/vendored libs)
if(TARGET aster_quickjs)
  target_link_libraries(aster_shared PUBLIC aster_quickjs)
endif()
if(TARGET aster_cairo_vendor)
  target_link_libraries(aster_shared PRIVATE aster_cairo_vendor)
endif()
if(TARGET aster_pixman_vendor)
  target_link_libraries(aster_shared PRIVATE aster_pixman_vendor)
endif()
if(TARGET freetype)
  target_link_libraries(aster_shared PRIVATE freetype)
endif()
if(TARGET aster_png)
  target_link_libraries(aster_shared PRIVATE aster_png)
endif()
if(TARGET aster_jpeg_vendor)
  target_link_libraries(aster_shared PRIVATE aster_jpeg_vendor)
endif()
if(TARGET aster_expat)
  target_link_libraries(aster_shared PRIVATE aster_expat)
endif()
if(TARGET aster_zlib_external)
  target_link_libraries(aster_shared PRIVATE aster_zlib_external)
endif()
if(ASTER_EXTERNAL_LIB_DIR AND EXISTS "${ASTER_EXTERNAL_LIB_DIR}" AND NOT APPLE)
  target_link_options(aster_shared INTERFACE
    "LINKER:-rpath-link,${ASTER_EXTERNAL_LIB_DIR}"
    "LINKER:--allow-shlib-undefined")
endif()
target_link_libraries(aster_shared PRIVATE m)
