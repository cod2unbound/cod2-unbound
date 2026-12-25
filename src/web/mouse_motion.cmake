# SDL owns input in both the page and worker clients.
target_sources(cod2 PRIVATE src/web/mouse_motion.c)
target_link_options(cod2 PRIVATE
  -Wl,--wrap=SDL_ResetKeyboard
  -Wl,--wrap=emscripten_set_mousemove_callback_on_thread
  -Wl,--wrap=SDL_SendMouseMotion)
