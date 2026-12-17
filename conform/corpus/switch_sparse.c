// A sparse `switch`, which a back end lowers to a search: negative cases, cases far apart, the 32-bit
// extremes as cases, a value between every two cases, and a `switch` with only a default.

#include "conform.h"

static volatile int32_t probe[] = {-2147483647 - 1, -100000, -1000, -1, 0, 1, 99, 100, 101, 1000, 4096, 65535,
                                   65536, 1000000, 2147483647, 7};

static int sparse(int32_t x) {
    switch (x) {
    case -2147483647 - 1:
        return 1;
    case -100000:
        return 2;
    case -1:
        return 3;
    case 100:
        return 4;
    case 1000:
        return 5;
    case 4096:
        return 6;
    case 65536:
        return 7;
    case 1000000:
        return 8;
    case 2147483647:
        return 9;
    default:
        return 0;
    }
}

static int only_default(int32_t x) {
    int r = 5;
    switch (x) {
    default:
        r += 1;
    }
    return r;
}

static int no_default(int32_t x) {
    int r = 0;
    switch (x) {
    case 7:
        r = 70;
        break;
    case 99:
        r = 990;
        break;
    }
    return r;
}

int main(void) {
    int code = 0;
    for (int i = 0; i < 16; i++) {
        int s = sparse(probe[i]);
        putchar('0' + s);
        code = code * 7 + s + only_default(probe[i]) + no_default(probe[i]);
        code &= 0xfff;
    }
    put_nl();
    show("code", code);
    return code & 0x7f;
}
