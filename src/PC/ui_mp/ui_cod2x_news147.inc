/* The menu shows dates in local time. Avoid changing TZ, even briefly:
   recording and log writers can be running on other threads. */
#include "PC/qcommon/cod2x_news147.h"
#include "PC/client_mp/cl_web_address.h"

static time_t CardDate(const char *text, char out[48], int clock)
{
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int year, month, day, hour, minute, second, n = 0;
    *out = 0;
    if (sscanf(text, "%4d-%2d-%2dT%2d:%2d:%2d%n", &year, &month, &day, &hour, &minute, &second, &n) != 6 ||
        year < 1970 || year > 2099 || month < 1 || month > 12 || day < 1 ||
        day > days[month-1]+(month == 2 && year % 4 == 0) || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || second < 0 || second > 59)
        return 0;
    if (text[n] == '.')
        n += 1+(int)strspn(text+n+1, "0123456789");
    if (strcmp(text+n, "Z") && strcmp(text+n, "+00:00"))
        return 0;
    int count = 365*(year-1970) + (year-1969)/4 + day-1;
    for (int i = 1; i < month; ++i)
        count += days[i-1] + (i == 2 && year % 4 == 0);
    long long value = count*86400LL + hour*3600 + minute*60 + second;
    time_t when = (time_t)value;
    if ((long long)when != value)
        return 0;
    struct tm *stamp = localtime(&when);
    if (stamp)
        strftime(out, 48, clock ? "%Y-%m-%d %H:%M" : "%Y-%m-%d", stamp);
    return when;
}

static const char *CardPlural(int n)
{
    const char *rule = UI_SafeTranslateString("COD2X_TIME_PLURAL_RULE");
    int digit = n%10, pair = n%100;
    int few = digit >= 2 && digit <= 4 && (pair < 12 || pair > 14);
    if (!strcmp(rule, "slovenian")) {
        const char *forms[] = {"MANY", "ONE", "TWO", "FEW", "FEW"};
        return forms[pair <= 4 ? pair : 0];
    }
    if (!strcmp(rule, "russian") && digit == 1 && pair != 11)
        return "ONE";
    if (n == 1)
        return "ONE";
    if ((!strcmp(rule, "czech") && n >= 2 && n <= 4) ||
        (few && (!strcmp(rule, "polish") || !strcmp(rule, "russian"))))
        return "FEW";
    return "MANY";
}

static void CardSubstitute(char *out, int size, const char *key, const char *value)
{
    const char *format = UI_SafeTranslateString(key);
    const char *slot = strstr(format, "&&1");
    if (slot)
        snprintf(out, size, "%.*s%s%s", (int)(slot-format), format, value, slot+3);
    else
        I_strncpyz(out, value, size);
}

static void CardWhen(char *out, int size, const Cod2xCard *card, int event, time_t now)
{
    char start[48], end[48] = "", label[128] = "", extra[192] = "";
    time_t from = CardDate(card->start, start, event);
    time_t until = event ? CardDate(card->end, end, 1) : 0;
    if (event && (from > now || until > now)) {
        double seconds = difftime(from > now ? from : until, now);
        int unit = seconds >= 86400 ? 86400 : seconds >= 3600 ? 3600 : 60;
        int count = (int)fmax(1, floor(seconds/unit));
        char key[64], number[24];
        snprintf(key, sizeof(key), "COD2X_TIME_IN_%s_%s",
                 unit == 86400 ? "DAYS" : unit == 3600 ? "HOURS" : "MINUTES", CardPlural(count));
        snprintf(number, sizeof(number), "%d", count);
        CardSubstitute(label, sizeof(label), key, number);
        if (from <= now)
            CardSubstitute(extra, sizeof(extra), "COD2X_EVENT_ENDS", label);
        else
            I_strncpyz(extra, label, sizeof(extra));
    }
    snprintf(out, size, "%s%s%s%s%s%s", start, *start && *end ? " - " : "", end,
             *extra ? " (" : "", extra, *extra ? ")" : "");
}

static struct {
    unsigned changed, generation;
    int index, count, marks;
    MenuControl *owner;
    struct { rectDef_t area; char url[256]; } link[32];
} newsView;

/* Save the address that was painted, not a row number in a changing feed.
   A clipped link cannot open a destination the player could not see. */
static void NewsRemember(MenuControl *state, const rectDef_t *r, float x, float y, float w, float h, const char *line)
{
    webAddress_t dest;
    if (!state || newsView.marks >= 32 || !CL_CheckWebAddress(line, &dest))
        return;
    int slot = newsView.marks++;
    newsView.link[slot].area = *r;
    rectDef_t *a = &newsView.link[slot].area;
    a->x = x;
    a->y = y;
    a->w = w;
    a->h = h;
    I_strncpyz(newsView.link[slot].url, dest.text, sizeof(newsView.link[slot].url));
}

