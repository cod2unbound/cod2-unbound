/* demofacts: what happens in one recording, as JSON on the standard output.
 *
 * usage: demofacts [--header | --index] <recording.dm_1>
 *   --header  read the first message only: map, mode, server, edition, version
 *   --index   add the file offset and time of about one message a second
 *
 * exit status: 0 the recording could be read (also when it stops early), 1 it could not, or it is of another
 * version (the JSON says which), 2 wrong use, no such file, or no memory (no JSON).
 *
 * The file can come from a stranger. The program opens it and nothing else, gives up what the system lets it give
 * up before the first byte is read, writes only to the standard output, and ends after DEADLINE_SECONDS at the
 * latest. Names in the JSON are the stranger's text: show them as plain text, never log them. Chat is not in it. */
#include "PC/qcommon/demo_facts.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32)
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <sandbox.h>
#endif

#define FORMAT 1
#define DEADLINE_SECONDS 20
#define MOST_OUTPUT (8u << 20)
#define MOST_MEMORY (512u << 20)

/* ---- Output: gathered first, written whole ------------------------------------------------------------- */

static char *out;
static size_t outSize, outRoom;
static int outFailed;

static void Put(const char *text, size_t length)
{
    if (outFailed)
        return;
    if (outSize + length > outRoom) {
        size_t room = outRoom ? outRoom : 1u << 16;
        char *grown;
        while (room < outSize + length)
            room *= 2;
        if (room > MOST_OUTPUT || !(grown = (char *)realloc(out, room))) {
            outFailed = 1;
            return;
        }
        out = grown;
        outRoom = room;
    }
    memcpy(out + outSize, text, length);
    outSize += length;
}

static void Print(const char *format, ...)
{
    char text[256];
    va_list args;
    int length;

    va_start(args, format);
    length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (length < 0 || length >= (int)sizeof(text))
        outFailed = 1;
    else
        Put(text, (size_t)length);
}

/* The game's text is Windows-1252. JSON is UTF-8; control characters are escaped, unused codes become U+FFFD. */
static void PutText(const char *text)
{
    static const unsigned short high[32] = {
        0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
        0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178
    };

    Put("\"", 1);
    for (; *text; ++text) {
        unsigned int c = (unsigned char)*text;
        char utf8[3];

        if (c == '"' || c == '\\') {
            utf8[0] = '\\';
            utf8[1] = (char)c;
            Put(utf8, 2);
        } else if (c < 0x20 || c == 0x7f) {
            Print("\\u%04x", c);
        } else if (c < 0x80) {
            Put(text, 1);
        } else {
            if (c < 0xa0)
                c = high[c - 0x80];
            if (c < 0x800) {
                utf8[0] = (char)(0xc0 | c >> 6);
                utf8[1] = (char)(0x80 | (c & 0x3f));
                Put(utf8, 2);
            } else {
                utf8[0] = (char)(0xe0 | c >> 12);
                utf8[1] = (char)(0x80 | (c >> 6 & 0x3f));
                utf8[2] = (char)(0x80 | (c & 0x3f));
                Put(utf8, 3);
            }
        }
    }
    Put("\"", 1);
}

static void PutKeyText(const char *key, const char *text)
{
    Print("\"%s\":", key);
    PutText(text);
}

/* A number that is null below zero: not recorded, nobody, or not known. */
static void PutKeyNumber(const char *key, int64_t value)
{
    if (value < 0)
        Print("\"%s\":null", key);
    else
        Print("\"%s\":%lld", key, (long long)value);
}

/* ---- The facts ------------------------------------------------------------------------------------------ */

static const char *const teams[] = { "\"none\"", "\"axis\"", "\"allies\"", "\"spectator\"" };
static const char *const ways[] = { "null", "\"melee\"", "\"headShot\"", "\"crushed\"", "\"fell\"", "\"suicide\"",
                                    "\"other\"" };
static const char *const bombs[] = { "planted", "defused", "exploded" };
static const char *const ends[] = { "null", "\"eliminated\"", "\"time\"", "\"exploded\"", "\"defused\"" };

