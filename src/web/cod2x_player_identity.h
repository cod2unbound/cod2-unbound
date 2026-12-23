#ifndef COD2X_PLAYER_IDENTITY_H
#define COD2X_PLAYER_IDENTITY_H

/* A page cannot read a machine's serial numbers, so a browser player's CoD2x
 * identity belongs to the player key: the same key gives the same value in every
 * browser and on every computer, and clearing the site changes nothing.
 *
 *   digest   = SHA-256 of "CoD2 Unbound browser identity 1", a line end, and the
 *              key's 16 letters and digits in capitals
 *   cl_hwid2 = "c0d2eb" and the first 13 bytes of the digest in lowercase hex
 *   cl_hwid  = the next 4 bytes, highest first, without the top bit; 1 for 0
 *
 * The start is a mark on purpose: a server can see a browser player and never
 * takes the value for a machine's. The relay works out the same value from the
 * player's own authorization packet (tools/web/game_relay.py).
 *
 * Returns 0 and an empty id when key does not hold 16 letters and digits. */
int Cod2x_WebPlayerIdentity(const char *key, char id[33], int *shortId);

#endif
