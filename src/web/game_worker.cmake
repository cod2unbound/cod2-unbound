# Include the transport in the verified script for both game and host sockets.
set(transport "${COD2_SRC_DIR}/web/game_transport.js")
set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS "${transport}")
target_sources(cod2 PRIVATE src/web/canvas_size.c)
target_link_options(cod2 PRIVATE --pre-js "${transport}"
  -Wl,--wrap=emscripten_get_element_css_size)

# export-begin: codx
if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  # The page services both transports while the worker runs game callbacks.
  set_source_files_properties(
    src/PC/game_mp/g_cod2x_script.c src/PC/qcommon/cod2x_json.c
    src/PC/server_mp/cod2x_match.c PROPERTIES HEADER_FILE_ONLY FALSE)
  target_compile_definitions(cod2 PRIVATE COD2_FEATURE_SCRIPT_NET=1)
  foreach(protocol IN ITEMS http websocket)
    target_sources(cod2 PRIVATE src/web/cod2x_script_${protocol}.c)
    set(script_lib "${COD2_SRC_DIR}/web/cod2x_script_${protocol}.js")
    set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS "${script_lib}")
    target_link_options(cod2 PRIVATE "SHELL:--js-library '${script_lib}'")
  endforeach()
endif()
# export-end
