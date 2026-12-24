// `restrict` on parameters (C99 and later, §6.7.3.1) in functions that keep its rule: arrays read and
// written through different parameters, the two halves of one array, one array read through two
// parameters, a parameter moved along its array and one given another pointer, and calls made in between.

#include "conform.h"

struct scale {
    int16_t by;
    int16_t plus;
};

static int calls;

static void touch(int32_t *p) {
    calls++;
    *p += 1;
}

static void add(int n, int32_t *restrict to, const int16_t *restrict a, const int16_t *restrict b) {
    for (int i = 0; i < n; i++)
        to[i] = (int32_t)a[i] * 2 + b[i];
}

static void sum(int n, int32_t *restrict total, const int16_t *v) {
    *total = 0;
    for (int i = 0; i < n; i++)
        *total += v[i];
}

static void scaled(int n, int32_t *restrict to, const int32_t *from, const struct scale *s) {
    for (int i = 0; i < n; i++)
        to[i] = from[i] * s->by + s->plus;
}

static void copy(int n, int16_t *restrict p, const int16_t *restrict q) {
    while (n-- > 0)
        *p++ = *q++;
}

static int32_t across(int32_t *restrict p, int32_t *q) {
    int32_t first = *p;

    *p = first + 10;
    touch(q);
    return *p * 100 + *q;
}

static int32_t replaced(int32_t *restrict p, int32_t *q) {
    *p = 1;
    p = q;
    *q = 7;
    return *p;
}

static int32_t only_read(const int32_t *restrict p, const int32_t *restrict q) {
    return *p + *q;
}

static int32_t read_then_written(int32_t *restrict p, int32_t *restrict q, int n) {
    int32_t seen = 0;

    for (int i = 0; i < n; i++) {
        seen += *p;
        *q = seen;
        *p = i;
    }
    return seen;
}

int main(void) {
    int16_t v[8] = {1, -2, 3, -4, 5, -6, 7, -8};
    int32_t r[8], t = 99, x = 5, y = 20;
    struct scale s = {3, -1};
    int i;

    add(8, r, v, v);
    for (i = 0; i < 8; i++)
        show("add", r[i]);

    sum(8, &t, v);
    show("sum", t);
    sum(3, &t, v + 4);
    show("sum", t);

    scaled(4, r, r + 4, &s);
    for (i = 0; i < 4; i++)
        show("scaled", r[i]);

    copy(4, v, v + 4);
    copy(3, v + 5, v);
    for (i = 0; i < 8; i++)
        show("copy", v[i]);

    show("across", across(&x, &y));
    show("x", x);
    show("y", y);
    show("replaced", replaced(&x, &y));
    show("x", x);
    show("only_read", only_read(&y, &y));
    show("read_then_written", read_then_written(&x, &y, 4));
    show("x", x);
    show("y", y);
    return calls;
}
