// Integer 3-vectors as structs passed and returned by value: sums, scalings, dot and cross products,
// each a small function taking and giving a struct, composed in a loop that keeps its state in struct
// locals.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

struct v3 {
    uint32_t x, y, z;
};

static struct v3 add(struct v3 a, struct v3 b) {
    struct v3 r;
    r.x = a.x + b.x;
    r.y = a.y + b.y;
    r.z = a.z + b.z;
    return r;
}

static struct v3 scale(struct v3 a, uint32_t k) {
    struct v3 r = a;
    r.x *= k;
    r.y *= k;
    r.z *= k;
    return r;
}

static struct v3 cross(struct v3 a, struct v3 b) {
    struct v3 r;
    r.x = a.y * b.z - a.z * b.y;
    r.y = a.z * b.x - a.x * b.z;
    r.z = a.x * b.y - a.y * b.x;
    return r;
}

static uint32_t dot(struct v3 a, struct v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static struct v3 wrap(struct v3 a) {
    struct v3 r = { a.x & 1023u, a.y & 1023u, a.z & 1023u };
    return r;
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 4000000;
    struct v3 p = { 1, 2, 3 }, v = { 7, 5, 11 };
    uint32_t acc = 0;

    for (int i = 0; i < iters; i++) {
        struct v3 c = cross(p, v);
        struct v3 n = add(scale(c, 3), v);
        p = wrap(add(p, n));
        v = wrap(scale(v, (uint32_t)i & 7u));
        acc = acc * 31u + dot(p, n);
    }
    printf("vec3: %u %u %u %u\n", acc, p.x, p.y, p.z);
    return 0;
}
