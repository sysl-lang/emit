// needs: c23
// C23's `[[ ]]` attribute syntax in each position §6.7.13.2 allows, beside nested subscripts that must
// still be read as subscripts, each attribute that changes nothing the program computes, and
// `gnu::aligned`, which does.

#include "conform.h"

[[maybe_unused]] static int unused_global = 3;

struct [[deprecated("not used below")]] old_pair { int a; int b; };

enum colour { RED [[maybe_unused]], GREEN [[maybe_unused]] = 5, BLUE };

struct member_attrs {
    [[maybe_unused]] int a;
    int b [[maybe_unused]];
};

struct [[gnu::aligned(16)]] wide_slot { char c; };

[[nodiscard]] static int checked(int x) {
    return x * 2;
}

[[nodiscard("keep it")]] static int checked_with_message(int x) {
    return x + 1;
}

static int param_attrs([[maybe_unused]] int a, int b [[maybe_unused]]) {
    return 7;
}

[[noreturn]] static void never(void) {
    for (;;) {
    }
}

static int tail_call(int x) {
    if (x > 100)
        never();
    return x;
}

[[reproducible, unsequenced, maybe_unused]] static int pure_ish(int x) {
    return x - 1;
}

static int unknown_prefix([[vendor::thing(1, (2), [3], "]]")]] int x) {
    return x;
}

int main(void) {
    [[maybe_unused]] int attributed = 4;
    int after_name [[maybe_unused]] = 9;
    int table [[maybe_unused]] [4] ={10, 20, 30, 40};
    int index[4] = {3, 2, 1, 0};

    show("attributed", attributed);
    show("after name", after_name);
    show("nested subscript", table[index[index[3]]]);
    show("deep subscript", table[index[index[index[0]]]]);
    show("spaced subscript", table[ index [ 1 ] ]);

    show("colour red", RED);
    show("colour green", GREEN);
    show("colour blue", BLUE);
    show("sizeof member_attrs", (int)sizeof(struct member_attrs));
    show("alignof wide_slot", (int)_Alignof(struct wide_slot));
    show("sizeof wide_slot", (int)sizeof(struct wide_slot));
    show("checked", checked(21));
    show("checked with message", checked_with_message(1));
    show("param attrs", param_attrs(1, 2));
    show("tail call", tail_call(5));
    show("pure ish", pure_ish(10));
    show("unknown prefix", unknown_prefix(8));

    [[]];
    [[,]];
    [[]] attributed += 1;
    [[]] { attributed += 1; }
    [[]] if (attributed > 0) { attributed += 1; }
    [[]] for (int i = 0; i < 3; i++) { attributed += i; }
    [[maybe_unused]] after: attributed += 100;
    show("statements", attributed);

    switch (attributed) {
    case 110:
        attributed = 1;
        [[fallthrough]];
    default:
        attributed += 1000;
        break;
    }
    show("switch", attributed);

#if defined(__has_c_attribute)
    show("has deprecated", __has_c_attribute(deprecated) >= 201904);
    show("has nodiscard", __has_c_attribute(nodiscard) >= 202003);
    show("has maybe_unused", __has_c_attribute(maybe_unused) >= 202106);
    show("has noreturn", __has_c_attribute(noreturn) >= 202202);
    show("has fallthrough", __has_c_attribute(fallthrough) >= 201910);
    show("has gnu::unused", __has_c_attribute(gnu::unused));
    show("has foo", __has_c_attribute(foo));
#endif
    return 0;
}
