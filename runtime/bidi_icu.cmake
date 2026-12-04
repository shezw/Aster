# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
set(aster_text_config "${CMAKE_CURRENT_BINARY_DIR}/text-config")
file(MAKE_DIRECTORY "${aster_text_config}")
# ICU 79.1's optional MessageFormat helpers do not honor NO_FORMATTING and
# cannot compile on Xtensa's int32_t=long ABI. Exclude only those helpers.
file(READ "${aster_icu_common}/ubidi.cpp" aster_icu_bidi_source)
set(aster_icu_mf_guard "/* Utilities for MessageFormat ------------------------------------------------*/\n\n#if U_SHOW_CPLUSPLUS_API")
string(FIND "${aster_icu_bidi_source}" "${aster_icu_mf_guard}" aster_icu_guard_offset)
if(aster_icu_guard_offset LESS 0)
  message(FATAL_ERROR "ICU BiDi MessageFormat guard changed; review the pinned adaptation")
endif()
string(REPLACE "${aster_icu_mf_guard}" "${aster_icu_mf_guard} && !UCONFIG_NO_FORMATTING /* Aster: omit unused MessageFormat helpers. */"
  aster_icu_bidi_source "${aster_icu_bidi_source}")
file(CONFIGURE OUTPUT "${aster_text_config}/icu-ubidi.cpp" CONTENT "${aster_icu_bidi_source}" @ONLY)
set(aster_icu_sources "${aster_text_config}/icu-ubidi.cpp")
foreach(part ubidiln ubidiwrt uchar ustring)
  list(APPEND aster_icu_sources "${aster_icu_common}/${part}.cpp")
endforeach()
add_library(aster_icu_bidi STATIC ${aster_icu_sources} "${aster_text_src}/icu_memory.cpp")
set_target_properties(aster_icu_bidi PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_link_libraries(aster_icu_bidi PUBLIC aster_icu_bidi_properties)
target_include_directories(aster_icu_bidi PRIVATE "${aster_gfx}" "${aster_root}/include")
target_compile_definitions(aster_icu_bidi PRIVATE U_COMMON_IMPLEMENTATION UCONFIG_NO_COLLATION=1
  UCONFIG_NO_FORMATTING=1 UCONFIG_NO_BREAK_ITERATION=1 UCONFIG_NO_REGULAR_EXPRESSIONS=1
  UCONFIG_NO_TRANSLITERATION=1 UCONFIG_NO_CONVERSION=1 UCONFIG_NO_NORMALIZATION=1)
target_compile_options(aster_icu_bidi PRIVATE -Os -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_bidi_controls.py"
  "${aster_icu_source}/source/data/unidata/UnicodeData.txt" "${aster_text_config}/aster-format-ranges.inc"
  COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aster_root}/tools/prepare_bidi_controls.py")
