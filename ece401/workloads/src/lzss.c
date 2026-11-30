/* Workload: LZSS compression and decompression of generated English-like
 * text with hash chains (similar in spirit to 164.gzip / 256.bzip2). */
#include "rt.h"

#ifndef TEXT_BYTES
#define TEXT_BYTES 24000
#endif
#define WINDOW 4096
#define MIN_MATCH 3
#define MAX_MATCH 18
#define HASH_SIZE 4096
#define MAX_CHAIN 24

static const char *words[] = {
    "the",        "of",          "and",      "to",         "in",
    "a",          "is",          "that",     "for",        "it",
    "as",         "was",         "with",     "be",         "by",
    "on",         "not",         "he",       "this",       "are",
    "or",         "his",         "from",     "at",         "which",
    "but",        "have",        "an",       "had",        "they",
    "you",        "were",        "their",    "one",        "all",
    "we",         "can",         "her",      "has",        "there",
    "been",       "if",          "more",     "when",       "will",
    "would",      "who",         "so",       "branch",     "predictor",
    "perceptron", "history",     "pipeline", "cache",      "memory",
    "processor",  "instruction", "register", "simulation", "benchmark",
    "accuracy",   "hardware"};
#define NWORDS (sizeof(words) / sizeof(words[0]))

static unsigned
hash3(const unsigned char *p)
{
    return ((p[0] << 7) ^ (p[1] << 4) ^ p[2]) & (HASH_SIZE - 1);
}

int
main(void)
{
    unsigned char *text = rt_alloc(TEXT_BYTES + 64);
    unsigned char *out = rt_alloc(TEXT_BYTES * 2 + 64);
    unsigned char *back = rt_alloc(TEXT_BYTES + 64);
    int *head = rt_alloc(HASH_SIZE * sizeof(int));
    int *prev = rt_alloc(TEXT_BYTES * sizeof(int));
    uint64_t seed = 2001;

    /* Generate text: words with a skewed (Zipf-like) frequency. */
    long n = 0;
    while (n < TEXT_BYTES) {
        uint64_t r = rt_rand(&seed);
        unsigned w = (unsigned)((r % NWORDS) * ((r >> 20) % NWORDS) / NWORDS);
        const char *s = words[w];
        while (*s && n < TEXT_BYTES) {
            text[n++] = (unsigned char)*s++;
        }
        if (n < TEXT_BYTES) {
            text[n++] = ((r >> 40) % 11 == 0) ? '.' : ' ';
        }
    }

    for (int i = 0; i < HASH_SIZE; i++) {
        head[i] = -1;
    }

    /* Compress: a flag byte announces 8 items (literal or match). */
    long ip = 0, op = 0, flag_pos = 0;
    int nitems = 8;
    unsigned long matches = 0, literals = 0;
    while (ip < n) {
        if (nitems == 8) {
            flag_pos = op++;
            out[flag_pos] = 0;
            nitems = 0;
        }
        int best_len = 0, best_off = 0;
        if (ip + MIN_MATCH <= n) {
            unsigned h = hash3(text + ip);
            int cand = head[h], chain = 0;
            while (cand >= 0 && ip - cand <= WINDOW && chain++ < MAX_CHAIN) {
                int len = 0;
                while (len < MAX_MATCH && ip + len < n &&
                       text[cand + len] == text[ip + len]) {
                    len++;
                }
                if (len > best_len) {
                    best_len = len;
                    best_off = (int)(ip - cand);
                    if (len == MAX_MATCH) {
                        break;
                    }
                }
                cand = prev[cand];
            }
        }
        int advance;
        if (best_len >= MIN_MATCH) {
            out[flag_pos] |= (unsigned char)(1u << nitems);
            out[op++] = (unsigned char)((best_off - 1) & 0xFF);
            out[op++] = (unsigned char)((((best_off - 1) >> 8) << 4) |
                                        (best_len - MIN_MATCH));
            advance = best_len;
            matches++;
        } else {
            out[op++] = text[ip];
            advance = 1;
            literals++;
        }
        nitems++;
        for (int k = 0; k < advance; k++, ip++) { /* insert into chains */
            if (ip + MIN_MATCH <= n) {
                unsigned h = hash3(text + ip);
                prev[ip] = head[h];
                head[h] = (int)ip;
            }
        }
    }

    /* Decompress and compare. */
    long rp = 0, bp = 0;
    while (rp < op && bp < n) {
        unsigned flags = out[rp++];
        for (int bit = 0; bit < 8 && rp < op && bp < n; bit++) {
            if (flags & (1u << bit)) {
                int off = (out[rp] | ((out[rp + 1] >> 4) << 8)) + 1;
                int len = (out[rp + 1] & 0xF) + MIN_MATCH;
                rp += 2;
                for (int k = 0; k < len; k++, bp++) {
                    back[bp] = back[bp - off];
                }
            } else {
                back[bp++] = out[rp++];
            }
        }
    }
    int ok = bp == n && memcmp(text, back, n) == 0;
    rt_report("input_bytes", n);
    rt_report("compressed_bytes", op);
    rt_report("matches", matches);
    rt_report("literals", literals);
    return rt_finish(ok);
}
