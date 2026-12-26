# yalibc built with cmit — the first real-program run

yalibc (`~/dev/yalibc`) is a C library with its own suite of 977 programs.
Its runner builds the library and runs every program; `realprog/yalibc/` points the runner at cmit
in place of clang (D2100, [`realprog/yalibc/README.md`](../realprog/yalibc/README.md)).

- **Date:** 2026-12-18
- **EMIT:** branch `yalibc-run` off `dev` at `3c971af`; the fixes below on top
- **yalibc:** `92627cd`, its tree untouched

## Summary lines

| run | summary |
|---|---|
| clang, yalibc's own toolchain | `yalibc tests: 977 programs, 942 passed, 0 failed, 35 skipped (31 listed in tests/host/skip, 4 for a binary32 double alone); 0 preset failures` |
| cmit, before the fixes | `yalibc tests: 0 programs, 0 passed, 0 failed, 0 skipped; 0 preset failures` — 44 members fail (42, and the two `.S` of row 10), so no library is built |
| cmit with clang for refused members (D2101), before the fixes | `yalibc tests: 977 programs, 810 passed, 132 failed, 35 skipped (31 listed in tests/host/skip, 4 for a binary32 double alone); 0 preset failures` |
| cmit, after the fixes | `yalibc tests: 0 programs, 0 passed, 0 failed, 0 skipped; 0 preset failures` — 42 members fail (rows 3, 4, 6) |
| cmit with clang for refused members, after the fixes | `yalibc tests: 977 programs, 870 passed, 72 failed, 35 skipped (31 listed in tests/host/skip, 4 for a binary32 double alone); 0 preset failures` |

The runs after the fixes were made with a cmit binary built before sysl 0.21.0 was installed (EMIT
does not yet build with 0.21.0); its code differs from the branch's only in the source positions
`assign` gives a compound assignment's load.

The strict run stays at 0 programs until the three causes of member failures below are lifted: one
refused member is a failed library build. The fallback run builds all but 42 of the library's members
with cmit (those 42 with clang) and compiles every one of the 977 programs with cmit.

The preset check (each member `-fsyntax-only` for five other targets) and the `va_list` check
elsewhere do not run: cmit compiles for arm64 Darwin alone and has no `-fsyntax-only`.

## Triage

One row per distinct cause. "Members" are library members cmit refuses (each one alone fails the
strict build); "programs" are test programs that fail.

