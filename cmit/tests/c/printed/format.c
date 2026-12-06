typedef signed char int8_t;

typedef unsigned char uint8_t;

typedef int int16_t;

typedef unsigned int uint16_t;

typedef unsigned int size_t;

typedef int ptrdiff_t;

typedef long int32_t;

typedef unsigned long uint32_t;

typedef _Bool bool;

typedef char *va_list;

typedef void (*putc_fn)(char c, void *ctx);

struct sink {
    putc_fn put;
    void *ctx;
    uint16_t count;
};

static void emit(struct sink *s, char c) {
    ((s->put)(c, (s->ctx)));
    ((s->count)++);
}

static void emit_str(struct sink *s, const char *str, int16_t width, bool left) {
    int16_t len = 0;
    const char *p;
    for ((p = str); (*p); (++p))
        (++len);
    if ((!left))
        while (((width--) > len))
            (emit(s, ' '));
    while ((*str))
        (emit(s, (*(str++))));
    if (left)
        while (((width--) > len))
            (emit(s, ' '));
}

static void emit_unsigned(struct sink *s, uint16_t v, uint8_t base, int16_t width, char pad, bool upper) {
    char buf[17];
    char *p = (&(buf[((sizeof buf) - 1)]));
    const char *digits = (upper ? "0123456789ABCDEF" : "0123456789abcdef");
    ((*p) = 0);
    do {
        ((*(--p)) = (digits[(v % base)]));
        (v /= base);
        (--width);
    }
    while (v);
    while (((width--) > 0))
        ((*(--p)) = pad);
    (emit_str(s, p, 0, 0));
}

uint16_t vformat(struct sink *s, const char *fmt, va_list ap) {
    for (; ((*fmt) != '\0'); (fmt++)) {
        int16_t width = 0;
        bool left = 0;
        char pad = ' ';
        if (((*fmt) != '%')) {
            (emit(s, (*fmt)));
            continue;
        }
        (fmt++);
        if (((*fmt) == '-')) {
            (left = 1);
            (fmt++);
        }
        if (((*fmt) == '0')) {
            (pad = '0');
            (fmt++);
        }
        while ((((*fmt) >= '0') && ((*fmt) <= '9')))
            (width = ((width * 10) + ((*(fmt++)) - '0')));
        switch ((*fmt)) {
            case 'd':
            {
                int16_t v = (*((int16_t *)((ap += (((sizeof(int16_t)) + 1) & (~1))) - (((sizeof(int16_t)) + 1) & (~1)))));
                if ((v < 0)) {
                    (emit(s, '-'));
                    (v = (-v));
                    (--width);
                }
                (emit_unsigned(s, ((uint16_t)v), 10, width, pad, 0));
                break;
            }
            case 'u':
            (emit_unsigned(s, (*((uint16_t *)((ap += (((sizeof(uint16_t)) + 1) & (~1))) - (((sizeof(uint16_t)) + 1) & (~1))))), 10, width, pad, 0));
            break;
            case 'x':
            case 'X':
            (emit_unsigned(s, (*((uint16_t *)((ap += (((sizeof(uint16_t)) + 1) & (~1))) - (((sizeof(uint16_t)) + 1) & (~1))))), 16, width, pad, ((*fmt) == 'X')));
            break;
            case 'c':
            (emit(s, ((char)(*((int16_t *)((ap += (((sizeof(int16_t)) + 1) & (~1))) - (((sizeof(int16_t)) + 1) & (~1))))))));
            break;
            case 's':
            (emit_str(s, (*((const char **)((ap += (((sizeof(const char *)) + 1) & (~1))) - (((sizeof(const char *)) + 1) & (~1))))), width, left));
            break;
            case '%':
            (emit(s, '%'));
            break;
            case '\0':
            return (s->count);
            default:
            (emit(s, '%'));
            (emit(s, (*fmt)));
        }
    }
    return (s->count);
}

uint16_t format(struct sink *s, const char *fmt, ...) {
    va_list ap;
    uint16_t n;
    (ap = (((char *)(&fmt)) + (((sizeof fmt) + 1) & (~1))));
    (n = (vformat(s, fmt, ap)));
    ((void)(ap = 0));
    return n;
}

static void to_buffer(char c, void *ctx) {
    char **at = ctx;
    ((*((*at)++)) = c);
}

uint16_t sformat(char *out, const char *fmt, ...) {
    struct sink s = { to_buffer, 0, 0 };
    va_list ap;
    uint16_t n;
    char *at = out;
    ((s.ctx) = (&at));
    (ap = (((char *)(&fmt)) + (((sizeof fmt) + 1) & (~1))));
    (n = (vformat((&s), fmt, ap)));
    ((void)(ap = 0));
    ((*at) = '\0');
    return n;
}
