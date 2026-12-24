// needs: i64 float double
// GNU's vector types (D2508): every operator on lanes of every width, in vectors of less than, exactly and more
// than a register, with scalars beside them, lanes read and written, and vectors in objects of every kind.
#include "conform.h"

#define V(T, name, n) typedef T name __attribute__((vector_size(n)))
#define KEEP __attribute__((noinline)) static

V(int8_t, i8x4, 4);
V(int8_t, i8x16, 16);
V(uint8_t, u8x8, 8);
V(uint8_t, u8x16, 16);
V(uint8_t, u8x32, 32);
V(int16_t, i16x2, 4);
V(int16_t, i16x8, 16);
V(uint16_t, u16x4, 8);
V(int32_t, i32x1, 4);
V(int32_t, i32x2, 8);
V(int32_t, i32x3, 12);
V(int32_t, i32x4, 16);
V(int32_t, i32x8, 32);
V(uint32_t, u32x4, 16);
V(int64_t, i64x1, 8);
V(int64_t, i64x2, 16);
V(uint64_t, u64x2, 16);
V(uint64_t, u64x4, 32);
V(float, f32x2, 8);
V(float, f32x4, 16);
V(double, f64x1, 8);
V(double, f64x2, 16);
V(double, f64x4, 32);

static void bytes(const char *label, const void *p, int n) {
    const uint8_t *b = p;
    put_str(label);
    putchar(' ');
    for (int i = 0; i < n; i++)
        put_x8(b[i]);
    put_nl();
}
#define SHOW(label, x) do { __typeof__(x) shown_ = (x); bytes(label, &shown_, (int)sizeof shown_); } while (0)

