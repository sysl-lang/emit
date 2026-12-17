/* EMIT's portable builtins: IEEE 754 binary32 and binary64 in software, by compiler-rt's names and
 * signatures and the C convention (D998, D1411). Every operation rounds to nearest, ties to even, and
 * keeps no floating-point environment; a NaN result is the format's canonical quiet NaN. The code uses
 * integers alone, no float operation and no 64-bit division, so it compiles for a target with neither.
 * One generic implementation over a format's parameters serves both formats; each value travels as the
 * bits of its format in an unsigned 64-bit integer. */

#if __SIZEOF_INT__ == 4
typedef unsigned int u32;
typedef int i32;
#else
typedef unsigned long u32;
typedef long i32;
#endif

typedef unsigned long long u64;
typedef long long i64;

/* A format: its width, its fraction bits, its exponent bias and its all-ones exponent. */
struct fmt {
    int bits;
    int mant;
    int bias;
    int emax;
};

static const struct fmt F32 = {32, 23, 127, 255};
static const struct fmt F64 = {64, 52, 1023, 2047};

static u64 sign_of(u64 x, const struct fmt *f) { return x & ((u64)1 << (f->bits - 1)); }
static u64 abs_of(u64 x, const struct fmt *f) { return x & ~((u64)1 << (f->bits - 1)); }
static u64 frac_of(u64 x, const struct fmt *f) { return x & (((u64)1 << f->mant) - 1); }
static int exp_of(u64 x, const struct fmt *f) { return (int)((x >> f->mant) & (u64)f->emax); }
static u64 inf_bits(const struct fmt *f) { return (u64)f->emax << f->mant; }
static u64 qnan_bits(const struct fmt *f) { return inf_bits(f) | ((u64)1 << (f->mant - 1)); }
static int is_nan(u64 x, const struct fmt *f) { return abs_of(x, f) > inf_bits(f); }
static int is_inf(u64 x, const struct fmt *f) { return abs_of(x, f) == inf_bits(f); }
static int is_zero(u64 x, const struct fmt *f) { return abs_of(x, f) == 0; }

/* `x` shifted right by `n`, any bit shifted out kept as the lowest (the sticky bit). */
static u64 shr_sticky(u64 x, int n) {
    if (n <= 0)
        return x;
    if (n >= 64)
        return x != 0;
    return (x >> n) | ((x & (((u64)1 << n) - 1)) != 0);
}

/* A finite nonzero `x` as its biased exponent `*e` and its significand, the implicit bit at `mant`; a
 * subnormal is normalised, its exponent going to zero and below. */
static u64 unpack(u64 x, const struct fmt *f, int *e) {
    u64 sig = frac_of(x, f);
    int ex = exp_of(x, f);

    if (ex == 0) {
        ex = 1;
        while (sig < ((u64)1 << f->mant)) {
            sig <<= 1;
            ex--;
        }
    } else {
        sig |= (u64)1 << f->mant;
    }

    *e = ex;
    return sig;
}

/* The value `sig` * 2^(e - bias - mant - 3), `sig` with its leading bit at `mant + 3` and a sticky bit
 * at 0, rounded to nearest, ties to even, with sign `sign`: infinity past the largest finite, a
 * subnormal or zero below the smallest normal. */
static u64 round_pack(u64 sign, int e, u64 sig, const struct fmt *f) {
    u64 low;

    if (e >= f->emax)
        return sign | inf_bits(f);

    if (e < 1) {
        sig = shr_sticky(sig, 1 - e);
        e = 1;
    }

    low = sig & 7;
    sig >>= 3;

    if (low > 4 || (low == 4 && (sig & 1)))
        sig++;

    /* The implicit bit adds one to the exponent field: a subnormal has none, and a carry out of the
     * significand is the next exponent, infinity past the largest. */
    return sign | ((((u64)(e - 1)) << f->mant) + sig);
}

