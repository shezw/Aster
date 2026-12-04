# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Device core has no host, radio-stack, network or third-party dependency.
target_sources(aster PRIVATE "${aster_root}/src/device/system.c" "${aster_root}/src/device/fields.c" "${aster_root}/src/device/methods.c"
  "${aster_root}/src/device/request.c" "${aster_root}/src/device/events.c"
  "${aster_root}/src/device/record.c" "${aster_root}/src/device/state.c")
add_executable(aster_device_product_test "${aster_root}/tests/device_product_test.c")
target_link_libraries(aster_device_product_test PRIVATE aster_posix)
add_test(NAME aster_device_product_provider COMMAND aster_device_product_test)
if(DEVICE_UART_ENABLE AND DEVICE_UART_WRITE_ENABLE)
  if(DEVICE_UART_EVENT_DATA_ENABLE)
    add_executable(aster_device_test "${aster_root}/tests/device_test.c")
    target_link_libraries(aster_device_test PRIVATE aster_posix)
    target_include_directories(aster_device_test PRIVATE "${aster_root}/src/core" "${aster_root}/src/device")
    target_compile_options(aster_device_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME aster_device_native COMMAND aster_device_test)
  endif()
  add_executable(aster_device_state_test "${aster_root}/tests/device_state_test.c")
  target_link_libraries(aster_device_state_test PRIVATE aster_posix)
  target_compile_options(aster_device_state_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_device_state COMMAND aster_device_state_test)
endif()

# Simulator is a host-selected adapter, never implicitly registered by core.
if(DEVICE_MOCK_ENABLE)
  add_library(aster_device_mock STATIC "${aster_root}/src/device/mock.c")
  target_link_libraries(aster_device_mock PUBLIC aster)
  target_compile_options(aster_device_mock PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
