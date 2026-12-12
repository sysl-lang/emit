// A stack-machine bytecode interpreter: a dispatch loop over a switch, running a program that sums
// i * i mod 7 for i below a bound.
#include <stdio.h>
#include <stdlib.h>

enum op { PUSH, LOAD, STORE, ADD, SUB, MUL, MOD, LT, JZ, JMP, HALT };

static const int code[] = {
    PUSH, 0, STORE, 0,           //  0: i = 0
    PUSH, 0, STORE, 1,           //  4: acc = 0
    LOAD, 0, LOAD, 2, LT, JZ, 38, //  8: while i < n
    LOAD, 1, LOAD, 0, LOAD, 0, MUL, PUSH, 7, MOD, ADD, STORE, 1, // 15: acc += i * i % 7
    LOAD, 0, PUSH, 1, ADD, STORE, 0, //  28: i += 1
    JMP, 8,                      // 35
    HALT,                        // 37
    HALT,                        // 38
};

static int run(int n) {
    int stack[64], vars[4];
    int sp = 0, pc = 0;

    vars[2] = n;
    for (;;) {
        switch (code[pc++]) {
        case PUSH:
            stack[sp++] = code[pc++];
            break;
        case LOAD:
            stack[sp++] = vars[code[pc++]];
            break;
        case STORE:
            vars[code[pc++]] = stack[--sp];
            break;
        case ADD:
            sp--;
            stack[sp - 1] += stack[sp];
            break;
        case SUB:
            sp--;
            stack[sp - 1] -= stack[sp];
            break;
        case MUL:
            sp--;
            stack[sp - 1] *= stack[sp];
            break;
        case MOD:
            sp--;
            stack[sp - 1] %= stack[sp];
            break;
        case LT:
            sp--;
            stack[sp - 1] = stack[sp - 1] < stack[sp];
            break;
        case JZ:
            if (stack[--sp] == 0)
                pc = code[pc];
            else
                pc++;
            break;
        case JMP:
            pc = code[pc];
            break;
        case HALT:
            return vars[1];
        default:
            return -1;
        }
    }
}

int main(int argc, char **argv) {
    int iters = argc > 1 ? atoi(argv[1]) : 250;
    unsigned sum = 0;

    // The bound keeps i * i inside an int.
    for (int it = 0; it < iters; it++)
        sum = sum * 31u + (unsigned)run(40000 + it);
    printf("interp: %u\n", sum);
    return 0;
}
