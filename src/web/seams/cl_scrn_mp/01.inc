/* Included by src/PC/client_mp/cl_scrn_mp.c in the browser build (COD2_HOSTED). */
        extern int Host_PageHidden(void);
        extern int Host_MenuFrameReady(void);
        if (cs == CA_DISCONNECTED && !clc_check->demoplaying && !Host_MenuFrameReady())
            return;
        if (cs == CA_ACTIVE && !clc_check->demoplaying && cl_check->cgameInitialized &&
            Host_PageHidden()) {
            /* Use the same snapshot-only frame as a fullscreen menu, before
             * BeginFrame. The no-render path returns before CL_Input, so it
             * still needs one move packet to acknowledge the latest snapshot. */
            CL_ResetSkeletonCache(0);
            if (!CG_DrawActiveFrame(cl_check->serverTime, 0, 0, 0, 0))
                CL_SendCmdInternal();
            return;
        }
