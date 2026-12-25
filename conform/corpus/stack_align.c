// Automatic objects, parameters, compound literals and arrays of a length known at run time that ask for
// more alignment than the stack keeps, wherever the stack pointer happens to be: in recursion, beside
// `__builtin_alloca`, with arguments passed on the stack both ways, and in a frame of several pages.

#include "conform.h"
#include <stddef.h>

struct line {
    _Alignas(64) int32_t tag;
    char body[60];
};

// What `p` is past a multiple of `by`.
static int32_t past(const void *p, int32_t by) {
    return (int32_t)((uintptr_t)p % (uintptr_t)by);
}

static int32_t deep(int32_t n) {
    char pad[5];
    _Alignas(32) char a[3];
    _Alignas(128) int32_t b = n;
    pad[n % 5] = (char)n;
    a[n % 3] = (char)n;
    int32_t bad = past(a, 32) + past(&b, 128);
    if (n > 0)
        bad += deep(n - 1);
    return bad + (b - n) + (a[n % 3] - pad[n % 5]);
}

static int32_t params(int32_t a __attribute__((aligned(32))), struct line s, char c __attribute__((aligned(64)))) {
    a++;
    s.tag++;
    c++;
    return past(&a, 32) * 1000 + past(&s, 64) * 1000 + past(&c, 64) * 1000 + a + s.tag + s.body[59] + c;
}

static struct line made(int32_t v) {
    struct line r = {v, {0}};
    r.body[59] = (char)(v + 1);
    return r;
}

static int32_t many(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f, int32_t g, int32_t h, int32_t i,
                    int32_t j, struct line s) {
    _Alignas(256) int32_t sum = a + b + c + d + e + f + g + h;
    return past(&sum, 256) * 1000 + sum + i * 10 + j * 100 + s.tag;
}

static int32_t dynamic(int32_t n) {
    int32_t bad = 0;
    for (int32_t k = 1; k <= n; k++) {
        _Alignas(64) char v[k];
        _Alignas(32) int32_t w = k;
        char *p = __builtin_alloca((size_t)k);
        v[0] = (char)k;
        v[k - 1] = (char)k;
        p[k - 1] = 1;
        bad += past(v, 64) + past(&w, 32) + (v[0] - k) + (w - k);
        bad += many(k, 0, 0, 0, 0, 0, 0, 0, 0, 0, made(0)) - k;
    }
    return bad;
}

static int32_t large(int32_t n) {
    _Alignas(4096) char page[3];
    char block[20000];
    _Alignas(64) int32_t last = n;
    block[n] = 7;
    page[2] = 5;
    return past(page, 4096) * 1000 + past(&last, 64) * 1000 + block[n] + page[2] + last;
}

int main(void) {
    show("deep", deep(20));
    show("params", params(1, made(10), 5));
    show("many", many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, made(3)));
    show("dynamic", dynamic(40));
    show("large", large(19999));
    show("literal", past(&(struct line){1, {0}}, 64) + made(5).body[59]);
    return 0;
}
