#ifndef COD2_MAP_ARCHIVE_H
#define COD2_MAP_ARCHIVE_H

/* One file out of a game archive (.iwd, a ZIP file), read piece by piece. The archive can come from a stranger. */

#include <stdio.h>

typedef struct mapArchive_s mapArchive_t;

/* The file of that name, whatever its capital letters. NULL when the archive has none that can be read. A file that
 * is itself a map, outside any archive, is given as it is. `file` stays the caller's. */
mapArchive_t *MapArchive_Open(FILE *file, const char *name);
/* As fread: fewer bytes than asked for at the end, or where the archive is damaged. */
int MapArchive_Read(void *archive, void *buffer, int length);
void MapArchive_Close(mapArchive_t *archive);

#endif