static void PutRounds(const demoFacts_t *facts, int part)
{
    int i, k, number = 0;

    Print(",\"rounds\":[");
    for (i = 0; i < facts->roundCount; ++i) {
        const demoRound_t *round = &facts->rounds[i];
        if (round->part != part)
            continue;
        Print("%s\n{\"number\":%d,\"start\":%lld,", number ? "," : "", number + 1, (long long)round->start);
        PutKeyNumber("end", round->end);
        Print(",\"until\":%lld,\"startSeen\":%s,\"winner\":%s,\"how\":%s,", (long long)round->until,
              round->startSeen ? "true" : "false",
              round->winner == DEMO_TEAM_NONE ? round->end < 0 ? "null" : "\"draw\"" : teams[round->winner],
              ends[round->how]);
        PutKeyNumber("allies", round->allies);
        Print(",");
        PutKeyNumber("axis", round->axis);
        Print(",\"played\":[");
        for (k = 0; k < round->playedCount; ++k)
            Print("%s%d", k ? "," : "", round->played[k]);
        Print("]}");
        ++number;
    }
    Print("]");
}

/* The number a round has in its own list. */
static int RoundNumber(const demoFacts_t *facts, int round)
{
    int first = round;

    if (round < 0)
        return -1;
    while (first > 0 && facts->rounds[first - 1].part == facts->rounds[round].part)
        --first;
    return round - first + 1;
}

static void PutKills(const demoFacts_t *facts, int part)
{
    int i, any = 0;

    Print(",\"kills\":[");
    for (i = 0; i < facts->killCount; ++i) {
        const demoKill_t *kill = &facts->kills[i];
        if (kill->part != part)
            continue;
        Print("%s\n{\"time\":%lld,", any ? "," : "", (long long)kill->time);
        PutKeyNumber("round", RoundNumber(facts, kill->round));
        Print(",\"victim\":%d,\"victimTeam\":%s,", kill->victim, teams[kill->victimTeam]);
        PutKeyNumber("attacker", kill->attacker);
        if (kill->attacker >= 0)
            Print(",\"attackerTeam\":%s,", teams[kill->attackerTeam]);
        else
            Print(",\"attackerTeam\":null,");
        if (kill->weapon) {
            Print("\"weapon\":%d,", kill->weapon);
            PutKeyText("weaponName", kill->weaponName);
        } else {
            Print("\"weapon\":null,\"weaponName\":null");
        }
        Print(",\"way\":%s,\"withBomb\":%s,\"fromKillCam\":%s,\"teamKill\":%s}", ways[kill->way],
              kill->withBomb ? "true" : "false", kill->fromKillCam ? "true" : "false", kill->teamKill ? "true" : "false");
        any = 1;
    }
    Print("]");
}

static void PutPart(const demoFacts_t *facts, int number)
{
    const demoPart_t *part = &facts->parts[number];
    const demoScoreboard_t *board = &part->scoreboard;
    int i, any = 0;

    Print("{");
    PutKeyText("map", part->map);
    Print(",");
    PutKeyText("mode", part->mode);
    Print(",");
    PutKeyText("server", part->server);
    Print(",\"start\":%lld,\"end\":%lld,\"serverTime\":%d,\"offset\":%lld,\"restarts\":%d,", (long long)part->start,
          (long long)part->end, part->serverTime, (long long)part->offset, part->restarts);
    PutKeyNumber("recorder", part->recorder);
    PutRounds(facts, number);
    PutKills(facts, number);
    Print(",\"bomb\":[");
    for (i = 0; i < facts->bombCount; ++i) {
        if (facts->bombs[i].part != number)
            continue;
        Print("%s{\"time\":%lld,\"what\":\"%s\",", any ? "," : "", (long long)facts->bombs[i].time,
              bombs[facts->bombs[i].what]);
        PutKeyNumber("round", RoundNumber(facts, facts->bombs[i].round));
        Print("}");
        any = 1;
    }
    Print("],\"killCams\":[");
    for (i = any = 0; i < facts->killCamCount; ++i) {
        if (facts->killCams[i].part != number)
            continue;
        Print("%s[%lld,%lld]", any ? "," : "", (long long)facts->killCams[i].start, (long long)facts->killCams[i].end);
        any = 1;
    }
    /* All of it for the player who recorded, the least it can have been for the others. */
    Print("],\"fired\":[");
    for (i = any = 0; i < facts->firedCount; ++i) {
        if (facts->fired[i].part != number)
            continue;
        Print("%s{", any ? "," : "");
        PutKeyNumber("round", RoundNumber(facts, facts->fired[i].round));
        Print(",\"player\":%d,\"shots\":%d,\"grenades\":%d}", facts->fired[i].player, facts->fired[i].shots,
              facts->fired[i].grenades);
        any = 1;
    }
    Print("],\"scoreboard\":");
    if (board->time < 0) {
        Print("null}");
        return;
    }
    Print("{\"time\":%lld,\"allies\":%d,\"axis\":%d,\"rows\":[", (long long)board->time, board->allies, board->axis);
    for (i = 0; i < board->count; ++i)
        Print("%s{\"player\":%d,\"team\":%s,\"score\":%d,\"deaths\":%d,\"ping\":%d}", i ? "," : "",
              board->rows[i].player, teams[board->rows[i].team], board->rows[i].score, board->rows[i].deaths,
              board->rows[i].ping);
    Print("]}}");
}

