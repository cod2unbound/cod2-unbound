/* A server's web redirect (CL_ParseWWWDownload, src/PC/client_mp/cl_parse_mp.c):
 * - The request to fetch a file from a web page outside the game (flag 2):
 *   the original opened whatever address the server sent with the system's
 *   handler and quit the game. Now the connection ends, the game keeps
 *   running and asks first (cl_web_question.c, cl_box.c, both linked in
 *   whole): nothing is opened without Yes, and with Yes exactly the address
 *   that was shown. The opening call is a stand-in: no page is opened here.
 * - An address or a file name too long for the client's fields is refused
 *   (answered "ack" then "fail", so the server sends the file itself), never
 *   fetched or installed under a name cut short.
 * - An ordinary redirect starts the download as before. */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#include "www_download.h"
#include "PC/client_mp/cl_box.h"
#include "PC/client_mp/cl_web_question.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

struct clientStatic_t cls;
static LegacyHacks legacyStorage;
LegacyHacks *legacyHacks = &legacyStorage;
static LegacyHacks *legacyPointer = &legacyStorage;
byte **download_ui_ptr = (byte **)&legacyPointer;
static dvar_t developerDvar;
const dvar_t *com_developer = &developerDvar;

static char wwwRemoteName[64];
static struct {
    char server[sizeof(cls.servername)];
    char file[sizeof(cls.originalDownloadName)];
    int started;
    int pending;
} wwwRetry;

static const char *sentAddress;
static int sentFlags;
static int opened, quits, begun, errors, acks, fails, bbl8rs;
static char begunAddress[1024], lastError[1024];

char *MSG_ReadString(msg_t *msg) { (void)msg; return (char *)sentAddress; }
int MSG_ReadLong(msg_t *msg)
{
    static int which;
    (void)msg;
    return (which++ & 1) ? sentFlags : 600000;
}
void Sys_OpenURL(const char *url, int activate) { (void)url; (void)activate; ++opened; }
static char openedAddress[1024];
static int browserAnswers = 1;
int Sys_OpenWebPage(const char *address)
{
    snprintf(openedAddress, sizeof(openedAddress), "%s", address);
    ++opened;
    return browserAnswers;
}

/* The engine around the box. Every letter is half its height wide. */
static clientActive_t client;
static clientConnection_t connection;
static clientActive_t *clientPointer = &client;
static clientConnection_t *connectionPointer = &connection;
void *imp_cl = &clientPointer;
void *imp_clc = &connectionPointer;
static qkey_t keyStates[256];
qkey_t *keys = keyStates;
static int now = 1000, language, pictures = 1;
static char drawn[4096], chosenText[64];
static float widest, boxHeight;
static struct Material_s { int unused; } *const pictureHandle = (struct Material_s *)&now;
static Bool isDefault(MaterialHandle handle) { return !pictures && (void *)handle == (void *)pictureHandle; }
refexport_t re = { .Material_IsDefault = isDefault };
int Sys_Milliseconds(void) { return now; }
int SEH_GetCurrentLanguage(void) { return language; }
MaterialHandle CL_RegisterMaterialNoMip(const char *name, int track)
{
    (void)track;
    return (MaterialHandle)(strcmp(name, "white") ? (void *)pictureHandle : (void *)&language);
}
void CL_DrawStretchPic(float x, float y, float w, float h, int ha, int va, float s1, float t1, float s2, float t2,
                       const vec_t *color, MaterialHandle material)
{
    (void)x; (void)y; (void)w; (void)va; (void)s1; (void)t1; (void)s2; (void)t2; (void)color;
    if (h > boxHeight && ha != 4)
        boxHeight = h;
    if (!pictures && (void *)material == (void *)pictureHandle)
        ++failures; /* the "missing" pattern */
}
FontHandle UI_GetFontHandle(int font, float scale) { (void)font; (void)scale; return NULL; }
int CL_TextWidth(const char *text, int maxChars, FontHandle font) { (void)maxChars; (void)font; return (int)strlen(text) * 24; }
float CL_NormalizedTextScale(FontHandle font, float scale) { (void)font; return scale; }
void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int ha, int va, float scale,
                 const vec_t *color, int style)
{
    float width = (float)strlen(text) * 24.0f * scale;
    (void)maxChars; (void)font; (void)x; (void)y; (void)ha; (void)va; (void)style;
    if (width > widest)
        widest = width;
    snprintf(drawn + strlen(drawn), sizeof(drawn) - strlen(drawn), "%s\n", text);
    if (scale > 0.33f && scale < 0.34f && color[2] < 0.6f)
        snprintf(chosenText, sizeof(chosenText), "%s", text);
}
/* A 16:9 screen of 1920 by 1080. */
void CalcScreenX(float *x, int align) { *x = align == 4 ? *x * 3.0f : *x * 2.25f + 240.0f; }
void CalcScreenY(float *y, int align) { (void)align; *y *= 2.25f; }
int UI_PlayLocalSoundAliasByName(const char *name) { (void)name; return 0; }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    int length;
    va_list ap;
    va_start(ap, fmt);
    length = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return length;
}
void Cbuf_ExecuteText(int when, const char *text) { (void)when; if (strstr(text, "quit")) ++quits; }
void CL_AddReliableCommand(const char *command)
{
    if (!strcmp(command, "wwwdl ack")) ++acks;
    else if (!strcmp(command, "wwwdl fail")) ++fails;
    else if (!strcmp(command, "wwwdl bbl8r")) ++bbl8rs;
}
void DL_CancelDownload(void) {}
int DL_BeginDownload(const char *local, const char *remote, int debug)
{
    (void)local;
    (void)debug;
    snprintf(begunAddress, sizeof(begunAddress), "%s", remote);
    ++begun;
    return 1;
}
const char *DL_FailureReason(void) { return ""; }
int DL_FailureIsLocal(void) { return 0; }
int CL_ClearStaticDownload(void) { return 0; }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...)
{
    va_list ap;
    (void)code;
    va_start(ap, fmt);
    vsnprintf(lastError, sizeof(lastError), fmt, ap);
    va_end(ap);
    ++errors;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
char *Dvar_GetString(const char *name) { (void)name; return "/game/home"; }
void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity)
{
    snprintf(ospath, capacity, "%s/%s%s/", base, game, qpath);
}

