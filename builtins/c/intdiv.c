/* EMIT's portable builtins: 64-bit division and remainder by compiler-rt's names (D998, D1411), for a
 * target whose table calls them (the 48K's `div/rem` row). A shift and a subtraction per quotient bit,
 * using no division itself. A zero divisor, and the most negative dividend over −1, are undefined in C
 * and answer what the loop leaves. */

typedef unsigned long long u64;
typedef long long i64;

/* `n` over `d`, unsigned, the remainder in `*r`. */
static u64 udivmod(u64 n, u64 d, u64 *r) {
    u64 q = 0;
    u64 rem = 0;
    int i;

    for (i = 63; i >= 0; i--) {
        /* A remainder at or past 2^63 shifts its top bit out: it is then surely at least `d`, and the
         * subtraction, modulo 2^64, is exact. */
        u64 top = rem >> 63;

        rem = (rem << 1) | ((n >> i) & 1);

        if (top || rem >= d) {
            rem -= d;
            q |= (u64)1 << i;
        }
    }

    *r = rem;
    return q;
}

static u64 mag(i64 x) { return x < 0 ? (u64)0 - (u64)x : (u64)x; }

u64 __udivdi3(u64 a, u64 b) {
    u64 r;

    return udivmod(a, b, &r);
}

u64 __umoddi3(u64 a, u64 b) {
    u64 r;

    udivmod(a, b, &r);
    return r;
}

/* Truncated toward zero: the quotient negative where the signs differ. */
i64 __divdi3(i64 a, i64 b) {
    u64 r;
    u64 q = udivmod(mag(a), mag(b), &r);

    return (a < 0) != (b < 0) ? (i64)((u64)0 - q) : (i64)q;
}

/* The remainder takes the dividend's sign. */
i64 __moddi3(i64 a, i64 b) {
    u64 r;

    udivmod(mag(a), mag(b), &r);
    return a < 0 ? (i64)((u64)0 - r) : (i64)r;
}
