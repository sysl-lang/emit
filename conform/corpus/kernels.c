// Small programs of the kind a back end is measured on: a sieve of primes, insertion sort and an
// iterative quicksort over 16-bit values, a bitwise CRC-32, the greatest common divisor, and a 4×4
// integer matrix product.

#include "conform.h"

static volatile int limit = 200;

static int sieve(int n) {
    static uint8_t composite[201];
    int count = 0;
    for (int i = 2; i <= n; i++) {
        if (composite[i])
            continue;
        count++;
        for (int j = i; j <= n / i; j++)
            composite[j * i] = 1;
    }
    return count;
}

static void insertion(int16_t *a, int n) {
    for (int i = 1; i < n; i++) {
        int16_t v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = v;
    }
}

static void quick(int16_t *a, int n) {
    int lo_stack[64];
    int hi_stack[64];
    int top = 0;
    lo_stack[0] = 0;
    hi_stack[0] = n - 1;
    top = 1;
    while (top > 0) {
        top--;
        int lo = lo_stack[top];
        int hi = hi_stack[top];
        if (lo >= hi)
            continue;
        int16_t pivot = a[(lo + hi) / 2];
        int i = lo;
        int j = hi;
        while (i <= j) {
            while (a[i] < pivot)
                i++;
            while (a[j] > pivot)
                j--;
            if (i <= j) {
                int16_t t = a[i];
                a[i] = a[j];
                a[j] = t;
                i++;
                j--;
            }
        }
        lo_stack[top] = lo;
        hi_stack[top] = j;
        top++;
        lo_stack[top] = i;
        hi_stack[top] = hi;
        top++;
    }
}

static uint32_t crc32(const uint8_t *p, int n) {
    uint32_t c = 0xffffffffu;
    for (int i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static uint32_t gcd(uint32_t a, uint32_t b) {
    while (b) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

int main(void) {
    show("primes", sieve(limit));

    int16_t a[40];
    int16_t b[40];
    uint16_t x = 12345;
    for (int i = 0; i < 40; i++) {
        x = (uint16_t)(x * 25173u + 13849u);
        a[i] = (int16_t)x;
        b[i] = (int16_t)x;
    }
    insertion(a, 40);
    quick(b, 40);
    int same = 1;
    int sorted = 1;
    for (int i = 0; i < 40; i++) {
        if (a[i] != b[i])
            same = 0;
        if (i > 0 && a[i - 1] > a[i])
            sorted = 0;
    }
    show("sorted", sorted);
    show("same", same);
    show("min", a[0]);
    show("max", a[39]);

    show_x("crc 123456789", crc32((const uint8_t *)"123456789", 9));
    show_x("crc empty", crc32((const uint8_t *)"", 0));
    show("gcd", (int32_t)gcd(1071u * (uint32_t)limit, 462u * (uint32_t)limit));

    int16_t m[4][4];
    int16_t n[4][4];
    int32_t p[4][4];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            m[i][j] = (int16_t)(i * 4 + j - 7);
            n[i][j] = (int16_t)((i + 1) * (j - 2));
        }
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            int32_t s = 0;
            for (int k = 0; k < 4; k++)
                s += (int32_t)m[i][k] * n[k][j];
            p[i][j] = s;
        }
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            put_i32(p[i][j]);
            putchar(' ');
        }
        put_nl();
    }
    return sieve(limit);
}