#include "www_redirect_source.h"

static void redirect(const char *local, const char *address, int flags)
{
    msg_t msg;
    memset(&msg, 0, sizeof(msg));
    memset(&cls, 0, sizeof(cls));
    snprintf(cls.downloadName, sizeof(cls.downloadName), "%s", local);
    snprintf(cls.downloadTempName, sizeof(cls.downloadTempName), "%s.tmp", local);
    snprintf(legacyStorage.cl_downloadName, sizeof(legacyStorage.cl_downloadName), "%s", local);
    sentAddress = address;
    sentFlags = flags;
    opened = quits = begun = errors = acks = fails = bbl8rs = 0;
    begunAddress[0] = lastError[0] = '\0';
    CL_ParseWWWDownload(&msg);
}

enum { ENTER = 0x0d, ESCAPE = 0x1b, UP = 0x9a, DOWN = 0x9b, TAB = 0x09, MOUSE1 = 0xc8 };
static int pointerX, pointerY;

/* One frame of the menus. */
static void frame(void)
{
    now += 16;
    drawn[0] = chosenText[0] = '\0';
    widest = boxHeight = 0.0f;
    CL_WebQuestionFrame(pointerX, pointerY);
}

static int keyDown(int key)
{
    keyStates[key].down = 1;
    return CL_BoxKeyEvent(key, 1, ++keyStates[key].repeats > 1, (unsigned)now);
}

static void keyUp(int key)
{
    keyStates[key].down = keyStates[key].repeats = 0;
    CL_BoxKeyEvent(key, 0, 0, (unsigned)now);
}

static int press(int key)
{
    int taken = keyDown(key);
    keyUp(key);
    frame();
    return taken;
}

/* The request arrives, the engine drops the connection, the menu comes up. */
static void ask(const char *file, const char *address)
{
    connection.state = CA_CONNECTED;
    openedAddress[0] = '\0';
    redirect(file, address, 2);
    connection.state = CA_DISCONNECTED;
    frame();
}

static void quiet(void)
{
    now += 1000;
    frame();
}

#define SHOWS(text) (strstr(drawn, text) != NULL)

