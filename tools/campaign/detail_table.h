#ifndef CAMPAIGN_DETAIL_TABLE_H
#define CAMPAIGN_DETAIL_TABLE_H
#include "detail.h"
#include "csv.h"

/* Read the lighter preset by row name independent of the current GPU.
   Locate each column by its header. A missing or ambiguous table leaves
   the default available without importing any other configuration. */
static int SpDetailTable(char *text, char *out)
{
    char *fields[256];
    int count, columns[SP_DETAIL_COUNT], width = 0, found = 0;
    while ((count = SpCsvRow(&text,fields,256,1)) > 0) {
        if (!strcmp(fields[0],"gpu")) {
            if (width) return 0;
            width = count;
            for (int i = 0; i < SP_DETAIL_COUNT; ++i) {
                columns[i] = 0;
                for (int j = 1; j < count; ++j) {
                    if (strcmp(fields[j],SpDetailKey(i))) continue;
                    if (columns[i]) return 0;
                    columns[i] = j;
                }
                if (!columns[i]) return 0;
            }
        } else if (width && !strcmp(fields[0],"Radeon 7*")) {
            if (found || count != width) return 0;
            for (int i = 0; i < SP_DETAIL_COUNT; ++i) {
                const char *value = fields[columns[i]];
                if (strcmp(value,"0") && strcmp(value,"1")) return 0;
                out[i] = *value;
            }
            out[SP_DETAIL_COUNT] = 0;
            found = 1;
        }
    }
    return count == 0 && found;
}
#endif
