/* A colour belongs to the player, never the next occupant of the slot.
   The receiver only gets the subset visible from their current viewpoint. */
static struct {
    int active, defined, all;
    unsigned long long mates;
    float rgb[3];
} playerColors[COD2X_SCRIPT_CLIENTS];
#include "sv_cod2x_data147.inc"

static int SV_Cod2xHasSlot(int slot)
{
    return (unsigned)slot < COD2X_SCRIPT_CLIENTS && svs.clients && sv_maxclients &&
           slot < sv_maxclients->current.integer && svs.clients[slot].state >= 2;
}

int SV_Cod2xPlayerPing(int slot)
{
    return SV_Cod2xHasSlot(slot) && svs.clients[slot].state == 4 ? svs.clients[slot].ping : -1;
}

void SV_Cod2xSetPlayerColor(int slot, const float *rgb)
{
    if ((unsigned)slot >= COD2X_SCRIPT_CLIENTS)
        return;
    playerColors[slot].active = rgb != NULL;
    if (rgb)
        for (int c = 0; c < 3; ++c)
            playerColors[slot].rgb[c] = !(rgb[c] > 0) ? 0 : rgb[c] > 1 ? 1 : rgb[c];
}

int SV_Cod2xGetPlayerColor(int slot, float *rgb)
{
    if ((unsigned)slot >= COD2X_SCRIPT_CLIENTS || !playerColors[slot].active)
        return 0;
    memcpy(rgb, playerColors[slot].rgb, sizeof(playerColors[slot].rgb));
    return 1;
}

void SV_Cod2xForgetColors(int slot)
{
    if ((unsigned)slot < COD2X_SCRIPT_CLIENTS) {
        SV_Cod2xNewGamestate(slot);
        memset(&playerColors[slot], 0, sizeof(playerColors[slot]));
    }
}

void SV_Cod2xShutdownColors(int complete)
{
    for (int i = 0; i < COD2X_SCRIPT_CLIENTS; ++i) {
        if (complete)
            SV_Cod2xForgetColors(i);
        else
            SV_ClearData(i);
    }
}

static gclient_t *SV_Cod2xColorClient(int slot)
{
    if (!SV_Cod2xHasSlot(slot))
        return NULL;
    gentity_t *ent = SV_GentityNum(slot);
    return ent && ent->r.inuse ? ent->client : NULL;
}

void SV_Cod2xRelations(int slot, unsigned long long mates, int all)
{
    if ((unsigned)slot >= COD2X_SCRIPT_CLIENTS)
        return;
    playerColors[slot].defined = 1;
    playerColors[slot].mates = mates;
    playerColors[slot].all = all;
}

static int SV_Cod2xColorViewer(int slot, const gclient_t *self)
{
    int target = self->ps.clientNum;
    if ((playerColors[slot].defined ? playerColors[slot].all : self->sess.cs.team == 3) && target != slot && SV_Cod2xColorClient(target))
        return target;
    return slot;
}

void SV_Cod2xColorFrame(void)
{
    if (!svs.clients || !sv_maxclients)
        return;
    int count = sv_maxclients->current.integer;
    if (count > COD2X_SCRIPT_CLIENTS)
        count = COD2X_SCRIPT_CLIENTS;
    for (int i = 0; i < count; ++i) {
        client_t *recipient = svs.clients + i;
        const gclient_t *self = SV_Cod2xColorClient(i);
        if (!self || recipient->state != 4 || recipient->bIsTestClient) {
            if (recipient->state < 4 || recipient->bIsTestClient)
                SV_Cod2xNewGamestate(i);
            else
                SV_ClearData(i);
            continue;
        }
        int viewer = SV_Cod2xColorViewer(i, self);
        int team = SV_Cod2xColorClient(viewer)->sess.cs.team;
        char text[641] = "";
        int n = 0;
        for (int j = 0; j < count; ++j) {
            if (!playerColors[j].active)
                continue;
            const gclient_t *mate = SV_Cod2xColorClient(j);
            if (!mate || (playerColors[viewer].defined ? !(playerColors[viewer].mates & (1ULL << j)) :
                          (j != viewer && (!team || mate->sess.cs.team != team))))
                continue;
            const float *rgb = playerColors[j].rgb;
            /* At most 64 entries of ten bytes including the comma. */
            n += snprintf(text + n, sizeof(text) - n, "%s%d.%02x%02x%02x", n ? "," : "", j,
                          (unsigned)(rgb[0]*255 + .5f), (unsigned)(rgb[1]*255 + .5f),
                          (unsigned)(rgb[2]*255 + .5f));
        }
        SV_Cod2xPublish(i, COD2X_DATA_COLORS, text);
        SV_DataFlush(i, recipient);
    }
}
