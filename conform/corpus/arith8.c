// 8-bit arithmetic, signed and unsigned: sums, differences and products that wrap as unsigned, the
// signed boundaries reached without overflow, division and remainder at every sign, and negation.

#include "conform.h"

static volatile uint8_t u8s[] = {0, 1, 2, 127, 128, 200, 254, 255};
static volatile int8_t s8s[] = {0, 1, -1, 7, -7, 127, -128, -127};

int main(void) {
    uint8_t acc = 0;
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            uint8_t a = u8s[i];
            uint8_t b = u8s[j];
            uint8_t sum = (uint8_t)(a + b);
            uint8_t dif = (uint8_t)(a - b);
            uint8_t pro = (uint8_t)((uint16_t)a * b);
            acc = (uint8_t)(acc * 31u + sum);
            acc = (uint8_t)(acc ^ dif);
            acc = (uint8_t)(acc + pro);
        }
    }
    show_x("u8 mix", acc);

    put_str("u8 255+1 ");
    put_x8((uint8_t)(u8s[7] + u8s[1]));
    put_nl();
    put_str("u8 0-1 ");
    put_x8((uint8_t)(u8s[0] - u8s[1]));
    put_nl();
    put_str("u8 255*255 ");
    put_x8((uint8_t)((uint16_t)u8s[7] * u8s[7]));
    put_nl();
    put_str("u8 200/7 ");
    put_x8((uint8_t)(u8s[5] / 7u));
    put_nl();
    put_str("u8 200%7 ");
    put_x8((uint8_t)(u8s[5] % 7u));
    put_nl();

    for (int i = 1; i < 8; i++) {
        int8_t a = s8s[i];
        for (int j = 1; j < 8; j++) {
            int8_t b = s8s[j];
            if (b == 0)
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

    int8_t lo = s8s[6];
    int8_t hi = s8s[5];
    show("s8 -min", -lo);
    show("s8 (s8)-min", (int8_t)(-lo));
    show("s8 max+min", (int8_t)(hi + lo));
    show("s8 (s8)(max+1)", (int8_t)(hi + 1));
    show("s8 neg -127", (int8_t)-s8s[7]);
    return acc & 0x7f;
}
