// needs: i64 float double
// IEEE binary64 as `double`: the four operations with their roundings, comparisons including NaN's and
// the two zeros, conversions to and from 32- and 64-bit integers at the edges, conversion to and from
// `float` where it is a feature too, and results written as their bits.

#include "conform.h"

static volatile double ds[] = {0.0, -0.0, 1.0, -1.5, 3.25, 0.1, 1e300, 1e-300, 9007199254740992.0, 2.5};
static volatile int64_t ls[] = {0, 1, -1, 9007199254740993, -0x7fffffffffffffff - 1, 0x7fffffffffffffff};
static volatile int32_t is[] = {0, -1, 2147483647, -2147483647 - 1};

static uint64_t bits(double d) {
    union {
        double d;
        uint64_t u;
    } u;
    u.d = d;
    return u.u;
}

int main(void) {
    uint64_t h = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            double a = ds[i];
            double b = ds[j];
            h = h * 31u + bits(a + b);
            h = h * 31u + bits(a - b);
            h = h * 31u + bits(a * b);
            if (b != 0.0)
                h = h * 31u + bits(a / b);
            h = h * 31u + (uint64_t)((a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3);
        }
    }
    show_x64("ops", h);
    show_x64("0.1*3", bits(ds[5] * 3.0));
    show_x64("1/3", bits(ds[2] / 3.0));
    show_x64("-0", bits(ds[1]));
    show_x64("big*big", bits(ds[6] * ds[6]));
    show_x64("tiny*tiny", bits(ds[7] * ds[7]));
    double nan = ds[0] / ds[0];
    show("nan==nan", nan == nan);
    show("nan>=0", nan >= ds[0]);
    show("0==-0", ds[0] == ds[1]);
    show_x64("2^53+1", (uint64_t)(int64_t)(ds[8] + 1.0));
    show("(int)-1.5", (int32_t)ds[3]);
    show("(int)2.5", (int32_t)ds[9]);
    for (int i = 0; i < 6; i++)
        show_x64("from i64", bits((double)ls[i]));
    for (int i = 0; i < 4; i++)
        show_x64("from i32", bits((double)is[i]));
    show_x64("from u64 max", bits((double)(uint64_t)ls[2]));
    show_x64("to u64", (uint64_t)(ds[8] * 1024.0));
    show_x64("to i64 neg", (uint64_t)(int64_t)(-ds[8]));
    float f = (float)ds[5];
    show_x64("double->float->double", bits((double)f));
    return (int)(h >> 57);
}
