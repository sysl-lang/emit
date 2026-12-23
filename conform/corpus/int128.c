// needs: i64 wide
// `__int128` and `unsigned __int128`: the extremes, carries across the 64-bit limb, products, division
// and remainder through the runtime's routines, shifts by 64 and more, conversions to and from narrower
// integers, mixed comparisons, bit-fields, a `switch` on values past 64 bits, static initializers, and
// calls with the argument in registers and on the stack.

#include "conform.h"

typedef __int128 s128;
typedef unsigned __int128 u128;

static void show128(const char *label, u128 v) {
    put_str(label);
    putchar(' ');
    put_x32((uint32_t)(v >> 96));
    put_x32((uint32_t)(v >> 64));
    put_x32((uint32_t)(v >> 32));
    put_x32((uint32_t)v);
    put_nl();
}

static s128 table[3] = { -1, (s128)1 << 100, ((s128)0x0123456789abcdef << 64) | 0xfedcba9876543210 };
static u128 most = (u128)-1;

struct w {
    s128 x : 100;
    u128 y : 28;
    unsigned char tag;
};

static s128 spill(s128 a, s128 b, s128 c, s128 d, s128 e, unsigned char f, s128 g) {
    return a - b + c - d + e * f - g;
}

static int which(s128 v) {
    switch (v) {
    case -1: return 1;
    case (s128)1 << 100: return 2;
    case ((s128)1 << 100) + 1: return 3;
    case 0: return 4;
    default: return 0;
    }
}

int main(void) {
    volatile s128 big = table[2];
    volatile s128 neg = -big;
    volatile u128 max = most;
    volatile int n = 67;

    show("size", (int32_t)sizeof(s128));
    show128("neg", (u128)neg);
    show128("add", (u128)(big + neg - 1));
    show128("carry", (u128)((max >> 64) + 1));
    show128("mul", (u128)big * (u128)neg);
    show128("div", (u128)(neg / 1000000007));
    show128("rem", (u128)(neg % 1000000007));
    show128("udiv", max / (u128)big);
    show128("urem", max % (u128)big);
    show128("shl", (u128)big << n);
    show128("sar", (u128)(neg >> n));
    show128("shr", max >> n);
    show128("shl 127", (u128)1 << (n + 60));
    show128("logic", ((u128)big & (max >> 5)) ^ ((u128)neg | 1));

    show("signed less", neg < big);
    show("unsigned less", (u128)neg < (u128)big);
    show("mixed less", neg < (u128)1);
    show("against u64", neg < (uint64_t)1);
    show("nonzero", table[1] ? 1 : 0);

    show_x64("to i64", (uint64_t)(int64_t)neg);
    show128("from i32", (u128)(s128)(int32_t)-n);
    show128("from u32", (u128)(uint32_t)-n);
    show128("from u8", (u128)(s128)(uint8_t)-n);

    show("which -1", which(table[0]));
    show("which 2^100", which(table[1]));
    show("which 2^100+1", which(table[1] + 1));
    show("which 2^100+2", which(table[1] + 2));
    show("which 0", which(big + neg));

    struct w s = { neg, 0x5A5A5A5, 0x3C };
    show128("bf x", (u128)s.x);
    s.y = max;
    show128("bf x kept", (u128)s.x);
    s.x = 0;
    show128("bf y kept", s.y);
    show("bf tag", s.tag);

    show128("spill", (u128)spill(big, neg, table[0], table[1], big, 3, neg));
    big++;
    show128("inc", (u128)big);
    big >>= 60;
    big *= -3;
    show128("compound", (u128)big);
    return 0;
}
