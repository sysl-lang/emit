// Recursion: a doubly recursive Fibonacci, mutual recursion, a recursive function whose locals must
// survive the calls it makes, Ackermann's function at small arguments, and the towers of Hanoi.

#include "conform.h"

static volatile int seed = 15;

static int fib(int n) {
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static int is_odd(int n);

static int is_even(int n) {
    return n == 0 ? 1 : is_odd(n - 1);
}

static int is_odd(int n) {
    return n == 0 ? 0 : is_even(n - 1);
}

// Each level holds four locals across two calls.
static uint32_t keep(int depth, uint32_t a) {
    if (depth == 0)
        return a;
    uint32_t b = a * 3u + 1u;
    uint32_t c = a ^ 0x5au;
    uint32_t d = keep(depth - 1, b);
    uint32_t e = keep(depth - 1, c);
    return d + e * 7u + b + c + (uint32_t)depth;
}

static int ack(int m, int n) {
    if (m == 0)
        return n + 1;
    if (n == 0)
        return ack(m - 1, 1);
    return ack(m - 1, ack(m, n - 1));
}

static int moves;
static uint32_t trace;

static void hanoi(int n, int from, int to, int via) {
    if (n == 0)
        return;
    hanoi(n - 1, from, via, to);
    moves++;
    trace = trace * 5u + (uint32_t)(from * 3 + to);
    hanoi(n - 1, via, to, from);
}

int main(void) {
    show("fib", fib(seed));
    show("even 37", is_even(seed + 22));
    show("odd 37", is_odd(seed + 22));
    show_x("keep", keep(seed - 7, 1u));
    show("ack 2 3", ack(2, seed - 12));
    show("ack 3 3", ack(3, seed - 12));
    hanoi(seed - 7, 0, 2, 1);
    show("hanoi moves", moves);
    show_x("hanoi trace", trace);
    return fib(seed) & 0xff;
}
