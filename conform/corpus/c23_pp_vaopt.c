// needs: c23
// `__VA_OPT__` (C23 §6.10.5.1), in calls with no variadic argument, an empty one and several, under
// `#` and `##`; and `#elifdef`/`#elifndef` in the branch positions of `#if`, `#ifdef` and `#ifndef`.

#include "conform.h"

#define EMPTY
#define COUNT(...) (0 __VA_OPT__(+ sum(__VA_ARGS__)))
#define CALL(f, ...) f(0 __VA_OPT__(,) __VA_ARGS__)
#define SDEF(name, ...) int name[3] __VA_OPT__(= { __VA_ARGS__ })
#define PASTE(x, ...) x##__VA_OPT__(_more)
#define TEXT(...) #__VA_OPT__(got  __VA_ARGS__)
#define H2(x, y, ...) __VA_OPT__(x ## y,) __VA_ARGS__

static int sum(int a, int b) {
    return a + b;
}

static int first(int n, ...) {
    return n;
}

#define YES 1

#if 0
#define A 1
#elifdef YES
#define A 2
#else
#define A 3
#endif

#ifdef NO
#define B 1
#elifndef YES
#define B 2
#elifndef NO
#define B 3
#endif

#ifndef YES
#define C 1
#elifdef NO
#define C 2
#elif 1
#define C 3
#endif

int main() {
    int ab = 30, one = 1, one_more = 2;
    SDEF(filled, 4, 5, 6);
    SDEF(blank);
    blank[0] = 7;

    show("count none", COUNT());
    show("count empty", COUNT(EMPTY));
    show("count two", COUNT(2, 3));
    show("call none", CALL(first));
    show("call some", CALL(first, 1, 2));
    show("sdef filled", filled[0] + filled[1] + filled[2]);
    show("sdef blank", blank[0]);
    show("paste none", PASTE(one));
    show("paste some", PASTE(one, 9));
    put_str("text [");
    put_str(TEXT());
    put_str("] [");
    put_str(TEXT(a, b));
    put_str("]");
    put_nl();
    int c = 8;
    int h[] = { H2(a, b, c, 4) };
    show("h2", h[0] + h[1] * 100 + (int)sizeof(h));
    show("elifdef", A);
    show("elifndef", B);
    show("elif after elifdef", C);
    return ab + c + one_more - 40;
}
