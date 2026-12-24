/* Included by src/PC/win32/win_net.c in the browser build (COD2_HOSTED). */
    static const byte authorizeIP[4] = {192, 0, 2, 2};
    if (to.type != NA_IP || length <= 0 || length > 65507) return 0;
    if (Web_MakingGoodbye()) {
        /* One in pieces, with the sign bit set, is of no use: the relay keeps one packet. */
        if (*(const int *)data >= 0) Web_GoodbyeLeft(Web_LeaveGoodbye(data, length));
        return 1;
    }
    if (to.port == htons(20700) && !memcmp(to.ip, authorizeIP, sizeof(authorizeIP)))
        return Web_SendDatagram(data, length, 1);
    return Web_SendPeerDatagram(data, length, to.ip, &to.port);
