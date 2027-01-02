#ifndef CAMPAIGN_ARCHIVE_H
#define CAMPAIGN_ARCHIVE_H

#include <stdint.h>
#include <stddef.h>

enum { SP_PACKS = 200, SP_PACK_NAME = 80, SP_MIB = 1 << 20 };
typedef struct {
    char *key;
    void *archive;
    unsigned long position;
    uint32_t size, crc;
    unsigned pack;
} SpMember;

/* Member order is insertion order. A newer patch replaces the data
   without moving the key. Locale archives never change save identity. */
typedef struct {
    void *archives[SP_PACKS];
    unsigned packs, numbered;
    int english;
    /* Menu language patches overlay individual labels, not the whole file. */
    unsigned languages;
    SpMember strings[100];
    unsigned char identity[32];
    SpMember *members;
    unsigned count, capacity, *index;
} SpStock;

typedef struct { char file[SP_PACK_NAME], key[SP_PACK_NAME]; } SpPackName;
/* Archive count, zero for absent stock, -1 if the scan failed. */
int SpListPacks(const char *main, SpPackName *names, unsigned *numbered, int *english);
int SpOpenStock(SpStock *, const char *main);
void SpCloseStock(SpStock *);
const SpMember *SpFindMember(const SpStock *, const char *key);
unsigned char *SpReadMember(const SpMember *, unsigned limit);
unsigned char *SpReadPrefix(const SpMember *, unsigned bytes);

#endif
