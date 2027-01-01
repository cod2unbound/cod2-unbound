# Use the same menu parser and in-memory UI services as the headless UI tests.
if(EXISTS "${root}/tests/lp64/ui/menufiles.c")
  set(campaign_ui progress_menu.c
    ${pc}/ui_mp/ui_shared_mp.c ${pc}/ui/ui_shared_obj.c ${pc}/ui/ui_utils.c
    ${pc}/botlib/l_precomp.c ${pc}/botlib/l_script.c ${pc}/universal/dvar.c
    ${pc}/universal/q_shared.c ${pc}/universal/q_parse.c ${pc}/universal/com_shared.c)
  campaign_target(campaign_menu ${campaign_ui})
endif()
campaign_target(campaign_progress progress_worker.c progress.c save.c)
target_link_libraries(campaign_progress PRIVATE ${campaign_zlib})
if(BUILD_TESTING AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  add_test(NAME progress COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/progress_test.py" "$<TARGET_FILE_DIR:campaign_progress>")
endif()

include(controller.cmake)
