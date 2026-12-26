/* The menu precompiler (src/PC/botlib/l_precomp.c and l_script.c) reads menu
 * files, which a server can supply in a downloaded IWD. Long include names,
 * long pasted tokens, long file names and doubled path separators must stay
 * inside their buffers, and so must a file whose archive names a wrong length
 * for it; ordinary menus read the same tokens as before. */
#include "common_types.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int PC_LoadSourceHandle(const char *filename);
extern int PC_ReadTokenHandle(int handle, pc_token_t *pc_token);
extern int PC_FreeSourceHandle(int handle);

source_t *sourceFiles[64];
define_t *globaldefines;
int numtokens;

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

/* A small in-memory file system: name -> text. */
static struct {
    const char *name;
    const char *text;
    int claimed; /* the length its archive names, when that is not the text's own */
} files[16];
static int fileCount;
static const char *openText;
static int openOffset;
static char lastOpened[1024];

static void add_file(const char *name, const char *text)
{
    CHECK(fileCount < (int)(sizeof(files) / sizeof(files[0])));
    files[fileCount].name = name;
    files[fileCount].text = text;
    ++fileCount;
}

int FS_FOpenFileRead(const char *filename, fileHandle_t *file, qboolean uniqueFILE)
{
    (void)uniqueFILE;
    snprintf(lastOpened, sizeof(lastOpened), "%s", filename);
    for (int i = 0; i < fileCount; ++i) {
        if (!strcmp(files[i].name, filename)) {
            openText = files[i].text;
            openOffset = 0;
            *file = 1;
            return files[i].claimed ? files[i].claimed : (int)strlen(openText);
        }
    }
    *file = 0;
    return -1;
}

int FS_Read(void *buffer, int len, fileHandle_t f)
{
    CHECK(f == 1 && openText && len >= 0);
    const int left = (int)strlen(openText) - openOffset;
    if (len > left)
        len = left;
    memcpy(buffer, openText + openOffset, (size_t)len);
    openOffset += len;
    return len;
}

void FS_FCloseFile(fileHandle_t f)
{
    CHECK(f == 1);
    openText = NULL;
}

void Com_Printf(const char *fmt, ...)
{
    if (getenv("MENU_DEBUG")) {
        va_list args;
        va_start(args, fmt);
        vfprintf(stderr, fmt, args);
        va_end(args);
    }
}

void Com_DPrintf(const char *fmt, ...)
{
    (void)fmt;
}

void Com_Error(int code, const char *fmt, ...)
{
    fprintf(stderr, "unexpected error %d: %s\n", code, fmt);
    abort();
}

int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int length = vsnprintf(dest, (size_t)size, fmt, args);
    va_end(args);
    dest[size - 1] = '\0';
    return length;
}

void *Z_MallocInternal(int size)
{
    return calloc(1, (size_t)size);
}

void Z_FreeInternal(void *ptr)
{
    free(ptr);
}

/* The menus here have no comments, so the text is used as it is. */
int Com_Compress(char *data_p)
{
    return (int)strlen(data_p);
}

int I_stricmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}

int I_strnicmp(const char *a, const char *b, int n)
{
    return strncasecmp(a, b, (size_t)n);
}

/* Reads every token of a menu file; returns how many were read. */
static int read_all(const char *name, char tokens[][1024], int max)
{
    pc_token_t token;
    int count = 0;
    int handle = PC_LoadSourceHandle(name);

    if (!handle)
        return -1;
    while (PC_ReadTokenHandle(handle, &token)) {
        CHECK(memchr(token.string, 0, sizeof(token.string)) != NULL);
        if (count < max)
            snprintf(tokens[count], sizeof(tokens[0]), "%s", token.string);
        ++count;
    }
    PC_FreeSourceHandle(handle);
    return count;
}

static char *repeat(char c, size_t n, const char *prefix, const char *suffix)
{
    size_t p = strlen(prefix), s = strlen(suffix);
    char *text = malloc(p + n + s + 1);
    memcpy(text, prefix, p);
    memset(text + p, c, n);
    memcpy(text + p + n, suffix, s + 1);
    return text;
}

