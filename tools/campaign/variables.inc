/* Read only at a completed tick. The VM stores object and child entries
   in one pool. Count immediate children separately from the other objects
   they reference, without interning names or creating entity handles. */
static void MissionVariables(SpHost *h)
{
    extern unsigned char scrVarGlob[], scrStringGlob[];
    extern unsigned FindVariable(unsigned, unsigned), FindObject(unsigned);
    const VariableValueInternal *v = (const void *)scrVarGlob;
    const scrStringGlob_t *strings = (const void *)scrStringGlob;
    unsigned types[32] = {0}, children[32] = {0}, used = 0, names = 0;
    unsigned dead = 0, fields = 0, lists = 0, deadLists = 0, listeners = 0;
    unsigned endons = 0, largest = 0, largestId = 0, deadWaits = 0;
    for (unsigned i = 1; i < 16384; ++i)
        if (strings->hashTable[i].status_next & 0xc000) ++names;
    for (unsigned i = 1; i < 65534; ++i) {
        unsigned status = v[i].w.status, type = status & 31;
        if (!(status & 0x60)) continue;
        ++used;
        ++types[type];
        if (type < 15 || type == 23) continue;
        unsigned count = 0;
        for (unsigned j = FindNextSibling(i); j; j = FindNextSibling(j)) ++count;
        children[type] += count;
        if (type == 22) {
            if (count > largest) {
                largest = count;
                largestId = i;
            }
            continue;
        }
        if (type == 16 && (v[v[i].u.o.u.self].w.status & 31) < 19) ++endons;
        unsigned slot = v[i].u.o.u.entnum;
        int corpse = type == 21 && !(status >> 8) && slot < h->count &&
                     ActorVMCanFreeCorpse(h->entities[slot].pose.id);
        if (corpse) {
            ++dead;
            fields += count;
        }
        unsigned notify = FindVariable(i,0x1fffe);
        if (!notify) continue;
        ++lists;
        if (corpse) ++deadLists;
        for (unsigned n = FindNextSibling(FindObject(notify)); n; n = FindNextSibling(n))
            for (unsigned j = FindNextSibling(FindObject(n)); j; j = FindNextSibling(j)) {
                ++listeners;
                if (corpse) ++deadWaits;
            }
    }
    fprintf(stderr,"Variables %u used=%u entities=%u fields=%u corpses=%u deadFields=%u "
            "notify=%u listeners=%u deadLists=%u deadListeners=%u waits=%u endons=%u "
            "timers=%u frames=%u locals=%u ended=%u arrays=%u elements=%u largest=%u id=%u "
            "objects=%u members=%u strings=%u interned=%u stacks=%u\n",
            h->state.tick,used,types[21],children[21],dead,fields,lists,listeners,deadLists,
            deadWaits,types[16]-endons,endons,types[17],types[15]+types[18],
            children[15]+children[16]+children[17]+children[18],types[23],types[22],
            children[22],largest,largestId,types[19],children[19],types[2]+types[3],names,types[10]);
}
