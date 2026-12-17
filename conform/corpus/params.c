// Calls with many parameters of mixed widths — more than any convention passes in registers, so the
// rest go on the stack — and functions with many values live at once, more than a machine has
// registers, so some are spilled and reloaded across calls.

#include "conform.h"

static volatile int seed = 1;

static uint32_t many(uint8_t a, int16_t b, uint32_t c, int8_t d, uint16_t e, int32_t f, uint8_t g, int16_t h,
                     uint32_t i, int8_t j, uint16_t k, int32_t l) {
    uint32_t r = a;
    r = r * 3u + (uint32_t)(int32_t)b;
    r = r * 3u + c;
    r = r * 3u + (uint32_t)(int32_t)d;
    r = r * 3u + e;
    r = r * 3u + (uint32_t)f;
    r = r * 3u + g;
    r = r * 3u + (uint32_t)(int32_t)h;
    r = r * 3u + i;
    r = r * 3u + (uint32_t)(int32_t)j;
    r = r * 3u + k;
    r = r * 3u + (uint32_t)l;
    return r;
}

static int32_t last_of(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f, int32_t g, int32_t h,
                       int32_t i, int32_t j) {
    return j * 1000 + i * 100 + a;
}

static uint32_t identity(uint32_t x) {
    return x;
}

static uint32_t pressure(uint32_t s) {
    uint32_t v0 = s + 1u, v1 = s * 3u, v2 = s ^ 0x55u, v3 = s + 0x100u, v4 = s * 7u, v5 = s - 9u;
    uint32_t v6 = s << 3, v7 = s >> 1, v8 = s + 77u, v9 = s * 11u, v10 = s ^ 0xf0f0u, v11 = s + 13u;
    uint32_t v12 = s * 17u, v13 = s - 1u, v14 = s + 0x1000u, v15 = s * 19u, v16 = s ^ 0xffu, v17 = s + 3u;
    uint32_t v18 = s * 23u, v19 = s + 29u, v20 = s * 31u, v21 = s ^ 0x1234u, v22 = s + 37u, v23 = s * 41u;
    uint32_t v24 = s + 43u, v25 = s * 47u, v26 = s ^ 0x77u, v27 = s + 53u, v28 = s * 59u, v29 = s + 61u;
    uint32_t t = identity(s);
    return v0 + v1 * 2u + v2 * 3u + v3 * 4u + v4 * 5u + v5 * 6u + v6 * 7u + v7 * 8u + v8 * 9u + v9 * 10u +
           v10 * 11u + v11 * 12u + v12 * 13u + v13 * 14u + v14 * 15u + v15 * 16u + v16 * 17u + v17 * 18u +
           v18 * 19u + v19 * 20u + v20 * 21u + v21 * 22u + v22 * 23u + v23 * 24u + v24 * 25u + v25 * 26u +
           v26 * 27u + v27 * 28u + v28 * 29u + v29 * 30u + t;
}

int main(void) {
    show_x("many", many(200, -3, 0x12345678u, -100, 60000, -2000000, 7, 32767, 0xffffffffu, 127, 1, -1));
    show_x("many seeded", many((uint8_t)seed, (int16_t)seed, (uint32_t)seed, (int8_t)seed, (uint16_t)seed, seed,
                               (uint8_t)seed, (int16_t)seed, (uint32_t)seed, (int8_t)seed, (uint16_t)seed, seed));
    show("last_of", last_of(seed, 2, 3, 4, 5, 6, 7, 8, 9, 10));
    show_x("pressure", pressure((uint32_t)seed + 1000u));
    show_x("pressure 0", pressure((uint32_t)seed - 1u));
    return (int)(pressure((uint32_t)seed) & 0x7f);
}