static void PutIndex(const demoFacts_t *facts)
{
    int64_t next = 0;
    int i, any = 0;

    Print(",\"index\":[");
    for (i = 0; i < facts->indexCount; ++i) {
        if (facts->index[i].time < next)
            continue;
        Print("%s[%lld,%lld]", any ? "," : "", (long long)facts->index[i].time, (long long)facts->index[i].offset);
        next = facts->index[i].time - facts->index[i].time % 1000 + 1000;
        any = 1;
    }
    Print("]");
}

static const char *StopName(const demoFacts_t *facts, int late)
{
    switch (facts->stop) {
    case DEMO_STOP_END: return "end";
    case DEMO_STOP_CUT: return "cut";
    case DEMO_STOP_DAMAGED: return "damaged";
    case DEMO_STOP_NOT_A_DEMO: return "notARecording";
    case DEMO_STOP_VERSION: return "otherVersion";
    case DEMO_STOP_LIMIT: return "limit";
    default: return late ? "limit" : "header";
    }
}

static int PutFacts(const demoFacts_t *facts, int header, int index, int late)
{
    int readable = facts->partCount > 0 && facts->stop != DEMO_STOP_NOT_A_DEMO && facts->stop != DEMO_STOP_VERSION;
    int i;

    Print("{\"format\":%d,\"readable\":%s,\"stopped\":\"%s\",\"stopOffset\":%lld", FORMAT, readable ? "true" : "false",
          StopName(facts, late), (long long)facts->stopOffset);
    if (facts->partCount > 0 && facts->stop != DEMO_STOP_NOT_A_DEMO) {
        Print(",\"edition\":\"%s\",", facts->extended ? "cod2x" : "original");
        PutKeyText("version", facts->version);
        Print(",\"protocol\":%d", facts->protocol);
    }
    if (readable && header) {
        Print(",");
        PutKeyText("map", facts->parts[0].map);
        Print(",");
        PutKeyText("mode", facts->parts[0].mode);
        Print(",");
        PutKeyText("server", facts->parts[0].server);
    } else if (readable) {
        Print(",\"length\":%lld,\"lostCommands\":%d,\"players\":[", (long long)facts->length, facts->lostCommands);
        for (i = 0; i < facts->playerCount; ++i) {
            Print("%s\n{\"id\":%d,", i ? "," : "", i);
            PutKeyText("name", facts->players[i].name);
            Print(",\"team\":%s}", teams[facts->players[i].team]);
        }
        Print("],\"parts\":[");
        for (i = 0; i < facts->partCount; ++i) {
            Print("%s\n", i ? "," : "");
            PutPart(facts, i);
        }
        Print("]");
        if (index)
            PutIndex(facts);
    }
    Print("}\n");
    return readable;
}

/* ---- The program ---------------------------------------------------------------------------------------- */

static int ReadFile_(void *context, void *buffer, int length)
{
    return (int)fread(buffer, 1, (size_t)length, (FILE *)context);
}

#if defined(_WIN32)
/* The path as the system holds it, whatever the code page. Only a file on a disk. */
static FILE *OpenRecording(int argument)
{
    FILE *file = NULL;
    HANDLE handle;
    int count, descriptor;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &count);

    if (!words || argument >= count)
        return NULL;
    handle = CreateFileW(words[argument], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LocalFree(words);
    if (handle == INVALID_HANDLE_VALUE)
        return NULL;
    if (GetFileType(handle) == FILE_TYPE_DISK && (descriptor = _open_osfhandle((intptr_t)handle, _O_RDONLY)) >= 0)
        return _fdopen(descriptor, "rb");
    CloseHandle(handle);
    return file;
}

