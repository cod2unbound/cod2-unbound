/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
    /* SDL delivers browser input. The second queue below belongs to X11. */
    SDL_PumpInputEvents();
#if COD2_FEATURE_GAMEPAD
    CL_Gamepad_Frame();
#endif
