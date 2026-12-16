// Struct locals of mixed fields copied whole: a record swapped through a temporary, updated field by
// field, and folded into a checksum, the way C code passes small records around.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

struct rec {
    uint8_t tag;
    int16_t small;
    uint32_t mid;
    uint64_t wide;
};

static struct rec step(struct rec r, int32_t k) {
    struct rec out = r;
    out.tag = (uint8_t)(r.tag * 5u + 1u);
    out.small = (int16_t)(r.small ^ (int16_t)k);
    out.mid = r.mid + (uint32_t)k * 3u;
    out.wide = r.wide * 6364136223846793005ull + r.mid;
    return out;
}

static uint64_t fold(struct rec r) {
    return (uint64_t)r.tag + (uint64_t)(uint16_t)r.small * 257u + (uint64_t)r.mid * 65537u + (uint64_t)r.wide;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 3000000;
    struct rec a = { 1, 2, 3, 4 }, b = { 9, -8, 7, 6 };
    uint64_t acc = 0;

    for (int i = 0; i < iters; i++) {
        struct rec t = a;
        a = step(b, i);
        b = t;
        if (i & 1) {
            struct rec u = a;
            a = b;
            b = u;
        }
        acc ^= fold(a) + (acc << 7) + (acc >> 3);
    }
    printf("swap: %llu %u\n", (unsigned long long)acc, (unsigned)b.tag);
    return 0;
}
