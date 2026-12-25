/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
#if COD2_CODX && COD2_FEATURE_SCRIPT_NET
        extern void GScr_Cod2xHttpFrame(void);
        extern void GScr_Cod2xWebSocketFrame(void);
        extern void SV_Cod2xMatchFrame(void);
        GScr_Cod2xHttpFrame();
        GScr_Cod2xWebSocketFrame();
        SV_Cod2xMatchFrame();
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
        extern const char *Web_JoinRefusal(void);
        const char *refusal = Web_JoinRefusal();
        if (refusal) Com_Error(1, "%s", refusal);
