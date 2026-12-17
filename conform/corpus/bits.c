// Bitwise operations at each width: and, or, xor and not, rotations written as a pair of shifts, a
// population count, the highest and lowest set bit found by loops, bytes swapped, and masks built from
// shifts — the idioms a selector may match to single instructions.

#include "conform.h"

static volatile uint32_t xs[] = {0, 1, 0x80000000u, 0xffffffffu, 0x12345678u, 0xf0f0f0f0u, 0x00010000u, 0xdeadbeefu};
static volatile uint16_t hs[] = {0, 1, 0x8000, 0xffff, 0x1234, 0xa5a5};
static volatile uint8_t bs[] = {0, 1, 0x80, 0xff, 0x5a, 0x3c};

static uint32_t rotl32(uint32_t x, unsigned r) {
    r &= 31u;
    return r == 0 ? x : (x << r) | (x >> (32u - r));
}

static uint16_t rotr16(uint16_t x, unsigned r) {
    r &= 15u;
    return r == 0 ? x : (uint16_t)((x >> r) | ((uint32_t)x << (16u - r)));
}

static int popcount(uint32_t x) {
    int n = 0;
    while (x) {
        x &= x - 1u;
        n++;
    }
    return n;
}

static int highest(uint32_t x) {
    int n = -1;
    while (x) {
        x >>= 1;
        n++;
    }
    return n;
}

static int lowest(uint32_t x) {
    if (x == 0)
        return -1;
    int n = 0;
    while (!(x & 1u)) {
        x >>= 1;
        n++;
    }
    return n;
}

static uint32_t bswap32(uint32_t x) {
    return (x >> 24) | ((x >> 8) & 0xff00u) | ((x << 8) & 0xff0000u) | (x << 24);
}

int main(void) {
    uint32_t h = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t x = xs[i];
        h = h * 37u + (x & 0x0ff00ff0u) + (x | 0x01u) + (x ^ 0xa5a5a5a5u) + ~x;
        put_i32(popcount(x));
        putchar(' ');
        put_i32(highest(x));
        putchar(' ');
        put_i32(lowest(x));
        putchar(' ');
        put_x32(bswap32(x));
        putchar(' ');
        put_x32(rotl32(x, (unsigned)i * 5u));
        put_nl();
    }
    show_x("32", h);
    h = 0;
    for (int i = 0; i < 6; i++) {
        uint16_t x = hs[i];
        h = h * 37u + (uint16_t)~x + (uint16_t)(x & 0x0ff0u) + (uint16_t)(x ^ 0xffffu) + rotr16(x, (unsigned)i * 3u);
    }
    show_x("16", h);
    h = 0;
    for (int i = 0; i < 6; i++) {
        uint8_t x = bs[i];
        h = h * 37u + (uint8_t)~x + (uint8_t)(x & 0x0fu) + (uint8_t)(x | 0xf0u) + (uint8_t)((x << 3) | (x >> 5));
    }
    show_x("8", h);
    for (unsigned k = 0; k <= 32; k += 8) {
        uint32_t mask = k == 32 ? 0xffffffffu : ((uint32_t)1 << k) - 1u;
        show_x("mask", mask);
    }
    show("!x", !xs[0] + !xs[1]);
    return popcount(xs[7]);
}
