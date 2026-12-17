// 16-bit arithmetic, signed and unsigned: wrapping sums, differences and products (taken through
// `uint32_t`, so a 32-bit `int` never sees a signed overflow), division and remainder at every sign, and
// the signed boundaries.

#include "conform.h"

static volatile uint16_t u16s[] = {0, 1, 2, 255, 256, 32767, 32768, 40000, 65534, 65535};
static volatile int16_t s16s[] = {1, -1, 3, -3, 1000, -1000, 32767, -32768, -32767};

int main(void) {
    uint16_t acc = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            uint16_t a = u16s[i];
            uint16_t b = u16s[j];
            acc = (uint16_t)(acc * 31u + (uint16_t)(a + b));
            acc ^= (uint16_t)(a - b);
            acc = (uint16_t)(acc + (uint16_t)((uint32_t)a * b));
            if (b != 0)
                acc = (uint16_t)(acc + a / b + a % b);
        }
    }
    show_x("u16 mix", acc);
    put_str("u16 65535+1 ");
    put_x16((uint16_t)(u16s[9] + u16s[1]));
    put_nl();
    put_str("u16 0-1 ");
    put_x16((uint16_t)(u16s[0] - u16s[1]));
    put_nl();
    put_str("u16 65535*65535 ");
    put_x16((uint16_t)((uint32_t)u16s[9] * u16s[9]));
    put_nl();
    put_str("u16 40000/256 ");
    put_x16((uint16_t)(u16s[7] / u16s[4]));
    put_nl();
    put_str("u16 65535%255 ");
    put_x16((uint16_t)(u16s[9] % u16s[3]));
    put_nl();

    for (int i = 0; i < 9; i++) {
        for (int j = 0; j < 9; j++) {
            int16_t a = s16s[i];
            int16_t b = s16s[j];
            int32_t q = (int32_t)a / b;
            int32_t r = (int32_t)a % b;
            put_i32(a);
            putchar('/');
            put_i32(b);
            putchar('=');
            put_i32(q);
            putchar(' ');
            put_i32(r);
            put_nl();
        }
    }

    int16_t mx = s16s[6];
    int16_t mn = s16s[7];
    show("s16 max+min", (int16_t)(mx + mn));
    show("s16 (s16)(max+1)", (int16_t)((int32_t)mx + 1));
    show("s16 (s16)(min-1)", (int16_t)((int32_t)mn - 1));
    show("s16 -min", -(int32_t)mn);
    show("s16 (s16)-min", (int16_t)(-(int32_t)mn));
    show("s16 1000*-1000", (int32_t)s16s[4] * s16s[5]);
    return (int)(acc % 200u);
}
