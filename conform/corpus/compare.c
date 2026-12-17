// Comparisons at 8, 16 and 32 bits, signed and unsigned, at and around every boundary: each of the six
// relations, as a value and as a branch, so both the set and the jump forms are made.

#include "conform.h"

static volatile int32_t s32s[] = {-2147483647 - 1, -2147483647, -65536, -1, 0, 1, 65535, 2147483646, 2147483647};
static volatile uint32_t u32s[] = {0, 1, 2, 0x7fffffffu, 0x80000000u, 0xfffffffeu, 0xffffffffu};
static volatile int16_t s16s[] = {-32768, -32767, -1, 0, 1, 32766, 32767};
static volatile uint16_t u16s[] = {0, 1, 32767, 32768, 65534, 65535};
static volatile int8_t s8s[] = {-128, -127, -1, 0, 1, 126, 127};
static volatile uint8_t u8s[] = {0, 1, 127, 128, 254, 255};

// The six relations of `a` and `b` as six bits.
#define BITS(a, b) (((a) < (b)) | ((a) <= (b)) << 1 | ((a) > (b)) << 2 | ((a) >= (b)) << 3 | ((a) == (b)) << 4 | ((a) != (b)) << 5)

// The same six as branches.
#define BRANCHES(a, b, r)    \
    do {                     \
        r = 0;               \
        if ((a) < (b))       \
            r |= 1;          \
        if ((a) <= (b))      \
            r |= 2;          \
        if ((a) > (b))       \
            r |= 4;          \
        if ((a) >= (b))      \
            r |= 8;          \
        if ((a) == (b))      \
            r |= 16;         \
        if (!((a) == (b)))   \
            r |= 32;         \
    } while (0)

static uint32_t mix(uint32_t h, int bits, int branches) {
    if (bits != branches) {
        put_str("bits and branches disagree\n");
    }
    return h * 67u + (uint32_t)bits;
}

int main(void) {
    uint32_t h = 0;
    int r;
    for (int i = 0; i < 9; i++)
        for (int j = 0; j < 9; j++) {
            BRANCHES(s32s[i], s32s[j], r);
            h = mix(h, BITS(s32s[i], s32s[j]), r);
        }
    show_x("s32", h);
    h = 0;
    for (int i = 0; i < 7; i++)
        for (int j = 0; j < 7; j++) {
            BRANCHES(u32s[i], u32s[j], r);
            h = mix(h, BITS(u32s[i], u32s[j]), r);
        }
    show_x("u32", h);
    h = 0;
    for (int i = 0; i < 7; i++)
        for (int j = 0; j < 7; j++) {
            BRANCHES(s16s[i], s16s[j], r);
            h = mix(h, BITS(s16s[i], s16s[j]), r);
        }
    show_x("s16", h);
    h = 0;
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++) {
            BRANCHES(u16s[i], u16s[j], r);
            h = mix(h, BITS(u16s[i], u16s[j]), r);
        }
    show_x("u16", h);
    h = 0;
    for (int i = 0; i < 7; i++)
        for (int j = 0; j < 7; j++) {
            BRANCHES(s8s[i], s8s[j], r);
            h = mix(h, BITS(s8s[i], s8s[j]), r);
        }
    show_x("s8", h);
    h = 0;
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++) {
            BRANCHES(u8s[i], u8s[j], r);
            h = mix(h, BITS(u8s[i], u8s[j]), r);
        }
    show_x("u8", h);

    // Against constants, which a selector may fold into the comparison.
    show("s32<0", s32s[3] < 0);
    show("s32>=0", s32s[4] >= 0);
    show("u32>7fffffff", u32s[4] > 0x7fffffffu);
    show("u32==max", u32s[6] == 0xffffffffu);
    show("s32>-2", s32s[3] > -2);
    show("s16<-32767", s16s[0] < -32767);
    show("u8>=128", u8s[3] >= 128);
    return (int)(h & 0x7f);
}
