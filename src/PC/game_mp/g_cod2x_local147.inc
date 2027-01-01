/* Included by g_scr_main_mp.c. All writes reserve the terminating byte.
   A complete nested expression is a single argument on the wire. */
extern unsigned int Scr_GetObject(unsigned int index);
extern unsigned int GetArraySize(unsigned int id);
extern unsigned int FindArrayVariable(unsigned int id, int index);
extern int GetVarType(unsigned int id);
extern VariableUnion *GetVariableValueAddress(unsigned int id);
extern unsigned int Scr_GetEntityIdRef(unsigned int id);

typedef struct {
    char *dst;
    const char *context;
    int capacity, length, count, nested;
} ScriptMessage147;

static int GScr_Nesting(const char *text)
{
    if (*text != 0x17)
        return 0;
    int depth = 0, peak = 0;
    for (; *text; ++text) {
        if (*text == 0x17) {
            if (++depth > peak)
                peak = depth;
        } else if (*text == 0x18 && --depth == 0)
            return text[1] ? 0 : peak;
    }
    return 0;
}

static int GScr_AppendPart(ScriptMessage147 *m, int index, int key, const char *text, gentity_t *player)
{
    int depth = 0;
    char name[68];
    if (key) {
        if (text[0] && text[1] && text[strspn(text, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")]) {
            Scr_ParamError(index, "Invalid localized string reference");
            return 0;
        }
    } else {
        if (!player && *text) {
            for (int i = 0; i < level.maxclients && i < 64; ++i) {
                gentity_t *ent = &g_entities[i];
                if (ent->r.inuse && ent->client && !strcmp(text, ent->client->sess.cs.name)) {
                    player = ent;
                    break;
                }
            }
        }
        if (player) {
            if (!player->client || !player->r.inuse) {
                Scr_ParamError(index, "Expected a connected player");
                return 0;
            }
            SV_Cod2xStripTextCodes(player->client->sess.cs.name, name, sizeof(name)-2);
            strcat(name, "^7");
            text = name;
        }
        depth = GScr_Nesting(text);
        if (depth + m->nested > 4 || (!depth && strpbrk(text, "\x14\x15\x16"))) {
            Scr_ParamError(index, "Invalid localized message markers");
            return 0;
        }
    }
    int marker = key ? (m->count ? 0x14 : 0) : (depth ? 0 : 0x15);
    size_t n = strlen(text);
    if (++m->count > 33 || m->length + !!marker + n + m->nested >= (size_t)m->capacity) {
        Scr_ParamError(index, va("Too many arguments or too much text for %s", m->context));
        return 0;
    }
    if (marker)
        m->dst[m->length++] = marker;
    for (size_t i = 0; i < n; ++i)
        m->dst[m->length++] = !depth && (text[i] == 0x17 || text[i] == 0x18) ? '.' : text[i];
    m->dst[m->length] = 0;
    return 1;
}

static int GScr_AppendArray(ScriptMessage147 *m, int index)
{
    unsigned id = Scr_GetObject(index), size = GetArraySize(id);
    for (unsigned i = 0; i < size; ++i) {
        unsigned entry = FindArrayVariable(id, i);
        if (!entry || !GetVarType(entry))
            continue;
        int type = GetVarType(entry);
        VariableUnion v = *GetVariableValueAddress(entry);
        const char *s = "";
        gentity_t *player = NULL;
        switch (type) {
        case 2: case 3: s = SL_ConvertToString(v.stringValue); break;
        case 4: {
            const float *xyz = SCR_VEC_PTR(v);
            s = va("(%g, %g, %g)", xyz[0], xyz[1], xyz[2]);
            break;
        }
        case 5: s = va("%g", v.floatValue); break;
        case 6: s = va("%i", v.intValue); break;
        case 1:
            if (GetVarType(v.pointerValue) == 0x15) {
                unsigned ent = Scr_GetEntityIdRef(v.pointerValue);
                if (ent < 64 && ent < (unsigned)level.maxclients)
                    player = &g_entities[ent];
            }
            if (player)
                break;
            /* fall through */
        default:
            Scr_ParamError(index, "Unsupported message array element");
            return 0;
        }
        if (!GScr_AppendPart(m, index, type == 3, s, player))
            return 0;
    }
    return 1;
}

static int GScr_EncodeMessage(int first, int last, const char *context, char *out, int size, int nested)
{
    if (size <= 2*nested)
        return 0;
    ScriptMessage147 m = {out, context, size, nested, 0, nested};
    out[0] = nested ? 0x17 : 0;
    for (int i = first; i <= last; ++i) {
        int type = Scr_GetType(i);
        if (!type)
            continue;
        int pointer = type == 1 ? Scr_GetPointerType(i) : 0;
        int ok;
        if (pointer == 0x16)
            ok = GScr_AppendArray(&m, i);
        else if (pointer == 0x15)
            ok = GScr_AppendPart(&m, i, 0, "", Scr_GetEntity(i));
        else
            ok = GScr_AppendPart(&m, i, type == 3, type == 3 ? Scr_GetIString(i) : Scr_GetString(i), NULL);
        if (!ok) {
            out[0] = 0;
            return 0;
        }
    }
    if (nested)
        out[m.length++] = 0x18;
    out[m.length] = 0;
    return 1;
}

void GScr_LocalizedMessage(void)
{
    int count = Scr_GetNumParam();
    char result[1024];
    if (!count || Scr_GetType(0) != 3) {
        Scr_Error("localizedMessage requires a localized string first");
        return;
    }
    if (GScr_EncodeMessage(0, count-1, "localizedMessage", result, sizeof(result), 1))
        Scr_AddString(result);
}