static u64 fp_add(u64 a, u64 b, const struct fmt *f) {
    u64 sa = sign_of(a, f);
    u64 sb = sign_of(b, f);
    u64 ma;
    u64 mb;
    u64 m;
    int ea;
    int eb;
    int d;

    if (is_nan(a, f) || is_nan(b, f))
        return qnan_bits(f);

    if (is_inf(a, f)) {
        if (is_inf(b, f) && sa != sb)
            return qnan_bits(f);
        return a;
    }

    if (is_inf(b, f))
        return b;

    if (is_zero(a, f) && is_zero(b, f))
        return sa & sb;

    if (is_zero(a, f))
        return b;

    if (is_zero(b, f))
        return a;

    ma = unpack(a, f, &ea) << 3;
    mb = unpack(b, f, &eb) << 3;

    if (ea < eb || (ea == eb && ma < mb)) {
        u64 t = ma;
        int te = ea;
        u64 ts = sa;

        ma = mb;
        mb = t;
        ea = eb;
        eb = te;
        sa = sb;
        sb = ts;
    }

    d = ea - eb;
    mb = shr_sticky(mb, d);

    if (sa == sb) {
        m = ma + mb;

        if (m >= ((u64)1 << (f->mant + 4))) {
            m = shr_sticky(m, 1);
            ea++;
        }
    } else {
        m = ma - mb;

        if (m == 0)
            return 0;

        while (m < ((u64)1 << (f->mant + 3))) {
            m <<= 1;
            ea--;
        }
    }

    return round_pack(sa, ea, m, f);
}

/* The 128-bit product of `a` and `b`, as `*hi` and the low half answered. */
static u64 mul_wide(u64 a, u64 b, u64 *hi) {
    u64 mask = 0xffffffffULL;
    u64 a0 = a & mask;
    u64 a1 = a >> 32;
    u64 b0 = b & mask;
    u64 b1 = b >> 32;
    u64 p00 = a0 * b0;
    u64 p01 = a0 * b1;
    u64 p10 = a1 * b0;
    u64 p11 = a1 * b1;
    u64 mid = (p00 >> 32) + (p01 & mask) + (p10 & mask);

    *hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
    return (p00 & mask) | (mid << 32);
}

static u64 fp_mul(u64 a, u64 b, const struct fmt *f) {
    u64 sign = sign_of(a, f) ^ sign_of(b, f);
    u64 ma;
    u64 mb;
    u64 hi;
    u64 lo;
    u64 sig;
    int ea;
    int eb;
    int sh;

    if (is_nan(a, f) || is_nan(b, f))
        return qnan_bits(f);

    if (is_inf(a, f) || is_inf(b, f)) {
        if (is_zero(a, f) || is_zero(b, f))
            return qnan_bits(f);
        return sign | inf_bits(f);
    }

    if (is_zero(a, f) || is_zero(b, f))
        return sign;

    ma = unpack(a, f, &ea);
    mb = unpack(b, f, &eb);
    lo = mul_wide(ma, mb, &hi);

    /* The product lies in [2^(2 mant), 2^(2 mant + 2)): shifted right by mant - 3, its leading bit is
     * at mant + 3 or mant + 4. */
    sh = f->mant - 3;
    sig = (hi << (64 - sh)) | (lo >> sh) | ((lo & (((u64)1 << sh) - 1)) != 0);

    if (sig >= ((u64)1 << (f->mant + 4))) {
        sig = shr_sticky(sig, 1);
        ea++;
    }

    return round_pack(sign, ea + eb - f->bias, sig, f);
}

static u64 fp_div(u64 a, u64 b, const struct fmt *f) {
    u64 sign = sign_of(a, f) ^ sign_of(b, f);
    u64 ma;
    u64 mb;
    u64 q = 0;
    int ea;
    int eb;
    int i;

    if (is_nan(a, f) || is_nan(b, f))
        return qnan_bits(f);

    if (is_inf(a, f)) {
        if (is_inf(b, f))
            return qnan_bits(f);
        return sign | inf_bits(f);
    }

    if (is_inf(b, f))
        return sign;

    if (is_zero(b, f)) {
        if (is_zero(a, f))
            return qnan_bits(f);
        return sign | inf_bits(f);
    }

    if (is_zero(a, f))
        return sign;

    ma = unpack(a, f, &ea);
    mb = unpack(b, f, &eb);

    if (ma < mb) {
        ma <<= 1;
        ea--;
    }

    /* One quotient bit a step, the first the integer bit, then mant + 3 fraction bits. */
    for (i = 0; i < f->mant + 4; i++) {
        q <<= 1;

        if (ma >= mb) {
            ma -= mb;
            q |= 1;
        }

        ma <<= 1;
    }

    if (ma != 0)
        q |= 1;

    return round_pack(sign, ea - eb + f->bias, q, f);
}

