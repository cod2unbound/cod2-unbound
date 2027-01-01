/* This executable is both the parent and a harmless pipe reader. */
#include "files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Child(const char *arg)
{
    if (strcmp(arg, getenv("SP_EXPECTED_ARG")) || getenv("SP_DROP_VARIABLE")) return 93;
    FILE *f = fopen("cwd.marker", "rb");
    if (!f) return 94;
    fclose(f);
    unsigned char block[4096];
    size_t count = 0, n;
    while ((n = fread(block, 1, sizeof(block), stdin))) {
        for (size_t i = 0; i < n; ++i)
            if (block[i] != (unsigned char)(count+i)) return 95;
        count += n;
    }
    return count == 9*SP_MIB+7 && feof(stdin) ? 24 : 96;
}

int main(int argc, char **argv)
{
    if (argc == 2 && getenv("SP_EXPECTED_ARG")) return Child(argv[1]);
    if (argc != 3 || !SpEnv("SP_EXPECTED_ARG", argv[1]) || !SpEnv("SP_DROP_VARIABLE", "test") ||
        !SpEnv("SP_DROP_VARIABLE", NULL)) return 2;
    SpBuffer in = {0};
    unsigned char block[4096];
    for (unsigned i = 0; i < sizeof(block); ++i) block[i] = i;
    for (unsigned i = 0; i < 9*SP_MIB/sizeof(block); ++i) SpBytes(&in, block, sizeof(block));
    SpBytes(&in, block, 7);
    int rc = SpRun(argv[0], argv[1], argv[2], &in);
    SpClear(&in);
    return rc;
}
