# mapplan: a map from above, as JSON (tools/mapplan), for the recordings in Library. A program of its own, because a
# map can come from a stranger: it is read outside the game and with fewer rights. zlib is the system's own.
function(cod2_add_mapplan)
  add_executable(cod2_mapplan
    tools/mapplan/mapplan.c tools/mapplan/map_plan.c tools/mapplan/archive.c tools/demofacts/confined.c)
  set_target_properties(cod2_mapplan PROPERTIES OUTPUT_NAME mapplan C_STANDARD 11
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  target_compile_options(cod2_mapplan PRIVATE -fno-strict-aliasing -fwrapv -fstack-protector-strong ${ARGN})
  if(NOT EMSCRIPTEN)
    target_link_libraries(cod2_mapplan PRIVATE ZLIB::ZLIB m)
  endif()
endfunction()

# The same program for the launcher's page, beside demofacts.js. The browser has no zlib, so it takes the game's.
function(cod2_add_web_mapplan)
  cod2_add_mapplan(-Os -w)
  foreach(name adler32 infblock infcodes inffast inflate inftrees infutil zutil)
    target_sources(cod2_mapplan PRIVATE ${COD2_SRC_DIR}/PC/zlib/${name}.c)
  endforeach()
  target_include_directories(cod2_mapplan PRIVATE ${COD2_SRC_DIR}/PC/zlib)
  target_link_options(cod2_mapplan PRIVATE -Os
    -sMODULARIZE=1 -sEXPORT_NAME=mapplan -sENVIRONMENT=worker -sDYNAMIC_EXECUTION=0
    -sINVOKE_RUN=0 -sEXPORTED_RUNTIME_METHODS=callMain,FS,WORKERFS -sFORCE_FILESYSTEM=1 -lworkerfs.js
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=512MB -sSTACK_SIZE=1MB)
  set_target_properties(cod2_mapplan PROPERTIES SUFFIX ".js")
  add_dependencies(cod2 cod2_mapplan)
endfunction()