static void question(void)
{
    static const char page[] = "https://maps.example.net/cod2/coastal_pack.iwd";
    char longAddress[256], longFile[64];
    int i;

    /* The four boxes, word for word. */
    ask("main/coastal_pack.iwd", page);
    CHECK(errors == 1 && !strcmp(lastError, ";") && bbl8rs == 1 && !opened && !quits && !begun);
    CHECK(SHOWS("Open this web page?\nThis server asks you to get coastal_pack.iwd from a web\npage:\n"));
    CHECK(SHOWS("\nmaps.example.net\nhttps://maps.example.net/cod2/coastal_pack.iwd\n"));
    CHECK(SHOWS("It opens in your browser. The game keeps running.\nYes\nNo\n"));
    CHECK(!strcmp(chosenText, "No"));
    quiet();
    CHECK(press(UP) && !strcmp(chosenText, "Yes") && !opened);
    CHECK(press(ENTER) && opened == 1 && !strcmp(openedAddress, page));
    CHECK(SHOWS("The page is open in your browser\nGet coastal_pack.iwd there, then join the server again.\n"
                "maps.example.net\nhttps://maps.example.net/cod2/coastal_pack.iwd\nExit\n"));
    CHECK(!strcmp(chosenText, "Exit") && !quits);
    quiet();
    press(ENTER);
    CHECK(!CL_BoxActive() && !drawn[0] && opened == 1);
    browserAnswers = 0;
    ask("main/coastal_pack.iwd", page);
    quiet();
    press(UP);
    press(ENTER);
    CHECK(opened == 1 && SHOWS("The page couldn\x92t be opened\nOpen this address in your browser yourself to get\n") &&
          SHOWS("coastal_pack.iwd, then join the server again.\nmaps.example.net\n") && SHOWS("\nExit\n"));
    quiet();
    press(ESCAPE);
    CHECK(!CL_BoxActive() && opened == 1);
    browserAnswers = 1;

    /* Every way to say no. */
    ask("main/coastal_pack.iwd", page);
    quiet();
    press(ENTER);
    CHECK(!CL_BoxActive() && !opened);
    ask("main/coastal_pack.iwd", page);
    quiet();
    press(UP);
    press(ESCAPE);
    CHECK(!CL_BoxActive() && !opened);
    ask("main/coastal_pack.iwd", page);
    quiet();
    for (i = 0; i < 256; ++i) {
        if (i != ENTER && i != 0xbf && i != ESCAPE && i != MOUSE1 && i != '`' && i != '~')
            CHECK(press(i));
    }
    CHECK(CL_BoxActive() && !opened);
    connection.state = CA_CONNECTING;
    frame();
    CHECK(!CL_BoxActive() && !opened);

    /* A key or button that was down when the box appeared, also after the engine let
       all keys go at time 0 and the keyboard repeats it, and a press right after. */
    pointerX = 320;
    pointerY = 310;
    keyDown(ENTER);
    keyDown(MOUSE1);
    ask("main/coastal_pack.iwd", page);
    keyStates[ENTER].down = keyStates[ENTER].repeats = 0;
    CL_BoxKeyEvent(ENTER, 0, 0, 0);
    quiet();
    CHECK(keyDown(ENTER) && CL_BoxActive() && keyDown(MOUSE1) && CL_BoxActive());
    keyUp(ENTER);
    keyUp(MOUSE1);
    keyDown(ENTER);
    CHECK(!CL_BoxActive() && !opened);
    keyUp(ENTER);
    ask("main/coastal_pack.iwd", page);
    CHECK(press(MOUSE1) && CL_BoxActive() && !opened);
    keyDown(MOUSE1);
    now += 1000;
    keyDown(MOUSE1);
    frame();
    CHECK(CL_BoxActive() && !opened);
    keyUp(MOUSE1);

    /* The pointer: at rest on Yes it chooses nothing, moved there it does. */
    CHECK(!strcmp(chosenText, "No"));
    ++pointerX;
    frame();
    frame();
    CHECK(!strcmp(chosenText, "Yes"));
    pointerY = 335;
    frame();
    frame();
    CHECK(!strcmp(chosenText, "No"));
    /* From Yes to No with the click in the same frame: the click counts where the pointer is. */
    pointerY = 310;
    frame();
    frame();
    CHECK(!strcmp(chosenText, "Yes"));
    pointerY = 335;
    CL_WebQuestionPointer(pointerX, pointerY);
    CHECK(press(MOUSE1) && !CL_BoxActive() && !opened);
    ask("main/coastal_pack.iwd", page);
    quiet();
    pointerY = 200;
    frame();
    CHECK(press(MOUSE1) && CL_BoxActive() && !opened);
    pointerX = 250;
    pointerY = 310;
    frame();
    CHECK(press(MOUSE1) && CL_BoxActive() && !opened);
    pointerX = 320;
    frame();
    press(MOUSE1);
    CHECK(opened == 1 && !strcmp(openedAddress, page));
    /* The press that said Yes does not close the next box. */
    CHECK(CL_BoxActive() && SHOWS("The page is open"));
    connection.state = CA_CONNECTING;
    frame();

    /* The console over the box gets the keys. */
    ask("main/coastal_pack.iwd", page);
    quiet();
    client.keyCatchers = 1;
    CHECK(!press(ENTER) && CL_BoxActive());
    client.keyCatchers = 8;

    /* A long address and a long name are cut; what opens is whole. */
    memset(longAddress, 'p', sizeof(longAddress));
    memcpy(longAddress, "https://downloads.example.org/", 30);
    strcpy(longAddress + 240, "collection.iwd");
    memset(longFile, 'n', sizeof(longFile));
    memcpy(longFile, "main/", 5);
    strcpy(longFile + 59, ".iwd");
    ask(longFile, longAddress);
    CHECK(SHOWS("\ndownloads.example.org\nhttps://downloads.example.org/p") && SHOWS("p \x85 tion.iwd\n") && SHOWS("nnn.iwd"));
    CHECK(widest <= 335.0f);
    quiet();
    press(UP);
    press(ENTER);
    CHECK(opened == 1 && !strcmp(openedAddress, longAddress));
    /* A host too long for its line keeps its end, and dots are plain where the font has no sign. */
    language = 6;
    memset(longAddress, 'h', sizeof(longAddress));
    memcpy(longAddress, "https://known.example.", 22);
    strcpy(longAddress + 90, ".other.example/a");
    ask("main/^1red^7\n.iwd", longAddress);
    CHECK(SHOWS("\n...h") && SHOWS("hh.other.example\n") && !SHOWS("\nknown.example") && widest <= 335.0f);
    CHECK(SHOWS("get red.iwd from") && !SHOWS("^") && !SHOWS("\x85"));
    language = 0;

    /* A mod without the pop-up pictures: a plain fill. */
    pictures = 0;
    frame();
    CHECK(boxHeight > 150.0f);
    pictures = 1;
    connection.state = CA_CONNECTING;
    frame();
}

