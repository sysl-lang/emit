// Small local arrays indexed only by constants: a 4-lane rolling hash and a 3x3 matrix product written
// out element by element, and a byte array viewed through a union as one word.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

union word {
    uint32_t w;
    uint8_t b[4];
};

static uint32_t mix4(uint32_t seed) {
    uint32_t h[4];
    h[0] = seed;
    h[1] = seed ^ 0x9e3779b9u;
    h[2] = seed * 0x85ebca6bu;
    h[3] = seed + 0xc2b2ae35u;
    h[0] += h[3];
    h[1] ^= h[0] >> 7;
    h[2] += h[1] << 3;
    h[3] ^= h[2] >> 11;
    return h[0] ^ h[1] ^ h[2] ^ h[3];
}

static int32_t mat3(int32_t s) {
    int32_t a[9], b[9], c[9];
    a[0] = s; a[1] = s + 1; a[2] = s + 2;
    a[3] = s - 1; a[4] = s * 2; a[5] = 3;
    a[6] = 7; a[7] = s & 15; a[8] = s >> 2;
    b[0] = 1; b[1] = s; b[2] = 0;
    b[3] = s & 7; b[4] = 1; b[5] = s;
    b[6] = 2; b[7] = 0; b[8] = 1;
    c[0] = a[0] * b[0] + a[1] * b[3] + a[2] * b[6];
    c[1] = a[0] * b[1] + a[1] * b[4] + a[2] * b[7];
    c[2] = a[0] * b[2] + a[1] * b[5] + a[2] * b[8];
    c[3] = a[3] * b[0] + a[4] * b[3] + a[5] * b[6];
    c[4] = a[3] * b[1] + a[4] * b[4] + a[5] * b[7];
    c[5] = a[3] * b[2] + a[4] * b[5] + a[5] * b[8];
    c[6] = a[6] * b[0] + a[7] * b[3] + a[8] * b[6];
    c[7] = a[6] * b[1] + a[7] * b[4] + a[8] * b[7];
    c[8] = a[6] * b[2] + a[7] * b[5] + a[8] * b[8];
    return c[0] - c[1] + c[2] - c[3] + c[4] - c[5] + c[6] - c[7] + c[8];
}

static uint32_t bytes(uint32_t x) {
    union word u;
    u.w = x;
    u.b[1] = (uint8_t)(u.b[0] + u.b[3]);
    u.b[2] ^= 0x5a;
    return u.w;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 3000000;
    uint32_t acc = 1;

    for (int i = 0; i < iters; i++) {
        acc = mix4(acc + (uint32_t)i);
        acc += (uint32_t)mat3((int32_t)(acc & 1023));
        acc = bytes(acc);
    }
    printf("smallarr: %u\n", acc);
    return 0;
}
