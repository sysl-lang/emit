// needs: c23
// C23's bit-precise integers of 1, 7 and 8 bits: arithmetic that wraps or overflows at the type's own
// width (no promotion), a mixed operand that makes the sum an `int`, comparisons, conversions both
// ways, bit-fields, an array, and calls that pass and return them.

#include "conform.h"

typedef unsigned _BitInt(1) u1;
typedef _BitInt(7) s7;
typedef unsigned _BitInt(7) u7;
typedef _BitInt(8) s8;
typedef unsigned _BitInt(8) ub8;

static s7 twice7(s7 x) {
    return x + x;
}

static u7 add7(u7 a, u7 b) {
    return a + b;
}

static u1 flip(u1 b) {
    return ~b;
}

struct bits {
    u1 on : 1;
    s7 small : 5;
    ub8 byte;
};

static s7 table[4] = { -64, -1, 0, 63 };

int main(void) {
    volatile u1 one = 1;
    show("u1 one", one);
    show("u1 wrap", one + one);
    show("u1 flip", flip(one));
    show("u1 flip zero", flip(0));
    show("u1 size", (int)sizeof(u1));

    volatile u7 a = 100, b = 50;
    show("u7 add wraps", add7(a, b));
    show("u7 sub wraps", b - a);
    show("u7 mul wraps", a * b);
    show("u7 div", a / (u7)7);
    show("u7 shr", a >> 2);
    show("u7 shl wraps", a << 1);
    show("u7 not", ~a);
    show("u7 plus int", a + 100);

    volatile s7 c = -50, d = 20;
    show("s7 add", c + d);
    show("s7 twice", twice7(-32));
    show("s7 div", c / d);
    show("s7 rem", c % d);
    show("s7 shr", c >> 3);
    show("s7 lt", c < d);
    show("s7 to u7", (u7)c);
    show("int to s7", (s7)(int)200);
    show("s7 min", (s7)-64);

    volatile s8 e = -128;
    show("s8 min", e);
    show("s8 negated as int", -(int)e);
    show("s8 max", (s8)127);
    show("s8 size", (int)sizeof(s8));

    volatile ub8 f = 255;
    show("ub8 wraps", f + (ub8)1);
    show("ub8 plus int", f + 1);

    struct bits s = { 1, -16, 200 };
    show("bf on", s.on);
    show("bf small", s.small);
    show("bf byte", s.byte);
    s.small = 15;
    show("bf max", s.small);
    s.small = s.small + 1;
    show("bf wrapped", s.small);
    show("table", (int)table[0] + table[1] + table[2] + table[3]);
    return 0;
}
