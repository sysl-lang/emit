// Arrays and pointers: indexing at each element width, two-dimensional arrays, pointer arithmetic
// forward and back, the difference of two pointers, pointer comparison, a pointer walking to one past
// the end, pointers to pointers, and an array passed to a function as a pointer.

#include "conform.h"
#include <stddef.h>

static volatile int n = 10;

static int32_t sum(const int32_t *p, int count) {
    int32_t s = 0;
    for (const int32_t *e = p + count; p < e; p++)
        s += *p;
    return s;
}

static void reverse(uint16_t *a, int count) {
    uint16_t *lo = a;
    uint16_t *hi = a + count - 1;
    while (lo < hi) {
        uint16_t t = *lo;
        *lo++ = *hi;
        *hi-- = t;
    }
}

int main(void) {
    uint8_t b[16];
    uint16_t h[10];
    int32_t w[10];
    int16_t grid[4][5];

    for (int i = 0; i < 16; i++)
        b[i] = (uint8_t)(i * 17);
    for (int i = 0; i < n; i++) {
        h[i] = (uint16_t)(i * 4099u);
        w[i] = (int32_t)i * -100003;
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 5; c++)
            grid[r][c] = (int16_t)(r * 10 - c);

    show("b[15]", b[15]);
    show("h[9]", h[9]);
    show("w sum", sum(w, n));
    show("w tail", sum(w + 5, n - 5));
    reverse(h, n);
    put_x16(h[0]);
    putchar(' ');
    put_x16(h[9]);
    put_nl();

    uint32_t gs = 0;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 5; c++)
            gs = gs * 3u + (uint32_t)grid[r][c];
    show_x("grid", gs);
    int16_t *flat = &grid[0][0];
    show("flat[13]", flat[13]);
    show("grid[2]+1", *(grid[2] + 1));

    int32_t *p = &w[7];
    int32_t *q = &w[2];
    show("p-q", (int)(p - q));
    show("q-p", (int)(q - p));
    show("p>q", p > q);
    show("p[-3]", p[-3]);
    ptrdiff_t d = &b[16] - &b[0];
    show("end-begin", (int)d);

    int32_t *ptrs[3] = {&w[1], &w[4], &w[8]};
    int32_t **pp = ptrs;
    show("**pp", **pp);
    show("*pp[2]", *pp[2]);
    pp++;
    **pp = 77;
    show("w[4]", w[4]);

    uint8_t *walk = b;
    uint32_t acc = 0;
    while (walk != b + 16)
        acc = acc * 7u + *walk++;
    show_x("walk", acc);
    return (int)(acc & 0x7f);
}
