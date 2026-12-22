# demofacts: what happens in a recording, as JSON (tools/demofacts). A program of its own over the
# engine's message code, so that a stranger's file is read outside the game and with fewer rights.
# Included by the native builds; one program reads recordings of both editions.
function(cod2_add_demofacts)
  add_executable(cod2_demofacts
    tools/demofacts/demofacts.c tools/demofacts/engine_parts.c
    src/PC/qcommon/demo_facts.c src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c)
  set_target_properties(cod2_demofacts PROPERTIES OUTPUT_NAME demofacts C_STANDARD 11
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  target_include_directories(cod2_demofacts PRIVATE ${COD2_SRC_DIR} ${COD2_SRC_DIR}/headers ${CMAKE_SOURCE_DIR})
  target_compile_options(cod2_demofacts PRIVATE -fcommon -fno-strict-aliasing -fwrapv
    -fstack-protector-strong ${COD2_WNO} ${ARGN})
endfunction()
