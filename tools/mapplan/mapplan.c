/* mapplan: one map from above, as JSON on the standard output.
 *
 * usage: mapplan <maps/mp/name.d3dbsp> <archive.iwd> [more archives]
 *
 * The archives are the player's own, in the order the game looks into them; the first one with the map counts. A
 * loose map file can stand in the place of an archive.
 *
 * exit status: 0 a plan, 1 none (the JSON says why), 2 wrong use, a file that cannot be opened, or no memory (no JSON).
 *
 * "ground" and "upstairs" are the cells row by row, the northern row first, packed as pairs of bytes (how often, less
 * one; which value) and written in base64. A value is 0 for nothing, 1 for a wall, and otherwise
 * 2 + kind * levels + level (map_plan.h). The files can come from a stranger: see confined.h. */
#include "map_plan.h"
#include "archive.h"
#include "../demofacts/confined.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FORMAT 1
#define DEADLINE_SECONDS 20
#define MOST_OUTPUT (24u << 20)
#define MOST_MEMORY (512u << 20)
#define MOST_ARCHIVES 200 /* a program may have 256 files open on a Mac */

static time_t begun;

static int TooLate(void)
{
    return difftime(time(NULL), begun) >= DEADLINE_SECONDS;
}

/* Pairs of bytes, then base64. Returns the end of the text; the room for it is counted by the caller. */
static char *Pack(char *to, const unsigned char *cells, int count)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned int bits = 0;
    int held = 0, at = 0;

    while (at < count) {
        int run = 1, i;
        unsigned char pair[2];

        while (run < 256 && at + run < count && cells[at + run] == cells[at])
            ++run;
        pair[0] = (unsigned char)(run - 1);
        pair[1] = cells[at];
        at += run;
        for (i = 0; i < 2; ++i) {
            bits = bits << 8 | pair[i];
            if (++held == 3) {
                *to++ = digits[bits >> 18 & 63];
                *to++ = digits[bits >> 12 & 63];
                *to++ = digits[bits >> 6 & 63];
                *to++ = digits[bits & 63];
                bits = 0;
                held = 0;
            }
        }
    }
    if (held) {
        bits <<= held == 1 ? 16 : 8;
        *to++ = digits[bits >> 18 & 63];
        *to++ = digits[bits >> 12 & 63];
        *to++ = held == 2 ? digits[bits >> 6 & 63] : '=';
        *to++ = '=';
    }
    return to;
}

static size_t Room(const unsigned char *cells, int count)
{
    size_t pairs = 1;
    int i;

    for (i = 1; i < count; ++i)
        pairs += cells[i] != cells[i - 1];
    pairs += (size_t)count / 256;
    return (pairs * 2 + 2) / 3 * 4 + 1;
}

static int Write(const mapPlan_t *plan)
{
    int count = plan->width * plan->height, length;
    size_t room = 512 + Room(plan->ground, count) + Room(plan->upper, count);
    char *text = room > MOST_OUTPUT ? NULL : malloc(room), *at = text;

    if (!text)
        return 0;
    at += sprintf(at, "{\"format\":%d,\"stop\":null,\"left\":%.0f,\"top\":%.0f,\"unit\":%.0f,\"width\":%d,\"height\":%d,"
                  "\"low\":%.0f,\"high\":%.0f,\"levels\":%d,"
                  "\"kinds\":[\"earth\",\"grass\",\"wood\",\"stone\",\"sand\",\"snow\",\"metal\",\"water\"],\"ground\":\"",
                  FORMAT, plan->left, plan->top, plan->unit, plan->width, plan->height, plan->low, plan->high, PLAN_LEVELS);
    at = Pack(at, plan->ground, count);
    if (plan->upstairs) {
        at += sprintf(at, "\",\"upstairs\":\"");
        at = Pack(at, plan->upper, count);
        at += sprintf(at, "\"}\n");
    } else {
        at += sprintf(at, "\",\"upstairs\":null}\n");
    }
    length = Confined_Write(text, (size_t)(at - text));
    free(text);
    return length;
}

int main(int argc, char **argv)
{
    static const char *const ends[] = { "null", "damaged", "version", "noStart", "limit", "time" };
    static FILE *files[MOST_ARCHIVES];
    mapArchive_t *archive = NULL;
    mapPlan_t plan;
    planEnd_t end = PLAN_DONE;
    char text[64];
    int i, count = argc - 2;

    if (count < 1 || count > MOST_ARCHIVES) {
        fputs("usage: mapplan <maps/mp/name.d3dbsp> <archive.iwd>...\n", stderr);
        return 2;
    }
    Confined_Begin();
    for (i = 0; i < count; ++i)
        if (!(files[i] = Confined_Open(i + 2, argv))) {
            fputs("mapplan: an archive cannot be opened\n", stderr);
            return 2;
        }
    if (!Confined_GiveUpRights(MOST_MEMORY, MOST_OUTPUT, DEADLINE_SECONDS)) {
        fputs("mapplan: the system refused the limits\n", stderr);
        return 2;
    }
    begun = time(NULL);
    for (i = 0; i < count && !archive; ++i)
        archive = MapArchive_Open(files[i], argv[1]);
    if (archive) {
        end = MapPlan_Make(&plan, MapArchive_Read, archive, TooLate);
        MapArchive_Close(archive);
        if (end == PLAN_DONE) {
            int written = Write(&plan);

            MapPlan_Free(&plan);
            return written ? 0 : 2;
        }
    }
    snprintf(text, sizeof(text), "{\"format\":%d,\"stop\":\"%s\"}\n", FORMAT, archive ? ends[end] : "missing");
    return Confined_Write(text, strlen(text)) ? 1 : 2;
}
