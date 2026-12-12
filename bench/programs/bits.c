// Bit manipulation on 64-bit words: a shift-and-mask popcount loop, Kernighan's clear-lowest-bit
// count, parity by folding, and a bit reversal by swapping halves.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int popcount_loop(uint64_t x) {
    int n = 0;
    while (x) {
        n += (int)(x & 1u);
        x >>= 1;
    }
    return n;
}

static int popcount_kernighan(uint64_t x) {
    int n = 0;
    while (x) {
        x &= x - 1;
        n++;
    }
    return n;
}

static unsigned parity(uint64_t x) {
    x ^= x >> 32;
    x ^= x >> 16;
    x ^= x >> 8;
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return (unsigned)(x & 1u);
}

static uint64_t reverse(uint64_t x) {
    x = ((x >> 1) & 0x5555555555555555ull) | ((x & 0x5555555555555555ull) << 1);
    x = ((x >> 2) & 0x3333333333333333ull) | ((x & 0x3333333333333333ull) << 2);
    x = ((x >> 4) & 0x0f0f0f0f0f0f0f0full) | ((x & 0x0f0f0f0f0f0f0f0full) << 4);
    x = ((x >> 8) & 0x00ff00ff00ff00ffull) | ((x & 0x00ff00ff00ff00ffull) << 8);
    x = ((x >> 16) & 0x0000ffff0000ffffull) | ((x & 0x0000ffff0000ffffull) << 16);
    return (x >> 32) | (x << 32);
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 3200000;
    uint64_t x = 0x9e3779b97f4a7c15ull, acc = 0;

    for (int i = 0; i < iters; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        acc += (uint64_t)popcount_loop(x);
        acc += (uint64_t)popcount_kernighan(x) * 3u;
        acc += parity(x);
        acc ^= reverse(x);
    }
    printf("bits: %llu\n", (unsigned long long)acc);
    return 0;
}
