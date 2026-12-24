// Negations, and products by constants next to a power of two, at 8, 16 and 32 bits, unsigned and signed:
// the shapes an optimiser rewrites as a shift and an addition or a subtraction. Every operand is known only
// when the program runs, and no signed operation overflows a 32-bit integer.

#include "conform.h"

static volatile uint32_t us[6] = {0u, 1u, 0x7fffffffu, 0x80000000u, 0xffffffffu, 0x9abcdef0u};
static volatile int32_t ss[6] = {0, 1, -1, 12345, -54321, 65535};

#define EACH(X) \
    X(3) X(5) X(7) X(9) X(10) X(15) X(17) X(31) X(33) X(100) X(255) X(257) X(-1) X(-2) X(-3) X(-4) X(-5) X(-7) X(-8) X(-9)

static uint32_t mix(uint32_t h, uint32_t v) {
    return (h ^ v) * 16777619u + 1u;
}

static uint32_t products_u(uint32_t x, uint32_t y) {
    uint32_t h = 0;
#define X(k) \
    h = mix(h, x * (uint32_t)(k)); \
    h = mix(h, x * (uint32_t)(k) + y); \
    h = mix(h, y - x * (uint32_t)(k));
    EACH(X)
#undef X
    return h;
}

static uint32_t products_s(int32_t x) {
    uint32_t h = 0;
#define X(k) h = mix(h, (uint32_t)(x * (int32_t)(k)));
    EACH(X)
#undef X
    return h;
}

static uint32_t products_narrow(uint8_t a, uint16_t b) {
    uint32_t h = 0;
#define X(k) \
    h = mix(h, (uint8_t)((unsigned)a * (unsigned)(k))); \
    h = mix(h, (uint16_t)((uint32_t)b * (uint32_t)(k)));
    EACH(X)
#undef X
    return h;
}

static uint32_t negations(uint32_t x, uint32_t y) {
    uint32_t h = mix(0, 0u - x);
    h = mix(h, -x);
    h = mix(h, 0u - (0u - x));
    h = mix(h, 0u - (x - y));
    h = mix(h, x - (0u - y));
    h = mix(h, x + (0u - y));
    h = mix(h, x & (0u - x));
    h = mix(h, 0u - (x << 3));
    h = mix(h, 0u - (x >> 31));
    h = mix(h, -(x * y));
    h = mix(h, x - x * y);
    h = mix(h, (uint8_t)(0u - (uint8_t)x));
    return mix(h, (uint16_t)(0u - (uint16_t)y));
}

// One constant read by several products of a loop, beside one that needs none.
static uint32_t shared(uint32_t x, int n) {
    for (int i = 0; i < n; i++)
        x = ((x * 100u) ^ (x * 3u)) * 100u - x * 7u;
    return x;
}

int main(void) {
    uint32_t h = 0;
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++) {
            h = mix(h, products_u(us[i], us[j]));
            h = mix(h, products_narrow((uint8_t)us[i], (uint16_t)us[j]));
            h = mix(h, negations(us[i], us[j]));
        }
    show_x("unsigned", h);
    for (int i = 0; i < 6; i++)
        show_x("signed", products_s(ss[i]));
    show("-12345", -ss[3]);
    show("0-(-54321)", 0 - ss[4]);
    show("12345*3", ss[3] * 3);
    show("12345*-7", ss[3] * -7);
    show("-54321*31", ss[4] * 31);
    show_x("low bit", us[5] & (0u - us[5]));
    show_x("shared", shared(us[5], 9));
    return (int)(h >> 26);
}
