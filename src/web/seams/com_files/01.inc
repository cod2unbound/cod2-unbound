/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
#include "web/dvar_register.h"
#include <emscripten.h>
#include <stdlib.h>
#include <unistd.h>
#if defined(COD2_CODX) && COD2_CODX
extern int Web_LoadsForServer(const char *path, int state);
extern int Web_ServerIwd(const char *folder, const char *file, const char *const *files, int count);
#endif

#if defined(COD2_CODX_147) && COD2_CODX_147
#include <stdio.h>
#include "tools/shadergen/sha256.h"

int Cod2x_Sha256File(const char *path, char hex[65])
{
    unsigned char bytes[8192], digest[32];
    Sha256 hash;
    FILE *stream = fopen(path, "rb");
    if (!stream)
        return 0;
    Sha256_Init(&hash);
    size_t count;
    while ((count = fread(bytes, 1, sizeof(bytes), stream)) != 0)
        Sha256_Update(&hash, bytes, count);
    int ok = feof(stream) && !ferror(stream);
    fclose(stream);
    if (!ok)
        return 0;
    Sha256_Final(&hash, digest);
    Sha256_ToHex(digest, hex);
    return 1;
}
#endif
