// needs: i64 wide float double
// GNU's integer complex types: arithmetic, the parts as values and as places, `{ re, im }`, calls, and the
// classification builtins that read a value's bits (D2529-D2533). A quotient is the exact one, whatever
// its products need, where clang's and GCC's products wrap in the element type: "quotient" is
// (-400 - 1000i) / 58 and "over" is (120009 - 59982i) / 5.
#include "conform.h"

typedef _Complex signed char c8;
typedef _Complex short c16;
typedef _Complex unsigned short cu16;
typedef _Complex long long c64;

struct rec { char tag; c16 z; c64 w; };

static c64 table[3] = { {1, 2}, 3, 4i };
static long long *second = &__imag__ table[1];
static volatile int one = 1;

static void show_z(const char *label, c64 z) {
    put_str(label);
    putchar(' ');
    put_x32((uint32_t)((unsigned long long)__real__ z >> 32));
    put_x32((uint32_t)__real__ z);
    putchar(' ');
    put_x32((uint32_t)((unsigned long long)__imag__ z >> 32));
    put_x32((uint32_t)__imag__ z);
    put_nl();
}

__attribute__((noinline)) static c16 turn(c16 z, int by) { return by ? (c16){-__imag__ z, __real__ z} : z; }
__attribute__((noinline)) static struct rec bump(struct rec r, c64 by) { r.w += by; __real__ r.z -= 1; r.tag++; return r; }

static c64 power(c64 z, int n) {
    c64 r = 1;
    while (n-- > 0)
        r *= z;
    return r;
}

static void classes(double d, float f) {
    show("classes", __builtin_isnan(d) + 2 * __builtin_isinf_sign(d) + 4 * __builtin_issubnormal(d) + 8 * __builtin_iszero(d) + 16 * __builtin_issignaling(d) + 32 * __builtin_isfpclass(d, 0x108));
    show("classes", __builtin_isnan(f) + 2 * __builtin_isinf_sign(f) + 4 * __builtin_issubnormal(f) + 8 * __builtin_iszero(f) + 16 * __builtin_issignaling(f) + 32 * __builtin_isfpclass(f, 0x108));
}

int main(void) {
    c8 a = {100 * one, -100}, b = {3, 7 * one};
    cu16 u = {60000u * one, 9}, v = {2, 1};
    c64 w = {one, 1};

    show_z("sum", (c8)(a + a));
    show_z("product", (c8)(a * b));
    show_z("quotient", a / b);
    show_z("conjugate", ~a);
    show_z("unsigned", u * v);
    show_z("over", u / v);
    show_z("by real", u / 7);
    show_z("power", power(w, 41));
    show_z("back", power(w, 41) / power(w, 40));
    show("equal", (w == 1 + 1i) + 2 * (w != 1) + 4 * !w + 8 * (w && 1));

    w = 2.75 - 3.5i;
    show_z("from double", w);
    show("to double", (int)(__real__ ((_Complex double)w * 1.5i) * 4));

    *second = 50;
    __real__ table[0] += 10;
    table[2]++;
    for (int i = 0; i < 3; i++)
        show_z("table", table[i]);

    struct rec r = bump((struct rec){1, {2, 3}, {4, 5}}, 1000000000000 - 1i);
    show("tag", r.tag);
    show_z("record", r.z);
    show_z("record", r.w);
    show_z("turned", turn(r.z, one));

    union { uint64_t u; double d; } d;
    union { uint32_t u; float f; } f;
    static const uint64_t ds[] = { 0x8000000000000000, 1, 0x3ff0000000000000, 0xfff0000000000000, 0x7ff0000000000001, 0x7ff8000000000000 };
    static const uint32_t fs[] = { 0x80000000, 1, 0x3f800000, 0xff800000, 0x7f800001, 0x7fc00000 };
    for (int i = 0; i < 6; i++) {
        d.u = ds[i];
        f.u = fs[i];
        classes(d.d, f.f);
    }

    one ? (void)0 : one;
    return 0;
}
