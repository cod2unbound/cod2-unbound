cmake_minimum_required(VERSION 3.16)
project(campaign_probe C)

# Configure this directory separately. The game build never visits it.
option(COD2_CAMPAIGN "Build the offline campaign probes" OFF)
if(NOT COD2_CAMPAIGN)
  return()
endif()
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(pc "${root}/src/PC")
function(campaign_target name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE "${root}/src" "${root}/src/headers" "${root}")
  target_compile_definitions(${name} PRIVATE COD2_X64=1 COD2_CAMPAIGN=1)
  target_compile_options(${name} PRIVATE -Wno-duplicate-decl-specifier -Wno-typedef-redefinition -fcommon -fwrapv -ffp-contract=off -fno-strict-aliasing)
  target_link_options(${name} PRIVATE -Wl,-dead_strip)
endfunction()

campaign_target(campaign_map map.c view.c host.c world.c collision.c
  ${pc}/qcommon/com_bsp_load_obj.c ${pc}/qcommon/md4.c
  ${pc}/qcommon/cm_load_obj.c ${pc}/qcommon/cm_test.c ${pc}/qcommon/cm_mesh.c
  ${pc}/qcommon/cm_trace.c ${pc}/qcommon/cm_tracebox.c ${pc}/universal/com_math.c)

# One identifiable stop callback per slot in the engine's native table.
set(slots "")
foreach(i RANGE 0 1023)
  string(APPEND slots "SLOT(${i})\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/slots.inc" CONTENT "${slots}")
set_source_files_properties(${pc}/script/scr_vm.c PROPERTIES COMPILE_DEFINITIONS
  "Scr_SetThreadWaitTime=MissionWait;Scr_SetThreadNotifyName=MissionNotifyWait")
campaign_target(campaign_script script.c mission.c host.c world.c
  ${pc}/universal/com_math.c
  ${pc}/script/scr_main.c ${pc}/script/scr_compiler.c ${pc}/script/scr_yacc.c
  ${pc}/script/scr_parsetree.c ${pc}/script/scr_vm.c ${pc}/script/scr_variable.c
  ${pc}/script/scr_stringlist.c ${pc}/script/scr_memorytree.c ${pc}/script/scr_tempmemory.c)
target_include_directories(campaign_script PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

include(CTest)
if(BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  campaign_target(campaign_world_test host.c world.c world_test.c)
  add_test(NAME world COMMAND campaign_world_test)
  campaign_target(campaign_host_test host.c host_test.c)
  add_test(NAME lifetime COMMAND campaign_host_test)
  campaign_target(campaign_view_test view.c view_test.c)
  add_test(NAME projection COMMAND campaign_view_test)
  add_test(NAME campaign COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test_probe.py" "$<TARGET_FILE_DIR:campaign_map>")
endif()
