// needs: i64
// GCC's `__sync` builtins: every read-modify-write at 8, 16, 32 and 64 bits, answering the old value
// or the new one and wrapping; both compare-and-swaps, succeeding and failing; the exchanges, the
// release and the fence; and pointer objects, whose operand's address counts bytes, the pointer they
// leave read through afterwards.

#include "conform.h"

static volatile uint32_t seed = 0x9e3779b9u;

#define RMW(x, put, v) \
    put(__sync_fetch_and_add(&x, v)); put(__sync_add_and_fetch(&x, v)); put(__sync_fetch_and_sub(&x, 3)); \
    put(__sync_sub_and_fetch(&x, v)); put(__sync_fetch_and_or(&x, 9)); put(__sync_or_and_fetch(&x, 6)); \
    put(__sync_fetch_and_and(&x, v)); put(__sync_and_and_fetch(&x, 0x5d)); put(__sync_fetch_and_xor(&x, v)); \
    put(__sync_xor_and_fetch(&x, 3)); put(__sync_fetch_and_nand(&x, v)); put(__sync_nand_and_fetch(&x, 5)); put_nl();

#define SWAPS(x, put) \
    x = 5; put_x8(__sync_bool_compare_and_swap(&x, 5, 7)); put(x); put_x8(__sync_bool_compare_and_swap(&x, 5, 9)); put(x); \
    put(__sync_val_compare_and_swap(&x, 7, 11)); put(x); put(__sync_val_compare_and_swap(&x, 7, 13)); put(x); \
    put(__sync_swap(&x, 20)); put(x); put(__sync_lock_test_and_set(&x, 30)); put(x); \
    __sync_lock_release(&x); __sync_synchronize(); put(x); put_nl();

static void put_x64(uint64_t v) {
    put_x32((uint32_t)(v >> 32));
    put_x32((uint32_t)v);
}

static uint8_t a8;
static uint16_t a16;
static uint32_t a32;
static uint64_t a64;
static uint32_t cells[16];
static uint32_t *cursor;

int main(void) {
    a8 = (uint8_t)seed;
    a16 = (uint16_t)seed;
    a32 = seed;
    a64 = (uint64_t)seed << 31;
    RMW(a8, put_x8, (uint8_t)seed)
    RMW(a16, put_x16, (uint16_t)seed)
    RMW(a32, put_x32, seed)
    RMW(a64, put_x64, seed)
    SWAPS(a8, put_x8)
    SWAPS(a16, put_x16)
    SWAPS(a32, put_x32)
    SWAPS(a64, put_x64)

    for (int i = 0; i < 16; i++)
        cells[i] = (uint32_t)i * seed;

    cursor = cells;
    put_x32(*__sync_fetch_and_add(&cursor, (uint32_t *)(4 * sizeof *cursor)));
    put_x32(*__sync_add_and_fetch(&cursor, (uint32_t *)(3 * sizeof *cursor)));
    put_x32(*__sync_sub_and_fetch(&cursor, (uint32_t *)(2 * sizeof *cursor)));
    put_x32(*__sync_val_compare_and_swap(&cursor, cells + 5, cells + 9));
    put_x32(*__sync_swap(&cursor, cells + 15));
    put_x32(*cursor);
    put_nl();
    return 0;
}
