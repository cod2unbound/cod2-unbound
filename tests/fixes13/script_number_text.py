#!/usr/bin/env python3
"""Exercise the script string pool's Windows and shared float conversions."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "src/PC/script/scr_stringlist.c"
HARNESS = r"""
#include <assert.h>
#include <float.h>
#include <stdio.h>
#include <string.h>

typedef unsigned char byte;
static char actual[128];

static unsigned int SL_GetStringOfLen(const char *text, unsigned int user, unsigned int len, int type)
{
    assert(len == strlen(text) + 1 && len <= sizeof(actual));
    memcpy(actual, text, len);
    return 1;
}

ENGINE_FUNCTIONS

static void check(const char *expected)
{
    if (strcmp(actual, expected)) {
        fprintf(stderr, "expected '%s', got '%s'\n", expected, actual);
        assert(!strcmp(actual, expected));
    }
}

int main(void)
{
    SL_GetStringForFloat(999999.7f);
    check(COD2_WINDOWS_NATIVE ? "1e+006" : "1e+06");
    SL_GetStringForFloat(1500000.0f);
    check(COD2_WINDOWS_NATIVE ? "1.5e+006" : "1.5e+06");
    SL_GetStringForFloat(0.00001f);
    check(COD2_WINDOWS_NATIVE ? "1e-005" : "1e-05");
    SL_GetStringForFloat(-FLT_MAX);
    check(COD2_WINDOWS_NATIVE ? "-3.40282e+038" : "-3.40282e+38");
    SL_GetStringForFloat(0.0001f);
    check("0.0001");
    SL_GetStringForFloat(999999.0f);
    check("999999");
    SL_GetStringForInt(1500000);
    check("1500000");
    const float vector[3] = {999999.7f, 4.25f, 0.00001f};
    SL_GetStringForVector(vector);
    check(COD2_WINDOWS_NATIVE ? "(1e+006, 4.25, 1e-005)" : "(1e+06, 4.25, 1e-05)");
    return 0;
}
"""


def main():
    source = SOURCE.read_text()
    start = source.index("unsigned int SL_GetString(const char *str, unsigned int user)\n{")
    stop = source.index("unsigned int Scr_CreateCanonicalFilename(", start)
    test_source = HARNESS.replace("ENGINE_FUNCTIONS", source[start:stop])
    with tempfile.TemporaryDirectory() as directory:
        executable = Path(directory) / "script-number-text"
        for windows in (0, 1):
            subprocess.run(
                [
                    os.environ.get("CC", "cc"), "-std=c11", "-DCOD2_X64=1",
                    f"-DCOD2_WINDOWS_NATIVE={windows}", "-x", "c", "-",
                    "-o", str(executable),
                ],
                input=test_source,
                text=True,
                check=True,
            )
            subprocess.run([executable], check=True)
            print(f"PASS script number text ({'Windows' if windows else 'shared'} settings)")


if __name__ == "__main__":
    main()
