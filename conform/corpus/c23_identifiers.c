// needs: c23
// C23's identifiers (§6.4.2.1): XID_Start or `_`, then XID_Continue, in Normalization Form C, written
// in UTF-8 or as universal character names, and `$` as clang has it. Every kind of name is one: a
// macro and its parameters, a tag, a member, an enumerator, a typedef, a function, an object, a
// parameter and a label.

#include "conform.h"

#define π 314
#define двойной(α) ((α) * 2)
#define склейка(a, b) a##b
#define имя(x) #x

enum цвет { красный = 3, зелёный, \u0441иний };

typedef struct точка {
    int x́;
    int 次;
} Точка;

static int счётчик = 40;

int 𠀀 = 7;

static int café(int \u00e9) {
    return é + 1;
}

static int $sum(int a$, int $b) {
    return a$ + $b;
}

static int ℘(int ℮) {
    int ª = 0;
цикл:
    if (℮ > 0) {
        ª += ℮;
        ℮--;
        goto \u0446икл;
    }
    return ª;
}

int main(void) {
    Точка p = { .x́ = 5, .\u6b21 = 6 };
    int склейка(na, ïve) = 9;

    show("pi", \u03c0);
    show("twice", двойной(21));
    show("pasted", naïve);
    show("enum", красный + зелёный + синий);
    show("members", p.x́ * 10 + p.次);
    show("global", счётчик + 𠀀);
    show("ucn param", caf\u00e9(10));
    show("dollar", $sum(30, 12));
    show("label", ℘(10));
    put_str(имя(жук));
    put_nl();
    return 3;
}
