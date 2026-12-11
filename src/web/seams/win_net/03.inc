/* Included by src/PC/win32/win_net.c in the browser build (COD2_HOSTED). */
    memset(net_from, 0, sizeof(*net_from));
    int size = Web_ReadDatagram(net_message->data, net_message->maxsize, net_from->ip, &net_from->port);
    if (!size) return 0;
    net_from->type = NA_IP;
    net_message->readcount = 0;
    net_message->cursize = size;
    return 1;
