# cmit — lowering C to EMIT IR

cmit is EMIT's C front end. It reads **C23** by default (D2689), and C17, C11 and C99 under `-std=`.
[`c23.md`](c23.md) and [`c17.md`](c17.md) inventory what each edition adds, with its design, and name
what is refused: the decimal and `_FloatN` types, which the standard leaves optional (D2690). This page
describes the command and the **lowering** of a checked translation unit to an EMIT IR module ([`ir.md`](ir.md)).

**Decided (Claude, 2026-12-10, D46):** the lowering described on this page, with the bit-field rule
below (D13); the reasons are in the decision log, [`decisions.md`](decisions.md).

## The `cmit` command

```
sysl build -p driver          writes driver/cmit
driver/cmit hello.c -o hello  a native arm64 macOS executable
```

`cmit` compiles each `.c` input with cmit and EMIT's AArch64 backend, writes Mach-O objects with EMIT's
own encoder, and links them, with any `.o`, `.a`, `-l` and `-L` in the order given, through `clang -arch
arm64` (D37, D185). **Decided (Claude, 2026-12-11, D186–D190).**

| option | what it does |
|---|---|
| *(none)* | link an executable: `a.out`, or `-o <file>` |
| `-c` | an object per C input: `<name>.o` in the current directory, or `-o` with one input |
| `-S` | each C input's final machine code as **MIR text** (`mir 1 aarch64 final`), not assembler source (D188) |
| `-E` | each C input's preprocessed tokens: a line break where a source line began, a space where there was white space, no line markers |
| `-E -dM` | instead, each C input's macros at its end, one `#define` line each as clang writes it, sorted by name; `-dM` without `-E` does nothing (D2130) |
| `--emit-ir` | each C input's EMIT IR; at `-O1` and above after the optimiser, run at the target's costs as the compile runs it (D956) |
| `-fsyntax-only` | each C input preprocessed and checked, its diagnostics printed, nothing lowered or written; refused with `-o` (D2122) |
| `-o <file>` | the output's name; `-S`, `-E` and `--emit-ir` print to standard output without it |
| `-O0`, `-O1`, `-O2` | the optimisation level, the last counting; the level only in `-O`'s own word, so a bare `-O` (even before `1`) is refused (D271, D2120) |
| `-std=<edition>` | the edition: `c99`, `c11`, `c17`/`c18`, `c23`/`c2x` (C23 is the default, D2689), `iso9899:<year>`, and each `gnu` form as its year's edition; joined only, the last counting; `c89`/`c90` refused by name (D2121) |
| `-x c`, `-x none` | every later input read as C whatever its name, or by name again; any other language refused (D2127) |
| `-ffreestanding`, `-fhosted` | a freestanding or hosted unit (`__STDC_HOSTED__`), the last counting (D2125) |
| `-fwrapv`, `-fno-wrapv`, `-fcheck` | signed arithmetic wraps; arithmetic undefined behaviour traps (§ Arithmetic, D2125) |
| `-fno-builtin[-<name>]`, `-f[no-]strict-aliasing`, `-ffp-contract=off\|on\|fast\|fast-honor-pragmas` | accepted, no effect: each asks for what cmit already does (D2125); every other `-f` word is refused |
| `-Werror`, `-Wno-error` | a warning fails its unit and is printed as `error:`, the last counting (D2124) |
| `-W<name>`, `-Wno-<name>`, `-pedantic` | accepted, no effect: cmit's warnings are a fixed set, always on; `-Werror=<name>`, `-Wa,`, `-Wp,` refused (D2124) |
| `-pedantic-errors` | the warnings clang counts as extensions are errors (D2132), and so, in the unit's own file, are the extensions of § Headers that cmit reads in silence without it (D2495) |
| `-w` | no warning printed or fatal, `-Werror` and `-pedantic-errors` included (D2133) |
| `-ansi` | `-std=c89`, refused as it is (D2134) |
| `-fPIC`, `-fpic`, `-fPIE`, `-fpie`, `-fno-` forms | accepted, no effect on Darwin, whose code is always position independent; refused on Bitty8 (D2135) |
| `-Wl,<a>,…` | to the linker; EMIT's takes `-e <symbol>`, `-dead_strip`, `-dead_strip_dylibs`, `-no_warn_duplicate_libraries` (D2131) |
| `-dynamiclib`, `-shared` | a dynamic library, by the system's linker (D2136) |
| `-march=native` | the one `-march` taken, on aarch64-darwin; every other name refused (D2126) |
| `-I <dir>` | search `<dir>` for `#include`, in order, before cmit's own headers |
| `-isystem <dir>` | searched after every `-I`, before cmit's own headers (D2123) |
| `-nostdinc` | search only the `-I` and `-isystem` directories (D2123) |
| `--sysroot <dir>` | the C library's headers and libraries are under `<dir>`; else `$SDKROOT`, else the SDK `xcrun` names (D778) |
| `-D <name>[=<value>]`, `-U <name>` | define (to 1 when no value is given) or undefine, in order |
| `-L <dir>`, `-l <name>` | passed to the linker in place |
| `--target <name>` | `aarch64-darwin`, the one target (`--version` lists them) |
| `--no-verify` | skip the checks EMIT runs on its own work after each stage (D194, D195); the same bytes for a program that passes them |
| `--version`, `--help` | print and exit 0 |

A `.dylib` input is linked in its place by the system's linker; a `.s` or `.S` one, and `-x assembler`,
are refused, cmit having no assembler (D2134, D2136). An operand may be joined to its flag (`-oout`, `-DN=1`, `-Iinc`). Two of `-c`, `-S`, `-E`,
`--emit-ir` together, `-o` twice, `-o` with several inputs and a per-input product, a link input with
a product that links nothing, an unknown option, a missing operand, a missing file, a directory and an
input that is not `.c`, `.o`, `.a` or `.dylib` are each refused as `cmit: error: <why>` (D189). An unknown
option is named by the whole word it was written in, `-c=1` and not the letter in it that is unknown
(**Decided (Claude, 2026-12-25, D2740)**). A compile
diagnostic is one line, `file:line:col: error: message`. The exit status is 0, 1 for a refusal or a
compile error, or the linker's own status, its messages passed through. A checker's refusal is
`file: error: internal error (a bug in EMIT, not in the program): the <checker> refuses <stage's
code>:` followed by its lines, and exits 1 like a compile error (D194).

### Headers

**A hosted program reads the platform's own headers, as clang does** (D760, superseding D187):
`#include <stdio.h>` on Darwin is the macOS SDK's `usr/include/stdio.h`, with its assembler labels,
so each call names the symbol libSystem exports for its declaration (`realpath` is
`realpath$DARWIN_EXTSN`). The search is every `-I`, then **`<cmit>`**, cmit's own headers compiled
into the binary, then the sysroot's `usr/include`. **The sysroot** is `--sysroot <dir>`, else
`$SDKROOT`, else what `xcrun --sdk macosx --show-sdk-path` answers, as clang's driver finds it; one
that is not a directory or has no `usr/include` is refused naming where it came from, and none at all
is `no macOS SDK was found: give --sysroot, set SDKROOT, or install the Command Line Tools
(xcode-select --install)`. Both linkers link against it (D778). **Decided (Claude, 2026-12-16,
D760–D789).**

**`xcrun`'s answer is remembered** in `~/Library/Caches/cmit/macos-sdk`, with the state of every file it
was decided from, and is used only while none of them has changed: updating or selecting another Xcode,
adding an SDK, or another `$DEVELOPER_DIR` asks `xcrun` again. The file may be deleted at any time.
**Decided (Claude, 2026-12-23, D2383).**

**A header costs what is kept of it.** The preprocessor reads a file a token at a time and passes over a
group no condition keeps without making tokens of it (D2380). A file that is one include guard is not
entered again while its macro is defined, and each path is read once in a unit (D2382). Neither shows in
the output: what is wrong with a file's text is reported first, wherever it is (D2381), and a guarded file
that reported something is read again. **Decided (Claude, 2026-12-23, D2380–D2382).**

**`<cmit>` keeps what a compiler supplies** (D776): the freestanding `stddef.h`, `stdarg.h`
(Darwin's `va_list`, a `char *`, over cmit's `__builtin_va_*`, D220), `float.h`, `stdbool.h`,
`stdalign.h`, `stdnoreturn.h`, `iso646.h` and `stdatomic.h` (§ Atomics); `limits.h` and `stdint.h`,
which in a hosted unit read the SDK's first through `#include_next`, as clang's do; `math.h`, the
SDK's with the classification macros as cmit's builtins over it (D777); `complex.h`, `tgmath.h`
(§ Complex numbers) and `fenv.h` (§ Floating point), whole, since they lower to the IR's own
operations where the SDK's call libSystem; and what Darwin lacks, `threads.h` (D780) and `uchar.h`
(D779). `string.h`, `stdlib.h`, `time.h`, `wchar.h` and `assert.h` are the SDK's with what C23 adds
that libSystem lacks (§ The hosted library under C23). Every other header — `stdio.h`, `errno.h`,
`ctype.h`, `setjmp.h`, `signal.h`, `locale.h`, `unistd.h`, `pthread.h`, `sys/*.h`,
`mach/*.h`, … — is the SDK's. The driver's tests preprocess, compile, link and run every C17 header
and the common POSIX ones, link every function the SDK's `stdio.h`, `stdlib.h` and `string.h`
declare, and hold a program using the platform's libc to what clang's build of it prints.

**The dialect the SDK is written in**, as cmit reads it — every question a header asks is answered
with what cmit does, not what clang does (D760):

