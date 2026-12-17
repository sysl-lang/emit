// Strings: literals with escapes, arrays initialised from literals (exactly filled, longer than the
// literal, sized by it), the program's own length, comparison, copy and search, and adjacent literals
// joined.

#include "conform.h"

static int length(const char *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static int compare(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static char *copy(char *d, const char *s) {
    char *r = d;
    while ((*d++ = *s++))
        ;
    return r;
}

static const char *find(const char *s, char c) {
    for (; *s; s++)
        if (*s == c)
            return s;
    return 0;
}

int main(void) {
    put_str("tab\there\n");
    put_str("quote\" backslash\\ apostrophe\'\n");
    put_str("octal \101\102\103 hex \x44\x45\n");
    char exact[4] = "abc";
    char roomy[8] = "xy";
    char sized[] = "sized";
    show("sizeof exact", (int)sizeof exact);
    show("sizeof sized", (int)sizeof sized);
    show("roomy[5]", roomy[5]);
    show("len exact", length(exact));
    show("len empty", length(""));
    show("cmp eq", compare("same", "same"));
    show("cmp lt", compare("abc", "abd") < 0);
    show("cmp prefix", compare("ab", "abc") < 0);
    show("cmp high", compare("\xff", "a") > 0);
    char buf[32];
    put_str(copy(buf, "copied"));
    put_nl();
    copy(buf + 6, " and joined");
    put_str(buf);
    put_nl();
    const char *at = find("hello, world", 'w');
    put_str(at);
    put_nl();
    show("not found", find("abc", 'z') == 0);
    put_str("one " "two " "three\n");
    show("index", "0123456789"[7] - '0');
    sized[0] = 'S';
    put_str(sized);
    put_nl();
    return length("twenty-two characters!");
}
