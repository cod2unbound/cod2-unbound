#include "cod2_platform.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#include "last_minute.h"
#include "match_summary.h"
#include "common_types.h"
#include "cod2_host.h"
#include <time.h>
#if COD2_WINDOWS_NATIVE
#include "win32/win_files.h"
#elif !COD2_HOSTED
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

extern clientConnection_t clientConnections[1];
extern clientStatic_t cls;
extern const clientActive_t *cl;
extern LegacyHacks *legacyHacks;
extern int Sys_Milliseconds(void);

enum {
    MINUTE_LINES = 256, MINUTE_WIDTH = 160, MINUTE_MSEC = 60000,
    MINUTE_CONNECTION_MSEC = 10000, MINUTE_SLOW_MSEC = 100,
    MINUTE_LATE_MSEC = 50, MINUTE_FILES = 5,
    MINUTE_PLAYING = CA_ACTIVE + 1 /* a recording */
};

/* `stamp` is 0 while a line is being written and another number each time it is ready. Who reads
 * takes a copy and looks at the stamp before and after, so a line that a crash cut short, or that
 * the game writes again while the freeze watch reads, is left out. */
typedef struct {
    unsigned stamp;
    int time, length;
    char text[MINUTE_WIDTH];
} MinuteLine;

static MinuteLine lines[MINUTE_LINES];
static unsigned lineCount;
/* The top of the file: kept up to date, because the crash handler cannot make them. */
static MinuteLine startLine, stateLine, frameLine;
static unsigned stamps;
static int recording, startTime, lastTime, fatalSaved;

static const char *const stateNames[MINUTE_PLAYING + 1] = {
    "disconnected", "cinematic", "logo", "connecting", "challenging",
    "connected", "loading", "primed", "active", "playing-recording"
};

static struct {
    int state, second, mapLoad;
    int slowCount, slowLongest;
    int players, joined, left;
    int downloading, web, bytes, size;
} now;

/* The ten seconds that the next connection line is about. */
static struct {
    int began, snapshots, late, dropped, clock, pingSum, pings;
    int arrived; /* when the last snapshot came; 0 before the first */
} span;

static int serverReason;

/* ---- lines ---- */

static void Line_Text(MinuteLine *line, const char *text)
{
    while (*text && line->length < MINUTE_WIDTH - 1)
        line->text[line->length++] = *text++;
}

static void Line_Number(MinuteLine *line, int value)
{
    char digits[12];
    int count = 0;
    unsigned rest = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    if (value < 0)
        Line_Text(line, "-");
    do {
        digits[count++] = (char)('0' + rest % 10);
        rest /= 10;
    } while (rest);
    while (count && line->length < MINUTE_WIDTH - 1)
        line->text[line->length++] = digits[--count];
}

/* Milliseconds as seconds with three places. */
static void Line_Seconds(MinuteLine *line, int msec)
{
    if (msec < 0)
        msec = 0;
    Line_Number(line, msec / 1000);
    Line_Text(line, msec % 1000 < 10 ? ".00" : msec % 1000 < 100 ? ".0" : ".");
    Line_Number(line, msec % 1000);
}

static void Line_Field(MinuteLine *line, const char *name, int value)
{
    Line_Text(line, " ");
    Line_Text(line, name);
    Line_Text(line, "=");
    Line_Number(line, value);
}

static void Line_Start(MinuteLine *line)
{
    __atomic_store_n(&line->stamp, 0, __ATOMIC_SEQ_CST);
    line->length = 0;
}

static void Line_End(MinuteLine *line)
{
    line->text[line->length++] = '\n';
    __atomic_store_n(&line->stamp, __atomic_add_fetch(&stamps, 1, __ATOMIC_SEQ_CST) | 1u << 31, __ATOMIC_SEQ_CST);
}

