// needs: labels
// Automatic objects whose blocks do not meet, and may share the stack, beside those that do: arms, loops left
// by `break` and `continue`, jumps into and out of blocks, computed jumps, compound literals, statement
// expressions, structs passed and returned, recursion, and calls the compiler may inline. Every array is
// written and read by other functions, so none is only registers.

#include "conform.h"

struct six {
    int32_t v[6];
};

__attribute__((noinline)) static void fill(int32_t *a, int32_t n, int32_t seed) {
    for (int32_t i = 0; i < n; i++)
        a[i] = seed + i;
}

__attribute__((noinline)) static int32_t sum(const int32_t *a, int32_t n) {
    int32_t s = 0;
    for (int32_t i = 0; i < n; i++)
        s = s * 3 + a[i];
    return s;
}

__attribute__((noinline)) static struct six made(int32_t seed) {
    struct six r;
    fill(r.v, 6, seed);
    return r;
}

__attribute__((noinline)) static int32_t total(struct six s) {
    return sum(s.v, 6);
}

// Blocks one after the other, inside one whose object lives through them all.
static int32_t blocks(int32_t n) {
    int32_t all[4];
    int32_t r = 0;
    fill(all, 4, n);
    {
        int32_t a[8];
        fill(a, 8, n);
        r += sum(a, 8);
    }
    {
        int32_t b[5];
        fill(b, 5, n + 1);
        {
            int32_t c[7];
            fill(c, 7, n + 2);
            r += sum(c, 7) + sum(b, 5);
        }
        r += sum(b, 5);
    }
    return r + sum(all, 4);
}

static int32_t arms(int32_t n) {
    int32_t r = 0;
    if (n & 1) {
        int32_t a[6];
        fill(a, 6, n);
        r = sum(a, 6);
    } else {
        int32_t b[9];
        fill(b, 9, n);
        r = sum(b, 9);
    }
    switch (n % 3) {
    case 0: {
        int32_t c[4];
        fill(c, 4, n);
        r += sum(c, 4);
        break;
    }
    case 1: {
        int32_t d[5];
        fill(d, 5, n);
        r += sum(d, 5);
    }
        /* falls through */
    default: {
        int32_t e[6];
        fill(e, 6, n);
        r += sum(e, 6);
    }
    }
    return r;
}

// Each way round a loop and out of it; `keep` holds what an earlier trip wrote.
static int32_t loops(int32_t n) {
    int32_t keep[4];
    int32_t r = 0;
    fill(keep, 4, 1);
    for (int32_t i = 0; i < n; i++) {
        int32_t a[5];
        fill(a, 5, i);
        if (i % 3 == 1)
            continue;
        {
            int32_t b[6];
            fill(b, 6, i + r % 7);
            if (i == 7)
                break;
            r += sum(b, 6) + sum(a, 5);
        }
        keep[i % 4] += sum(a, 5);
    }
    return r + sum(keep, 4);
}

// A jump into a block past the declaration of its array, which is there all the same, a jump back out of it,
// and one to the block's own head.
static int32_t jumps(int32_t n) {
    int32_t r = 0, trips = 0;
    if (n > 2)
        goto inside;
again: {
    int32_t before[4];
    fill(before, 4, trips);
    r += sum(before, 4);
}
    {
        int32_t a[6];
        r++;
    inside:
        fill(a, 6, n + trips);
        r += sum(a, 6);
        if (++trips < 4)
            goto again;
        if (trips < 6)
            goto inside;
    }
    return r;
}

static int32_t computed(int32_t n) {
    static const void *const to[] = {&&one, &&two, &&done};
    int32_t r = 0, at = 0;
    goto *to[n % 3];
one: {
    int32_t a[5];
    fill(a, 5, n);
    r += sum(a, 5);
    at++;
    goto *to[at < 3 ? 1 : 2];
}
two: {
    int32_t b[6];
    fill(b, 6, n + at);
    r += sum(b, 6);
    at++;
    goto *to[at < 5 ? 0 : 2];
}
done:
    return r + at;
}

// A compound literal lives as long as the block round it, and a statement expression's value is read after
// the block it came from is left.
static int32_t literals(int32_t n) {
    int32_t r = 0;
    for (int32_t i = 0; i < 3; i++) {
        int32_t *p = (int32_t[4]){n, i, n + i, 1};
        int32_t *q = (int32_t[4]){i, n, 2, n};
        r += sum(p, 4) * 2 + sum(q, 4);
        fill(q, 4, i);
        r += sum(p, 4) - sum(q, 4);
    }
    struct six s = ({
        struct six t = made(n);
        t.v[2] += r;
        t;
    });
    r += total(s) + ({
        int32_t u[5];
        fill(u, 5, r & 255);
        u[3];
    });
    return r;
}

static int32_t structs(int32_t n) {
    int32_t r = 0;
    {
        struct six a = made(n);
        r += total(a);
    }
    {
        struct six b = made(n + 1), c = b;
        c.v[5] = 0;
        r += total(b) - total(c) + total(made(r & 63));
    }
    return r;
}

// Small enough to be inlined, many times over.
static int32_t part(int32_t n) {
    int32_t a[7];
    fill(a, 7, n);
    return sum(a, 7);
}

static int32_t inlined(int32_t n) {
    int32_t r = part(n) + part(n + 1);
    for (int32_t i = 0; i < 3; i++)
        r += part(r & 31) - part(i);
    return r;
}

static int32_t deep(int32_t n) {
    int32_t r;
    {
        int32_t a[6];
        fill(a, 6, n);
        r = n > 0 ? deep(n - 1) : 0;
        r += sum(a, 6);
    }
    {
        int32_t b[6];
        fill(b, 6, r & 15);
        r += n > 0 ? deep(n - 2 > 0 ? n - 2 : 0) : 1;
        r += sum(b, 6);
    }
    return r & 0xffffff;
}

int main(void) {
    for (int32_t n = 0; n < 5; n++) {
        show("blocks", blocks(n));
        show("arms", arms(n));
        show("loops", loops(n * 3));
        show("jumps", jumps(n));
        show("computed", computed(n));
        show("literals", literals(n));
        show("structs", structs(n));
        show("inlined", inlined(n));
        show("deep", deep(n));
    }
    return 0;
}
