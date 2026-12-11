#if COD2_APPLE_SDK
#if defined(__APPLE__) && !defined(COD2_ENGINE_ONLY)
#include "platform/macos_shader_choice.h"
#endif
static int MacShader_IdentifierChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

/* Apple GL's ARB linker mishandles declared but unwritten color outputs:
 * sky coordinates become constant, despite a successful compilation. Removing
 * an unused alias preserves the program's instructions and output values. */
static void MacShader_RemoveUnusedOutputs(char *code)
{
    char *declaration = code;
    while ((declaration = strstr(declaration, "OUTPUT ")) != NULL) {
        char *name = declaration + 7;
        while (*name == ' ' || *name == '\t') ++name;
        size_t length = 0;
        while (MacShader_IdentifierChar(name[length])) ++length;
        char *end = strchr(name, ';');
        if (!length || !end) break;
        int used = 0;
        for (char *scan = code; *scan; ++scan) {
            if (scan >= declaration && scan <= end) continue;
            if ((scan == code || !MacShader_IdentifierChar(scan[-1])) &&
                !strncmp(scan, name, length) && !MacShader_IdentifierChar(scan[length])) {
                used = 1;
                break;
            }
        }
        if (used) declaration = end + 1;
        else memmove(declaration, end + 1, strlen(end + 1) + 1);
    }
}

/* Native cache generated locally by tools/macos-port/extract_shaders.py. */
static void *MacShader_ReadCache(const char *name, UINT32 *size)
{
    const char *root = getenv("COD2_MAC_SHADER_CACHE");
    char path[1024];
    FILE *file;
    long length;
    void *data;

    if (!root || !name || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") != strlen(name) ||
        snprintf(path, sizeof(path), "%s/%s", root, name) >= sizeof(path))
        return NULL;
    file = fopen(path, "rb");
    if (!file)
        return NULL;
    if (fseek(file, 0, SEEK_END) || (length = ftell(file)) < 0 || length > 1024 * 1024 || fseek(file, 0, SEEK_SET)) {
        fclose(file);
        return NULL;
    }
    data = calloc(1, (size_t)length + 1);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (UINT32)length;
    return data;
}