static MinuteLine *Minute_Begin(int time, const char *word)
{
    MinuteLine *line = &lines[__atomic_fetch_add(&lineCount, 1, __ATOMIC_SEQ_CST) % MINUTE_LINES];
    Line_Start(line);
    line->time = time;
    Line_Seconds(line, time - startTime);
    Line_Text(line, " ");
    Line_Text(line, word);
    return line;
}

/* ---- what happened ---- */

static void Minute_ConnectionStarts(int time)
{
    const int arrived = span.arrived;
    memset(&span, 0, sizeof(span));
    span.began = time;
    span.clock = cl->serverTimeDelta;
    span.arrived = arrived;
}

static void Minute_Connection(int time)
{
    const int length = time - span.began;
    MinuteLine *line;
    if (span.snapshots && length >= 1000) {
        const int rate = (int)((long long)span.snapshots * 10000 / length);
        line = Minute_Begin(time, "connection seconds=");
        Line_Seconds(line, length);
        Line_Field(line, "snapshots", span.snapshots);
        Line_Field(line, "rate", rate / 10);
        Line_Text(line, ".");
        Line_Number(line, rate % 10);
        Line_Field(line, "late", span.late);
        Line_Field(line, "dropped", span.dropped);
        Line_Field(line, "clock", cl->serverTimeDelta - span.clock);
        if (span.pings)
            Line_Field(line, "ping", span.pingSum / span.pings);
        Line_Field(line, "players", now.players);
        Line_End(line);
    }
    Minute_ConnectionStarts(time);
}

/* Once a second, and before an error: what may come in every frame is counted and told in one line. */
static void Minute_Second(int time)
{
    MinuteLine *line;
    now.second = time;
    Line_Start(&frameLine);
    Line_Text(&frameLine, "last frame ");
    Line_Seconds(&frameLine, time - startTime);
    Line_End(&frameLine);
    if (now.slowCount) {
        line = Minute_Begin(time, "slow-frames");
        Line_Field(line, "count", now.slowCount);
        Line_Field(line, "longest", now.slowLongest);
        const int window = MatchSummary_Window();
        if (window >= 0)
            Line_Text(line, window & 1 ? " window=shown" : " window=hidden");
        Line_End(line);
        now.slowCount = now.slowLongest = 0;
    }
    if (now.joined || now.left) {
        line = Minute_Begin(time, "players");
        Line_Field(line, "joined", now.joined);
        Line_Field(line, "left", now.left);
        Line_Field(line, "now", now.players);
        Line_End(line);
        now.joined = now.left = 0;
    }
}

static void Minute_State(int time, int state)
{
    MinuteLine *line;
    if (now.state == CA_ACTIVE)
        Minute_Connection(time);
    line = Minute_Begin(time, "state ");
    Line_Text(line, state >= 0 && state <= MINUTE_PLAYING ? stateNames[state] : "unknown");
    if (state == CA_ACTIVE && now.mapLoad) {
        Line_Field(line, "load", time - now.mapLoad);
        now.mapLoad = 0;
    }
    Line_End(line);
    Line_Start(&stateLine);
    Line_Text(&stateLine, "state ");
    Line_Text(&stateLine, state >= 0 && state <= MINUTE_PLAYING ? stateNames[state] : "unknown");
    Line_Text(&stateLine, " since ");
    Line_Seconds(&stateLine, time - startTime);
    Line_End(&stateLine);
    now.state = state;
    if (state < CA_CONNECTED)
        now.players = now.joined = now.left = now.mapLoad = 0;
    if (state == CA_ACTIVE)
        Minute_ConnectionStarts(time);
    else
        memset(&span, 0, sizeof(span));
}

