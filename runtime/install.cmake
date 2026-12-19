# Aster | A S T E R | Standard CMake install() & find_package(Aster) Packaging | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# --- In-tree Aster::* aliases (identical names to find_package(Aster)) ---
if(NOT TARGET Aster::core)
  add_library(Aster::core ALIAS aster)
endif()
if(TARGET aster_posix AND NOT TARGET Aster::posix)
  add_library(Aster::posix ALIAS aster_posix)
endif()
if(TARGET aster_html AND NOT TARGET Aster::html)
  add_library(Aster::html ALIAS aster_html)
endif()
if(TARGET aster_css AND NOT TARGET Aster::css)
  add_library(Aster::css ALIAS aster_css)
endif()
if(TARGET aster_script AND NOT TARGET Aster::script)
  add_library(Aster::script ALIAS aster_script)
endif()
if(TARGET aster_graphics AND NOT TARGET Aster::graphics)
  add_library(Aster::graphics ALIAS aster_graphics)
endif()
if(TARGET aster_text AND NOT TARGET Aster::text)
  add_library(Aster::text ALIAS aster_text)
endif()
if(TARGET aster_view AND NOT TARGET Aster::view)
  add_library(Aster::view ALIAS aster_view)
endif()
if(TARGET aster_posix_net AND NOT TARGET Aster::posix_net)
  add_library(Aster::posix_net ALIAS aster_posix_net)
endif()
if(TARGET aster_posix_storage AND NOT TARGET Aster::posix_storage)
  add_library(Aster::posix_storage ALIAS aster_posix_storage)
endif()
if(TARGET aster_emb_mock AND NOT TARGET Aster::emb_mock)
  add_library(Aster::emb_mock ALIAS aster_emb_mock)
endif()

if(NOT TARGET Aster::runtime)
  if(ENABLE_SHARED_ASTER AND TARGET aster_shared)
    add_library(Aster::runtime ALIAS aster_shared)
  else()
    add_library(aster_runtime_umbrella INTERFACE)
    target_link_libraries(aster_runtime_umbrella INTERFACE aster_posix)
    if(TARGET aster_view)
      target_link_libraries(aster_runtime_umbrella INTERFACE aster_view aster_script)
    elseif(TARGET aster_script)
      target_link_libraries(aster_runtime_umbrella INTERFACE aster_script)
    elseif(TARGET aster_text)
      target_link_libraries(aster_runtime_umbrella INTERFACE aster_text)
    endif()
    if(TARGET aster_posix_net)
      target_link_libraries(aster_runtime_umbrella INTERFACE aster_posix_net)
    endif()
    if(TARGET aster_posix_storage)
      target_link_libraries(aster_runtime_umbrella INTERFACE aster_posix_storage)
    endif()
    add_library(Aster::runtime ALIAS aster_runtime_umbrella)
  endif()
endif()

if(NOT ASTER_ENABLE_INSTALL)
  return()
endif()

set(_aster_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/Aster")
set(_aster_deps_dir "${CMAKE_INSTALL_LIBDIR}/aster-deps")

# --- 1. Public & POSIX platform headers ---
install(DIRECTORY "${aster_root}/include/aster"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
  FILES_MATCHING PATTERN "*.h"
)
if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/emb-generated/aster/emb_config.h")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/emb-generated/aster/emb_config.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aster"
  )
endif()
install(FILES "${aster_root}/platform/posix/posix.h"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aster/posix"
)
if(NET_ENABLE AND EXISTS "${aster_root}/platform/posix/net.h")
  install(FILES "${aster_root}/platform/posix/net.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aster/posix"
  )
endif()
if(TARGET aster_posix_storage AND EXISTS "${aster_root}/platform/posix/storage.h")
  install(FILES "${aster_root}/platform/posix/storage.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aster/posix"
  )
endif()

