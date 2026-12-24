// needs: hosted
// Functions run before and after `main`, in the order of their priorities and not of the text, and symbols
// that are other names of a function and of objects, called, read, written and compared (D2523, D2524).
#include "conform.h"

static uint32_t trail;
static void step(const char *who, uint32_t digit) { trail = trail * 10u + digit; show(who, (int32_t)trail); }

__attribute__((constructor)) static void late(void) { step("late", 5); }
__attribute__((constructor(300))) static void third(void) { step("third", 3); }
__attribute__((constructor(200))) static void first(void) { step("first", 1); }
__attribute__((constructor(200))) static void second(void) { step("second", 2); }
void fourth(void) __attribute__((__constructor__(400), __destructor__(400)));
void fourth(void) { step("fourth", 4); }

__attribute__((destructor)) static void leave_second(void) { step("leave_second", 7); }
__attribute__((destructor)) static void leave_first(void) { step("leave_first", 6); }
__attribute__((destructor(200))) static void leave_last(void) { step("leave_last", 9); }

int32_t count = 10;
uint16_t row[4] = { 1, 2, 3, 4 };
int32_t add(int32_t a, int32_t b) { count++; return a + b; }

#pragma weak other_add = add
#pragma weak other_count = count
#pragma weak other_row = row
#pragma weak other_late = add

int32_t other_add(int32_t a, int32_t b);
int32_t other_late(int32_t a, int32_t b);
extern int32_t other_count;
extern uint16_t other_row[4];

// The table's addresses are the link's to fill in.
static int32_t (*const table[])(int32_t, int32_t) = { add, other_add, other_late };
static int32_t *const counts[] = { &count, &other_count };

__attribute__((noinline)) static int32_t through(int32_t *a, int32_t *b) {
    *a = 40;
    *b += 2;
    return *a;
}

int main(void) {
    show("main", (int32_t)trail);
    show("called", other_add(20, 3));
    show("count", other_count);
    count = 77;
    show("read", other_count);
    other_count = 5;
    show("written", count);
    show("one place", through(&count, &other_count));
    other_row[2] = 9;
    show("row", row[2] + other_row[3]);
    for (int i = 0; i < 3; i++) show("table", table[i](i, 100) + (table[i] == add) * 1000);
    show("same", (&other_add == &add) + (counts[0] == counts[1]) * 2 + (&other_row[1] == &row[1]) * 4);
    show("differ", (&other_count != &count) + ((void *)&other_row == (void *)&count) * 2);
    show("count", *counts[1]);
    return 3;
}
