# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
aster_dependency(expat)
if(ASTER_USE_EXTERNAL_EXPAT)
  aster_find_external_library(aster_ext_expat_lib ASTER_EXTERNAL_EXPAT_LIBRARY NAMES expat)
  aster_find_external_include(aster_ext_expat_inc ASTER_EXTERNAL_EXPAT_INCLUDE_DIR
    HEADER_NAMES expat.h FALLBACK "${aster_expat_source}/expat/lib")
  add_library(aster_expat SHARED IMPORTED)
  set_target_properties(aster_expat PROPERTIES
    IMPORTED_LOCATION "${aster_ext_expat_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${aster_ext_expat_inc}")
  target_compile_definitions(aster_html PRIVATE ASTER_EXTERNAL_EXPAT=1)
else()
  set(aster_expat_generated "${CMAKE_CURRENT_BINARY_DIR}/expat-adapted")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aster_root}/tools/prepare_expat.py")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/prepare_expat.py"
    "${aster_expat_source}" "${aster_expat_generated}" COMMAND_ERROR_IS_FATAL ANY)
  include(TestBigEndian)
  test_big_endian(aster_big_endian)
  if(aster_big_endian)
    set(aster_byteorder 4321)
  else()
    set(aster_byteorder 1234)
  endif()
  file(WRITE "${aster_expat_generated}/expat_config.h"
    "/* Aster | A S T E R | private Expat configuration */\n#define BYTEORDER ${aster_byteorder}\n#define XML_NS 1\n#define XML_GE 1\n#define XML_CONTEXT_BYTES 0\n#define HAVE_STDINT_H 1\n#define HAVE_INTTYPES_H 1\n")
  add_library(aster_expat STATIC "${aster_expat_generated}/xmlparse.c"
    "${aster_expat_source}/expat/lib/xcs.c" "${aster_expat_source}/expat/lib/xmlrole.c" "${aster_expat_source}/expat/lib/xmltok.c")
  target_include_directories(aster_expat SYSTEM PUBLIC "${aster_expat_generated}" "${aster_expat_source}/expat/lib")
  target_compile_definitions(aster_expat PUBLIC XML_STATIC PRIVATE HAVE_EXPAT_CONFIG_H)
  set_target_properties(aster_expat PROPERTIES C_EXTENSIONS OFF)
endif()
target_sources(aster_html PRIVATE "${aster_root}/src/xml/parser.c" "${aster_root}/src/xml/serialize.c")
target_link_libraries(aster_html PRIVATE aster_expat)
target_sources(aster_script PRIVATE "${aster_root}/src/script/xml.c")

aster_builtin(xml "${aster_root}/src/script/xml.js")
add_test(NAME aster_xml_dependency_audit COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/audit_document.py"
  "$<TARGET_FILE:aster_expat>" "${aster_root}")

add_test(NAME aster_xml_interfaces COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/cssom.py"
  "$<TARGET_FILE:aster_document>" "${CMAKE_CURRENT_BINARY_DIR}/xml-results.json" --suite xml)

add_executable(aster_xml_test "${aster_root}/tests/xml_test.c")
target_link_libraries(aster_xml_test PRIVATE aster_script aster_posix)
target_include_directories(aster_xml_test PRIVATE "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
target_compile_options(aster_xml_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME aster_xml_lifecycle COMMAND aster_xml_test)
