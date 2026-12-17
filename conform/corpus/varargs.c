// needs: varargs
// Variadic functions defined in the program: a count of `int`s, `long`s and pointers mixed after a
// format, no variadic arguments at all, many of them (past every register), and `va_copy` walking the
// list twice.

#include "conform.h"
#include <stdarg.h>

static int sum_ints(int n, ...) {
    va_list ap;
    va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; i++)
        s += va_arg(ap, int);
    va_end(ap);
    return s;
}

// `fmt`'s letters say each argument's type: `i` an int, `l` a long, `s` a string, `c` a char.
static uint32_t mixed(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    uint32_t h = 0;
    for (const char *p = fmt; *p; p++) {
        switch (*p) {
        case 'i':
            h = h * 31u + (uint32_t)va_arg(ap, int);
            break;
        case 'l':
            h = h * 31u + (uint32_t)va_arg(ap, long);
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            while (*s)
                h = h * 31u + (uint8_t)*s++;
            break;
        }
        case 'c':
            h = h * 31u + (uint32_t)va_arg(ap, int);
            break;
        }
    }
    va_end(ap);
    return h;
}

static int twice(int n, ...) {
    va_list ap;
    va_list again;
    va_start(ap, n);
    va_copy(again, ap);
    int a = 0;
    for (int i = 0; i < n; i++)
        a = a * 10 + va_arg(ap, int);
    int b = 0;
    for (int i = 0; i < n; i++)
        b += va_arg(again, int);
    va_end(again);
    va_end(ap);
    return a + b;
}

int main(void) {
    show("none", sum_ints(0));
    show("one", sum_ints(1, 42));
    show("three", sum_ints(3, 1, -2, 3));
    show("twelve", sum_ints(12, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12));
    show_x("mixed", mixed("ilsc", -7, 100000L, "hi", 'z'));
    show_x("mixed2", mixed("lllliiiissss", 1L, -2L, 3L, -4L, 5, 6, 7, 8, "a", "bc", "", "def"));
    show("twice", twice(4, 1, 2, 3, 4));
    return sum_ints(3, 10, 20, 30);
}
