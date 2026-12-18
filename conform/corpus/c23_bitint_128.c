// needs: c23 i64 wide
// C23's bit-precise integers of 65 and 128 bits: the extremes, arithmetic that carries across the
// 64-bit limb, division and remainder through the runtime's routines, shifts by 64 and more, a mixed
// comparison the usual conversions make unsigned, conversions to and from narrower integers and
// `double`, a bit-field, a `switch` on a value past 64 bits, and calls.

#include "conform.h"

typedef _BitInt(65) s65;
typedef unsigned _BitInt(65) u65;
typedef _BitInt(128) s128;
typedef unsigned _BitInt(128) u128;

static void show128(const char *label, u128 v) {
    show_x64(label, (uint64_t)(v >> 64));
    show_x64(label, (uint64_t)v);
}

static s128 mid(s128 lo, s128 hi) {
    return lo + (hi - lo) / 2;
}

static u65 twice(u65 v) {
    return v * 2;
}

static int which(u128 v) {
    switch (v) {
    case 0x10000000000000000uwb: return 1;
    case 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFuwb: return 2;
    case 7: return 3;
    default: return 0;
    }
}

struct w {
    s128 x : 100;
    unsigned char tag;
};

int main(void) {
    volatile s65 lo65 = -18446744073709551615wb - 1;
    volatile s65 hi65 = 18446744073709551615wb;
    show_x64("s65 min hi", (uint64_t)(lo65 >> 64));
    show_x64("s65 min lo", (uint64_t)lo65);
    show_x64("s65 max lo", (uint64_t)hi65);
    show("s65 lt", lo65 < hi65);
    show_x64("s65 shr", (uint64_t)(lo65 >> 60));

    volatile u65 z = 0;
    show_x64("u65 wraps hi", (uint64_t)((z - 1) >> 64));
    show_x64("u65 twice", (uint64_t)twice(0x10000000000000001uwb));
    show_x64("u65 twice hi", (uint64_t)(twice(0x10000000000000001uwb) >> 64));

    volatile s128 a = 0x7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFwb;
    volatile s128 b = -0x10000000000000000wb;
    show128("s128 max", (u128)a);
    show128("s128 min", (u128)(-a - 1));
    show128("s128 b", (u128)b);
    show128("s128 a+b", (u128)(a + b));
    show128("s128 a/b", (u128)(a / b));
    show128("s128 a%b", (u128)(a % b));
    show128("s128 mid", (u128)mid(b, a / 2));
    show("s128 negative", b < 0);
    show("mixed compare", (s128)-1 < (u128)0);

    volatile u128 c = 0xFFFFFFFFFFFFFFFFuwb;
    show128("u128 c+1", c + 1);
    show128("u128 c*c", c * c);
    show128("u128 c*c/3", c * c / 3);
    show128("u128 shl 64", c << 64);
    show128("u128 shr 127", (c << 64) >> 127);
    show("u128 which", which(c + 1));
    show("u128 which max", which(-1));
    show("u128 which none", which(c));

    show("to int", (int32_t)(s128)-5);
    show_x64("from i64", (uint64_t)(u128)(s128)(int64_t)-2);
    show_x64("double hi", (uint64_t)((u128)(double)(c + 1) >> 64));
    show("from double", (int32_t)((s128)-1e30 / (s128)1e29));

    struct w s = { -1, 0x5A };
    show_x64("bf hi", (uint64_t)((u128)s.x >> 64));
    s.x = (s128)1 << 98;
    show_x64("bf set hi", (uint64_t)((u128)s.x >> 64));
    show("bf tag", s.tag);
    return 0;
}
