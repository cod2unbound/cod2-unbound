/* A colour belongs to the player, never the next occupant of the slot.
   The receiver only gets the subset visible from their current viewpoint. */
static struct {
    int active;
    float rgb[3];
    int lastCommand;
    char sent[641];
} playerColors[COD2X_SCRIPT_CLIENTS];
static unsigned colorVersion;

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
    if ((unsigned)slot < COD2X_SCRIPT_CLIENTS)
        memset(&playerColors[slot], 0, sizeof(playerColors[slot]));
}

void SV_Cod2xShutdownColors(int complete)
{
    for (int i = 0; i < COD2X_SCRIPT_CLIENTS; ++i) {
        if (complete)
            SV_Cod2xForgetColors(i);
        else {
            playerColors[i].sent[0] = 0;
            playerColors[i].lastCommand = 0;
        }
    }
}

static gclient_t *SV_Cod2xColorClient(int slot)
{
    if (!SV_Cod2xHasSlot(slot))
        return NULL;
    gentity_t *ent = SV_GentityNum(slot);
    return ent && ent->r.inuse ? ent->client : NULL;
}

static int SV_Cod2xColorViewer(int slot, const gclient_t *self)
{
    int target = self->ps.clientNum;
    if (self->sess.cs.team == 3 && target != slot && SV_Cod2xColorClient(target))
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
            playerColors[i].sent[0] = 0;
            playerColors[i].lastCommand = 0;
            continue;
        }
        if (recipient->reliableAcknowledge < playerColors[i].lastCommand ||
            (unsigned)recipient->reliableSequence - (unsigned)recipient->reliableAcknowledge > 64)
            continue;
        int viewer = SV_Cod2xColorViewer(i, self);
        int team = SV_Cod2xColorClient(viewer)->sess.cs.team;
        char text[sizeof(playerColors[i].sent)] = "";
        int n = 0;
        for (int j = 0; j < count; ++j) {
            if (!playerColors[j].active)
                continue;
            const gclient_t *mate = SV_Cod2xColorClient(j);
            if (!mate || (j != viewer && (!team || mate->sess.cs.team != team)))
                continue;
            const float *rgb = playerColors[j].rgb;
            /* At most 64 entries of ten bytes including the comma. */
            n += snprintf(text + n, sizeof(text) - n, "%s%d.%02x%02x%02x", n ? "," : "", j,
                          (unsigned)(rgb[0]*255 + .5f), (unsigned)(rgb[1]*255 + .5f),
                          (unsigned)(rgb[2]*255 + .5f));
        }
        if (!strcmp(text, playerColors[i].sent))
            continue;
        if (++colorVersion > 0x7fffffff)
            colorVersion = 1;
        SV_SendServerCommand(recipient, SV_CMD_RELIABLE, "S 7 0 %u 0 1 %s", colorVersion, text);
        playerColors[i].lastCommand = recipient->reliableSequence;
        memcpy(playerColors[i].sent, text, n + 1);
    }
}
