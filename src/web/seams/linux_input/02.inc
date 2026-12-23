/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
            extern void Com_Printf(const char *format, ...);
            if (webMouseDebug && webMouseDebug->current.enabled && (ev.motion.xrel || ev.motion.yrel))
                Com_Printf("Mouse move offset: (%d %d) (source: system)\n", ev.motion.xrel, ev.motion.yrel);
            /* CoD2x stops both menu and view motion, keeping buttons and capture. */
            if (webMouseEnabled && !webMouseEnabled->current.enabled)
                break;
#endif
            SDL_Window *window = SDL_GetWindowFromID(ev.motion.windowID);
            int width = 0, height = 0, x, y;
            if (window) SDL_GetWindowSize(window, &width, &height);
            MacInput_RenderToUI(ev.motion.x, ev.motion.y, width, height, &x, &y);
#if COD2_HOSTED
            /* Over a recording the free mouse is the bar's pointer: its place counts, not its way there. */
            if (Host_RecordingPlays() && !Host_RecordingWantsMouse())
                ev.motion.xrel = ev.motion.yrel = 0;
#endif
            CL_MouseEventAbsolute(x, y, ev.motion.xrel, ev.motion.yrel);
