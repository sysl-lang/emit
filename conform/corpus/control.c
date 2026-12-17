// Control flow: if/else chains, `&&` and `||` evaluating only what they must (their side effects
// counted), the conditional operator, `for`, `while` and `do` loops that run zero, one and many times,
// `break` and `continue` in nested loops, and `goto` forward and back.

#include "conform.h"

static volatile int16_t inputs[] = {-5, 0, 3, 7, 12, 100};
static int calls;

static int touch(int v) {
    calls++;
    return v;
}

static int classify(int16_t x) {
    if (x < 0)
        return 1;
    else if (x == 0)
        return 2;
    else if (x < 5)
        return 3;
    else if (x < 10)
        return 4;
    else
        return 5;
}

int main(void) {
    for (int i = 0; i < 6; i++) {
        putchar('0' + classify(inputs[i]));
    }
    put_nl();

    calls = 0;
    int t = 0;
    for (int i = 0; i < 6; i++) {
        if (touch(inputs[i] > 0) && touch(inputs[i] < 10))
            t += 1;
        if (touch(inputs[i] == 0) || touch(inputs[i] > 50))
            t += 10;
    }
    show("and-or", t);
    show("calls", calls);

    int sel = 0;
    for (int i = 0; i < 6; i++)
        sel = sel * 3 + (inputs[i] > 5 ? 2 : inputs[i] < 0 ? 0 : 1);
    show("cond", sel);

    int zero = 0;
    for (int i = 0; i < inputs[1]; i++)
        zero++;
    while (zero > 100)
        zero--;
    show("zero-trip", zero);

    int once = 0;
    do {
        once++;
    } while (once < inputs[1]);
    show("do-once", once);

    int pairs = 0;
    for (int i = 0; i < 10; i++) {
        if (i == 7)
            break;
        if (i % 2)
            continue;
        for (int j = 0; j < 10; j++) {
            if (j > i)
                break;
            if (j == 1)
                continue;
            pairs = pairs * 2 + j + 1;
            pairs &= 0x1fff;
        }
    }
    show("nested", pairs);

    int n = 0;
    int k = 0;
back:
    n += k;
    k++;
    if (k < 10)
        goto back;
    if (n > 40)
        goto done;
    n = -1;
done:
    show("goto", n);

    int w = inputs[5];
    int steps = 0;
    while (w != 1) {
        w = (w % 2) ? 3 * w + 1 : w / 2;
        steps++;
    }
    show("collatz 100", steps);
    return steps + calls;
}