// Every operator integer lanes take, in a function of its own for each type.
#define INTS(T, L) \
    KEEP T add_##T(T a, T b) { return a + b; } \
    KEEP T sub_##T(T a, T b) { return a - b; } \
    KEEP T mul_##T(T a, T b) { return a * b; } \
    KEEP T div_##T(T a, T b) { return a / b; } \
    KEEP T rem_##T(T a, T b) { return a % b; } \
    KEEP T bits_##T(T a, T b) { return ((a & b) | ~a) ^ (b & ~a); } \
    KEEP T shl_##T(T a, T n) { return a << n; } \
    KEEP T shr_##T(T a, T n) { return a >> n; } \
    KEEP T by_##T(T a, L n) { return (a << 3) + (a >> 2) + (a << n) - (a >> n) + n * a; } \
    KEEP T neg_##T(T a) { return -a + +a - ~a; } \
    KEEP T lanes_##T(T a, int i, L x) { a[i] = x; a[0] += a[i]; a[i]++; --a[0]; return a; } \
    KEEP uint32_t cmp_##T(T a, T b) { \
        uint32_t h = 0; \
        for (unsigned i = 0; i < sizeof(T) / sizeof(L); i++) { \
            h = h * 31u + (uint32_t)(a < b)[i]; \
            h = h * 31u + (uint32_t)(a > b)[i]; \
            h = h * 31u + (uint32_t)(a <= b)[i]; \
            h = h * 31u + (uint32_t)(a >= b)[i]; \
            h = h * 31u + (uint32_t)(a == b)[i]; \
            h = h * 31u + (uint32_t)(a != b)[i]; \
        } \
        return h; \
    } \
    KEEP T compound_##T(T a, T b) { \
        a += b; a -= 3; a *= b; a /= 3; a %= 7; a &= b; a |= 1; a ^= b; a <<= 1; a >>= 1; \
        return a; \
    } \
    KEEP void ints_##T(void) { \
        T a = {}, b = {}, n = {}; \
        int count = (int)(sizeof(T) / sizeof(L)); \
        for (int i = 0; i < count; i++) { \
            a[i] = (L)(i * 37 - 90); \
            b[i] = (L)((i & 1) ? 3 + i : -5 - i); \
            n[i] = (L)(i % 7); \
        } \
        put_str(#T); \
        put_nl(); \
        SHOW("add", add_##T(a, b)); \
        SHOW("sub", sub_##T(a, b)); \
        SHOW("mul", mul_##T(a, b)); \
        SHOW("div", div_##T(a, b)); \
        SHOW("rem", rem_##T(a, b)); \
        SHOW("bits", bits_##T(a, b)); \
        SHOW("shl", shl_##T(a, n)); \
        SHOW("shr", shr_##T(a, n)); \
        SHOW("by", by_##T(a, 5)); \
        SHOW("neg", neg_##T(a)); \
        SHOW("lanes", lanes_##T(a, count - 1, 77)); \
        SHOW("compound", compound_##T(a, b)); \
        show_x("cmp", cmp_##T(a, b)); \
        b[0] = a[0]; \
        show_x("cmp", cmp_##T(a, b)); \
    }

INTS(i8x4, int8_t)
INTS(i8x16, int8_t)
INTS(u8x8, uint8_t)
INTS(u8x16, uint8_t)
INTS(u8x32, uint8_t)
INTS(i16x2, int16_t)
INTS(i16x8, int16_t)
INTS(u16x4, uint16_t)
INTS(i32x1, int32_t)
INTS(i32x2, int32_t)
INTS(i32x4, int32_t)
INTS(i32x8, int32_t)
INTS(u32x4, uint32_t)
INTS(i64x1, int64_t)
INTS(i64x2, int64_t)
INTS(u64x2, uint64_t)
INTS(u64x4, uint64_t)

#define FLOATS(T, L) \
    KEEP T math_##T(T a, T b) { return (a + b) * (a - b) / (b + 1) - -a; } \
    KEEP T by_##T(T a, L x) { return x * a + 2 - a / 4; } \
    KEEP T lanes_##T(T a, int i, L x) { a[i] = x; a[0] += a[i]; a[i]++; --a[0]; return a; } \
    KEEP void floats_##T(void) { \
        T a = {}, b = {}; \
        int count = (int)(sizeof(T) / sizeof(L)); \
        for (int i = 0; i < count; i++) { \
            a[i] = (L)(i * 1.5 - 2); \
            b[i] = (L)(i * -0.25 + 0.5); \
        } \
        put_str(#T); \
        put_nl(); \
        SHOW("math", math_##T(a, b)); \
        SHOW("by", by_##T(a, 3)); \
        SHOW("lanes", lanes_##T(a, count - 1, (L)0.125)); \
        SHOW("lt", a < b); \
        SHOW("gt", a > b); \
        SHOW("le", a <= b); \
        SHOW("ge", a >= b); \
        b[0] = a[0]; \
        SHOW("eq", a == b); \
        SHOW("ne", a != b); \
        b = a * 0; \
        b /= 0; \
        SHOW("nan ne", b != b); \
        SHOW("nan le", b <= b); \
    }

FLOATS(f32x2, float)
FLOATS(f32x4, float)
FLOATS(f64x1, double)
FLOATS(f64x2, double)
FLOATS(f64x4, double)

// Vectors in objects of static storage, whose initializers are constants.
static i32x4 g0 = { 1, 2, 3, 4 };
static i32x4 g1 = { 5, 6 };
static i32x4 g2 = (i32x4){ 1, 2, 3, 4 } * 3 - 1;
static f32x4 g3 = { 1, 2.5f, -3 };
static i32x3 g4 = { 7, 8, 9 };
static i32x3 g5[2] = { { 1, 2, 3 }, { 4, 5, 6 } };
static i32x2 g6[3] = { 1, 2, 3, 4, 5 };
static struct { char c; i16x8 v; char d; f64x2 w; } g7 = { 'a', { 1, 2, 3 }, 'b', 4, 5 };
static i64x2 zero;
static u8x32 g8 = { 1, 2, 3 };
static const i32x8 g9 = { 1, 2, 3, 4, 5, 6, 7, 8 };
static union { i32x4 v; int32_t a[4]; } g10 = { { 9, 8, 7, 6 } };
static i32x2 g11[2][2] = { { { 1, 2 }, { 3, 4 } }, { 5, 6, { 7 } } };

KEEP i32x4 make4(int32_t a, int32_t b, int32_t c, int32_t d) { return (i32x4){ a, b, c, d }; }
KEEP i32x3 make3(int32_t a, int32_t b, int32_t c) { i32x3 r = { a, b, c }; return r; }
KEEP i32x8 make8(int32_t a) { i32x8 r = { a, a + 1, a + 2, a + 3 }; r[7] = a; return r; }
KEEP i32x2 pick(int c, i32x2 a, i32x2 b) { return c ? a : b; }
KEEP i32x4 splat_arm(int c, i32x4 a) { return c ? a : 9; }
KEEP i32x8 wide(i32x8 a, i32x3 b, i32x8 c) { return a + c * b[1]; }
KEEP int64_t as_long(i32x2 v) { return (int64_t)v; }
KEEP f64x1 of_long(int64_t x) { return (f64x1)x; }
KEEP u8x16 as_bytes(f32x4 v) { return (u8x16)v; }
KEEP i32x3 three(i32x3 v, i32x3 w) { return (v - w) * (v < w); }
KEEP f32x4 lax(i32x4 v) { f32x4 r; r = v; return r; }
KEEP i16x8 mixed(i16x8 a, i32x4 b) { return a + b; }
KEEP i32x4 counts(i32x4 a, u32x4 n) { return a << n; }

struct holder { char c; i32x4 v; i32x2 pair[2]; };
KEEP struct holder hold(struct holder h, i32x4 v) { h.v += v; h.pair[1] = h.pair[0] * 2; h.pair[0][1] = h.c; return h; }

// The sum of `n` lanes' worth of values, four at a time, more vectors live than there are registers.
KEEP int32_t sum(const int32_t *p, int n) {
    i32x4 s = {}, q[4] = {};
    for (int i = 0; i < n; i += 4) {
        i32x4 x = *(const i32x4 *)(p + i);
        s += x;
        q[i / 4 % 4] ^= x << 1;
    }
    s ^= q[0] + q[1] - q[2] * q[3];
    return s[0] + s[1] + s[2] + s[3];
}

KEEP i32x4 pressure(i32x4 x, int n) {
    i32x4 a = x + 1, b = x + 2, c = x + 3, d = x + 4, e = x + 5, f = x + 6, g = x + 7, h = x + 8, i = x + 9, j = x + 10, k = x + 11, l = x + 12;
    i32x4 m = x * 1, o = x * 2, p = x * 3, q = x * 4, r = x * 5, s = x * 6, t = x * 7, u = x * 8, v = x * 9, w = x * 10, y = x * 11, z = x * 12;
    i32x4 aa = x ^ 1, bb = x ^ 2, cc = x ^ 3, dd = x ^ 4, ee = x ^ 5, ff = x ^ 6, gg = x ^ 7, hh = x ^ 8, ii = x ^ 9, jj = x ^ 10;
    while (n-- > 0) {
        i32x4 first = a;
        a = b + m; b = c - o; c = d + p; d = e ^ q; e = f + r; f = g - s; g = h + t; h = i ^ u; i = j + v; j = k - w; k = l + y; l = first ^ z;
        aa += bb; bb += cc; cc += dd; dd += ee; ee += ff; ff += gg; gg += hh; hh += ii; ii += jj; jj += aa;
        // A call: what lives across it is whole after it, registers the callee keeps half of among them.
        x = pick(n & 1, (i32x2){ n, 1 }, (i32x2){ 2, n })[0] + x;
    }
    return a + b + c + d + e + f + g + h + i + j + k + l + m + o + p + q + r + s + t + u + v + w + y + z + aa + bb + cc + dd + ee + ff + gg + hh + ii + jj + x;
}

int main(void) {
    ints_i8x4();
    ints_i8x16();
    ints_u8x8();
    ints_u8x16();
    ints_u8x32();
    ints_i16x2();
    ints_i16x8();
    ints_u16x4();
    ints_i32x1();
    ints_i32x2();
    ints_i32x4();
    ints_i32x8();
    ints_u32x4();
    ints_i64x1();
    ints_i64x2();
    ints_u64x2();
    ints_u64x4();
    floats_f32x2();
    floats_f32x4();
    floats_f64x1();
    floats_f64x2();
    floats_f64x4();

    SHOW("g0", g0);
    SHOW("g1", g1);
    SHOW("g2", g2);
    SHOW("g3", g3);
    bytes("g4", &g4, 12);
    bytes("g5", &g5[0], 12);
    bytes("g5", &g5[1], 12);
    bytes("g6", g6, sizeof g6);
    SHOW("g7", g7.v);
    SHOW("g7", g7.w);
    show("g7", g7.c + g7.d);
    SHOW("zero", zero);
    SHOW("g8", g8);
    SHOW("g9", g9);
    bytes("g10", g10.a, sizeof g10.a);
    bytes("g11", g11, sizeof g11);

    show("size", (int32_t)(sizeof(i32x3) * 100 + sizeof(i8x4) * 10 + sizeof(i32x8)));
    show("align", (int32_t)(_Alignof(i32x3) * 100 + _Alignof(i8x4) * 10 + _Alignof(i32x8)));

    i32x4 v = make4(1, -2, 3, -4);
    i32x3 t = make3(5, 6, 7);
    SHOW("make4", v);
    bytes("make3", &t, 12);
    SHOW("make8", make8(3));
    show("lane of a call", make8(40)[3] + make4(1, 2, 3, 4)[2]);
    SHOW("pick", pick(1, (i32x2){ 1, 2 }, (i32x2){ 3, 4 }));
    SHOW("pick", pick(0, (i32x2){ 1, 2 }, (i32x2){ 3, 4 }));
    SHOW("splat arm", splat_arm(0, v));
    SHOW("wide", wide(make8(1), t, make8(2)));
    show_x64("as_long", (uint64_t)as_long((i32x2){ 1, 2 }));
    SHOW("of_long", of_long(0x3ff0000000000000));
    SHOW("as_bytes", as_bytes((f32x4){ 1, -2, 0.5f, 3 }));
    t = three(t, (i32x3){ 1, 100, 7 });
    bytes("three", &t, 12);
    SHOW("lax", lax(v));
    SHOW("mixed", mixed((i16x8){ 1, 2, 3, 4, 5, 6, 7, 8 }, v));
    SHOW("counts", counts(v, (u32x4){ 1, 2, 3, 4 }));

    struct holder h = { 5, v, 1, 2, 3, 4 };
    struct holder k = hold(h, v);
    SHOW("holder", k.v);
    bytes("holder", k.pair, sizeof k.pair);

    i32x4 whole = { v }, some = { 1, t[1] }, none = {};
    SHOW("whole", whole);
    SHOW("some", some);
    SHOW("none", none);
    i32x4 many[2] = { v, 1, 2, t[0], 4 };
    bytes("many", many, sizeof many);
    volatile i32x4 vol = v;
    vol[2] = vol[1] + 1;
    v = vol;
    SHOW("volatile", v);

    int32_t data[64] __attribute__((aligned(16)));
    for (int i = 0; i < 64; i++)
        data[i] = i * i - 100;
    show("sum", sum(data, 64));
    SHOW("pressure", pressure(v, 7));
    return 0;
}
