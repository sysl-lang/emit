// needs: c23 i64 wide
// `record_rules` with C23's types: bit-fields of a `_BitInt` and of an enumeration with a fixed underlying
// type, under `ms_struct`, `packed` and the alignment pragmas.

#include "conform.h"

enum F : unsigned char { F0 };
enum G : long long { G0 };

struct [[gnu::ms_struct]] units { enum F a : 1; unsigned char b : 3; _BitInt(5) c : 5; enum G d : 40; long e : 24; _BitInt(33) f : 1; };
struct plain { enum F a : 1; unsigned char b : 3; _BitInt(5) c : 5; enum G d : 40; long e : 24; _BitInt(33) f : 1; };
#pragma align=packed
struct tight { _BitInt(5) a; unsigned _BitInt(100) b : 77; enum F c : 7; struct [[gnu::ms_struct]] { char x; } d; };
#pragma ms_struct on
struct both { unsigned _BitInt(12) a : 11; short b : 5; unsigned _BitInt(12) : 0; unsigned _BitInt(100) c : 3; enum G d : 64; };
#pragma align=reset
struct wide { unsigned _BitInt(12) a : 11; short b : 5; unsigned _BitInt(12) : 0; unsigned _BitInt(100) c : 3; enum G d : 64; };
union any { _BitInt(5) : 0; _BitInt(64) a : 31; enum F b; struct { _BitInt(5) c; unsigned char : 0; }; };

static void clear(void *p, uint32_t n) {
    unsigned char *b = p;
    while (n-- > 0)
        b[n] = 0;
}

static uint32_t hash(uint32_t h, const void *p, uint32_t n) {
    const unsigned char *b = p;
    for (uint32_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}

#define OPEN(t) { static t r; uint32_t h = 2166136261u; put_str(#t); putchar(' '); put_u32(sizeof r); putchar(' '); put_u32(alignof(t));
#define PUT(m, v) clear(&r, sizeof r); r.m = (typeof(+r.m))(v); h = hash(h, &r, sizeof r); h = hash(h, (unsigned char[1]){ r.m == (v) }, 1);
#define CLOSE put_str(" "); put_x32(h); put_nl(); }

int main(void) {
    OPEN(struct units) PUT(a, 1) PUT(b, 5) PUT(c, -7) PUT(d, -123456789) PUT(e, 54321) PUT(f, -1) CLOSE
    OPEN(struct plain) PUT(a, 1) PUT(b, 5) PUT(c, -7) PUT(d, -123456789) PUT(e, 54321) PUT(f, -1) CLOSE
    OPEN(struct tight) PUT(b, ((unsigned __int128)0x1234 << 64) | 3) PUT(c, 101) PUT(d.x, 4) CLOSE
    OPEN(struct both) PUT(a, 1500) PUT(b, -9) PUT(c, 6) PUT(d, -5) CLOSE
    OPEN(struct wide) PUT(a, 1500) PUT(b, -9) PUT(c, 6) PUT(d, -5) CLOSE
    OPEN(union any) PUT(a, -1000) PUT(b, 200) CLOSE
    return 0;
}
