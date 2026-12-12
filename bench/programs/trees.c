// Binary trees in the style of the benchmarks game: complete trees built from a static pool of
// structs, walked recursively through their pointers, and dropped by resetting the pool.
#include <stdio.h>
#include <stdlib.h>

struct node {
    struct node *left, *right;
    int value;
};

#define POOL (1 << 21)

static struct node pool[POOL];
static int used;

static struct node *make(int depth, int value) {
    struct node *n = &pool[used++];
    n->value = value;
    if (depth > 0) {
        n->left = make(depth - 1, 2 * value - 1);
        n->right = make(depth - 1, 2 * value);
    } else {
        n->left = 0;
        n->right = 0;
    }
    return n;
}

static int check(const struct node *n) {
    if (!n->left)
        return n->value;
    return n->value + check(n->left) - check(n->right);
}

static int count(const struct node *n) {
    return n ? 1 + count(n->left) + count(n->right) : 0;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 60;
    unsigned sum = 0;

    for (int it = 0; it < iters; it++)
        for (int depth = 4; depth <= 18; depth += 2) {
            used = 0;
            struct node *t = make(depth, it + depth);
            sum = sum * 31u + (unsigned)check(t);
            sum = sum * 31u + (unsigned)count(t);
        }
    printf("trees: %u\n", sum);
    return 0;
}
