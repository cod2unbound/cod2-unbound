# demofacts: what happens in a recording, as JSON (tools/demofacts). A program of its own over the
# engine's message code, so that a stranger's file is read outside the game and with fewer rights.
# Included by the native builds and the browser's; one program reads recordings of both editions.
function(cod2_add_demofacts)
  add_executable(cod2_demofacts
    tools/demofacts/demofacts.c tools/demofacts/confined.c tools/demofacts/engine_parts.c
    src/PC/qcommon/demo_facts.c src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c)
  set_target_properties(cod2_demofacts PROPERTIES OUTPUT_NAME demofacts C_STANDARD 11
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  target_include_directories(cod2_demofacts PRIVATE ${COD2_SRC_DIR} ${COD2_SRC_DIR}/headers ${CMAKE_SOURCE_DIR})
  if(NOT EMSCRIPTEN) # the linker for wasm has no common symbols
    target_compile_options(cod2_demofacts PRIVATE -fcommon)
  endif()
  target_compile_options(cod2_demofacts PRIVATE -fno-strict-aliasing -fwrapv
    -fstack-protector-strong ${COD2_WNO} ${ARGN})
endfunction()

# export-begin: app
# The same program for the launcher's page: demofacts.js, which a worker loads, and demofacts.wasm. The recording is
# read from the player's file itself (WORKERFS), and nothing here makes code from text, which the page forbids.
function(cod2_add_web_demofacts)
  cod2_add_demofacts(-UCOD2_CODX -Os -w)
  # The desktop's reading of a recording, whatever the game beside it is built with, so both editions carry one file.
  target_compile_definitions(cod2_demofacts PRIVATE COD2_X64=1)
  target_link_options(cod2_demofacts PRIVATE -Os
    -sMODULARIZE=1 -sEXPORT_NAME=demofacts -sENVIRONMENT=worker -sDYNAMIC_EXECUTION=0
    -sINVOKE_RUN=0 -sEXPORTED_RUNTIME_METHODS=callMain,FS,WORKERFS -sFORCE_FILESYSTEM=1 -lworkerfs.js
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=512MB -sSTACK_SIZE=1MB)
  set_target_properties(cod2_demofacts PROPERTIES SUFFIX ".js")
  add_dependencies(cod2 cod2_demofacts)
endfunction()
# export-end
