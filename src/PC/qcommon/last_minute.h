#ifndef COD2_LAST_MINUTE_H
#define COD2_LAST_MINUTE_H

/* What the game did in its last minute, for a problem report. The record is lines of
 * fixed words and numbers in memory of a fixed size. It never holds a name, a text of a
 * server or a script, an address, a path or a setting's value. It goes to a file only
 * when a connection, a script or the game itself ends with an error, or when the game hangs. */
void LastMinute_Init(void);
void LastMinute_Frame(int now, int rawMsec);
void LastMinute_MapLoad(void);
void LastMinute_Snapshot(int ping, int pingMeasured);
void LastMinute_Packet(int dropped);
/* The reason a server gives when it drops the player, before it is translated. */
void LastMinute_ServerReason(const char *reason);
void LastMinute_Error(int code, const char *message);
/* From a crash handler: writes lines that are ready, asks for no memory, formats nothing. */
void LastMinute_Crash(void);
/* The same from the freeze watch, while the game may go on. */
void LastMinute_Freeze(void);
/* The ready lines as one text; its length, or 0 when there is nothing to keep. */
int LastMinute_Text(char *out, int size, int crashed);

#endif
