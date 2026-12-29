/* Equal entries have an order too, and the player sees it: which effect is drawn first, who stands above whom. */
#include "common_types.h"
#include "PC/universal/win_sort.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void CalculateRanks(void);
level_locals_t level;
static client_t slots[64];
serverStatic_t svs = { .clients = slots };
static gclient_t clients[64];

/* The digits are the keys. The order is what the sort of Windows 1.3 (0x57ac90) itself made of them. */
static const struct { const char *keys; unsigned char order[64]; } windows[] = {
    {"00", {1, 0}},
    {"000", {1, 2, 0}},
    {"1010", {1, 3, 2, 0}},
    {"212202", {4, 1, 3, 2, 5, 0}},
    {"00000000", {1, 2, 3, 4, 5, 6, 7, 0}},
    {"21120111", {4, 2, 6, 1, 5, 7, 3, 0}},
    {"000000000", {0, 1, 2, 3, 4, 5, 6, 7, 8}},
    {"313100103", {5, 7, 4, 6, 3, 1, 0, 2, 8}},
    {"0111111000", {0, 8, 7, 9, 3, 6, 2, 1, 5, 4}},
    {"000000000000", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    {"421411140312", {8, 2, 10, 4, 5, 6, 11, 1, 9, 3, 0, 7}},
    {"0110121101100002", {0, 14, 13, 3, 12, 11, 8, 6, 9, 10, 1, 4, 2, 7, 5, 15}},
    {"55112300244001010", {16, 12, 7, 6, 14, 11, 2, 15, 13, 3, 8, 4, 5, 9, 10, 0, 1}},
    {"231120003022012010023333", {12, 15, 9, 18, 7, 5, 6, 17, 3, 2, 13, 16, 10, 14, 19, 0, 11, 4, 1, 20, 21,
     22, 23, 8}},
    {"101001001001011000110000100011110", {16, 1, 27, 3, 4, 26, 6, 7, 25, 9, 10, 23, 12, 22, 21, 15, 32, 17,
     20, 19, 18, 14, 13, 11, 24, 8, 5, 2, 28, 29, 30, 31, 0}},
    {"411233124403550084227784177452764", {14, 15, 10, 2, 1, 24, 6, 19, 18, 3, 29, 7, 11, 5, 4, 32, 17, 9,
     8, 0, 27, 23, 12, 28, 13, 31, 25, 20, 21, 30, 26, 22, 16}},
    {"0000000000000000000000000000000000000000000000000000000000000000", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
     11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36,
     37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62,
     63}},
    {"3104101034466506554641351450312215155121365506445261250016364041", {54, 14, 2, 61, 44, 5, 27, 7, 55,
     56, 6, 51, 4, 39, 1, 37, 34, 63, 29, 32, 24, 21, 38, 30, 31, 52, 49, 28, 40, 58, 0, 8, 22, 60, 10, 9,
     47, 62, 46, 20, 18, 3, 25, 42, 23, 13, 17, 36, 48, 26, 35, 16, 33, 53, 43, 50, 45, 57, 12, 59, 19, 41,
     15, 11}},
};
typedef struct { int key, place; } keyed;
static int ByKey(const void *a, const void *b)
{
    int x = ((const keyed *)a)->key, y = ((const keyed *)b)->key;
    return x < y ? -1 : x > y;
}

static void WindowsSort(void)
{
    for (unsigned int i = 0; i < sizeof(windows) / sizeof(*windows); ++i) {
        keyed items[64];
        int count = (int)strlen(windows[i].keys);
        for (int j = 0; j < count; ++j)
            items[j] = (keyed){windows[i].keys[j], j};
        Com_SortLikeWindows(items, count, sizeof(*items), ByKey);
        for (int j = 0; j < count; ++j)
            assert(items[j].place == windows[i].order[j]);
    }
}

/* The class of a player on the scoreboard: more points, then fewer deaths, then those who only watch, then those who
 * still connect. Players of one class stand in the order the system's sort gives them. */
static long Standing(const gclient_t *client)
{
    if (client->sess.connected == CON_CONNECTING)
        return 3000000;
    if (client->sess.cs.team == TEAM_SPECTATOR)
        return 2000000 + (client - clients); /* these never tie */
    return 1000000 - 1000L * client->sess.score + client->sess.deaths;
}

static void Players(void)
{
    unsigned int seed = 883;
    for (int round = 0; round < 2000; ++round) {
        int seen[64] = {0}, first[64], count = 0;
        memset(&level, 0, sizeof(level));
        memset(clients, 0, sizeof(clients));
        level.clients = clients;
        level.maxclients = 1 + round % 64;
        for (int i = 0; i < level.maxclients; ++i) {
            seed = seed * 1103515245u + 12345u;
            clients[i].sess.connected = seed >> 16 & 7 ? CON_CONNECTED : seed >> 19 & 1 ? CON_CONNECTING : CON_DISCONNECTED;
            clients[i].sess.cs.team = seed >> 20 & 3 ? TEAM_ALLIES : seed >> 22 & 1 ? TEAM_SPECTATOR : TEAM_AXIS;
            clients[i].sess.score = (int)(seed >> 23 & 3) - 1; /* few values: many ties */
            clients[i].sess.deaths = seed >> 25 & 1;
            count += clients[i].sess.connected != CON_DISCONNECTED;
        }
        CalculateRanks();
        assert(level.numConnectedClients == count);
        for (int i = 0; i < count; ++i) {
            int player = level.sortedClients[i];
            assert(player >= 0 && player < level.maxclients && !seen[player]++);
            assert(clients[player].sess.connected != CON_DISCONNECTED);
            assert(!i || Standing(&clients[level.sortedClients[i - 1]]) <= Standing(&clients[player]));
        }
        /* The board doesn't jump: the same standing gives the same order, whatever stood there before. */
        memcpy(first, level.sortedClients, sizeof(first));
        for (int i = 0; i < 64; ++i)
            level.sortedClients[i] = 63 - i;
        CalculateRanks();
        assert(!memcmp(first, level.sortedClients, count * sizeof(int)));
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (!strcmp(argv[1], "windows-sort"))
        WindowsSort();
    else if (!strcmp(argv[1], "players"))
        Players();
    else
        abort();
    return 0;
}
