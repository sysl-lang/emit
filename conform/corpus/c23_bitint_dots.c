// needs: c23 i64 wide varargs
// Bit-precise integers of 65 to 128 bits after a `...`: read by `va_arg` at even and odd places of the
// list, after a narrower argument, past a named one, and from a copied list.

#include "conform.h"
#include <stdarg.h>

typedef _BitInt(65) s65;
typedef _BitInt(100) s100;
typedef unsigned _BitInt(128) u128;

static void show128(const char *label, u128 v) {
    show_x64(label, (uint64_t)(v >> 64));
    show_x64(label, (uint64_t)v);
}

static void take(int n, ...) {
    va_list ap;
    va_list again;
    va_start(ap, n);
    show128("s65", (u128)va_arg(ap, s65));
    show128("long", (u128)va_arg(ap, long long));
    show128("s100", (u128)va_arg(ap, s100));
    show("int", va_arg(ap, int));
    va_copy(again, ap);
    show128("u128", va_arg(ap, u128));
    show128("again", va_arg(again, u128));
    va_end(again);
    va_end(ap);
}

static void named(u128 w, ...) {
    va_list ap;
    va_start(ap, w);
    show128("named", w);
    show128("after", va_arg(ap, u128));
    va_end(ap);
}

int main(void) {
    volatile s65 a = -2;
    volatile s100 b = 0x123456789abcdef0123wb;
    volatile u128 c = 0xfedcba98765432100123456789abcdefuwb;
    take(0, a, 11LL, b, -3, c);
    named(c, c + 1);
    return 0;
}
