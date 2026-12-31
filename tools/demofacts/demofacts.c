/* demofacts: what happens in one recording, as JSON on the standard output.
 *
 * usage: demofacts [--header | --index | --places] <recording.dm_1>
 *   --header  read the first message only: map, mode, server, edition, version
 *   --index   add the file offset and time of about one message a second
 *   --places  where everyone was, and nothing else: for the map from above
 *
 * exit status: 0 the recording could be read (also when it stops early), 1 it could not, or it is of another
 * version (the JSON says which), 2 wrong use, no such file, or no memory (no JSON).
 *
 * The file can come from a stranger. The program opens it and nothing else, gives up what the system lets it give
 * up before the first byte is read, writes only to the standard output, and ends after DEADLINE_SECONDS at the
 * latest. Treat names and chat as untrusted plain text. Keep them out of logs. */
#include "PC/qcommon/demo_facts.h"
#include "confined.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

static void PutKillCams(const demoFacts_t *facts, int part)
{
    int i, any = 0;

    Print("\"killCams\":[");
    for (i = 0; i < facts->killCamCount; ++i) {
        if (facts->killCams[i].part != part)
            continue;
        Print("%s[%lld,%lld]", any ? "," : "", (long long)facts->killCams[i].start, (long long)facts->killCams[i].end);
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
    Print("],");
    PutKillCams(facts, number);
    /* All of it for the player who recorded, the least it can have been for the others. */
    Print(",\"fired\":[");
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

/* ---- Places: packed, because a match has a hundred thousand -------------------------------------------- */

static unsigned int packedBits;
static int packedBytes;

/* Base64, a byte at a time. */
static void PackByte(unsigned int byte)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char text[4];

    packedBits = packedBits << 8 | (byte & 0xff);
    if (++packedBytes < 3)
        return;
    text[0] = digits[packedBits >> 18 & 63];
    text[1] = digits[packedBits >> 12 & 63];
    text[2] = digits[packedBits >> 6 & 63];
    text[3] = digits[packedBits & 63];
    Put(text, 4);
    packedBits = 0;
    packedBytes = 0;
}

static void PackEnd(void)
{
    int missing = (3 - packedBytes) % 3, i;

    for (i = 0; i < missing; ++i)
        PackByte(0);
    if (missing && !outFailed)
        memset(out + outSize - missing, '=', (size_t)missing);
}

/* Seven bits a byte, the lowest first; the top bit says that more follow. A number with a sign is folded: 0, -1, 1, -2. */
static void PackNumber(int number)
{
    unsigned int left = number < 0 ? ~((unsigned int)number << 1) : (unsigned int)number << 1;

    for (; left > 127; left >>= 7)
        PackByte(left | 128);
    PackByte(left);
}

/* The places of one player on one side, or of one flight: from each to the next the time and the three steps, then the
 * direction as a byte. The first one counts from the start of the map and from nothing. */
static int PutTrack(const demoFacts_t *facts, int first, int64_t start)
{
    const demoSpot_t *places = facts->places;
    int at = first, time = (int)start, i;
    short from[3] = { 0, 0, 0 };

    for (; at < facts->placeCount && places[at].part == places[first].part && places[at].flight == places[first].flight &&
           places[at].who == places[first].who && places[at].team == places[first].team; ++at) {
        PackNumber(places[at].time - time);
        for (i = 0; i < 3; ++i)
            PackNumber(places[at].at[i] - from[i]);
        PackByte(places[at].yaw);
        time = places[at].time;
        memcpy(from, places[at].at, sizeof(from));
    }
    PackEnd();
    return at;
}

static void PutKillPlace(const char *key, int placed, const short *at)
{
    if (placed)
        Print("\"%s\":[%d,%d,%d]", key, at[0], at[1], at[2]);
    else
        Print("\"%s\":null", key);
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
        if (!index && facts->chatCount) {
            Print("],\"chat\":[");
            for (i = 0; i < facts->chatCount; ++i) {
                const demoChat_t *line = &facts->chat[i];
                Print("%s{\"time\":%lld,\"team\":%s,", i ? "," : "", (long long)line->time,
                      line->team ? "true" : "false");
                PutKeyText("text", line->text);
                Print("}");
            }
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

/* What a mark on the compass stands for: a site by the letter its icon ends in, or the bomb, which gets its mark as it is
 * planted, or as the kill cam ends in which that happened. The icon's name itself is a stranger's text and stays here. */
static void PutObjective(const demoFacts_t *facts, const demoObjective_t *objective)
{
    size_t length = strlen(objective->icon);
    char letter = length > 9 ? objective->icon[length - 1] & ~0x20 : 0;
    int64_t since = objective->start;
    int i, bomb = 0;

    for (i = 0; i < facts->killCamCount; ++i)
        if (facts->killCams[i].part == objective->part && facts->killCams[i].end == objective->start)
            since = facts->killCams[i].start;
    if (letter != 'A' && letter != 'B')
        letter = 0;
    for (i = 0; !letter && i < facts->bombCount; ++i) {
        const demoBombEvent_t *event = &facts->bombs[i];
        bomb |= event->what == DEMO_BOMB_PLANTED && event->part == objective->part && event->time > since - 1000 &&
                event->time < objective->start + 1000;
    }
    Print("{\"start\":%lld,\"end\":%lld,\"what\":\"%s\",\"at\":[%d,%d,%d]}", (long long)objective->start, (long long)objective->end,
          bomb ? "bomb" : letter == 'A' ? "siteA" : letter == 'B' ? "siteB" : "mark", objective->at[0], objective->at[1], objective->at[2]);
}

/* The kills are those of the full answer, in the same order. */
static int PutPlaces(const demoFacts_t *facts, int late)
{
    int readable = facts->partCount > 0 && facts->stop != DEMO_STOP_NOT_A_DEMO && facts->stop != DEMO_STOP_VERSION;
    int part, i, any, at = 0;

    Print("{\"format\":%d,\"readable\":%s,\"stopped\":\"%s\",\"length\":%lld,\"parts\":[", FORMAT, readable ? "true" : "false",
          StopName(facts, late), (long long)facts->length);
    for (part = 0; readable && part < facts->partCount; ++part) {
        Print("%s\n{\"start\":%lld,\"tracks\":[", part ? "," : "", (long long)facts->parts[part].start);
        for (any = 0; at < facts->placeCount && facts->places[at].part == part && !facts->places[at].flight; any = 1) {
            Print("%s\n{\"player\":%d,\"team\":%s,\"places\":\"", any ? "," : "", facts->places[at].who, teams[facts->places[at].team]);
            at = PutTrack(facts, at, facts->parts[part].start);
            Print("\"}");
        }
        Print("],\"stays\":[");
        for (i = any = 0; i < facts->stayCount; ++i) {
            const demoStay_t *stay = &facts->stays[i];

            if (stay->part != part)
                continue;
            Print("%s{\"player\":%d,\"team\":%s,\"start\":%lld,\"end\":%lld}", any ? "," : "", stay->player, teams[stay->team],
                  (long long)stay->start, (long long)stay->end);
            any = 1;
        }
        Print("],\"flights\":[");
        for (any = 0; at < facts->placeCount && facts->places[at].part == part; any = 1) {
            Print("%s\"", any ? "," : "");
            at = PutTrack(facts, at, facts->parts[part].start);
            Print("\"");
        }
        Print("],\"kills\":[");
        for (i = any = 0; i < facts->killCount; ++i) {
            if (facts->kills[i].part != part)
                continue;
            Print("%s{", any ? "," : "");
            PutKillPlace("victim", facts->kills[i].victimPlaced, facts->kills[i].victimAt);
            Print(",");
            PutKillPlace("attacker", facts->kills[i].attackerPlaced, facts->kills[i].attackerAt);
            Print("}");
            any = 1;
        }
        Print("],\"objectives\":[");
        for (i = any = 0; i < facts->objectiveCount; ++i) {
            if (facts->objectives[i].part != part)
                continue;
            if (any)
                Print(",");
            PutObjective(facts, &facts->objectives[i]);
            any = 1;
        }
        Print("],\"planted\":[");
        for (i = any = 0; i < facts->bombCount; ++i) {
            if (facts->bombs[i].part != part || facts->bombs[i].what != DEMO_BOMB_PLANTED)
                continue;
            Print("%s%lld", any ? "," : "", (long long)facts->bombs[i].time);
            any = 1;
        }
        Print("],");
        PutKillCams(facts, part);
        Print("}");
    }
    Print("]}\n");
    return readable;
}

/* ---- The program ---------------------------------------------------------------------------------------- */

static int ReadFile_(void *context, void *buffer, int length)
{
    return (int)fread(buffer, 1, (size_t)length, (FILE *)context);
}

int main(int argc, char **argv)
{
    int header = argc == 3 && !strcmp(argv[1], "--header");
    int index = argc == 3 && !strcmp(argv[1], "--index");
    int places = argc == 3 && !strcmp(argv[1], "--places");
    demoFacts_t *facts;
    FILE *file;
    time_t begun;
    int late = 0, readable;

    if (argc != 2 + (header || index || places)) {
        fputs("usage: demofacts [--header | --index | --places] <recording>\n", stderr);
        return 2;
    }
    Confined_Begin();
    file = Confined_Open(argc - 1, argv);
    if (!file) {
        fputs("demofacts: the recording cannot be opened\n", stderr);
        return 2;
    }
    if (!Confined_GiveUpRights(MOST_MEMORY, MOST_OUTPUT, DEADLINE_SECONDS)) {
        fputs("demofacts: the system refused the limits\n", stderr);
        return 2;
    }
    facts = DemoFacts_Open(ReadFile_, file);
    if (!facts) {
        fputs("demofacts: no memory\n", stderr);
        return 2;
    }
    facts->wantChat = !places && !header && !index;
    if (places)
        DemoFacts_WantPlaces(facts);
    if (header) {
        DemoFacts_Read(facts, 1);
    } else {
        begun = time(NULL);
        while (!late && DemoFacts_Read(facts, 200))
            late = difftime(time(NULL), begun) >= DEADLINE_SECONDS;
    }
    DemoFacts_Finish(facts);
    readable = places ? PutPlaces(facts, late) : PutFacts(facts, header, index, late);
    DemoFacts_Close(facts);
    fclose(file);
    if (outFailed) {
        fputs("demofacts: no memory\n", stderr);
        return 2;
    }
    if (!Confined_Write(out, outSize))
        return 2;
    free(out);
    return readable ? 0 : 1;
}
