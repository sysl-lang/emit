// needs: float double
// More values alive at once than a machine has registers, where control flow meets: loops that carry a hundred
// variables round, branches that give thirty a value each way, variables that trade places, switches whose
// every case changes many, and the same of floats and of both kinds together. Each is run beside a call, which
// takes most registers away from what lives across it.

#include "conform.h"

#define TEN(X, d) X(d##0) X(d##1) X(d##2) X(d##3) X(d##4) X(d##5) X(d##6) X(d##7) X(d##8) X(d##9)
#define N16(X) TEN(X, 1) X(20) X(21) X(22) X(23) X(24) X(25)
#define N17(X) N16(X) X(26)
#define N30(X) TEN(X, 1) TEN(X, 2) TEN(X, 3)
#define N100(X) TEN(X, 10) TEN(X, 11) TEN(X, 12) TEN(X, 13) TEN(X, 14) TEN(X, 15) TEN(X, 16) TEN(X, 17) TEN(X, 18) TEN(X, 19)

static uint32_t calls;

static void note(uint32_t v) {
    calls = calls * 31u + v;
}

#define GLOBAL(n) static uint32_t g##n;
N17(GLOBAL)

#define BUMP_GLOBAL(n) g##n += (uint32_t)i * n##u;
#define ADD_GLOBAL(n) sum = sum * 3u + g##n;

static uint32_t sixteen_globals(int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        N16(BUMP_GLOBAL)
    }
    note((uint32_t)n);
    N16(ADD_GLOBAL)
    return sum;
}

static uint32_t seventeen_globals(int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        N17(BUMP_GLOBAL)
    }
    note((uint32_t)n);
    N17(ADD_GLOBAL)
    return sum;
}

#define LOCAL(n) uint32_t v##n = seed + n##u;
#define BUMP(n) v##n += (uint32_t)i ^ n##u;
#define ADD(n) sum = sum * 3u + v##n;

static uint32_t sixteen(uint32_t seed, int n) {
    uint32_t sum = 0;
    N16(LOCAL)
    for (int i = 0; i < n; i++) {
        N16(BUMP)
    }
    note(seed);
    N16(ADD)
    return sum;
}

static uint32_t thirty_leaf(uint32_t seed, int n) {
    uint32_t sum = 0;
    N30(LOCAL)
    for (int i = 0; i < n; i++) {
        N30(BUMP)
    }
    N30(ADD)
    return sum;
}

static uint32_t hundred(uint32_t seed, int n) {
    uint32_t sum = 0;
    N100(LOCAL)
    for (int i = 0; i < n; i++) {
        N100(BUMP)
        if (i == 2)
            note(v105);
    }
    N100(ADD)
    return sum;
}

#define UNSET(n) uint32_t v##n;
#define ONE_WAY(n) v##n = seed * n##u;
#define OTHER_WAY(n) v##n = seed ^ n##u;

static uint32_t joined(uint32_t seed, int which) {
    uint32_t sum = 0;
    N30(UNSET)
    if (which) {
        N30(ONE_WAY)
    } else {
        N30(OTHER_WAY)
    }
    N30(ADD)
    return sum;
}

// Every variable takes the next one's value each time round, and the last the first's.
static uint32_t rotate(uint32_t seed, int n) {
    uint32_t sum = 0;
    N30(LOCAL)
    for (int i = 0; i < n; i++) {
        uint32_t t = v10;
        v10 = v11; v11 = v12; v12 = v13; v13 = v14; v14 = v15; v15 = v16; v16 = v17; v17 = v18; v18 = v19; v19 = v20;
        v20 = v21; v21 = v22; v22 = v23; v23 = v24; v24 = v25; v25 = v26; v26 = v27; v27 = v28; v28 = v29; v29 = v30;
        v30 = v31; v31 = v32; v32 = v33; v33 = v34; v34 = v35; v35 = v36; v36 = v37; v37 = v38; v38 = v39; v39 = t;
        if (i == 1)
            note(v20);
    }
    N30(ADD)
    return sum;
}