/* −1, 0 or 1 as `a` is less than, equal to or greater than `b`; `unord` where either is a NaN. */
static int fp_cmp(u64 a, u64 b, const struct fmt *f, int unord) {
    u64 sa = sign_of(a, f);

    if (is_nan(a, f) || is_nan(b, f))
        return unord;

    if (is_zero(a, f) && is_zero(b, f))
        return 0;

    if (sa != sign_of(b, f))
        return sa ? -1 : 1;

    if (a == b)
        return 0;

    if (sa)
        return a < b ? 1 : -1;

    return a < b ? -1 : 1;
}

/* `x` converted between formats: exact when widening, rounded when narrowing. */
static u64 fp_convert(u64 x, const struct fmt *from, const struct fmt *to) {
    u64 sign = sign_of(x, from) ? (u64)1 << (to->bits - 1) : 0;
    u64 sig;
    int e;

    if (is_nan(x, from))
        return qnan_bits(to);

    if (is_inf(x, from))
        return sign | inf_bits(to);

    if (is_zero(x, from))
        return sign;

    sig = unpack(x, from, &e) << 3;

    if (to->mant > from->mant)
        sig <<= to->mant - from->mant;
    else
        sig = shr_sticky(sig, from->mant - to->mant);

    return round_pack(sign, e - from->bias + to->bias, sig, to);
}

/* `x` truncated toward zero to an integer of `bits` bits, signed or not: the nearest limit where it is
 * out of range, 0 for a NaN. Answered as its two's complement bits. */
static u64 fp_to_int(u64 x, const struct fmt *f, int bits, int is_signed) {
    u64 neg = sign_of(x, f);
    u64 max = is_signed ? ((u64)1 << (bits - 1)) - 1 : (bits == 64 ? ~(u64)0 : ((u64)1 << bits) - 1);
    u64 mag;
    int e;

    if (is_nan(x, f))
        return 0;

    if (is_zero(x, f) || exp_of(x, f) < f->bias)
        return 0;

    if (neg && !is_signed)
        return 0;

    e = exp_of(x, f) - f->bias;

    if (e >= (is_signed ? bits - 1 : bits))
        return neg ? max + 1 : max;

    mag = frac_of(x, f) | ((u64)1 << f->mant);
    mag = e >= f->mant ? mag << (e - f->mant) : mag >> (f->mant - e);

    return neg ? (u64)0 - mag : mag;
}

/* The integer of magnitude `mag`, negative where `neg`, rounded to format `f`. */
static u64 int_to_fp(u64 mag, int neg, const struct fmt *f) {
    u64 sign = neg ? (u64)1 << (f->bits - 1) : 0;
    int p = 63;

    if (mag == 0)
        return 0;

    while (!(mag & ((u64)1 << p)))
        p--;

    if (p > f->mant + 3)
        mag = shr_sticky(mag, p - f->mant - 3);
    else
        mag <<= f->mant + 3 - p;

    return round_pack(sign, p + f->bias, mag, f);
}

/* -- the punning between a float and its bits ---------------------------------------------------- */

union f32bits {
    float f;
    u32 u;
};

union f64bits {
    double f;
    u64 u;
};

static u64 bits32(float x) {
    union f32bits b;

    b.f = x;
    return (u64)b.u;
}

static float from32(u64 x) {
    union f32bits b;

    b.u = (u32)x;
    return b.f;
}

static u64 bits64(double x) {
    union f64bits b;

    b.f = x;
    return b.u;
}

static double from64(u64 x) {
    union f64bits b;

    b.u = x;
    return b.f;
}

/* -- compiler-rt's entry points ------------------------------------------------------------------- */

