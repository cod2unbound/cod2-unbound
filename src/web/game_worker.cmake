# Include the transport in the verified script for both game and host sockets.
set(transport "${COD2_SRC_DIR}/web/game_transport.js")
set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS "${transport}")
target_sources(cod2 PRIVATE src/web/canvas_size.c)
target_link_options(cod2 PRIVATE --pre-js "${transport}"
  -Wl,--wrap=emscripten_get_element_css_size)
