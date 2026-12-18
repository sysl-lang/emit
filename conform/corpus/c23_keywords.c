// needs: c23
// C23's keyword spellings: `bool`, `true` and `false`, `alignas`, `alignof`, `static_assert` (with and
// without a message) and `thread_local`, each computed and written.

#include "conform.h"

static_assert(sizeof(int) >= 2, "int holds sixteen bits");
static_assert(alignof(char) == 1);

static thread_local int tls_counter = 5;

static bool flip(bool b) {
    return !b;
}

static bool both(bool a, bool b) {
    return a && b;
}

struct aligned_pair {
    alignas(8) char a;
    char b;
};

int main(void) {
    bool t = true;
    bool f = false;
    bool conv = 42;
    bool zero = 0;
    show("true", t);
    show("false", f);
    show("conv", conv);
    show("zero", zero);
    show("flip t", flip(t));
    show("flip f", flip(f));
    show("both", both(t, conv));
    show("both f", both(t, f));
    show("sizeof bool", (int)sizeof(bool));
    show("sizeof true", (int)sizeof(true));

    alignas(16) char buf[3] = {1, 2, 3};
    show("alignas 16", (int)(((uintptr_t)buf) % 16));
    show("alignof short", (int)alignof(short));
    show("alignof int", (int)alignof(int));
    show("alignof pair", (int)alignof(struct aligned_pair));
    show("sizeof pair", (int)sizeof(struct aligned_pair));
    show("buf sum", buf[0] + buf[1] + buf[2]);

    tls_counter += 3;
    show("thread_local", tls_counter);
    static thread_local int local = 7;
    local *= 2;
    show("thread_local local", local);

    static_assert(sizeof(long long) >= 8, "long long holds 64 bits");
    return t + f + conv;
}