int main(void)
{
    char tokens[8][1024];

    /* An ordinary menu with an include reads the included tokens. */
    add_file("ui/plain.menu", "#include \"ui/inc.menu\"\nmenuDef { name \"x\" }\n");
    add_file("ui/inc.menu", "#define W 640\nW\n");
    CHECK(read_all("ui/plain.menu", tokens, 8) == 6);
    CHECK(!strcmp(tokens[0], "640") && !strcmp(tokens[1], "menuDef") && !strcmp(tokens[4], "x"));

    /* A doubled separator in an include name is collapsed in place. */
    add_file("ui/sep.menu", "#include \"ui//inc.menu\"\nend\n");
    CHECK(read_all("ui/sep.menu", tokens, 8) == 2);
    CHECK(!strcmp(lastOpened, "ui/inc.menu"));

    /* An include of a long name that does not exist is refused cleanly. */
    char *quoted = repeat('b', 900, "#include \"", ".menu\"\n");
    add_file("ui/longinc.menu", quoted);
    CHECK(read_all("ui/longinc.menu", tokens, 8) == 0);

    /* The <...> form with many long parts is refused cleanly too. */
    char *angled = repeat('c', 900, "#include <", " d e f g h i j k l m n o p q r s t u v w x y z>\n");
    add_file("ui/angle.menu", angled);
    CHECK(read_all("ui/angle.menu", tokens, 8) == 0);

    /* A long menu name whose first 63 characters name a real file loads, and
       the name kept for messages fits its field. */
    char *longName = repeat('e', 900, "ui/", ".menu");
    char *shortName = repeat('e', 60, "ui/", "");
    add_file(shortName, "ok\n");
    CHECK(read_all(longName, tokens, 8) == 1);
    CHECK(!strcmp(tokens[0], "ok"));

    /* Pasting two long names gives a token that ends inside its buffer. */
    char *paste = repeat('f', 1000, "#define CAT(a, b) a##b\nCAT(", ", ");
    char *pasteRight = repeat('g', 1000, paste, ")\nafter\n");
    add_file("ui/paste.menu", pasteRight);
    int pasted = read_all("ui/paste.menu", tokens, 8);
    CHECK(pasted == 2);
    CHECK(strlen(tokens[0]) == 1023 && tokens[0][0] == 'f' && tokens[0][1022] == 'g');
    CHECK(!strcmp(tokens[1], "after"));

    /* Mod menus paste a quoted number onto a button's dvar name. */
    add_file("ui/paste2.menu", "#define CAT(a, b) a##b\n"
                               "#define BUTTON(id) dvar \"choice_\" ## id\n"
                               "#define STRING(x) #x\n"
                               "CAT(menu, Def) BUTTON(\"1\") BUTTON(\"4\") text STRING(label)\n");
    CHECK(read_all("ui/paste2.menu", tokens, 8) == 7);
    CHECK(!strcmp(tokens[0], "menuDef"));
    CHECK(!strcmp(tokens[1], "dvar") && !strcmp(tokens[2], "choice_1"));
    CHECK(!strcmp(tokens[3], "dvar") && !strcmp(tokens[4], "choice_4"));
    CHECK(!strcmp(tokens[5], "text") && !strcmp(tokens[6], "label"));

    /* An archive that names a wrong length for a menu: what is there is read, and nothing past it.
       Every length up to twice the text's own is tried, and one far beyond it. */
    static const char menu[] = "menuDef { name \"end\" /* note */ #define W 640\n rect 0 0 W \"480\" }";
    add_file("ui/length.menu", menu);
    int whole = read_all("ui/length.menu", tokens, 8);
    CHECK(whole == 10);
    for (int length = 1; length <= 2 * (int)sizeof(menu); ++length) {
        files[fileCount - 1].claimed = length;
        int count = read_all("ui/length.menu", tokens, 8);
        CHECK(length < (int)sizeof(menu) - 1 ? count >= 0 && count <= whole : count == whole);
    }
    files[fileCount - 1].claimed = 1 << 24;
    CHECK(read_all("ui/length.menu", tokens, 8) == whole);

    free(quoted);
    free(angled);
    free(longName);
    free(shortName);
    free(paste);
    free(pasteRight);
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("menu source: includes, long names, pasted tokens, path separators and wrong lengths stay in bounds");
    return 0;
}
