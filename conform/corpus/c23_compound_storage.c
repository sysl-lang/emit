// needs: c23
// C23's storage classes in compound literals: `static` and `thread_local` literals that are one object for
// the whole run, `register` literals that are read and written, `constexpr` literals that are constant
// expressions, and their combinations.

#include "conform.h"

struct pair {
    int a, b;
};

// -- file scope ---------------------------------------------------------------------------------------

static int *shared = &(static int){40};
static const int *fixed = &(constexpr int){41};
static int *per_thread_size = &(static int){sizeof (thread_local int[]){1, 2, 3} / sizeof (int)};
static int bound[(constexpr int){3}];
_Static_assert((static constexpr int){3} == 3, "");

#define FRESH (&(static int){0})

// -- one object every time ----------------------------------------------------------------------------

static int *counter(void) {
    return &(static int){1};
}

static int *per_thread(void) {
    return &(static thread_local int){5};
}

static int bump(void) {
    return ++(static int){100};
}

static int fresh(void) {
    return ++(register int){100};
}

static void lasting(void) {
    int *a = counter();
    ++*a;
    ++*shared;
    int *b = counter();
    show("same", a == b);
    show("count", *b);
    show("file", *shared);
    show("fixed", *fixed);

    int *at[3];
    for (int i = 0; i < 3; i++) {
        at[i] = &(static int){0};
        ++*at[i];
    }
    show("loop same", at[0] == at[1] && at[1] == at[2]);
    show("loop count", *at[0]);

    ++*per_thread();
    ++*per_thread();
    show("thread", *per_thread());

    int first = bump();
    show("static", first * 1000 + bump());

    int *m = FRESH, *n = FRESH;
    show("macro", m != n);

    static int *held = &(static int){9};
    show("held", *held);

    static struct pair *p = &(static struct pair){3, 4};
    p->a += p->b;
    show("member", p->a);
}

// -- register -----------------------------------------------------------------------------------------

static void registers(void) {
    int first = fresh();
    show("fresh", first * 1000 + fresh());
    for (int i = 0; i < 3; i++)
        show("register", ++(register int){i});
    show("register member", (register struct pair){6, 7}.b);
    show("register size", (int)(sizeof (register int[]){1, 2} / sizeof (int)));
}

// -- constexpr ----------------------------------------------------------------------------------------

static void constants(int x) {
    const int *c = &(constexpr int){11}, *d = &(static constexpr int){12};
    show("constexpr", *c * 100 + *d);
    static int s = (constexpr int){4};
    int a[(constexpr int){3}];
    show("sizes", (int)(sizeof a / sizeof a[0]) * 10 + s);
    enum { E = (constexpr struct pair){1, 6}.b + (constexpr int){2} };
    show("enum", E);
    switch (x) {
    case (constexpr int){5}:
        show("case", (constexpr register int){5});
        break;
    default:
        show("case", 0);
    }
    for (int i = 0; i < 2; i++)
        show("each", ++*&(static int){(constexpr int){20}});
}

int main(void) {
    lasting();
    registers();
    constants(5);
    show("size", *per_thread_size);
    show("bound", (int)(sizeof bound / sizeof bound[0]));
    return 0;
}
