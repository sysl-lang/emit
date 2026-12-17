// 32-bit arithmetic, signed and unsigned: wrapping sums, differences and products, division and
// remainder at every sign with the boundaries, and the signed minimum reached without overflow.

#include "conform.h"

static volatile uint32_t u32s[] = {0, 1, 2, 65535, 65536, 0x7fffffffu, 0x80000000u, 0xdeadbeefu, 0xfffffffeu, 0xffffffffu};
static volatile int32_t s32s[] = {1, -1, 7, -7, 65536, -65536, 2147483647, -2147483647 - 1, -2147483647};

int main(void) {
    uint32_t acc = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            uint32_t a = u32s[i];
            uint32_t b = u32s[j];
            acc = acc * 31u + (a + b);
            acc ^= a - b;
            acc += a * b;
            if (b != 0)
                acc += a / b + a % b;
        }
    }
    show_x("u32 mix", acc);
    show_x("u32 max+1", u32s[9] + u32s[1]);
    show_x("u32 0-1", u32s[0] - u32s[1]);
    show_x("u32 max*max", u32s[9] * u32s[9]);
    show_x("u32 deadbeef*65537", u32s[7] * (u32s[4] + 1u));
    show_x("u32 deadbeef/65535", u32s[7] / u32s[3]);
    show_x("u32 deadbeef%65535", u32s[7] % u32s[3]);
    show_x("u32 max/2", u32s[9] / u32s[2]);
    show_x("u32 80000000/fffffffe", u32s[6] / u32s[8]);

    for (int i = 0; i < 9; i++) {
        for (int j = 0; j < 9; j++) {
            int32_t a = s32s[i];
            int32_t b = s32s[j];
            if (a == -2147483647 - 1 && b == -1)
                continue;
            put_i32(a);
            putchar('/');
            put_i32(b);
            putchar('=');
            put_i32(a / b);
            putchar(' ');
            put_i32(a % b);
            put_nl();
        }
    }
    int32_t mx = s32s[6];
    int32_t mn = s32s[7];
    show("s32 max+min", mx + mn);
    show("s32 min+1", mn + 1);
    show("s32 max-1", mx - 1);
    show("s32 65536*-7", s32s[4] * s32s[3]);
    show("s32 -(-max)", -s32s[8]);
    show_x("s32 (u32)min", (uint32_t)mn);
    show("s32 (s32)0xdeadbeef", (int32_t)u32s[7]);
    return (int)(acc >> 25);
}
