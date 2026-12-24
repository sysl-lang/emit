// needs: float double labels
// More values than there are registers, live at every target of a computed jump, some of them handed on
// rotated: the way to each label then has moves of its own, memory to memory among them (D2455, D2486).
#include "conform.h"

static int calls;
__attribute__((noinline)) static uint32_t step(uint32_t x) { calls++; return x * 7u + 1u; }

static void run(const uint8_t *pc, uint32_t n) {
    static void *const go[] = { &&add, &&turn, &&swap, &&call, &&mix, &&halt };
    uint32_t v0 = n + 0, v1 = n + 1, v2 = n + 2, v3 = n + 3, v4 = n + 4, v5 = n + 5, v6 = n + 6, v7 = n + 7, v8 = n + 8, v9 = n + 9;
    uint32_t v10 = n + 10, v11 = n + 11, v12 = n + 12, v13 = n + 13, v14 = n + 14, v15 = n + 15, v16 = n + 16, v17 = n + 17, v18 = n + 18, v19 = n + 19;
    uint32_t v20 = n + 20, v21 = n + 21, v22 = n + 22, v23 = n + 23, v24 = n + 24, v25 = n + 25, v26 = n + 26, v27 = n + 27, v28 = n + 28, v29 = n + 29;
    double d0 = n + 0.5, d1 = n + 1.5, d2 = n + 2.5, d3 = n + 3.5, d4 = n + 4.5, d5 = n + 5.5, d6 = n + 6.5, d7 = n + 7.5, d8 = n + 8.5, d9 = n + 9.5;
    uint32_t t;
    double u;

    goto *go[*pc++];
add:
    v0 += v1; v1 += v2; v2 += v3; v3 += v4; v4 += v5; v5 += v6;
    v6 += v7; v7 += v8; v8 += v9; v9 += v10; v10 += v11; v11 += v12;
    v12 += v13; v13 += v14; v14 += v15; v15 += v16; v16 += v17; v17 += v18;
    v18 += v19; v19 += v20; v20 += v21; v21 += v22; v22 += v23; v23 += v24;
    v24 += v25; v25 += v26; v26 += v27; v27 += v28; v28 += v29; v29 += v0;
    goto *go[*pc++];
turn:
    t = v0;
    v0 = v1; v1 = v2; v2 = v3; v3 = v4; v4 = v5; v5 = v6;
    v6 = v7; v7 = v8; v8 = v9; v9 = v10; v10 = v11; v11 = v12;
    v12 = v13; v13 = v14; v14 = v15; v15 = v16; v16 = v17; v17 = v18;
    v18 = v19; v19 = v20; v20 = v21; v21 = v22; v22 = v23; v23 = v24;
    v24 = v25; v25 = v26; v26 = v27; v27 = v28; v28 = v29; v29 = t;
    u = d0; d0 = d1; d1 = d2; d2 = d3; d3 = d4; d4 = d5; d5 = d6; d6 = d7; d7 = d8; d8 = d9; d9 = u;
    goto *go[*pc++];
swap:
    t = v0; v0 = v29; v29 = t; t = v3; v3 = v17; v17 = t; u = d1; d1 = d8; d8 = u;
    goto *go[*pc++];
call:
    v5 = step(v5); v28 ^= step(v11);
    goto *go[*pc++];
mix:
    d0 = d0 * 0.5 + d3; d1 = d1 * 0.5 + d4; d2 = d2 * 0.5 + d5; d3 = d3 * 0.5 + d6; d4 = d4 * 0.5 + d7;
    d5 = d5 * 0.5 + d8; d6 = d6 * 0.5 + d9; d7 = d7 * 0.5 + d0; d8 = d8 * 0.5 + d1; d9 = d9 * 0.5 + d2;
    if (v7 & 1) goto *go[*pc++];
    v7 += 3;
    goto *go[*pc++];
halt:
    show_x("v0", v0);
    show_x("v1", v1);
    show_x("v2", v2);
    show_x("v3", v3);
    show_x("v4", v4);
    show_x("v5", v5);
    show_x("v6", v6);
    show_x("v7", v7);
    show_x("v8", v8);
    show_x("v9", v9);
    show_x("v10", v10);
    show_x("v11", v11);
    show_x("v12", v12);
    show_x("v13", v13);
    show_x("v14", v14);
    show_x("v15", v15);
    show_x("v16", v16);
    show_x("v17", v17);
    show_x("v18", v18);
    show_x("v19", v19);
    show_x("v20", v20);
    show_x("v21", v21);
    show_x("v22", v22);
    show_x("v23", v23);
    show_x("v24", v24);
    show_x("v25", v25);
    show_x("v26", v26);
    show_x("v27", v27);
    show_x("v28", v28);
    show_x("v29", v29);
    show("d0", (int32_t)(d0 * 65536));
    show("d1", (int32_t)(d1 * 65536));
    show("d2", (int32_t)(d2 * 65536));
    show("d3", (int32_t)(d3 * 65536));
    show("d4", (int32_t)(d4 * 65536));
    show("d5", (int32_t)(d5 * 65536));
    show("d6", (int32_t)(d6 * 65536));
    show("d7", (int32_t)(d7 * 65536));
    show("d8", (int32_t)(d8 * 65536));
    show("d9", (int32_t)(d9 * 65536));
}

int main(void) {
    static const uint8_t a[] = { 0, 1, 2, 3, 4, 1, 1, 0, 4, 2, 3, 3, 1, 4, 0, 5 }, b[] = { 5 }, c[] = { 1, 4, 1, 4, 2, 2, 1, 0, 3, 5 };

    run(a, 1);
    run(b, 100);
    run(c, 77);
    show("calls", calls);
    return 0;
}
