// needs: c23
// C23's structure and union constants (§6.6p13): a `constexpr` struct or union, a member or an element of
// one, and a `constexpr` compound literal, each the initializer of an object of static storage, whole or as
// a subobject over an earlier designator's. The copies are objects of their own.

#include "conform.h"

struct pt {
    int a, b;
};

struct box {
    char k;
    struct pt in[2];
    unsigned x : 3;
    signed y : 4;
};

union either {
    struct pt p;
    int i[4];
};

constexpr struct pt V = {1, 2};
constexpr struct box W = {9, {V, {3, 4}}, 5, -6};
constexpr struct pt ARR[2] = {{5, 6}, W.in[1]};
constexpr union either U = {.p = {7, 8}};
constexpr auto SAME = V;

static struct box whole = W;
struct box parts = {.in[1] = W.in[1], .x = 7, .k = 2};
static struct box over = {.in[0].b = 77, .in[0] = V, .k = 3};
static struct pt list[] = {V, W.in[1], ARR[0], {V.b, ARR[1].a}};
static union either u = U;
static struct pt chosen = _Generic(1, int: V, default: ARR[0]);
static struct pt lit = (static constexpr struct pt){40, 41};

static void show_box(const struct box *q) {
    show("k", q->k);
    show("in0", q->in[0].a * 100 + q->in[0].b);
    show("in1", q->in[1].a * 100 + q->in[1].b);
    show("bits", q->x * 100 + q->y);
}

static int counted(void) {
    constexpr struct pt start = V;
    static struct pt kept = start;
    const struct pt *q = &start;
    kept.a += q->b;
    return kept.a;
}

int main(void) {
    show_box(&whole);
    show_box(&parts);
    show_box(&over);
    show_box(&W);

    for (int i = 0; i < 4; i++)
        show("list", list[i].a * 100 + list[i].b);

    show("union", u.p.a * 100 + u.p.b + u.i[2] + u.i[3]);
    show("chosen", chosen.a * 100 + chosen.b);
    show("literal", lit.a * 100 + lit.b);
    show("auto", SAME.a * 100 + SAME.b);

    whole.in[0].a = 70;
    show("written", whole.in[0].a);
    show("kept", W.in[0].a * 10 + V.a);

    counted();
    show("counted", counted());

    constexpr struct box local = W;
    show_box(&local);
    return 0;
}