float __addsf3(float a, float b) { return from32(fp_add(bits32(a), bits32(b), &F32)); }
float __subsf3(float a, float b) { return from32(fp_add(bits32(a), bits32(b) ^ 0x80000000ULL, &F32)); }
float __mulsf3(float a, float b) { return from32(fp_mul(bits32(a), bits32(b), &F32)); }
float __divsf3(float a, float b) { return from32(fp_div(bits32(a), bits32(b), &F32)); }

double __adddf3(double a, double b) { return from64(fp_add(bits64(a), bits64(b), &F64)); }
double __subdf3(double a, double b) { return from64(fp_add(bits64(a), bits64(b) ^ 0x8000000000000000ULL, &F64)); }
double __muldf3(double a, double b) { return from64(fp_mul(bits64(a), bits64(b), &F64)); }
double __divdf3(double a, double b) { return from64(fp_div(bits64(a), bits64(b), &F64)); }

/* The comparisons: `le`-type answer 1 for unordered, `ge`-type −1, so a test of the answer against 0
 * is false for a NaN either way. */
int __lesf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, 1); }
int __eqsf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, 1); }
int __ltsf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, 1); }
int __nesf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, 1); }
int __cmpsf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, 1); }
int __gesf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, -1); }
int __gtsf2(float a, float b) { return fp_cmp(bits32(a), bits32(b), &F32, -1); }
int __unordsf2(float a, float b) { return is_nan(bits32(a), &F32) || is_nan(bits32(b), &F32); }

int __ledf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, 1); }
int __eqdf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, 1); }
int __ltdf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, 1); }
int __nedf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, 1); }
int __cmpdf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, 1); }
int __gedf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, -1); }
int __gtdf2(double a, double b) { return fp_cmp(bits64(a), bits64(b), &F64, -1); }
int __unorddf2(double a, double b) { return is_nan(bits64(a), &F64) || is_nan(bits64(b), &F64); }

double __extendsfdf2(float a) { return from64(fp_convert(bits32(a), &F32, &F64)); }
float __truncdfsf2(double a) { return from32(fp_convert(bits64(a), &F64, &F32)); }

i32 __fixsfsi(float a) { return (i32)(u32)fp_to_int(bits32(a), &F32, 32, 1); }
u32 __fixunssfsi(float a) { return (u32)fp_to_int(bits32(a), &F32, 32, 0); }
i64 __fixsfdi(float a) { return (i64)fp_to_int(bits32(a), &F32, 64, 1); }
u64 __fixunssfdi(float a) { return fp_to_int(bits32(a), &F32, 64, 0); }
i32 __fixdfsi(double a) { return (i32)(u32)fp_to_int(bits64(a), &F64, 32, 1); }
u32 __fixunsdfsi(double a) { return (u32)fp_to_int(bits64(a), &F64, 32, 0); }
i64 __fixdfdi(double a) { return (i64)fp_to_int(bits64(a), &F64, 64, 1); }
u64 __fixunsdfdi(double a) { return fp_to_int(bits64(a), &F64, 64, 0); }

float __floatsisf(i32 a) { return from32(int_to_fp(a < 0 ? (u64)0 - (u64)(i64)a : (u64)a, a < 0, &F32)); }
float __floatunsisf(u32 a) { return from32(int_to_fp((u64)a, 0, &F32)); }
float __floatdisf(i64 a) { return from32(int_to_fp(a < 0 ? (u64)0 - (u64)a : (u64)a, a < 0, &F32)); }
float __floatundisf(u64 a) { return from32(int_to_fp(a, 0, &F32)); }
double __floatsidf(i32 a) { return from64(int_to_fp(a < 0 ? (u64)0 - (u64)(i64)a : (u64)a, a < 0, &F64)); }
double __floatunsidf(u32 a) { return from64(int_to_fp((u64)a, 0, &F64)); }
double __floatdidf(i64 a) { return from64(int_to_fp(a < 0 ? (u64)0 - (u64)a : (u64)a, a < 0, &F64)); }
double __floatundidf(u64 a) { return from64(int_to_fp(a, 0, &F64)); }