# --- 2. Optional host CLI tools (installed when built) ---
foreach(_tool aster-compile-css aster-compile-pbt aster-compile-font)
  if(TARGET "${_tool}")
    install(TARGETS "${_tool}" RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" OPTIONAL)
  endif()
endforeach()

# --- 3. Public compile definitions propagated to consumers ---
set(_aster_pub_defs
  "MCU_OPTIMIZE=$<BOOL:${MCU_OPTIMIZE}>"
  "ASTER_DESKTOP_ENABLE=$<BOOL:${ASTER_DESKTOP_ENABLE}>"
  "ASTER_PBT_JIT_ENABLE=$<BOOL:${ASTER_PBT_JIT_ENABLE}>"
  "NET_ENABLE=$<BOOL:${NET_ENABLE}>"
  "HTTP_ENABLE=$<BOOL:${HTTP_ENABLE}>"
  "WEBSOCKET_ENABLE=$<BOOL:${WEBSOCKET_ENABLE}>"
  "TLS_ENABLE=$<BOOL:${TLS_ENABLE}>"
  "EMB_ENABLE=$<BOOL:${EMB_ENABLE}>"
  "BACKDROP_FILTER_ENABLE=$<BOOL:${BACKDROP_FILTER_ENABLE}>"
  "SVG_ENABLE=$<AND:$<BOOL:${SVG_ENABLE}>,$<BOOL:${ASTER_BUILD_GRAPHICS}>>"
  "ENABLE_IFRAME=$<BOOL:${ENABLE_IFRAME}>"
  "ASTER_AUDIO_SOLUTION=${ASTER_AUDIO_SOLUTION_LEVEL}"
  "ASTER_VIDEO_SOLUTION=${ASTER_VIDEO_SOLUTION_LEVEL}"
)
if(ASTER_BUILD_DOCUMENT)
  list(APPEND _aster_pub_defs "XML_ENABLE=$<BOOL:${XML_ENABLE}>")
  if(ASTER_INDEXED_DB)
    list(APPEND _aster_pub_defs "ASTER_INDEXED_DB=1")
  endif()
endif()
string(JOIN ";" _aster_pub_defs_str ${_aster_pub_defs})

# --- 4. Libraries & relocatable AsterTargets.cmake ---
string(CONCAT _aster_targets_content
"# Aster | A S T E R | Generated relocatable CMake imported targets\n"
"if(TARGET Aster::core)\n"
"  return()\n"
"endif()\n"
"get_filename_component(_ASTER_IMPORT_PREFIX \"\${CMAKE_CURRENT_LIST_FILE}\" PATH)\n"
"get_filename_component(_ASTER_IMPORT_PREFIX \"\${_ASTER_IMPORT_PREFIX}\" PATH)\n"
"get_filename_component(_ASTER_IMPORT_PREFIX \"\${_ASTER_IMPORT_PREFIX}\" PATH)\n"
"get_filename_component(_ASTER_IMPORT_PREFIX \"\${_ASTER_IMPORT_PREFIX}\" PATH)\n"
"if(_ASTER_IMPORT_PREFIX STREQUAL \"/\")\n"
"  set(_ASTER_IMPORT_PREFIX \"\")\n"
"endif()\n"
"set(_ASTER_INC \"\${_ASTER_IMPORT_PREFIX}/${CMAKE_INSTALL_INCLUDEDIR}\")\n"
"set(_ASTER_POSIX_INC \"\${_ASTER_IMPORT_PREFIX}/${CMAKE_INSTALL_INCLUDEDIR}/aster/posix\")\n"
"set(_ASTER_LIB \"\${_ASTER_IMPORT_PREFIX}/${CMAKE_INSTALL_LIBDIR}\")\n"
"set(_ASTER_DEPS \"\${_ASTER_IMPORT_PREFIX}/${_aster_deps_dir}\")\n\n"
)

set(_aster_pkg_need_threads OFF)
set(_aster_pkg_need_sqlite OFF)
set(_aster_pkg_need_icu OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(_aster_pkg_need_threads ON)
endif()
if((NET_ENABLE AND HTTP_ENABLE AND ASTER_POSIX_HTTP_CACHE) OR TARGET aster_posix_storage)
  set(_aster_pkg_need_sqlite ON)
endif()
if(ASTER_SYSTEM_INTL)
  set(_aster_pkg_need_icu ON)
endif()

if(ENABLE_SHARED_ASTER AND TARGET aster_shared)
  install(TARGETS aster_shared LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  if(TARGET aster_quickjs)
    install(TARGETS aster_quickjs LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    string(APPEND _aster_targets_content
      "add_library(Aster::quickjs SHARED IMPORTED)\n"
      "set_target_properties(Aster::quickjs PROPERTIES\n"
      "  IMPORTED_LOCATION \"\${_ASTER_LIB}/$<TARGET_FILE_NAME:aster_quickjs>\"\n"
      ")\n\n"
    )
  endif()
  set(_shared_links "")
  if(TARGET aster_quickjs)
    list(APPEND _shared_links "Aster::quickjs")
  endif()
  if(_aster_pkg_need_threads)
    list(APPEND _shared_links "Threads::Threads")
  endif()
  list(APPEND _shared_links "m")
  string(JOIN ";" _shared_links_str ${_shared_links})
  string(APPEND _aster_targets_content
    "add_library(Aster::runtime SHARED IMPORTED)\n"
    "set_target_properties(Aster::runtime PROPERTIES\n"
    "  IMPORTED_LOCATION \"\${_ASTER_LIB}/$<TARGET_FILE_NAME:aster_shared>\"\n"
    "  INTERFACE_INCLUDE_DIRECTORIES \"\${_ASTER_INC};\${_ASTER_POSIX_INC}\"\n"
    "  INTERFACE_COMPILE_DEFINITIONS \"${_aster_pub_defs_str}\"\n"
    "  INTERFACE_LINK_LIBRARIES \"${_shared_links_str}\"\n"
    ")\n\n"
  )
  foreach(_alias core posix html css script graphics text view posix_net posix_storage emb_mock)
    string(APPEND _aster_targets_content
      "add_library(Aster::${_alias} INTERFACE IMPORTED)\n"
      "set_target_properties(Aster::${_alias} PROPERTIES INTERFACE_LINK_LIBRARIES \"Aster::runtime\")\n"
    )
  endforeach()
else()
  # Helper: install a built static target to dst_dir and emit an IMPORTED target.
  set(_aster_static_core_targets
    aster
    aster_posix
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
  )
  set(_aster_static_vendor_targets
    aster_miniz
    aster_brotli
    aster_dtoa
    aster_unicode
    aster_quickjs
    aster_icu_bidi
    aster_icu_bidi_properties
    aster_unibreak
    aster_harfbuzz
    aster_thorvg_vendor
    aster_llhttp
    aster_png
    aster_png_inflate
    aster_expat
    freetype
    webpdecoder
    webpdecode
    webpdspdecode
    webputilsdecode
    aster_tls_mbedtls
    aster_tls_x509
    aster_tls_tfpsacrypto
    aster_tls_builtin
  )

  # Install Aster's own static archives into lib/
  foreach(_t IN LISTS _aster_static_core_targets)
    if(TARGET "${_t}")
      get_target_property(_ttype "${_t}" TYPE)
      if(_ttype STREQUAL "STATIC_LIBRARY")
        if(_t STREQUAL "aster_emb_mock")
          install(TARGETS "${_t}" ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" OPTIONAL)
        else()
          install(TARGETS "${_t}" ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
        endif()
      endif()
    endif()
  endforeach()

  # Install vendored static archives (both normal CMake STATIC targets and IMPORTED STATIC archives) into lib/aster-deps/
  set(_aster_installed_vendors "")
  foreach(_vt IN LISTS _aster_static_vendor_targets)
    if(TARGET "${_vt}")
      get_target_property(_vtype "${_vt}" TYPE)
      get_target_property(_vimp "${_vt}" IMPORTED)
      if(_vtype STREQUAL "STATIC_LIBRARY" AND NOT _vimp)
        install(FILES "$<TARGET_FILE:${_vt}>" DESTINATION "${_aster_deps_dir}")
        list(APPEND _aster_installed_vendors "${_vt}")
        string(APPEND _aster_targets_content
          "add_library(Aster::_vendor_${_vt} STATIC IMPORTED)\n"
          "set_target_properties(Aster::_vendor_${_vt} PROPERTIES\n"
          "  IMPORTED_LOCATION \"\${_ASTER_DEPS}/$<TARGET_FILE_NAME:${_vt}>\"\n"
          ")\n"
        )
      elseif(_vimp AND _vtype STREQUAL "SHARED_LIBRARY")
        get_target_property(_vloc "${_vt}" IMPORTED_LOCATION)
        if(_vloc)
          list(APPEND _aster_installed_vendors "${_vt}")
          string(APPEND _aster_targets_content
            "add_library(Aster::_vendor_${_vt} SHARED IMPORTED)\n"
            "set_target_properties(Aster::_vendor_${_vt} PROPERTIES IMPORTED_LOCATION \"${_vloc}\")\n"
          )
        endif()
      endif()
    endif()
  endforeach()

  # Handle IMPORTED STATIC or built STATIC vendor libs (Cairo, Pixman, JPEG)
  foreach(_imp_t aster_cairo_vendor aster_pixman_vendor aster_jpeg_vendor)
    if(TARGET "${_imp_t}")
      get_target_property(_itype "${_imp_t}" TYPE)
      get_target_property(_is_imp "${_imp_t}" IMPORTED)
      if(_itype STREQUAL "STATIC_LIBRARY")
        if(_is_imp)
          get_target_property(_iloc "${_imp_t}" IMPORTED_LOCATION)
          get_filename_component(_iname "${_iloc}" NAME)
          install(FILES "${_iloc}" DESTINATION "${_aster_deps_dir}")
          string(APPEND _aster_targets_content
            "add_library(Aster::_vendor_${_imp_t} STATIC IMPORTED)\n"
            "set_target_properties(Aster::_vendor_${_imp_t} PROPERTIES\n"
            "  IMPORTED_LOCATION \"\${_ASTER_DEPS}/${_iname}\"\n"
            ")\n"
          )
        else()
          install(FILES "$<TARGET_FILE:${_imp_t}>" DESTINATION "${_aster_deps_dir}")
          string(APPEND _aster_targets_content
            "add_library(Aster::_vendor_${_imp_t} STATIC IMPORTED)\n"
            "set_target_properties(Aster::_vendor_${_imp_t} PROPERTIES\n"
            "  IMPORTED_LOCATION \"\${_ASTER_DEPS}/$<TARGET_FILE_NAME:${_imp_t}>\"\n"
            ")\n"
          )
        endif()
        list(APPEND _aster_installed_vendors "${_imp_t}")
      elseif(_is_imp AND _itype STREQUAL "SHARED_LIBRARY")
        get_target_property(_iloc "${_imp_t}" IMPORTED_LOCATION)
        if(_iloc)
          list(APPEND _aster_installed_vendors "${_imp_t}")
          string(APPEND _aster_targets_content
            "add_library(Aster::_vendor_${_imp_t} SHARED IMPORTED)\n"
            "set_target_properties(Aster::_vendor_${_imp_t} PROPERTIES IMPORTED_LOCATION \"${_iloc}\")\n"
          )
        endif()
      endif()
    endif()
  endforeach()

  if(TARGET aster_zlib_external)
    get_target_property(_zloc aster_zlib_external IMPORTED_LOCATION)
    if(_zloc)
      list(APPEND _aster_installed_vendors aster_zlib_external)
      string(APPEND _aster_targets_content
        "add_library(Aster::_vendor_aster_zlib_external SHARED IMPORTED)\n"
        "set_target_properties(Aster::_vendor_aster_zlib_external PROPERTIES IMPORTED_LOCATION \"${_zloc}\")\n"
      )
    endif()
  endif()

  # Set transitive links among vendored static archives so single-pass linkers (GNU ld)
  # resolve all internal vendor-to-vendor and vendor-to-core allocator symbols cleanly.
  if(TARGET aster_png AND TARGET aster_png_inflate AND NOT ASTER_USE_EXTERNAL_PNG)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_png PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_png_inflate;m\")\n")
  endif()
  if(TARGET aster_unicode AND TARGET aster_dtoa)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_unicode PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_dtoa;m\")\n")
  endif()
  if(TARGET aster_harfbuzz AND TARGET freetype)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_harfbuzz PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_freetype\")\n")
  endif()
  if(webpdecoder IN_LIST _aster_installed_vendors AND webpdecode IN_LIST _aster_installed_vendors AND webpdspdecode IN_LIST _aster_installed_vendors AND webputilsdecode IN_LIST _aster_installed_vendors)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_webpdecoder PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_webpdecode;Aster::_vendor_webpdspdecode;Aster::_vendor_webputilsdecode;m\")\n")
  endif()
  if(TARGET aster_tls_mbedtls AND TARGET aster_tls_x509 AND TARGET aster_tls_tfpsacrypto AND TARGET aster_tls_builtin)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_tls_mbedtls PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_tls_x509;Aster::_vendor_aster_tls_tfpsacrypto;Aster::_vendor_aster_tls_builtin\")\n")
  endif()
  if(TARGET aster_cairo_vendor AND TARGET aster_pixman_vendor)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_cairo_vendor PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_pixman_vendor;m\")\n")
  endif()
  string(APPEND _aster_targets_content "\n")

  # Macro to emit each public Aster::* static imported target with clean transitive deps.
  macro(_aster_emit_static exported_name cmake_target inc_list link_list extra_defs link_lang)
    if(TARGET "${cmake_target}")
      set(_t_links "")
      foreach(_dep IN LISTS ${link_list})
        if(_dep MATCHES "^Aster::" OR _dep STREQUAL "m" OR _dep STREQUAL "Threads::Threads" OR _dep STREQUAL "SQLite::SQLite3" OR _dep STREQUAL "ICU::uc" OR _dep STREQUAL "ICU::i18n" OR _dep MATCHES "^-")
          list(APPEND _t_links "${_dep}")
        elseif(_dep IN_LIST _aster_installed_vendors)
          list(APPEND _t_links "Aster::_vendor_${_dep}")
        endif()
      endforeach()
      string(JOIN ";" _t_links_str ${_t_links})
      string(JOIN ";" _t_inc_str ${${inc_list}})
      string(APPEND _aster_targets_content
        "add_library(Aster::${exported_name} STATIC IMPORTED)\n"
        "set_target_properties(Aster::${exported_name} PROPERTIES\n"
        "  IMPORTED_LOCATION \"\${_ASTER_LIB}/$<TARGET_FILE_NAME:${cmake_target}>\"\n"
        "  INTERFACE_INCLUDE_DIRECTORIES \"${_t_inc_str}\"\n"
        "  IMPORTED_LINK_INTERFACE_LANGUAGES \"${link_lang}\"\n"
      )
      if(NOT "${extra_defs}" STREQUAL "")
        string(APPEND _aster_targets_content
          "  INTERFACE_COMPILE_DEFINITIONS \"${extra_defs}\"\n"
        )
      endif()
      if(NOT "${_t_links_str}" STREQUAL "")
        string(APPEND _aster_targets_content
          "  INTERFACE_LINK_LIBRARIES \"${_t_links_str}\"\n"
        )
      endif()
      string(APPEND _aster_targets_content ")\n\n")
    endif()
  endmacro()

  set(_inc_core "\${_ASTER_INC}")
  set(_inc_posix "\${_ASTER_INC}" "\${_ASTER_POSIX_INC}")

  set(_links_core aster_miniz)
  if(NET_ENABLE)
    list(APPEND _links_core aster_llhttp)
    if(HTTP_ENABLE AND ASTER_HTTP_BROTLI)
      list(APPEND _links_core aster_brotli)
    endif()
    if(TLS_ENABLE)
      list(APPEND _links_core aster_tls_mbedtls aster_tls_x509 aster_tls_tfpsacrypto aster_tls_builtin)
    endif()
  endif()
  _aster_emit_static(core aster _inc_core _links_core "${_aster_pub_defs_str}" "C")

  if(TARGET aster_quickjs)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_quickjs PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::core;Aster::_vendor_aster_dtoa;Aster::_vendor_aster_unicode;m\")\n")
  endif()
  if(TARGET aster_brotli)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_brotli PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::core\")\n")
  endif()
  if(TARGET freetype AND NOT ASTER_USE_EXTERNAL_FREETYPE)
    if(WOFF2_ENABLE AND TARGET aster_brotli)
      string(APPEND _aster_targets_content
        "set_property(TARGET Aster::_vendor_freetype PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_brotli;Aster::core;m\")\n")
    else()
      string(APPEND _aster_targets_content
        "set_property(TARGET Aster::_vendor_freetype PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::core;m\")\n")
    endif()
  endif()
  if(TARGET aster_icu_bidi_properties)
    if(APPLE)
      string(APPEND _aster_targets_content
        "set_property(TARGET Aster::_vendor_aster_icu_bidi_properties PROPERTY INTERFACE_LINK_OPTIONS \"-Wl,-dead_strip\")\n")
    else()
      string(APPEND _aster_targets_content
        "set_property(TARGET Aster::_vendor_aster_icu_bidi_properties PROPERTY INTERFACE_LINK_OPTIONS \"-Wl,--gc-sections\")\n")
    endif()
  endif()
  if(TARGET aster_icu_bidi)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_icu_bidi PROPERTY IMPORTED_LINK_INTERFACE_LANGUAGES \"CXX\")\n"
      "set_property(TARGET Aster::_vendor_aster_icu_bidi PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::_vendor_aster_icu_bidi_properties;Aster::core\")\n")
  endif()
  if(TARGET aster_thorvg_vendor)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_thorvg_vendor PROPERTY IMPORTED_LINK_INTERFACE_LANGUAGES \"CXX\")\n"
      "set_property(TARGET Aster::_vendor_aster_thorvg_vendor PROPERTY INTERFACE_LINK_LIBRARIES \"Aster::core;m\")\n")
  endif()
  if(TARGET aster_harfbuzz)
    string(APPEND _aster_targets_content
      "set_property(TARGET Aster::_vendor_aster_harfbuzz PROPERTY IMPORTED_LINK_INTERFACE_LANGUAGES \"CXX\")\n")
  endif()

  set(_links_posix Aster::core)
  if(_aster_pkg_need_threads)
    list(APPEND _links_posix Threads::Threads)
  endif()
  _aster_emit_static(posix aster_posix _inc_posix _links_posix "" "C")

  if(TARGET aster_posix_net)
    set(_links_pnet Aster::posix aster_llhttp)
    if(HTTP_ENABLE AND ASTER_POSIX_HTTP_CACHE)
      list(APPEND _links_pnet SQLite::SQLite3)
    endif()
    _aster_emit_static(posix_net aster_posix_net _inc_posix _links_pnet "" "C")
  endif()

  if(TARGET aster_posix_storage)
    set(_links_pstore Aster::posix SQLite::SQLite3)
    set(_pstore_defs "ASTER_DESKTOP_STORAGE=1")
    if(ASTER_INDEXED_DB)
      set(_pstore_defs "ASTER_DESKTOP_STORAGE=1;ASTER_INDEXED_DB=1")
    endif()
    _aster_emit_static(posix_storage aster_posix_storage _inc_posix _links_pstore "${_pstore_defs}" "C")
  endif()

  if(TARGET aster_emb_mock)
    set(_links_emb Aster::core m)
    _aster_emit_static(emb_mock aster_emb_mock _inc_core _links_emb "" "C")
  endif()

  if(TARGET aster_bitmap)
    set(_links_bitmap Aster::core aster_png aster_png_inflate aster_zlib_external aster_jpeg_vendor webpdecoder webpdecode webpdspdecode webputilsdecode m)
    _aster_emit_static(_bitmap aster_bitmap _inc_core _links_bitmap "" "CXX")
  endif()

  if(TARGET aster_geometry)
    set(_links_geom Aster::core m)
    _aster_emit_static(_geometry aster_geometry _inc_core _links_geom "" "CXX")
  endif()

  if(TARGET aster_canvas)
    set(_links_canvas Aster::core Aster::_bitmap Aster::_geometry m)
    _aster_emit_static(_canvas aster_canvas _inc_core _links_canvas "" "C")
  endif()

  if(TARGET aster_svg_geometry)
    set(_links_svgg Aster::core Aster::_geometry m)
    _aster_emit_static(_svg_geometry aster_svg_geometry _inc_core _links_svgg "" "CXX")
  endif()

  if(TARGET aster_html)
    set(_links_html Aster::core Aster::_bitmap Aster::_canvas aster_dtoa aster_unicode aster_icu_bidi_properties aster_expat m)
    _aster_emit_static(html aster_html _inc_core _links_html "" "C")
  endif()

  if(TARGET aster_css)
    set(_links_css Aster::html Aster::_geometry m)
    if(TARGET aster_svg_geometry)
      list(APPEND _links_css Aster::_svg_geometry)
    endif()
    _aster_emit_static(css aster_css _inc_core _links_css "" "CXX")
  endif()

  if(TARGET aster_svg_document)
    set(_links_svgd Aster::css Aster::_svg_geometry)
    _aster_emit_static(_svg_document aster_svg_document _inc_core _links_svgd "" "C")
  endif()

  if(TARGET aster_pbt_natv)
    set(_links_pbt Aster::core aster_quickjs aster_dtoa aster_unicode m)
    _aster_emit_static(_pbt_natv aster_pbt_natv _inc_core _links_pbt "" "C")
  endif()

  if(TARGET aster_script)
    set(_links_script Aster::html Aster::css Aster::_pbt_natv aster_quickjs aster_dtoa aster_unicode m)
    if(TARGET aster_svg_document)
      list(APPEND _links_script Aster::_svg_document)
    endif()
    if(ASTER_SYSTEM_INTL)
      list(APPEND _links_script ICU::uc ICU::i18n)
    endif()
    _aster_emit_static(script aster_script _inc_core _links_script "" "C")
  endif()

  if(TARGET aster_graphics)
    set(_links_gfx Aster::_bitmap Aster::_geometry aster_cairo_vendor aster_pixman_vendor aster_thorvg_vendor freetype m)
    if(TARGET aster_svg_geometry)
      list(APPEND _links_gfx Aster::_svg_geometry)
    endif()
    _aster_emit_static(graphics aster_graphics _inc_core _links_gfx "" "CXX")
  endif()

  if(TARGET aster_text)
    set(_links_text Aster::graphics freetype aster_harfbuzz aster_icu_bidi aster_unibreak m)
    _aster_emit_static(text aster_text _inc_core _links_text "" "CXX")
  endif()

  if(TARGET aster_svg_drawing)
    set(_links_svgdr Aster::_svg_document Aster::graphics)
    _aster_emit_static(_svg_drawing aster_svg_drawing _inc_core _links_svgdr "" "C")
  endif()

  if(TARGET aster_view)
    set(_links_view Aster::css Aster::text aster_quickjs aster_dtoa aster_unicode m)
    if(TARGET aster_svg_drawing)
      list(APPEND _links_view Aster::_svg_drawing Aster::_svg_geometry)
    endif()
    _aster_emit_static(view aster_view _inc_core _links_view "" "CXX")
  endif()

  # Convenience umbrella target Aster::runtime
  set(_umbrella_links Aster::posix)
  if(TARGET aster_view)
    list(APPEND _umbrella_links Aster::view Aster::script)
  elseif(TARGET aster_script)
    list(APPEND _umbrella_links Aster::script)
  elseif(TARGET aster_text)
    list(APPEND _umbrella_links Aster::text)
  endif()
  if(TARGET aster_posix_net)
    list(APPEND _umbrella_links Aster::posix_net)
  endif()
  if(TARGET aster_posix_storage)
    list(APPEND _umbrella_links Aster::posix_storage)
  endif()
  string(JOIN ";" _umbrella_links_str ${_umbrella_links})
  string(APPEND _aster_targets_content
    "add_library(Aster::runtime INTERFACE IMPORTED)\n"
    "set_target_properties(Aster::runtime PROPERTIES\n"
    "  INTERFACE_INCLUDE_DIRECTORIES \"\${_ASTER_INC};\${_ASTER_POSIX_INC}\"\n"
    "  INTERFACE_LINK_LIBRARIES \"${_umbrella_links_str}\"\n"
    ")\n"
  )