static void Minute_Download(int time)
{
    const int active = clientConnections[0].downloadName[0] || cls.wwwDlInProgress;
    const int bytes = legacyHacks->cl_downloadCount, size = legacyHacks->cl_downloadSize;
    MinuteLine *line;
    if (!active && !now.downloading)
        return;
    /* A count that goes back is the next file. */
    if (now.downloading && (!active || bytes < now.bytes)) {
        line = Minute_Begin(time, "download end");
        Line_Field(line, "bytes", now.bytes);
        Line_Field(line, "of", now.size);
        Line_End(line);
        now.downloading = now.web = 0;
    }
    if (active && (!now.downloading || (cls.wwwDlInProgress && !now.web))) {
        line = Minute_Begin(time, cls.wwwDlInProgress ? "download web" : "download game");
        Line_End(line);
        now.downloading = 1;
        now.web = cls.wwwDlInProgress != 0;
    }
    now.bytes = active ? bytes : 0;
    now.size = active ? size : 0;
}

void LastMinute_Frame(int time, int rawMsec)
{
    const clientConnection_t *conn = &clientConnections[0];
    const int state = conn->demoplaying ? MINUTE_PLAYING : (int)conn->state;
    if (!recording)
        return;
    lastTime = time;
    if (state != now.state)
        Minute_State(time, state);
    if (rawMsec > MINUTE_SLOW_MSEC) {
        ++now.slowCount;
        if (rawMsec > now.slowLongest)
            now.slowLongest = rawMsec;
    }
    Minute_Download(time);
    if (time - now.second >= 1000 || time < now.second)
        Minute_Second(time);
    if (state == CA_ACTIVE && time - span.began >= MINUTE_CONNECTION_MSEC)
        Minute_Connection(time);
}

void LastMinute_MapLoad(void)
{
    if (!recording || clientConnections[0].demoplaying)
        return;
    lastTime = now.mapLoad = Sys_Milliseconds();
    now.players = now.joined = now.left = 0;
    span.arrived = 0;
    Line_End(Minute_Begin(lastTime, "map load"));
}

void LastMinute_Snapshot(int ping, int pingMeasured)
{
    if (!recording || clientConnections[0].demoplaying)
        return;
    const int time = Sys_Milliseconds(), players = cl->snap.numClients;
    ++span.snapshots;
    if (pingMeasured && ping >= 0) {
        span.pingSum += ping;
        ++span.pings;
    }
    /* Late: it came more than one step of the server after the pace of the one before. */
    if (span.arrived && time - span.arrived - (cl->snap.serverTime - cl->oldSnapServerTime) > MINUTE_LATE_MSEC)
        ++span.late;
    span.arrived = time;
    if (now.players && players > now.players)
        now.joined += players - now.players;
    else if (players < now.players)
        now.left += now.players - players;
    now.players = players;
}

void LastMinute_Packet(int dropped)
{
    if (dropped > 0)
        span.dropped += dropped;
}

/* ---- errors ---- */

/* The texts the game and its servers are known to end a connection with. What is told is the word
 * beside it. Any other text is somebody's own words and is told as "other". */
static const struct { const char *text, *word; } reasons[] = {
    {"", "other"},
    {"EXE_SERVER_DISCONNECTED", "server-closed"}, {"EXE_SERVERQUIT", "server-closed"},
    {"EXE_DISCONNECTED_FROM_SERVER", "left"}, {"EXE_DISCONNECTED", "left"},
    {"EXE_ERR_SERVER_TIMEOUT", "server-silent"}, {"EXE_TIMEDOUT", "timed-out-at-server"},
    {"EXE_PLAYERKICKED", "kicked"}, {"EXE_SERVERISFULL", "server-full"},
    {"EXE_BAD_CHALLENGE", "bad-challenge"}, {"EXE_ERR_CLIENT_CMD_OVERFLOW", "client-commands"},
    {"EXE_SERVERCOMMANDOVERFLOW", "server-commands"}, {"EXE_SERVERMESSAGEOVERFLOW", "server-message"},
    {"EXE_LOSTRELIABLECOMMANDS", "lost-commands"}, {"EXE_UNPURECLIENTDETECTED", "changed-files"},
    {"EXE_CANTAUTODLGAMEIWD", "missing-archive"}, {"EXE_ERR_NOT_FOUND", "missing-file"},
    {"EXE_ERR_INVALID_CD_KEY", "key"}, {"EXE_CDKEYINVALID", "key"},
    {"EXE_ERR_WRONG_MAP_VERSION_NUM", "map-version"},
    {"script runtime error", "script-runtime"}, {"script compile error", "script-compile"},
    {"Download failure", "download"}, {"Could not save", "download"},
    {"Not enough room", "disk-full"}, {"CL_Parse", "bad-message"}
};

