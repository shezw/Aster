# Aster | A S T E R | Embedded bridge core targets | 2026-12-06
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Core emb + AsterRing has zero OS, radio-stack, network or third-party dependencies.
target_sources(aster PRIVATE
  "${aster_root}/src/emb/ring.c"
  "${aster_root}/src/emb/value.c"
  "${aster_root}/src/emb/system.c"
  "${aster_root}/src/emb/request.c"
  "${aster_root}/src/emb/event.c")

if(EMB_MOCK_ENABLE)
  add_library(aster_emb_mock STATIC "${aster_root}/src/emb/mock.c")
  target_link_libraries(aster_emb_mock PUBLIC aster)
  if(NOT APPLE)
    target_link_libraries(aster_emb_mock PRIVATE m)
  endif()
  target_compile_options(aster_emb_mock PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(NOT ESP_PLATFORM AND NOT CMAKE_CROSSCOMPILING)
  find_package(Threads REQUIRED)
  add_executable(aster_emb_ring_test "${aster_root}/tests/emb_ring_test.c")
  target_link_libraries(aster_emb_ring_test PRIVATE aster_posix Threads::Threads)
  target_compile_options(aster_emb_ring_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_emb_ring COMMAND aster_emb_ring_test)

  if(EMB_MOCK_ENABLE)
    add_executable(aster_emb_core_test "${aster_root}/tests/emb_core_test.c")
    target_link_libraries(aster_emb_core_test PRIVATE aster_posix aster_emb_mock)
    target_compile_options(aster_emb_core_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME aster_emb_core COMMAND aster_emb_core_test)
  endif()
endif()