| construct | what cmit does |
|---|---|
| predefined macros | `__APPLE__`, `__MACH__`, `__aarch64__`, `__arm64__`, `__LP64__`, `__GNUC__` 4.2.1, `__APPLE_CC__` 6000, the deployment target 11.0, `__PIC__` and `__pic__` 2 (D2135); never `__clang__`, `__BLOCKS__` or `__STRICT_ANSI__` (D761, D762, D784). On every target, clang's macros for the types of `<stdint.h>`: `__INT64_TYPE__`, `__INTMAX_MAX__`, `__UINT32_C(c)`, `__INT_FAST16_WIDTH__`, `__SIZE_FMTu__` and the rest (**Decided (Claude, 2026-12-25, D2742)**) |
| a macro defined again with another body; `#define` or `#undef` of a macro of the language, `__FILE__` or `__STDC__` | clang's warning, and the new definition holds; an error under `-pedantic-errors` or `-Werror`; silent in a system header and after `#pragma push_macro`. Only `defined`, `__VA_ARGS__` and `__VA_OPT__` are refused (**Decided (Claude, 2026-12-25, D2737)**) |
| a qualifier or `_Atomic` on an enum's fixed underlying type | set aside, with clang's warning outside a header (**Decided (Claude, 2026-12-25, D2739)**) |
| `__has_feature`, `__has_extension`, `__has_attribute`, `__has_builtin`, `__has_c_attribute` | answered truthfully, in `#if` and anywhere else (D764) |
| `#warning`, `defined` made by a macro, `#include_next`, `__has_include`, `#import` | as GCC and clang (D763, D789) |
| `_Pragma(macro(…))` | the operand expanded first (D788) |
| `, ## __VA_ARGS__` | GNU's: the comma goes with empty arguments (D786) |
| `__attribute__((…))` | read wherever clang's C grammar takes it, in type names, among a pointer's qualifiers, inside parentheses, on one declarator of a list, after a label and as a statement; `aligned`, `packed`, `ms_struct`, `noreturn`, `gnu_inline`, `section`, `internal_linkage`, `weak`, `weak_import`, `vector_size`, `constructor`, `destructor` honoured, the rest ignored or refused, each with its reason: one that would change the program is never ignored (D766–D768, D773, D785, D2492). In a type name it declares nothing and is warned of; on a statement it is refused but for the few clang takes; a calling convention is arm64's one (D2435–D2439). An automatic object or a parameter may ask for any alignment a type may (D2553). `const`, `pure`, `nonnull` and `returns_nonnull` reach the optimiser, and `malloc` is checked (D2625, D2631, D2633) |
| a lone `;`, or a lone attribute list | declares nothing, at file scope and among members, as clang (D2435) |
| `#pragma pack`, `#pragma align=…`, `#pragma options align=…` | as clang, on one stack: a cap on every member's alignment, whatever the member asks for (D768, D2491, D2492) |
| `#pragma ms_struct`, `ms_struct` | Microsoft's bit-field layout, as clang has it on this target; `gcc_struct` beside it refused (D2490, D2494) |
| `#pragma weak f`, `weak`, `weak_import` | a weak symbol, defined here or left to the link (D2493) |
| `#pragma weak a = b` | `a` is a weak alias of `b`, a function or an object this unit defines, wherever in the unit the pragma stands (D2524); the `alias` attribute is refused, as clang does on this target |
| `constructor`, `destructor`, `[[gnu::constructor]]`, with a priority or none | the function is run before or after `main` (D2523) |
| `#pragma message`, `#pragma GCC warning`, `#pragma GCC error` | a diagnostic (D2492) |
| any other pragma | dropped where it asks for nothing that changes the program, and refused by name where it does (D2492) |
| `#pragma push_macro("X")`, `#pragma pop_macro("X")` | as clang: the definition of `X`, or that it has none, saved and restored, the words after the pragma's name macro-expanded; a saved definition may be replaced without the redefinition warning (D2300–D2303) |
| `_Pragma("…")` | read as the directive it spells, `pack`, `once`, `push_macro`, `pop_macro` and `STDC` alike; in a macro argument it acts where the argument is put (D2304) |
| `__asm("_name")` after a declarator | the symbol's name (D770); other assembly refused except the compiler barrier, a signal fence |
| `_Nonnull` and the other nullability qualifiers, `__nullable` | change nothing (D771) |
| `__inline`, `__restrict`, `__signed`, `__const`, `__volatile`, `__alignof`, `__thread`, `__typeof__`, `__extension__` | the keywords they spell (D769) |
| `__auto_type` | in every edition, the type C23's `auto` would infer: from the initializer, for a plain identifier or a chain of pointers to one, at block or file scope; several declarators must infer one type. Refused as a parameter, a member, a typedef, a result (a function pointer's too, which clang deduces) or an array; it is no type name. A GNU extension, silent unless `-pedantic-errors` (**Decided (Claude, 2026-12-25, D2663):**) |
| `__int128`, `signed` and `unsigned __int128`, `__int128_t`, `__uint128_t` | an integer type in every edition, 16 bytes aligned to 16, ranked above `long long`, with every operation an integer has; `__SIZEOF_INT128__` is 16 and `intmax_t` stays `long` (D2200–D2207). A target without it (Bitty8) refuses the keyword and has neither the typedefs nor the macro |
| `__builtin_va_list`, `_Float16` | `char *`; an incomplete type in a header, refused in the unit's own file (D772, D775, D2691) |
| `__builtin_constant_p`, `__builtin_bswap*`, `__builtin_fabs*`, `__builtin_trap`, `__builtin_unreachable` | the IR's operations (D765) |
| `__builtin_expect`, `__builtin_expect_with_probability` | the first argument, and weights on the branch it decides (§ Hints, D2623) |
| `__builtin_os_log_format`, `__builtin_os_log_format_buffer_size` | clang's buffer, byte for byte; the size an integer constant expression; a format clang would warn of refused (D816) |
| `transparent_union` | a parameter takes any member's type and every argument is passed as the first member, as clang passes it; the members checked as GCC checks them (D814, D815) |
| an enumerator past `int`, an enum with a fixed underlying type and `{}` before C23 | read in every file, in silence; **Decided (Claude, 2026-12-24, D2495):** one rule for every extension: what clang reads in silence cmit does, what clang warns of by default cmit warns of, and `-pedantic-errors` makes each an error in clang's words, in the unit's own file and never in a header. An enum with a value past `int` has the first of clang's types that holds them all, up to 64 bits, and so has each enumerator (D2208). A fixed enum is C23's, a `bool` one converting as `bool` does, unlike clang (D811) |
| a typedef repeated as the same type under C99 | clang's warning, but where either is in a header (D2495) |
| a struct or union with no members, or of unnamed bit-fields alone; a flexible array as the only member | size 0 and alignment 1; the bytes of its bit-fields; size 0. A record that holds no value is not passed or returned on Darwin arm64 and copying one of size 0 moves nothing (D813, D2496). An item is never passed into one by brace elision |
| an array of size 0, `int a[0]`, `int a[] = {}` | anywhere an array may be; as a member it has its element's alignment and starts the next bit-field afresh. As the last member it is used as a flexible one, and `-fcheck` does not hold an index to it (D2495) |
| `(struct s)x`, `(union u)x` | a struct or union cast to its own type is its value; a union is cast to from the type of one of its named members, the first of that very type holding the value and the other bytes zero, and from no other type (D2496). In a static initializer it initializes that member (D2513) |
| a compound literal as a static object's initializer, or a part's; an array initialized by one, `int a[] = (int[]){1, 2}` | the object is initialized by the literal's own list (D2513), § Compound literals |
| an arithmetic constant that is no integer constant expression, `(int)(1.5 + 2)`, `(long)&((T *)0)->m`, where C wants one | folded, with clang's extension warning where it gives one; alignments are not folded (D2514, D2515) |
| `{ b: 2 }`, `{ [1] 5 }` | `{ .b = 2 }`, `{ [1] = 5 }`, with clang's warnings (D2516) |
| more items than the object has room for; `char s[2] = "abc"` | checked and dropped, with clang's warning at the first; the string's characters that fit (D2517) |
| `int d[]` as a member of a union; a struct with a flexible array inside a struct, a union or an array | silent, but where another member follows it in a struct, which clang warns of and cmit does (D2517) |
| `void *` to and from a pointer to a function | implicitly, wherever an assignment's conversion is made, in `==` and `!=`, and in a static initializer; the two arms of `?:` give `void *` with clang's warning (D2497) |
| arithmetic on `void *` and on a pointer to a function; `sizeof` and `_Alignof` of either | the step is one byte, and `sizeof` is 1; the alignment is 1 and 4. `*p` of a `void *` is warned of and reads nothing. Two pointers to elements of size 0 differ by 0, with clang's warning (D2498) |
| `x ?: y` | `x ? x : y` with `x` evaluated once (D2499) |
| blocks (`^`) | not read: `__BLOCKS__` is never defined and a `^` declarator is refused (D817) |
| `({ … })`, GNU's statement expression | in any file, inside a function: its value the last expression statement's, lvalue-converted; `break`, `continue`, `goto` and `return` leave it; nothing jumps into it; never a constant expression (D830–D832) |
| `__label__` | refused: a label's scope is its function (D839) |
| `&&label` and `goto *e`, GNU's labels as values | in any file; § Labels as values (D2460, D2462) |
| arithmetic on `void *` | `+`, `-`, `+=`, `-=`, `++`, `--` and a difference step by one byte; `p[i]`, `*p`, `sizeof(void)` and arithmetic on a function pointer stay refused (D2461) |
| `__COUNTER__` | 0, then one more at each expansion in the unit (D833) |
| `section("segment,section[,type]")` | an object of static storage duration placed there, the type `regular` or `cstring_literals`; on a function, a local, or in a section EMIT fills itself, refused (D834) |
| `internal_linkage` | `static`, on the first declaration (D835) |
| `__asm("label")` on a static local | read and ignored: the symbol is the object's own (D836) |
| `stack_protector_ignore`, `uninitialized` | ignored: cmit makes neither the guard nor the filling they turn off (D837) |

Not read, and why: blocks — `os/activity.h` names `os_block_t`, which `os/base.h` declares only
under `__BLOCKS__`, and `AppleEXR.h` declares a block type unasked; clang `-fno-blocks` refuses both
at the same places (D817). Headers of frameworks (`xcselect.h` reads `CoreFoundation/`). `notify.h`
needs `bool` from `<dispatch/dispatch.h>`, which it includes only under `__BLOCKS__`; clang
`-fno-blocks` stops there too. The `os_log()` and `os_signpost_*()` macros of `os/log.h` and
`os/signpost.h` compile and run: each is a statement expression holding a `static const char` format
in `__TEXT,__oslogstring,cstring_literals` under a `__COUNTER__`-made label, and passes
`&__dso_handle`, which EMIT's linker defines as the executable's header (D838).

**Decided (Claude, 2026-12-16, D810–D817, D830–D839):** fixed enums, empty records,
transparent unions, the os_log builtins, statement expressions and named sections are read anywhere,
blocks nowhere; each entry in `decisions.md` says where EMIT differs from clang and why.

`time.h` is the SDK's. **`threads.h` (§7.26) is cmit's own, as libSystem has none**: each type is
its pthread counterpart (`thrd_t` a `pthread_t`, `mtx_t` a `pthread_mutex_t`, `cnd_t`, `once_flag`,
`tss_t` likewise), so a unit using `<pthread.h>` shares cmit's mutexes, condition variables,
threads, once flags and keys, and every function is `static inline` over libSystem's pthreads,
declared by the SDK's `<pthread.h>`, which the header includes (D640, D780). Errors map to §7.26's answers per function (D642); `mtx_timedlock`, which
Darwin's pthreads lack, tries and naps until the deadline (D643); results travel through a trampoline
as the thread's `void *` (D644); `thrd_exit` in the first thread lets the others finish (D645). The
reference interpreter runs the `thrd_*` functions but `thrd_sleep` and `thrd_yield` (D2252) and refuses the
first other pthread call by name (D646), so programs with mutexes are tested natively. `__STDC_NO_THREADS__` is not defined (D647). **Decided (Claude, 2026-12-13, D640–D647).**

