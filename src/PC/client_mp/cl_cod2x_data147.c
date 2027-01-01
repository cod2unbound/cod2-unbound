#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_data147.h"
#include <limits.h>
#include <string.h>

/* Reliable S messages can interleave between channels. Keep a working copy
   separate from the published value until the last part has been checked. */
#include <stdio.h>
typedef Cod2xDataChannel DataChannel;

static DataChannel channels[COD2X_DATA_COUNT];
static char assembled[COD2X_DATA_LIMIT + 1];
static struct { int set; float rgb[3]; } colors[64];

/* Renderer registrations persist across scoreboard changes and replay seeks.
   Share one budget for all material names selected by the server on this map. */
static char iconNames[256][54];
static int iconCount;

int CL_Cod2xAllowIcon(const char *name)
{
    if (!name || !*name || strlen(name) >= sizeof(iconNames[0]))
        return 0;
    for (int i = 0; i < iconCount; ++i)
        if (!strcmp(iconNames[i], name))
            return 1;
    if (iconCount == (int)(sizeof(iconNames) / sizeof(iconNames[0])))
        return 0;
    strcpy(iconNames[iconCount++], name);
    return 1;
}

void CL_Cod2xDataReset(void)
{
    iconCount = 0;
    memset(channels, 0, sizeof(channels));
    memset(colors, 0, sizeof(colors));
}

const char *CL_Cod2xDataText(int channel, int *version)
{
    const DataChannel *data = (unsigned)channel < COD2X_DATA_COUNT ? channels + channel : NULL;
    if (version)
        *version = data ? data->version : 0;
    return data ? data->text : "";
}

static int ReadDecimal(const char **cursor, int *value)
{
    const char *s = *cursor;
    int result = 0;
    if (*s < '0' || *s > '9')
        return 0;
    do {
        int digit = *s++ - '0';
        if (result > (INT_MAX - digit) / 10)
            return 0;
        result = result * 10 + digit;
    } while (*s >= '0' && *s <= '9');
    *value = result;
    *cursor = s;
    return 1;
}

static int ReadDeltaNumber(const char **cursor, int *value)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    int result = 0;
    for (int shift = 0; shift < 30 && **cursor; shift += 5) {
        const char *digit = strchr(digits, *(*cursor)++);
        if (!digit)
            return 0;
        int n = (int)(digit - digits);
        result |= (n & 31) << shift;
        if (n < 32) {
            *value = result;
            return 1;
        }
    }
    return 0;
}

/* Copy positions are relative to the predicted next source byte. The
   dictionary consists of the previous text followed by output so far.
   Repeated runs can copy from the start of the same run. */
static int ApplyDelta(DataChannel *data)
{
    const char *s = data->delta;
    int old = data->base ? (int)strlen(data->text) : 0;
    int used = 0, predicted = 0;
    while (*s) {
        if (*s != '$') {
            if (used == COD2X_DATA_LIMIT)
                return 0;
            assembled[used++] = *s++;
            ++predicted;
            continue;
        }
        ++s;
        int offset, length;
        if (!ReadDeltaNumber(&s, &offset) || !ReadDeltaNumber(&s, &length))
            return 0;
        int pos = predicted + (offset & 1 ? -1 - (offset >> 1) : offset >> 1);
        if (pos < 0 || pos >= old + used || length > COD2X_DATA_LIMIT - used)
            return 0;
        predicted = pos + length;
        for (; pos < predicted; ++pos) {
            assembled[used] = pos < old ? data->text[pos] : assembled[pos - old];
            ++used;
        }
    }
    assembled[used] = 0;
    memcpy(data->text, assembled, used + 1);
    data->version = data->pending;
    return 1;
}

static void ReadColors(const char *s)
{
    memset(colors, 0, sizeof(colors));
    while (*s) {
        const char *end = strchr(s, ',');
        int slot;
        if (!end)
            end = s + strlen(s);
        if (ReadDecimal(&s, &slot) && slot < 64 && end - s == 7 && *s == '.') {
            int value = 0;
            for (++s; s < end; ++s) {
                int c = *s;
                if (c >= '0' && c <= '9') c -= '0';
                else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
                else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
                else break;
                value = value * 16 + c;
            }
            if (s == end) {
                colors[slot].set = 1;
                for (int i = 0; i < 3; ++i)
                    colors[slot].rgb[i] = ((value >> (16 - 8*i)) & 255) / 255.0f;
            }
        }
        s = *end ? end + 1 : end;
    }
}

int CL_Cod2xPlayerColor(int slot, float *rgb)
{
    if ((unsigned)slot >= 64 || !colors[slot].set)
        return 0;
    memcpy(rgb, colors[slot].rgb, sizeof(colors[slot].rgb));
    return 1;
}

int CL_Cod2xDataReceive(const char *s)
{
    int fields[5];
    if (*s++ != 'S')
        return 0;
    for (int i = 0; i < 5; ++i) {
        if (*s++ != ' ' || !ReadDecimal(&s, &fields[i]))
            return 0;
    }
    if (*s && *s++ != ' ')
        return 0;
    int channel = fields[0], base = fields[1], version = fields[2], part = fields[3], parts = fields[4];
    if (channel >= COD2X_DATA_COUNT || !version || part >= parts || parts > COD2X_DATA_PARTS)
        return 0;
    DataChannel *data = channels + channel;
    if (!part) {
        data->base = base;
        data->pending = version;
        data->parts = parts;
        data->next = 0;
        data->size = 0;
    }
    if (part != data->next || parts != data->parts || base != data->base || version != data->pending)
        return 0;
    size_t length = strlen(s);
    if (length > COD2X_DATA_PART || length > COD2X_DATA_LIMIT - data->size) {
        data->parts = 0;
        return 0;
    }
    memcpy(data->delta + data->size, s, length + 1);
    data->length[part] = (unsigned short)length;
    data->size += (int)length;
    if (++data->next != parts)
        return 0;
    data->parts = 0;
    if ((base && (base != data->version || version <= base)) || !ApplyDelta(data))
        return 0;
    if (channel == COD2X_DATA_COLORS)
        ReadColors(data->text);
    return 1;
}

void CL_Cod2xDataSave(Cod2xDataState *state)
{
    memcpy(state->channel, channels, sizeof(channels));
}

void CL_Cod2xDataRestore(const Cod2xDataState *state)
{
    memcpy(channels, state->channel, sizeof(channels));
    ReadColors(channels[COD2X_DATA_COLORS].text);
}

/* Full data is already escaped by the script format. Literal packets can
   therefore establish a new base without a separate delta encoder. Replay
   each unfinished piece with its original boundary for the next update. */
void CL_Cod2xDataEmit(void (*emit)(const char *, void *), void *context)
{
    char packet[1024];
    for (int i = 0; i < COD2X_DATA_COUNT; ++i) {
        const DataChannel *data = channels + i;
        if (data->version) {
            int length = (int)strlen(data->text);
            int count = length ? (length + COD2X_DATA_PART - 1) / COD2X_DATA_PART : 1;
            for (int part = 0; part < count; ++part) {
                snprintf(packet, sizeof(packet), "S %d 0 %d %d %d %.*s", i, data->version,
                         part, count, COD2X_DATA_PART, data->text + part * COD2X_DATA_PART);
                emit(packet, context);
            }
        }
        int offset = 0;
        for (int part = 0; data->parts && part < data->next; ++part) {
            snprintf(packet, sizeof(packet), "S %d %d %d %d %d %.*s", i, data->base, data->pending,
                     part, data->parts, (int)data->length[part], data->delta + offset);
            emit(packet, context);
            offset += data->length[part];
        }
    }
}
#endif
