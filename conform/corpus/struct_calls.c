// Small functions taking and giving structs, and functions called from one place, which an optimiser may
// write where they are called: a callee's copy of a struct is its own, a result may be written over an
// argument, a frame is a call's own at every depth, and what a callee does only on some path it does only
// there.

#include "conform.h"

struct v3 {
    int16_t x, y, z;
};

struct mixed {
    uint8_t tag;
    int16_t small;
    uint32_t mid;
    uint8_t bytes[5];
};

static struct v3 add(struct v3 a, struct v3 b) {
    struct v3 r = { (int16_t)(a.x + b.x), (int16_t)(a.y + b.y), (int16_t)(a.z + b.z) };
    return r;
}

static struct v3 scale(struct v3 a, int16_t k) {
    a.x = (int16_t)(a.x * k);
    a.y = (int16_t)(a.y * k);
    a.z = (int16_t)(a.z * k);
    return a;
}

static struct v3 turn(struct v3 a) {
    struct v3 r;
    r.x = a.y;
    r.y = a.z;
    r.z = a.x;
    return r;
}

static void show_v3(const char *label, struct v3 v) {
    show(label, v.x);
    show(label, v.y);
    show(label, v.z);
}

// The state goes round a loop in structs, each result written over an argument.
static void compose(void) {
    struct v3 p = { 1, 2, 3 }, v = { 7, 5, 11 };

    for (int i = 0; i < 6; i++) {
        struct v3 old = p;
        p = add(scale(turn(p), 3), v);
        v = scale(turn(v), (int16_t)(i & 3));
        v = add(v, old);
        p.x &= 255;
        p.y &= 255;
        p.z &= 255;
        v.x &= 255;
        v.y &= 255;
        v.z &= 255;
    }

    show_v3("p", p);
    show_v3("v", v);
}

static struct mixed step(struct mixed r, int16_t k) {
    struct mixed out = r;
    out.tag = (uint8_t)(r.tag * 5u + 1u);
    out.small = (int16_t)(r.small ^ k);
    out.mid = r.mid + r.tag;
    for (int i = 0; i < 5; i++)
        out.bytes[i] = (uint8_t)(r.bytes[4 - i] + k);
    r.mid = 0;
    return out;
}

static uint32_t fold(struct mixed r) {
    uint32_t s = r.tag + (uint32_t)(uint16_t)r.small * 257u + r.mid * 65537u;
    for (int i = 0; i < 5; i++)
        s = s * 31u + r.bytes[i];
    return s;
}

static void swapped(void) {
    struct mixed a = { 1, 2, 3, { 1, 2, 3, 4, 5 } }, b = { 9, -8, 7, { 9, 8, 7, 6, 5 } };
    uint32_t acc = 0;

    for (int16_t i = 0; i < 9; i++) {
        struct mixed t = a;
        a = step(b, i);
        b = t;
        if (i & 1) {
            struct mixed u = a;
            a = b;
            b = u;
        }
        acc = (acc ^ fold(a)) * 33u;
    }

    show_x("acc", acc);
    show("tag", b.tag);
}

// Called from one place, in a function that calls itself: its array is one level's own.
static int16_t gather(const int16_t *up, int16_t n) {
    int16_t local[4];

    for (int i = 0; i < 4; i++)
        local[i] = (int16_t)(n * 10 + i + (up ? up[i] : 0));

    int16_t s = 0;
    for (int i = 0; i < 4; i++)
        s = (int16_t)(s + local[i]);
    return s;
}

static int16_t depth(const int16_t *up, int16_t n) {
    int16_t mine[4] = { n, (int16_t)(n + 1), (int16_t)(n + 2), (int16_t)(n + 3) };

    if (n == 0)
        return gather(up, n);

    int16_t below = depth(mine, (int16_t)(n - 1));

    // `mine` is as it was, whatever the levels below wrote in theirs.
    return (int16_t)(below + mine[0] + mine[3]);
}

// Divides only where it may, and leaves early.
static int16_t careful(int16_t a, int16_t b, int16_t mode) {
    if (mode == 0)
        return -1;
    if (b == 0)
        return -2;
    return (int16_t)(a / b);
}

static int counter;

// Every read of a volatile parameter's memory stays, and the count of its calls is exact.
static int16_t noted(volatile int16_t v) {
    counter++;
    return (int16_t)(v + v);
}

// The address of the copy is not the address of the argument.
static int same(struct v3 a, const struct v3 *b) {
    a.x++;
    return &a == b || a.x == b->x;
}

int main(void) {
    compose();
    swapped();
    show("depth", depth(0, 5));

    for (int16_t i = 0; i < 4; i++)
        show("careful", careful(100, (int16_t)(i - 1), (int16_t)(i & 1)));

    int16_t n = 0;
    for (int16_t i = 0; i < 3; i++)
        n = (int16_t)(n + noted(i));
    show("noted", n);
    show("counter", counter);

    struct v3 one = { 1, 2, 3 };
    show("same", same(one, &one));
    show_v3("one", one);
    return 0;
}