## Source files that are not UTF-8

C source is UTF-8, and a file that is not entirely UTF-8 loses none of its bytes. The reader makes
**source text** of a file (`source_text.sysl`): a `string` in which each byte that belongs to no UTF-8
character is one private-use character, U+10FE00 plus the byte. A file that holds one of those
characters itself has its four bytes held the same way, so the mapping is exact both ways, and every
other valid file is its own source text, unchanged and uncopied. Tokens, macro bodies, `#` and `##`
carry source text without knowing it. The bytes come back where text leaves the front end: in a
literal's value, in what `-E` writes, and in a diagnostic, which shows each as U+FFFD.

| Where the byte is | What cmit does |
|---|---|
| a string or character literal with no prefix | keeps it; warns `illegal character encoding in string literal` (or `character literal`), once a literal |
| a literal with `L`, `u`, `U` or `u8`, or joined to one | refuses it in the same words |
| an identifier, or between tokens | refuses it: `source file is not valid UTF-8` |
| a comment, a skipped group, an unused macro or an ignored pragma | nothing |
| a file name in `#include`, `#embed` or `__has_include` | names no file |
| a `section` name or an assembler label | refuses it: the IR names both in UTF-8 |
| the data of `#embed` | keeps it; it is data |

A column counts a bad byte as one, as clang's do.

**Decided (Claude, 2026-12-23, D2400–D2404).**

## Where lowering sits

```
pp → lex → parse → check  ──►  Checked (the tree, plus a side table: each expression's type,
                                          constant value and symbol)
                     lower  ──►  ir.Module  ──►  verify ──► interpret / optimise / compile
```

Lowering reads the `Checked` result and never re-derives what the checker decided: types,
promotions, the usual arithmetic conversions, lvalue-ness, constant values all come from the side
table (`Checked.typed_of`). A program the checker rejected is never lowered.

**The target is one value.** cmit's `Target` (sizes, alignments, `char` signedness) gains a
`darwin_arm64()` value — `char` signed, `short`/`int`/`long`/`long long`/pointer 2/4/8/8/8,
`long double` = `double` — and the IR module is built for the same target, so the C sizes and EMIT's
data layout cannot disagree. Bitty8's 16-bit-`int` target stays available, for EMIT's second target.

## Types

| C | IR |
|---|---|
| `char`, `short`, `int`, `long`, `long long` and their unsigned forms | `i8`, `i16`, `i32`, `i64`, `i64` — signedness goes on the operations |
| `_Bool` | `i8` in memory; as a value, `i1` (a load is followed by `trunc.poison.u i1`, so a byte that is not 0 or 1 is poison, as C says such a byte is a trap representation) |
| `enum` | its compatible integer type |
| `float`, `double`, `long double` | `f32`, `f64`, `f64` (Darwin) |
| any pointer | `ptr` |
| a struct, union or array | a `layout`, used in memory and in signatures only |
| a bit-field | an integer of its own width (`unsigned v : 13` is an `i13`), read from just the bytes holding it — a load of `i(8n)` at its first byte, a shift, a `trunc.wrap` — and promoted; a store reads those bytes with `load.indet`, masks in the new bits and stores them, so a fresh struct's other fields do not turn the stored one to poison and a field written before keeps its value (D2356). Its layout names each byte a bit-field holds as an `i8` (D105) |
| a `volatile` bit-field | the same integer, through its **access unit** (§ Volatile bit-fields) |
| GNU's vector type | a vector of its lanes' type, `<4 x i32>` (§ Vectors) |

### Volatile bit-fields

A volatile access is one access of a stated width (`ir.md § Memory`), so which bytes a volatile
bit-field's access moves is the front end's choice. **Decided (Claude, 2026-12-23, D2310):** its access
unit is the first of these that exists:

1. **Its container**: the object of the field's declared type, aligned to its size, that holds the
   field, as AAPCS64 has it. `volatile unsigned f : 3` alone in a struct is a 4-byte access, and
   `volatile unsigned char f : 3` a 1-byte one.
2. **The smallest 1, 2, 4 or 8 bytes** holding the field, aligned to their size where such bytes do:
   for a container that is not free, a packed record, or a target whose types are aligned to 1.
3. **None**, and the field takes several accesses: its bytes in the fewest pieces of 8, 4, 2 and 1
   from the lowest, each its own `load.volatile` or `store.volatile`.

A unit stays inside the field's **memory location** (C11 §3.14): the bit-fields beside it, up to an
ordinary member or a zero-width bit-field between two others, and the padding around them. So a
24-bit field with a `char` after it is the third case, a half and a byte: a 4-byte store would write
the `char`, a race with a thread writing it. In a union the location is the whole union.

A read loads the unit once. A write loads it once, masks in the new bits and stores it once; both loads are
`load.volatile.indet`, so a byte of the unit nobody wrote spoils no other (D2360);
a field that is the whole of its unit (or a piece the field fills) is stored without being read
(**D2311**). An assignment's value is not read back, and `++` and a compound assignment are two reads and
a write, as AAPCS64 and clang have them. The read and the write are not one atomic step.

## Storage of locals

Every local variable gets a stack slot, and every use of it is a `load` or `store`, exactly as the
C abstract machine describes it. EMIT's `mem2reg` turns the slots whose address does not escape into
SSA values. Lowering stays simple, and the IR it produces is checked by the interpreter against the
C semantics directly. A variable-length array is an `alloca` (§ Variable-length arrays).

## Reading memory nobody wrote

A byte the program never wrote is poison in EMIT's memory. In C most reads of one are defined: the
bytes of an object with no initializer have an *indeterminate representation* (C23 §6.2.4p6, §7.24.3.6
for `malloc`), which for a type with no non-value representations is an *unspecified value* (§3.23,
§6.2.6.1p5); padding takes unspecified values when a member is stored (§6.2.6.1p6), and so do a union's
bytes past the member stored (§6.2.6.1p7). An unspecified value is some value, and a program may go on.

One read is undefined whatever the type: that of an automatic object that could have been declared
`register`, its address never taken, and that nobody initialized or assigned (§6.3.2.1p2).

**Decided (Claude, 2026-12-23, D2353):** cmit draws the line exactly there. A read of a **named automatic
object of scalar or complex type whose address the function never takes** is a plain `load`, and a value
nobody stored is poison. **Every other read is a `load.indet`** (`ir.md` § Memory): each byte that was
written as itself, each other byte as some value. So:

- `union O *o = malloc(sizeof *o); set(&o->in); o->l` reads what `set` stored and some value above it;
- structure copies, `memcpy` and character loops carry padding, and what they carry can be looked at;
- nothing is settled at a store, and a declaration with no initializer writes nothing;
- a `_Bool` read this way whose byte is neither 0 nor 1 is still poison, by the `trunc.poison.u` after
  the load: that is a non-value representation, which §6.2.6.1p5 leaves undefined;
- a pointer with a byte nobody wrote has no provenance, so it can be copied and not used.

An atomic read needs no flag: the IR's atomics never give poison (D2352).

`&x` anywhere in the function counts as taking the address, one after the read or in code never reached
too, as the text of §6.3.2.1p2 has it; `sizeof` and `typeof` operands count as clang and GCC count them
for `register`. A structure or an array is read through its address and is always on the defined side.

A value that is itself undefined, an overflow's say, is poison however it is stored and read back, so the
interpreter still reports it when it decides something. It reports an uninitialized `int` that is a plain
local and not one in a `malloc`ed block; `--freeze=random` runs give the latter different values each time, which shows a
result that depends on one.

## Arithmetic, and what C's undefined behaviour becomes

C's undefined behaviour maps onto the IR's **poison**, so EMIT may optimise exactly as C allows and
the interpreter still reports the program that relied on it.