endif()

# Emit AsterTargets.cmake using file(GENERATE) so $<TARGET_FILE_NAME:...> resolves cleanly.
set(_aster_targets_file "${CMAKE_CURRENT_BINARY_DIR}/cmake/AsterTargets.cmake")
file(GENERATE OUTPUT "${_aster_targets_file}" CONTENT "${_aster_targets_content}")

# Feature flags for AsterConfig.cmake
set(ASTER_PKG_SHARED "$<IF:$<BOOL:${ENABLE_SHARED_ASTER}>,TRUE,FALSE>")
if(ENABLE_SHARED_ASTER)
  set(ASTER_PKG_SHARED TRUE)
else()
  set(ASTER_PKG_SHARED FALSE)
endif()
macro(_aster_bool_var out cond)
  if(${cond})
    set(${out} TRUE)
  else()
    set(${out} FALSE)
  endif()
endmacro()
_aster_bool_var(ASTER_PKG_CAIRO        ASTER_BACKEND_CAIRO)
_aster_bool_var(ASTER_PKG_THORVG       ASTER_BACKEND_THORVG)
_aster_bool_var(ASTER_PKG_SVG          SVG_ENABLE)
_aster_bool_var(ASTER_PKG_XML          XML_ENABLE)
_aster_bool_var(ASTER_PKG_NET          NET_ENABLE)
_aster_bool_var(ASTER_PKG_HTTP         HTTP_ENABLE)
_aster_bool_var(ASTER_PKG_WEBSOCKET    WEBSOCKET_ENABLE)
_aster_bool_var(ASTER_PKG_TLS          TLS_ENABLE)
_aster_bool_var(ASTER_PKG_EMB          EMB_ENABLE)
_aster_bool_var(ASTER_PKG_DOCUMENT     ASTER_BUILD_DOCUMENT)
_aster_bool_var(ASTER_PKG_GRAPHICS     ASTER_BUILD_GRAPHICS)
if(TARGET aster_view)
  set(ASTER_PKG_VIEW TRUE)
