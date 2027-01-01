/* Included by g_hudelem_mp.c. Vanilla looks up localized strings up to
   the first empty entry, so even a retired slot needs a nonempty value. */
extern const char *SV_GetConfigstringConst(int index);
extern unsigned int Scr_ConstructMessageString(int, int, const char *, char *, int);

enum { HUD_BASE147 = 0x51e, HUD_MAX147 = 256, HUD_BYTES147 = 65536, HUD_RATE147 = 32 };

static struct {
    unsigned short length[HUD_MAX147];
    int bytes, credit, clock, pending;
    struct {
        char value[1024];
        int key;
    } waiting[1024];
} hudStrings147;

void G_ResetHudStrings147(int restart)
{
    if (!restart) {
        memset(hudStrings147.length, 0, sizeof(hudStrings147.length));
        hudStrings147.bytes = 0;
    }
    hudStrings147.pending = 0;
    memset(hudStrings147.waiting, 0, sizeof(hudStrings147.waiting));
    hudStrings147.credit = HUD_RATE147 * 1000;
    hudStrings147.clock = level.time;
}

static void HudRefill147(void)
{
    unsigned elapsed = (unsigned)level.time - (unsigned)hudStrings147.clock;
    hudStrings147.clock = level.time;
    hudStrings147.credit += HUD_RATE147 * (elapsed > 1000 ? 1000 : (int)elapsed);
    if (hudStrings147.credit > HUD_RATE147 * 1000)
        hudStrings147.credit = HUD_RATE147 * 1000;
}

static void HudWrite147(int index, const char *value)
{
    int n = (int)strlen(value)+1;
    hudStrings147.credit -= 1000;
    hudStrings147.bytes += n - hudStrings147.length[index];
    hudStrings147.length[index] = n;
    SV_SetConfigstring(HUD_BASE147+index, value);
}

/* Zero requests another frame. A failed allocation displays the precached
   key and never consumes a static string or another element's text. */
static int HudIndex147(game_hudelem_t *hud, int key, const char *value)
{
    unsigned char live[HUD_MAX147] = {0};
    int candidate = 0;
    for (int i = 0; i < 1024; ++i) {
        const hudelem_t *e = &g_hudelems[i].elem;
        if (e != &hud->elem && e->type == HE_TYPE_TEXT && (unsigned)e->text < HUD_MAX147)
            live[e->text] = 1;
    }
    for (int i = 1; i < HUD_MAX147; ++i) {
        const char *old = SV_GetConfigstringConst(HUD_BASE147+i);
        if (!*old) {
            if (!candidate)
                candidate = i;
            break;
        }
        if (!strcmp(old, value))
            return i;
        if (!live[i] && hudStrings147.length[i] > hudStrings147.length[candidate])
            candidate = i;
    }
    int total = hudStrings147.bytes + (int)strlen(value)+1 - hudStrings147.length[candidate];
    for (int i = 1; i < HUD_MAX147 && total > HUD_BYTES147; ++i) {
        if (live[i] || i == candidate || hudStrings147.length[i] <= 2)
            continue;
        if (hudStrings147.credit < 1000)
            return 0;
        total -= hudStrings147.length[i]-2;
        HudWrite147(i, "\x15");
    }
    if (!candidate || total > HUD_BYTES147) {
        Com_Printf("^3No space for HUD text arguments. Showing the original message.\n");
        return key;
    }
    if (hudStrings147.credit < 1000)
        return 0;
    HudWrite147(candidate, value);
    return candidate;
}

static void HudSetMessage147(game_hudelem_t *hud, int key, const char *value)
{
    int index = (int)(hud - g_hudelems);
    HudRefill147();
    hud->elem.text = HudIndex147(hud, key, value);
    if (!hud->elem.text) {
        if (!hudStrings147.waiting[index].key)
            ++hudStrings147.pending;
        hudStrings147.waiting[index].key = key;
        memcpy(hudStrings147.waiting[index].value, value, strlen(value)+1);
        /* Reset and reuse both clear duration. A plain text element never
           uses it, so a delayed write cannot affect a replacement. */
        hud->elem.duration = 1;
    }
}

void G_FlushHudStrings147(void)
{
    if (!hudStrings147.pending)
        return;
    HudRefill147();
    for (int i = 0; i < 1024 && hudStrings147.pending; ++i) {
        int key = hudStrings147.waiting[i].key;
        if (!key)
            continue;
        game_hudelem_t *hud = &g_hudelems[i];
        if (hud->elem.type == HE_TYPE_TEXT && hud->elem.duration == 1 && !hud->elem.text) {
            if (hudStrings147.credit < 1000)
                break;
            hud->elem.text = HudIndex147(hud, key, hudStrings147.waiting[i].value);
            if (!hud->elem.text)
                break;
            hud->elem.duration = 0;
        }
        hudStrings147.waiting[i].key = 0;
        --hudStrings147.pending;
    }
}
