// needs: i64 wide float double
// Conversions between `__int128` and `float` and `double` under `#pragma STDC FENV_ACCESS ON`: an integer
// rounds in the mode in force and raises inexact and overflow, a float truncates and raises invalid or
// inexact, never both. Each result and its flags are held against the ones computed here on integers, in
// each of the four modes, over the ends of the range, powers of two and their neighbours, ties of either
// format, and generated values; the program prints a few of them and how many differ.

#include <fenv.h>
#include "conform.h"

#pragma STDC FENV_ACCESS ON

typedef __int128 s128;
typedef unsigned __int128 u128;

static const int modes[4] = { FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO };

static uint64_t dbits(double d) {
    union { double d; uint64_t u; } x;
    x.d = d;
    return x.u;
}

static uint32_t fbits(float f) {
    union { float f; uint32_t u; } x;
    x.f = f;
    return x.u;
}

static double dfrom(uint64_t u) {
    union { double d; uint64_t u; } x;
    x.u = u;
    return x.d;
}

static float ffrom(uint32_t u) {
    union { float f; uint32_t u; } x;
    x.u = u;
    return x.f;
}

// The bits and the flags that the integer of magnitude `mag`, negative when `minus`, gives in mode `m` at
// a significand of `p` bits and a greatest exponent of `emax`.
static uint64_t want_bits;
static int want_flags;

static void round_to(u128 mag, int minus, int p, int emax, int m) {
    int width = p == 24 ? 32 : 64;
    uint64_t sign = minus ? (uint64_t)1 << (width - 1) : 0;
    want_bits = 0;
    want_flags = 0;
    if (mag == 0)
        return;
    int len = 0;
    while (len < 128 && (mag >> len) != 0)
        len++;
    int e = len - 1;
    uint64_t q;
    if (len <= p) {
        q = (uint64_t)mag << (p - len);
    } else {
        int drop = len - p;
        u128 rest = mag & (((u128)1 << drop) - 1), half = (u128)1 << (drop - 1);
        q = (uint64_t)(mag >> drop);
        if (rest != 0)
            want_flags = FE_INEXACT;
        if (m == 0 ? rest > half || (rest == half && (q & 1)) : m == 1 ? rest != 0 && !minus : m == 2 ? rest != 0 && minus : 0)
            q++;
        if (q >> p) {
            q >>= 1;
            e++;
        }
    }
    if (e > emax) {
        want_flags = FE_INEXACT | FE_OVERFLOW;
        want_bits = sign | (uint64_t)(2 * emax + 1) << (p - 1);
        return;
    }
    want_bits = sign | (uint64_t)(e + emax) << (p - 1) | (q & (((uint64_t)1 << (p - 1)) - 1));
}

static int differ_from[8];

static void check_round(u128 x) {
    volatile u128 u = x;
    volatile s128 s = (s128)x;
    int minus = (int)(x >> 127);
    u128 mag = minus ? 0 - x : x;
    for (int m = 0; m < 4; m++) {
        fesetround(modes[m]);
        feclearexcept(FE_ALL_EXCEPT);
        volatile double ds = (double)s;
        int fds = fetestexcept(FE_ALL_EXCEPT);
        feclearexcept(FE_ALL_EXCEPT);
        volatile double du = (double)u;
        int fdu = fetestexcept(FE_ALL_EXCEPT);
        feclearexcept(FE_ALL_EXCEPT);
        volatile float fs = (float)s;
        int ffs = fetestexcept(FE_ALL_EXCEPT);
        feclearexcept(FE_ALL_EXCEPT);
        volatile float fu = (float)u;
        int ffu = fetestexcept(FE_ALL_EXCEPT);
        fesetround(FE_TONEAREST);
        round_to(mag, minus, 53, 1023, m);
        differ_from[0] += dbits(ds) != want_bits || fds != want_flags;
        round_to(x, 0, 53, 1023, m);
        differ_from[1] += dbits(du) != want_bits || fdu != want_flags;
        round_to(mag, minus, 24, 127, m);
        differ_from[2] += fbits(fs) != want_bits || ffs != want_flags;
        round_to(x, 0, 24, 127, m);
        differ_from[3] += fbits(fu) != want_bits || ffu != want_flags;
    }
}

// The integer the float of bits `w` truncates to, and the flags: `want_flags` is invalid, and the integer
// nothing to go by, where the type does not hold it.
static u128 truncate(uint64_t w, int p, int emax, int is_signed) {
    int minus = (int)(w >> (p == 24 ? 31 : 63));
    int field = (int)(w >> (p - 1)) & (2 * emax + 1);
    uint64_t frac = w & (((uint64_t)1 << (p - 1)) - 1);
    int e = field - emax;
    want_flags = FE_INVALID;
    if (e > 127)
        return 0;
    if (e < 0) {
        want_flags = field == 0 && frac == 0 ? 0 : FE_INEXACT;
        return 0;
    }
    u128 mag = (u128)(frac | (uint64_t)1 << (p - 1));
    int lost = 0;
    if (e >= p - 1) {
        mag <<= e - (p - 1);
    } else {
        lost = (mag & (((u128)1 << (p - 1 - e)) - 1)) != 0;
        mag >>= p - 1 - e;
    }
    if (is_signed ? mag > ((u128)1 << 127) - !minus : minus)
        return 0;
    want_flags = lost ? FE_INEXACT : 0;
    return minus ? 0 - mag : mag;
}

