// GNU's ranges: `case lo ... hi:` in a `switch`, and `[lo ... hi] = value` in the initializer of an array
// with static and with automatic storage. No value here has an effect, which clang cannot repeat over
// an automatic range. Valid in every edition of C, as an extension.

#include "conform.h"

// -- case ranges ------------------------------------------------------------------------------------

static int digit(int c) {
    switch (c) {
    case '0' ... '9': return c - '0';
    case 'a' ... 'f': return c - 'a' + 10;
    case 'A' ... 'F': return c - 'A' + 10;
    default: return -1;
    }
}

static int bucket(uint32_t v) {
    switch (v) {
    case 0: return 1;
    case 1 ... 99999: return 2;
    case 0x80000000u ... 0xffffffffu: return 3;
    case 100000 ... 0x7ffffffeu: return 4;
    default: return 5;
    }
}

static int wide(int64_t v) {
    switch (v) {
    case -5000000000LL ... -1: return 1;
    case 5000000000LL ... 6000000000LL: return 2;
    case 3 ... 2: return 9;
    case 7: return 3;
    default: return 0;
    }
}

// -- designator ranges ------------------------------------------------------------------------------

struct cell {
    int x;
    unsigned tag : 5;
    char name[4];
};

static int filled[64] = {[0 ... 63] = 3, [10 ... 19] = 4, [15] = 5};
static struct cell grid[3][4] = {[0 ... 2][1 ... 2] = {7, 9, "ab"}, [1][2].x = 8};
static const char *words[5] = {[0 ... 4] = "no", [2] = "yes"};
static int *where[3] = {[0 ... 2] = &filled[15]};
static uint8_t table[256] = {['0' ... '9'] = 1, ['a' ... 'z'] = 2, ['A' ... 'Z'] = 2};

static void say(const char *name, uint32_t v) {
    put_str(name);
    putchar(' ');
    put_u32(v);
    put_nl();
}

static uint32_t sum_cells(struct cell g[3][4]) {
    uint32_t s = 0;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            s = s * 31 + (uint32_t)g[i][j].x + g[i][j].tag * 3 + (uint32_t)g[i][j].name[1];
    return s;
}

static uint32_t sum_ints(const int *p, int n) {
    uint32_t s = 0;
    for (int i = 0; i < n; i++)
        s = s * 7 + (uint32_t)p[i];
    return s;
}

int main(void) {
    const char *hex = "09afAF g";
    uint32_t h = 0;
    for (int i = 0; hex[i]; i++)
        h = h * 17 + (uint32_t)(digit(hex[i]) + 1);
    say("digits", h);
    say("buckets", (uint32_t)(bucket(0) * 100000 + bucket(1) * 10000 + bucket(99999) * 1000 +
                               bucket(100000) * 100 + bucket(0x80000000u) * 10 + bucket(0x7fffffffu)));
    say("wide", (uint32_t)(wide(-5000000001LL) * 100000 + wide(-5000000000LL) * 10000 +
                            wide(5500000000LL) * 1000 + wide(2) * 100 + wide(7) * 10 + wide(3)));

    say("filled", sum_ints(filled, 64));
    say("grid", sum_cells(grid));
    for (int i = 0; i < 5; i++)
        put_str(words[i]);
    put_nl();
    say("where", (uint32_t)(*where[0] + *where[2]));
    uint32_t classes = 0;
    for (int i = 0; i < 256; i++)
        classes += table[i];
    say("table", classes);

    int n = filled[0];
    int autos[50] = {[0 ... 49] = n, [5 ... 9] = n + 1, [7] = 2};
    struct cell local[3][4] = {[0 ... 2][1 ... 2] = {n, 9, "ab"}, [1][2].x = 8};
    int big[1000] = {[1 ... 998] = n * 2};
    volatile int v[8] = {[2 ... 5] = n};
    int *made = (int[6]){[1 ... 4] = n};

    say("autos", sum_ints(autos, 50));
    say("local", sum_cells(local));
    say("big", sum_ints(big, 1000));
    say("volatile", (uint32_t)(v[0] + v[2] * 10 + v[5] * 100 + v[7] * 1000));
    say("literal", sum_ints(made, 6));
    return 0;
}
