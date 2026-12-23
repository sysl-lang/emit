// Wide string literals (§6.4.5): `L`, `u` and `U` strings read through pointers, copied into arrays of
// every length, held by static objects and their addresses, joined, and walked by functions. `wchar_t`
// is 32 bits on some machines and 16 on others, so an `L` string here keeps to characters both hold in
// one unit, and its size is shown in units.

#include "conform.h"

typedef __WCHAR_TYPE__ wide;
typedef __CHAR16_TYPE__ c16;
typedef __CHAR32_TYPE__ c32;

static wide g_open[] = L"ab";
static wide g_exact[2] = L"yz";
static wide g_padded[5] = L"\u00e9";
static wide g_table[2][3] = {L"cd", L"efg"};
static const wide *g_mid = L"hello" + 1;
static const c16 *g_mid16 = &u"hello"[2];
static const c32 *g_mid32 = U"hello" + 3;
static int g_folded = L"xyz"[2];

struct named {
    char tag;
    wide name[4];
    const wide *full;
};

static struct named g_named = {'n', L"abc", L"def"};

static int length(const wide *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static int sum16(const c16 *s) {
    int total = 0;
    while (*s)
        total += *s++;
    return total;
}

static uint32_t mix32(const c32 *s) {
    uint32_t h = 0;
    while (*s)
        h = h * 31u + *s++;
    return h;
}

static void show_units(const char *label, const wide *s, int n) {
    put_str(label);
    for (int i = 0; i < n; i++) {
        putchar(' ');
        put_x32((uint32_t)s[i]);
    }
    put_nl();
}

static const wide *pick(int n) {
    return n ? L"yes" : L"no";
}

int main(void) {
    wide open[] = L"open";
    wide exact[3] = L"abc";
    wide padded[6] = L"pad";
    c16 pair[] = u"a\U0001F600";
    struct named local = {'l', L"xy", L"local"};

    show_units("open", g_open, (int)(sizeof g_open / sizeof g_open[0]));
    show_units("exact", g_exact, 2);
    show_units("padded", g_padded, 5);
    show_units("table", g_table[0], 6);
    show_units("auto open", open, (int)(sizeof open / sizeof open[0]));
    show_units("auto exact", exact, 3);
    show_units("auto padded", padded, 6);
    show_units("named", g_named.name, 4);
    show_units("local", local.name, 4);

    show("mid", g_mid[0]);
    show("mid16", g_mid16[0]);
    show("mid32", (int32_t)g_mid32[1]);
    show("folded", g_folded);
    show("full", g_named.full[2] + local.full[4]);

    show("length", length(L"seven ch"));
    show("length nul", length(L"ab\0cd"));
    show("length empty", length(L""));
    show("length joined", length(L"ab" "cd" L"e"));
    show("pick", length(pick(1)) * 10 + length(pick(0)));
    show("sum16", sum16(u"abc"));
    show_x("mix32", mix32(U"mix\U0001F600"));

    show("units", (int)(sizeof L"a\0b" / sizeof(wide)));
    show("pair units", (int)(sizeof pair / sizeof pair[0]));
    show_x("pair high", pair[1]);
    show_x("pair low", pair[2]);
    show("octal", L"\377"[0]);
    show_x("hex", (uint32_t)L"\x7fff"[0]);
    show("literal", length((const wide[]){L"compound"}));

    padded[0] = L'P';
    show("written", padded[0] + padded[1]);
    return 0;
}
