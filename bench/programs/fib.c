// Recursive Fibonacci: call and return, a compare and two adds per call.
#include <stdio.h>
#include <stdlib.h>

static int fib(int n) {
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 8;
    unsigned sum = 0;

    for (int i = 0; i < iters; i++)
        sum = sum * 31u + (unsigned)fib(32 + i % 3);
    printf("fib: %u\n", sum);
    return 0;
}
