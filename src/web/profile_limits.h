#ifndef COD2_WEB_PROFILE_LIMITS_H
#define COD2_WEB_PROFILE_LIMITS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Both editions save the same profile. Keep just the numeric choices a
 * narrower edition would lose, as comments inside its atomic config write.
 * Never pass a saved line to the command interpreter. */
static const struct {
    const char *name;
    int lower, upper;
    int sharedLower, sharedUpper;
    int decimal;
} profileLimits[] = {
    {"cl_maxpackets", 10, 125, 10, 100, 0},
    {"snaps", 1, 40, 1, 30, 0},
    {"vid_xpos", -100000, 100000, -4096, 4096, 0},
    {"vid_ypos", -100000, 100000, -4096, 4096, 0},
    /* The original protects the entire scale setting. */
    {"r_lodScale", 0, 1, 1, 0, 1}
};

#define PROFILE_LIMIT_COUNT (sizeof(profileLimits) / sizeof(profileLimits[0]))
typedef struct {
    char value[PROFILE_LIMIT_COUNT][32];
} profileLimits_t;

static void Profile_ReadSetting(profileLimits_t *saved, const char *line, int restoring)
{
    const char *prefix = "// extended ";
    const int marker = !strncmp(line, prefix, strlen(prefix));
    if (marker)
        line += strlen(prefix);
    else if (!restoring && !strncmp(line, "seta ", 5))
        line += 5;
    else
        return;

    for (size_t i = 0; i < PROFILE_LIMIT_COUNT; i++) {
        const size_t n = strlen(profileLimits[i].name);
        if (strncasecmp(line, profileLimits[i].name, n) || strncmp(line + n, " \"", 2))
            continue;
        const char *start = line + n + 2;
        const size_t len = strspn(start, "-+.0123456789eE");
        if (!len || len >= sizeof(saved->value[i]) || start[len] != '"' ||
            !strchr("\r\n", start[len + 1]))
            return;
        char *end;
        double number = profileLimits[i].decimal ? strtod(start, &end) : (double)strtol(start, &end, 10);
        if (end != start + len || number < profileLimits[i].lower || number > profileLimits[i].upper)
            return;
        if (number >= profileLimits[i].sharedLower && number <= profileLimits[i].sharedUpper) {
            /* An explicit, compatible import supersedes a retained value. */
            if (!marker) saved->value[i][0] = 0;
            return;
        }
        memcpy(saved->value[i], start, len);
        saved->value[i][len] = '\0';
        return;
    }
}

static void Profile_ReadLimits(profileLimits_t *saved, FILE *file, int restoring)
{
    char line[256];
    while (fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n') && !feof(file)) {
            int c;
            do { c = fgetc(file); } while (c != EOF && c != '\n');
            continue;
        }
        Profile_ReadSetting(saved, line, restoring);
    }
}

static void Profile_WriteLimits(const profileLimits_t *saved, FILE *file)
{
    for (size_t i = 0; i < PROFILE_LIMIT_COUNT; i++)
        if (saved->value[i][0])
            fprintf(file, "// extended %s \"%s\"\n", profileLimits[i].name, saved->value[i]);
}

#endif
