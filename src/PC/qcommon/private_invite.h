#ifndef PRIVATE_INVITE_H
#define PRIVATE_INVITE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A fresh invitation identifies one group on a running server. It never
 * substitutes for normal admission or a server password. */
static inline int Invite_Valid(const char *id)
{
    return id && strlen(id) == 32 && strspn(id, "0123456789abcdef") == 32;
}

#if defined(DEDICATED)
/* Owned by the server thread. Every admission, including slot reuse and
 * reconnect, replaces membership. Ordinary map changes keep the slots. */
static struct {
    char id[33];
    unsigned char guest[64];
} sv_invitation;
#else
/* Scope the invitation to the exact numeric endpoint from the join sheet.
 * Keeping it out of userinfo avoids forwarding it to mods and other players.
 * An older server won't recognise the verb and cannot admit a direct join. */
static inline int Invite_Connect(char *packet, int length, size_t capacity, netadr_t to)
{
    const char *choice = getenv("COD2_PRIVATE_INVITE");
    if (!choice || !*choice)
        return length;
    char address[32];
    int n = snprintf(address, sizeof(address), "%u.%u.%u.%u:%u/", to.ip[0], to.ip[1], to.ip[2], to.ip[3],
                     (unsigned)((to.port >> 8) | ((to.port & 255) << 8)));
    if (to.type != NA_IP || n <= 0 || (size_t)n >= sizeof(address) || strncmp(choice, address, (size_t)n))
        return length;
    if (!Invite_Valid(choice + n) || length < 10 || (size_t)length + 34 > capacity)
        return 0;
    memcpy(packet, "invited", 7);
    packet[length] = ' ';
    memcpy(packet + length + 1, choice + n, 33);
    return length + 33;
}
#endif
#endif
