# Aster | A S T E R | Industry-Standard GPU Platform Backends | 2026-12-13
# Builds vendor-neutral ASTER_GPU renderer and platform backends under
# src/graphics/platform/{metal,gl,vulkan}/.
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com

set(_aster_gpu_metal OFF)
set(_aster_gpu_gl OFF)
set(_aster_gpu_gles OFF)
set(_aster_gpu_vulkan OFF)

if(ASTER_BACKEND_GPU)
  if(ASTER_GPU_METAL AND APPLE)
    set(_aster_gpu_metal ON)
  endif()
  if(ASTER_GPU_GL)
    set(_aster_gpu_gl ON)
  endif()
  if(ASTER_GPU_GLES)
    set(_aster_gpu_gles ON)
  endif()
  if(ASTER_GPU_VULKAN)
    set(_aster_gpu_vulkan ON)
  endif()
endif()

target_compile_definitions(aster_graphics PRIVATE
  ASTER_BACKEND_GPU=$<BOOL:${ASTER_BACKEND_GPU}>
  ASTER_GPU_ENABLE_METAL=$<BOOL:${_aster_gpu_metal}>
  ASTER_GPU_ENABLE_GL=$<BOOL:${_aster_gpu_gl}>
  ASTER_GPU_ENABLE_GLES=$<BOOL:${_aster_gpu_gles}>
  ASTER_GPU_ENABLE_VULKAN=$<BOOL:${_aster_gpu_vulkan}>
)

if(ASTER_BACKEND_GPU)
  target_sources(aster_graphics PRIVATE
    "${aster_gfx}/backend_gpu.c"
    "${aster_gfx}/gpu_tess.c"
  )

  if(_aster_gpu_metal)
    set(_aster_metal_src "${aster_gfx}/platform/metal/gpu_metal.m")
    target_sources(aster_graphics PRIVATE "${_aster_metal_src}")
    set_source_files_properties("${_aster_metal_src}" PROPERTIES
      COMPILE_OPTIONS "-fobjc-arc;-Wno-pedantic"
    )
    target_link_libraries(aster_graphics PRIVATE
      "-framework Metal"
      "-framework Foundation"
      "-framework QuartzCore"
      "-framework IOSurface"
    )
  endif()

  if(_aster_gpu_gl OR _aster_gpu_gles)
    target_sources(aster_graphics PRIVATE "${aster_gfx}/platform/gl/gpu_gl_common.c")
  endif()

  if(_aster_gpu_gl)
    target_sources(aster_graphics PRIVATE "${aster_gfx}/platform/gl/gpu_gl_desktop.c")
    if(APPLE)
      target_link_libraries(aster_graphics PRIVATE "-framework OpenGL")
    elseif(UNIX)
      target_link_libraries(aster_graphics PRIVATE ${CMAKE_DL_LIBS})
    endif()
  endif()

  if(_aster_gpu_gles)
    target_sources(aster_graphics PRIVATE "${aster_gfx}/platform/gl/gpu_gles.c")
    if(UNIX)
      target_link_libraries(aster_graphics PRIVATE ${CMAKE_DL_LIBS})
    endif()
  endif()

  if(_aster_gpu_vulkan)
    target_sources(aster_graphics PRIVATE "${aster_gfx}/platform/vulkan/gpu_vulkan.c")
    if(UNIX)
      target_link_libraries(aster_graphics PRIVATE ${CMAKE_DL_LIBS})
    endif()
  endif()

  add_executable(aster_gpu_backend_test "${aster_root}/tests/gpu_backend_test.c")
  target_include_directories(aster_gpu_backend_test PRIVATE "${aster_gfx}")
  target_link_libraries(aster_gpu_backend_test PRIVATE aster_graphics aster_posix m)
  target_compile_options(aster_gpu_backend_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  add_test(NAME aster_gpu_backend COMMAND aster_gpu_backend_test)
endif()