int main(void)
{
    static char longAddress[400], longLocal[128];
    static const char *const refused[] = { "file:///Applications/Calculator.app", "ftp://files.example.net/a.iwd",
                                           "https://known.example@other.example/", "http://maps.example.net/^1a" };
    size_t i;

    /* An ordinary redirect. */
    redirect("main/zz_custom.iwd", "http://127.0.0.1:8080/main/zz_custom.iwd", 0);
    CHECK(begun == 1 && acks == 1 && !fails && !opened && !quits);
    CHECK(!strcmp(begunAddress, "http://127.0.0.1:8080/main/zz_custom.iwd"));

    question();

    /* Any other address: no question, and it is not shown. */
    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i) {
        ask("main/^1zz_custom.iwd", refused[i]);
        CHECK(!opened && !quits && !begun && !CL_BoxActive() && !drawn[0]);
        CHECK(errors == 1 && !strcmp(lastError, "The server asks you to get 'main/zz_custom.iwd' from a web page, "
                                                "at an address that is not a web address.\n"));
    }

    /* An address longer than the client keeps. */
    memset(longAddress, 'a', sizeof(longAddress) - 1);
    memcpy(longAddress, "http://127.0.0.1/", 17);
    redirect("main/zz_custom.iwd", longAddress, 0);
    CHECK(begun == 0 && acks == 1 && fails == 1);

    /* A local name longer than the client keeps for installing. */
    snprintf(longLocal, sizeof(longLocal), "main/%s.a1b2c3d4.iwd",
             "coastal_long_named_custom_map_pack_for_tests_v1");
    CHECK(strlen(longLocal) >= sizeof(cls.originalDownloadName));
    redirect(longLocal, "http://127.0.0.1:8080/main/short.iwd", 0);
    CHECK(begun == 0 && acks == 1 && fails == 1);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
