#ifndef COD2_MATCH_SUMMARY_H
#define COD2_MATCH_SUMMARY_H

#if defined(COD2_X64) || COD2_HOSTED
void MatchSummary_Init(void);
void MatchSummary_Frame(int rawMsec, int frameBudgetMsec, int capFPS);
void MatchSummary_Snapshot(int ping, int pingMeasured, int intermission);
void MatchSummary_Packet(int dropped);
void MatchSummary_Finish(const char *reason);
/* Bit 0: the game's window is on screen; bit 1: it has the keyboard. -1 where the platform does not say. */
int MatchSummary_Window(void);
#endif

#endif
