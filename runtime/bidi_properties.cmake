# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
aster_dependency(icu)
set(aster_icu_common "${aster_icu_source}/source/common")
# The document-only runtime needs just the allocation-free Bidi_Class trie.
add_library(aster_icu_bidi_properties STATIC "${aster_icu_common}/ubidi_props.cpp")
set_target_properties(aster_icu_bidi_properties PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_include_directories(aster_icu_bidi_properties SYSTEM PUBLIC "${aster_icu_common}")
target_compile_definitions(aster_icu_bidi_properties PUBLIC U_STATIC_IMPLEMENTATION U_HAVE_LIB_SUFFIX=1 U_LIB_SUFFIX_C_NAME=_aster_bidi
  PRIVATE U_COMMON_IMPLEMENTATION)
if(ESP_PLATFORM)
  # ESP-IDF newlib provides stdint.h but no C11 uchar.h.
  target_compile_definitions(aster_icu_bidi_properties PUBLIC U_HAVE_CHAR16_T=0)
endif()
target_compile_options(aster_icu_bidi_properties PRIVATE -Os -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti)
if(APPLE)
  target_link_options(aster_icu_bidi_properties INTERFACE -Wl,-dead_strip)
else()
  target_link_options(aster_icu_bidi_properties INTERFACE -Wl,--gc-sections)
endif()
