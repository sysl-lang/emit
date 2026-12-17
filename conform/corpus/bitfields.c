// Bit-fields: unsigned and signed fields of several widths packed together, a one-bit field, reading
// back what was written, wrapping when a value does not fit an unsigned field, the neighbours of a
// field left alone by a store to it, and a field's value promoted in arithmetic.

#include "conform.h"

struct packed {
    unsigned a : 3;
    unsigned b : 5;
    signed c : 4;
    unsigned flag : 1;
    unsigned wide : 15;
};

static volatile int seed = 5;

int main(void) {
    struct packed p = {0};
    p.a = 5;
    p.b = 31;
    p.c = -3;
    p.flag = 1;
    p.wide = 12345;
    show("a", p.a);
    show("b", p.b);
    show("c", p.c);
    show("flag", p.flag);
    show("wide", p.wide);

    p.a = (unsigned)seed + 4u;
    show("a wraps", p.a);
    show("b kept", p.b);
    p.c = seed + 2;
    show("c 7", p.c);
    p.c = -8;
    show("c -8", p.c);
    show("flag kept", p.flag);
    p.b++;
    show("b++ wraps", p.b);
    p.wide += 30000u;
    show("wide wraps", p.wide);

    int sum = 0;
    for (int i = 0; i < 20; i++) {
        p.a = (unsigned)i;
        p.c = i - 8;
        sum = (sum * 3 + p.a + p.c) & 0x3ff;
    }
    show("loop", sum);
    show("c*100", p.c * 100);
    return p.a + p.wide % 100u;
}