static int NewsClick(displayContextDef_t *dc, MenuControl *state)
{
    if (newsView.owner != state)
        return 0;
    float x, y;
    for (int i = 0; i < newsView.marks; ++i) {
        if (!ControlCursor(dc, &newsView.link[i].area, &x, &y))
            continue;
        const char *url = newsView.link[i].url;
#if COD2_HOSTED
#include "ui_cod2x_news147/01.inc"
#else
        extern int Sys_OpenWebPage(const char *);
        Sys_OpenWebPage(url);
#endif
        return 1;
    }
    if (newsView.count > 1 && ControlCursor(dc, state->item->window.rect, &x, &y) && y >= .91f) {
        int count = newsView.count;
        newsView.index = (newsView.index + (x < .5f ? count-1 : 1)) % count;
        newsView.changed = dc->realTime;
        return 1;
    }
    return 0;
}

static void NewsAppend(char *out, int size, const Cod2xCard *card, int event)
{
    char when[384], body[8192];
    webAddress_t link;
    CardWhen(when, sizeof(when), card, event, time(NULL));
    PanelFormat(body, sizeof(body), card->body);
    int end = (int)strlen(out);
    snprintf(out+end, size-end, "%s%s%s%s%s%s%s%s\n\n",
             *card->title ? "@+" : "", card->title, *card->title ? "@-\n" : "",
             when, *when ? "\n" : "", body, *body ? "\n" : "",
             CL_CheckWebAddress(card->url, &link) ? link.text : "");
}

static void NewsDraw(displayContextDef_t *dc, MenuControl *state, itemDef_t *item,
                     FontHandle font, const float *color)
{
    int id = item->window.ownerDraw;
    const Cod2xNews *feed = Cod2x_MenuNews(state ? id : 0);
    if (state) {
        newsView.marks = 0;
        newsView.owner = state;
    }
    if (id != 401) {
        PanelDraw(state, item, font, color, id == 403 ? feed->versions :
                  *feed->changes ? feed->changes : "No changes listed.");
        return;
    }
    if (!feed->posts && !feed->events)
        return;
    unsigned now = (unsigned)dc->realTime;
    if (newsView.generation != feed->generation || newsView.count != feed->events) {
        newsView.index = 0;
        newsView.changed = now;
        newsView.generation = feed->generation;
        newsView.count = feed->events;
    }
    if (feed->events > 1 && now-newsView.changed >= 8000) {
        newsView.index = (newsView.index+1) % feed->events;
        newsView.changed = now;
    }
    const rectDef_t *box = item->window.rect;
    float bottom = feed->events ? (feed->posts ? box->h*.43f : box->h) : 0;
    int ha = box->horzAlign, va = box->vertAlign;
    vec4_t bg = {0, 0, 0, color[3]*.5f};
    float pad = fminf(8, fmaxf(0, item->textaligny));
    itemDef_t part = *item;
    rectDef_t *r = part.window.rect;
    if (feed->posts) {
        static char posts[65536];
        static unsigned version;
        if (!*posts || version != feed->generation) {
            version = feed->generation;
            *posts = 0;
            for (int i = 0; i < feed->posts; ++i)
                NewsAppend(posts, sizeof(posts), &feed->post[i], 0);
        }
        r->h = box->h-bottom-(bottom ? 4 : 0);
        UI_FillRect(r->x, r->y, r->w, r->h, ha, va, bg);
        r->y += pad;
        r->h -= 2*pad;
        if (r->h > 0) {
            rectDef_t image = *r;
            image.w = fminf(r->w*.25f, r->h);
            image.h = image.w;
            image.x += pad;
            if (PictureDraw(feed->post[0].image, &image)) {
                r->x += image.w+pad;
                r->w -= image.w+pad;
            }
            PanelDraw(state, &part, font, color, posts);
        }
    }
    if (feed->events) {
        char event[12288] = "";
        *r = *box;
        r->y += r->h-bottom;
        r->h = bottom;
        UI_FillRect(r->x, r->y, r->w, r->h, ha, va, bg);
        r->y += pad;
        r->h -= 2*pad;
        if (feed->events > 1 && font) {
            char position[64];
            snprintf(position, sizeof(position), "<   %d / %d   >", newsView.index+1, feed->events);
            int width = UI_TextWidth(position, 0, font, item->textscale);
            UI_DrawText(position, INT_MAX, font, r->x+(r->w-width)/2, r->y+r->h, ha, va,
                        item->textscale, color, item->textStyle);
            r->h -= UI_TextHeight(font, item->textscale)+3;
        }
        const Cod2xCard *card = &feed->event[newsView.index];
        rectDef_t image = *r;
        image.x += pad;
        image.w = fminf(r->w*.3f, r->h);
        if (image.w > 0 && PictureDraw(card->image, &image)) {
            r->x += image.w+pad;
            r->w -= image.w+pad;
        }
        NewsAppend(event, sizeof(event), card, 1);
        MenuControl temp = {0};
        if (r->h > 0)
            PanelDraw(state ? &temp : NULL, &part, font, color, event);
    }
}
