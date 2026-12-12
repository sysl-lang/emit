// Integer matrix multiply, the textbook triple loop over static two-dimensional arrays.
#include <stdio.h>
#include <stdlib.h>

#define N 96

static int a[N][N], b[N][N], c[N][N];

static void fill(unsigned seed) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            seed = seed * 1103515245u + 12345u;
            a[i][j] = (int)(seed >> 16) % 100 - 50;
            seed = seed * 1103515245u + 12345u;
            b[i][j] = (int)(seed >> 16) % 100 - 50;
        }
}

static void multiply(void) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            int s = 0;
            for (int k = 0; k < N; k++)
                s += a[i][k] * b[k][j];
            c[i][j] = s;
        }
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 360;
    unsigned sum = 0;

    for (int it = 0; it < iters; it++) {
        fill((unsigned)it + 1u);
        multiply();
        for (int i = 0; i < N; i++)
            for (int j = 0; j < N; j++)
                sum = sum * 31u + (unsigned)c[i][j];
    }
    printf("matmul: %u\n", sum);
    return 0;
}
