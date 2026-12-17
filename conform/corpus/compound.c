// Compound assignment and increments on narrow types, where C computes in `int` and stores back
// truncated: `+=`, `-=`, `*=`, `/=`, `%=`, `<<=`, `>>=`, `&=`, `|=`, `^=` on `uint8_t`, `int8_t` and
// `uint16_t`; prefix and postfix `++` and `--` on integers and pointers, and their values used.

#include "conform.h"

static volatile int seed = 3;

int main(void) {
    uint8_t u = 250;
    u += (uint8_t)seed * 3u;
    show("u8 +=", u);
    u -= 10;
    show("u8 -=", u);
    u *= 40;
    show("u8 *=", u);
    u /= 3;
    show("u8 /=", u);
    u %= 7;
    show("u8 %=", u);
    u = 0x81;
    u <<= 1;
    show("u8 <<=", u);
    u = 0x81;
    u >>= seed;
    show("u8 >>=", u);
    u &= 0xf0;
    show("u8 &=", u);
    u |= 0x0f;
    show("u8 |=", u);
    u ^= 0xff;
    show("u8 ^=", u);

    int8_t s = -100;
    s -= 20;
    show("s8 -=", s);
    s = (int8_t)(s - 20);
    show("s8 wraps", s);
    s = -128;
    s /= -2;
    show("s8 /=", s);
    s = -7;
    s %= 3;
    show("s8 %=", s);
    s = -128;
    s >>= 3;
    show("s8 >>=", s);

    uint16_t w = 65535;
    w++;
    show("u16 ++", w);
    w--;
    show("u16 --", w);
    w *= 3;
    show("u16 *=", w);

    int i = seed;
    int a = i++;
    int b = ++i;
    int c = i--;
    int d = --i;
    show("post/pre", a * 1000 + b * 100 + c * 10 + d);

    int16_t arr[5] = {10, 20, 30, 40, 50};
    int16_t *p = arr;
    int16_t x = *p++;
    int16_t y = *++p;
    int16_t z = (*p)++;
    int16_t q = ++*p;
    show("ptr ops", x + y * 10 + z * 100 + q);
    show("arr[2]", arr[2]);
    p = &arr[4];
    show("*p--", *p--);
    show("*--p", *--p);

    uint8_t wrap = 0;
    for (int k = 0; k < 300; k++)
        wrap++;
    show("u8 300 increments", wrap);
    return u + wrap;
}
