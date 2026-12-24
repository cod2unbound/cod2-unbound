/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
    /* A silent key server keeps new players out for 20 minutes after its last word, and each of them
       for seven seconds, as on the Mac. A relay for the home network never passes the question on.
       Nobody would ever answer there, so it holds a player for five seconds only. */
    extern int Web_KeyServerInReach(void);
    int inReach = Web_KeyServerInReach();
    if ((inReach && svsLocal->time - svsLocal->sv_lastTimeMasterServerCommunicated <= 1200000) ||
        svsLocal->time - challenge->firstTime <= (inReach ? 7000 : 5000) || NET_CompareAdr(from, *SV_MasterAddress())) {
        SV_AuthorizeRequest(from, challenge->challenge, NULL);
        return;
    }
