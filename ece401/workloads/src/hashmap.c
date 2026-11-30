/* Workload: word counting with an open-addressing hash table of strings
 * (hashing, string compares and probing, like the symbol tables in
 * 176.gcc, 253.perlbmk and 255.vortex). */
#include "rt.h"

#ifndef NWORDS
#define NWORDS 12000
#endif
#define TABLE (1 << 14)
#define MAXLEN 12

static const char *syll[] = {"ka", "ri", "to", "ne", "mu",  "sa", "lo", "pe",
                             "di", "ve", "ra", "zu", "chi", "an", "or", "el"};

static char keys[TABLE][MAXLEN + 1];
static unsigned counts[TABLE];
static unsigned char used[TABLE];

static unsigned
fnv1a(const char *s)
{
    unsigned h = 2166136261u;
    while (*s) {
        h = (h ^ (unsigned char)*s++) * 16777619u;
    }
    return h;
}

static int
streq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void
make_word(uint64_t *seed, char *w)
{
    uint64_t r = rt_rand(seed);
    /* Skewed choice of 1-4 syllables so some words repeat often. */
    int nsyl = 1 + (int)((r & 3) * ((r >> 2) & 3) / 3);
    int len = 0;
    for (int i = 0; i < nsyl; i++) {
        uint64_t q = rt_rand(seed);
        const char *s = syll[(q % 16) * ((q >> 8) % 16) / 16];
        while (*s && len < MAXLEN) {
            w[len++] = *s++;
        }
    }
    w[len] = 0;
}

static unsigned *
lookup(const char *w, int insert)
{
    unsigned i = fnv1a(w) & (TABLE - 1);
    while (used[i]) {
        if (streq(keys[i], w)) {
            return &counts[i];
        }
        i = (i + 1) & (TABLE - 1); /* linear probing */
    }
    if (!insert) {
        return 0;
    }
    used[i] = 1;
    memcpy(keys[i], w, strlen(w) + 1);
    return &counts[i];
}

int
main(void)
{
    uint64_t seed = 255;
    char w[MAXLEN + 1];
    for (int i = 0; i < NWORDS; i++) {
        make_word(&seed, w);
        (*lookup(w, 1))++;
    }
    unsigned distinct = 0, total = 0, maxc = 0;
    for (int i = 0; i < TABLE; i++) {
        if (used[i]) {
            distinct++;
            total += counts[i];
            if (counts[i] > maxc) {
                maxc = counts[i];
            }
        }
    }
    /* Look up a second stream of words; count hits. */
    unsigned hits = 0;
    for (int i = 0; i < NWORDS; i++) {
        make_word(&seed, w);
        if (lookup(w, 0)) {
            hits++;
        }
    }
    rt_report("distinct_words", distinct);
    rt_report("most_frequent_count", maxc);
    rt_report("lookup_hits", hits);
    return rt_finish(total == NWORDS && distinct > 0 && hits > 0);
}
