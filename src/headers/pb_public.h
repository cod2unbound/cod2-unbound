#ifndef PB_PUBLIC_H
#define PB_PUBLIC_H

#include "cod2_feature_config.h"

/* What the player reads where PunkBuster comes up: these builds have none. A server that needs it
 * sends its own sentence, which starts with PB_REFUSAL and tells the player to enable PunkBuster. */
#define PB_REFUSAL "PunkBuster must be Enabled"
#define PB_SERVER_NEEDS "This server needs PunkBuster"
#define PB_SERVER_REFUSES \
    "It lets nobody in without PunkBuster, and this game does not include it. " \
    "There is nothing you can turn on. Choose another server."
#define PB_UNAVAILABLE "This game does not include PunkBuster. Choose a server that does not need it."

#if COD2_FEATURE_PUNKBUSTER

void PbClientInitialize(void *param);
void PbServerInitialize(void);
void PbClientProcessEvents(void);
void PbServerProcessEvents(void);
void EnablePbCl(void);
void DisablePbCl(void);
void EnablePbSv(void);
void DisablePbSv(void);

const char *PB_BuildAuthToken(void);

int  PB_HandleClientOobPacket(const void *from, void *msg);
int  PB_HandleServerOobPacket(const void *from, void *msg);
void PB_DropClient(int clientNum, const char *reason);

#else

static inline void PbClientInitialize(void *param) { (void)param; }
static inline void PbServerInitialize(void) {}
static inline void PbClientProcessEvents(void) {}
static inline void PbServerProcessEvents(void) {}
static inline void EnablePbCl(void) {}
static inline void DisablePbCl(void) {}
static inline void EnablePbSv(void) {}
static inline void DisablePbSv(void) {}
static inline const char *PB_BuildAuthToken(void) { return ""; }
static inline int  PB_HandleClientOobPacket(const void *from, void *msg) { (void)from; (void)msg; return 0; }
static inline int  PB_HandleServerOobPacket(const void *from, void *msg) { (void)from; (void)msg; return 0; }
static inline void PB_DropClient(int clientNum, const char *reason) { (void)clientNum; (void)reason; }

#endif

static inline const char *Com_GetPunkBusterAuthToken(void)
{
#if COD2_FEATURE_PUNKBUSTER
    return PB_BuildAuthToken();
#elif COD2_IS_PATCH_13
    return "";
#else
    return (const char *)0;
#endif
}

#endif
