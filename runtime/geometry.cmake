# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
add_library(aster_geometry STATIC "${aster_root}/src/geometry/path_data.c"
  "${aster_root}/src/geometry/path_number.c" "${aster_root}/src/graphics/path_hit.c")
aster_dependency(agg)
set(aster_agg "${aster_agg_source}/extern/agg24-svn")
target_sources(aster_geometry PRIVATE "${aster_root}/src/geometry/coverage.cpp" "${aster_agg}/src/agg_vpgen_clip_polygon.cpp")
target_include_directories(aster_geometry SYSTEM PRIVATE "${aster_agg}/include")
target_link_libraries(aster_geometry PUBLIC aster PRIVATE m)
target_include_directories(aster_geometry PRIVATE "${aster_pixel_kernels}")
target_compile_options(aster_geometry PRIVATE -Wall -Wextra -Wpedantic -Werror)
set_target_properties(aster_geometry PROPERTIES C_EXTENSIONS OFF)
