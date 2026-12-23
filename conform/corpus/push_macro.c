// `#pragma push_macro` and `#pragma pop_macro`, as directives and as `_Pragma` operators: what a
// program sees of a macro between the two and after. `_Pragma("pack(…)")` acts as `#pragma pack`
// does.

#include "conform.h"

#define VALUE 1
#define TWICE(x) ((x) * 2)

#pragma push_macro("VALUE")
#pragma push_macro("TWICE")
#define VALUE 20
#define TWICE(x, y) ((x) + (y))

static int inside(void) {
    return VALUE + TWICE(3, 4);
}

#pragma pop_macro("TWICE")
#pragma pop_macro("VALUE")

static int after(void) {
    return TWICE(VALUE);
}

#define SAVE(name) SAVE_(push_macro(name))
#define RESTORE(name) SAVE_(pop_macro(name))
#define SAVE_(text) _Pragma(#text)

static int by_operator(void) {
    int sum = 0;
    SAVE("VALUE")
#undef VALUE
#define VALUE 300
    sum += VALUE;
    RESTORE("VALUE")
    return sum + VALUE;
}

#pragma push_macro("FRESH")
#define FRESH 1
#pragma pop_macro("FRESH")

_Pragma("pack(push, 1)")
struct packed_pair {
    char c;
    int32_t i;
};
_Pragma("pack(pop)")

int main(void) {
    show("inside", inside());
    show("after", after());
    show("operator", by_operator());
#ifdef FRESH
    show("fresh", 1);
#else
    show("fresh", 0);
#endif
    show("packed", (int32_t)sizeof(struct packed_pair));
    return 0;
}
