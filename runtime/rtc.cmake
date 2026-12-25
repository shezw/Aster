# Aster | A S T E R | Portable Built-In C11 WebRTC Protocol Stack & Opus Codec | 2026-12-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com

option(ASTER_RTC_OPUS_ENABLE "Build bundled portable BSD-3-Clause Opus codec for built-in WebRTC" ON)

if(ASTER_RTC_OPUS_ENABLE)
  include("${CMAKE_CURRENT_LIST_DIR}/dependencies.cmake")
  aster_dependency(opus)
  function(aster_add_opus)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_CUSTOM_MODES OFF CACHE BOOL "" FORCE)
    set(OPUS_DRED OFF CACHE BOOL "" FORCE)
    set(OPUS_OSCE OFF CACHE BOOL "" FORCE)
    set(OPUS_DEEP_PLC OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    if(MCU_OPTIMIZE OR ESP_PLATFORM OR CMAKE_CROSSCOMPILING)
      set(OPUS_FIXED_POINT ON CACHE BOOL "" FORCE)
      set(OPUS_ENABLE_FLOAT_API OFF CACHE BOOL "" FORCE)
      set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
      set(OPUS_VAR_ARRAYS OFF CACHE BOOL "" FORCE)
      set(OPUS_USE_ALLOCA OFF CACHE BOOL "" FORCE)
      set(OPUS_NONTHREADSAFE_PSEUDOSTACK ON CACHE BOOL "" FORCE)
    else()
      set(OPUS_FIXED_POINT OFF CACHE BOOL "" FORCE)
      set(OPUS_ENABLE_FLOAT_API ON CACHE BOOL "" FORCE)
      set(OPUS_DISABLE_INTRINSICS OFF CACHE BOOL "" FORCE)
    endif()
    add_subdirectory("${aster_opus_source}" "${CMAKE_CURRENT_BINARY_DIR}/opus" EXCLUDE_FROM_ALL)
  endfunction()
  aster_add_opus()
  target_link_libraries(aster PRIVATE opus)
  target_include_directories(aster PRIVATE "${aster_opus_source}/include")
  target_compile_definitions(aster PRIVATE ASTER_RTC_OPUS_ENABLE=1)
else()
  target_compile_definitions(aster PRIVATE ASTER_RTC_OPUS_ENABLE=0)
endif()

target_sources(aster PRIVATE
  "${aster_root}/src/rtc/rtc_sdp.c"
  "${aster_root}/src/rtc/rtc_ice.c"
  "${aster_root}/src/rtc/rtc_dtls.c"
  "${aster_root}/src/rtc/rtc_srtp.c"
  "${aster_root}/src/rtc/rtc_sctp.c"
  "${aster_root}/src/rtc/rtc_audio.c"
  "${aster_root}/src/rtc/rtc_engine.c")
target_include_directories(aster PRIVATE
  "${aster_root}/src/rtc"
  "${aster_root}/src/net"
  "${aster_llhttp_source}/include")
target_compile_definitions(aster PUBLIC ASTER_RTC_BUILTIN_ENABLE=1)
