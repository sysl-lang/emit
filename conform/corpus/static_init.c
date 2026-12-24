// Static objects initialized by compound literals, whole and in part, by casts to a union, by addresses that
// are numbers, with the designators C had none of before C99, and with more than they have room for.

#include "conform.h"

struct pair { int16_t x, y; };
struct outer { struct pair p; int16_t z; struct pair v[2]; };
union either { int16_t i; const char *s; struct pair p; };
struct tagged { int16_t tag; union either u; };
struct tail { int16_t n; struct pair v[]; };
union open { int16_t n; int16_t v[]; };

// -- compound literals ----------------------------------------------------------------------------------

struct pair whole = (struct pair){1, 2};
struct outer part = {(struct pair){3, 4}, 5, {(struct pair){6}, {7, 8}}};
struct outer nested = (struct outer){(struct pair){.y = 1}, 2, {[1] = (struct pair){3, 4}}};
struct pair ranged[8] = {[1 ... 6] = (struct pair){5, 6}, [3].y = 9};
struct pair chosen = 1 ? (struct pair){1, 1} : (struct pair){2, 2};
struct tail tail = {2, {(struct pair){1, 2}, {3, 4}}};
int16_t from_list[] = (int16_t[]){10, 20, 30};
int16_t scalar = (int16_t){7} + 1;
int16_t *address = (int16_t *){&scalar};

static int16_t in_function(void) {
    static struct pair kept = (struct pair){40, 2};

    kept.x++;
    return kept.x + kept.y;
}

static int16_t in_local(int16_t n) {
    int16_t a[] = (int16_t[]){n, n + 1};

    return a[0] * 100 + a[1];
}

// -- casts to a union -----------------------------------------------------------------------------------

static union either of_text = (union either)(const char *)"text";
struct tagged tags[3] = {{1, (union either)(int16_t)11}, {2, (union either)(struct pair){12, 13}}};

// -- addresses that are numbers -------------------------------------------------------------------------

#define PLACE(t, m) ((int)(uintptr_t)&((t *)0)->m)

char sized[PLACE(struct outer, z) + 1];
int place = PLACE(struct outer, v[1].y);
int16_t *numbered = (int16_t *)16;
enum { OF_Z = PLACE(struct outer, z) };

// -- designators before C99's, and excess ---------------------------------------------------------------

struct pair old = {y: 3, x: 4};
int16_t no_equals[4] = {[2] 5, 6};
int16_t full[2] = {1, 2, 3, 4};
char cut[3] = "abcdef";

// -- a union's flexible member --------------------------------------------------------------------------

union open open = {.v = {1, 2, 3, 4}};
int16_t after = 77;

int main(void) {
    show("whole", whole.x * 10 + whole.y);
    show("part", part.p.x * 1000 + part.p.y * 100 + part.z * 10 + part.v[0].x);
    show("part tail", part.v[0].y * 100 + part.v[1].x * 10 + part.v[1].y);
    show("nested", nested.p.x * 1000 + nested.p.y * 100 + nested.z * 10 + nested.v[0].x);
    show("nested tail", nested.v[1].x * 10 + nested.v[1].y);

    for (int i = 0; i < 8; i++)
        show("ranged", ranged[i].x * 10 + ranged[i].y);

    show("chosen", chosen.x * 10 + chosen.y);
    show("tail", tail.v[0].x * 1000 + tail.v[0].y * 100 + tail.v[1].x * 10 + tail.v[1].y);
    show("list", from_list[2] + (int)(sizeof from_list / sizeof from_list[0]));
    show("scalar", scalar);
    *address = 9;
    show("address", scalar);
    in_function();
    show("function", in_function());
    show("local", in_local(4));
    put_str(of_text.s);
    put_nl();
    show("tag 1", tags[0].tag * 100 + tags[0].u.i);
    show("tag 2", tags[1].tag * 10000 + tags[1].u.p.x * 100 + tags[1].u.p.y);
    show("tag 3", tags[2].tag + tags[2].u.i);
    show("sized", (int)sizeof sized);
    show("place", place);
    show("numbered", (int)(uintptr_t)numbered);
    show("constant", OF_Z);
    show("old", old.x * 10 + old.y);
    show("no equals", no_equals[1] * 100 + no_equals[2] * 10 + no_equals[3]);
    show("full", full[0] * 10 + full[1]);
    show("cut", cut[0] == 'a' && cut[2] == 'c');
    show("open", open.v[0] * 1000 + open.v[1] * 100 + open.v[2] * 10 + open.v[3]);
    show("open size", (int)sizeof open);
    show("after", after);
    return 0;
}
