/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
#if COD2_CODX && COD2_FEATURE_SCRIPT_HTTP
        extern void GScr_Cod2xHttpFrame(void);
        GScr_Cod2xHttpFrame();
#endif
        int event = atomic_exchange(&webConnectionEvent, 0);
        if (event) {
            extern void CL_Disconnect(void);
            webConnectionEventHandled = 1;
            if (event & 2)
                CL_Disconnect();
            else
                Com_Error(1, "EXE_SERVER_DISCONNECTED");
        }
