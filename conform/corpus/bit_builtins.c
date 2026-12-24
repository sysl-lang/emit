// needs: i64
// GCC's bit builtins and `__builtin_alloca`: the counts, byte swaps, bit reversals and rotates at each
// exact width, over operands read at run time; the `int` and `long` forms, whose widths are the
// target's, held against loops; and storage from `__builtin_alloca` kept past the block that made it.

#include "conform.h"

static volatile uint32_t xs[] = {1, 2, 0x80, 0x8000, 0x80000000u, 0x7fffffffu, 0xffffffffu, 0x12345678u, 0x00010000u, 0xdeadbeefu};

static int low_zeros(uint64_t v, int w) {
    int n = 0;
    while (n < w && !(v >> n & 1))
        n++;
    return n;
}

static int high_zeros(uint64_t v, int w) {
    int n = 0;
    while (n < w && !(v >> (w - 1 - n) & 1))
        n++;
    return n;
}

static int ones(uint64_t v) {
    int n = 0;
    for (; v; v >>= 1)
        n += v & 1;
    return n;
}

static void put64(uint64_t v) {
    put_x32((uint32_t)(v >> 32));
    put_x32((uint32_t)v);
}

static void line(uint32_t x) {
    uint64_t q = (uint64_t)x * 0x100000001ull ^ 0x0f0000000000000full;
    uint8_t b = (uint8_t)x;
    uint16_t h = (uint16_t)x;

    put_hexn(__builtin_clzg(b, 99), 2);
    put_hexn(__builtin_ctzg(b, 99), 2);
    put_hexn(__builtin_popcountg(b), 2);
    put_hexn(__builtin_clzg(h, 99), 2);
    put_hexn(__builtin_ctzg(h, 99), 2);
    put_hexn(__builtin_popcountg(h), 2);
    put_hexn(__builtin_clzg(x), 2);
    put_hexn(__builtin_ctzg(x), 2);
    put_hexn(__builtin_popcountg(x), 2);
    put_hexn(__builtin_clzll(q), 2);
    put_hexn(__builtin_ctzll(q), 2);
    put_hexn(__builtin_popcountll(q), 2);
    put_hexn(__builtin_ffsll(q), 2);
    put_hexn(__builtin_clrsbll(q), 2);
    put_hexn(__builtin_parityll(q), 2);
    put_nl();

    put_hexn(__builtin_bswap16(h), 4);
    put_x32(__builtin_bswap32(x));
    put64(__builtin_bswap64(q));
    put_hexn(__builtin_bitreverse8(b), 2);
    put_hexn(__builtin_bitreverse16(h), 4);
    put_x32(__builtin_bitreverse32(x));
    put64(__builtin_bitreverse64(q));
    put_nl();

    put_hexn(__builtin_rotateleft8(b, x >> 3), 2);
    put_hexn(__builtin_rotateright8(b, x >> 3), 2);
    put_hexn(__builtin_rotateleft16(h, x >> 3), 4);
    put_hexn(__builtin_rotateright16(h, x >> 3), 4);
    put_x32(__builtin_rotateleft32(x, x >> 3));
    put_x32(__builtin_rotateright32(x, x >> 3));
    put64(__builtin_rotateleft64(q, x >> 3));
    put64(__builtin_rotateright64(q, x >> 3));
    put_x32(__builtin_rotateleft32(x, 7));
    put_x32(__builtin_rotateright32(x, 7));
    put_nl();
}

static int wrong(uint32_t x) {
    unsigned i = (unsigned)x;
    unsigned long l = x;
    int w = (int)sizeof i * 8, lw = (int)sizeof l * 8, n = 0;

    if (i) {
        n += __builtin_clz(i) != high_zeros(i, w);
        n += __builtin_ctz(i) != low_zeros(i, w);
    }
    n += __builtin_clzl(l) != high_zeros(l, lw);
    n += __builtin_ctzl(l) != low_zeros(l, lw);
    n += __builtin_ffs(i) != (i ? low_zeros(i, w) + 1 : 0);
    n += __builtin_ffsl(l) != low_zeros(l, lw) + 1;
    n += __builtin_popcount(i) != ones(i);
    n += __builtin_popcountl(l) != ones(l);
    n += __builtin_parity(i) != (ones(i) & 1);
    n += __builtin_parityl(l) != (ones(l) & 1);
    n += __builtin_clrsb((int)i) != high_zeros(i ^ ((int)i < 0 ? ~0u : 0u), w) - 1;
    n += __builtin_clrsbl((long)l) != high_zeros(l ^ ((long)l < 0 ? ~0ul : 0ul), lw) - 1;
    return n;
}

static char *copy_of(char *to, int k) {
    for (int j = 0; j < 8; j++)
        to[j] = (char)('a' + k + j);
    return to;
}

int main(void) {
    int bad = 0;
    char *kept[4];

    for (unsigned i = 0; i < sizeof xs / sizeof *xs; i++) {
        line(xs[i]);
        bad += wrong(xs[i]);
    }

    put_u32((uint32_t)bad);
    put_nl();

    for (int k = 0; k < 4; k++) {
        kept[k] = copy_of(__builtin_alloca(8), k);
    }

    for (int k = 0; k < 4; k++) {
        for (int j = 0; j < 8; j++)
            putchar(kept[k][j]);
        put_nl();
    }

    return 0;
}