static int Minute_Reason(const char *text)
{
    int best = 0;
    size_t longest = 0;
    if (*text == '\x15')
        ++text;
    for (int i = 1; i < (int)(sizeof(reasons) / sizeof(reasons[0])); ++i) {
        const size_t length = strlen(reasons[i].text);
        if (length > longest && !strncmp(text, reasons[i].text, length)) {
            best = i;
            longest = length;
        }
    }
    return best;
}

void LastMinute_ServerReason(const char *reason)
{
    serverReason = Minute_Reason(reason);
}

#if !COD2_WINDOWS_NATIVE && !COD2_HOSTED
static int recordFolder = -1;
#endif
static unsigned recordFile;

static const char *const fileNames[MINUTE_FILES] = {
    "last-minute-1.log", "last-minute-2.log", "last-minute-3.log", "last-minute-4.log", "last-minute-5.log"
};

/* The first file is one that is not there, or the oldest. The others follow in turn. */
static unsigned Minute_FirstFile(void)
{
#if COD2_WINDOWS_NATIVE
    return (unsigned)Win_OldestRecord();
#elif !COD2_HOSTED
    struct stat status;
    time_t oldest = 0;
    unsigned found = 0;
    for (unsigned i = 0; i < MINUTE_FILES; ++i) {
        if (fstatat(recordFolder, fileNames[i], &status, AT_SYMLINK_NOFOLLOW))
            return i;
        if (!i || status.st_mtime < oldest) {
            oldest = status.st_mtime;
            found = i;
        }
    }
    return found;
#else
    return 0;
#endif
}

typedef void MinuteKeep(void *to, const char *text, int length);

static void Minute_Line(const MinuteLine *line, int recent, MinuteKeep *keep, void *to)
{
    const unsigned stamp = __atomic_load_n(&line->stamp, __ATOMIC_SEQ_CST);
    const MinuteLine copy = *line;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (stamp && stamp == __atomic_load_n(&line->stamp, __ATOMIC_SEQ_CST) && copy.length > 0 &&
        copy.length <= MINUTE_WIDTH && (!recent || lastTime - copy.time <= MINUTE_MSEC))
        keep(to, copy.text, copy.length);
}

/* The ready lines in their order. `keep` copies or writes one of them; nothing here formats or waits. */
static void Minute_Each(MinuteKeep *keep, void *to, const char *ending)
{
    static const char title[] = "The last minute of the game, form 1\n"
#if defined(COD2_CODX) && COD2_CODX
        "edition cod2x\n";
#else
        "edition original\n";
#endif
    const unsigned end = __atomic_load_n(&lineCount, __ATOMIC_SEQ_CST);
    keep(to, title, sizeof(title) - 1);
    Minute_Line(&startLine, 0, keep, to);
    Minute_Line(&stateLine, 0, keep, to);
    Minute_Line(&frameLine, 0, keep, to);
    for (unsigned i = end > MINUTE_LINES ? end - MINUTE_LINES : 0; i < end; ++i)
        Minute_Line(&lines[i % MINUTE_LINES], 1, keep, to);
    if (ending)
        keep(to, ending, (int)strlen(ending));
}

typedef struct { char *text; int length, size; } MinuteText;

static void Minute_Copy(void *to, const char *text, int length)
{
    MinuteText *out = to;
    if (length > out->size - 1 - out->length)
        return;
    memcpy(out->text + out->length, text, length);
    out->length += length;
}

