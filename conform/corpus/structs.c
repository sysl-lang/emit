// Structs by value: passed, returned and copied, at sizes from one byte to well past what registers
// hold; nested structs, an array inside a struct, a struct inside an array, assignment of a whole
// struct, and the members of a returned struct read directly.

#include "conform.h"

struct one {
    uint8_t a;
};

struct pair {
    int16_t x;
    int16_t y;
};

struct mixed {
    uint8_t tag;
    int32_t value;
    uint16_t extra;
};

struct big {
    int32_t v[6];
    uint8_t name[5];
};

struct outer {
    struct pair p;
    struct mixed m;
    uint8_t last;
};

static volatile int seed = 3;

static struct one one_of(uint8_t a) {
    struct one r = {a};
    return r;
}

static struct pair swap(struct pair p) {
    struct pair r = {p.y, p.x};
    return r;
}

static struct mixed bump(struct mixed m, int by) {
    m.tag = (uint8_t)(m.tag + by);
    m.value += by * 1000;
    m.extra = (uint16_t)(m.extra * 2u);
    return m;
}

static struct big fill(int base) {
    struct big b;
    for (int i = 0; i < 6; i++)
        b.v[i] = (int32_t)base * (i + 1);
    for (int i = 0; i < 4; i++)
        b.name[i] = (uint8_t)('a' + base + i);
    b.name[4] = 0;
    return b;
}

static int32_t total(struct big b) {
    int32_t s = 0;
    for (int i = 0; i < 6; i++)
        s += b.v[i];
    b.v[0] = 0;
    return s;
}

static struct outer make_outer(struct pair p, struct mixed m, uint8_t last) {
    struct outer o;
    o.p = p;
    o.m = m;
    o.last = last;
    return o;
}

static void show_mixed(const char *label, struct mixed m) {
    put_str(label);
    putchar(' ');
    put_i32(m.tag);
    putchar(' ');
    put_i32(m.value);
    putchar(' ');
    put_i32(m.extra);
    put_nl();
}

int main(void) {
    show("one", one_of((uint8_t)(seed + 250)).a);
    struct pair p = {(int16_t)seed, -7};
    struct pair q = swap(p);
    show("swap x", q.x);
    show("swap y", q.y);
    show("swap twice", swap(swap(p)).x);

    struct mixed m = {1, 100000, 3};
    struct mixed n = bump(m, seed);
    show_mixed("bump", n);
    show_mixed("original", m);

    struct big b = fill(seed);
    struct big c = b;
    c.v[5] = -1;
    show("total b", total(b));
    show("total c", total(c));
    show("b after", b.v[0]);
    put_str((const char *)b.name);
    put_nl();

    struct outer o = make_outer(q, n, 9);
    struct outer o2;
    o2 = o;
    o.m.value = 0;
    show("outer", o2.p.x + o2.m.value + o2.last);
    show("outer copy kept", o.m.value);

    struct pair arr[4];
    for (int i = 0; i < 4; i++) {
        struct pair t = {(int16_t)i, (int16_t)(i * i)};
        arr[i] = swap(t);
    }
    int s = 0;
    for (int i = 0; i < 4; i++)
        s = s * 10 + arr[i].x + arr[i].y;
    show("array of pairs", s);
    show("fill direct", fill(1).v[5]);
    return (int)(total(b) & 0x7f);
}
