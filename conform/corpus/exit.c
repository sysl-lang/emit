// A program ended by `exit` from a call three deep, its status not `main`'s: what it wrote before is
// all there, and nothing after the call runs.

#include "conform.h"

void exit(int status);

static volatile int depth = 3;

static void down(int n) {
    putchar('0' + n);
    if (n == 0) {
        put_nl();
        exit(42 + depth);
    }
    down(n - 1);
    put_str("not reached\n");
}

int main(void) {
    put_str("going down: ");
    down(depth);
    return 1;
}
