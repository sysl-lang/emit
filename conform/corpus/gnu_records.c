// The small GNU C features about types of size 0 and conversions between pointers: structs with no
// members, arrays of size 0, casts to a struct or union, `void *` to and from a function pointer,
// arithmetic on `void *`, and `x ?: y`.

#include "conform.h"
#include <stddef.h>

struct nothing {};
union none {};
struct bits_only { int32_t : 3; };

struct parted {
    int32_t a : 3;
    int32_t z[0];
    int32_t b : 5;
};

struct parted_by_struct {
    int32_t a : 3;
    struct nothing n;
    int32_t b : 5;
};

struct holder {
    int8_t c;
    struct nothing n[3];
    int32_t z[0];
    int8_t d;
};

struct tail {
    int32_t count;
    int32_t items[0];
};

struct pair {
    int32_t x, y;
};

union any {
    int8_t c;
    int32_t i;
    struct pair p;
    double d;
    int32_t raw[4];
};

static int32_t calls;

static int32_t next(int32_t v) {
    calls++;
    return v;
}

static int32_t twice(int32_t v) {
    return v * 2;
}

static int32_t thrice(int32_t v) {
    return v * 3;
}

static struct nothing give(struct nothing n, int32_t v) {
    calls += v;
    return n;
}

static int32_t around(int32_t a, struct nothing n, int32_t b, struct bits_only o, int32_t c) {
    (void)n;
    (void)o;
    return a * 100 + b * 10 + c;
}

static uint8_t bytes[8] = {10, 11, 12, 13, 14, 15, 16, 17};
static void *third = (void *)bytes + 3;
static void *table[2] = {twice, &thrice};
static int32_t none[0];

static void *lookup(int32_t k) {
    return table[k];
}

static int32_t apply(int32_t (*f)(int32_t), int32_t v) {
    return f(v);
}

static int32_t first_int(union any u) {
    return u.i;
}

static void sizes(void) {
    show("nothing", (int32_t)(sizeof(struct nothing) + sizeof(union none) + sizeof(struct nothing[7]) + sizeof none));
    show("bits_only", (int32_t)sizeof(struct bits_only));
    show("parted", (int32_t)sizeof(struct parted));
    show("parted_by_struct", (int32_t)sizeof(struct parted_by_struct));
    show("holder", (int32_t)sizeof(struct holder));
    show("holder.n", (int32_t)offsetof(struct holder, n));
    show("holder.z", (int32_t)offsetof(struct holder, z));
    show("holder.d", (int32_t)offsetof(struct holder, d));
    show("void", (int32_t)(sizeof(void) + sizeof twice));
}

static void empties(void) {
    struct nothing a[4], b = {};
    struct bits_only o = {};
    struct holder h = {1, {}, {}, 2}, k = h;
    struct nothing *p = a;
    a[next(1)] = b;
    p += next(3);
    b = give(*p, 5);
    show("same place", p == a && &a[2] == &a[0]);
    show("around", around(1, b, 2, o, 3));
    show("copied", k.c * 10 + k.d);
    show("calls", calls);
}

static void fields(void) {
    union {
        struct parted p;
        uint8_t b[8];
    } u = {.b = {0}};
    union {
        struct parted_by_struct p;
        uint8_t b[4];
    } v = {.b = {0}};
    u.p.b = -1;
    v.p.b = -1;
    show("after an array", u.b[0] * 1000 + u.b[4]);
    show("after a struct", v.b[0] * 1000 + v.b[1]);
}

static void flexible(void) {
    union {
        struct tail t;
        int32_t room[5];
    } u;
    int32_t sum = 0;
    u.t.count = 4;
    for (int32_t i = 0; i < u.t.count; i++)
        u.t.items[i] = i * i;
    for (int32_t *q = u.t.items; q < u.t.items + u.t.count; q++)
        sum += *q;
    show("tail", sum);
}

static void casts(void) {
    struct pair p = {3, 4}, q = (struct pair)p;
    union any a = (union any)p, i = (union any)next(9), d = (union any)1.5;
    show("own type", ((struct pair)q).y);
    show("pair", a.p.x * 10 + a.p.y);
    show("evaluated once", i.i);
    show("argument", first_int((union any)77));
    show("double", (int32_t)(d.d * 2));
}

static void pointers(void) {
    int32_t (*f)(int32_t) = lookup(1);
    void *p = bytes;
    show("called", f(5) + apply(lookup(0), 100));
    show("equal", table[1] == f && f != table[0]);
    p += 2;
    p++;
    show("moved", *(uint8_t *)p + *(uint8_t *)(p - 1) + *(uint8_t *)&p[2]);
    show("apart", (int32_t)(p - (void *)bytes) + (p == third));
}

static void omitted(void) {
    int32_t zero = 0, *null = 0, *at = &zero;
    calls = 0;
    show("kept", next(6) ?: next(7));
    show("other", next(0) ?: next(8));
    show("evaluated", calls);
    show("chained", zero ?: zero ?: 3);
    show("pointer", (null ?: at) == at);
    show("floating", (int32_t)((0.0 ?: 2.5) * 2));
}

int main(void) {
    sizes();
    empties();
    fields();
    flexible();
    casts();
    pointers();
    omitted();
    return 0;
}
