#ifndef CAMPAIGN_CSV_H
#define CAMPAIGN_CSV_H
/* Return the next row in place, unquoting CSV without splitting an
   embedded comma, escaped double quote or line break. */
static int SpCsvRow(char **input, char **fields, int capacity, int strict)
{
    char *p = *input, *out = p;
    int count = 0;
    if (!*p) return 0;
    for (;;) {
        if (count == capacity) return -1;
        fields[count++] = out;
        if (*p == '"') {
            int closed = 0;
            ++p;
            while (*p) {
                if (*p == '"') {
                    ++p;
                    if (*p != '"') {
                        closed = 1;
                        break;
                    }
                }
                *out++ = *p++;
            }
            if (strict && (!closed || (*p && *p != ',' && *p != '\r' && *p != '\n'))) return -1;
        }
        while (*p && *p != ',' && *p != '\n' && *p != '\r') *out++ = *p++;
        char separator = *p;
        if (separator) ++p;
        if (separator == '\r' && *p == '\n') ++p;
        *out++ = 0;
        if (separator != ',') break;
    }
    *input = p;
    return count;
}
#endif
