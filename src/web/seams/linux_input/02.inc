/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
            SDL_Window *window = SDL_GetWindowFromID(ev.motion.windowID);
            int width = 0, height = 0, x, y;
            if (window) SDL_GetWindowSize(window, &width, &height);
            MacInput_RenderToUI(ev.motion.x, ev.motion.y, width, height, &x, &y);
            CL_MouseEventAbsolute(x, y, ev.motion.xrel, ev.motion.yrel);
