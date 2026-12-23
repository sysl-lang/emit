// needs: c23
// C23 reads `()` as `(void)`: a function declared and defined with an empty parameter list is called
// with no arguments, through its name and through a pointer to it, and a prototype-less declaration
// agrees with its later definition.

#include "conform.h"

static int forty_two();
static int counter();
static int (*pick())();

static int forty_two() {
    return 42;
}

static int calls;

static int counter() {
    return ++calls;
}

static int (*pick())() {
    return counter;
}

int main() {
    int (*fp)() = forty_two;
    show("direct", forty_two());
    show("pointer", fp());
    show("counter 1", counter());
    show("counter 2", counter());
    show("picked", pick()());
    show("calls", calls);
    show("sizeof ()", (int)sizeof(forty_two()));
    return calls;
}
