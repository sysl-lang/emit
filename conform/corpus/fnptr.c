// Function pointers: called directly, from a table, passed as callbacks, returned from a function,
// compared, held in a struct, and pointing at functions of different signatures.

#include "conform.h"

typedef int (*binop)(int, int);

static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
static int mul(int a, int b) { return a * b; }
static int maxi(int a, int b) { return a > b ? a : b; }

static binop table[] = {add, sub, mul, maxi};
static volatile int pick = 2;

static int fold(const int *v, int n, binop f, int start) {
    int acc = start;
    for (int i = 0; i < n; i++)
        acc = f(acc, v[i]);
    return acc;
}

static binop choose(int k) {
    return table[k & 3];
}

struct op {
    char name;
    binop f;
};

static const struct op ops[] = {{'+', add}, {'-', sub}, {'*', mul}, {'m', maxi}};

static void visit(int n, void (*each)(int)) {
    for (int i = 0; i < n; i++)
        each(i);
}

static int seen;

static void count(int i) {
    seen = seen * 3 + i;
}

static uint32_t wide(uint32_t a, uint8_t b, int16_t c) {
    return a * 3u + b + (uint32_t)(int32_t)c;
}

int main(void) {
    int v[] = {3, -1, 4, 1, -5, 9};
    for (int k = 0; k < 4; k++) {
        putchar(ops[k].name);
        putchar(' ');
        put_i32(fold(v, 6, ops[k].f, 1));
        put_nl();
    }
    show("choose", choose(pick)(6, 7));
    show("table", table[pick + 1](6, 7));
    show("same", choose(pick) == mul);
    show("differ", choose(pick) == add);
    visit(5, count);
    show("visit", seen);
    uint32_t (*w)(uint32_t, uint8_t, int16_t) = wide;
    show_x("wide", w(0x10000000u, 200, -3));
    binop local = pick > 1 ? sub : add;
    show("local", local(10, 3));
    return fold(v, 6, add, 0);
}
