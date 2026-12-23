// needs: c23
// What C23's standard attributes do beyond being read: a deprecated entity and a `nodiscard` result are
// each used here in every way the compilers warn of (the warnings go to stderr, which the corpus does not
// compare), `fallthrough` is placed before a label, and `unsequenced` and `reproducible` appear on
// functions, pointers and types that agree. What the program computes is the same with and without them.

#include "conform.h"

// -- deprecated -------------------------------------------------------------------------------------

[[deprecated]] static int old_add(int a, int b) {
    return a + b;
}

[[deprecated("use old_add")]] static int older_add(int a, int b) {
    return a + b + 1;
}

[[deprecated]] static int old_counter = 5;

[[deprecated("tw")]] typedef int old_int;

struct [[deprecated]] old_pair { int a; int b; };

enum shade { DARK, DIM [[deprecated]], LIGHT [[deprecated("light")]] = 7, BRIGHT };

struct holder {
    int plain;
    int stale [[deprecated("stale")]];
};

__attribute__((deprecated("gnu"))) static int gnu_old(int x) {
    return x * 3;
}

[[deprecated]] static int deprecated_user(int x) {
    // A deprecated function's body uses deprecated entities without a warning.
    return old_add(x, old_counter) + gnu_old(1);
}

// -- nodiscard --------------------------------------------------------------------------------------

[[nodiscard]] static int must_use(int x) {
    return x + 10;
}

[[nodiscard("check the code")]] static int must_check(int x) {
    return x * 2;
}

struct [[nodiscard]] status { int code; };

enum [[nodiscard("failure")]] outcome { FAILED = 3, WORKED = 4 };

static struct status make_status(int c) {
    struct status s = { c };
    return s;
}

static enum outcome make_outcome(int ok) {
    return ok ? WORKED : FAILED;
}

static int (*through)(int) = must_use;

// -- fallthrough ------------------------------------------------------------------------------------

static int fall(int x) {
    int r = 0;

    switch (x) {
    case 1:
        r += 1;
        [[fallthrough]];
    case 2:
        r += 10;
        [[fallthrough]];
    case 3: {
        r += 100;
        if (x == 3) {
            r += 1000;
            [[fallthrough]];
        }
    }
    default:
        r += 5;
        break;
    case 9:
        r += 9;
        __attribute__((fallthrough));
    case 10:
        r += 90;
        break;
    }

    return r;
}

// -- unsequenced and reproducible -------------------------------------------------------------------

static int pure_one(int x) [[unsequenced]];
static int pure_one(int x) {
    return x + 1;
}

static int stable_two(int x) [[reproducible]];
static int stable_two(int x) [[reproducible]] {
    return x + 2;
}

static int both_three(int x) [[unsequenced, reproducible]] {
    return x + 3;
}

static int mixed(int x) [[reproducible]];
static int mixed(int x) [[unsequenced]] {
    return x + 4;
}

typedef int plain_fn(int);
typedef int pure_fn(int) [[unsequenced]];

static plain_fn pure_one;

static int apply(int (*f)(int) [[unsequenced]], int v) {
    return f(v);
}

static int apply_plain(int (*f)(int), int v) {
    return f(v);
}

int main(void) {
    show("old_add", old_add(2, 3));
    show("older_add", older_add(2, 3));
    show("old_counter", old_counter);
    old_counter += 1;
    show("old_counter after", old_counter);

    old_int oi = 40;
    struct old_pair op = { 1, 2 };
    enum shade sh = LIGHT;

    show("old_int", oi);
    show("old_pair", op.a + op.b);
    show("shade", sh);
    show("dim", DIM);
    show("bright", BRIGHT);
    show("gnu_old", gnu_old(4));
    show("deprecated_user", deprecated_user(2));

    struct holder h = { 1, 2 };

    show("holder plain", h.plain);
    show("holder stale", h.stale);

    int (*fp)(int, int) = old_add;

    show("through deprecated pointer", fp(6, 7));
    show("sizeof old_int", (int)sizeof(old_int));

    must_use(1);
    must_check(2);
    (void)must_use(3);
    (void)must_check(4);
    make_status(5);
    (void)make_status(6);
    make_outcome(1);
    (void)make_outcome(0);
    through(7);
    (void)through(8);

    int kept = must_use(1) + must_check(2);

    show("kept", kept);
    show("status", make_status(9).code);
    show("outcome", make_outcome(1));

    show("fall 1", fall(1));
    show("fall 2", fall(2));
    show("fall 3", fall(3));
    show("fall 4", fall(4));
    show("fall 9", fall(9));
    show("fall 10", fall(10));

    show("pure_one", pure_one(1));
    show("stable_two", stable_two(1));
    show("both_three", both_three(1));
    show("mixed", mixed(1));

    pure_fn *pf = pure_one;
    plain_fn *qf = pf;

    pf = qf;
    show("through pure_fn", pf(10));
    show("apply", apply(pure_one, 20));
    show("apply plain", apply_plain(pure_one, 30));
    show("apply stable", apply_plain(stable_two, 40));

    return 0;
}
