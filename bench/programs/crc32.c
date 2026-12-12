// CRC-32 (IEEE 802.3, reflected, polynomial 0xEDB88320) two ways over the same buffer: bit at a time,
// and through a 256-entry table built at start.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define SIZE 16384

static uint8_t buffer[SIZE];
static uint32_t table[256];

static uint32_t crc_bitwise(const uint8_t *p, int n) {
    uint32_t crc = 0xffffffffu;
    for (int i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static void make_table(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++)
            c = (c & 1u) ? (c >> 1) ^ 0xedb88320u : c >> 1;
        table[i] = c;
    }
}

static uint32_t crc_table(const uint8_t *p, int n) {
    uint32_t crc = 0xffffffffu;
    for (int i = 0; i < n; i++)
        crc = table[(crc ^ p[i]) & 0xffu] ^ (crc >> 8);
    return ~crc;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 1200;
    uint32_t seed = 1, sum = 0;

    make_table();
    for (int it = 0; it < iters; it++) {
        for (int i = 0; i < SIZE; i++) {
            seed = seed * 1103515245u + 12345u;
            buffer[i] = (uint8_t)(seed >> 16);
        }
        uint32_t a = crc_bitwise(buffer, SIZE);
        uint32_t b = crc_table(buffer, SIZE);
        if (a != b) {
            printf("crc32: the two disagree, %u and %u\n", a, b);
            return 1;
        }
        sum = sum * 31u + a;
    }
    printf("crc32: %u\n", sum);
    return 0;
}