else()
  set(ASTER_PKG_VIEW FALSE)
endif()
if(TARGET aster_posix_storage)
  set(ASTER_PKG_STORAGE TRUE)
else()
  set(ASTER_PKG_STORAGE FALSE)
endif()
_aster_bool_var(ASTER_PKG_MCU_OPTIMIZE MCU_OPTIMIZE)
_aster_bool_var(ASTER_PKG_DESKTOP_ENABLE ASTER_DESKTOP_ENABLE)
_aster_bool_var(ASTER_PKG_IFRAME       ENABLE_IFRAME)
_aster_bool_var(ASTER_PKG_GPU          ASTER_BACKEND_GPU)
_aster_bool_var(ASTER_PKG_PBT_JIT      ASTER_PBT_JIT_ENABLE)
_aster_bool_var(ASTER_PKG_NEED_THREADS _aster_pkg_need_threads)
_aster_bool_var(ASTER_PKG_NEED_SQLITE  _aster_pkg_need_sqlite)
_aster_bool_var(ASTER_PKG_NEED_ICU     _aster_pkg_need_icu)

configure_package_config_file(
  "${aster_root}/cmake/AsterConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/cmake/AsterConfig.cmake"
  INSTALL_DESTINATION "${_aster_cmake_dir}"
)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/cmake/AsterConfigVersion.cmake"
  VERSION "${ASTER_RUNTIME_VERSION}"
  COMPATIBILITY SameMajorVersion
)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/cmake/AsterConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/cmake/AsterConfigVersion.cmake"
  "${_aster_targets_file}"
  DESTINATION "${_aster_cmake_dir}"
)
