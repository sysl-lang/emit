// Volatile bit-fields: one alone in its container, one beside an ordinary member it must leave alone,
// fields sharing a container, a zero-width separator, a union, `volatile` from the object and through a
// pointer, compound assignment and `++`; and stores to plain fields that straddle bytes nobody wrote.

#include "conform.h"

struct beside {
    volatile int32_t f : 24;
    char c;
};

struct shared {
    volatile uint32_t a : 3;
    volatile uint32_t b : 17;
    volatile int32_t c : 12;
};

struct parted {
    volatile uint32_t a : 5;
    char : 0;
    volatile uint32_t b : 20;
    unsigned char z;
};

union both {
    volatile uint32_t f : 24;
    unsigned char bytes[4];
};

struct plain {
    uint32_t a : 4, b : 8, c : 4;
};

struct beside g = {-5, 7};
static volatile int seed = 5;

static uint32_t through(volatile struct plain *p) {
    p->b += 3;
    p->a++;
    return p->b;
}

static int32_t fresh(uint32_t k) {
    struct plain x;
    x.a = k;
    x.c = k + 1;
    x.b = 200;
    return (int32_t)x.a * 100 + (int32_t)x.c;
}

int main(void) {
    show("f", g.f);
    show("c", g.c);
    g.f = (int32_t)seed * 100000;
    show("f 500000", g.f);
    show("c kept", g.c);
    g.c = 9;
    g.f++;
    g.f -= 2;
    show("f 499999", g.f);
    show("c 9", g.c);

    struct shared s = {5, 70000, -1000};
    s.b++;
    show("a", s.a);
    show("b", (int32_t)s.b);
    show("c", s.c);
    s.a = seed + 4;
    show("a wraps", s.a);
    s.c--;
    show("c--", s.c);
    show("b kept", (int32_t)s.b);

    struct parted p = {31, 0, 200};
    p.b = 0xabcdeu;
    p.a++;
    show("parted a", p.a);
    show_x("parted b", p.b);
    show("parted z", p.z);

    union both u = {0x123456};
    u.bytes[1] = 0xff;
    show_x("union", u.f);
    u.f = 0x654321;
    show("byte 2", u.bytes[2]);

    struct plain q = {15, 250, 6};
    show("through", (int32_t)through(&q));
    show("q.a", q.a);
    show("q.c", q.c);
    show("fresh", fresh((uint32_t)seed));

    int sum = 0;
    for (int i = 0; i < 10; i++) {
        s.a = (uint32_t)i;
        s.c = i - 5;
        sum = (sum * 3 + (int)s.a + (int)s.c) & 0x3ff;
    }
    show("loop", sum);
    return (int)(s.b % 100u);
}
