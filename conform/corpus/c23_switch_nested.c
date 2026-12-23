// needs: c23
// `case` labels inside the statements nested in their `switch`, as C23 lets them be written: before a
// declaration, at the end of a block, beside `[[fallthrough]]`, and among labels of other kinds.

#include "conform.h"

// A label before a declaration in a loop's body: entered there, the declaration is reached and the
// object initialized.
static int before_declarations(int x) {
    int r = 0, i = 0;
    switch (x) {
    case 0:
        while (i < 3) {
            r += 100;
    case 1:
            int step = i + 1;
            i += step;
            r += step;
    default:
            constexpr int more = 10;
            r += more;
            i++;
        }
    }
    return r;
}

// Labels at the end of a block.
static int at_the_end(int x) {
    int r = 0;
    switch (x) {
        for (; r < 5; r++) {
            r += 2;
    case 0:
        }
        r += 100;
        break;
        if (x) {
            r = 9;
    default:
        }
        r += 1000;
    case 2:
    }
    return r;
}

static int fallthroughs(int x) {
    int r = 0;
    switch (x) {
    case 0:
        if (r == 0) {
            r += 1;
            [[fallthrough]];
        } else {
            r += 50;
            [[fallthrough]];
        }
    case 1:
        do {
            r += 10;
            [[fallthrough]];
    case 2:
            r += 100;
        } while (r < 300);
    }
    return r;
}

static int mixed_labels(int x) {
    int r = 0;
    switch (x) {
        {
    case 0: again: case 1:
            r += 3;
            if (r < 9)
                goto again;
    last: default:
            auto k = r + 1;
            r = k;
        }
    }
    if (r == 1)
        goto done;
    r += 100;
done:
    return r;
}

int main(void) {
    for (int x = 0; x < 4; x++) {
        show("before", before_declarations(x));
        show("end", at_the_end(x));
        show("fall", fallthroughs(x));
        show("mixed", mixed_labels(x));
    }
    return 0;
}
