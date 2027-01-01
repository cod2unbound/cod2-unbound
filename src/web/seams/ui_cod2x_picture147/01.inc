/* A website cannot inspect the resolved peer. Require a public-network
   fetch or a CoD2x origin, with no redirects or ambient credentials. */
#include <emscripten.h>
EMSCRIPTEN_KEEPALIVE void Cod2x_PictureResult(int slot, const byte *data, int size)
{
    if ((unsigned)slot < PICTURE_SLOTS && size >= 0)
        PictureArrived(pictures+slot, data, (size_t)size);
}

EM_JS(int, PictureFetchBrowser, (int slot, const char *path, int limit), {
    let url;
    try { url = new URL(UTF8ToString(path)); } catch (e) { return 0; }
    if (url.protocol !== 'https:' || url.port || url.username || url.password) return 0;
    if (url.hostname !== 'cod2x.me' && url.hostname !== 'master.cod2x.me' &&
        !('targetAddressSpace' in Request.prototype)) return 0;
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 15000);
    (async () => {
        let ptr = 0, bytes = 0;
        try {
            const response = await fetch(url.href, {credentials:'omit', redirect:'error',
                referrerPolicy:'no-referrer', targetAddressSpace:'public', signal:controller.signal});
            if (response.status !== 200 || !response.body) return;
            const reader = response.body.getReader();
            const data = new Uint8Array(limit);
            for (;;) {
                const part = await reader.read();
                if (part.done) break;
                if (bytes+part.value.byteLength > limit) { controller.abort(); return; }
                data.set(part.value, bytes);
                bytes += part.value.byteLength;
            }
            if (bytes) ptr = _malloc(bytes);
            if (ptr) HEAPU8.set(data.subarray(0, bytes), ptr);
        } catch (e) {
            /* Keep this picture empty. */
        } finally {
            clearTimeout(timer);
            _Cod2x_PictureResult(slot, ptr, ptr ? bytes : 0);
            if (ptr) _free(ptr);
        }
    })();
    return 1;
});

static int PictureFetch(MenuPicture *p)
{
    return PictureFetchBrowser((int)(p-pictures), p->address, PICTURE_LIMIT);
}
