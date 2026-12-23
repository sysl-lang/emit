// `case` and `default` labels inside the statements nested in their `switch`: Duff's device, and a label
// in every kind of statement, with the `break` and `continue` written there. A jump past a declaration
// into its scope leaves the object there without its initializer, so each such object is assigned before
// it is read. Valid in every edition of C.

#include "conform.h"

// -- Duff's device ------------------------------------------------------------------------------------

static uint8_t from[40], to[40];

static void duff(uint8_t *d, const uint8_t *s, int count) {
    int n = (count + 7) / 8;
    switch (count % 8) {
    case 0:
        do {
            *d++ = *s++;
    case 7:
            *d++ = *s++;
    case 6:
            *d++ = *s++;
    case 5:
            *d++ = *s++;
    case 4:
            *d++ = *s++;
    case 3:
            *d++ = *s++;
    case 2:
            *d++ = *s++;
    case 1:
            *d++ = *s++;
        } while (--n > 0);
    }
}

// How many bytes of `to` a copy of `count` got right, and 100 more for each byte past it that changed.
static int copied(int count) {
    int good = 0;
    for (int i = 0; i < 40; i++)
        to[i] = 0xee;
    duff(to, from, count);
    for (int i = 0; i < count; i++)
        good += to[i] == from[i];
    for (int i = count; i < 40; i++)
        good += to[i] == 0xee ? 0 : 100;
    return good;
}

// -- one label in each kind of statement --------------------------------------------------------------

static int in_if(int x, int c) {
    int r = 0;
    switch (x) {
        if (c) {
        case 0:
            r += 1;
        } else {
        case 1:
            r += 20;
        default:
            r += 300;
        }
        r += 4000;
    }
    return r;
}

static int in_while(int x) {
    int r = 0, i = 0;
    switch (x) {
    case 0:
        while (i < 3) {
            r += 10;
    case 1:
            r += 1;
            i++;
        }
        r += 100;
        break;
    default:
        r = 7;
    }
    return r;
}

// Entered in the middle, a `for` skips its first clause and its first test, and still runs its step.
static int in_for(int x) {
    int r = 0, i = 5;
    switch (x) {
    case 0:
        for (i = 0; i < 7; i++) {
            r += 10;
    case 1:
            r += 1;
        }
    }
    return r * 10 + i;
}

// A loop over the whole of a nested loop, and a label two loops down.
static int in_two_loops(int x) {
    int r = 0, i = 1, j = 1;
    switch (x) {
    case 0:
        for (i = 0; i < 3; i++) {
            r += 100;
            for (j = 0; j < 3; j++) {
                r += 10;
    case 1:
                r += 1;
            }
        }
    }
    return r;
}

static int past_initializers(int x) {
    int r = 0;
    switch (x) {
        int a = 50;
    case 0:
        a = 3;
        r += a;
        {
            int b = 60;
            r += b;
    case 1:
            b = 4;
            r += b;
        }
    }
    return r;
}

// -- `break` and `continue` ---------------------------------------------------------------------------

// The `break` leaves the inner loop, not the `switch`; the second one leaves the `switch`.
static int breaks(int x) {
    int r = 0;
    switch (x) {
    case 0:
        for (;;) {
            r += 1;
    case 1:
            r += 10;
            if (r > 25)
                break;
        }
        r += 100;
        if (x)
            break;
        r += 1000;
    }
    return r;
}

// `continue` in the loop the label is in, and then in the loop around the `switch`.
static int continues(int n) {
    int r = 0;
    for (int k = 0; k < n; k++) {
        int i = 0;
        switch (k & 3) {
        case 0:
            while (i < 4) {
        case 1:
                i++;
                if (i == 2)
                    continue;
        case 2:
                r += i + 1;
            }
            if (k > 4)
                continue;
            r += 1000;
            break;
        case 3:
            continue;
        }
        r += 10000;
    }
    return r;
}

static int returns(int x) {
    switch (x) {
    case 0:
        do {
            if (x) {
    case 1:
                return 11;
            }
            x = 5;
    default:
            x--;
        } while (x > 2);
    }
    return x;
}

// -- a `switch` in a `switch` -------------------------------------------------------------------------

// Each owns its labels: the inner `case 1` and `default` are not the outer's, whatever is around them.
static int inner_owns(int x, int y) {
    int r = 0;
    switch (x) {
    case 0:
        while (r < 100) {
            switch (y) {
            case 1:
                do {
                    r += 1;
            default:
                    r += 10;
                } while (r < 30);
                break;
            case 2:
                r += 40;
            }
    case 1:
            r += 5;
        }
    default:
        r += 1000;
    }
    return r;
}

// A loop no label enters, inside one that a label does.
static int plain_inside(int x) {
    int r = 0, i = 0;
    switch (x) {
    case 0:
        while (i < 3) {
            for (int j = 0; j < 4; j++) {
                if (j == 1)
                    continue;
                if (j == 3)
                    break;
                r += j + 1;
            }
    case 1:
            r += 10;
            i++;
        }
    }
    return r;
}

// -- with `goto` --------------------------------------------------------------------------------------

static int with_goto(int x) {
    int r = 0, i = 0;
again:
    switch (x) {
    case 0:
        while (i < 3) {
            r += 1;
    case 1:
            i++;
            r += 10;
            if (r > 40)
                goto out;
        }
        x = 1;
        i = 1;
        goto again;
    }
out:
    return r * 10 + i;
}

int main(void) {
    for (int i = 0; i < 40; i++)
        from[i] = (uint8_t)(i * 7 + 1);
    for (int n = 1; n <= 40; n++)
        if (copied(n) != n)
            show("duff", n);
    show("copied", copied(33));
    show("last", to[32]);

    for (int x = 0; x < 3; x++) {
        show("if", in_if(x, 1) + in_if(x, 0));
        show("while", in_while(x));
        show("for", in_for(x));
        show("two", in_two_loops(x));
        show("past", past_initializers(x));
        show("breaks", breaks(x));
        show("returns", returns(x));
        for (int y = 0; y < 3; y++)
            show("inner", inner_owns(x, y));
        show("plain", plain_inside(x));
        show("goto", with_goto(x));
    }
    show("minus", returns(-1));
    show_x("continues", (uint32_t)continues(3));
    return 0;
}
