// The sieve of Eratosthenes over a static byte array: strided stores and a counting scan.
#include <stdio.h>
#include <stdlib.h>

#define LIMIT 1000000

static unsigned char composite[LIMIT + 1];

static int sieve(int limit) {
    int count = 0;

    for (int i = 0; i <= limit; i++)
        composite[i] = 0;
    for (int i = 2; i * i <= limit; i++)
        if (!composite[i])
            for (int j = i * i; j <= limit; j += i)
                composite[j] = 1;
    for (int i = 2; i <= limit; i++)
        if (!composite[i])
            count++;
    return count;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 90;
    unsigned sum = 0;

    for (int i = 0; i < iters; i++)
        sum = sum * 31u + (unsigned)sieve(LIMIT - i);
    printf("sieve: %u\n", sum);
    return 0;
}
