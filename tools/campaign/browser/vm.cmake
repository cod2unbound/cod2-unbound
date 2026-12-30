# The native client isolates compiler globals in a shared library. wasm32
# statically links both interpreters, so namespace just the VM implementation.
find_program(campaign_nm NAMES emnm llvm-nm REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(names "${CMAKE_CURRENT_BINARY_DIR}/private_vm.h")
add_custom_command(OUTPUT "${names}"
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/browser/namespace.py"
    "${campaign_nm}" "$<TARGET_FILE:campaign_vm>" "${names}"
  DEPENDS campaign_vm browser/namespace.py VERBATIM)
get_target_property(vm_sources campaign_vm SOURCES)
add_library(campaign_window_vm STATIC EXCLUDE_FROM_ALL ${vm_sources} "${names}")
foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS C_VISIBILITY_PRESET C_STANDARD)
  get_property(value TARGET campaign_vm PROPERTY ${prop})
  set_property(TARGET campaign_window_vm PROPERTY ${prop} "${value}")
endforeach()
target_compile_options(campaign_window_vm PRIVATE -pthread "SHELL:-include '${names}'")
