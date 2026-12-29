# Both the standalone probe and the optional native subdirectory declare
# the map worker. Tests are registered only by the standalone project.
target_sources(campaign_vm PRIVATE save.c save_fields.c)
target_link_libraries(campaign_vm PRIVATE ${campaign_zlib})
target_sources(campaign_map PRIVATE "${root}/tools/shadergen/sha256.c" save.c save_fields.c save_worker.c save_world.c save_input.c save_native.c)
target_link_libraries(campaign_map PRIVATE campaign_vm ${campaign_zlib})

function(campaign_save_tests)
  campaign_target(campaign_input_test save.c save_fields.c save_input.c save_input_test.c)
  target_link_libraries(campaign_input_test PRIVATE ${campaign_zlib})
  add_test(NAME checkpoint_inputs COMMAND campaign_input_test)
  campaign_target(campaign_save_test save.c save_test.c)
  target_link_libraries(campaign_save_test PRIVATE ${campaign_zlib})
  add_test(NAME checkpoint_storage COMMAND campaign_save_test)
  add_test(NAME checkpoint_replay COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/save_replay_test.py" "$<TARGET_FILE_DIR:campaign_map>")
endfunction()
