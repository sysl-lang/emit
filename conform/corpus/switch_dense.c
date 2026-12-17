// A dense `switch`, which a back end lowers to a table: every case, the values on each side of the
// range, the default, cases that fall through into the next, and a dense switch over `uint8_t`.

#include "conform.h"

static volatile int probe[] = {-2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 30000};

static int dense(int x) {
    int r = 0;
    switch (x) {
    case 0:
        r = 10;
        break;
    case 1:
        r = 11;
        break;
    case 2:
        r = 12;
        /* falls through */
    case 3:
        r += 13;
        break;
    case 4:
    case 5:
        r = 45;
        break;
    case 6:
        r = 16;
        break;
    case 7:
        return 77;
    case 8:
        r = 18;
        break;
    case 9:
        r = 19;
        /* falls through */
    case 10:
        r += 20;
        /* falls through */
    default:
        r += 1;
    }
    return r;
}

static int letters(uint8_t c) {
    switch (c) {
    case 'a': return 1;
    case 'b': return 2;
    case 'c': return 3;
    case 'd': return 4;
    case 'e': return 5;
    case 'f': return 6;
    case 'g': return 7;
    case 'h': return 8;
    }
    return 0;
}

int main(void) {
    int sum = 0;
    for (int i = 0; i < 16; i++) {
        int d = dense(probe[i]);
        put_i32(probe[i]);
        putchar(':');
        put_i32(d);
        putchar(' ');
        sum += d;
    }
    put_nl();
    const char *s = "abcdefghij`";
    int32_t l = 0;
    for (int i = 0; s[i]; i++)
        l = l * 3 + letters((uint8_t)s[i]);
    show("letters", l);
    show("sum", sum);
    return sum & 0xff;
}