HRESULT MacD3DXCompileShader(const char *name, const char *source, UINT length, const char *profile,
                             void **shader, void **messages)
{
    char cacheName[256];
    char constantName[256];
    char marker[280];
#if !defined(COD2_X64)
    const char *extension = strrchr(name, '.');
#endif
    UINT32 size;
    char *code;
    char *program;
    int markerSize;
    int vertex = profile && profile[0] == 'v';

#if defined(__APPLE__) && !defined(COD2_ENGINE_ONLY)
    /* Reached only when approximate shaders were chosen: the app layer stops any other
     * start without a cache (platform/macos_shader_choice.h). Tools read this line. */
    if (!MacShaderChoice_CacheNamed()) {
#else
    if (!getenv("COD2_MAC_SHADER_CACHE")) {
#endif
        static int reported;
        if (!reported) {
#if defined(__APPLE__) && !defined(COD2_ENGINE_ONLY)
            fputs("Using generic shaders: approximate shaders were chosen; lighting, sky and water differ "
                  "from the original. COD2_MAC_SHADER_CACHE names the original shaders.\n", stderr);
#else
            fputs("Using generic shaders: set COD2_MAC_SHADER_CACHE to a locally extracted Mac 1.3 shader cache.\n", stderr);
#endif
            reported = 1;
        }
        return D3DXCompileShader(source, length, NULL, NULL, NULL, profile, 0, shader, messages, NULL);
    }
    *shader = NULL;
    if (messages)
        *messages = NULL;
#if defined(COD2_X64)
    /* Material_LoadPassShader (Mac 0x103c50-0x103cb1) replaces the last five
     * filename bytes with the stage extension before calling the compiler.
     * Its native wrapper receives that original filename, not the lookup key. */
    size_t nameLength = strlen(name);
    if (nameLength < 5 || nameLength - 5 > sizeof(cacheName) - 5)
        return (HRESULT)0x88760b59;
    snprintf(cacheName, sizeof(cacheName), "%.*s.%s", (int)(nameLength - 5), name, vertex ? "vs" : "ps");
    /* Mac 0x134129 uses substring tests, with .vs taking precedence. The
     * selected Apple display provider returns card type zero, using the a
     * vertex variant; the omitted n variants require the old NVIDIA backend. */
    vertex = strstr(cacheName, ".vs") != NULL;
    strcat(cacheName, vertex ? "a" : "e");
    snprintf(constantName, sizeof(constantName), "%.*sc", (int)strlen(cacheName) - 2, cacheName);
#else
    if (!extension || (size_t)(extension - name) >= sizeof(cacheName) - 4)
        return (HRESULT)0x88760b59;
    snprintf(cacheName, sizeof(cacheName), "%.*s.%s", (int)(extension - name), name, vertex ? "vsa" : "pse");
    snprintf(constantName, sizeof(constantName), "%.*s.%s", (int)(extension - name), name, vertex ? "vc" : "pc");
#endif
    code = MacShader_ReadCache(cacheName, &size);
#if defined(COD2_X64)
    /* Mac 0x134325 returns S_OK with null outputs for an absent map entry.
     * Material_LoadPassShader reports its separate NULL-shader diagnostic. */
    if (!code)
        return 0;
    if (strncmp(code, vertex ? "!!ARBvp1.0" : "!!ARBfp1.0", 10)) {
#else
    if (!code || strncmp(code, vertex ? "!!ARBvp1.0" : "!!ARBfp1.0", 10)) {
#endif
        fprintf(stderr, "Missing or invalid native shader cache entry: %s\n", cacheName);
        free(code);
        return (HRESULT)0x88760b59;
    }
    markerSize = snprintf(marker, sizeof(marker), "\n#COD2CTAB:%s\n", constantName);
    program = malloc(size + markerSize + 1);
    if (!program) {
        free(code);
        return (HRESULT)0x8007000e;
    }
    memcpy(program, code, size);
    memcpy(program + size, marker, markerSize + 1);
    if (vertex) MacShader_RemoveUnusedOutputs(program);
#if defined(COD2_X64)
    /* Mac 0x13423f reports the final string length, including its terminator. */
    *shader = CD3DXBuffer_Create(program, (UINT32)strlen(program) + 1);
#else
    *shader = CD3DXBuffer_Create(program, size + markerSize + 1);
#endif
    free(program);
    free(code);
    return 0;
}

HRESULT D3DXGetShaderConstantTable(const void *function, void **constantTable)
{
    const char *marker = function ? strstr(function, "\n#COD2CTAB:") : NULL;
    CD3DXConstantTableImpl *table = calloc(1, sizeof(*table));
    UINT32 size = 32;
    byte *data = NULL;

    *constantTable = NULL;
    if (!table)
        return (HRESULT)0x8007000e;
    if (marker) {
        char name[256];
        size_t length;
        marker += strlen("\n#COD2CTAB:");
        length = strcspn(marker, "\n\r");
        if (length >= sizeof(name))
            goto invalid;
        memcpy(name, marker, length);
        name[length] = 0;
        data = MacShader_ReadCache(name, &size);
        if (!data || size < 28)
            goto invalid;
        /* CTAB offsets remain 32-bit; validate every record before engine use. */
        unsigned int count, offset;
        memcpy(&count, data + 12, 4);
        memcpy(&offset, data + 16, 4);
        if (count > 256 || offset > size || count > (size - offset) / 20)
            goto invalid;
        for (unsigned int i = 0; i < count; ++i) {
            unsigned int nameOffset, typeOffset;
            memcpy(&nameOffset, data + offset + i * 20, 4);
            memcpy(&typeOffset, data + offset + i * 20 + 12, 4);
            if (nameOffset >= size || !memchr(data + nameOffset, 0, size - nameOffset) ||
                typeOffset > size || size - typeOffset < 16)
                goto invalid;
        }
    } else {
        data = calloc(1, size);
        if (!data)
            goto invalid;
    }
    table->vtable = vtbl_CD3DXConstantTable;
    table->refCount = 1;
    table->data = data;
    table->size = size;
    *constantTable = table;
    return 0;
invalid:
    free(data);
    free(table);
    return (HRESULT)0x88760b59;
}
#endif
