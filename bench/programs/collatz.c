// The longest Collatz chain below a bound: a data-dependent branch, a halving and a 3n + 1 in 64 bits.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int steps(uint64_t n) {
    int s = 0;
    while (n != 1) {
        n = (n & 1u) ? 3u * n + 1u : n >> 1;
        s++;
    }
    return s;
}

int main(int argc, char **argv) {
    int bound = argc > 1 ? atoi(argv[1]) : 1000000;
    int best = 0, best_at = 1;
    unsigned sum = 0;

    for (int i = 1; i < bound; i++) {
        int s = steps((uint64_t)i);
        sum += (unsigned)s;
        if (s > best) {
            best = s;
            best_at = i;
        }
    }
    printf("collatz: %d at %d, %u\n", best, best_at, sum);
    return 0;
}
