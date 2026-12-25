// Calls whose answer only their arguments settle, made again and again in loops, beside calls that look the
// same and may not be shared or moved: what they read is written between them, or they run only when something
// allows it (D2541, D2542, D2543, D2546). With them, choices between two values (D2545), and globals and wide
// constants used all through a loop (D2544).
#include "conform.h"

static int32_t table[16];
static uint32_t mixed[16];
static int32_t scale = 3;
static int32_t made;

__attribute__((noinline)) static int32_t distance(int32_t a, int32_t b) {
    if (a > b) return a - b;
    return b - a;
}

__attribute__((noinline)) static int32_t scaled(int32_t a) { return a * scale; }

__attribute__((noinline)) static int32_t quotient(int32_t a, int32_t b) { return a / b; }

__attribute__((noinline)) static int32_t counted(int32_t a) { made++; return a + 1; }

// Goes round for ever unless `n` is a multiple of three.
__attribute__((noinline)) static int32_t thirds(int32_t n) {
    int32_t k = 0;
    while (n != 0) { n -= 3; k++; if (n < 0) n += 6; }
    return k;
}

// Rows are tried against the rows before them, the inner loop a small fixed count.
static int32_t clashes(int32_t n) {
    int32_t found = 0;
    for (int32_t a = 0; a < n; a++)
        for (int32_t b = 0; b < n; b++)
            for (int32_t k = 0; k < 6; k++) {
                if (table[k] == distance(a, b)) { found++; break; }
                if (distance(a, k) == distance(b, k)) found += 2;
            }
    return found;
}

// The same call twice, with what it reads written between them.
static int32_t rescaled(int32_t n, int32_t a) {
    int32_t sum = 0;
    for (int32_t i = 0; i < n; i++) {
        sum += scaled(a);
        if (i % 3 == 0) scale++;
        sum += scaled(a);
    }
    return sum;
}

// The calls run only when they may: a divisor of zero, and a count that never comes to nothing.
static int32_t guarded(int32_t n, int32_t a, int32_t b) {
    int32_t sum = 0;
    for (int32_t i = 0; i < n; i++) {
        if (b != 0) sum += quotient(a, b);
        if (a % 3 == 0) sum += thirds(a);
        sum += i;
    }
    return sum;
}

static int32_t never(int32_t n, int32_t b) {
    int32_t sum = 0;
    for (int32_t i = 0; i < n; i++) sum += quotient(100, b) + thirds(b + 1);
    return sum;
}

static int32_t bounded(int32_t v, int32_t lo, int32_t hi) {
    int32_t r = v;
    if (r < lo) r = lo;
    if (r > hi) r = hi;
    return r;
}

// One side reads through a pointer that may be null, so it is no choice.
static int32_t through(const int32_t *p, int32_t other) {
    int32_t r;
    if (p) r = *p; else r = other;
    return r;
}

static void ordered(int32_t *v, int32_t n) {
    for (int32_t i = 0; i < n; i++)
        for (int32_t j = 0; j + 1 < n - i; j++) {
            int32_t a = v[j], b = v[j + 1];
            if (a > b) { int32_t t = a; a = b; b = t; }
            v[j] = a;
            v[j + 1] = b;
        }
}

// Wide constants and two globals at every step, and a call that does something in between.
static uint32_t stirred(int32_t n) {
    uint32_t h = 0x811C9DC5u;
    for (int32_t i = 0; i < n; i++) {
        h = (h ^ (uint32_t)table[i & 15]) * 0x01000193u;
        mixed[i & 15] += h ^ 0x9E3779B9u;
        if ((h & 7u) == 0u) h += (uint32_t)counted(i);
    }
    return h;
}

// Arms that do nothing but go on, some to one place with different values.
static int32_t arms(int32_t n) {
    int32_t state = 0, seen = 0;
    for (int32_t i = 0; i < n; i++) {
        switch (state) {
        case 0: state = 2; break;
        case 1: state = 0; break;
        case 2: if (i & 1) state = 1; else state = 3; break;
        case 3: continue;
        default: state = 0; break;
        }
        seen = seen * 3 + state;
        if (seen > 100000) { seen -= 100000; state = 4; }
    }
    return seen;
}

// Two ways back to one head, each with constants of its own (D2548).
static uint32_t halves(uint32_t n) {
    uint32_t h = 1;
    while (n != 0u) {
        if (n & 1u) {
            n--;
            mixed[n & 15u] ^= h * 0x01000193u;
            continue;
        }
        n >>= 1;
        h += mixed[n & 15u] ^ 0x9E3779B9u;
    }
    return h;
}

int main(void) {
    for (int32_t i = 0; i < 16; i++) table[i] = (i * 7 + 3) % 16 - 5;

    show("clashes0", clashes(0));
    show("clashes1", clashes(1));
    show("clashes9", clashes(9));
    show("rescaled0", rescaled(0, 5));
    show("rescaled", rescaled(10, 5));
    show("scale", scale);
    show("guarded", guarded(7, 12, 5));
    show("guarded0", guarded(7, 12, 0));
    show("guarded1", guarded(7, 13, 0));
    show("never", never(0, 0));
    show("below", bounded(-9, -4, 4));
    show("above", bounded(9, -4, 4));
    show("within", bounded(2, -4, 4));
    show("edge", bounded(4, -4, 4));
    show("through", through(&table[2], 77));
    show("null", through(0, 77));
    show_x("stirred", stirred(200));
    show("made", made);
    for (int32_t i = 0; i < 16; i++) show_x("mixed", mixed[i]);
    show_x("halves0", halves(0));
    show_x("halves", halves(0xB6D3u));
    ordered(table, 16);
    for (int32_t i = 0; i < 16; i++) show("ordered", table[i]);
    show("arms1", arms(1));
    show("arms", arms(50));
    return 0;
}
