// Locations a loop reads and writes at one address, which an optimiser may hold in a register round it:
// what memory holds after every way out of the loop, what a loop that stores nothing leaves alone, and what
// else in the loop may look at the location or change it.

#include "conform.h"

struct stats {
    int32_t count;
    int32_t total;
    int16_t low;
    int16_t high;
};

static int32_t seen;
static int32_t *watched;
static const int32_t fixed = 77;
static int32_t bins[4];

static void sum(int32_t *restrict out, const int16_t *a, int n) {
    for (int i = 0; i < n; i++)
        *out += a[i];
}

// The two may be one object.
static void sum_any(int32_t *out, const int32_t *a, int n) {
    for (int i = 0; i < n; i++)
        *out += a[i];
}

static void gather(struct stats *restrict s, const int16_t *a, int n) {
    for (int i = 0; i < n; i++) {
        s->count++;
        s->total += a[i];
        if (a[i] < s->low)
            s->low = a[i];
        if (a[i] > s->high)
            s->high = a[i];
    }
}

// Writes only where a value is above `floor`, so memory it may not write may be given where none is.
static void last_above(int32_t *restrict out, const int16_t *a, int n, int floor) {
    for (int i = 0; i < n; i++)
        if (a[i] > floor)
            *out = a[i];
}

// Reads and writes only where a value is above `floor`, so no memory at all may be given where none is.
static void sum_above(int32_t *restrict out, const int16_t *a, int n, int floor) {
    for (int i = 0; i < n; i++)
        if (a[i] > floor)
            *out += a[i];
}

static int find(int32_t *restrict steps, const int16_t *a, int n, int x) {
    *steps = 0;
    for (int i = 0; i < n; i++) {
        *steps += 1;
        if (a[i] == x)
            return i;
        if (a[i] < 0)
            break;
    }
    return -1;
}

static void look(void) {
    seen = seen * 10 + *watched;
}

static void watched_loop(int32_t *p, int n) {
    watched = p;
    for (int i = 0; i < n; i++) {
        *p += 1;
        look();
    }
}

static void histogram(const int16_t *a, int n) {
    for (int i = 0; i < n; i++)
        bins[(uint16_t)a[i] % 4u]++;
}

// One byte of the location is written by itself.
static void low_byte(uint16_t *p, int n) {
    uint8_t *b = (uint8_t *)p;

    for (int i = 0; i < n; i++) {
        *p = (uint16_t)(*p + 257u);
        b[0] = 1;
        b[1] = 1;
    }
}

static void table(int32_t *restrict out, int rows, int cols) {
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            if (c > r)
                goto next;
            *out += r * c;
        }
        *out += 100;
    next:;
    }
}

static void nested(int32_t *restrict all, int32_t *restrict row, int rows, int cols) {
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            if (c > r)
                break;
            if (r == 3)
                return;
            row[r] += c + 1;
            *all += row[r];
        }
    }
}

static void kinds(int32_t *restrict out, const int16_t *a, int n) {
    for (int i = 0; i < n; i++)
        switch (a[i]) {
        case 1:
            *out = 10;
            break;
        case 2:
            *out += 5;
            /* fall through */
        case 3:
            *out *= 2;
            continue;
        default:
            break;
        }
}

int main(void) {
    static const int16_t a[6] = { 3, 9, -2, 7, 1, 2 };
    int32_t v[5] = { 1, 2, 3, 4, 5 };
    int32_t x = 100, steps = 55, row[4] = { 0, 0, 0, 0 };
    struct stats s = { 0, 0, 32767, -32768 };
    uint16_t w = 0;

    sum(&x, a, 6);
    show("sum", x);
    sum(&x, a, 0);
    show("none", x);
    sum((int32_t *)&fixed, a, 0);
    show("fixed", fixed);
    sum_any(&v[2], v, 5);
    show("within", v[2]);
    gather(&s, a, 6);
    show("count", s.count);
    show("total", s.total);
    show("low", s.low);
    show("high", s.high);
    last_above((int32_t *)&fixed, a, 6, 9);
    show("fixed", fixed);
    last_above(&x, a, 6, 5);
    show("last", x);
    sum_above(0, a, 6, 9);
    sum_above(&x, a, 6, 2);
    show("above", x);
    show("found", find(&steps, a, 6, 9));
    show("steps", steps);
    show("found", find(&steps, a, 6, 1));
    show("steps", steps);
    show("found", find(&steps, a, 2, 1));
    show("steps", steps);
    x = 0;
    watched_loop(&x, 4);
    show("seen", seen);
    histogram(a, 6);
    for (int i = 0; i < 4; i++)
        show("bin", bins[i]);
    low_byte(&w, 3);
    show("bytes", w);
    x = 0;
    table(&x, 4, 3);
    show("table", x);
    x = 0;
    nested(&x, row, 5, 5);
    show("nested", x);
    show("row", row[2]);
    x = 1;
    kinds(&x, a, 6);
    show("kinds", x);
    return 0;
}
