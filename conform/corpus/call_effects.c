// needs: c23
// Functions that promise what they do, and keep it: calls that may be shared, moved out of a loop or left
// out, beside the writes and the ways out that say when they may not. What is printed is the same whether
// the promises are used or not.

#include "conform.h"

static int32_t table[4] = {3, 5, 7, 11};
static int32_t made;

static void show(const char *name, int32_t v) {
    put_str(name);
    putchar(' ');
    put_i32(v);
    put_nl();
}

__attribute__((const, noinline)) static int32_t square(int32_t a) {
    return a * a;
}

__attribute__((pure, noinline)) static int32_t total(const int32_t *p, int32_t n) {
    int32_t s = 0;
    for (int32_t i = 0; i < n; i++)
        s += p[i];
    return s;
}

__attribute__((noinline)) static int32_t twice(int32_t a) [[unsequenced]] {
    return a + a;
}

// It writes, but only through what it is given.
__attribute__((noinline)) static int32_t halve(int32_t *p) [[unsequenced]] {
    *p /= 2;
    return *p;
}

// It remembers its last answer, which nobody can tell.
__attribute__((noinline)) static int32_t cached(int32_t a) [[reproducible]] {
    static int32_t last, answer;
    if (a != last) {
        last = a;
        answer = a * 3;
    }
    return answer;
}

__attribute__((nonnull(1), noinline)) static int32_t first(const int32_t *p, const int32_t *q) {
    return q ? *p + *q : *p;
}

__attribute__((returns_nonnull, noinline)) static int32_t *slot(int32_t i) {
    return &table[i & 3];
}

// It returns to nobody: each caller below goes another way.
[[noreturn]] static void stop(void) {
    for (;;)
        made++;
}

static int32_t picked(int32_t a) {
    if (a < 0)
        goto low;
    switch (a) {
    case 1:
        return 10;
    case 2:
        return a > 5 ? (stop(), 1) : 20;
    default:
        return a || (stop(), 0);
    }
    stop();
low:
    return -a;
}

int main(void) {
    int32_t sum = 0;
    for (int32_t i = 0; i < 5; i++)
        sum += square(7) + i;
    show("square", sum);

    int32_t before = total(table, 4);
    table[2] = 100;
    show("total", total(table, 4) - before);

    square(9);
    total(table, 2);
    show("twice", twice(21) + twice(21));

    int32_t h = 40;
    halve(&h);
    halve(&h);
    show("halve", h);

    show("cached", cached(5) + cached(5) + cached(6));
    show("first", first(&table[0], 0) + first(&table[0], &table[1]));
    *slot(5) = 9;
    show("slot", *slot(1) + (slot(2) != 0));
    show("picked", picked(1) + picked(2) + picked(3) + picked(-4));
    show("made", made);
    return 0;
}
