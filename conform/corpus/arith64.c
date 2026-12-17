// needs: i64
// 64-bit arithmetic, signed and unsigned: wrapping sums, differences and products, division and
// remainder at every sign with the boundaries, and the signed minimum reached without overflow.

#include "conform.h"

static volatile uint64_t u64s[] = {0, 1, 3, 0xffffffffu, 0x100000000u, 0x7fffffffffffffffu, 0x8000000000000000u,
                                   0x0123456789abcdefu, 0xfffffffffffffffeu, 0xffffffffffffffffu};
static volatile int64_t s64s[] = {1, -1, 10, -10, 0x100000000, -0x100000000, 0x7fffffffffffffff,
                                  -0x7fffffffffffffff - 1, -0x7fffffffffffffff};

static void show_i64(const char *label, int64_t v) {
    show_x64(label, (uint64_t)v);
}

int main(void) {
    uint64_t acc = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            uint64_t a = u64s[i];
            uint64_t b = u64s[j];
            acc = acc * 31u + (a + b);
            acc ^= a - b;
            acc += a * b;
            if (b != 0)
                acc += a / b + a % b;
        }
    }
    show_x64("u64 mix", acc);
    show_x64("u64 max+1", u64s[9] + u64s[1]);
    show_x64("u64 0-1", u64s[0] - u64s[1]);
    show_x64("u64 max*max", u64s[9] * u64s[9]);
    show_x64("u64 x*ffffffff", u64s[7] * u64s[3]);
    show_x64("u64 x/3", u64s[7] / u64s[2]);
    show_x64("u64 x%ffffffff", u64s[7] % u64s[3]);
    show_x64("u64 max/100000000", u64s[9] / u64s[4]);
    show_x64("u64 8000.../fffe", u64s[6] / u64s[8]);
    show_x64("u64 hi*hi", (u64s[4] + 5u) * (u64s[4] + 7u));

    uint32_t sum = 0;
    for (int i = 0; i < 9; i++) {
        for (int j = 0; j < 9; j++) {
            int64_t a = s64s[i];
            int64_t b = s64s[j];
            if (a == -0x7fffffffffffffff - 1 && b == -1)
                continue;
            int64_t q = a / b;
            int64_t r = a % b;
            sum = sum * 33u + (uint32_t)q + (uint32_t)(q >> 32) * 7u + (uint32_t)r * 3u + (uint32_t)(r >> 32);
        }
    }
    show_x("s64 div/rem", sum);
    show_i64("s64 -10/3", s64s[3] / 3);
    show_i64("s64 -10%3", s64s[3] % 3);
    show_i64("s64 10/-3", s64s[2] / -3);
    show_i64("s64 10%-3", s64s[2] % -3);
    show_i64("s64 min/2", s64s[7] / 2);
    show_i64("s64 min%10", s64s[7] % 10);
    show_i64("s64 max+min", s64s[6] + s64s[7]);
    show_i64("s64 -(-max)", -s64s[8]);
    show_i64("s64 -2^32*2^31", s64s[5] * 0x80000000);
    return (int)(acc >> 58);
}
