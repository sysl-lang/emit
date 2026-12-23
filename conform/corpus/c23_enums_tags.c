// needs: c23 i64
// C23's enums and tags: a fixed underlying type, enumerators wider than `int`, and a struct or enum
// defined again the same way, in one scope or in an inner one.

#include "conform.h"

// -- fixed underlying types ---------------------------------------------------------------------------

enum tiny : uint8_t;

static enum tiny next_tiny(enum tiny t);

enum tiny : uint8_t { T_LOW = 1, T_HIGH = 254, T_TOP };

static enum tiny next_tiny(enum tiny t) {
    t++;
    return t;
}

enum wide : int64_t { W_NEG = -5000000000LL, W_POS = 5000000000LL };

enum flag : bool { OFF, ON };

static void fixed(void) {
    show("tiny", next_tiny(T_HIGH));
    show("wrap", next_tiny(T_TOP));
    show("size", (int32_t)(sizeof(enum tiny) * 100 + sizeof(T_LOW) * 10 + sizeof(enum flag)));
    show("pick", _Generic(T_LOW, enum tiny: 1, default: 2));
    show_x64("wneg", (uint64_t)W_NEG);
    show_x64("wpos", (uint64_t)W_POS);
    show("flag", (int32_t)((enum flag)7 == ON));
}

// -- enumerators wider than int -----------------------------------------------------------------------

enum big { B_ONE = 1, B_FAR = 0x100000000, B_NEXT };
enum mixed { M_DOWN = -1, M_UP = 0x80000000u };
enum full { F_ALL = 0xffffffffffffffffull };

static int32_t which(enum big b) {
    switch (b) {
    case B_ONE:
        return 1;
    case B_FAR:
        return 2;
    case B_NEXT:
        return 3;
    }
    return 0;
}

static void wide(void) {
    show("case", which(B_ONE) * 100 + which(B_FAR) * 10 + which(B_NEXT));
    show_x64("next", (uint64_t)B_NEXT);
    show("size", (int32_t)(sizeof(B_ONE) * 100 + sizeof(enum mixed) * 10 + sizeof(F_ALL)));
    show("sign", (M_DOWN < 0) * 100 + (M_UP > 0) * 10 + (F_ALL > 0));
    show_x64("full", (uint64_t)F_ALL);
}

// -- a tag defined again ------------------------------------------------------------------------------

struct pair {
    int32_t a : 12;
    int32_t b;
    struct { int16_t c; int16_t d; };
};

static int32_t sum(struct pair p) {
    return p.a * 1000 + p.b * 100 + p.c * 10 + p.d;
}

struct pair {
    int32_t a : 12;
    int32_t b;
    struct { int16_t c; int16_t d; };
};

struct node {
    struct node *next;
    int32_t v;
};

enum side { LEFT, RIGHT = 4 };
enum side { RIGHT = 4, LEFT = 0 };

static struct pair make(void) {
    struct pair p = { 1, 2, { 3, 4 } };
    return p;
}

static void twice(struct pair *p) {
    p->b *= 2;
}

static int32_t total(const struct node *n) {
    int32_t t = 0;
    for (; n; n = n->next)
        t += n->v;
    return t;
}

static void again(void) {
    struct pair outer = make();
    show("same", sum(outer));
    show("side", RIGHT * 10 + LEFT);

    struct pair {
        int32_t a : 12;
        int32_t b;
        struct { int16_t c; int16_t d; };
    } inner = { 5, 6, { 7, 8 } };
    twice(&inner);
    show("here", sum(inner));
    outer = inner;
    show("copy", sum(outer));
    inner = make();
    show("back", sum(inner));

    struct node {
        struct node *next;
        int32_t v;
    } second = { 0, 20 }, first = { &second, 300 };
    show("list", total(&first));
}

int main(void) {
    fixed();
    wide();
    again();
    return 0;
}
