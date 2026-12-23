// needs: c23 i64
// C23's bit-precise integers of 63 and 64 bits: the extremes, arithmetic that wraps at 63 bits, an
// arithmetic shift, a mixed comparison the usual conversions make unsigned, conversions, bit-fields,
// and a call.

#include "conform.h"

typedef _BitInt(63) s63;
typedef unsigned _BitInt(63) u63;
typedef _BitInt(64) s64;
typedef unsigned _BitInt(64) u64b;

static s63 mid(s63 lo, s63 hi) {
    return lo + (hi - lo) / 2;
}

struct w {
    s63 x : 40;
    u64b y : 63;
};

int main(void) {
    volatile s63 lo = -4611686018427387903wb - 1;
    volatile s63 hi = (s63)(((u63)1 << 62) - 1);
    show_x64("s63 min", (uint64_t)lo);
    show_x64("s63 max", (uint64_t)hi);
    show_x64("s63 shr", (uint64_t)(lo >> 60));
    show("s63 lt", lo < hi);
    show("s63 mid", (int32_t)mid(-1000, 3000));
    show("s63 to int", (int32_t)(s63)-5);
    show_x64("s63 from u64", (uint64_t)(s63)0xFFFFFFFFFFFFFFFFull);

    volatile u63 z = 0;
    show_x64("u63 wraps", z - 1);
    show_x64("u63 mul wraps", (u63)0x4000000000000001 * 6);
    show_x64("u63 not", ~z);

    volatile s64 g = -9223372036854775807wb - 1;
    show_x64("s64 min", (uint64_t)g);
    show("s64 negative", g < 0);
    show_x64("s64 div", (uint64_t)(g / 3));

    volatile u64b h = 18446744073709551615uwb;
    show_x64("u64 max", h);
    show_x64("u64 wraps", h + 1);
    show_x64("u64 div", h / 3);
    show("mixed compare", (s63)-1 < (u64b)0);

    struct w s = { -1, 0 };
    s.y = h;
    show_x64("bf x", (uint64_t)s.x);
    show_x64("bf y", s.y);
    s.x = lo;
    show_x64("bf x wrapped", (uint64_t)s.x);
    return 0;
}
