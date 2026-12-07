# Aster | A S T E R | Embedded capability build options | 2026-12-06
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
set(emb_generated "${CMAKE_CURRENT_BINARY_DIR}/emb-generated")
file(MAKE_DIRECTORY "${emb_generated}/aster")
set(emb_generator "${aster_root}/tools/prepare_emb.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${emb_generator}" "${aster_root}/tools/emb_catalog.py")

execute_process(COMMAND "${Python3_EXECUTABLE}" "${emb_generator}" cmake
  "${emb_generated}/catalog.cmake" COMMAND_ERROR_IS_FATAL ANY)
include("${emb_generated}/catalog.cmake")

option(EMB_MOCK_ENABLE "Build desktop/CI mock providers for aster.emb" ON)

set(emb_config "/* Aster | generated aster.emb domain configuration */\n#pragma once\n")
set(aster_emb_enabled_domains "")
foreach(domain IN LISTS aster_emb_domains)
  string(TOUPPER "${domain}" upper)
  option(EMB_${upper}_ENABLE "Enable aster.emb.${domain} domain" ${aster_emb_${domain}_default})
  set(active 0)
  if(EMB_ENABLE AND EMB_${upper}_ENABLE)
    set(active 1)
    list(APPEND aster_emb_enabled_domains "${domain}")
  endif()
  string(APPEND emb_config "#define EMB_${upper}_ENABLE ${active}\n")
endforeach()

file(CONFIGURE OUTPUT "${emb_generated}/aster/emb_config.h" CONTENT "${emb_config}" @ONLY)
target_include_directories(aster PUBLIC "${emb_generated}")

if(EMB_ENABLE)
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${emb_generator}" build "${emb_generated}"
    --domains ${aster_emb_enabled_domains} COMMAND_ERROR_IS_FATAL ANY)
endif()
