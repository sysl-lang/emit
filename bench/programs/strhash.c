// String building and hashing: sprintf into a buffer, strlen, and two byte-at-a-time hashes (djb2 and
// FNV-1a) over the result.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char text[64 * 1024];

static unsigned djb2(const char *s) {
    unsigned h = 5381;
    while (*s)
        h = h * 33u + (unsigned char)*s++;
    return h;
}

static unsigned fnv1a(const char *s, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

static size_t build(int round) {
    size_t at = 0;
    for (int i = 0; at + 32 < sizeof text; i++)
        at += (size_t)sprintf(text + at, "word%d-%d;", i * 7 + round, i ^ round);
    return at;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 160;
    unsigned sum = 0;

    for (int it = 0; it < iters; it++) {
        size_t n = build(it);
        for (int k = 0; k < 8; k++) {
            sum = sum * 31u + djb2(text + k);
            sum = sum * 31u + fnv1a(text, strlen(text + k));
        }
        sum += (unsigned)n;
    }
    printf("strhash: %u\n", sum);
    return 0;
}