// Pairs that trade places, half of them only sometimes.
static uint32_t trade(uint32_t seed, int n) {
    uint32_t sum = 0;
    N30(LOCAL)
    for (int i = 0; i < n; i++) {
        uint32_t t;
#define TRADE(a, b) t = v##a; v##a = v##b; v##b = t;
        TRADE(10, 11) TRADE(12, 13) TRADE(14, 15) TRADE(16, 17) TRADE(18, 19) TRADE(20, 21) TRADE(22, 23)
        if (i & 1) {
            TRADE(24, 25) TRADE(26, 27) TRADE(28, 29) TRADE(30, 31) TRADE(32, 33) TRADE(34, 35) TRADE(36, 37)
            note(v24);
        }
        v38 += v39;
    }
    N30(ADD)
    return sum;
}

// Many variables a switch in a loop changes, each case its own few.
static uint32_t steps(uint32_t seed, const uint8_t *code, int n) {
    uint32_t sum = 0;
    N30(LOCAL)
    for (int i = 0; i < n; i++) {
        switch (code[i]) {
        case 0: v10 += v11; v12 ^= v13; break;
        case 1: v14 += v15; v16 ^= v17; v18 = v10; break;
        case 2: v19 -= v20; v21 *= 3u; /* and on */
        case 3: v22 += v23; v24 = v25; v25 = v26; v26 = v24; break;
        case 4: note(v27); v27++; break;
        case 5: continue;
        default: v28 = v29 = v30 = v31 = v32; v33 += (uint32_t)i; break;
        }
        v34 += v35 ^ v36;
        v37 = v38;
        v38 = v39 + v37;
    }
    N30(ADD)
    return sum;
}

#define OUTER(n) v##n = v##n * 5u + (uint32_t)i;
#define INNER(n) v##n ^= (uint32_t)(i * j) + n##u;

static uint32_t nested(uint32_t seed, int n) {
    uint32_t sum = 0;
    N30(LOCAL)
    for (int i = 0; i < n; i++) {
        TEN(OUTER, 1)
        for (int j = 0; j < i; j++) {
            TEN(INNER, 2)
            for (int k = 0; k < j; k++)
                v30 += v31 + (uint32_t)k;
        }
        TEN(OUTER, 3)
    }
    note(sum);
    N30(ADD)
    return sum;
}

#define FLOAT(n) double f##n = seed + n;
#define BUMP_FLOAT(n) f##n += i * 0.5;
#define ADD_FLOAT(n) sum = sum + f##n;

static double floats(double seed, int n) {
    double sum = 0;
    N30(FLOAT)
    double f40 = 1, f41 = 2, f42 = 3, f43 = 4, f44 = 5;
    for (int i = 0; i < n; i++) {
        double t = f40;
        N30(BUMP_FLOAT)
        f40 = f41; f41 = f42; f42 = f43; f43 = f44; f44 = t;
        if (i == 3)
            note((uint32_t)i);
    }
    N30(ADD_FLOAT)
    return sum + f40 * 2 + f41 * 4 + f42 * 8 + f43 * 16 + f44 * 32;
}

#define ADD_TO(n) total += f##n;

static double both(uint32_t seed, int n) {
    uint32_t sum = 0;
    double total = 0;
    N30(LOCAL)
    N30(FLOAT)
    for (int i = 0; i < n; i++) {
        N30(BUMP)
        N30(BUMP_FLOAT)
        if (v10 & 1)
            f10 += (double)(v11 & 255u);
    }
    note(seed);
    N30(ADD)
    N30(ADD_TO)
    return total * 4 + (double)(sum & 0xffffu);
}

int main(void) {
    static const uint8_t code[] = {0, 1, 2, 3, 4, 5, 6, 0, 2, 4, 6, 1, 3, 5, 200, 1, 1, 0};

    show_x("globals16", sixteen_globals(9));
    show_x("globals17", seventeen_globals(9));
    show_x("sixteen", sixteen(7u, 11));
    show_x("sixteen none", sixteen(7u, 0));
    show_x("thirty", thirty_leaf(3u, 12));
    show_x("hundred", hundred(5u, 13));
    show_x("hundred none", hundred(5u, 0));
    show_x("joined", joined(9u, 1));
    show_x("joined", joined(9u, 0));
    for (int n = 0; n < 4; n++)
        show_x("rotate", rotate(1u, n));
    show_x("rotate 31", rotate(1u, 31));
    for (int n = 0; n < 4; n++)
        show_x("trade", trade(2u, n));
    show_x("steps", steps(4u, code, (int)sizeof code));
    show_x("nested", nested(6u, 7));
    show("floats", (int32_t)(floats(1.5, 9) * 2));
    show("both", (int32_t)both(8u, 6));
    show_x("calls", calls);
    return 0;
}
