cmake_minimum_required(VERSION 3.16)
project(campaign_probe C)

# Configure this directory separately. The game build never visits it.
option(COD2_CAMPAIGN "Build the offline campaign probes" OFF)
if(NOT COD2_CAMPAIGN)
  return()
endif()
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(pc "${root}/src/PC")
function(campaign_settings name)
  target_include_directories(${name} PRIVATE "${root}/src" "${root}/src/headers" "${root}")
  target_compile_definitions(${name} PRIVATE COD2_X64=1 COD2_CAMPAIGN=1)
  target_compile_options(${name} PRIVATE -Wno-duplicate-decl-specifier -Wno-typedef-redefinition -fcommon -fwrapv -ffp-contract=off -fno-strict-aliasing)
  target_link_options(${name} PRIVATE -Wl,-dead_strip)
endfunction()
function(campaign_target name)
  add_executable(${name} ${ARGN})
  campaign_settings(${name})
endfunction()

# The headless player uses the production registration defaults. Only the
# storage normally owned by the client needs a local definition.
file(STRINGS "${pc}/bgame/bg_misc.c" vars REGEX "^extern const dvar_t [*]")
set(storage "")
foreach(declaration IN LISTS vars)
  string(REGEX REPLACE "^extern " "" declaration "${declaration}")
  string(APPEND storage "${declaration}\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/movement_vars.inc" CONTENT "${storage}")
set(movement player.c movement_services.c calls_mantle.c unarmed.c
  ${pc}/bgame/bg_pmove.c ${pc}/bgame/bg_slidemove.c ${pc}/bgame/bg_jump.c
  ${pc}/bgame/bg_misc.c ${pc}/bgame/bg_mantle.c ${pc}/universal/q_shared.c
  ${pc}/win32/win_shared.c host.c world.c ${pc}/universal/com_math.c)
campaign_target(campaign_map ${movement} calls_walk.c map.c view.c collision.c
  ${pc}/qcommon/com_bsp_load_obj.c ${pc}/qcommon/md4.c
  ${pc}/qcommon/cm_load_obj.c ${pc}/qcommon/cm_test.c ${pc}/qcommon/cm_mesh.c
  ${pc}/qcommon/cm_trace.c ${pc}/qcommon/cm_tracebox.c)

target_include_directories(campaign_map PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

# One identifiable stop callback per slot in the engine's native table.
set(slots "")
foreach(i RANGE 0 1023)
  string(APPEND slots "SLOT(${i})\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/slots.inc" CONTENT "${slots}")
set_source_files_properties(save_vm.c PROPERTIES COMPILE_DEFINITIONS
  "Scr_SetThreadWaitTime=MissionWait;Scr_SetThreadNotifyName=MissionNotifyWait")
# Keep the script compiler's private services and storage out of the
# renderer's symbol namespace. Both clients use this exact library.
add_library(campaign_vm SHARED calls_grenade.c calls_aim.c calls_tags.c calls_sun.c calls_shock.c calls_tracer.c calls_sight.c calls_rumble.c calls_objectives.c calls_shake.c calls_player.c calls_notes.c calls_sound.c script.c mission.c inventory.c loadout.c presentation.c host.c world.c
  ${pc}/universal/com_math.c
  ${pc}/script/scr_main.c ${pc}/script/scr_compiler.c ${pc}/script/scr_yacc.c
  ${pc}/script/scr_parsetree.c save_vm.c ${pc}/script/scr_variable.c
  ${pc}/script/scr_stringlist.c ${pc}/script/scr_memorytree.c ${pc}/script/scr_tempmemory.c)
campaign_settings(campaign_vm)
include(nav.cmake)
include(vehicle.cmake)
include(save.cmake)
set_target_properties(campaign_vm PROPERTIES C_VISIBILITY_PRESET hidden C_STANDARD 11)
target_include_directories(campaign_vm PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  return()
endif()
campaign_target(campaign_script worker.c)
target_link_libraries(campaign_script PRIVATE campaign_vm)

include(CTest)
if(BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  include(nav_tests.cmake)
  include(vehicle_tests.cmake)
  campaign_save_tests()
  campaign_target(campaign_drive_test drive.c drive_test.c)
  add_test(NAME drive COMMAND campaign_drive_test)
  campaign_target(campaign_live_test live_test.c host.c world.c)
  target_link_libraries(campaign_live_test PRIVATE campaign_vm)
  campaign_target(campaign_player_test ${movement} player_test.c)
  target_include_directories(campaign_player_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  add_test(NAME player COMMAND campaign_player_test)
  campaign_target(campaign_world_test host.c world.c world_test.c)
  add_test(NAME world COMMAND campaign_world_test)
  campaign_target(campaign_host_test host.c host_test.c)
  add_test(NAME lifetime COMMAND campaign_host_test)
  campaign_target(campaign_view_test view.c view_test.c)
  add_test(NAME projection COMMAND campaign_view_test)
  add_test(NAME campaign COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test_probe.py" "$<TARGET_FILE_DIR:campaign_map>")
endif()

include(progress.cmake)
