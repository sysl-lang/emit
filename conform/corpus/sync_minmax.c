// GCC's `__sync` minimum and maximum, signed and unsigned: the value before each and the value it
// leaves, on an object in memory, a `volatile` one among them (D2664).
#include "conform.h"

static int i;
static unsigned u;
static volatile int seed = 5;

#define SHOW(label, e, object) show(label, (int32_t)(e)); show("leaves", (int32_t)(object))

int main(void) {
    i = seed;
    SHOW("min of 3", __sync_fetch_and_min(&i, 3), i);
    SHOW("min of 9", __sync_fetch_and_min(&i, 9), i);
    SHOW("max of -1", __sync_fetch_and_max(&i, -1), i);
    SHOW("min of -7", __sync_fetch_and_min(&i, -7), i);
    SHOW("max of 2", __sync_fetch_and_max(&i, 2), i);
    u = (unsigned)seed;
    SHOW("umin of all ones", __sync_fetch_and_umin(&u, -1), u);
    SHOW("umax of all ones", __sync_fetch_and_umax(&u, -1), u == (unsigned)-1);
    SHOW("umin of 0", __sync_fetch_and_umin(&u, 0) == (unsigned)-1, u);
    SHOW("umax of 7", __sync_fetch_and_umax(&u, 7), u);
    SHOW("volatile min", __sync_fetch_and_min(&seed, -2), seed);
    return 0;
}
