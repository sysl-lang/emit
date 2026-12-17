// What every C program of the conformance corpus writes with (D1551): `putchar` and nothing else of a C
// library, so a machine with the smallest libc runs the corpus. Every helper is `static` and every one a
// program does not call is removed before code generation. Nothing here depends on the width of `int`:
// the corpus runs on machines where it is 16 bits.

#include <stdint.h>

int putchar(int c);

static void put_str(const char *s) {
    while (*s)
        putchar(*s++);
}

static void put_nl(void) {
    putchar('\n');
}

// `v` as `digits` hexadecimal digits, most significant first.
static void put_hexn(uint32_t v, int digits) {
    while (digits > 0) {
        digits--;
        putchar("0123456789abcdef"[(v >> (digits * 4)) & 15u]);
    }
}

static void put_x8(uint8_t v) {
    put_hexn(v, 2);
}

static void put_x16(uint16_t v) {
    put_hexn(v, 4);
}

static void put_x32(uint32_t v) {
    put_hexn(v, 8);
}

static void put_u32(uint32_t v) {
    char d[10];
    int n = 0;
    do {
        d[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0);
    while (n > 0)
        putchar(d[--n]);
}

static void put_i32(int32_t v) {
    if (v < 0) {
        putchar('-');
        put_u32((uint32_t)0 - (uint32_t)v);
    } else {
        put_u32((uint32_t)v);
    }
}

// `label`, a space, `v` in decimal, and a line break.
static void show(const char *label, int32_t v) {
    put_str(label);
    putchar(' ');
    put_i32(v);
    put_nl();
}

// `label`, a space, `v` as eight hexadecimal digits, and a line break.
static void show_x(const char *label, uint32_t v) {
    put_str(label);
    putchar(' ');
    put_x32(v);
    put_nl();
}

// `label`, a space, `v` as sixteen hexadecimal digits, and a line break; for the programs that need
// `i64`.
static void show_x64(const char *label, uint64_t v) {
    put_str(label);
    putchar(' ');
    put_x32((uint32_t)(v >> 32));
    put_x32((uint32_t)v);
    put_nl();
}
