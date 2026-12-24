// needs: i64 wide
// Where the members of a record go under `ms_struct`, `packed`, `aligned`, `#pragma pack` and `#pragma
// align`: a sample of random records mixing them. Each prints its size, its alignment, the offsets of its
// members that are no bit-fields, and a hash of its bytes after each member is written.

#include "conform.h"
#include <stddef.h>

#define MS __attribute__((ms_struct))
#define PK __attribute__((packed))
#define AL(n) __attribute__((aligned(n)))

enum E { E0, E1 = 0x7fffffff };

struct plain { unsigned short a : 11 AL(1); unsigned __int128 b : 100; char c; long long d : 40; };
struct MS units { unsigned char a : 1; _Bool b[3]; short : 16; unsigned short d : 7 AL(16); unsigned short : 2; unsigned long long f : 64; unsigned char g : 6; };
struct MS inner { union PK { long long : 5; _Bool a : 1; } __attribute__((packed, aligned(1))); short b : 2; unsigned __int128 c : 84; _Bool d : 1; };
struct outer { _Bool a : 1; char b : 1; unsigned c; __int128 d AL(2); struct inner e PK; unsigned long long f : 1; };
#pragma ms_struct on
struct ends { char a : 1; unsigned long long : 0; };
struct parts { unsigned __int128 a : 114; unsigned char b : 3; union { enum E c; unsigned long long d : 1; short e[3]; unsigned f : 19; }; };
struct after { char a; long long : 0; char b : 1; short : 0; short : 0; char c : 1; long d; int e : 5; };
#pragma pack(1)
union whole { unsigned char : 0; unsigned long long a; struct { long long b : 1; _Bool c : 1; enum E : 10; unsigned d[3]; }; unsigned char e : 8; } PK;
struct tight { char a; int b : 3; long long c : 33; char d : 1; AL(8) short e; };
#pragma ms_struct reset
#pragma pack()
struct PK AL(4) early;
struct early { signed char a[1]; unsigned long long b; __int128 c : 74; unsigned e; };
struct loose { _Bool : 1; void *b; long long : 0; struct units d AL(1); };
#pragma pack(push, here, 4)
struct four { long a : 22; int b; unsigned char c; double d; union { unsigned short e : 16 AL(4); struct early f; }; long g; };
#pragma options align=packed
struct snug { char a; double b; int c : 30; int d : 30; };
#pragma align=natural
struct roomy { char a; double b; int c : 30; int d : 30; };
#pragma options align=reset
struct snug2 { char a; long b; };
#pragma pack(pop, here)
struct MS AL(8) last { unsigned long long a[2]; _Bool b : 1; char : 0; int c : 7; unsigned d : 25; };

static void clear(void *p, uint32_t n) {
    unsigned char *b = p;
    while (n-- > 0)
        b[n] = 0;
}

static void fill(void *p, uint32_t n) {
    unsigned char *b = p;
    while (n-- > 0)
        b[n] = (unsigned char)(n + 1);
}

static uint32_t hash(uint32_t h, const void *p, uint32_t n) {
    const unsigned char *b = p;
    for (uint32_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}

// Opens the block for the record `t`, writes its bit-field `m` or its plain member `m`, and closes it.
#define OPEN(t) { static t r; uint32_t h = 2166136261u; put_str(#t); putchar(' '); put_u32((uint32_t)sizeof r); putchar(' '); put_u32((uint32_t)_Alignof(t));
#define BIT(m, v) clear(&r, sizeof r); r.m = (v); h = hash(h, &r, sizeof r); h = hash(h, (unsigned char[1]){ r.m == (v) }, 1);
#define MEM(m) clear(&r, sizeof r); fill(&r.m, sizeof r.m); h = hash(h, &r, sizeof r); putchar(' '); put_u32((uint32_t)((unsigned char *)&r.m - (unsigned char *)&r));
#define CLOSE put_str(" "); put_x32(h); put_nl(); }

static struct units started = { .a = 1, .d = 77, .f = 0x123456789abcdef0, .g = 33 };
static struct tight begun = { .a = 1, .b = -2, .c = -3, .d = -1, .e = 9 };

int main(void) {
    OPEN(struct plain) BIT(a, 1234) BIT(b, ((unsigned __int128)0x987654321 << 64) | 5) MEM(c) BIT(d, -77) CLOSE
    OPEN(struct units) BIT(a, 1) MEM(b) BIT(d, 99) BIT(f, 0xfedcba9876543210) BIT(g, 45) CLOSE
    OPEN(struct inner) BIT(a, 1) BIT(b, -2) BIT(c, ((unsigned __int128)0xabcde << 64) | 7) BIT(d, 1) CLOSE
    OPEN(struct outer) BIT(a, 1) BIT(b, -1) MEM(c) MEM(d) MEM(e) BIT(f, 1) CLOSE
    OPEN(struct ends) BIT(a, -1) CLOSE
    OPEN(struct parts) BIT(a, ((unsigned __int128)0x3ffff << 64) | 9) BIT(b, 5) MEM(c) BIT(d, 1) MEM(e) BIT(f, 300000) CLOSE
    OPEN(struct after) MEM(a) BIT(b, -1) BIT(c, -1) MEM(d) BIT(e, -9) CLOSE
    OPEN(union whole) MEM(a) BIT(b, -1) BIT(c, 1) MEM(d) BIT(e, 200) CLOSE
    OPEN(struct tight) MEM(a) BIT(b, 3) BIT(c, 0x7fffffff) BIT(d, -1) MEM(e) CLOSE
    OPEN(struct early) MEM(a) MEM(b) BIT(c, -12345) MEM(e) CLOSE
    OPEN(struct loose) MEM(b) MEM(d) CLOSE
    OPEN(struct four) BIT(a, -99) MEM(b) MEM(c) MEM(d) BIT(e, 40000) MEM(f) MEM(g) CLOSE
    OPEN(struct snug) MEM(a) MEM(b) BIT(c, 1000) BIT(d, -1000) CLOSE
    OPEN(struct roomy) MEM(a) MEM(b) BIT(c, 1000) BIT(d, -1000) CLOSE
    OPEN(struct snug2) MEM(a) MEM(b) CLOSE
    OPEN(struct last) MEM(a) BIT(b, 1) BIT(c, -5) BIT(d, 7654321) CLOSE
    show_x("static units", hash(2166136261u, &started, sizeof started));
    show_x("static tight", hash(2166136261u, &begun, sizeof begun));
    return 0;
}
