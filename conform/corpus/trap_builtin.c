// `__builtin_trap` from C, reached through a function pointer after a loop has run, stops the program at
// a trap. It writes nothing first (see `trap_div.ir`).

static volatile int n = 5;

static void stop(void) {
    __builtin_trap();
}

int main(void) {
    void (*f)(void) = stop;
    int s = 0;
    for (int i = 0; i < n; i++)
        s += i;
    if (s == 10)
        f();
    return s;
}
