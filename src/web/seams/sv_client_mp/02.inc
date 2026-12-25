/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
    /* A silent key server keeps new players out for 20 minutes after its last word, and each of them
       for seven seconds, as on the Mac. A relay for the home network never passes the question on.
       Nobody would ever answer there, so it holds a player for five seconds only. */
    extern int Web_KeyServerInReach(void);
    int inReach = Web_KeyServerInReach();
    if ((inReach && svsLocal->time - svsLocal->sv_lastTimeMasterServerCommunicated <= 1200000) ||
        svsLocal->time - challenge->firstTime <= (inReach ? 7000 : 5000) || NET_CompareAdr(from, *SV_MasterAddress())) {
        /* As the other builds do. The relay passes on only what can be a hash, and it gives players in other
           browsers, who all have its address, a number of their own by it. */
        const char *hash = SV_Cmd_Argc() == 3 ? SV_Cmd_Argv(2) : "";
        size_t length = strspn(hash, "0123456789abcdefABCDEF");
        if (!length || length > 32 || hash[length])
            hash = NULL;
        SV_AuthorizeRequest(from, challenge->challenge, hash);
        return;
    }
