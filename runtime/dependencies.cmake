# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
set(ASTER_DEPENDENCY_CACHE "${aster_root}/build-deps" CACHE PATH "Shared verified source archive cache")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${aster_root}/runtime/dependencies.json" "${aster_root}/tools/fetch_dependency.py")
function(aster_dependency name)
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${aster_root}/tools/fetch_dependency.py"
    "${name}" "${ASTER_DEPENDENCY_CACHE}" COMMAND_ERROR_IS_FATAL ANY
    OUTPUT_VARIABLE dependency_path OUTPUT_STRIP_TRAILING_WHITESPACE)
  set("aster_${name}_source" "${dependency_path}" PARENT_SCOPE)
endfunction()
