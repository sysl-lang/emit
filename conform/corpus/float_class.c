// needs: i64 float double
// The operations C23's classification macros of `<math.h>` are made of, on a zero of each sign, a
// subnormal, one, infinity and a NaN of each kind, in both formats: each line's bits are `iszero` (1),
// `issubnormal` (2), `issignaling` (4), `iscanonical` (8) and `iseqsig` of the value with itself (16),
// D2661 and D2662.
#include "conform.h"

#define CLASS(x) (__builtin_iszero(x) | __builtin_issubnormal(x) << 1 | __builtin_issignaling(x) << 2 | \
    __builtin_isfpclass(x, 1023) << 3 | __builtin_iseqsig(x, x) << 4)

static volatile uint64_t wide[] = {0, 0x8000000000000000u, 1, 0x3ff0000000000000u, 0x7ff0000000000000u,
    0x7ff8000000000000u, 0x7ff4000000000000u};
static volatile uint32_t narrow[] = {0, 0x80000000u, 1, 0x3f800000u, 0x7f800000u, 0x7fc00000u, 0x7fa00000u};

int main(void) {
    for (int i = 0; i < 7; i++) {
        union { uint64_t u; double d; } x;
        x.u = wide[i];
        show("double", CLASS(x.d));
    }

    for (int i = 0; i < 7; i++) {
        union { uint32_t u; float f; } x;
        x.u = narrow[i];
        show("float", CLASS(x.f));
    }

    return 0;
}
