/* Compare every pair on deterministic directed graphs with an independent
   all-pairs calculation, including ties, disconnected nodes and closures. */
#include "nav.h"
#undef NDEBUG
#include <assert.h>

enum { N = 19, INF = 100000 };
static unsigned state = 17;
static unsigned Random(void)
{
    state = state*1664525u+1013904223u;
    return state >> 16;
}

int main(void)
{
    SpHost h = {0};
    SpWorld world = {.host=&h};
    assert(SpBegin(&h, N, 1));
    NavAgent a = {{0}, NAV_AXIS, NAV_ANY, -1};
    NavNode nodes[N] = {0};
    NavLink links[N*N];
    Nav g = {.world=&world, .count=N, .nodes=nodes, .links=links};
    for (int i = 0; i < N; i++) {
        nodes[i].id = SpSpawn(&h)->pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    for (int sample = 0; sample < 80; sample++) {
        int cost[N][N];
        g.edges = 0;
        for (int i = 0; i < N; i++) {
            nodes[i].first = g.edges;
            for (int j = 0; j < N; j++) {
                cost[i][j] = i == j ? 0 : INF;
                if (i == j || Random()%5) continue;
                int weight = 1+Random()%12, blocked = !(Random()%5);
                links[g.edges++] = (NavLink){.to=j, .cost=weight, .blocked=blocked};
                if (!blocked) cost[i][j] = weight;
            }
            nodes[i].count = g.edges-nodes[i].first;
        }
        for (int k = 0; k < N; k++)
            for (int i = 0; i < N; i++)
                for (int j = 0; j < N; j++)
                    if (cost[i][k]+cost[k][j] < cost[i][j])
                        cost[i][j] = cost[i][k]+cost[k][j];
        for (int i = 0; i < N; i++)
            for (int j = 0; j < N; j++) {
                double d;
                int v = NavNext(&g, i, j, a, &d);
                assert((v < 0) == (cost[i][j] == INF));
                if (v >= 0) {
                    assert(d == cost[i][j]);
                    assert(i == j ? v == i : NavOpen(&g, i, v, a));
                    assert(cost[i][v]+cost[v][j] == d);
                }
            }
    }
    SpEnd(&h);
}
