// needs: c23 i64 float double
// The freestanding headers of C23: `<stdbit.h>`'s families over each standard unsigned type, run and
// folded at compile time; `<stdckdint.h>`'s checked arithmetic, mixed signedness and each kind of
// overflow; the width macros; `<float.h>`'s additions and its signaling NaNs; `ATOMIC_VAR_INIT` gone.

#include "conform.h"
#include <float.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdbit.h>
#include <stdckdint.h>
#include <stddef.h>

#ifdef ATOMIC_VAR_INIT
#error "ATOMIC_VAR_INIT is removed"
#endif

#define EACH(f, x) show_x64(#f, (uint64_t)f(x))

#define RUN_TYPE(T, a)                                                          \
    do {                                                                        \
        volatile T x = (a);                                                     \
        EACH(stdc_leading_zeros, (T)x);                                         \
        EACH(stdc_leading_ones, (T)x);                                          \
        EACH(stdc_trailing_zeros, (T)x);                                        \
        EACH(stdc_trailing_ones, (T)x);                                         \
        EACH(stdc_first_leading_zero, (T)x);                                    \
        EACH(stdc_first_leading_one, (T)x);                                     \
        EACH(stdc_first_trailing_zero, (T)x);                                   \
        EACH(stdc_first_trailing_one, (T)x);                                    \
        EACH(stdc_bit_width, (T)x);                                             \
        EACH(stdc_bit_floor, (T)x);                                             \
        EACH(stdc_bit_ceil, (T)x);                                              \
    } while (0)

static const unsigned folded[] = {
    stdc_count_zeros((unsigned char)0x5a), stdc_count_ones((unsigned short)0xf00f), stdc_count_ones(~0u),
    stdc_count_zeros(1ul), stdc_count_ones(0ull), stdc_has_single_bit(64u), stdc_has_single_bit(65u),
    stdc_has_single_bit((unsigned char)0), stdc_leading_zeros(1u), stdc_bit_width(~0ull),
};

static void bits(void) {
    RUN_TYPE(unsigned char, 0);
    RUN_TYPE(unsigned char, 1);
    RUN_TYPE(unsigned char, 129);
    RUN_TYPE(unsigned char, UCHAR_MAX);
    RUN_TYPE(unsigned short, 0x0100);
    RUN_TYPE(unsigned short, USHRT_MAX);
    RUN_TYPE(unsigned int, 0);
    RUN_TYPE(unsigned int, 0x00012340u);
    RUN_TYPE(unsigned int, 0x80000001u);
    RUN_TYPE(unsigned long, 0x4000ul);
    RUN_TYPE(unsigned long long, 0x7fffffffffffffffull);
    RUN_TYPE(unsigned long long, ULLONG_MAX);
    for (int i = 0; i < (int)(sizeof folded / sizeof folded[0]); i++)
        show("folded", (int32_t)folded[i]);
}

#define COUNT_TYPE(T, a)                                                        \
    do {                                                                        \
        volatile T x = (a);                                                     \
        show("zeros", (int32_t)stdc_count_zeros((T)x));                         \
        show("ones", (int32_t)stdc_count_ones((T)x));                           \
        show("single", stdc_has_single_bit((T)x));                              \
    } while (0)

static void counts(void) {
    COUNT_TYPE(unsigned char, 0);
    COUNT_TYPE(unsigned char, 129);
    COUNT_TYPE(unsigned char, UCHAR_MAX);
    COUNT_TYPE(unsigned short, 0x0100);
    COUNT_TYPE(unsigned short, USHRT_MAX);
    COUNT_TYPE(unsigned int, 0x00012340u);
    COUNT_TYPE(unsigned int, 0x80000000u);
    COUNT_TYPE(unsigned long, 0x4000ul);
    COUNT_TYPE(unsigned long long, 0x7fffffffffffffffull);
    COUNT_TYPE(unsigned long long, ULLONG_MAX);
}

#define CKD(R, op, a, b)                                                        \
    do {                                                                        \
        R r;                                                                    \
        bool o = ckd_##op(&r, (a), (b));                                        \
        show_x64(#R " " #op, (uint64_t)r);                                      \
        show("over", o);                                                        \
    } while (0)

static void checked(void) {
    volatile int i = INT_MAX, m = -1;
    volatile unsigned u = UINT_MAX;
    volatile long long ll = LLONG_MIN;
    volatile unsigned long long ull = ULLONG_MAX;
    volatile short s = 300;
    volatile signed char sc = -128;
    volatile unsigned char uc = 200;

    CKD(int, add, i, 1);
    CKD(int, add, i, m);
    CKD(unsigned, add, m, 0);
    CKD(long long, add, i, u);
    CKD(unsigned char, add, uc, uc);
    CKD(signed char, sub, sc, 1);
    CKD(unsigned, sub, 1u, 2u);
    CKD(int, sub, ll, ll);
    CKD(unsigned long long, sub, 0, ll);
    CKD(long long, sub, 0, ll);
    CKD(short, mul, s, s);
    CKD(int, mul, s, s);
    CKD(long long, mul, ll, m);
    CKD(unsigned long long, mul, ull, ull);
    CKD(long long, mul, ull, m);
    CKD(unsigned long long, mul, m, m);
    CKD(int, mul, u, m);
}

static void widths(void) {
    show("int8", INT8_WIDTH + UINT8_WIDTH);
    show("least", INT_LEAST16_WIDTH + UINT_LEAST32_WIDTH + INT_LEAST64_WIDTH);
    show("fast", INT_FAST8_WIDTH + INT_FAST16_WIDTH + UINT_FAST32_WIDTH + UINT_FAST64_WIDTH);
    show("ptr", INTPTR_WIDTH + UINTPTR_WIDTH + INTMAX_WIDTH + UINTMAX_WIDTH);
    show("other", PTRDIFF_WIDTH + SIZE_WIDTH + SIG_ATOMIC_WIDTH + WCHAR_WIDTH + WINT_WIDTH);
    show("limits", CHAR_WIDTH + SHRT_WIDTH + INT_WIDTH + LONG_WIDTH + LLONG_WIDTH + BOOL_WIDTH);
}

static float fs = FLT_SNAN, fn = -FLT_SNAN;
static double ds = DBL_SNAN;

static void floats(void) {
    show("norm", FLT_NORM_MAX == FLT_MAX && DBL_NORM_MAX == DBL_MAX);
    show("iec", FLT_IS_IEC_60559 + DBL_IS_IEC_60559 + LDBL_IS_IEC_60559);
    volatile float inf = INFINITY, nan = NAN;
    show("inf", inf > FLT_MAX);
    show("nan", nan != nan);
    union { float f; uint32_t u; } a = { fs }, b = { fn };
    union { double f; uint64_t u; } c = { ds };
    show_x("snan", a.u);
    show_x("-snan", b.u);
    show_x64("dsnan", c.u);
}

static void atomics(void) {
    atomic_char8_t c = 3;
    show("char8", atomic_load(&c) + ATOMIC_CHAR8_T_LOCK_FREE);
}

int main(void) {
    bits();
    counts();
    checked();
    widths();
    floats();
    atomics();
    return 0;
}
