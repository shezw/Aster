# Aster | libjpeg-turbo private allocator integration | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# ESP-IDF sets the compiler triple but leaves CMake's processor empty.
if(NOT CMAKE_SYSTEM_PROCESSOR AND ASTER_JPEG_TARGET_PROCESSOR)
  set(CMAKE_SYSTEM_PROCESSOR "${ASTER_JPEG_TARGET_PROCESSOR}")
endif()
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/jmemnobs.c"
  PROPERTIES COMPILE_DEFINITIONS "malloc=aster_vendor_malloc;free=aster_vendor_free")
