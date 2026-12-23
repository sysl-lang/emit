// needs: i64
// Counted loops whose test is made at another width or in the other signedness than their counter's, so
// the comparison reads an extension or a cut of the counter: up and down, from a value known only when
// the program runs, at the ends of a type, and one loop inside another.

#include "conform.h"

static volatile int32_t one = 1;
static volatile int16_t half = -3;
static volatile uint8_t byte = 250;
static volatile int64_t least = INT64_MIN;

// The counter starts as one less than the argument and is compared with an unsigned long constant.
static int32_t below_two(int32_t n) {
    n--;
    while (n < 2ULL)
        n++;
    return n - 2;
}

static int32_t up_signed(int32_t n, int64_t limit) {
    int32_t turns = 0;
    for (int32_t i = -n; i < limit; i++)
        turns += i;
    return turns;
}

static uint32_t up_unsigned(uint32_t n, uint64_t limit) {
    uint32_t turns = 0;
    for (uint32_t i = ~n; i < limit; i++)
        turns++;
    return turns;
}

static int32_t up_short(int16_t n, int32_t limit) {
    int32_t turns = 0;
    for (int16_t i = n; i <= limit; i++)
        turns = turns * 3 + i;
    return turns;
}

// The counter wraps to 0 before its extension meets the limit.
static uint32_t up_byte(uint8_t n, uint32_t limit) {
    uint32_t turns = 0;
    for (uint8_t i = n; i != limit; i++)
        turns++;
    return turns;
}

static int32_t down_signed(int32_t n, int64_t limit) {
    int32_t turns = 0;
    for (int32_t i = n; i > limit; i--)
        turns = turns * 3 + i;
    return turns;
}

static uint32_t down_unsigned(uint32_t n) {
    uint32_t turns = 0;
    for (uint32_t i = n; i >= 2ULL; i--)
        turns++;
    return turns;
}

// The test reads the low half of the counter.
static uint32_t cut(uint64_t n, uint32_t limit) {
    uint32_t turns = 0;
    for (uint64_t i = n; (uint32_t)i < limit; i++)
        turns++;
    return turns;
}

static int32_t nested(int32_t n) {
    uint32_t h = 0;
    for (int32_t i = n - 1; i < 4ULL; i++)
        for (int16_t k = (int16_t)i; k < 6LL; k++)
            h = h * 5u + (uint32_t)(i - k);
    return (int32_t)h;
}

// The first value is the least of its type, which nothing is one step below.
static int32_t from_least(void) {
    int32_t turns = 0;
    for (int64_t i = INT64_MIN; i < INT64_MIN + 5; i++)
        turns++;
    for (int64_t i = least; i <= INT64_MIN + 2; i++)
        turns += 10;
    return turns;
}

int main(void) {
    show("below 1", below_two(one));
    show("below 2", below_two(one + 1));
    show("below 9", below_two(one + 8));
    show("below 0", below_two(one - 1));
    show("up", up_signed(one + 3, one + 6));
    show("up none", up_signed(one, one - 5));
    show("up unsigned", (int32_t)up_unsigned(~(uint32_t)one, 9));
    show("up past", (int32_t)up_unsigned((uint32_t)one, 9));
    show("up short", up_short(half, one + 2));
    show("up byte", (int32_t)up_byte(byte, (uint32_t)one + 1));
    show("down", down_signed(one + 5, half));
    show("down none", down_signed(one - 5, half));
    show("down unsigned", (int32_t)down_unsigned((uint32_t)one + 6));
    show("cut", (int32_t)cut(0x700000003u - (uint64_t)one, 8));
    show("nested", nested(one));
    show("least", from_least());
    return 0;
}
