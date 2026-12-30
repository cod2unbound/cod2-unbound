/* Compile the same interpreter with access to its private suspended-local
   cache. Never expose or modify that cache in a shared engine build. */
#ifdef SP_PRIVATE_VM
/* The interpreter explicitly gives VM_ExecuteExtCall an external C++ name.
   Use the C name inside this private static copy. */
#include "imports.h"
#define __asm__(label)
#endif
#include "PC/script/scr_vm.c"
#ifdef SP_PRIVATE_VM
#undef __asm__
#endif
#include "save_state.h"

extern unsigned char scrVarGlob[], scrStringGlob[];
extern scrVarPub_t scrVarPub;

/* A waittill output is assigned (or cleared for missing arguments) before
   the next script instruction. A spawner waiting for its next soldier can
   otherwise pin the last one indefinitely. Keep the local itself, including
   its place in the restored frame. Match arguments are inputs, not outputs. */
void SpDropWaitOutputs(unsigned thread, unsigned name)
{
    unsigned self = Scr_GetSelf(thread);
    if (!name || GetVarType(self) < 19) return; /* trim or endon */
    unsigned paused = FindObject(FindObjectVariable(scrVarPub.pauseArrayId,self));
    unsigned owner = FindObject(FindObjectVariable(paused,thread));
    unsigned notify = FindObject(FindVariable(owner,0x1fffe));
    unsigned list = FindObject(FindVariable(notify,name));
    unsigned entry = FindObjectVariable(list,thread);
    if (!entry || GetVarType(entry) != 10) return;
    const VariableStackBuffer *stack = SCR_STACK_PTR(*GetVariableValueAddress(entry));
    const unsigned char *pos = (const unsigned char *)stack->pos;
    if (pos[-1] != VMOP_WaitTill) return;
    while (*pos == VMOP_EvalLocalVariableRefCached0) {
        /* VM_RestoreLocalVarsFromSibling pushes oldest first. Slot zero
           is the newest local in the innermost suspended frame. */
        unsigned var = FindNextSibling(stack->localId);
        for (unsigned slot = pos[1]; slot && var; --slot) var = FindNextSibling(var);
        if (var && GetVarType(var) == VAR_POINTER && GetVarType(FindObject(var)) == 21)
            ClearVariableValue(var);
        pos += 2;
    }
}

/* An actor can point back to itself directly or through its current event.
   The VM counts references beyond the first. Only inspect a struct whose
   sole reference is this field. A shared event can still expose its owner. */
static unsigned PrivateActorReferences(const VariableValueInternal *vars, unsigned id)
{
    unsigned count = 0;
    for (unsigned field = FindNextSibling(id); field; field = FindNextSibling(field)) {
        if (GetVarType(field) != VAR_POINTER) continue;
        unsigned object = FindObject(field);
        if (object == id)
            ++count;
        else if (GetVarType(object) == 19 && !vars[object].u.o.refCount) {
            for (unsigned child = FindNextSibling(object); child; child = FindNextSibling(child))
                if (GetVarType(child) == VAR_POINTER && FindObject(child) == id)
                    ++count;
        }
    }
    return count;
}

/* The class map owns the initial reference. A self-wait contributes a
   thread self and a pause value, plus one shared pause key. Any outside
   reference (including a timer, array or another listener) keeps it live. */
int SpCorpseUnreferenced(unsigned slot)
{
    const VariableValueInternal *vars = (const void *)scrVarGlob;
    unsigned id = FindEntityId(slot,0);
    if (!id) return 1;
    unsigned notify = FindVariable(id,0x1fffe), waits = 0;
    if (notify) {
        for (unsigned n = FindNextSibling(FindObject(notify)); n; n = FindNextSibling(n)) {
            for (unsigned j = FindNextSibling(FindObject(n)); j; j = FindNextSibling(j)) {
                if (GetVarType(j) != 10 || Scr_GetSelf(GetVariableKeyObject(j)) != id)
                    return 0;
                ++waits;
            }
        }
    }
    unsigned local = waits ? 2*waits + 1 : 0;
    unsigned refs = vars[id].u.o.refCount;
    return refs == local || refs == local + PrivateActorReferences(vars,id);
}

