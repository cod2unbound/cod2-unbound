#ifndef WWW_DOWNLOAD_H
#define WWW_DOWNLOAD_H

#include "cod2_feature_config.h"

typedef enum {
    DL_STATUS_IDLE,
    DL_STATUS_IN_PROGRESS,
    DL_STATUS_DONE,
    DL_STATUS_FAILED,
    DL_STATUS_CANCELLED
} dlStatus_t;

#ifdef __EMSCRIPTEN__
/* The game connection installs archives even without HTTP redirects. */
int        DL_DownloadBlock(int wire, int expected);
int        DL_ArchivesChanged(int clear);
int        DL_CanRetryFromServer(void);
int        DL_InstallArchive(const char *source, const char *destination);
#endif

#if COD2_FEATURE_WWW_DOWNLOAD

void       DL_InitDownload(void);

int        DL_BeginDownload(const char *localName, const char *remoteUrl, int checksum);
void       DL_DownloadLoop(void);
void       DL_CancelDownload(void);
int        DL_InProgress(void);
int        DL_DLIsMotd(void);
dlStatus_t DL_GetStatus(void);
#if defined(COD2_X64)
/* Why the last server download failed, in plain words; empty when not known. */
const char *DL_FailureReason(void);
/* Not 0 when the last download failed on this computer, where the game server
   sending the file would fail too. */
#define DL_NOT_WRITABLE 1
#define DL_NO_ROOM 2
int DL_FailureIsLocal(void);
#endif

#else

static inline void       DL_InitDownload(void) {}
static inline int        DL_BeginDownload(const char *l, const char *u, int c) { (void)l; (void)u; (void)c; return 0; }
static inline void       DL_DownloadLoop(void) {}
static inline void       DL_CancelDownload(void) {}
static inline int        DL_InProgress(void) { return 0; }
static inline int        DL_DLIsMotd(void) { return 0; }
static inline dlStatus_t DL_GetStatus(void) { return DL_STATUS_IDLE; }
#if defined(COD2_X64)
static inline const char *DL_FailureReason(void) { return ""; }
#define DL_NO_ROOM 2
static inline int DL_FailureIsLocal(void) { return 0; }
#endif

#endif

#endif
