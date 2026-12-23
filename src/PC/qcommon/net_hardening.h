#ifndef COD2_NET_HARDENING_H
#define COD2_NET_HARDENING_H

#include "cod2_feature_config.h"

/* Memory-safety bounds on untrusted network input. Native builds always apply
 * them; legacy builds keep their original code unless hardening is enabled. */
#if defined(COD2_X64) || COD2_FEATURE_NET_HARDENING
#    define COD2_NET_BOUNDS 1
#else
#    define COD2_NET_BOUNDS 0
#endif

/* Checks on names, numbers and passwords that arrive from the network. The
 * original game lacks them; every build applies them (net_hardening.c). */

#ifndef COD2_NET_HARDENING_NEED_NETADR
struct netadr_t;
#endif

/* A relative file name with no drive, no parent or current-folder part and no
 * control character. With require_iwd_ext it must also end in ".iwd". */
int NetHardening_ValidDownloadName(const char *name, int require_iwd_ext);

/* The name is "<entry>.iwd" for an entry of the space-separated
 * sv_referencedIwdNames list, and not a server-only "_svr_" IWD. */
int NetHardening_ReferencedIwd(const char *name, const char *referencedNames);

/* An http, https or ftp address, the schemes a 1.3 download redirect uses. */
int NetHardening_ValidUrl(const char *url);

/* True when acknowledge lies in the window of reliable commands the server
 * still holds for the client: sequence - 127 to sequence. */
int NetHardening_ReliableAckInWindow(int sequence, int acknowledge);

/* Compares a password in time that does not depend on where the two differ.
 * An empty expected password never matches. */
int NetHardening_PasswordMatches(const char *given, const char *expected);

/* 16 hexadecimal digits made up once per start of the program, from the system's
 * random source only; empty when that gives nothing. A server sends it with its
 * answer to a query, so a player's local list can tell that two answers come
 * from one server. It says nothing about the server. */
const char *NetHardening_RunValue(void);

int NetHardening_SVC_RateLimit(int nowMsec);
int NetHardening_SVC_RateLimitAddress(struct netadr_t from, int nowMsec);

#endif
