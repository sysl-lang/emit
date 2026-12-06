typedef signed char int8_t;

typedef unsigned char uint8_t;

typedef int int16_t;

typedef unsigned int uint16_t;

typedef unsigned int size_t;

typedef int ptrdiff_t;

typedef long int32_t;

typedef unsigned long uint32_t;

typedef _Bool bool;

size_t strlen(const char *s) {
    const char *p = s;
    while ((*p))
        (p++);
    return ((size_t)(p - s));
}

char *strcpy(char *restrict dst, const char *restrict src) {
    char *d = dst;
    while ((((*(d++)) = (*(src++))) != '\0'))
        ;
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i;
    for ((i = 0); ((i < n) && ((src[i]) != '\0')); (i++))
        ((dst[i]) = (src[i]));
    for (; (i < n); (i++))
        ((dst[i]) = '\0');
    return dst;
}

int strcmp(const char *a, const char *b) {
    const uint8_t *x = ((const uint8_t *)a), *y = ((const uint8_t *)b);
    while (((*x) && ((*x) == (*y)))) {
        (x++);
        (y++);
    }
    return ((*x) - (*y));
}

char *strchr(const char *s, int c) {
    do {
        if (((*s) == ((char)c)))
            return ((char *)s);
    }
    while ((*(s++)));
    return ((void *)0);
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = dst;
    while ((n--))
        ((*(d++)) = ((uint8_t)c));
    return dst;
}

void *memcpy(void *restrict dst, const void *restrict src, size_t n) {
    uint8_t *d = dst;
    const uint8_t *s = src;
    while (((n--) > 0))
        ((*(d++)) = (*(s++)));
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (; n; (((--n), (++x)), (++y)))
        if (((*x) != (*y)))
            return (((*x) < (*y)) ? (-1) : 1);
    return 0;
}

static const char hex_digits[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f' };

char *utoa(uint16_t v, char *buf, uint8_t base) {
    char *p = (buf + 16);
    ((*p) = '\0');
    if (((base < 2) || (base > (sizeof hex_digits))))
        return ((void *)0);
    do {
        ((*(--p)) = (hex_digits[(v % base)]));
        (v /= base);
    }
    while ((v != 0));
    return p;
}

int16_t atoi(const char *s) {
    int16_t sign = 1, n = 0;
    while (((((*s) == ' ') || ((*s) == '\t')) || ((*s) == '\n')))
        (s++);
    if ((((*s) == '-') || ((*s) == '+')))
        (sign = (((*(s++)) == '-') ? (-1) : 1));
    while ((((*s) >= '0') && ((*s) <= '9')))
        (n = ((n * 10) + ((*(s++)) - '0')));
    return (sign * n);
}

const char *greeting = "hello, world\n";

const char escapes[] = "tab\thereAA\\\"\077";
