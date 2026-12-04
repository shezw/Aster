# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
function(aster_add_webp_decoder)
  aster_dependency(libwebp)
  set(BUILD_SHARED_LIBS OFF)
  # Preserve upstream locking for shared DSP initialization on desktop.
  # The zero-initialized per-image config always requests single-thread decode.
  set(WEBP_USE_THREAD ${aster_desktop_codec_default})
  foreach(tool ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO
               LIBWEBPMUX WEBPMUX EXTRAS WEBP_JS FUZZTEST)
    set(WEBP_BUILD_${tool} OFF)
  endforeach()
  add_subdirectory("${aster_libwebp_source}" "${CMAKE_CURRENT_BINARY_DIR}/libwebp" EXCLUDE_FROM_ALL)
  get_target_property(sources webputilsdecode SOURCES)
  set(allocator "${aster_libwebp_source}/src/utils/utils.c")
  if(NOT allocator IN_LIST sources)
    message(FATAL_ERROR "Recheck libwebp decoder allocation points before building")
  endif()
  list(REMOVE_ITEM sources "${allocator}")
  set_property(TARGET webputilsdecode PROPERTY SOURCES
    ${sources} "${aster_root}/src/image/webp_allocator.c")
  target_include_directories(webputilsdecode PRIVATE "${aster_root}/include" "${aster_root}/src/graphics")
  target_link_libraries(aster_bitmap PRIVATE webpdecoder)
endfunction()
aster_add_webp_decoder()
