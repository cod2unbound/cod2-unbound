/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
        int event = atomic_exchange(&webConnectionEvent, 0);
        if (event) {
            extern void CL_Disconnect(void);
            webConnectionEventHandled = 1;
            if (event & 2)
                CL_Disconnect();
            else
                Com_Error(1, "EXE_SERVER_DISCONNECTED");
        }
