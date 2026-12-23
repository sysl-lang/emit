// needs: c23 i64 float double
// C23's `constexpr`: scalars of every kind, aggregates folded member by member (nested structs, arrays,
// `{}`, designators, a union, a string), a constexpr name, member and element used as an array size, a case
// label, a static initializer, a `_Static_assert` operand, a bit-field width and an enumerator, and the
// objects only a use that needs memory makes: an address taken, a whole struct copied.

#include "conform.h"

struct pair {
    int a;
    float b;
};

struct deep {
    int tag[2];
    struct pair p;
    int *ptr;
};

union either {
    int i;
    float f;
};

constexpr int N = 3;
constexpr unsigned char UC = 200;
constexpr long long BIG = 3000000000;
constexpr float F = 0.5;
constexpr double D = 0.1;
constexpr bool B = true;
constexpr int *NP = nullptr;
constexpr int G[4] = {10, 20, 30, 40};
constexpr struct pair P = {7, 0.25};
constexpr struct deep DEEP = {{1, 2}, {3, 1.5f}, nullptr};
constexpr struct deep ZERO = {};
constexpr union either U = {.f = 2.0f};
constexpr char STR[] = "hey";
constexpr int AUTOV = 40 + 2;
constexpr auto AF = 2.5f;
static constexpr int SC = 9;

enum { E_N = N, E_G = G[2], E_P = DEEP.p.a };
struct bits {
    int x : N;
    int y : G[0] - 8;
};

static int s_n = N;
static float s_f = F;
static int s_g = G[3];
static double s_p = P.b;
static int *s_np = NP;
static int s_deep = DEEP.tag[1] + DEEP.p.a;

_Static_assert(N == 3 && G[1] == 20 && P.a == 7 && DEEP.tag[0] == 1, "folded");
_Static_assert(sizeof(int[N]) == 3 * sizeof(int), "size");

static int take(const int *p) { return *p; }
static int take_pair(struct pair p) { return p.a * 10 + (int)(p.b * 4); }

static int pick(int k) {
    switch (k) {
    case N: return 100;
    case G[1]: return 200;
    case DEEP.tag[1]: return 300;
    case E_G: return 400;
    default: return -1;
    }
}

int main(void) {
    show("int", N);
    show("uchar", UC);
    show("big", (int)(BIG / 1000));
    show("float", (int)(F * 8));
    show("double", (int)(D * 1000));
    show("bool", B);
    show("null", NP == nullptr);
    show("array", G[0] + G[1] + G[2] + G[3]);
    show("struct", P.a * 100 + (int)(P.b * 4));
    show("nested", DEEP.tag[0] * 1000 + DEEP.tag[1] * 100 + DEEP.p.a * 10 + (int)(DEEP.p.b * 2));
    show("zero", ZERO.tag[1] + ZERO.p.a + (int)ZERO.p.b + (ZERO.ptr == nullptr));
    show("union", (int)U.f);
    show("string", STR[0] + STR[1] + STR[2] + STR[3]);
    show("inferred", AUTOV);
    show("auto float", (int)(AF * 2));
    show("static constexpr", SC);
    show("enum", E_N * 100 + E_G + E_P);
    show("bit-fields", (int)sizeof(struct bits));
    show("statics", s_n + s_g + s_deep);
    show("static float", (int)(s_f * 8));
    show("static double", (int)(s_p * 4));
    show("static null", s_np == nullptr);

    int arr[N] = {1, 2, 3};
    int arr2[G[0] / 5];
    int arr3[DEEP.tag[1]];
    show("array sizes", (int)(sizeof(arr) + sizeof(arr2) + sizeof(arr3)));
    show("case", pick(3) + pick(20) + pick(2) + pick(30) + pick(5));

    constexpr int local = 5;
    constexpr int la[3] = {local, local + 1, local + 2};
    constexpr struct pair lp = {local, 0.5f};
    show("local", local * 100 + la[2] * 10 + lp.a);
    show("local pair", (int)(lp.b * 2));

    // Address taken: the object exists once, and is what the pointer reads.
    const int *p1 = &local;
    const int *p2 = &local;
    show("address same", p1 == p2);
    show("address read", take(&local) + take(&la[1]) + take(&G[3]) + take(&P.a));
    show("array decay", *la + *G);
    const int *gp = G;
    show("file array", gp[2]);
    show("copy whole", take_pair(P) + take_pair(lp));
    struct pair copy = P;
    show("struct copy", copy.a);
    struct pair copy2 = lp;
    show("local struct copy", copy2.a);

    static constexpr int sl = 11;
    static constexpr int sa[2] = {sl, sl + 1};
    show("static local", sl + sa[1]);
    show("static local address", take(&sl) + take(&sa[0]));

    int total = 0;
    for (constexpr int step = 2; total < 10; total += step) {
    }
    show("for", total);
    return 0;
}
