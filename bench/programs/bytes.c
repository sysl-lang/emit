// Byte loops written out by hand: a forward copy, an overlapping backward move, a fill, and a compare,
// as a naive memcpy, memmove, memset and memcmp would be.
#include <stdio.h>
#include <stdlib.h>

#define SIZE 65536

static unsigned char src[SIZE], dst[SIZE];

static void copy(unsigned char *d, const unsigned char *s, int n) {
    for (int i = 0; i < n; i++)
        d[i] = s[i];
}

static void move_up(unsigned char *p, int by, int n) {
    for (int i = n - 1; i >= 0; i--)
        p[i + by] = p[i];
}

static void fill(unsigned char *p, int c, int n) {
    while (n-- > 0)
        *p++ = (unsigned char)c;
}

static int compare(const unsigned char *a, const unsigned char *b, int n) {
    for (int i = 0; i < n; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 720;
    unsigned sum = 0, seed = 3;

    for (int it = 0; it < iters; it++) {
        for (int i = 0; i < SIZE; i++) {
            seed = seed * 1103515245u + 12345u;
            src[i] = (unsigned char)(seed >> 16);
        }
        copy(dst, src, SIZE);
        sum = sum * 31u + (unsigned)compare(dst, src, SIZE);
        move_up(dst, 7, SIZE - 7);
        sum = sum * 31u + (unsigned)compare(dst + 7, src, SIZE - 7);
        sum = sum * 31u + (unsigned)compare(dst, src, SIZE);
        fill(dst + 100, it, SIZE - 200);
        for (int i = 0; i < SIZE; i += 251)
            sum = sum * 31u + dst[i];
    }
    printf("bytes: %u\n", sum);
    return 0;
}