static void ArchiveValue(SpBuffer *out, unsigned type, VariableUnion value)
{
    /* Script code positions and object references in tagged values are
       already relative offsets and IDs on the campaign target. */
    SpNumber(out, type);
    SpNumber(out, type ? value.pointerValue : 0);
    if (type == 4)
        SpWords(out, SCR_VEC_PTR(value), 3);
}

static void ArchiveWait(SpBuffer *out, const VariableStackBuffer *stack)
{
#ifdef SCR_CODEPOS_ENC
    SpNumber(out, SCR_CODEPOS_ENC(stack->pos));
#else
    SpNumber(out, stack->pos == &g_EndPos ? UINT32_MAX :
                  stack->pos ? (uintptr_t)stack->pos - (uintptr_t)scrVarPub.programBuffer : 0);
#endif
    SpNumber(out, stack->localId);
    SpNumber(out, stack->time);
    SpNumber(out, stack->size);
    for (unsigned i = 0; i < stack->size; ++i) {
        const char *entry = stack->buf + VM_STACKBUF_VALUE_SIZE * i;
        VariableUnion v;
        memcpy(&v, entry+1, 4);
        ArchiveValue(out, (unsigned char)*entry, v);
    }
}

unsigned SpArchiveThreads(SpBuffer *out)
{
    const scrVarPub_t *v = &scrVarPub;
    static const SpField roots[] = {
        SP_FIELD(scrVarPub_t, time, "i32"), SP_FIELD(scrVarPub_t, timeArrayId, "u32"),
        SP_FIELD(scrVarPub_t, pauseArrayId, "u32"), SP_FIELD(scrVarPub_t, levelId, "u32"),
        SP_FIELD(scrVarPub_t, gameId, "u32"), SP_FIELD(scrVarPub_t, animId, "u32"),
        SP_FIELD(scrVarPub_t, freeEntList, "u32"), SP_FIELD(scrVarPub_t, tempVariable, "u32"), {0}
    };
    SpFields(out, v, roots, NULL);
    const scrStringGlob_t *strings = (const void *)scrStringGlob;
    for (unsigned i = 1; i < 16384; ++i) {
        HashEntry entry = strings->hashTable[i];
        if (!(entry.status_next & 0xc000))
            continue;
        SpNumber(out, entry.u.str);
        SpString(out, SL_ConvertToString(entry.u.str));
    }
    SpNumber(out, 0);
    unsigned waits = 0;
    const VariableValueInternal *vars = (const void *)scrVarGlob;
    for (unsigned i = 1; i < 65534; ++i) {
        const VariableValueInternal *entry = &vars[i];
        if (!(entry->w.status & 0x60))
            continue;
        SpNumber(out, i);
        SpNumber(out, entry->w.status);
        SpNumber(out, entry->hash.id);
        SpNumber(out, entry->hash.u.prev);
        SpNumber(out, entry->v.index);
        SpNumber(out, entry->nextSibling);
        unsigned type = entry->w.status & 31;
        if (type == 10) {
            ArchiveWait(out, SCR_STACK_PTR(entry->u.u));
            ++waits;
        } else {
            ArchiveValue(out, type, entry->u.u);
        }
    }
    SpNumber(out, 0);
    SpNumber(out, vmLocalVarArchiveNext);
    for (unsigned i = 0; i < VM_LOCAL_ARCHIVE_SLOTS; ++i) {
        const VM_LocalVarArchive *a = &vmLocalVarArchives[i];
        if (!a->localId)
            continue;
        SpNumber(out, i+1);
        SpNumber(out, a->localId);
        SpNumber(out, a->count);
        for (unsigned j = 0; j < a->count; ++j)
            SpNumber(out, a->vars[j]);
    }
    SpNumber(out, 0);
    return waits;
}
