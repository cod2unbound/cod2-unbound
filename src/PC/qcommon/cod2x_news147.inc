/* Optional menu content travels with a successful update check. The
   history is fetched only while its dialog is visible. */
#include "cod2x_news147.h"
#include "cod2x_json.h"
#include <time.h>

static Cod2xNews news;
static struct {
    int running, received;
    time_t next;
} newsHistory;

static void NewsField(const char *item, const char *path, char *out, size_t cap)
{
    if (!Cod2x_JsonString(item, path, out, cap)) {
        out[0] = 0;
        return;
    }
    for (unsigned char *p = (unsigned char *)out; *p; ++p)
        if (*p < 32 && *p != '\n')
            *p = ' ';
}

static int NewsCard(void *context, int index, const char *key, const char *item, size_t length)
{
    int event = context != NULL;
    int *count = event ? &news.events : &news.posts;
    if (key || index >= COD2X_NEWS_LIMIT)
        return 0;
    if (*item != '{' || length > 65536)
        return 1;
    Cod2xCard *card = (event ? news.event : news.post) + *count;
    NewsField(item, "$.title", card->title, sizeof(card->title));
    NewsField(item, "$.body", card->body, sizeof(card->body));
    if (!card->title[0] && !card->body[0])
        return 1;
    NewsField(item, "$.url", card->url, sizeof(card->url));
    NewsField(item, "$.imageUrl", card->image, sizeof(card->image));
    /* Never turn a truncated URL into a different working address. */
    if (strlen(card->url) == sizeof(card->url)-1)
        card->url[0] = 0;
    if (strlen(card->image) == sizeof(card->image)-1)
        card->image[0] = 0;
    NewsField(item, event ? "$.startsAt" : "$.publishedAt", card->start, sizeof(card->start));
    NewsField(item, "$.endsAt", card->end, sizeof(card->end));
    ++*count;
    return 1;
}

static int NewsChange(void *context, int index, const char *key, const char *item, size_t length)
{
    (void)context;
    if (key || index >= 200)
        return 0;
    if (*item == '"' && length < 4096) {
        char line[4096];
        NewsField(item, "$", line, sizeof(line));
        size_t used = strlen(news.changes);
        if (used+strlen(line)+2 >= sizeof(news.changes))
            return 0;
        snprintf(news.changes+used, sizeof(news.changes)-used, "%s\n", line);
    }
    return 1;
}

static void NewsUpdate(const char *body, int available)
{
    news.posts = news.events = 0;
    news.changes[0] = 0;
    ++news.generation;
    Cod2x_JsonEach(body, "$.announcements", NewsCard, NULL);
    Cod2x_JsonEach(body, "$.events", NewsCard, &news);
    if (available)
        Cod2x_JsonEach(body, "$.update.changeList", NewsChange, NULL);
}

typedef struct {
    char installed[16384], other[98304];
    size_t used;
} NewsReleases;

static int NewsVersion(void *context, int index, const char *key, const char *item, size_t length)
{
    NewsReleases *out = context;
    if (key || index >= 200)
        return 0;
    if (*item != '{' || length > 65536)
        return 1;
    char version[80], date[48], notes[16384];
    NewsField(item, "$.version", version, sizeof(version));
    if (!*version || (!strstr(COD2X_RELEASE, "-test") && strstr(version, "-test")))
        return 1;
    NewsField(item, "$.publishedAt", date, sizeof(date));
    NewsField(item, "$.notes", notes, sizeof(notes));
    int installed = !strcmp(version, COD2X_RELEASE);
    char *text = installed ? out->installed : out->other+out->used;
    size_t left = installed ? sizeof(out->installed) : sizeof(out->other)-out->used;
    int n = snprintf(text, left, "@+CoD2x %s@-   %.10s%s\n%s\n\n", version, date,
                     installed ? "  (installed)" : "", notes);
    if (!installed && n >= 0 && (size_t)n < left)
        out->used += n;
    else if (n < 0 || (size_t)n >= left)
        *text = 0;
    return 1;
}

static void NewsHistoryDone(const char *body)
{
    newsHistory.running = 0;
    newsHistory.next = time(NULL)+15;
    const char *array = body ? Cod2x_JsonFind(body, "$.versions", NULL) : NULL;
    if (!array || *array != '[')
        return;
    NewsReleases *out = calloc(1, sizeof(*out));
    if (!out)
        return;
    if (Cod2x_JsonEach(body, "$.versions", NewsVersion, out)) {
        if (!out->installed[0])
            snprintf(out->installed, sizeof(out->installed), "CoD2x %s  (installed)\n\n", COD2X_RELEASE);
        snprintf(news.versions, sizeof(news.versions), "%s%s", out->installed, out->other);
        newsHistory.next = time(NULL)+600;
        newsHistory.received = 1;
        ++news.generation;
    }
    free(out);
}

#define NEWS_VERSIONS_URL "https://master.cod2x.me/api/updater/versions"
#if COD2_HOSTED
#include "cod2x_features/03.inc"
#else
static void NewsHistoryResponse(void *context, const Cod2xHttpResponse *response)
{
    (void)context;
    NewsHistoryDone(response->status == 200 && !response->error[0] ? response->body : NULL);
}

static int NewsRequestVersions(void)
{
    char address[1024];
    Cod2xHttpRequest request = {0};
    request.url = Cod2x_ServiceURL(NEWS_VERSIONS_URL, address, sizeof(address));
    request.method = "GET";
    request.timeoutMs = 10000;
    request.maxBody = 1024*1024;
    return Cod2x_HttpStart(&request, NewsHistoryResponse, NULL);
}
#endif

const Cod2xNews *Cod2x_MenuNews(int panel)
{
#if COD2_HOSTED
    NewsRequestPosts(panel);
#endif
    if (panel == 403 && !newsHistory.running && time(NULL) >= newsHistory.next) {
        newsHistory.running = 1;
        if (!NewsRequestVersions())
            NewsHistoryDone(NULL);
    }
    if (!newsHistory.received)
        snprintf(news.versions, sizeof(news.versions), "%s",
                 newsHistory.running ? "Loading release notes..." : "Release notes are unavailable.");
    return &news;
}
