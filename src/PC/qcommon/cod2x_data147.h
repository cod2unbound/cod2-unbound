#ifndef COD2X_DATA147_H
#define COD2X_DATA147_H

enum {
    COD2X_DATA_BOARD, COD2X_DATA_PROGRESS, COD2X_DATA_FOOTER, COD2X_DATA_TABLE,
    COD2X_DATA_ACTIONS, COD2X_DATA_ACTION_STATES, COD2X_DATA_TEAMS, COD2X_DATA_COLORS,
    COD2X_DATA_HISTORY, COD2X_DATA_FIRST_SNAPSHOT, COD2X_DATA_COUNT = 19,
    COD2X_DATA_LIMIT = 40000, COD2X_DATA_PART = 900,
    COD2X_DATA_PARTS = (COD2X_DATA_LIMIT + COD2X_DATA_PART - 1) / COD2X_DATA_PART
};

typedef struct {
    int version, base, pending, next, parts, size;
    unsigned short length[COD2X_DATA_PARTS];
    char text[COD2X_DATA_LIMIT + 1], delta[COD2X_DATA_LIMIT + 1];
} Cod2xDataChannel;

typedef struct {
    Cod2xDataChannel channel[COD2X_DATA_COUNT];
} Cod2xDataState;

void CL_Cod2xDataSave(Cod2xDataState *state);
void CL_Cod2xDataRestore(const Cod2xDataState *state);
void CL_Cod2xDataEmit(void (*emit)(const char *, void *), void *context);
void CL_Cod2xDataReset(void);
int CL_Cod2xAllowIcon(const char *name);
int CL_Cod2xDataReceive(const char *command);
const char *CL_Cod2xDataText(int channel, int *version);
int CL_Cod2xPlayerColor(int slot, float *rgb);

#endif
