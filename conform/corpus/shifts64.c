// needs: i64
// Shifts at 64 bits by every amount from 0 to 63: left, logical right and arithmetic right, by amounts
// known only when the program runs, and by the constants at the edges.

#include "conform.h"

static volatile uint64_t v = 0xa5c3e1870f1e2d3cu;
static volatile int64_t n = -0x5a3c1e78f0e1d2c4;
static volatile int amount = 63;

int main(void) {
    uint64_t h = 0;
    for (int s = 0; s < 64; s++) {
        h = h * 131u + (v << s);
        h = h * 131u + (v >> s);
        h = h * 131u + (uint64_t)(n >> s);
    }
    show_x64("64", h);
    show_x64("<<0", v << 0);
    show_x64("<<63", v << 63);
    show_x64(">>63", v >> 63);
    show_x64("s>>63", (uint64_t)(n >> 63));
    show_x64("s>>32", (uint64_t)(n >> 32));
    show_x64("<<32", v << 32);
    show_x64(">>32", v >> 32);
    show_x64("<<amount", v << amount);
    show_x64("s>>amount", (uint64_t)(n >> amount));
    show_x64("<<(amount-31)", v << (amount - 31));
    show_x64("s>>(amount-32)", (uint64_t)(n >> (amount - 32)));
    return (int)(h >> 58);
}