int LastMinute_Text(char *out, int size, int crashed)
{
    MinuteText text = {out, 0, size};
    if (!recording || (crashed && fatalSaved))
        return 0;
    Minute_Each(Minute_Copy, &text, crashed ? "crash\n" : NULL);
    out[text.length] = '\0';
    return text.length;
}

#if !COD2_HOSTED
static void Minute_Write(void *to, const char *text, int length)
{
#if COD2_WINDOWS_NATIVE
    Win_WriteRecord(to, text, length);
#else
    const ssize_t written = write(*(int *)to, text, (size_t)length);
    (void)written;
#endif
}
#endif

static void Minute_Save(const char *ending)
{
#if COD2_HOSTED
    (void)ending; /* After a crash the page asks for the text itself. */
    Host_KeepLastMinute();
#elif COD2_WINDOWS_NATIVE
    void *file = Win_OpenRecord((int)(__atomic_fetch_add(&recordFile, 1, __ATOMIC_SEQ_CST) % MINUTE_FILES));
    if (!file)
        return;
    Minute_Each(Minute_Write, file, ending);
    Win_CloseRecord(file);
#else
    const char *name = fileNames[__atomic_fetch_add(&recordFile, 1, __ATOMIC_SEQ_CST) % MINUTE_FILES];
    int file = openat(recordFolder, name, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600);
    if (file < 0)
        return;
    Minute_Each(Minute_Write, &file, ending);
    close(file);
#endif
}

void LastMinute_Error(int code, const char *message)
{
    static const char *const kinds[] = {"fatal", "drop", "server", "disconnect", "script", "script", "text"};
    const int state = clientConnections[0].demoplaying ? MINUTE_PLAYING : (int)clientConnections[0].state;
    int reason = Minute_Reason(message);
    MinuteLine *line;
    if (!recording)
        return;
    if (code == 2 && !reason)
        reason = serverReason;
    serverReason = 0;
    lastTime = Sys_Milliseconds();
    if (state != now.state)
        Minute_State(lastTime, state);
    Minute_Second(lastTime);
    if (state == CA_ACTIVE)
        Minute_Connection(lastTime);
    line = Minute_Begin(lastTime, "error ");
    Line_Text(line, code >= 0 && code <= 6 ? kinds[code] : "unknown");
    Line_Text(line, " reason=");
    Line_Text(line, reasons[reason].word);
    Line_End(line);
    /* Not for the player's own Disconnect, and not for a menu text that is missing. */
    if (code == 0 || code == 4 || code == 5 || ((code == 1 || code == 2) && state > CA_LOGO)) {
        Minute_Save(NULL);
        fatalSaved = code == 0;
    }
}

void LastMinute_Crash(void)
{
    if (recording && !fatalSaved)
        Minute_Save("crash\n");
}

void LastMinute_Freeze(void)
{
    if (recording)
        Minute_Save("freeze\n");
}

void LastMinute_Init(void)
{
    const time_t clock = time(NULL);
    const struct tm *utc = gmtime(&clock);
    if (recording)
        return;
#if COD2_WINDOWS_NATIVE
#if !defined(COD2_ENGINE_ONLY)
    if (!Win_PrepareRecords("launcher", "launcher/logs", fileNames, MINUTE_FILES))
#else
    if (!Win_PrepareRecords(NULL, "logs", fileNames, MINUTE_FILES))
#endif
        return;
#elif !COD2_HOSTED
    extern const dvar_t *fs_homepath;
    const int home = open(fs_homepath->current.string, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (home < 0)
        return;
    mkdirat(home, "logs", 0700);
    recordFolder = openat(home, "logs", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    close(home);
    if (recordFolder < 0)
        return;
#endif
    recordFile = Minute_FirstFile();
    startTime = lastTime = now.second = Sys_Milliseconds();
    now.state = -1;
    startLine.length = utc ? (int)strftime(startLine.text, MINUTE_WIDTH - 1, "started %Y-%m-%d %H:%M:%S UTC", utc) : 0;
    Line_End(&startLine);
    recording = 1;
}
#endif