static void check_truncate(uint64_t w, int narrow) {
    volatile double d = narrow ? 0.0 : dfrom(w);
    volatile float f = narrow ? ffrom((uint32_t)w) : 0.0f;
    int p = narrow ? 24 : 53, emax = narrow ? 127 : 1023, at = narrow ? 6 : 4;
    for (int m = 0; m < 4; m++) {
        fesetround(modes[m]);
        u128 want = truncate(w, p, emax, 1);
        int flags = want_flags;
        feclearexcept(FE_ALL_EXCEPT);
        volatile s128 s = narrow ? (s128)f : (s128)d;
        int raised = fetestexcept(FE_ALL_EXCEPT);
        differ_from[at] += raised != flags || (flags != FE_INVALID && (u128)s != want);
        want = truncate(w, p, emax, 0);
        flags = want_flags;
        feclearexcept(FE_ALL_EXCEPT);
        volatile u128 u = narrow ? (u128)f : (u128)d;
        raised = fetestexcept(FE_ALL_EXCEPT);
        differ_from[at + 1] += raised != flags || (flags != FE_INVALID && u != want);
    }
    fesetround(FE_TONEAREST);
}

static uint64_t seed = 0x2425;

static uint64_t next(void) {
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static void show_round(const char *label, s128 x) {
    volatile s128 v = x;
    for (int m = 0; m < 4; m++) {
        fesetround(modes[m]);
        feclearexcept(FE_ALL_EXCEPT);
        volatile double d = v;
        int flags = fetestexcept(FE_ALL_EXCEPT);
        fesetround(FE_TONEAREST);
        put_x32((uint32_t)flags);
        putchar(' ');
        show_x64(label, dbits(d));
    }
}

int main(void) {
    static const int places[] = { 0, 1, 23, 24, 25, 52, 53, 54, 55, 62, 63, 64, 65, 66, 100, 126, 127 };
    static const int exps[] = { -1022, -30, -1, 0, 1, 23, 51, 52, 53, 62, 63, 64, 65, 100, 126, 127, 128, 1023 };

    for (unsigned i = 0; i < sizeof places / sizeof places[0]; i++) {
        int k = places[i];
        u128 b = (u128)1 << k;
        for (int d = -3; d <= 3; d++) {
            check_round(b + (u128)(s128)d);
            check_round(0 - (b + (u128)(s128)d));
        }
        for (int p = 24; p <= 53; p += 29) {
            if (k <= p)
                continue;
            u128 unit = (u128)1 << (k - p + 1);
            for (int d = -1; d <= 1; d++) {
                check_round(b + unit / 2 + (u128)(s128)d);
                check_round(b + unit + unit / 2 + (u128)(s128)d);
                check_round(0 - (b + unit / 2 + (u128)(s128)d));
                check_round(0 - (b + unit + unit / 2 + (u128)(s128)d));
                check_round(b - 1 + b - unit / 2 + (u128)(s128)d);
            }
        }
    }
    check_round((u128)-1 >> 1);
    for (int i = 0; i < 100; i++) {
        u128 v = (u128)next() << 64 | next();
        check_round(v >> (next() % 128));
        check_round(0 - (v >> (next() % 128)));
    }
    for (unsigned i = 0; i < sizeof exps / sizeof exps[0]; i++) {
        for (int j = 0; j < 5; j++) {
            uint64_t frac = j == 0 ? 0 : j == 1 ? 1 : j == 2 ? ~(uint64_t)0 : next();
            for (int sign = 0; sign < 2; sign++) {
                check_truncate((uint64_t)sign << 63 | (uint64_t)(exps[i] + 1023) << 52 | frac >> 12, 0);
                if (exps[i] >= -126 && exps[i] <= 127)
                    check_truncate((uint64_t)sign << 31 | (uint64_t)(exps[i] + 127) << 23 | (frac & 0x7fffff), 1);
            }
        }
    }
    check_truncate(0, 0);
    check_truncate((uint64_t)1 << 63, 0);
    check_truncate(1, 0);
    check_truncate(0x7ff0000000000000, 0);
    check_truncate(0xfff0000000000000, 0);
    check_truncate(0x7ff8000000000000, 0);
    check_truncate(0, 1);
    check_truncate(0x80000001, 1);
    check_truncate(0x7f800000, 1);
    check_truncate(0xff800000, 1);
    check_truncate(0x7fc00000, 1);

    show_round("above", ((s128)1 << 100) + 1);
    show_round("below", -((s128)1 << 100) - 1);
    show_round("tie", ((s128)1 << 100) + ((s128)1 << 47));
    show_round("exact", (s128)0xfffffffffffff800 << 63);

    show("s128 to double", differ_from[0]);
    show("u128 to double", differ_from[1]);
    show("s128 to float", differ_from[2]);
    show("u128 to float", differ_from[3]);
    show("double to s128", differ_from[4]);
    show("double to u128", differ_from[5]);
    show("float to s128", differ_from[6]);
    show("float to u128", differ_from[7]);
    return 0;
}