/* No child process, no more memory than this, and gone when the caller's handle is. */
static int GiveUpRights(void)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    HANDLE job = CreateJobObjectW(NULL, NULL);

    if (!job)
        return 0;
    memset(&limits, 0, sizeof(limits));
    limits.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    limits.ProcessMemoryLimit = MOST_MEMORY;
    return SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) &&
           AssignProcessToJobObject(job, GetCurrentProcess());
}
#else
static FILE *OpenRecording(const char *path)
{
#if defined(__EMSCRIPTEN__)
    static char readAhead[256 * 1024];
#endif
    struct stat info;
    FILE *file;
    int descriptor = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC); /* a pipe with nobody behind it must not wait */

    if (descriptor < 0)
        return NULL;
    if (fstat(descriptor, &info) || !S_ISREG(info.st_mode)) {
        close(descriptor);
        return NULL;
    }
    file = fdopen(descriptor, "rb");
#if defined(__EMSCRIPTEN__)
    /* Every read goes out to the browser there, and one takes most of a millisecond whatever its size. The room is
     * our own because this C library takes no other size without it. */
    if (file)
        setvbuf(file, readAhead, _IOFBF, sizeof(readAhead));
#endif
    return file;
}

#if defined(__EMSCRIPTEN__)
/* A page's worker holds the recording and nothing else of the player's: there are no other files, and the browser
 * gives it no processes. The memory's limit is set when the program is linked, and the page ends a worker that takes
 * too long. */
static int GiveUpRights(void)
{
    return 1;
}
#else
static int Limit(int what, rlim_t most)
{
    struct rlimit limit;

    if (getrlimit(what, &limit))
        return 0;
    if (limit.rlim_max == RLIM_INFINITY || limit.rlim_max > most)
        limit.rlim_max = most;
    limit.rlim_cur = limit.rlim_max;
    return !setrlimit(what, &limit);
}

/* The recording and the standard output are open; from here on nothing else can be. */
static int GiveUpRights(void)
{
#if defined(__linux__)
    /* On top of what is taken at the start: a translation layer for another processor alone takes half a gigabyte. */
    unsigned long long pages = 0;
    rlim_t inUse;
    FILE *statm = fopen("/proc/self/statm", "r");

    if (!statm || fscanf(statm, "%llu", &pages) != 1 || pages > (1ull << 36))
        pages = 0;
    if (statm)
        fclose(statm);
    inUse = (rlim_t)pages * (rlim_t)sysconf(_SC_PAGESIZE);
#endif
    int done = Limit(RLIMIT_CORE, 0) && Limit(RLIMIT_CPU, DEADLINE_SECONDS + 5) && Limit(RLIMIT_FSIZE, MOST_OUTPUT) &&
               Limit(RLIMIT_NOFILE, 0);
#if defined(__linux__)
    done = done && Limit(RLIMIT_AS, inUse + MOST_MEMORY);
#endif
#if defined(__APPLE__)
    char *error = NULL;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    /* The named profile for this, "pure-computation", ends the process on macOS 27; this one says the same. */
    done = done && !sandbox_init("(version 1)(deny default)", 0, &error);
#pragma clang diagnostic pop
#endif
    return done;
}
#endif
#endif

int main(int argc, char **argv)
{
    int header = argc == 3 && !strcmp(argv[1], "--header");
    int index = argc == 3 && !strcmp(argv[1], "--index");
    demoFacts_t *facts;
    FILE *file;
    time_t begun;
    int late = 0, readable;

    if (argc != 2 + (header || index)) {
        fputs("usage: demofacts [--header | --index] <recording>\n", stderr);
        return 2;
    }
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    file = OpenRecording(argc - 1);
#else
    file = OpenRecording(argv[argc - 1]);
#endif
    if (!file) {
        fputs("demofacts: the recording cannot be opened\n", stderr);
        return 2;
    }
    if (!GiveUpRights()) {
        fputs("demofacts: the system refused the limits\n", stderr);
        return 2;
    }
    facts = DemoFacts_Open(ReadFile_, file);
    if (!facts) {
        fputs("demofacts: no memory\n", stderr);
        return 2;
    }
    if (header) {
        DemoFacts_Read(facts, 1);
    } else {
        begun = time(NULL);
        while (!late && DemoFacts_Read(facts, 200))
            late = difftime(time(NULL), begun) >= DEADLINE_SECONDS;
    }
    DemoFacts_Finish(facts);
    readable = PutFacts(facts, header, index, late);
    DemoFacts_Close(facts);
    fclose(file);
    if (outFailed) {
        fputs("demofacts: no memory\n", stderr);
        return 2;
    }
#if defined(_WIN32)
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (fwrite(out, 1, outSize, stdout) != outSize || fflush(stdout))
        return 2;
    free(out);
    return readable ? 0 : 1;
}
