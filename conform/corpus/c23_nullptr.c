// needs: c23 varargs
// C23's `nullptr` and `nullptr_t`: the constant in conditions, comparisons, conversions to `bool` and
// pointers and the conditional operator; an object of the type, in a structure, an array and a static
// initializer; a parameter and a result of the type, through a function pointer; and `...` reading it as
// `nullptr_t` and as `void *`.

#include "conform.h"
#include <stdarg.h>
#include <stddef.h>

struct holder {
    char tag;
    nullptr_t n;
    int *p;
};

static int *gp = nullptr;
static nullptr_t gn = nullptr;
static bool gb = nullptr;
static struct holder gh = {3, nullptr, nullptr};

static nullptr_t give(void) {
    return nullptr;
}

static int is_null_n(nullptr_t n) {
    return n == nullptr;
}

static int *as_ptr(nullptr_t n) {
    return n;
}

static bool as_bool(nullptr_t n) {
    return n;
}

static int count_n(int k, ...) {
    va_list ap;
    int c = 0;

    va_start(ap, k);
    for (int i = 0; i < k; i++) {
        nullptr_t x = va_arg(ap, nullptr_t);
        c += x == nullptr;
    }
    va_end(ap);
    return c;
}

static int count_p(int k, ...) {
    va_list ap;
    int c = 0;

    va_start(ap, k);
    for (int i = 0; i < k; i++) {
        void *x = va_arg(ap, void *);
        c += x == nullptr;
    }
    va_end(ap);
    return c;
}

static struct holder retag(struct holder h, nullptr_t n) {
    h.tag += 1;
    h.n = n;
    return h;
}

int main(void) {
    volatile int one = 1;
    volatile nullptr_t vn = nullptr;
    int x = 5;
    int *px = &x;

    show("size", sizeof(nullptr_t) == sizeof(void *));
    show("align", alignof(nullptr_t) == alignof(void *));
    show("sizeof nullptr", sizeof(nullptr) == sizeof(void *));
    show("static ptr", gp == nullptr);
    show("static n", gn == nullptr);
    show("static bool", gb);
    show("static tag", gh.tag);
    show("static member", gh.n == nullptr && gh.p == nullptr);

    show("cond", nullptr ? 1 : 2);
    show("not", !nullptr);
    show("and", nullptr && one);
    show("or", nullptr || one);
    show("var cond", vn ? 1 : 2);
    show("var not", !vn);
    if (nullptr)
        show("if", 1);
    else
        show("if", 0);
    while (vn)
        show("while", 1);

    show("eq", nullptr == nullptr);
    show("ne", nullptr != nullptr);
    show("eq zero", vn == 0);
    show("ptr eq", px == nullptr);
    show("ptr ne", nullptr != px);
    show("var eq ptr", vn == px);

    int *c1 = one ? nullptr : px;
    int *c2 = one ? px : nullptr;
    nullptr_t c3 = one ? nullptr : vn;
    show("cond ptr", c1 == nullptr);
    show("cond ptr 2", c2 == px);
    show("cond n", c3 == nullptr);

    bool b1 = vn;
    bool b2 = nullptr;
    show("to bool", b1 + b2);
    int *p1 = vn;
    void *p2 = nullptr;
    show("to ptr", p1 == nullptr && p2 == nullptr);
    nullptr_t n1 = 0;
    nullptr_t n2 = (void *)0;
    nullptr_t n3 = (nullptr_t)0;
    show("from null", n1 == nullptr && n2 == nullptr && n3 == nullptr);

    show("param", is_null_n(nullptr) + is_null_n(0) + is_null_n(vn));
    show("result", give() == nullptr);
    show("as ptr", as_ptr(nullptr) == nullptr);
    show("as bool", as_bool(nullptr) + as_bool(vn));
    int (*fp)(nullptr_t) = is_null_n;
    show("pointer", fp(nullptr));

    struct holder h = {7, nullptr, px};
    struct holder r = retag(h, nullptr);
    show("struct", r.tag + (r.n == nullptr) + (r.p == px) + h.tag);
    nullptr_t arr[3] = {nullptr, 0};
    show("array", arr[0] == nullptr && arr[1] == nullptr && arr[2] == nullptr);

    show("va nullptr_t", count_n(3, nullptr, vn, (nullptr_t)0));
    show("va void *", count_p(3, nullptr, vn, (void *)0));
    show("va mixed", count_p(2, nullptr, px));

    return 0;
}
