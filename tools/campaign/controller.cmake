# The launcher controller reads only local game archives. Its data
# converters are checked against the developer tools independently.
if(NOT EMSCRIPTEN)
  add_library(campaign_catalogue OBJECT controller/archive.c controller/pack_files.c
    ${pc}/zlib/unzip.c ${root}/tools/shadergen/sha256.c)
  campaign_settings(campaign_catalogue)
  target_link_libraries(campaign_catalogue PUBLIC ${campaign_zlib})
  set(campaign_records controller/scripts.c controller/records.c controller/models.c
    controller/equipment.c controller/events.c controller/sounds.c controller/sight.c)
  if(BUILD_TESTING AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    function(campaign_conversion_test section)
      campaign_target(campaign_${section}_test controller/${section}_test.c ${ARGN})
      target_link_libraries(campaign_${section}_test PRIVATE campaign_catalogue)
      if(NOT CMAKE_CROSSCOMPILING)
        add_test(NAME ${section} COMMAND "${Python3_EXECUTABLE}" -B
          "${CMAKE_CURRENT_SOURCE_DIR}/controller/${section}_test.py" "$<TARGET_FILE:campaign_${section}_test>")
      endif()
    endfunction()
    campaign_conversion_test(archive)
    campaign_conversion_test(stages controller/stages.c progress.c save.c)
    campaign_conversion_test(records controller/records.c controller/equipment.c
      controller/events.c controller/sounds.c controller/sight.c save.c)
    campaign_conversion_test(models controller/records.c controller/models.c save.c)
    campaign_conversion_test(scripts ${campaign_records} save.c)
  endif()
endif()
