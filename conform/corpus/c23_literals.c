// needs: c23 float double
// C23's literals: binary constants, digit separators in integers and floating constants, the `u8`
// character constant and a `u8` string's bytes, each computed and written.

#include "conform.h"

int main(void) {
    show_x("bin", 0b1011);
    show_x("BIN", 0B1111'0000);
    show("bin zero", 0b0);
    show("bin max byte", 0b1111'1111);
    show_x("bin u", 0b1010u);
    show("sep dec", 1'000'000);
    show_x("sep hex", 0xDE'AD'BE'EF);
    show("sep oct", 0'17);
    show("sep one", 1'2'3);
    show_x("bin sum", 0b11 + 0x1'0 + 010);
    show("sep float", (int)(1'0.5'0 * 100));
    show("sep exp", (int)(1.5e1'0 / 1e9));
    show("sep double", (int)(2.5'5 * 4));

    show("u8 char", u8'x');
    show("u8 char nl", u8'\n');
    show("u8 type", (int)sizeof(u8'x'));
    show("u8 str", u8"é"[0]);
    show("u8 str 2", u8"é"[1]);
    show("u8 str len", (int)sizeof(u8"é"));
    show("u8 ascii", u8"A"[0]);
    return 0;
}
