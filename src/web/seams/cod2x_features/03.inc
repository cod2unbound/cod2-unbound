/* Public menu content only. Keep the request on the game worker and
   send no launcher, device or player identifiers. */
#include <emscripten.h>
static time_t newsPostsNext;

EMSCRIPTEN_KEEPALIVE void Cod2x_MenuResponse(int versions, const char *json)
{
    if (versions)
        NewsHistoryDone(json);
    else if (json) {
        char available[4];
        if (Cod2x_JsonString(json, "$.update.available", available, sizeof(available)) &&
            (!strcmp(available, "0") || !strcmp(available, "1") || !strcmp(available, "2")))
            NewsUpdate(json, available[0] != '0');
    }
}

EM_JS(void, NewsFetch, (int versions, const char *url, const char *release), {
    const target = UTF8ToString(url);
    const opts = {credentials:'omit', redirect:'error', referrerPolicy:'no-referrer'};
    if (!versions) {
        opts.method = 'POST';
        opts.headers = {'Content-Type':'application/json'};
        opts.body = JSON.stringify({game:'CoD2x MP', os:'win-x86', type:'client', version:UTF8ToString(release)});
    }
    const controller = new AbortController();
    opts.signal = controller.signal;
    const timer = setTimeout(() => controller.abort(), 10000);
    (async () => {
        let ptr = 0;
        try {
            const response = await fetch(target, opts);
            if (!response.ok || !response.body) return;
            const reader = response.body.getReader();
            const buffer = new Uint8Array(1048577);
            let used = 0;
            for (;;) {
                const part = await reader.read();
                if (part.done) break;
                if (used + part.value.length >= buffer.length) {
                    controller.abort();
                    return;
                }
                buffer.set(part.value, used);
                used += part.value.length;
            }
            ptr = _malloc(used+1);
            if (ptr) HEAPU8.set(buffer.subarray(0, used+1), ptr);
        } catch (e) {
            /* The menu also works offline. */
        } finally {
            clearTimeout(timer);
            _Cod2x_MenuResponse(versions, ptr);
            if (ptr) _free(ptr);
        }
    })();
});

static int NewsRequestVersions(void)
{
    char address[1024];
    NewsFetch(1, Cod2x_ServiceURL(NEWS_VERSIONS_URL, address, sizeof(address)), COD2X_RELEASE);
    return 1;
}

static void NewsRequestPosts(int panel)
{
    if (panel != 401 || time(NULL) < newsPostsNext)
        return;
    char address[1024];
    newsPostsNext = time(NULL)+600;
    NewsFetch(0, Cod2x_ServiceURL("https://master.cod2x.me/api/updater/check", address, sizeof(address)), COD2X_RELEASE);
}
