// needs: float
// IEEE binary32: the four operations with their roundings, comparisons including NaN's unordered ones
// and the two zeros, conversions to and from integers at the edges, and results written as their bits,
// so a wrong bit shows.

#include "conform.h"

static volatile float fs[] = {0.0f, -0.0f, 1.0f, -1.5f, 3.25f, 0.1f, 1e30f, 1e-30f, 16777216.0f, 2.5f};
static volatile int32_t is[] = {0, 1, -1, 16777217, -2147483647 - 1, 2147483647, 1000000};

static uint32_t bits(float f) {
    union {
        float f;
        uint32_t u;
    } u;
    u.f = f;
    return u.u;
}

int main(void) {
    uint32_t h = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            float a = fs[i];
            float b = fs[j];
            h = h * 31u + bits(a + b);
            h = h * 31u + bits(a - b);
            h = h * 31u + bits(a * b);
            if (b != 0.0f)
                h = h * 31u + bits(a / b);
            h = h * 31u + (uint32_t)((a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3);
        }
    }
    show_x("ops", h);
    show_x("0.1+0.2", bits(fs[5] + fs[5] * 2.0f));
    show_x("1/3", bits(fs[2] / 3.0f));
    show_x("-0", bits(fs[1]));
    show_x("0*-1", bits(fs[0] * -fs[2]));
    show_x("big*big", bits(fs[6] * fs[6]));
    show_x("tiny*tiny", bits(fs[7] * fs[7]));
    float nan = fs[0] / fs[0];
    show("nan==nan", nan == nan);
    show("nan!=nan", nan != nan);
    show("nan<1", nan < fs[2]);
    show("0==-0", fs[0] == fs[1]);
    show("2^24+1", (int32_t)(fs[8] + 1.0f));
    show("(int)-1.5", (int32_t)fs[3]);
    show("(int)2.5", (int32_t)fs[9]);
    show("(int)3.25", (int32_t)fs[4]);
    show("(u8)250.9", (uint8_t)(fs[9] * 100.36f));
    for (int i = 0; i < 7; i++)
        show_x("from int", bits((float)is[i]));
    show_x("from u32 max", bits((float)(uint32_t)is[2]));
    show_x("from u32 big", bits((float)((uint32_t)is[5] + 2u)));
    show("to u32", (int32_t)((uint32_t)(fs[8] * 2.0f) >> 8));
    return (int)(h & 0x7f);
}