| # | class | cause | members | programs | reduction and diagnostic | clause |
|---|---|---|---|---|---|---|
| 1 | cmit bug — **fixed** (D2102) | a wider union member read after a narrower one was stored was poison whole at `-O1` | 0 | 57 (all 54 of `transcend/`, 3 of `scanf/`) | `union { float f; unsigned long u; } v; v.f = 3.25f; printf("%lx", v.u & 0xffffffff);` printed `0` (the load folded to `poison`) | §6.2.6.1p7 |
| 2 | cmit bug — **fixed** (D2103) | `E1 op= E2` read E1 before E2's call changed it | 0 | 3 (`posix_text/` strfmon, which counts through `snprintf`) | `static int n; static int f(void) { n += 5; return 0; } … n \|= f();` left `n` 0, not 5 | §6.5.16.2p3 |
| 3 | cmit gap | `__builtin_complex` (GCC's and clang's; yalibc's `CMPLX` and `_Complex_I`) is not read | 40 (`complex/`) | 28 (`complex/`, `tgmathhost/tgh_complex.c`) | `double _Complex z = __builtin_complex(1.0, 2.0);` → `error: '__builtin_complex' is not declared` | GNU C |
| 4 | cmit refusal — **fixed after this run** (D2325) | `cmit cannot lower a wide string literal yet` | 1 (`time/strftime.c`) | 30 (`wchar/`, `wio/`, `posix_wchar/`, `posix_locale/`, `posix_stdio/` wmemstream, `stdio/stdio_z_and_t…`, `link/wide-integers.c`) | `const wchar_t *s = L"ab";` | §6.4.5 |
| 5 | cmit bug — **fixed after this run** (D2325) | a wide literal is read as if `wchar_t` were 16 bits on a target whose `wchar_t` is 32 | 0 | 1 (`wchar/wide32_four_byte_characters_convert.c`), and more behind row 4 | `int a = L'\x10000';` → `hex escape sequence out of range`; `L'\U0001F600'` → `character too large for enclosing character literal type`; `sizeof L"\U0001F600"` is 12 (a surrogate pair), clang's 8 | §6.4.4.4p9, §6.4.5p6 |
| 6 | cmit refusal | `cmit cannot lower an integer converted to a pointer in a static initializer yet` | 1 (`locale/uselocale.c`: `static locale_t current = LC_GLOBAL_LOCALE;`, `((locale_t)-1)`) | 0 | `static void *p = (void *)-1;` | §6.6p7 |
| 7 | yalibc | `tgh_nc_*` define `__STDC_NO_COMPLEX__` themselves to test `<tgmath.h>` without complex types; cmit refuses a `#define` of a name §6.10.8 reserves, clang accepts it | 0 | 11 (`tgmathhost/tgh_nc_*.c`) | `#define __STDC_NO_COMPLEX__ 1` → `'__STDC_NO_COMPLEX__' cannot be defined as a macro` | §6.10.8p2 (undefined) |
| 8 | yalibc | `mth_second_names.c:121` passes `&dx`, a `volatile double *`, to `modf`'s `double *`: a constraint violation; clang warns, cmit refuses | 0 | 1 | `volatile double d; double x = modf(1.5, &d);` → `argument 2 of the function 'modf' of 'double *' from 'volatile double *' discards qualifiers` | §6.5.2.2p2, §6.5.16.1p1 |
| 9 | yalibc | `d32_strtod_reads_binary32.c` copies 4 bytes into an 8-byte `unsigned long` never written before and prints all 8: the upper 4 are indeterminate. clang's frame happens to hold 0; cmit's holds 1 | 0 | 1 | `unsigned long u; float f = 1; memcpy(&u, &f, 4); printf("%08lX", u);` | §6.2.6.1, §6.7.9p10 |
| 10 | environment | the port's `setjmp.S` and `sigsetjmp.S` are assembler; cmit has no assembler | 2 before `yalibc-cmit` sent them to clang's assembler; 0 since | 0 | `cmit: error: 'tests/host/port/src/setjmp.S' is neither C source (.c) nor something to link (.o, .a)` | — |

**Counts by class** (rows): cmit bug 3 (2 fixed, 1 follow-up), cmit gap 1, cmit refusal 2, yalibc 3,
environment 1. **By members blocked:** `__builtin_complex` 40, the wide string literal 1, the
integer-to-pointer static initializer 1. **By programs failing after the fixes:** the wide string
literal 30, `__builtin_complex` 28, yalibc's `__STDC_NO_COMPLEX__` 11, then one each.

Rows 7–9 are yalibc's to judge: the programs rely on what the standard leaves undefined, on a
constraint violation, and on indeterminate bytes, and pass under clang by its choices. Nothing was
changed in yalibc.

## Missing driver flags

The gcc-style option kinds these need (`dash_flag`, `dash_option`, `prefix_option`) arrived in sysl
0.21.0's `sysl.args`. After this run, dev took `-std=`, `-fsyntax-only`, `-isystem`, `-nostdinc`,
`-W…`, the `-f` family, `-march=` and `-x c` into the driver (D2120–D2127); the toolchain here was
written before them and does not use them yet. The toolchain expresses the
first group another way (D2100); the second has no stand-in.

| flag | what the toolchain does instead |
|---|---|
| `-std=c17` | passed on: yalibc is C17, and cmit's default is C23 (D2689) |
| `-fno-builtin` | nothing: cmit treats no library function as a builtin |
| `-ffp-contract=off` | nothing: cmit contracts nothing (`cmit.md` § `FP_CONTRACT`) |
| `-nostdinc` | an empty `--sysroot`; cmit's own headers still follow the `-I` directories |
| `-isystem <dir>` | `-I <dir>` |
| `-Wall -Werror` | dropped: cmit has no warnings to raise |
| `-dM -E` (`macros`) | `true`: cmit predefines none of the three macros the runner reads |
| `-Wl,<args>` | the program is linked by clang, not cmit |
| `-fsyntax-only` | none: the preset check does not run |
| `--target=<triple>` for other targets | none (not a flag gap: cmit has no such target) |
| `-x c`, `-dynamiclib`, `.S` and `.dylib` inputs | none: the host's services and the `.S` members are clang's |

## Follow-up items

- `__builtin_complex(re, im)`: two real floating arguments of one type, a complex of that type;
  constant when both are; `__has_builtin` true. Unblocks 40 members and 28 programs.
- Wide string literals on Darwin (rows 4 and 5): done since (D2325). Wide literals are decoded and laid
  out at the target's `wchar_t` width, 32 bits on Darwin and 16 on Bitty8. The suite has not been run
  again.
- An integer converted to a pointer in a static initializer (row 6): done since (D2514). The suite has not
  been run again.
- *(Done, D2350–D2356.)* D2102's known limit, a store through a named union member of a union, and the
  IR question it left, whether a load of a partly poison integer should be poison bitwise: a
  `load.indet` keeps every written byte, and the front end's freezes are gone.
