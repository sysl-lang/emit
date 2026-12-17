// Integer conversions: truncation to each narrower width, sign and zero extension from each, signed to
// unsigned and back at the boundaries, and the usual arithmetic conversions where signed meets unsigned.

#include "conform.h"

static volatile uint32_t w[] = {0, 1, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff, 0x10000, 0x7fffffffu, 0x80000000u,
                                0xfffffffeu, 0xffffffffu, 0x12345678u, 0x89abcdefu};

int main(void) {
    for (int i = 0; i < 16; i++) {
        uint32_t x = w[i];
        put_x32(x);
        putchar(' ');
        put_x8((uint8_t)x);
        putchar(' ');
        put_x32((uint32_t)(int32_t)(int8_t)x);
        putchar(' ');
        put_x16((uint16_t)x);
        putchar(' ');
        put_x32((uint32_t)(int32_t)(int16_t)x);
        putchar(' ');
        put_i32((int32_t)x);
        putchar(' ');
        put_i32((int16_t)x);
        putchar(' ');
        put_i32((int8_t)x);
        putchar(' ');
        put_i32((signed char)x);
        putchar(' ');
        put_i32((unsigned char)x);
        put_nl();
    }

    // Signed meets unsigned of the same width: the signed one converts.
    int32_t m1 = (int32_t)w[13];
    show("-1<1u (32)", m1 < (uint32_t)w[1]);
    show("-1<1 (32)", m1 < (int32_t)w[1]);
    // A narrower unsigned promotes to a wider signed and keeps its value.
    uint16_t big = (uint16_t)w[8];
    int32_t sbig = big;
    show("u16 ffff as s32", sbig);
    show("u16 ffff > -1", (int32_t)big > m1);
    uint8_t b = (uint8_t)w[4];
    show("u8 ff + 1", b + 1);
    int8_t sb = (int8_t)w[4];
    show("s8 ff + 1", sb + 1);
    show("bool 2", (_Bool)w[2]);
    show("bool 0", (_Bool)w[0]);
    show("bool 0x100", (_Bool)w[5]);
    show("!0x80000000", !w[11]);
    return (int8_t)w[3] + 200;
}
