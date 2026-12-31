# Aster | Optional 3D Subsystem Wiring (xuper3d / WebGL 1&2 / WebGPU) | 2026-12-31
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com

if((WEBGL_ENABLE OR WEBGPU_ENABLE) AND ASTER_BUILD_GRAPHICS)
  if(ASTER_XUPER3D_ROOT AND EXISTS "${ASTER_XUPER3D_ROOT}/Xuper3D.cmake")
    set(aster_xuper3d_dir "${ASTER_XUPER3D_ROOT}")
  else()
    get_filename_component(_aster_x3d_ws "${aster_root}/../libs/xuper3d" ABSOLUTE)
    get_filename_component(_aster_x3d_sibling "${aster_root}/../../language-cx/libs/xuper3d" ABSOLUTE)
    get_filename_component(_aster_x3d_adj "${aster_root}/../xuper3d" ABSOLUTE)
    if(EXISTS "${_aster_x3d_ws}/Xuper3D.cmake")
      set(aster_xuper3d_dir "${_aster_x3d_ws}")
    elseif(EXISTS "${_aster_x3d_sibling}/Xuper3D.cmake")
      set(aster_xuper3d_dir "${_aster_x3d_sibling}")
    elseif(EXISTS "${_aster_x3d_adj}/Xuper3D.cmake")
      set(aster_xuper3d_dir "${_aster_x3d_adj}")
    else()
      if(NOT COMMAND aster_dependency)
        include("${aster_root}/runtime/dependencies.cmake")
      endif()
      aster_dependency(xuper3d)
      set(aster_xuper3d_dir "${aster_xuper3d_source}")
    endif()
  endif()

  include("${aster_xuper3d_dir}/Xuper3D.cmake")
  xuper3d_attach(aster_graphics)

  if(ASTER_BUILD_DOCUMENT)
    target_sources(aster_html PRIVATE "${aster_root}/src/3d/canvas_3d.c")
    target_link_libraries(aster_html PUBLIC xuper3d_core)

    target_sources(aster_script PRIVATE "${aster_root}/src/script/canvas_export.c")
    target_link_libraries(aster_script PUBLIC xuper3d_core)
    target_include_directories(aster_script PRIVATE "${aster_root}/src/3d" "${aster_root}/src/image")
    target_include_directories(aster_html PRIVATE "${aster_root}/src/3d" "${aster_root}/src/image")

    if(WEBGL_ENABLE)
      if(EXISTS "${aster_root}/src/script/webgl.js")
        aster_builtin(webgl "${aster_root}/src/script/webgl.js")
      endif()
      target_sources(aster_script PRIVATE
        "${aster_root}/src/script/webgl_core.c"
        "${aster_root}/src/script/webgl_tex.c"
        "${aster_root}/src/script/webgl_ext.c"
      )
    endif()

    if(WEBGPU_ENABLE)
      if(EXISTS "${aster_root}/src/script/webgpu.js")
        aster_builtin(webgpu "${aster_root}/src/script/webgpu.js")
      endif()
      target_sources(aster_script PRIVATE
        "${aster_root}/src/script/webgpu.c"
      )
    endif()

    if(TARGET aster_view AND EXISTS "${aster_root}/tests/web3d_conformance_test.c")
      add_executable(aster_web3d_conformance_test "${aster_root}/tests/web3d_conformance_test.c")
      target_link_libraries(aster_web3d_conformance_test PRIVATE aster_view aster_script aster_posix)
      target_include_directories(aster_web3d_conformance_test PRIVATE
        "${aster_root}/src/3d" "${aster_root}/src/dom" "${aster_root}/src/html" "${aster_root}/src/core")
      target_compile_options(aster_web3d_conformance_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
      aster_apply_desktop_stack(aster_web3d_conformance_test)
      add_dependencies(aster_web3d_conformance_test aster_text_fixtures)
      add_test(NAME aster_web3d_conformance COMMAND aster_web3d_conformance_test "${aster_text_fixtures}/app")
      set_tests_properties(aster_web3d_conformance PROPERTIES LABELS "webgl;web3d")
    endif()

    if(WEBGL_ENABLE AND TARGET aster_view_demo AND EXISTS "${aster_root}/tests/webgl/run_webgl_suite.py")
      find_package(Python3 COMPONENTS Interpreter QUIET)
      if(Python3_Interpreter_FOUND)
        set(_aster_webgl_suite_backend "roman")
        if(ASTER_BACKEND_ROMAN AND ASTER_BACKEND_GPU)
          set(_aster_webgl_suite_backend "both")
        elseif(ASTER_BACKEND_GPU)
          set(_aster_webgl_suite_backend "gpu")
        endif()

        foreach(_wgl_proj IN ITEMS
            "01-khronos-webgl2-conformance"
            "02-threejs-physical-skinning"
            "03-gltf2-pbr-ibl"
            "04-shadertoy-sdf-raymarch"
            "05-deferred-mrt-ssao-bloom"
            "06-gpu-picking-instanced-viz")
          string(REPLACE "-" "_" _wgl_test_suffix "${_wgl_proj}")
          add_test(
            NAME "aster_webgl_${_wgl_test_suffix}"
            COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tests/webgl/run_webgl_suite.py"
                    "--aster-view-demo" "$<TARGET_FILE:aster_view_demo>"
                    "--project" "${_wgl_proj}"
                    "--backend" "${_aster_webgl_suite_backend}")
          set_tests_properties("aster_webgl_${_wgl_test_suffix}" PROPERTIES LABELS "webgl;web3d")
        endforeach()
      endif()
    endif()
  endif()
endif()
