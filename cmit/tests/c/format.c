/* A small printf-like formatter. With no <stdarg.h>, a va_list is a char pointer walking the
   arguments the Bitty8 ABI leaves on the stack, two bytes per int and pointer. */
#include "b8types.h"

typedef char *va_list;

#define va_align(type) ((sizeof(type) + 1) & ~1)
#define va_start(ap, last) ((ap) = (char *)&(last) + va_align(last))
#define va_arg(ap, type) (*(type *)(((ap) += va_align(type)) - va_align(type)))
#define va_end(ap) ((void)((ap) = 0))

typedef void (*putc_fn)(char c, void *ctx);

struct sink {
    putc_fn put;
    void *ctx;
    uint16_t count;
};

static void emit(struct sink *s, char c)
{
    s->put(c, s->ctx);
    s->count++;
}

static void emit_str(struct sink *s, const char *str, int16_t width, bool left)
{
    int16_t len = 0;
    const char *p;
    for (p = str; *p; ++p)
        ++len;
    if (!left)
        while (width-- > len)
            emit(s, ' ');
    while (*str)
        emit(s, *str++);
    if (left)
        while (width-- > len)
            emit(s, ' ');
}

static void emit_unsigned(struct sink *s, uint16_t v, uint8_t base, int16_t width, char pad, bool upper)
{
    char buf[17];
    char *p = &buf[sizeof buf - 1];
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    *p = 0;
    do {
        *--p = digits[v % base];
        v /= base;
        --width;
    } while (v);
    while (width-- > 0)
        *--p = pad;
    emit_str(s, p, 0, false);
}

uint16_t vformat(struct sink *s, const char *fmt, va_list ap)
{
    for (; *fmt != '\0'; fmt++) {
        int16_t width = 0;
        bool left = false;
        char pad = ' ';
        if (*fmt != '%') {
            emit(s, *fmt);
            continue;
        }
        fmt++;
        if (*fmt == '-') {
            left = true;
            fmt++;
        }
        if (*fmt == '0') {
            pad = '0';
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        switch (*fmt) {
        case 'd': {
            int16_t v = va_arg(ap, int16_t);
            if (v < 0) {
                emit(s, '-');
                v = -v;
                --width;
            }
            emit_unsigned(s, (uint16_t)v, 10, width, pad, false);
            break;
        }
        case 'u':
            emit_unsigned(s, va_arg(ap, uint16_t), 10, width, pad, false);
            break;
        case 'x':
        case 'X':
            emit_unsigned(s, va_arg(ap, uint16_t), 16, width, pad, *fmt == 'X');
            break;
        case 'c':
            emit(s, (char)va_arg(ap, int16_t));
            break;
        case 's':
            emit_str(s, va_arg(ap, const char *), width, left);
            break;
        case '%':
            emit(s, '%');
            break;
        case '\0':
            return s->count;
        default:
            emit(s, '%');
            emit(s, *fmt);
        }
    }
    return s->count;
}

uint16_t format(struct sink *s, const char *fmt, ...)
{
    va_list ap;
    uint16_t n;
    va_start(ap, fmt);
    n = vformat(s, fmt, ap);
    va_end(ap);
    return n;
}

static void to_buffer(char c, void *ctx)
{
    char **at = ctx;
    *(*at)++ = c;
}

uint16_t sformat(char *out, const char *fmt, ...)
{
    struct sink s = { to_buffer, 0, 0 };
    va_list ap;
    uint16_t n;
    char *at = out;
    s.ctx = &at;
    va_start(ap, fmt);
    n = vformat(&s, fmt, ap);
    va_end(ap);
    *at = '\0';
    return n;
}
