// needs: i64
// Stores through a union's members and reads through a wider one (C99 and later, §6.2.6.1p7): into a
// union inside a union, an array element by a variable index, a structure with padding, a bit-field,
// and through pointers to members kept, where only the bytes the program stored are printed.

#include "conform.h"

union byte_or_half {
    uint8_t c;
    uint16_t h;
};

union outer {
    union byte_or_half in;
    uint64_t l;
};

union elements {
    union byte_or_half in[3];
    uint64_t l;
};

union padded {
    struct {
        uint8_t a;
        uint32_t b;
    } s;
    uint64_t l;
};

union fields {
    unsigned int b : 5;
    uint64_t l;
};

union narrow {
    uint8_t c[8];
    uint64_t l;
};

static volatile int three = 3;

static void put_member(union byte_or_half *p, uint8_t v) {
    p->c = v;
}

static void line64(uint64_t v) {
    put_x32((uint32_t)(v >> 32));
    put_x32((uint32_t)v);
    put_nl();
}

int main(void) {
    union outer o, p, q;
    union elements e;
    union padded s;
    union fields f;
    union narrow n;
    union byte_or_half *kept;
    int i;

    o.in.c = 0x5a;
    line64(o.l & 0xff);

    p.l = 0x1122334455667788u;
    p.in.c = 0;
    line64(p.l);

    for (i = 0; i < three; i++)
        e.in[i].c = (uint8_t)(i + 1);
    line64(e.l & 0x00ff00ff00ffu);

    s.s.a = 7;
    s.s.b = 0x89abcdefu;
    line64(s.l & 0xffffffff000000ffu);

    f.b = 21;
    f.b++;
    line64(f.l & 31);

    kept = &q.in;
    put_member(kept, 0xc3);
    line64(q.l & 0xff);

    for (i = 0; i <= three * 2 + 1; i++)
        n.c[i] = (uint8_t)(0x10 + i);
    line64(n.l);

    return three;
}
