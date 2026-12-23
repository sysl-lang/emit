// needs: c23
// C23's `typeof`, `typeof_unqual` and `auto`: the types they name (arrays and functions undecayed,
// qualifiers kept and dropped, `nullptr_t`, `_BitInt`), a variably modified operand evaluated once, and
// `auto` deducing each scalar type, a pointer, a struct and a pointer declarator, beside `static` and
// `register`.

#include "conform.h"

struct pair {
    int a;
    long b;
};

static int evals;

static int size3(void) {
    evals++;
    return 3;
}

static int fn(int x) { return x + 1; }

static auto sg = 40 + 2;
static auto sf = 1.5f;

int main(void) {
    int arr[5] = {1, 2, 3, 4, 5};
    const volatile int cv = 9;
    typeof(arr) copy;
    show("typeof array", sizeof(copy) == sizeof(arr));
    show("typeof no decay", sizeof(typeof(arr)));
    typeof(fn) *fp = fn;
    show("typeof function", fp(4));
    typeof(cv) kept = 3;
    typeof_unqual(cv) dropped = 4;
    dropped = dropped + kept;
    show("typeof_unqual", dropped);
    show("typeof_unqual generic", _Generic(&dropped, int *: 1, default: 0));
    show("typeof generic", _Generic(&kept, const volatile int *: 1, default: 0));
    _Atomic int at = 5;
    typeof_unqual(at) plain = 6;
    show("typeof_unqual atomic", _Generic(&plain, int *: 1, default: 0) + plain);
    typeof(nullptr) np = nullptr;
    show("typeof nullptr", np == nullptr && sizeof(np) == sizeof(void *));
    typeof(_BitInt(12)) bi = 100;
    show("typeof _BitInt", sizeof(bi) == sizeof(_BitInt(12)) && bi == 100);

    typeof(int[size3()]) vla;
    typeof(vla) vla2;
    show("vla size", sizeof(vla) / sizeof(int) * 10 + sizeof(vla2) / sizeof(int));
    show("vla evals", evals);
    typeof(int[size3()]) v1, v2;
    show("vla two declarators", evals * 100 + (int)(sizeof(v1) / sizeof(int)) + (int)(sizeof(v2) / sizeof(int)));
    show("sizeof typeof vla", (int)(sizeof(typeof(int[size3()])) / sizeof(int)) + evals * 10);

    auto a = 1;
    auto b = 1.5;
    auto c = 'a';
    auto d = 7L;
    auto e = 3u;
    auto f = 2.5f;
    show("auto int", _Generic(a, int: 1, default: 0) + a);
    show("auto double", _Generic(b, double: 1, default: 0) + (int)(b * 2));
    show("auto char literal", _Generic(c, int: 1, default: 0) + (c == 97));
    show("auto long", _Generic(d, long: 1, default: 0) + (int)d);
    show("auto unsigned", _Generic(e, unsigned: 1, default: 0) + (int)e);
    show("auto float", _Generic(f, float: 1, default: 0) + (int)(f * 2));
    const int k = 7;
    auto copy_k = k;
    copy_k = copy_k + 1;
    show("auto drops const", copy_k);
    const auto ck = 5;
    show("const auto", _Generic(&ck, const int *: 1, default: 0) + ck);
    auto p = arr;
    show("auto array decays", _Generic(p, int *: 1, default: 0) + p[2]);
    auto fp2 = fn;
    show("auto function decays", fp2(9));
    struct pair q = {3, 4};
    auto t = q;
    auto *r = &t.b;
    auto qp = &q;
    show("auto struct", t.a + (int)t.b + qp->a + (int)*r);
    auto *ip = &a;
    show("auto pointer declarator", *ip);
    auto x1 = 2, x2 = x1 + 3;
    show("auto two declarators", x1 * 10 + x2);
    static auto st = 8;
    register auto rg = 9;
    show("static register auto", st + rg);
    show("file scope auto", sg + (int)(sf * 2));
    for (auto i = 0; i < 3; i++) show("auto for", i);
    return 0;
}
