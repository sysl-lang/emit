// Shifts at 8, 16 and 32 bits by every amount from 0 to the width less one: left, logical right and
// arithmetic right, by constants and by amounts known only when the program runs.

#include "conform.h"

static volatile uint8_t v8 = 0xa5;
static volatile int8_t n8 = -91;
static volatile uint16_t v16 = 0xa5c3;
static volatile int16_t n16 = -23101;
static volatile uint32_t v32 = 0xa5c3e187u;
static volatile int32_t n32 = -1513889401;

int main(void) {
    uint32_t h = 0;
    for (int s = 0; s < 8; s++) {
        h = h * 131u + (uint8_t)(v8 << s);
        h = h * 131u + (uint8_t)(v8 >> s);
        h = h * 131u + (uint8_t)(n8 >> s);
    }
    show_x("8", h);
    h = 0;
    for (int s = 0; s < 16; s++) {
        h = h * 131u + (uint16_t)((uint32_t)v16 << s);
        h = h * 131u + (uint16_t)(v16 >> s);
        h = h * 131u + (uint16_t)(n16 >> s);
    }
    show_x("16", h);
    h = 0;
    for (int s = 0; s < 32; s++) {
        h = h * 131u + (v32 << s);
        h = h * 131u + (v32 >> s);
        h = h * 131u + (uint32_t)(n32 >> s);
    }
    show_x("32", h);

    show_x("u32<<0", v32 << 0);
    show_x("u32<<31", v32 << 31);
    show_x("u32>>0", v32 >> 0);
    show_x("u32>>31", v32 >> 31);
    show_x("s32>>0", (uint32_t)(n32 >> 0));
    show_x("s32>>31", (uint32_t)(n32 >> 31));
    show_x("s32>>16", (uint32_t)(n32 >> 16));
    show_x("u16>>15", v16 >> 15);
    show_x("s16>>15", (uint32_t)(int32_t)(n16 >> 15));
    show_x("u8<<7", (uint8_t)(v8 << 7));
    show_x("s8>>7", (uint32_t)(int32_t)(n8 >> 7));
    show_x("1<<31", (uint32_t)1 << 31);
    show_x("pos>>31", (uint32_t)((int32_t)0x7fffffff >> 30));
    return (int)(h & 0x3f);
}
