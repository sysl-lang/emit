// GNU's `__attribute__((…))` in the places a program may write it: in a type name, after a `*`,
// inside parentheses, around a parameter, after a member or a bit-field's width, on one declarator of a
// list, on a label and alone before a `;`.

#include "conform.h"
#include <stddef.h>

#define A8 __attribute__((aligned(8)))
#define A16 __attribute__((aligned(16)))
#define PK __attribute__((packed))
#define UN __attribute__((unused))
#define CC __attribute__((stdcall))

__attribute__((unused));
;

struct pointers {
    char c;
    int32_t *PK p;
};

struct inside {
    char c;
    int32_t (A8 x);
};

struct list {
    char c;
    int32_t a PK, b;
    char e;
    int32_t A8 f;
};

struct fields {
    char c;
    int32_t i : 3 __attribute__((aligned(4)));
};

static int32_t *A16 first;
static int32_t (A16 second) = 2;
static int32_t third[A16 2] = {3, 4};

static int32_t twice(int32_t v) {
    return v * 2;
}

static int32_t at(const void *p, int32_t by) {
    return (int32_t)((uintptr_t)p % (uintptr_t)by);
}

static int32_t params(UN int32_t skip, A8 int32_t a, char b, int32_t c A8, int32_t *A8 d, int32_t e[A8 2]) {
    return at(&a, 8) + at(&c, 8) + at(&d, 8) + at(&e, 8) + a + b + c + *d + e[1];
}

static int32_t through_casts(int32_t v) {
    int32_t (*f)(int32_t) = (int32_t (CC *)(int32_t))twice;
    int32_t w = ((int32_t (__attribute__((cdecl)) *)(int32_t))f)(v);
    return (A8 int32_t)w + (int32_t A8)1 + (int32_t)sizeof(UN char) + _Generic(w, int32_t UN: 100, default: 200);
}

static int32_t labelled(int32_t n) {
    int32_t sum = 0;
again:
    UN;
    sum += n;
    if (--n > 0)
        goto again;
out:
    UN sum++;
    __attribute__(());
    return sum;
}

int main(void) {
    int32_t four = 4;
    int32_t pair[2] = {5, 6};
    show("pointer", (int32_t)offsetof(struct pointers, p));
    show("inside", (int32_t)offsetof(struct inside, x));
    show("packed", (int32_t)offsetof(struct list, a));
    show("plain", (int32_t)offsetof(struct list, b));
    show("aligned", (int32_t)(offsetof(struct list, f) % 8));
    show("bitfield", (int32_t)sizeof(struct fields));
    show("objects", at(&first, 16) + at(&second, 16) + at(third, 16) + second + third[1]);
    show("params", params(9, 1, 2, 3, &four, pair));
    show("casts", through_casts(20));
    show("labels", labelled(4));
    return 0;
}
