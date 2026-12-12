// N-queens by backtracking over bit masks: recursion, and, or, negation and shifts.
#include <stdio.h>
#include <stdlib.h>

static int solve(unsigned all, unsigned cols, unsigned left, unsigned right) {
    if (cols == all)
        return 1;
    int count = 0;
    unsigned free = all & ~(cols | left | right);
    while (free) {
        unsigned bit = free & (0u - free);
        free ^= bit;
        count += solve(all, cols | bit, ((left | bit) << 1) & all, (right | bit) >> 1);
    }
    return count;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 3;
    unsigned sum = 0;

    for (int it = 0; it < iters; it++)
        for (int n = 4; n <= 13; n++)
            sum = sum * 31u + (unsigned)solve((1u << n) - 1u, 0, 0, 0);
    printf("queens: %u\n", sum);
    return 0;
}
