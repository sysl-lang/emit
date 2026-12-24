// Initializers that give a flexible array member its elements, and initializers that replace part or all
// of what an earlier one gave: strings, lists and designators, elements of several types, objects defined
// after a use, `static` locals, and each override in a static object and in a local.

#include "conform.h"

struct text { int16_t n; char s[]; };
struct words { uint8_t n; int32_t v[]; };
struct pair { int16_t x, y; };
struct pairs { uint8_t n; struct pair v[]; };
struct rows { int16_t n; int16_t v[][2]; };
struct names { int16_t n; const char *v[]; };
struct tail { int32_t a; char b; char s[]; };

// -- flexible array members ---------------------------------------------------------------------------

struct text plain = {4, "fo"};
struct text braced = {5, {"fob"}};
struct text letters = {6, {'a', 'b', 'c', 0}};
struct text bare = {7, 'x', 'y', 0};
struct text named = {.s = "named", .n = 8};
struct text sparse = {9, {[3] = 'd', [1] = 'b'}};
struct text again = {1, .s = "longer", .s = "sh"};
struct text empty = {2, ""};
struct words words = {3, {10, -20, 30}};
struct words left_out = {3, {1, [2] = 3}};
struct pairs pairs = {2, {{1, 2}, {3}}};
struct pairs unbraced = {2, {4, 5, 6}};
struct rows rows = {2, {{1, 2}, {3, 4}}};
struct names names = {2, {"first", "second"}};
struct tail in_tail = {1, 2, "pq"};
struct tail past_tail = {1, 2, "past the tail"};
const struct text fixed = {3, "const"};

extern struct text late;

static char before(void) {
    return late.s[2];
}

struct text late = {1, "late"};

static struct text *of_block(void) {
    static struct text kept = {0, "kept"};

    kept.n++;
    return &kept;
}

static void line(const char *label, const char *s) {
    put_str(label);
    putchar(' ');
    put_str(s);
    put_nl();
}

// -- overrides ----------------------------------------------------------------------------------------

struct whole { struct pair p; int16_t v[3]; char s[6]; };
union either { int16_t i; char c[4]; struct pair p; struct { int16_t a, b; } q; };
struct holds { union either u; int16_t z; };

#define LIST_AFTER_MEMBER {.p.y = 1, .p = {2}}
#define LIST_AFTER_LIST {.v = {1, 2, 3}, .v = {9}}
#define LETTER_IN_STRING {.s = "abcde", .s[1] = 'x'}
#define STRING_AFTER_STRING {.s = "abcde", .s = "y"}
#define LIST_AFTER_STRING {.s = "abcde", .s = {'z'}}
#define OTHER_MEMBER {.u.p = {1, 2}, .u.q.a = 5, .z = 6}

struct whole g1 = LIST_AFTER_MEMBER, g2 = LIST_AFTER_LIST, g3 = LETTER_IN_STRING, g4 = STRING_AFTER_STRING, g5 = LIST_AFTER_STRING;
struct holds g6 = OTHER_MEMBER;

static void put_whole(const char *label, const struct whole *w) {
    put_str(label);

    int32_t all[11] = {w->p.x, w->p.y, w->v[0], w->v[1], w->v[2], w->s[0], w->s[1], w->s[2], w->s[3], w->s[4], w->s[5]};

    for (int i = 0; i < 11; i++) {
        putchar(' ');
        put_i32(all[i]);
    }
    put_nl();
}

static void put_holds(const char *label, const struct holds *h) {
    show(label, h->u.q.a * 100 + h->u.q.b * 10 + h->z);
}

int main(void) {
    line("plain", plain.s);
    line("braced", braced.s);
    line("letters", letters.s);
    line("bare", bare.s);
    line("named", named.s);
    show("sparse", sparse.s[0] + sparse.s[1] + sparse.s[2] + sparse.s[3]);
    line("again", again.s);
    show("empty", empty.s[0]);
    show("words", words.v[0] + words.v[1] * 100 + words.v[2] * 10000);
    show("left out", left_out.v[0] + left_out.v[1] * 10 + left_out.v[2] * 100);
    show("pairs", pairs.v[0].x * 1000 + pairs.v[0].y * 100 + pairs.v[1].x * 10 + pairs.v[1].y);
    show("unbraced", unbraced.v[0].x * 1000 + unbraced.v[0].y * 100 + unbraced.v[1].x * 10 + unbraced.v[1].y);
    show("rows", rows.v[0][0] * 1000 + rows.v[0][1] * 100 + rows.v[1][0] * 10 + rows.v[1][1]);
    line("names", names.v[1]);
    line("in tail", in_tail.s);
    line("past tail", past_tail.s);
    line("fixed", fixed.s);
    show("before", before());
    line("late", late.s);
    of_block();
    line("block", of_block()->s);
    show("calls", of_block()->n);
    show("size", sizeof plain == sizeof(struct text) && sizeof plain == sizeof empty);
    show("counts", plain.n + words.n * 10 + rows.n * 100);

    struct whole a1 = LIST_AFTER_MEMBER, a2 = LIST_AFTER_LIST, a3 = LETTER_IN_STRING, a4 = STRING_AFTER_STRING, a5 = LIST_AFTER_STRING;
    struct holds a6 = OTHER_MEMBER;

    put_whole("static 1", &g1);
    put_whole("static 2", &g2);
    put_whole("static 3", &g3);
    put_whole("static 4", &g4);
    put_whole("static 5", &g5);
    put_holds("static 6", &g6);
    put_whole("local 1", &a1);
    put_whole("local 2", &a2);
    put_whole("local 3", &a3);
    put_whole("local 4", &a4);
    put_whole("local 5", &a5);
    put_holds("local 6", &a6);
    return 0;
}
