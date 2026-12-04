# Aster | A S T E R | PBT Playground | 2026-11-29
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
add_library(pbt_container STATIC src/pbt_container.c)
target_include_directories(pbt_container PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(pbt_container PRIVATE -Wall -Wextra)

add_executable(pbt_cssb_bench src/pbt_cssb_bench.c)
target_include_directories(pbt_cssb_bench PRIVATE
  "${CMAKE_SOURCE_DIR}/src/css"
  "${CMAKE_SOURCE_DIR}/src/dom"
  "${CMAKE_SOURCE_DIR}/src/html"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/platform/posix")
target_link_libraries(pbt_cssb_bench PRIVATE pbt_container aster_css aster_html aster_posix aster m)
target_compile_options(pbt_cssb_bench PRIVATE -Wall -Wextra)

add_executable(pbt_jsb_bench src/pbt_jsb_bench.c)
target_include_directories(pbt_jsb_bench PRIVATE
  "${CMAKE_SOURCE_DIR}/src/script")
target_link_libraries(pbt_jsb_bench PRIVATE pbt_container aster_pbt_natv aster aster_quickjs m)
target_compile_options(pbt_jsb_bench PRIVATE -Wall -Wextra)
