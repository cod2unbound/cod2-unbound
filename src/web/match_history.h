#ifndef COD2_WEB_MATCH_HISTORY_H
#define COD2_WEB_MATCH_HISTORY_H

#include <stdio.h>

/* Writes main/stats/matches.jsonl in the player's folder anew. The writer gets the old history (NULL when there is
 * none) and the new file, and answers whether the new one is complete. */
void Web_RewriteMatchHistory(const char *home, int (*writeHistory)(FILE *, FILE *, const char *), const char *reason);

#endif
