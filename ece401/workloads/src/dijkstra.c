/* Workload: Dijkstra shortest paths on a random sparse graph with a binary
 * heap (pointer-heavy graph code, in the spirit of 181.mcf / 175.vpr).
 * The result is checked with the shortest-path optimality conditions. */
#include "rt.h"

#ifndef V
#define V 2500
#endif
#define DEG 6
#define E (V * DEG)
#define INF 0x3fffffffffffffffLL
#define SOURCES 3

typedef struct
{
    long long d;
    int v;
} item;

static int *first, *dst, *wt;
static long long *dist;
static item *heap;
static int hsize;

static void
push(long long d, int v)
{
    int i = hsize++;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (heap[p].d <= d) {
            break;
        }
        heap[i] = heap[p];
        i = p;
    }
    heap[i].d = d;
    heap[i].v = v;
}

static item
pop(void)
{
    item top = heap[0], last = heap[--hsize];
    int i = 0;
    for (;;) {
        int c = 2 * i + 1;
        if (c >= hsize) {
            break;
        }
        if (c + 1 < hsize && heap[c + 1].d < heap[c].d) {
            c++;
        }
        if (last.d <= heap[c].d) {
            break;
        }
        heap[i] = heap[c];
        i = c;
    }
    heap[i] = last;
    return top;
}

static void
dijkstra(int src)
{
    for (int i = 0; i < V; i++) {
        dist[i] = INF;
    }
    dist[src] = 0;
    hsize = 0;
    push(0, src);
    while (hsize) {
        item it = pop();
        if (it.d != dist[it.v]) {
            continue; /* stale entry */
        }
        for (int e = first[it.v]; e < first[it.v + 1]; e++) {
            long long nd = it.d + wt[e];
            if (nd < dist[dst[e]]) {
                dist[dst[e]] = nd;
                push(nd, dst[e]);
            }
        }
    }
}

static int
check(int src)
{
    if (dist[src] != 0) {
        return 0;
    }
    unsigned char *tight = rt_alloc(V);
    for (int v = 0; v < V; v++) {
        tight[v] = (v == src) || dist[v] == INF;
    }
    for (int u = 0; u < V; u++) {
        if (dist[u] == INF) {
            continue;
        }
        for (int e = first[u]; e < first[u + 1]; e++) {
            if (dist[dst[e]] > dist[u] + wt[e]) {
                return 0; /* an edge can still relax */
            }
            if (dist[dst[e]] == dist[u] + wt[e]) {
                tight[dst[e]] = 1;
            }
        }
    }
    for (int v = 0; v < V; v++) {
        if (!tight[v]) {
            return 0; /* no edge explains dist[v] */
        }
    }
    return 1;
}

int
main(void)
{
    uint64_t seed = 181;
    first = rt_alloc((V + 1) * sizeof(int));
    dst = rt_alloc(E * sizeof(int));
    wt = rt_alloc(E * sizeof(int));
    dist = rt_alloc(V * sizeof(long long));
    heap = rt_alloc((E + V) * sizeof(item));
    for (int u = 0; u < V; u++) {
        first[u] = u * DEG;
        for (int k = 0; k < DEG; k++) {
            uint64_t r = rt_rand(&seed);
            /* mostly local edges plus some long ones */
            int v = (k < 4) ? (u + 1 + (int)(r % 50)) % V : (int)(r % V);
            dst[u * DEG + k] = v;
            wt[u * DEG + k] = 1 + (int)((r >> 32) % 100);
        }
    }
    first[V] = E;

    int ok = 1;
    unsigned long long chk = 0;
    for (int s = 0; s < SOURCES; s++) {
        int src = (s * 997) % V;
        dijkstra(src);
        ok &= check(src);
        for (int v = 0; v < V; v++) {
            chk = chk * 1000003ULL + (unsigned long long)dist[v];
        }
    }
    rt_report("vertices", V);
    rt_report("checksum", chk);
    return rt_finish(ok);
}
