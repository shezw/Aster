# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Desktop distributors can use their shared ICU locale and timezone data.
# The standalone BiDi slice is always built and has private symbol names.
set(aster_intl_default OFF)
if((APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT MCU_OPTIMIZE AND NOT CMAKE_CROSSCOMPILING AND NOT ESP_PLATFORM)
  # Homebrew installs ICU keg-only, outside its default compiler search path.
  if(APPLE AND NOT ICU_ROOT AND NOT DEFINED ENV{ICU_ROOT})
    find_path(aster_brew_icu NAMES include/unicode/uloc.h
      PATHS /opt/homebrew/opt/icu4c /usr/local/opt/icu4c NO_DEFAULT_PATH)
    if(aster_brew_icu)
      set(ICU_ROOT "${aster_brew_icu}")
    endif()
  endif()
  find_package(ICU 72 QUIET COMPONENTS uc i18n)
  if(ICU_FOUND)
    set(aster_intl_default ON)
  endif()
endif()
option(ASTER_SYSTEM_INTL "Enable Intl using the target system ICU (72 or newer)" ${aster_intl_default})
if(ASTER_SYSTEM_INTL)
  find_package(ICU 72 REQUIRED COMPONENTS uc i18n)
  target_compile_features(aster_script PRIVATE cxx_std_17)
  target_link_libraries(aster_script PRIVATE ICU::uc ICU::i18n)
  target_sources(aster_script PRIVATE "${aster_root}/src/script/intl_icu.c" "${aster_root}/src/script/intl_parts.c" "${aster_root}/src/script/intl_locales.c" "${aster_root}/src/script/intl_locale.cpp")
  target_sources(aster_script PRIVATE "${aster_root}/src/script/intl_collator.c" "${aster_root}/src/script/intl_list.c"
    "${aster_root}/src/script/intl_locale_object.c" "${aster_root}/src/script/intl_locale_info.c")
  aster_builtin(intl "${aster_root}/src/script/intl.js")
  target_compile_definitions(aster_script PRIVATE ASTER_SYSTEM_INTL=1)
  add_test(NAME aster_intl_locale COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/intl_locale.py"
    "$<TARGET_FILE:aster_engine_test_host>")
  add_test(NAME aster_intl_format COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/intl_format.py"
    "$<TARGET_FILE:aster_document>")
  add_test(NAME aster_intl_collator COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/intl_collator.py"
    "$<TARGET_FILE:aster_engine_test_host>")
  add_test(NAME aster_intl_list_format COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/intl_list.py"
    "$<TARGET_FILE:aster_engine_test_host>")
endif()
