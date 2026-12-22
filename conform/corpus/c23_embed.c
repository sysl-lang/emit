// needs: c23
// C23's `#embed` and `__has_embed` (§6.10.4, §6.10.1): a resource as a static and a local character
// array, with `limit`, `prefix`, `suffix` and `if_empty`, in an `int` array, a structure, a scalar and
// a call's arguments, and what `__has_embed` answers. `embed_data.h` is the resource: `HELLO é` and a
// newline, nine bytes, two of them past 127.

#include "conform.h"

static const unsigned char whole[] = {
#embed "embed_data.h"
};

static const char text[] = {
#embed "embed_data.h" suffix(, 0)
};

static signed char wide[12] = {
#embed "embed_data.h"
};

static int numbers[] = {
#embed "embed_data.h" prefix(1000,) suffix(, 2000)
};

struct record {
    char tag[2];
    int rest;
};

static const struct record record = {
#embed "embed_data.h" limit(3)
};

static const char none[] = {
#embed "embed_data.h" limit(0) prefix(1,) if_empty('n', 'o', 'n', 'e', 0)
};

static int three(int a, int b, int c) {
    return a * 100 + b * 10 + c;
}

static void dump(const void *p, unsigned n) {
    const unsigned char *s = p;
    for (unsigned i = 0; i < n; i++)
        put_x8(s[i]);
    put_nl();
}

static void say(uint32_t v) {
    put_u32(v);
    put_nl();
}

int main(void) {
    char local[] = {
#embed "embed_data.h" limit(5) suffix(, 0)
    };
    int one = {
#embed "embed_data.h" limit(1)
    };
    dump(whole, sizeof whole);
    put_str(text);
    dump(wide, sizeof wide);
    put_str(local);
    put_nl();
    say(sizeof numbers / sizeof numbers[0]);
    say((uint32_t)numbers[0]);
    say((uint32_t)numbers[7]);
    say((uint32_t)numbers[10]);
    dump(record.tag, 2);
    say((uint32_t)record.rest);
    put_str(none);
    put_nl();
    say((uint32_t)one);
    say((uint32_t)three(
#embed "embed_data.h" limit(3)
    ));
    say(sizeof (char[]){
#embed "embed_data.h" limit(4)
    });
#if __has_embed("embed_data.h") == __STDC_EMBED_FOUND__
    put_str("found ");
#endif
#if __has_embed("embed_data.h" limit(0)) == __STDC_EMBED_EMPTY__
    put_str("empty ");
#endif
#if __has_embed("no_such_resource") == __STDC_EMBED_NOT_FOUND__
    put_str("missing");
#endif
    put_nl();
    return 0;
}
