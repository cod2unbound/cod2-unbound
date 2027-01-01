/* One bounded texture per cached URL. Always resample to the renderer's
   fixed staging size, then draw at the original aspect ratio. */
#include "PC/client_mp/cl_web_address.h"
#include "PC/qcommon/cod2x_http.h"

enum { PICTURE_SLOTS = 32, PICTURE_LIMIT = 2560*1024 };
typedef struct {
    char address[256];
    byte *data;
    float aspect;
    unsigned used, failed;
    int running, changed, retired;
} MenuPicture;

static MenuPicture pictures[PICTURE_SLOTS];
static int pendingPictures;

static void PicturesClear(void)
{
    for (int i = 0; i < PICTURE_SLOTS; ++i) {
        MenuPicture *p = pictures+i;
        free(p->data);
        p->data = NULL;
        if (p->running)
            p->retired = 1;
        else
            memset(p, 0, sizeof(*p));
    }
}

static int PictureDecode(MenuPicture *p, const byte *file, size_t size)
{
    if (!file || size < 54 || size > PICTURE_LIMIT || memcmp(file, "BM", 2))
        return 0;
    unsigned start = PreviewWord(file+10), header = PreviewWord(file+14);
    unsigned width = PreviewWord(file+18), height = PreviewWord(file+22);
    int top = height >> 31;
    if (top)
        height = 0u-height;
    unsigned format = PreviewWord(file+26), bpp = (format >> 16)/8;
    if (header < 40 || header > size-14 || start < 14+header || start >= size ||
        (format != 0x180001 && format != 0x200001) || PreviewWord(file+30) ||
        !width || width > 8192 || !height || height > 8192)
        return 0;
    unsigned stride = (width*bpp+3) & ~3u;
    if (height > (size-start)/stride)
        return 0;
    p->data = malloc(320*240*4);
    if (!p->data)
        return 0;
    unsigned alpha = 0;
    for (unsigned y = 0; y < 240; ++y) {
        unsigned row = y*height/240;
        const byte *src = file+start+(top ? row : height-1-row)*stride;
        for (unsigned x = 0; x < 320; ++x) {
            byte *out = p->data+(y*320+x)*4;
            const byte *in = src+(x*width/320)*bpp;
            memcpy(out, in, 3);
            out[3] = bpp == 3 ? 255 : in[3];
            alpha |= out[3];
        }
    }
    if (!alpha)
        for (int i = 3; i < 320*240*4; i += 4)
            p->data[i] = 255;
    p->aspect = (float)width/height;
    p->changed = 1;
    return 1;
}

extern int Sys_Milliseconds(void);
static void PictureArrived(MenuPicture *p, const byte *data, size_t length)
{
    if (!p->running)
        return;
    --pendingPictures;
    p->running = 0;
    if (p->retired)
        memset(p, 0, sizeof(*p));
    else if (!PictureDecode(p, data, length))
        p->failed = (unsigned)Sys_Milliseconds();
}

#if COD2_HOSTED
#include "ui_cod2x_picture147/01.inc"
#else
static void PictureResponse(void *context, const Cod2xHttpResponse *response)
{
    int ok = response->status == 200 && !response->error[0];
    PictureArrived(context, ok ? (const byte *)response->body : NULL, ok ? response->length : 0);
}

static int PictureFetch(MenuPicture *p)
{
    Cod2xHttpRequest request = {0};
    request.url = p->address;
    request.maxBody = PICTURE_LIMIT;
    request.timeoutMs = 15000;
    request.publicPicture = 1;
    request.method = "GET";
    return Cod2x_HttpStart(&request, PictureResponse, p);
}
#endif

static MenuPicture *PictureFind(const char *url)
{
    webAddress_t dest;
    if (!url || !*url || !CL_CheckWebAddress(url, &dest))
        return NULL;
    unsigned now = (unsigned)Sys_Milliseconds();
    MenuPicture *entry = NULL, *old = NULL;
    for (int i = 0; i < PICTURE_SLOTS; ++i) {
        MenuPicture *p = pictures+i;
        if (p->retired)
            continue;
        if (!strcmp(p->address, dest.text)) {
            p->used = now;
            if (p->data || p->running || now-p->failed < 60000)
                return p;
            entry = p;
            break;
        }
        if (!p->running && (!p->address[0] || (now-p->used > 5000 && (!old || now-p->used > now-old->used))))
            old = p;
    }
    if (!entry)
        entry = old;
    if (!entry || pendingPictures >= 4)
        return NULL;
    free(entry->data);
    memset(entry, 0, sizeof(*entry));
    I_strncpyz(entry->address, dest.text, sizeof(entry->address));
    entry->used = now;
    entry->running = 1;
    ++pendingPictures;
    /* A test updater may send a real public URL. Never follow it. */
    const char *test = getenv("COD2X_TEST_SERVICE_URL");
    if ((test && *test) || !PictureFetch(entry))
        PictureArrived(entry, NULL, 0);
    return entry;
}

static int PictureDraw(const char *url, const rectDef_t *box)
{
    MenuPicture *p = PictureFind(url);
    if (!p || !p->data)
        return 0;
    MaterialHandle material = R_Cod2xPreviewImage(2+(int)(p-pictures), p->data, p->changed);
    if (!material)
        return 0;
    p->changed = 0;
    float w = fminf(box->w, box->h*p->aspect);
    float h = w/p->aspect;
    UI_DrawHandlePic(box->x+(box->w-w)/2, box->y+(box->h-h)/2, w, h,
                     box->horzAlign, box->vertAlign, previewWhite, material);
    return 1;
}
