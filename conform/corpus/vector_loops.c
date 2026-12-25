// needs: float
// Loops over arrays an optimiser may do several elements at a time. Each is written twice from one body: with a plain
// counter, and with a volatile one, which has to go an element at a time. Both run over the same bytes for
// numbers of trips about those a vector holds, and the program prints how many runs left different memory or a
// different result: 0 for every loop.

#include "conform.h"

#define ROOM 48

struct arrays {
    uint8_t b[ROOM], c[ROOM];
    int16_t h[ROOM];
    int32_t w[ROOM], v[ROOM];
    float f[ROOM], g[ROOM];
};

typedef uint32_t kernel(uint8_t *b, const uint8_t *c, int16_t *h, int32_t *w, const int32_t *v, float *f, const float *g, int n, int32_t k);

#define LOOP(name, first, ...)                                                                                        \
    static uint32_t name##_plain(uint8_t *b, const uint8_t *c, int16_t *h, int32_t *w, const int32_t *v, float *f,    \
                                 const float *g, int n, int32_t k) {                                                  \
        uint32_t r = first;                                                                                           \
        for (int i = 0; i < n; i++) {                                                                                 \
            __VA_ARGS__                                                                                               \
        }                                                                                                             \
        return r;                                                                                                     \
    }                                                                                                                 \
    static uint32_t name##_single(uint8_t *b, const uint8_t *c, int16_t *h, int32_t *w, const int32_t *v, float *f,   \
                                  const float *g, int n, int32_t k) {                                                 \
        uint32_t r = first;                                                                                           \
        for (volatile int at = 0; at < n; at++) {                                                                     \
            int i = at;                                                                                               \
            __VA_ARGS__                                                                                               \
        }                                                                                                             \
        return r;                                                                                                     \
    }

LOOP(copy, 0, w[i] = v[i];)
LOOP(fill, 0, w[i] = k; b[i] = 7;)
LOOP(count, 0, w[i] = i;)
LOOP(scale, 0, w[i] = (int32_t)((uint32_t)v[i] * (uint32_t)k + 9u);)
LOOP(bits, 0, w[i] = (w[i] & v[i]) ^ (int32_t)((uint32_t)v[i] >> 3);)
LOOP(bytes, 0, b[i] = (uint8_t)(b[i] + c[i]);)
LOOP(average, 0, b[i] = (uint8_t)((b[i] + c[i] + 1) >> 1);)
LOOP(shorts, 0, h[i] = (int16_t)(h[i] * (int32_t)3 - c[i]);)
LOOP(widen, 0, w[i] = c[i];)
LOOP(widen_signed, 0, w[i] = h[i];)
LOOP(narrow, 0, b[i] = (uint8_t)v[i];)
LOOP(clamp, 0, w[i] = v[i] < k ? v[i] : k;)
LOOP(floats, 0, f[i] = f[i] * g[i] + g[i];)
LOOP(sum, 5, r += (uint32_t)v[i];)
LOOP(sum_bytes, 0, r += c[i];)
LOOP(any_bits, 0, r |= (uint32_t)v[i];)
LOOP(parity, 1, r ^= (uint32_t)v[i];)
LOOP(least, 0xffffffffu, if ((uint32_t)v[i] < r) r = (uint32_t)v[i];)
LOOP(products, 0, r += (uint32_t)w[i] * (uint32_t)v[i];)
LOOP(ahead, 0, w[i] = w[i + 1];)
LOOP(behind, 0, if (i > 0) w[i] = w[i - 1] + 1;)

static struct arrays one, two;

static void start(struct arrays *a) {
    uint32_t x = 12345;

    for (int i = 0; i < ROOM; i++) {
        x = x * 1103515245u + 12345u;
        a->b[i] = (uint8_t)(x >> 16);
        a->c[i] = (uint8_t)(x >> 24);
        a->h[i] = (int16_t)((x >> 9) & 0x3fff);
        a->w[i] = (int32_t)(x >> 1);
        a->v[i] = (int32_t)((x >> 7) & 0xffffff);
        a->f[i] = (float)(int32_t)((x >> 20) & 255);
        a->g[i] = (float)(int32_t)((x >> 12) & 15);
    }
}

static int differs(void) {
    const uint8_t *p = (const uint8_t *)&one, *q = (const uint8_t *)&two;

    for (unsigned i = 0; i < sizeof one; i++)
        if (p[i] != q[i])
            return 1;
    return 0;
}

static const int lengths[] = { 0, 1, 4, 7, 8, 9, 16, 31, 33, 47 };

static void compare(const char *label, kernel *plain, kernel *single) {
    int32_t bad = 0;

    for (unsigned j = 0; j < sizeof lengths / sizeof lengths[0]; j++) {
        int n = lengths[j];

        start(&one);
        start(&two);

        uint32_t r = plain(one.b, one.c, one.h, one.w, one.v, one.f, one.g, n, 77777);
        uint32_t s = single(two.b, two.c, two.h, two.w, two.v, two.f, two.g, n, 77777);

        if (r != s || differs())
            bad++;
    }
    show(label, bad);
}

// `w` and `v` in one array, from eight elements before one another to eight after.
static void overlaps(void) {
    int32_t bad = 0;

    for (int d = -8; d <= 8; d++) {
        start(&one);
        start(&two);
        scale_plain(0, 0, 0, one.w + 8, one.w + 8 + d, 0, 0, 30, 3);
        scale_single(0, 0, 0, two.w + 8, two.w + 8 + d, 0, 0, 30, 3);
        if (differs())
            bad++;
    }
    show("overlaps", bad);
}

// Lengths the program knows, one a vector's elements divide and one they do not.
static void known(void) {
    static int32_t a[19];
    int32_t t = 0, u = 0;

    for (int i = 0; i < 16; i++)
        a[i] = i * i;
    for (int i = 0; i < 16; i++)
        t += a[i];
    show("squares", t);
    for (int i = 0; i < 19; i++)
        a[i] = 3 * i;
    for (int i = 0; i < 19; i++)
        u += a[i];
    show("threes", u);
}

#define COMPARE(name) compare(#name, name##_plain, name##_single)

int main(void) {
    COMPARE(copy);
    COMPARE(fill);
    COMPARE(count);
    COMPARE(scale);
    COMPARE(bits);
    COMPARE(bytes);
    COMPARE(average);
    COMPARE(shorts);
    COMPARE(widen);
    COMPARE(widen_signed);
    COMPARE(narrow);
    COMPARE(clamp);
    COMPARE(floats);
    COMPARE(sum);
    COMPARE(sum_bytes);
    COMPARE(any_bits);
    COMPARE(parity);
    COMPARE(least);
    COMPARE(products);
    COMPARE(ahead);
    COMPARE(behind);
    overlaps();
    known();
    return 0;
}
