// needs: i64
// Reads of bytes the program did not write beside bytes it did (C99 and later, §6.2.6.1p6 and p7,
// §6.3.2.1p2): through pointers that lead into a union, a structure's padding copied byte by byte, a
// structure held in a union, bit-fields written one at a time, and a union whose declaration a `switch`
// jumps past. Only the bytes the program stored are printed; the others may read as anything.

#include "conform.h"

union narrow {
    uint8_t c;
    uint16_t h;
};

union outer {
    union narrow in;
    uint64_t l;
};

struct padded {
    uint8_t a;
    uint32_t b;
};

union held {
    struct padded s;
    uint64_t l;
    uint8_t bytes[8];
};

struct fields {
    unsigned int a : 3;
    unsigned int b : 9;
    unsigned int c : 11;
};

static volatile int three = 3;

static void set(union narrow *p, uint8_t v) {
    p->c = v;
}

static void copy(void *to, const void *from, int n) {
    uint8_t *t = to;
    const uint8_t *f = from;

    while (n-- > 0)
        *t++ = *f++;
}

static uint32_t low(const union outer *p) {
    return (uint32_t)(p->l & 0xff);
}

static int jumped(int k) {
    switch (k) {
        union outer u;
    case 3:
        set(&u.in, (uint8_t)(k + 0x40));
        return (int)(u.l & 0xff);
    default:
        return 0;
    }
}

int main(void) {
    union outer o, each[4];
    struct padded p, q;
    union held h, g;
    struct fields f;
    uint64_t whole = 0, sum = 0;
    int i;

    set(&o.in, 0x5a);
    put_x32(low(&o));
    put_nl();

    for (i = 0; i <= three; i++)
        set(&each[i].in, (uint8_t)(0x11 * (i + 1)));
    for (i = 0; i <= three; i++)
        sum += each[i].l & 0xff;
    put_x32((uint32_t)sum);
    put_nl();

    p.a = 7;
    p.b = 0x89abcdefu;
    copy(&whole, &p, (int)sizeof p);
    copy(&q, &whole, (int)sizeof q);
    put_x8(q.a);
    put_x32(q.b);
    put_nl();

    h.s = p;
    g = h;
    put_x32((uint32_t)(g.l >> 32));
    put_x8((uint8_t)g.l);
    put_x8(g.bytes[7]);
    put_nl();

    // One read gives one value, whatever the bytes past `c` read as, and storing it keeps it.
    whole = o.l;
    g.l = whole;
    if (g.l == whole)
        put_str("same");
    put_nl();

    f.b = 300;
    f.c = 1025;
    f.a = 5;
    f.b++;
    put_u32(f.a);
    putchar(' ');
    put_u32(f.b);
    putchar(' ');
    put_u32(f.c);
    put_nl();

    put_x8((uint8_t)jumped(three));
    put_nl();

    return three;
}
