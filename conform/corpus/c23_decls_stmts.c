// needs: c23 varargs
// C23's declarations and statements: a label before a declaration and at the end of a block, `{}` for a
// variable-length array, a definition's unnamed parameters, `f(...)` read through a one-argument
// `va_start`, and the qualifiers an array type takes from its elements.

#include <stdarg.h>
#include "conform.h"

// -- labels -------------------------------------------------------------------------------------------

static int labels(int x) {
    int r = 0;
    switch (x) {
    case 0:
        int y = 10;
        r += y;
        break;
    case 1:
        int z = 20;
        r += z;
    mid:
        int w = r + 1;
        r = w;
        if (r < 30)
            goto mid;
        break;
    default:
        r = 7;
    case 2:
    }
    { goto out; r = 99; out: }
    return r;
}

// -- variable-length arrays ---------------------------------------------------------------------------

struct pair {
    char c;
    uint32_t v;
};

static void dirty(int n) {
    char c[n];
    for (int i = 0; i < n; i++)
        c[i] = 9;
    put_x8((uint8_t)c[n - 1]);
}

static void zeros(int n, int m) {
    int one[n] = {};
    int two[n][m] = {};
    struct pair pairs[m] = {};
    uint32_t sum = 0;

    for (int i = 0; i < n; i++) {
        sum += one[i] != 0;
        for (int j = 0; j < m; j++)
            sum += two[i][j] != 0;
    }
    for (int j = 0; j < m; j++)
        sum += pairs[j].c != 0 || pairs[j].v != 0;
    put_x32(sum);
}

// -- unnamed parameters -------------------------------------------------------------------------------

struct triple {
    uint32_t a, b, c;
};

static uint32_t first(int, uint32_t b, uint32_t c) { return b * 16 + c; }
static uint32_t middle(uint32_t a, struct triple, uint32_t c) { return a * 16 + c; }
static uint32_t last(uint32_t a, uint32_t b, int) { return a * 16 + b; }
static uint32_t none(int, struct triple) { return 8; }

// -- f(...) -------------------------------------------------------------------------------------------

static void print_all(...) {
    va_list ap;
    va_start(ap);
    put_x32((uint32_t)va_arg(ap, int));
    put_x32((uint32_t)va_arg(ap, int));
    put_str(va_arg(ap, const char *));
    struct triple t = va_arg(ap, struct triple);
    put_x32(t.a + t.b * 16 + t.c * 256);
    va_end(ap);
}

// -- array qualifiers ---------------------------------------------------------------------------------

typedef int three[3];
static const three fixed = {1, 2, 3};

static int peek(const int (*p)[3]) { return (*p)[2]; }

int main(void) {
    for (int i = 0; i < 4; i++)
        put_x32((uint32_t)labels(i));
    put_nl();

    dirty(64);
    zeros(1, 1);
    dirty(64);
    zeros(5, 3);
    put_nl();

    struct triple t = {1, 2, 3};
    put_x32(first(1, 2, 3));
    put_x32(middle(4, t, 5));
    put_x32(last(6, 7, 8));
    put_x32(none(1, t));
    put_nl();

    void (*through)(...) = print_all;
    through(11, 'a', "str", t);
    put_nl();

    three loose = {4, 5, 6};
    const int (*p)[3] = &loose;
    typeof_unqual(fixed) copy = {7, 8, 9};
    copy[0] = fixed[0];
    put_x32((uint32_t)(peek(p) * 16 + peek(&fixed) + (p != &fixed) + copy[0]));
    put_x8(_Generic(&fixed, const int (*)[3]: 1, int (*)[3]: 2));
    put_x8(_Generic(&copy, const int (*)[3]: 1, int (*)[3]: 2));
    put_nl();
    return 0;
}
