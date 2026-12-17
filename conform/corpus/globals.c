// Globals and statics: initialised, zero-initialised, `const`, static locals that keep their value from
// call to call, globals holding the addresses of other globals and of functions, an initialised array
// of structs, and partial initialisers whose rest is zero.

#include "conform.h"

int32_t counter = 5;
uint8_t zeroed[32];
static int16_t partial[8] = {1, 2, 3};
static const uint32_t table[] = {0x01020304u, 0xa0b0c0d0u, 0xffffffffu, 0};
static int32_t target = 1234;
static int32_t *pointer = &target;
static const char *names[] = {"zero", "one", "two"};
static const uint32_t *into_table = &table[2];

struct entry {
    uint8_t key;
    int16_t value;
    const char *label;
};

static struct entry entries[] = {
    {1, -1, "a"},
    {2, 300, "bb"},
    {3, -32768, "ccc"},
};

static int next_id(void) {
    static int id = 100;
    return id++;
}

static int calls(void) {
    static int n;
    return ++n;
}

static int twice(int x) {
    return 2 * x;
}

static int (*const fp)(int) = twice;

int main(void) {
    show("counter", counter);
    counter += 10;
    show("counter+10", counter);
    int z = 0;
    for (int i = 0; i < 32; i++)
        z += zeroed[i];
    show("zeroed", z);
    zeroed[31] = 9;
    show("zeroed[31]", zeroed[31]);
    for (int i = 0; i < 8; i++)
        put_i32(partial[i]);
    put_nl();
    for (int i = 0; i < 4; i++)
        show_x("table", table[i]);
    show("*pointer", *pointer);
    *pointer = 4321;
    show("target", target);
    put_str(names[2]);
    put_nl();
    show_x("*into_table", *into_table);
    show_x("into_table[-2]", into_table[-2]);
    for (int i = 0; i < 3; i++) {
        put_i32(entries[i].key);
        putchar(' ');
        put_i32(entries[i].value);
        putchar(' ');
        put_str(entries[i].label);
        put_nl();
    }
    show("id", next_id());
    show("id", next_id());
    show("id", next_id());
    calls();
    calls();
    show("calls", calls());
    show("fp", fp(21));
    return counter + next_id();
}