| C | default lowering | under `-fcheck` |
|---|---|---|
| signed `+ - *`, unary `-` | `add.poison.s` … | `add.trap.s` … |
| unsigned `+ - *` | `add.wrap` … | the same — unsigned arithmetic is defined |
| `/` `%` | `div.s.poison`, `rem.u.poison` … | `div.s.trap` … |
| `<<` `>>` | `shl.poison`, `shr.s.poison`/`shr.u.poison` (an amount ≥ the width is poison; a wider amount is narrowed by `trunc.poison.u`) | `cmp.uge` of the promoted amount against the width (a negative one compares huge), then `if { trap }` |
| signed `<<` overflow | the bits are lost (C's UB is defined to wrap here) | the result negative, or `shr.s` of it not the operand, traps |
| `-fwrapv` | signed `+ - *` and negation use `wrap`; `/` and `%` stay poison for `INT_MIN / -1`, as clang's `-fwrapv` leaves them | — |

**`-fcheck`** makes every arithmetic undefined behaviour trap at its source location: an
UBSan-style mode that costs a compare and branch per operation, not a runtime library. A trap's
location is its operator's, as clang reports it: the place written after the left operand, past
white space, comments and parentheses (inside a macro's expansion, the right operand's). A constant
amount inside the width and a constant index inside the bound need no check (D111).

The arithmetic of a type narrower than `int` happens in `int` after promotion, so it cannot
overflow, and converting back wraps (implementation-defined, and wrapping on every target EMIT has).
`++` and `--` on a bit-field narrower than `int` count in the field's own width (`add.wrap i13`),
which is exactly C's result; a `_Bool` one goes through `int`, as its conversion back is a test
against zero (D2314). `__builtin_add_overflow`, `sub` and `mul` compute in the narrowest
integer holding every value of their three types, as clang does — signed if any is, one bit wider
for an unsigned type beside a signed one — so `long long` and `unsigned long long` meet in `i65`:
`add.flag.s`, the result wrapped to `*r`'s type, and the answer true when either the flag or the
wrapping lost something (D106).

Floating-point arithmetic has no undefined behaviour of its own — division by zero, overflow and an
invalid operation give an infinity or a NaN (Annex F) — so `-fcheck` adds nothing to it; the one
undefined conversion, a floating value to an integer type that does not hold it, is in § Floating
point.

## Pointers

| C | IR |
|---|---|
| `p + i`, `p[i]`, `&a[i]` | `ptr.add.inbounds p, mul.poison.s(i, sizeof)` |
| `&s.f`, `p->f` | `ptr.add.inbounds p, offsetof` |
| `p - q` | `ptr.addr` of each, `sub.wrap`, `div.s.poison` by the element size |
| `(intptr_t)p` | `ptr.expose` |
| `(T *)n` | `ptr.from_exposed` |
| `p == q`, `p < q` | `cmp.eq`, `cmp.ult` (addresses only) |
| `volatile` access | `load.volatile`, `store.volatile` |
| `_Atomic` / `__atomic_*` / `<stdatomic.h>` | the IR's atomics, `seq_cst` unless stated |

## Control flow

cmit keeps C's structure where C has it:

| C | IR |
|---|---|
| `if`/`else`, `?:` | `if` regions (with results for `?:`) |
| `&&`, `\|\|` | `if` regions yielding `i1` |
| `while`, `for`, `do … while` | a `loop` region holding a `block` region for the body; the canonical forms are below |
| `switch` | a `block` region whose body is plain blocks: a `switch` terminator to one block per case, fall-through as a branch to the next, `break` as a `break` out of the region |
| `return` | `ret` |
| a `case` or `default` label inside an `if` or a loop of its `switch` | the same region, in which the statements are plain blocks too, but for a loop holding no such label, which keeps its regions |
| `goto`, `goto *e`, `&&label`, labels | the function's statements are lowered as **plain blocks throughout**, each label a block of its name; its expressions keep their `if` regions (`?:`, `&&`), which no jump enters or leaves |

The IR's `continue` goes to the loop's head, but C's `continue` must still run a `for`'s step and a
`do`'s test. So the C body sits in a `block` region of its own, `'body`. A C `continue` is a `break`
out of `'body`, which reaches the step and the test; a C `break` is a `break` out of the loop:

```
for (init; test; step) body         do body while (test);        while (test) body

init                                loop 'L {                    loop 'L {
loop 'L {                               block 'body { body }         %t = test
    %t = test                           %t = test                    if !%t { break 'L }
    if !%t { break 'L }                 if %t { continue 'L }        block 'body { body }
    block 'body { body }                break 'L                     continue 'L
    step                            }                            }
    continue 'L
}
```

(`!%t` stands for the comparison with zero that C's test is.) A `switch` inside a loop is a `block`
region inside `'body`: a C `break` in the switch leaves the switch's region, and a C `continue` in
it is `break 'body`, which passes out through the switch on its way. The labels are always
explicit, so nesting never changes which region a jump reaches. A test of each form runs the same
trace before and after `flatten`, with the switch-in-loop case among them.

Locals live in stack slots (above), so these loops carry no block arguments when cmit makes them;
`mem2reg` adds the loop-carried values later, and its tests check them on every exit.

A `goto` may jump into and out of loops, which no region may do, so a function that holds one is
lowered as a flat control-flow graph; EMIT's `structurize` can rebuild regions from it where the
graph is reducible. Every other function keeps its regions.

A `case` label inside a statement nested in its `switch` (Duff's device) jumps into the middle of that
statement, which no region allows either, and takes the same plain blocks. How far they reach is the
one difference: no such jump starts or ends outside the `switch`, so they stop at the `switch`'s own
`block` region, and the function around it keeps its regions. **Decided (Claude, 2026-12-23, D2320):**

```
switch (n % 2) {            block 'switch {
case 0:                         switch %r, ^none [0: ^c0, 1: ^c1]
    do {                    ^c0:
        a();                    br ^body
case 1:                     ^body:
        b();                    call @a()
    } while (--n > 0);          br ^c1
}                           ^c1:
                                call @b()
                                …            the test: br.if ^body, ^exit
                            ^exit:
                                break 'switch
                            ^none:
                                break 'switch
                            }
```

Inside, a loop that holds a label of the `switch` is a test, a body, a step and an exit block, and its
`break` and `continue` branch to the exit and the step. A loop that holds none is entered only at its
start, and its `break` and `continue` end in it, so it is a `loop` region as anywhere else. An `if` is
plain blocks whether it holds a label or not, since it may hold a `break` of a loop that is. A `break`
of the `switch`, and a `continue` of a loop around it, leave by their regions. A `switch` inside starts
again: its own labels decide its own shape.

Code after a terminator is not lowered, since nothing reaches it, unless a label inside it can be
jumped to: any label where the function has a `goto`, and otherwise a `case` of the `switch` around it
(D109, D2321).

### Labels as values

`&&label` is a `void *`, the constant `label(@f, k)`, where the labels a function takes are numbered in the
order they are first taken. Each `goto *e` jumps to one block, `^dispatch(%p: ptr)`, which holds the
function's one `br.label`; the back end gives each jump there a `br` of its own (`ir.md § Labels as
values`, D2455, D2456). `goto *&&l` is `goto l`, as in clang.

- **Checked** as clang checks it. The label must be the function's own; the operand converts to `const void *`
  as an assignment would; a `goto *` in a function that takes no label is refused; and one that could reach
  a label in the scope of a variable-length array it is outside of, or inside a statement expression it is
  outside of, is refused at the `goto`, whatever its operand's value would be.
- **Arrays.** A jump out of a variable-length array's scope gives its storage back. Where every label
  taken is in the scope of as many arrays, the jump does it before it goes. Where they differ, each jump leaves the marks
  in slots, and each label is reached through a block of its own, `^to.<label>`, that restores the one it needs.
- **In a static initializer**, `&&l`, `&&l + n`, and the difference of two labels of the function, `&&a - &&b`,
  into any integer type no wider than a pointer. The difference may be of `void *`, `char *` or integers as
  wide as a pointer, and may be cast. It is a constant only by itself: nothing is computed from one, and it is no
  integer constant expression. A distance too large for its object is refused when the object is assembled.

**Not as clang:** two labels at one place have different addresses (D2458). `(int *)&&a - (int *)&&b` in a static
initializer is refused, where clang writes the distance undivided. `&&a == &&b`, `&&a ? x : y`, and `&&a` as a
`bool` or an integer in a static initializer are refused, as they are for the address of an object. Nothing
warns of a label's address that is returned.

**Decided (Claude, 2026-12-23, D2460):** the lowering. **Decided (Claude, 2026-12-23, D2461):** arithmetic
on `void *`. **Decided (Claude, 2026-12-23, D2462):** differences.

### Hints

**Decided (Claude, 2026-12-25, D2623; `lower_hints.sysl`).** `__builtin_expect(x, k)` is `x`, evaluated as ever, and says that `x` is `k`
999900 times in a million. `__builtin_expect_with_probability(x, k, p)` says it is with probability `p`, a constant from 0 to 1. Where
one stands in the condition of an `if`, a loop or a `?:`, or decides an operand of `&&` or `||`, the branch made for it has
weights in millionths (`ir.md § Weights`); in the value of a `switch`, the case expected has them, or the default if no case is that value.
A hint anywhere else says nothing, nor does one whose `k` is no constant, nor a `switch` with a case range.

The chance that a condition is true is read off its tree, 32 deep:

- through casts and `!`, and through `==` and `!=` with a constant on the right;
- `a && b` with a hint on each holds with the product, and `a || b` by the same rule on its opposites. With a hint on one, `a && b` is unlikely if
  that one is, at half its chance, and otherwise nothing is known; `a || b` is likely if that one is;
- a hint around `a && b` that says it is likely says so of `a` and of `b`, and one around `a || b` that says it is unlikely
  likewise, unless the operand has its own.

A constant condition has no weights, since its branch is decided. What the back end makes of them is `mir.md § The order of the blocks`.

### The end of a function

A function whose end is reached returns: nothing from a `void` function or through `sret`, 0 from
`main` (§5.1.2.2.3), and poison from any other, since using that value is undefined (§6.9.1p12).

## Functions, calls, globals

- A function's signature comes from its prototype; `...` makes it variadic; `va_start`, `va_arg`,
  `va_copy` and `va_end` become the IR's `va.*` operations on the address of the `va_list` object
  (D220). `va_arg(ap, T)` reads T's default argument promotion — what the caller passed — and
  converts it to T, so a promotable T (undefined by C, and warned of) reads its promotion's low bits;
  `va_arg(ap, float)` reads the low four bytes of the `double` passed, as a `float`'s bits (D382).
- A struct parameter is `byval L`; a struct result is `sret L`. EMIT decides how it travels. The
  caller passes a `byval` argument as the address of a copy it made in a slot, so the callee may
  change its parameter; it passes a slot for an `sret` result, and `return` copies into the
  destination. A struct assignment is a `copy.overlap`, since `*p = *q` may have `p == q` (D110).
- An integer parameter or result narrower than `int` carries `sext` or `zext` from its C type
  (`_Bool` is an `i1 zext`), so EMIT can follow the platform's widening rule (`aarch64.md § The
  calling convention`).
- A call through an unprototyped declaration builds its signature at the call from the promoted
  argument types (C99 § 6.5.2.2).
- `static` storage becomes `global`, with `internal` linkage unless `extern`-visible; tentative
  definitions are `common` only under `-fcommon`. `_Thread_local` will be the IR's `thread_local`;
  today the parser refuses it (`'_Thread_local' is not supported yet`, § Not lowered yet), so no
  global cmit makes is one.
- Static initialisers are IR constants: integers, floats, string bytes, `null`, and address-plus-offset
  (`&arr[3]`, `&s.f`). An address in no object, `(int *)8` or `&((T *)0)->m`, is an integer of a
  pointer's width, folded by the checker (D2514). An aggregate's are its layout's pieces, the bits of the
  bit-fields sharing bytes gathered into one run of bytes. A local aggregate's bytes are zeroed by `fill` and each
  initialized scalar stored. The two are made from the same leaves, one for each scalar, string or
  copied struct.
- A later initializer replaces what an earlier one gave the same subobject (§6.7.8p19), and no more:
  `.s[1] = 'x'` after `.s = "abc"` keeps the string's other characters. A braced list, a string or a
  whole struct replaces all of the subobject, so what it leaves out is zero, and a designator naming
  another member of a union drops what the first was given. An initializer replaced is not evaluated
  (D2297). A `constexpr` object folds by the same rules.
- A flexible array member may be given elements where the object is declared with static storage
  (GNU C, D2295): the object's layout is the struct's with the member at that length,
  `%struct.s.flex3`, while `sizeof` stays the struct's. A union's flexible member is given them the same
  way, the member initialized last deciding the size (D2517). Everywhere else, that is an automatic object, a
  compound literal, a struct inside another object, elements are refused (`initialization of flexible
  array member is not allowed`), and so is a `constexpr` object's (D2296).
- String literals are `constant` globals with `internal` linkage, one per distinct literal, named
  `str.K`; a block-scope `static` is an internal global named `f.x` after its function.
- Every operation carries the location of the expression or statement it came from: an operator's
  where it is written, any other expression's where it starts, a region's `yield` its statement's,
  a function's closing return its closing brace (D107).
- A local is a slot named after it (`x`, then `x.1` for another `x`); a layout is named after what it
  is (`struct.tag`, `union.tag`, `struct.anon`, `a4.i32`) (D108).

## Compound literals and anonymous members

A compound literal in a function is an unnamed slot (`lit`, `lit.1`, …) of the function, initialized
where the literal is evaluated, so each pass of a loop sets it again; its value is that of an
lvalue of its type. At file scope it is an internal global (`lit`, `lit.1`, …) with the initializer's
pieces, and its address is an address constant. C23's storage classes (`c23.md` § 3.10) make a
literal in a function such a global too when it is `static` or `static thread_local`.

**Decided (Claude, 2026-12-24, D2513):** a compound literal that is the whole value of a static object,
or of a part of one, makes no object: what it would have been copied to is initialized by the literal's
list in its place, so its items must be constant and are reported where they stand. The same holds
through parentheses, a cast to its own type, `_Generic` and a `?:` with a constant condition. A scalar's
literal is its value. An array takes the list of a literal of its own type, in automatic storage as well.
In a range the list is one set of leaves over the range's boxes, whatever the range's length.

A designator naming a member found only through an
anonymous struct or union designates that anonymous member and goes on inside it; the items after
it fill the rest of that member and then what follows it.

## GNU's ranges

`case lo ... hi:` and `[lo ... hi] = value` are accepted in every edition, silently, as clang does;
`-pedantic-errors` refuses both.

A `case` range is **one unsigned comparison** before the `switch` on the single values,
`x - lo <= hi - lo`, and no value of it is listed, however long it is (D2421). A range whose first
value is past its last matches nothing, with a warning; one that shares a value with another label is
an error naming the least shared value. Values are converted to the controlling expression's promoted
type, as a single label's are.

A designator range is **one initializer leaf for all its elements** (D2420): a box, its lowest
offset and each range as a count and a stride. Its expression is evaluated once, as GCC has it, and
the items after it go on from the range's last element. A later initializer of some of those elements
cuts them out of the box, as it drops a leaf outside any range, and the leaf stays for the rest; one
all of whose elements are given again is not evaluated. The unions of a range's elements are held as
boxes too, so their cost does not grow with the range either. In automatic storage a leaf is stored by
a loop over each range of each of its boxes; in static storage an initializer with a range has its
bytes worked out once a leaf and written into an image of the object, where a zero costs nothing if
nothing else was written. A `constexpr` object's fold keeps a value for each element that is not
zero.

## Variable-length arrays

**Decided (Claude, 2026-12-11, D320–D322).** A variably modified type's sizes are values of the
running program (C17 §6.7.6.2):

- **Each size is evaluated once**, converted to `size_t` and kept in a slot of its own (`$vla`,
  `$vla.1`, …): where the declaration or typedef that writes it is reached, in the order written;
  on entry to the function for a parameter's, once every parameter is in its slot; with the cast or
  `sizeof` for a type name's. A parameter's outermost array is a pointer, and its size is not
  evaluated.
- **Every size and every pointer step is computed from those counts**: `sizeof`, indexing, pointer
  `+`, `-`, `++`, `--`, `+=`, `-=` and the difference of two pointers load the counts and multiply
  (`mul.poison.u` for a size, `mul.poison.s` for a step). `sizeof` evaluates its operand exactly
  when the operand's type is a variable-length array (§6.5.3.4p2); a pointer to one is not, so
  `sizeof(short (*)[n++])` is a constant and `n` stays.
- **Storage is `stack.save`, then `alloca`**, a mark for each array. Every edge leaving an array's
  scope restores the mark of the outermost array it leaves: the end of a compound statement or of a
  `for` (whose first clause may declare one), each pass of a loop body therefore, `break`,
  `continue`, and a `goto` — forward out of blocks, or back over the declaration in its own block,
  after which the declaration evaluates its size and allocates again. A `return` restores nothing.
  A `goto` into an array's scope is the checker's error, so each mark dominates its restores.
- **An array with a `__builtin_alloca` in its scope has no mark**, since restoring one would free the
  `alloca`'s storage too. It lasts until the function returns, as do the arrays declared before it in
  the scopes around it (D2443). Arrays nested inside and beside it are still given back.
- **A size that is not greater than zero** is undefined in C. Under `-fcheck` it traps where the
  size is written, and an index into the array is checked against the evaluated count (D48).
  Without `-fcheck` a size of zero is an array of no bytes and a negative one wraps to a count no
  stack holds (D322).

The spec once said one `stack.save`/`stack.restore` pair around the declaring block (D65). A mark
for each array replaces it, because a `goto` back to a label between two arrays of one block ends
the second's life and not the first's (D320).

## Automatic objects

Each object of automatic storage is a slot, and so are a compound literal and the memory a value passes
through. **Decided (Claude, 2026-12-24, D2557):** where a block is left at its end, or by a `break` or a
`continue`, cmit writes a `slot.end` (`ir.md § The end of a slot's life`) for each slot made in what is left,
so objects whose blocks do not meet share the stack (`optimizer.md § Slot sharing`), and a pointer kept past
its object's block is caught by the interpreter. What a `for` declares, and a literal in one of its clauses,
ends after the loop. **Decided (Claude, 2026-12-25, D2653):** a `goto` ends the slots of every block it leaves,
those around it that are not around its label, and a `goto *` those of every block that is around none of the
labels whose address the function takes. A jump within a block ends nothing, though C ends a variable jumped
back over: that costs stack at most. Two ways out write none, at the same cost: the end of a statement
expression's block, whose value may be read after it, so its slots end with the block around it; and a
`return`, which ends every slot by itself.

## Bit builtins and alloca

cmit has GCC's and clang's builtins that C programs use directly (`bit_builtins.sysl`), with Apple
clang 21's types, folding and messages. `__has_builtin` answers 1 for each.

| builtin | operand | value | IR |
|---|---|---|---|
| `__builtin_clz`, `ctz` (`l`, `ll`) | `unsigned`, `unsigned long`, `unsigned long long` | `int` | `clz`, `ctz` |
| `__builtin_clzg(x[, z])`, `ctzg` | any unsigned integer type, `bool`, `unsigned __int128` and `unsigned _BitInt` among them; `z` an `int` after promotion | `int` | `clz`, `ctz`, `select` with `z` |
| `__builtin_popcount` (`l`, `ll`), `popcountg(x)` | as above | `int` | `popcnt` |
| `__builtin_parity` (`l`, `ll`) | unsigned | `int` | `popcnt`, `and` |
| `__builtin_ffs` (`l`, `ll`) | `int`, `long`, `long long` | `int`; 0 for 0 | `ctz`, `select` |
| `__builtin_clrsb` (`l`, `ll`) | `int`, `long`, `long long` | `int` | `shr.s`, `xor`, `clz` |
| `__builtin_bswap16/32/64/128` | unsigned, exactly so wide | the operand's type | `bswap` |
| `__builtin_bitreverse8/16/32/64` | the same | the same | `bitrev` |
| `__builtin_rotateleft8/16/32/64(x, n)`, `rotateright` | the same, `n` too | the same | `rotl`, `rotr` |
| `__builtin_alloca(n)` | `size_t` | `void *` | `alloca`, aligned to 16 |

- **An operand converts as at a prototyped call**, so a wider value is truncated first. A generic
  builtin does not promote its first operand: it counts at the operand's own width, and refuses a
  signed one.
- **A constant operand folds**, and the call is an integer constant expression (D2442).
- **`clz` and `ctz` of zero, and `clzg` and `ctzg` of zero with no second argument, are undefined
  behaviour** and not constant expressions: an `assume`, which the interpreter reports and the
  optimiser reads as a fact, or a trap under `-fcheck`. **Decided (Claude, 2026-12-23, D2440):**.
- **The exact widths do not follow `int`**: where `int` is 16 bits, `__builtin_bswap32` takes an
  `unsigned long`. `bswap128` needs `__int128` (D2441).
- **`__builtin_alloca`'s storage lasts until the function returns**, whatever block made it. A
  variable-length array with a `__builtin_alloca` in its scope is therefore not given back when its
  scope ends (§ Variable-length arrays, D2443). On macOS `<alloca.h>` and `<stdlib.h>` define
  `alloca` as this builtin.

## Floating point

**Decided (Claude, 2026-12-12, D380–D384).** `float` is `f32`; `double` and `long double` are `f64`
on Darwin arm64 — `long double` a type of its own with `double`'s format, so a conversion between
the two is no operation. `FLT_EVAL_METHOD` is 0: every operation is done in its operands' common
type and rounded to it.

| C | IR |
|---|---|
| `+ - * /` | `fadd` `fsub` `fmul` `fdiv` in the common type (`float` meeting `float` is `f32`) |
| unary `-`, `+` | `fneg`; the value itself |
| `<` `<=` `>` `>=` `==` | `fcmp.olt` `ole` `ogt` `oge` `oeq`: false when an operand is a NaN |
| `!=` | `fcmp.une`: true when an operand is a NaN |
| a value as a condition, `&&`, `\|\|`, `?:`, `(_Bool)x` | `fcmp.une x, 0`, so a NaN is true; `!x` is `fcmp.oeq x, 0`, and a negated comparison is the unordered opposite (`!(a < b)` is `fcmp.uge`) |
| integer → floating | `itof.s` or `itof.u` by the integer's type, from its own width (`_Bool`'s `i1` unsigned) |
| floating → integer | `ftoi.s.poison` or `ftoi.u.poison` to the integer's own width; `ftoi.….trap` under `-fcheck` |
| `float` ↔ `double` | `fext`, `ftrunc` |
| `x += y`, `++`, `--` | the operation in the common type, converted back to `x`'s type; `++` adds the constant 1 of the type |

- **`#pragma STDC FENV_ACCESS`** (§7.6.1) is honoured with C17's scoping (D550): at file scope it
  holds until the next of its name; at the start of a compound statement, before every declaration
  and statement of it, until the statement ends; anywhere else it is refused, in clang's words
  (`'#pragma STDC FENV_ACCESS' can only appear at file scope or at the start of a compound
  statement`). `_Pragma("STDC …")` is the same directive. Off — the default, and `DEFAULT` — every
  operation is `rne ignore`. On, every floating operation is `dyn observe`; `<`, `<=`, `>` and `>=`
  are `fcmp.P.signal` and `==`, `!=` and the truth tests quiet (D558); a conversion to an integer is
  `ftoi.*.sat`, which raises invalid and gives the range's nearest end (F.4, D556); a constant
  expression outside a static initializer folds only where folding raises nothing, and is otherwise
  computed where it stands (F.8.4, D555); an atomic floating `+=` is the exchange loop's sum.
- **`#pragma STDC FENV_ROUND`** (C23 §7.6.2) is honoured in every edition, with `FENV_ACCESS`'s places and
  scoping (D2756). `FE_TONEAREST`, `FE_UPWARD`, `FE_DOWNWARD` and `FE_TOWARDZERO` establish a constant mode, and
  `FE_DYNAMIC` none; the words are the pragma's own, never expanded, so no header is needed.
  `FE_TONEARESTFROMZERO` is refused by name (D2755), and any other word ignored with clang's warning.
  Within its scope:
  - every operation that rounds carries the mode: `fadd.rup` with `FENV_ACCESS` off, `fadd.rup.observe` with
    it on. That covers the operators, conversions the program writes or not, vectors' lanes and complex arithmetic,
    whose runtime functions have a copy for each directed mode (`__cmit_cdiv_d_rup`, D2759). A floating `+=`
    on an atomic object is the exchange loop's sum in a directed mode;
  - a floating constant, a constant expression and a static initializer are evaluated in it (D2757). Under
    `FE_DYNAMIC`, or with no pragma, they are to nearest;
  - a call of a function Table 7.1 names (`rounding.sysl`) — `sqrt`, `fma`, `strtod`, `printf` and
    their kin, and what `<tgmath.h>` makes of them — has the mode set with `fenv.set.round` around it and the one
    in force put back (D2758). `(sqrt)(x)`, a call through a pointer and any other function see the
    dynamic mode alone. An `#undef sqrt` before the call also suppresses the macro in the standard's terms; cmit
    does not see it, and the call is affected.
- **`FP_CONTRACT`** is parsed and placed as `FENV_ACCESS` is, and nothing is contracted whatever its
  state (D551): a product in a sum is two operations rounded twice, on every target, so the machine's
  result is the interpreter's, which the tests hold equal (D191). **`CX_LIMITED_RANGE`** is parsed and
  placed, and Annex G's algorithms are kept in every state (D552).
- **`<fenv.h>`** is cmit's own, `static inline` over the IR's environment operations, with Darwin's
  values and layouts (D553), and C23's `femode_t`, its functions and `__STDC_VERSION_FENV_H__` (D2411, D2760); `FLT_ROUNDS` reads the mode in force (D554); `__STDC_IEC_559__` is
  defined (D557).
- **A floating value converted to an integer type that cannot hold its truncation** — or an
  infinity, or a NaN — is undefined in C (§6.3.1.4p1). It is poison, as every other undefined
  arithmetic result is, and under `-fcheck` it traps where the conversion is written (D380). The
  truncation decides: `-0.5` converts to an unsigned 0. A conversion to `_Bool` is a comparison and
  has no range.
- **Constants.** A floating constant is rounded once to its type, to nearest, ties to even, from
  its decimal or hexadecimal spelling (sysl's `parse_f32` and `parse_real`); past the range it is an
  infinity and below it a zero, each with clang's warning. The checker folds an arithmetic constant
  expression in its type's format, and lowering reads the folded value; a constant operand's
  conversion to a floating type is done by lowering with the same functions, so `float f = 1;`
  stores `f32 1`. A static initializer is the constant converted to the object's type the same way.
- **A NaN.** An operation that makes one makes some quiet NaN (`ir.md` § Floating point); `fneg`
  flips only the sign, so `-NAN` keeps it in its own format. Across the two formats the sign is
  not promised: cmit folds the conversion to the canonical NaN, as the interpreter computes
  `fext`, where an AArch64 `fcvt` keeps the sign (D383).
- **Calls.** A floating parameter or result is its IR type. A `float` argument to a variadic
  function's `...` or to a function called without a prototype is promoted to `double` (`fext`);
  an old-style definition's `float` parameter arrives as a `double` and is narrowed on entry
  (`ftrunc`, D198) unless an earlier prototype said `float`. `va_arg(ap, double)` is `va.arg f64`.
  A struct holding floats is passed `byval` and returned `sret` as any struct is; which registers
  it travels in is the target's to decide from its layout (`aarch64.md § The calling convention`,
  D421), and cmit says nothing more.
- **Structs and `...`.** A struct or union passed after a prototype's `...` is a copy passed
  `byval`, and the call is made at a signature of its own that lists every argument after the dots
  as it is passed (`call.indirect (i32, ..., byval %struct.p, f64) -> i32, @v(…)`, D420, D424);
  `va_arg(ap, struct p)` is `va.arg %struct.p, %ap into` a temporary the expression names.
- **`<float.h>`** is every C17 macro over cmit's predefined `__FLT_*__`, `__DBL_*__` and
  `__LDBL_*__` names, which the target states. **`<math.h>`** declares each function of §7.12 in its
  three types for libSystem; `HUGE_VAL`, `INFINITY` and `NAN` are constant quotients; and the
  classification macros and quiet comparisons are builtins, clang's by name — `__builtin_isnan`
  (`fcmp.uno x, x`), `__builtin_isinf` and `__builtin_isfinite` (`fabs` against the infinity),
  `__builtin_isnormal`, `__builtin_signbit` (the sign bit of the value's bits),
  `__builtin_fpclassify` (selects), and `__builtin_isgreater` … `__builtin_isunordered` — each
  evaluating its argument once, in the argument's own type, an integer as a `double` (D384).
  `__builtin_issubnormal`, `__builtin_iszero`, `__builtin_issignaling`, `__builtin_isinf_sign`,
  `__builtin_isfpclass`, `__builtin_signbitf` and `__builtin_signbitl` are there too, and read the value's
  bits; under `FENV_ACCESS ON` so do all the classifications, so none raises an exception, for a
  signaling NaN either. Each is an integer constant expression when its argument is constant (D2533). The
  interpreter hosts `sqrt`, `fmod` and `fabs` and their `f` forms; a program calling another
  function of `<math.h>` runs only on the machine.

  Under C23 `<math.h>` also defines the macros the SDK lacks, each examining its argument once in its
  own type, an integer as a `double`: `issignaling`, `issubnormal` and `iszero` over the builtins of
  those names; `iscanonical` as `__builtin_isfpclass(x, 1023)`, true of every value, since every
  binary32 and binary64 encoding is canonical; and `iseqsig` over `__cmit_iseqsig`, private to this header,
  which is `==` raising invalid for any NaN where `FENV_ACCESS` is on (D2662). Before C23 the five
  names are the program's (**Decided (Claude, 2026-12-25, D2661):**).

The run tests hold each program to the interpreter, to the interpreter at `-O1`, and to the machine
at both levels; where the AArch64 back end refuses a program's floating point by name, the first two
are still held and the test is skipped quoting the refusal, so it goes live when the back end takes
the program.

## Complex numbers

**Decided (Claude, 2026-12-12, D440–D449).** cmit has C17's complex types, `float _Complex`,
`double _Complex` and `long double _Complex`, and Annex G's imaginary types, `float _Imaginary`,
`double _Imaginary` and `long double _Imaginary` (D440). `__STDC_NO_COMPLEX__` is not defined.
`__STDC_IEC_559_COMPLEX__` is not defined either: it promises all of Annex G, whose floating-point
exceptions cmit's `ignore` environment does not keep and whose library rules are libSystem's to
meet (D449). Clang and GCC have no imaginary type; everything below that names one is cmit's alone.

**Types.** `_Complex` or `_Imaginary` goes with `float`, `double` or `long double`, in any order
among the specifiers; GNU's integer complex types and a lone `_Complex` are below (D2529); anything
else is `'… ' is not a type`. A complex type is two of
its real type, real part first, with the real type's alignment; an imaginary type is one. The six
are distinct types, and `long double _Complex` is not `double _Complex` though they share a format.

**In the IR there is no complex type** (D60). A complex value is two IR values, its real and
imaginary parts, each an `f32` or `f64`; an imaginary value is one. In memory a complex object is
the layout `%complex.f64 = struct { f64 @0, f64 @8 }` (`%complex.f32` for `float`), read and
written a part at a time.

| C | IR |
|---|---|
| `z + w`, `z - w` | `fadd` or `fsub` on each part |
| `x + z`, `z - x`, `x - z` (x real) | the operation on the real part; the imaginary part itself, or `fneg` of it when `z` is subtracted |
| `x * z`, `z * x`, `z / x` | two `fmul` or `fdiv` — the real operand is never made complex (§G.5) |
| `a * b`, `a / b` (a, b imaginary) | `fneg (fmul a, b)`; `fdiv a, b` — a real result |
| `x * a`, `a / x`; `x / a` | `fmul`, `fdiv` — imaginary; `fneg (fdiv x, a)` |
| `a * z`; `z / a` | `(fneg (fmul a, z.im), fmul a, z.re)`; `(fdiv z.im, a, fneg (fdiv z.re, a))` |
| `x + a`, `x - a` | the pair `(x, a)`, `(x, fneg a)`: no arithmetic |
| `z * w` | the four `fmul`s, an `fsub` and an `fadd`; then `if` both are NaN (`fcmp.uno` each, `and`), `call @__cmit_cmul_d(a, b, c, d)` |
| `z / w`, `x / w`, `a / w` | `call @__cmit_cdiv_d(a, b, c, d)`, a part the dividend lacks `f64 0` |
| unary `-`, `+` | `fneg` on each part; the value itself |
| `z == w` / `z != w` | `fcmp.oeq` on each part, `and` / `fcmp.une` on each, `or`; a part an operand lacks is compared with zero |
| `z` as a condition, `(_Bool)z` / `!z` | `fcmp.une` with zero on each part, `or` / `fcmp.oeq` on each, `and`: a NaN part is true |
| to a complex type | each part converted; a part the operand lacks is `+0` (§6.3.1.7, §G.4.3) |
| complex to real or integer | the real part converted, the imaginary part discarded |
| imaginary to real, to integer; real to imaginary | `+0`; 0; `+0` (§G.4.2) |
| complex to imaginary | the imaginary part |

- **`I` is `_Imaginary_I`**, the builtin `__builtin_imaginary_i`, a constant 1 of type
  `float _Imaginary` (D444). A multiplication by the constant 1 is no operation, so `x + I * y` is
  exactly the pair `(x, y)` — for an infinite, NaN or negative-zero `y` too — and that is what
  `CMPLX(x, y)` is defined as (§7.3.9.3). Clang's `I` is the complex `(0, 1)`, so its
  `1 + INFINITY * I` has a NaN real part (`0 × ∞`) where cmit's is 1; `-I` is `(+0, -1)` here
  and `(-0, -1)` there.
- **`z * w` and `z / w` are §G.5.1's example algorithms**: an infinite operand gives an infinite
  product though the plain formula gives NaNs, a product that overflowed is infinite, a non-NaN
  dividend over zero is infinite, and a finite dividend over an infinite divisor is zero; the divisor
  is scaled by a power of two, so a quotient of huge or tiny operands does not overflow or underflow
  on the way. **The two functions are C, compiled into the unit that uses them** as internal
  functions (`__cmit_cmul_f`, `__cmit_cmul_d`, `__cmit_cdiv_f`, `__cmit_cdiv_d`, and the `__cmit_sign`,
  `__cmit_logb` and `__cmit_scalb` they call; `complex_rt.sysl`), so the interpreter runs the same
  arithmetic as the machine and the program needs no runtime library for it (D442). Clang calls
  compiler-rt's `__muldc3` and `__divdc3` in libSystem, which are the same algorithms; but
  libSystem's are built with contraction, and fuse `a*c + b*d`, so a quotient there can differ from
  cmit's in its last bit — `(1e300 + 1e300i) / (1e300 + 1e300i)` is exactly `1 + 0i` here and
  `1 - 1.2e-17i` from libSystem. cmit's value is compiler-rt's source built without contraction,
  which is what the tests hold it to. **Known limit:** the functions are compiled with
  `FENV_ACCESS` off whatever the unit says, so their operations are `rne ignore` (D545): run while a
  directed mode is in force, the interpreter rounds them to nearest and the machine by `FPCR`, so a
  complex `*` or `/` there may differ between the two in its last bits and in the flags it leaves —
  the case §7.6.1p2 makes undefined for code translated with the pragma off, as compiler-rt's
  `__muldc3` is. A test pins it (`fenv_the_complex_runtime_is_compiled_with_the_pragma_off`).
- **`#pragma STDC CX_LIMITED_RANGE ON`** is read and dropped: it permits the plain formulas
  (§7.3.4) and cmit does not take the permission.
- **Refused**, each a constraint of the standard: `<` `<=` `>` `>=` with a complex or imaginary
  operand (`'<' needs real operands`, §6.5.8p2); `++`, `--` and `~` of an imaginary one, and only of
  that (`needs a real or pointer type`, `needs an integer`, §6.5.2.4p1, §6.5.3.3p1); `%`, the
  shifts and the bitwise operators; a cast to or from a pointer; `__builtin_isnan` and its kin.
- **Constants.** The checker folds complex and imaginary constant expressions in the operands'
  format with the same steps lowering emits — the same `+0`s, the same un-widened operands, and
  §G.5.1's product and quotient written in sysl (`check_complex.sysl`, with `sysl.math`'s `ilogb`
  and `scalbln`) — so a static initializer holds the value the expression would compute (D446). A
  static complex object's initializer is its two parts.
- **Calls** (D441). A complex result is two results (`d0` and `d1`, or `s0` and `s1`). A complex
  parameter is two parameters, real part first — which is where AAPCS64 puts the homogeneous
  aggregate a complex number is: in two floating registers, or in two stack slots once the registers
  are gone. One case differs: with **one** register left the convention sends the pair to the stack
  whole and leaves the register empty, and there cmit declares the parameter `byval %complex.f64`.
  cmit counts the registers earlier arguments took to tell — one for a real or imaginary floating
  argument, two for a complex one, a struct's or union's floating members when it is a homogeneous
  aggregate of at most four (`FloatRegs`, `homogeneous`); `Target.float_arg_regs` is 8 on Darwin
  arm64. The AArch64 back end passes that `byval` as the homogeneous aggregate it is (D421), and a
  struct holding a complex number likewise. An imaginary parameter or result is its one float; in a
  variadic function's variable part a `float _Imaginary` is passed as a `double _Imaginary` (D447).
  **A complex number in the variable part** is the aggregate of its parts, as a struct there is:
  the call lists every argument after the dots, the complex one `byval %complex.fN`, and goes
  through the function's address (D424); `va_arg(ap, double _Complex)` is `va.arg
  %complex.f64, %ap into` a temporary whose two parts are then loaded (D445). A call with no
  prototype passes a complex argument as its two parts, as a prototype's parameter.
- **`__builtin_creal`, `__builtin_cimag` and `__builtin_conj`**, each with an `f` and an `l` form
  (clang's names): the argument converted to the complex type, then one part, or both with the
  imaginary part's sign flipped; constants when their argument is.
- **`<complex.h>`** declares the 66 functions of §7.3 for libSystem, defines `complex`,
  `imaginary`, `_Imaginary_I`, `_Complex_I` (the unit as a `float _Complex`), `I`, `CMPLX`,
  `CMPLXF` and `CMPLXL`, and makes `creal`, `cimag` and `conj` macros over the builtins as well as
  functions, so a program that only takes a complex number apart runs in the interpreter. The
  interpreter hosts no function of `<complex.h>`: a program calling `cabs`, `cexp`, `csqrt` or
  another runs only on the machine, and its interpreted run stops with `@cabs has no body and is
  not a host function this interpreter provides`. **`<tgmath.h>`** defines the 60 type-generic
  macros of §7.25 as generic selections; an imaginary argument is taken as the complex one of its
  type, not by §G.7's finer rule (D448).

### GNU's complex extensions

**Decided (Claude, 2026-12-24, D2529–D2535).** What clang 21 takes silently is silent here, in every
edition, and `-pedantic-errors` refuses it in clang's words.

- **Imaginary constants.** A suffix `i`, `j`, `I` or `J`, once, before or after an integer or floating
  constant's other suffix, makes the constant complex: `1.0i` is a `double _Complex` whose real part is
  `+0`, `2ui` an `unsigned _Complex` (D2529). It is **not** imaginary: only `I` has Annex G's type, so
  `x + 1.0i * y` is computed as GCC and clang compute it, and `x + I * y` is exactly the pair. `#if`
  refuses one.
- **Integer complex types.** `_Complex` goes with `char`, `short`, `int`, `long` and `long long`, signed or
  unsigned; alone it is `double _Complex`, with clang's warning. A value is two IR integers, and an
  object `%complex.i32 = struct { i32 @0, i32 @4 }`.
- **Their arithmetic** (D2530). Two complex integers meet in the wider element, the unsigned one of two
  equal ones, with no promotion: `char` parts stay `char`. A real integer is promoted first, and a
  floating operand of either kind makes the result floating. `+`, `-`, `*` and negation wrap in the
  element. A quotient by a real integer divides each part. A quotient by a complex one is the exact
  quotient, each part truncated toward zero and then wrapped: the products are formed at twice a signed
  element's width, and at two bits more for an unsigned one. A quotient by zero, or a signed one the
  element cannot hold, is no constant. `~z` is the conjugate of any complex number, and `++` and `--`
  step its real part.
- **Conversions** go part by part, by the rules for the real types; `_Bool` asks whether either part is
  not zero.
- **Calls** (D2531). A complex integer is passed as the struct of its two parts is, `byval %complex.iN`, and
  returned `sret %complex.iN`: one general register up to eight bytes, two up to sixteen. That is what
  clang does and what AAPCS64 says of the struct, so it takes no floating register.
- **`__real__` and `__imag__`** (D2531), of any arithmetic operand: a part of the operand's element type,
  which may be assigned, stepped and pointed to when the operand may. `__real__` of a real object is the
  object; `__imag__` of one is the value zero.
- **`{ re, im }`** initializes a complex object, static or automatic, wherever its initializer may stand
  in braces; `{ x }` is the ordinary conversion of `x`. `__builtin_complex(x, y)` makes the number of
  two values of one real floating type, each as it is, a negative zero or an infinity too (D2532).
- **Deliberate differences from clang** (D2535): a part keeps its object's `const`, a `constexpr` complex
  integer refuses a floating initializer, as a `constexpr int` does, and the pedantic text for an
  integer complex type is said of `_Complex unsigned` as well.

## Vectors

`__attribute__((vector_size(N)))` makes of an arithmetic type a vector of `N` bytes of it, as clang 21 has it
(`check_vector.sysl`, `lower_vector.sysl`). `N` is any multiple of the element's size up to 65536; `sizeof` is
`N` rounded up to a power of two, and the alignment that, up to 16.

- **An operator** is applied to each lane, and is one IR operation on whole vectors. The two sides are of one
  size, and the result has the left one's type; a signed lane wraps, as clang's does. A comparison gives
  signed lanes of the same width, −1 where it holds and 0 where not. A count of a shift is not reduced to
  its lane's width, and one past it is undefined.
- **A scalar beside a vector** becomes each of its lanes, if its type — or, for a constant, its value — fits
  a lane exactly; clang's truncation error is given otherwise. A scalar that does not fit but has the whole
  vector's size gives its bits.
- **A conversion** between two vectors whose lanes have as many bytes, written or not, keeps the bits; so does
  a cast to and from an integer of the vector's size. No conversion converts a lane's value.
- **`v[i]`** is a lvalue where `v` is, without an address. Under `-fcheck` an index past the last lane traps, as
  do a shift's count past the lane's width and the divisions C leaves undefined.
- **An initializer** in braces gives the lanes in order, zero for the ones it does not reach; a list may run
  on through vectors of an array or a struct.
- **A constant vector** is folded a lane at a time, so it is a static initializer, and a `constexpr` object.
- **Neither `!`, `&&`, `||` nor the condition of `?:`, `if` or a loop** takes a vector: clang takes these only in
  C++. The two arms of `?:` may be vectors.
- **A vector of more than 16 bytes** is passed by the address of a copy and returned through one
  (`aarch64.md § The calling convention`); any other is a value of the signature.

`ext_vector_type`, `neon_vector_type` and `matrix_type` are refused by name, and `__has_attribute` answers 0
for them. **Decided (Claude, 2026-12-24, D2508).**

**Where cmit differs from clang** (**Decided (Claude, 2026-12-24, D2509)**): an `_Atomic` vector is refused
("_Atomic cannot be applied to vector type"), as are lanes of a `_BitInt` narrower than 8 bits and a vector of
more than 65536 bytes, or of a negative size, which clang reads as a huge one; a complex
number beside a vector is refused, an integer one too, which clang takes in silence; and a type is printed
without the typedef it was written with.

## Atomics

C11's atomics are complete (`c17.md` § 3.2, parts 7, 9 and 13): `_Atomic` as a qualifier and as the
specifier `_Atomic(T)`, clang's `__c11_atomic_*` and GCC's `__atomic_*` builtins, `<stdatomic.h>`,
and `__STDC_NO_ATOMICS__` left undefined.

- **Types** (`check.sysl`, `check_atomic.sysl`). `_Atomic` is a qualifier of cmit's types that is part
  of a type's identity (D500): lvalue conversion drops it, but `int *` and `_Atomic int *` are
  incompatible and `void f(int)` does not redeclare `void f(_Atomic int)`, as clang judges both; a
  call's value is never atomic (D501). The specifier refuses an array, a function, an atomic, a
  qualified or an incomplete `T`, the qualifier an array, a function or an incomplete type, each in
  clang's words. Member access on an atomic struct or union and an atomic bit-field are refused. An
  atomic object takes an expression as its initializer, never braces (D508).
- **Layout** follows clang (D56): up to 16 bytes padded to a power of two and aligned to it
  (`_Atomic struct { char a, b, c; }` is 4 bytes aligned 4), above that the type's own.
- **Accesses** (`lower_atomic.sysl`). An object of a power-of-two size of at most 16 bytes, aligned
  to it, is moved by the IR's atomics; a struct, union or complex number as the integer of its padded
  size through a zeroed temporary, so padding is zero and a compare-exchange compares its members'
  bytes (D503); the temporary is read with `load.indet`, since the structure's own unwritten bytes are
  copied over the zeros (§ Reading memory nobody wrote). Every other object is reached through libSystem's generic `__atomic_load`,
  `__atomic_store`, `__atomic_exchange` and `__atomic_compare_exchange`, the lock a clang-built unit
  takes too (D57, D502). Reads, writes, `++`, `--` and compound assignments are `seq_cst`; an
  integer's `+ - & | ^` by an integer is one `rmw`, a float's `+` and `-` in its own type `rmw.fadd` or
  `fsub`, and everything else — a pointer's steps among it, which keep their provenance — a weak
  `cmpxchg` loop (D58, D506). `volatile _Atomic` adds `.volatile`. An atomic `_Bool` converts every
  result to 0 or 1, where clang 21 does not (D511).
- **Builtins.** Both families are type-checked as clang checks them; an order the operation may not
  take draws clang's warning and is `seq_cst`, as is one that is not a constant; `consume` is
  `acquire`; a `relaxed` fence is nothing (D504). The lock-free questions fold for 1, 2, 4, 8 and 16
  bytes, and otherwise ask libSystem's `__atomic_is_lock_free` when the program runs (D505), which
  the interpreter does not host.
- **The `__sync` builtins** (`check_sync.sysl`, D2526): `__sync_fetch_and_OP` and
  `__sync_OP_and_fetch` for `add`, `sub`, `or`, `and`, `xor` and `nand`,
  `__sync_bool_compare_and_swap`, `__sync_val_compare_and_swap`, `__sync_lock_test_and_set`,
  `__sync_lock_release`, `__sync_swap` and `__sync_synchronize`, all but the last also with a `_1`,
  `_2`, `_4`, `_8` or `_16` suffix, which says nothing: the pointee gives the width. They work on
  integers (`_Bool`, an enum, `__int128` and a `_BitInt` of a power-of-two width among them) and
  pointers, checked and refused in clang's words; arguments past the builtin's own are checked and not
  evaluated; `nand` draws clang's warning that it is `~(a & b)`. Each is `seq_cst`, but
  `lock_test_and_set` is `acquire` and `lock_release` `release` (D2527). On a pointer object the
  operand is a pointer whose address is a number of bytes, or the bits; the operation keeps the
  object's provenance (D2528). `__GCC_HAVE_SYNC_COMPARE_AND_SWAP_n` is defined for each width up to
  the widest atomic.
- **`__sync_fetch_and_min`, `max`, `umin` and `umax`** are not generic: each is checked as a call of
  clang's declaration, `int (volatile int *, int)`, or `unsigned int` in both places for the `u`
  forms (another pointer is warned of, and refused under `-pedantic-errors`), takes no size suffix, and is one `rmw.min.s`, `max.s`, `min.u` or `max.u`, `seq_cst`,
  answering the value before (**Decided (Claude, 2026-12-25, D2664):**). Where the target has no
  lock-free operation that wide it is a compare-exchange loop through the generic functions.
- **`<stdatomic.h>`** is cmit's, over the `__c11` builtins, its fences and flag functions also
  `static inline` functions (D509); clang's own header reads unchanged, which needed `__has_include`,
  `__has_include_next` and `#include_next` in the preprocessor (D510).
- An atomic struct, union or complex number as a parameter or a result is refused in lowering
  (D507).

## The hosted library under C23

On Darwin, cmit's wrappers over `<string.h>`, `<stdlib.h>`, `<time.h>`, `<wchar.h>` and `<assert.h>`
add, under C23 alone (`headers_hosted.sysl`, D1653, D2160–D2167, D2410):

- `memset_explicit`, over `__builtin_memset_explicit`, whose fill is one volatile store a byte, so it
  stays when the object is never read again (D2161);
- `memchr`, `strchr`, `strpbrk`, `strrchr`, `strstr`, `bsearch`, `wcschr`, `wcspbrk`, `wcsrchr`,
  `wmemchr` and `wcsstr` as function-like macros giving a `const` result for a `const` argument, which
  clang's headers do not do (D2162);
- `memalignment`, `free_sized`, `free_aligned_sized`, `strfromd`, `strfromf`, `strfroml` (-1 for a
  format §7.24.1.3 does not allow, D2163), `once_flag` and `call_once` (D2165);
- `timespec_getres` for `TIME_UTC` (D2164), and `WCHAR_WIDTH`;
- `assert` with an ellipsis, which still takes one scalar operand (D2410).

`<string.h>`, `<time.h>` and `<assert.h>` state `__STDC_VERSION_*_H__`; `<stdlib.h>`, `<wchar.h>`, `<math.h>`,
`<stdio.h>` and `<inttypes.h>` do not (D2160).

### Known non-conformance: libSystem

cmit does not reimplement `printf`, `strtol` or the math functions (D1657). Each gap below was
measured by a program built with clang against the macOS SDK and run:

| call | C23 asks | libSystem answers |
|---|---|---|
| `strtol("0b101", &e, 0)`, and with base 2 | 5 | 0, `e` at `"b101"` |
| `strtoul`, `strtoll`, `strtoull`, `strtoimax`, `wcstol` of `0b101` | 5 | 0 |
| `sscanf("0b101", "%i", &i)` | 5 | 1 item, 0 |
| `sscanf("101", "%b", &u)` | 5 | -1 |
| `printf("%b %B", 5u, 5u)`, `wprintf` alike | `101 101` | `b B` |
| `printf("%w8d %w32d %wf32d", …)` | the values | `w8d w32d wf32d` |

`<math.h>` against §7.12, in the installed SDK (D2166). "Declared" is by `<math.h>` under
`-std=c23`, "exported" by `dlsym` in libSystem:

| C23 additions, each with its `f` and `l` forms | declared | exported |
|---|---|---|
| `acospi`, `asinpi`, `atanpi`, `atan2pi`, `cospi`, `sinpi`, `tanpi` | no | no |
| `exp10`, `exp10m1`, `exp2m1`, `log10p1`, `log2p1`, `logp1` | no | no |
| `compoundn`, `pown`, `powr`, `rootn`, `rsqrt` | no | no |
| `llogb`, `fromfp`, `ufromfp`, `fromfpx`, `ufromfpx` | no | no |
| `fmaximum`, `fminimum`, and their `_num`, `_mag` and `_mag_num` forms | no | no |
| `nextup`, `nextdown`, `roundeven`, `canonicalize` | no | no |
| `getpayload`, `setpayload`, `setpayloadsig`, `totalorder`, `totalordermag` | no | no |
| the narrowing `fadd`, `fsub`, `fmul`, `fdiv`, `ffma`, `fsqrt` and their `d` forms | no | no |
| the macros `iscanonical`, `issignaling`, `issubnormal`, `iszero`, `iseqsig` | no; cmit's `<math.h>` defines them (D2661) | — |
| the macros `FP_LLOGB0`, `FP_LLOGBNAN`, `FP_INT_*`, `FP_FAST_FADD` | no | — |

The SDK has its own `__sinpi`, `__cospi`, `__tanpi` and `__exp10` (`double` and `float`), which are
not C23's names.

## Not lowered yet

Each of these is refused at its place with `cmit cannot lower <what> yet` (D112):
a jump out of a statement expression that is an operand of `&&`, `||` or `?:` where its target is a plain block (D832,
D2322), and an atomic struct, union or complex number as a parameter or result (D507).
`_Thread_local` is refused by the parser before lowering.

## Testing

- **Per construct**: lower a small function, print the IR, compare with the expected text; then run
  it in the interpreter.
- **The corpus**: the C programs from `cc`'s tests (and the nine run-heavy test files left in Bitty8,
  to be salvaged) run in the interpreter, compared with their expected output.
- **Differential**: the same programs built by host clang, run natively, outputs compared.
- **UB found**: a program the interpreter reports for undefined behaviour is a finding about the
  program or about the lowering, and the report names the C location.

## Aliasing and bounds

1. Strict aliasing. **Decided (Claude, 2026-12-10, D47): cmit emits no alias classes at first** (as
   `-fno-strict-aliasing`). Classes say two accesses *never* alias, so getting one wrong miscompiles
   silently, and C's effective-type rules have to deal with character-type access, unions,
   `memcpy`'d objects and aggregates first. The first alias tests are an overlapping `memmove` and a
   load that must see a store made through a second pointer of another type. Classes come later,
   behind a flag, once the interpreter can check them (an effective-type shadow per byte).
2. Pointer arithmetic under `-fcheck`. **Decided (Claude, 2026-12-10, D48):** `-fcheck` checks an
   index only where the bound is in the type the front end already knows (`int a[10]; a[i]` checks
   `i` against 10 and traps), as UBSan's `-fsanitize=array-bounds` does. Nothing that needs
   allocation sizes at run time: full bounds checking is the interpreter's job, which checks every
   access exactly.

### restrict

**Decided (Claude, 2026-12-23, D2338).** A parameter whose own type is a `restrict`-qualified pointer in the
function's **definition** (`int *restrict p`, `int a[restrict n]`, a typedef of one; no declaration's
qualifier counts, §6.7.6.3p15) is `noalias` (`ir.md § The noalias promise`). C's rule (§6.7.3.1p4) binds any two
accesses to an object modified while the function runs, and the IR's an access and the last write before it, so a
program C defines keeps the IR's promise, with three exceptions, and a parameter any of them touches says
nothing:

- **given another pointer.** After `p = q`, C's `p` reaches what `q` points to, and the IR's promise is of the
  pointer that came in. `p++`, `--p`, `p += n`, `p = p + n` and `p = &p[n]` move it along its own array and
  keep the promise; every other assignment loses it;
- **its address taken**, or `volatile` or `_Atomic`;
- **in a unit that reads or writes a bit-field**, in any function. Two adjacent bit-fields are two objects to C,
  and a store to either writes the bytes they share.

A store to a union's member takes nothing away: it touches the member's bytes alone, so in
`*q = 5; p->c = 1;` the pointer `q` may point at a byte past the member (**Decided (Claude, 2026-12-24,
D2359)**).

`restrict` on a block's or a file's variable, a structure's member or a pointer inside another type is accepted
and promises nothing (D2339), as leaving it out always may (§6.7.3p8).

One difference from the letter of §6.7.3.1p3 is deliberate: there a pointer is "based on" `p` if changing `p`
would change it, which makes `(p == q) ? q : r` and `q + (p - q)` based on `p`. Here only what is computed from
the pointer itself is. Clang 21 compiles `q + (p - q)` as not based on `p` too. It also uses the promise of a
parameter whose address is taken, which cmit leaves unsaid.
