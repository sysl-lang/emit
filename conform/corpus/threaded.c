// needs: labels
// A threaded interpreter written with GNU's labels as values: each instruction ends in a `goto *` of its
// own, through a table of label addresses, through code made of addresses, and through a table of distances
// between labels. It computes factorials, greatest common divisors and a count of primes; and a coroutine
// keeps its place as a label.

#include "conform.h"

enum { PUSH, ADD, SUB, MUL, LT, JZ, JMP, LOAD, STORE, DUP, SWAP, OVER, DROP, REM, GET, PUT, HALT, OPS };

static uint32_t steps;

// Token threading: the table is of addresses, the code of small numbers.
static int32_t token(const int16_t *code, int32_t arg) {
    static const void *const table[OPS] = {
        [PUSH] = &&push, [ADD] = &&add, [SUB] = &&sub, [MUL] = &&mul, [LT] = &&lt, [JZ] = &&jz,
        [JMP] = &&jmp, [LOAD] = &&load, [STORE] = &&store, [DUP] = &&dup, [SWAP] = &&swap,
        [OVER] = &&over, [DROP] = &&drop, [REM] = &&rem, [GET] = &&get, [PUT] = &&put, [HALT] = &&halt,
    };
    int32_t stack[8], *sp = stack, locals[4];
    uint8_t memory[64];
    const int16_t *pc = code;
    uint32_t n = 0;
    int k;

    for (k = 0; k < 64; k++)
        memory[k] = 0;

    for (k = 0; k < 4; k++)
        locals[k] = k == 0 ? arg : 0;

#define NEXT do { n++; goto *table[*pc++]; } while (0)
    NEXT;
push:
    *sp++ = *pc++;
    NEXT;
add:
    sp--;
    sp[-1] += sp[0];
    NEXT;
sub:
    sp--;
    sp[-1] -= sp[0];
    NEXT;
mul:
    sp--;
    sp[-1] *= sp[0];
    NEXT;
lt:
    sp--;
    sp[-1] = sp[-1] < sp[0];
    NEXT;
jz: {
    int16_t to = *pc++;

    if (*--sp == 0)
        pc = code + to;
    NEXT;
}
jmp:
    pc = code + *pc;
    NEXT;
load:
    *sp++ = locals[*pc++];
    NEXT;
store:
    locals[*pc++] = *--sp;
    NEXT;
dup:
    sp[0] = sp[-1];
    sp++;
    NEXT;
swap: {
    int32_t t = sp[-1];

    sp[-1] = sp[-2];
    sp[-2] = t;
    NEXT;
}
over:
    sp[0] = sp[-2];
    sp++;
    NEXT;
drop:
    sp--;
    NEXT;
rem:
    sp--;
    sp[-1] %= sp[0];
    NEXT;
get:
    sp[-1] = memory[sp[-1]];
    NEXT;
put:
    sp -= 2;
    memory[sp[1]] = (uint8_t)sp[0];
    NEXT;
halt:
    steps = n;
    return sp[-1];
#undef NEXT
}

// Direct threading: the code is the addresses themselves, translated once by the function that has the
// labels, so an instruction is one load and one jump.
static int32_t direct(const uint8_t *program, int len, int32_t x) {
    void *code[16];
    void *ops[] = {&&inc, &&dbl, &&neg, &&skip, &&done};
    void **ip = code;
    int i;

    for (i = 0; i < len; i++)
        code[i] = ops[program[i]];

    goto **ip++;
inc:
    x++;
    goto **ip++;
dbl:
    x *= 2;
    goto **ip++;
neg:
    x = -x;
    goto **ip++;
skip:
    ip += x < 0;
    goto **ip++;
done:
    return x;
}

// The GCC manual's position-independent table: distances from one label, which need no relocation.
static uint32_t offsets(const char *s) {
    static const int32_t to[] = {&&end - &&end, &&digit - &&end, &&letter - &&end, &&other - &&end};
    uint32_t h = 0;
    int kind;

again:
    kind = *s == 0 ? 0 : *s >= '0' && *s <= '9' ? 1 : *s >= 'a' && *s <= 'z' ? 2 : 3;
    goto *(&&end + to[kind]);
digit:
    h = h * 10u + (uint32_t)(*s++ - '0');
    goto again;
letter:
    h = (h << 5) ^ (uint32_t)(*s++ - 'a');
    goto again;
other:
    h = (h << 3) | (h >> 29);
    s++;
    goto again;
end:
    return h;
}

// A label kept while the function is left and entered again, as a coroutine keeps its place.
static void *place;
static int32_t count;

static int32_t resume(void) {
    if (place)
        goto *place;

    for (count = 0; count < 3; count++) {
        place = &&back;
        return count * 10;
    back:;
    }

    place = &&over;
over:
    return -1;
}

static const int16_t factorial[] = {
    PUSH, 1, STORE, 1,
    LOAD, 0, JZ, 24,
    LOAD, 0, LOAD, 1, MUL, STORE, 1,
    LOAD, 0, PUSH, 1, SUB, STORE, 0,
    JMP, 4,
    LOAD, 1, HALT,
};

static const int16_t gcd[] = {
    PUSH, 252, LOAD, 0,
    DUP, JZ, 12,
    SWAP, OVER, REM,
    JMP, 4,
    DROP, HALT,
};

// Marks the composites below 64, and counts the rest from 2.
static const int16_t sieve[] = {
    PUSH, 2, STORE, 1,
    LOAD, 1, PUSH, 64, LT, JZ, 52,
    LOAD, 1, GET, JZ, 18, JMP, 43,
    LOAD, 2, PUSH, 1, ADD, STORE, 2,
    LOAD, 1, STORE, 3,
    LOAD, 3, PUSH, 64, LT, JZ, 43,
    PUSH, 1, LOAD, 3, PUT,
    JMP, 55,
    LOAD, 1, PUSH, 1, ADD, STORE, 1, JMP, 4,
    LOAD, 2, HALT,
    LOAD, 3, LOAD, 1, ADD, STORE, 3, JMP, 29,
};

int main(void) {
    static const uint8_t p[] = {0, 1, 2, 3, 0, 1, 4};
    int32_t k;

    for (k = 0; k <= 12; k += 3) {
        show("factorial", token(factorial, k));
        show("  steps", (int32_t)steps);
    }

    show("gcd", token(gcd, 105));
    show("  steps", (int32_t)steps);
    show("primes", token(sieve, 0));
    show("  steps", (int32_t)steps);

    for (k = -3; k <= 3; k++)
        show("direct", direct(p, 7, k));

    show_x("offsets", offsets(""));
    show_x("offsets", offsets("1234"));
    show_x("offsets", offsets("ab 12 z9-Q0"));

    for (k = 0; k < 5; k++)
        show("resume", resume());

    return 0;
}
