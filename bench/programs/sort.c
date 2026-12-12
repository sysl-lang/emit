// Quicksort over an array filled by a linear congruential generator, finished by insertion sort on
// short runs: compares, swaps through pointers, recursion.
#include <stdio.h>
#include <stdlib.h>

#define COUNT 100000

static unsigned data[COUNT];

static void insertion(unsigned *v, int n) {
    for (int i = 1; i < n; i++) {
        unsigned x = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
}

static void swap(unsigned *p, unsigned *q) {
    unsigned t = *p;
    *p = *q;
    *q = t;
}

static void quick(unsigned *v, int n) {
    while (n > 16) {
        unsigned pivot = v[n / 2];
        int i = 0, j = n - 1;
        for (;;) {
            while (v[i] < pivot)
                i++;
            while (v[j] > pivot)
                j--;
            if (i >= j)
                break;
            swap(&v[i], &v[j]);
            i++;
            j--;
        }
        quick(v, j + 1);
        v += j + 1;
        n -= j + 1;
    }
    insertion(v, n);
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 36;
    unsigned sum = 0, seed = 7;

    for (int it = 0; it < iters; it++) {
        for (int i = 0; i < COUNT; i++) {
            seed = seed * 1664525u + 1013904223u;
            data[i] = seed >> 8;
        }
        quick(data, COUNT);
        for (int i = 1; i < COUNT; i++)
            if (data[i - 1] > data[i]) {
                printf("sort: out of order at %d\n", i);
                return 1;
            }
        for (int i = 0; i < COUNT; i += 97)
            sum = sum * 31u + data[i];
    }
    printf("sort: %u\n", sum);
    return 0;
}
