# c17 — b8cc and mica from C99 to C17: inventory and design

Part (a) of the C17 work (user, 2026-12-10: "Let's now aim for C11 … actually C17"). This **reverses**
the 2026-12-02 decision that `_Complex` stays refused. Bitty8 = `/Users/ed/dev/sysl-lang/bitty8`
(`dev`), mica = `/Users/ed/dev/mica` (`dev`), Bitty8's `libc/` submodule. Nothing here is code.

## 0. Sources and conventions

- **The text.** N1570 (C11's final draft, open-std.org) is the cited text: `§x.y.zpN` is its clause
  and paragraph. N2176 (C17's draft) was fetched but is password-protected and could not be read, so
  C17's differences are taken from WG14's defect log (`docs/summary.htm`), listed in §1.4.
  Anyone holding ISO/IEC 9899:2018 should check the §1.4 rows against it. C11's change list is
  N1570's Foreword p6. It has the same items as C17's Annex M.3, which this plan walks in §1.1 and §4.
  C17's M.4 has no new feature, only corrections: `__STDC_VERSION__` is 201710L and `ATOMIC_VAR_INIT`
  is obsolescent (DR 485).
- **The standing rules hold in every part.** Code is written only from the standards. clang is an
  oracle, recorded once (cc.md § Testing). Each part must be correct and complete over its scope; code
  size on Bitty8 does not limit it. Every feature and edge gets a test (Critical Rule 4). A sysl gap
  stops the work and is reported; none is expected here.
- **The oracle commands move to C17.** New captures use `clang --target=msp430 -std=c17
  -funsigned-char -fsyntax-only -pedantic-errors …` for acceptance and `clang -std=c17
  -funsigned-char -fno-builtin -w` for run output. Tests that pin a C99 answer keep the `-std=c99`
  capture and run b8cc with `-std=c99` (§1.3).
- **What b8cc has today** (grep of `cc/` and `docs/cc.md`):
  - Its keywords are C99's (`ctoken.sysl:50`).
  - `_Complex` and `_Imaginary` are parsed only to be refused (`parse_decl.sysl:120`, pinned by
    `tests_parse_errors.sysl:58`).
  - None of `_Static_assert`, `_Generic`, `_Noreturn`, `_Alignas`, `_Alignof`, `_Atomic` or
    `_Thread_local` exists.
  - An unnamed struct or union member is refused, and the error text names C99
    (`check.sysl:378`, pinned `tests_check.sysl:311`).
  - A typedef redefinition is an error (`check.sysl:984`, pinned `tests_check.sysl:161`).
  - Only `L` prefixes are lexed (`lex.sysl:152`, `ctoken.sysl:98`).
  - The predefined macros are `__STDC_VERSION__ 199901L` and `__STDC_HOSTED__ 0`
    (`target.sysl:308`).
  - There is no `-std` option.
  - Every alignment is 1, and `target_problem` refuses any other (cc.md § The target). The assembler
    has no alignment directive (asm.md § Directives).
  - `tests_types.sysl` already uses clang's `_Generic` and `_Static_assert` as oracles for the
    checker's types and values (cc.md § Testing). b8cc itself has neither.

## 1. The compiler inventory

### 1.1 Every C11/C17 language change against C99

Of the language changes, **0 are done and 17 are to do**. Two C17 corrections (DR 412 `#elif` and
DR 464 `#line`) are already met. Each row below gives what b8cc does today, then what it must do.

**1. `_Static_assert` (§6.7.10; member lists §6.7.2.1p1).**
- Today: absent.
- Must do: a declaration at file scope, at block scope, in a `for` init clause (as clang takes it)
  and in a struct-declaration-list.
- The expression is an integer constant expression (§6.7.10p3). Zero gives an error whose text
  includes the string literal's text (§6.7.10p2), in clang's wording.
- C17 requires the message.
- Tests:
  - each place it may appear;
  - a non-constant expression;
  - a missing message (an error in C17, captured);
  - a failing assertion inside a struct, and inside a never-instantiated position.

**2. `_Generic` (§6.5.1.1).**
- Today: absent.
- Must do:
  - The controlling expression is not evaluated. Its type is taken after lvalue conversion, so
    qualifiers and `_Atomic` drop and arrays and functions decay (C17 wording, DR 481).
  - No two associations may have compatible types, and there may be at most one `default`
    (§6.5.1.1p2).
  - Each association's type must be a complete object type that is not variably modified.
  - With no match and no `default`, it is an error.
  - The result is the selected expression: its type, value category, null-pointer-constant-ness and
    constant-expression-ness are all kept (p3, p4). So it works in an ICE, an `#if`-free static
    initializer, and as an lvalue.
  - Qualified rvalues (DR 423): a cast to `const int` and a call of a function returning
    `const int` have type `int`.
- Tests: every arithmetic type, including `char`/`signed char`/`unsigned char` distinctness, `enum`
  versus its compatible integer type, `long double` versus `double` (distinct even at
  `-mdouble=32`), pointer qualifiers, arrays and functions decaying, and the four constraint errors.
- **This part also re-runs `tests_types.sysl`'s clang-confirmed types through b8cc's own
  `_Generic`.**

**3. `_Noreturn` and `stdnoreturn.h` (§6.7.4p8–p12, §7.23).**
- Today: absent.
- Must do: a function specifier, functions only.
  - A `return` in a `_Noreturn` function draws a warning, and so does a reachable end, in clang's
    wording ("function declared 'noreturn' should not return").
  - `_Noreturn` on `main` is refused in a hosted unit (§6.7.4p4). This needs §1.1 row 16.
  - The generated code is unchanged: no epilogue is dropped and no call site changes. So the
    library's byte pins hold when the headers gain `_Noreturn`.
- Tests: a definition, a prototype, a mixed redeclaration, a specifier on an object (an error), and
  each warning.

**4. `_Alignas` (§6.7.5).**
- Today: absent.
- Must do: parse both forms. The forbidden positions are typedefs, bit-fields, functions, parameters
  and `register` (p2).
  - Zero has no effect (p6).
  - An alignment less strict than the type's is an error (p4).
  - The rule between a definition and other declarations is p7.
  - The value must be a power of two (§6.2.8p4).
  - `_Alignof(max_align_t)` is 1, so every alignment above 1 is *extended* (§6.2.8p3), which an
    implementation may refuse (§6.7.5p3, a constraint).
  - **Decision D1** is whether extended alignments are honoured (part C10) or refused with a
    diagnostic.
- Tests: each constraint, `_Alignas(type)`, `_Alignas(0)`, and the strictest-of-several rule.

**5. `_Alignof` (§6.5.3.4p1, p3).**
- Today: absent.
- Must do: `_Alignof(type-name)` is an ICE of type `size_t`.
  - A function type or an incomplete type is an error.
  - An array type gives its element's alignment.
  - `_Alignof(expr)` is refused: it is GNU's form, and clang's `-pedantic-errors` refuses it too.
  - The answer is 1 for every type unless D1 adds extended alignment. A struct with an `_Alignas`
    member then takes the largest.
- Tests: every scalar, `max_align_t`, arrays, incomplete types, and `-mint32`/`-mdouble=32` (still 1).

**6. `_Atomic`, qualifier (§6.7.3) and specifier `_Atomic(T)` (§6.7.2.4).**
- Today: absent.
- Must do, as types:
  - The specifier refuses an array, a function, an atomic or a qualified `T` (§6.7.2.4p3).
  - The qualifier refuses an array or a function type (§6.7.3p3).
  - The size and representation are the plain type's, with alignment 1.
  - Lvalue conversion drops it (§6.3.2.1p2).
  - Member access on an atomic struct or union is refused, as clang refuses it (§6.5.2.3p5 leaves it
    undefined).
  - Atomic bit-fields are refused (§6.7.2.1p5 leaves them to the implementation).
- Must do, as operations: loads, stores, `++`/`--` (§6.5.2.4p2, §6.5.3.1) and compound assignment
  (§6.5.16.2p3) are each indivisible.
- Design: §2. Tests: §5, parts C8 and C9.

**7. `_Thread_local` (§6.7.1p3–p4, §6.2.4p4).**
- Today: absent.
- Must do, as a storage class:
  - It goes alone, or with `static` or `extern`.
  - At block scope it needs `static` or `extern`.
  - It is not allowed on a function.
  - Every declaration of the object must agree.
  - The address of a thread-local object is **not** an address constant (§6.6p9 names static
    storage duration only), so `static int *p = &tl;` is refused, as clang refuses it.
- Design: §2.4.

**8. Anonymous structures and unions (§6.7.2.1p13, p19 example).**
- Today: refused (`check.sysl:378`).
- Must do: an untagged struct or union member with no declarator. Its members are found as the
  enclosing record's, recursively.
  - A duplicate name across the levels is an error.
  - Layout is in order and packed, as now.
  - Initializers: braces may elide into the anonymous member, which is a sub-aggregate (DR 413).
    Designators may name `.x` through it.
  - `__builtin_offsetof` works through it.
  - A flexible array member is allowed at the end of an anonymous struct that ends the outer struct
    (DR 502).
  - An anonymous struct in a union (DR 499).
  - `struct T { int a; };` with a tag inside a struct declares only the tag and draws clang's warning
    "declaration does not declare anything" (DR 492).
  - Microsoft's typedef-named anonymous member is refused.
- Under `-std=c99` the current refusal stays.

**9. Typedef redefinition (§6.7p3).**
- Today: an error (`check.sysl:984`).
- Must do: the same type again is allowed if it is not variably modified. "The same" means
  identical, qualifiers included: `typedef int A[]; typedef int A[3];` is still an error, in clang's
  words. A VLA typedef again is an error. The `-std=c99` error stays.

**10. Unicode literals (§6.4.4.4, §6.4.5).**
- Today: only `L`.
- Must do:
  - `u8"…"` is a `char` array, UTF-8 encoded from the source and from UCNs.
  - `u"…"` and `u'…'` are `char16_t`, UTF-16, with a surrogate pair past U+FFFF in a string.
  - `U"…"` and `U'…'` are `char32_t`.
- `char16_t` is `uint_least16_t`: `unsigned int` by default, `unsigned short` at `-mint32`.
  `char32_t` is `unsigned long`. These become `Target` fields beside `wchar_type`, with the
  predefined `__CHAR16_TYPE__` and `__CHAR32_TYPE__` (clang's names).
- A `u'…'` character outside the BMP, or a multi-character `u`/`U` constant, follows clang
  (implementation-defined by §6.4.4.4p11): an error, captured.
- Concatenation: an unprefixed literal takes the other's prefix. Two different prefixes are refused,
  as clang refuses them (§6.4.5p2 leaves it to the implementation).
- Under `-std=c99`, `u"x"` is the identifier `u` followed by a string. A test pins that, since a macro
  `u` changes the meaning.
- `#if u'x'` has the value the program gives it.
- Bitty8's `L` strings are already UTF-16, so `L"…"` and `u"…"` have the same code units. At the
  default width they also have the same type (`unsigned int`).

**11. `__STDC_VERSION__` (§6.10.8.1).**
- Today: 199901L.
- Must do: 201710L, 201112L under `-std=c11`, and 199901L under `-std=c99`. The `tests_c99pre.sysl`
  literals split by mode.

**12. Conditional feature macros (§6.10.8.3) and environment macros (§6.10.8.2).** The table gives
what b8cc defines when the work is done.

| Macro | At the end | Meanwhile |
| --- | --- | --- |
| `__STDC_NO_ATOMICS__` | undefined | 1 from C1 until L4 lands |
| `__STDC_NO_COMPLEX__` | undefined | 1 from C1 until L5c lands; while it is defined, `__STDC_IEC_559_COMPLEX__` may not be (§6.10.8.3p2) |
| `__STDC_NO_THREADS__` | undefined (threads.h exists; `thrd_create` fails, §2.4) | 1 from C1 until L3 lands |
| `__STDC_NO_VLA__` | undefined (b8cc has VLAs) | — |
| `__STDC_UTF_16__`, `__STDC_UTF_32__` | 1 each (C3) | — |
| `__STDC_ISO_10646__` | undefined: a UTF-16 `wchar_t` cannot hold every character (§6.10.8.2) | — |
| `__STDC_IEC_559__` | undefined (D5: no Annex F claim) | — |
| `__STDC_IEC_559_COMPLEX__` | undefined: G.1p1 makes Annex G a supplement to F | — |
| `__STDC_LIB_EXT1__` | undefined (Annex K out, D6) | — |
| `__STDC_ANALYZABLE__` | undefined (Annex L out, D6) | — |

**13. C11's Annex D identifier characters.**
- Today: `annex_d.sysl` holds C99's list.
- Must do: C11 replaced it with D.1 (the ranges allowed) and D.2 (the ranges not allowed first). C17
  uses C11's list and C99 mode keeps C99's. clang at `-std=c17` is the oracle.

**14. `_Complex` types and arithmetic (§6.2.5p11–p13, §6.3.1.6–§6.3.1.8, §6.5).**
- Today: refused.
- Must do:
  - `float`, `double` and `long double` `_Complex`. `_Complex` alone is an error (§6.7.2p2).
  - Conversions: real to complex, complex to real (the imaginary part dropped), complex to
    complex, and complex to `_Bool`. The last is true if either part is nonzero (§6.3.1.2, DR 447).
  - The usual arithmetic conversions keep the type domain (§6.3.1.8p1). So `real × complex` is two
    real multiplications, and the real operand is not made complex. This matters for infinities and
    signed zeros.
  - The operators: `+ - * /`, unary `+ -`, `== !=` (§6.5.9) and `!`, compound assignment, casts,
    `sizeof`, `va_arg`, arguments, returns, and static initializers. Complex constant expressions are
    folded (§6.6p8).
  - Refused: relational operators, `++`/`--` (§6.5.2.4p1), `%`, bitwise operators, and GNU's `~`
    conjugate.
  - `_Imaginary` stays refused (D4).
- Design: §3.

**15. `CMPLX`'s compiler needs (§7.3.9.3).**
- `CMPLX(x, y)` must act "as if" it were `(double complex)((double)(x) + _Imaginary_I * (double)(y))`
  but make the value exactly, even when `y` is infinite or NaN. With no `_Imaginary`, that needs a
  builtin.
- **`__builtin_complex(x, y)`**: the GCC and clang name, so test programs compile under the oracle
  as they are. It takes two real operands of the same floating type and gives the complex type made
  from them. It is a constant expression when both are.
- `complex.h`'s `_Complex_I` is `__builtin_complex(0.0f, 1.0f)`, and `CMPLXF`/`CMPLXL` are the same
  builtin over casts.

**16. `__STDC_HOSTED__`, main, and hosted constraints (§4p6, §5.1.2.2.1, §6.7.4p4).**
- Today: 0. crt0 calls `main` with nothing (libc.md § Startup), so `int main(int argc, char **argv)`
  reads garbage.
- Must do (if D3 is taken):
  - The sysroot's link claims hosted: `__STDC_HOSTED__ 1`, and crt0 pushes `argc = 0` and
    `argv → { NULL }` (§5.1.2.2.1p2 allows `argc` 0).
  - `-ffreestanding` gives 0.
  - In a hosted unit, no function specifier may appear on `main` (§6.7.4p4).
- A hosted implementation must supply the whole library apart from the optional features §6.10.8.3
  names. That is true once the library parts land, so the claim flips in part F.

**17. `-std=` (driver).**
- Today: none.
- Must do (D2): `-std=c99|c11|c17|c18|iso9899:1999|iso9899:2011|iso9899:2017|iso9899:2018`, last one
  wins, `c17` the default. `gnu*` is an error naming the accepted values. It becomes `Target.std`, read
  by the lexer (row 10), the checker (rows 8, 9, 13) and the predefines (row 11).
- The C11 keywords are keywords in every mode. They are reserved identifiers in C99 anyway, and clang
  accepts them there. So `-std=c99` differs only in rows 8–11 and 13, and in mica's `gets` (§4).
- `--make-sysroot` builds the library at `-std=c17`.

### 1.2 Smaller C11 changes the parts absorb

| Change | Part |
| --- | --- |
| §6.4.1's seven new keywords | C1 |
| §6.2.4p4 thread storage duration | C5 |
| §6.5.16.1 simple assignment to an atomic lvalue | C8 |
| §6.7.2.1p5: a bit-field's type is qualified or unqualified, which takes in `_Atomic` | C8 |
| §6.7.9p10: a static union's first named member is zeroed; padding is zero (Bitty8 has none but the bits after a bit-field) | C2 checks it |
| The §5.1.2.4 memory model: no write is invented into another memory location, such as a bit-field's neighbour (§3.14) | C8, a test that a bit-field store touches only its bytes |
| §7.14.1.1p5: a signal handler may touch lock-free atomics | L4 |

### 1.3 Existing tests that change meaning

These keep `-std=c99` in the test and gain a C17 twin:
- `tests_check.sysl:161` (typedef redefinition) and `:311` (unnamed member);
- `tests_parse_errors.sysl:58` (`_Complex`);
- the `__STDC_VERSION__` lines of `tests_c99pre.sysl`, and `tests_target.sysl`'s predefine list
  (it gains `__CHAR16_TYPE__`, `__CHAR32_TYPE__`, `__STDC_UTF_16__`, `__STDC_UTF_32__`, and the
  interim `__STDC_NO_*__`).

The library's byte pins at `-O0`/`-O1` must not move from a version bump alone (`_Noreturn` changes
no code, by row 3).

### 1.4 C17's defect resolutions that touch b8cc

Status is as WG14's summary page has it.

| DR | Subject | b8cc |
| --- | --- | --- |
| 411 | predefined macro values | C1 (`__STDC_VERSION__` 201710L) |
| 412 | `#elif` in a group already taken | **done**: `pp.sysl:335` evaluates nothing once a group is taken |
| 413 | initializing anonymous members | C2 |
| 423 | qualified rvalues | C4 (casts and call results unqualified) |
| 426 | G.5.1: `-yv`, `-x/v` | C7 (the helpers' rules) |
| 431 | `atomic_compare_exchange` on structs compares representation | C9 (memcmp of the bytes) |
| 434, 435 | constraints on `_Atomic` and `_Imaginary` | C8, C6 |
| 444, 445, 494 | alignment: where specifiers go, and their evaluation | C1, C10 |
| 447 | complex to `_Bool` | C6 |
| 448 | `# non-directive` | C1 checks pp (clang: a `#` followed by an unknown name in a skipped group is ignored) |
| 458 | `ATOMIC_*_LOCK_FREE` usable in `#if` | L4 (plain `2`) |
| 464 | `#line` | **done** (cc.md § The preprocessor) |
| 466 | scope of a `for` declaration | C1 checks it with `_Static_assert` in the clause |
| 481 | `_Generic` lvalue conversion | C4 |
| 483 | `__LINE__` in a macro split over lines | C1 checks clang's answer against b8cc |
| 485 | `ATOMIC_VAR_INIT` obsolescent | L4 |
| 486 | arithmetic on atomic objects (`fetch_add` on an atomic pointer steps by elements, §7.17.7.5p3) | C9 |
| 489 | ICE operands (`sizeof`/`_Alignof` of a non-VLA operand) | C1 |
| 492, 499, 502 | anonymous struct edge cases | C2 |
| 495 | evaluation of an atomic type specifier's expression | C8 |
| 496 | `offsetof` designators | C2 (through anonymous members) |

## 2. `_Atomic` and `_Thread_local` on Bitty8

### 2.1 What the machine gives

From bitty8.md §5 and §7:
- Interrupts are sampled **between instructions**. So any one instruction is indivisible against IRQ
  and NMI alike. That covers `LD A,[m]`/`ST [m],A` and the 16-bit `LD D,[m]`/`ST [m],D`.
- `DI` and `EI` clear and set I. `PUSH F`/`POP F` save and restore I with the flags (§2: "I lives in
  F"). So `PUSH F / DI / … / POP F` makes a sequence indivisible against **IRQ** and restores
  whatever state the caller had. Nesting, and use inside an IRQ handler, both work.
- **NMI is not maskable.**
- There is no read-modify-write of memory except `INC`/`DEC [SP+o]`, which is frame-only.

### 2.2 Design

- **Lock-free values.** Every `ATOMIC_*_LOCK_FREE` is **2**, and `atomic_is_lock_free` answers true
  for every object. Masking interrupts takes no lock and cannot deadlock. Each operation is
  indivisible against every C-visible asynchronous agent: no thread, signals only by `raise`, and an
  `__interrupt` handler is an IRQ.
- **The NMI caveat** goes in abi.md: an NMI handler sees an atomic object whole only through a plain
  load or store of 1 or 2 bytes. **D7** asks whether to report 1 ("sometimes") for wider types
  instead.
- **Code generation** (C8):
  - A load or store of a 1- or 2-byte atomic lvalue is the one instruction the generator already
    emits. C8 checks that the generator never splits a word into two byte accesses for an atomic
    lvalue, and pins that.
  - Everything else is the ordinary sequence bracketed by `PUSH F / DI / … / POP F`. That covers a
    wider load or store (a `long`, `long long`, `double`, struct, or `int` at `-mint32`), every RMW
    (`++`, `--`, `op=`, including the floating ones), and the generic functions.
  - Helpers called inside the bracket (`__mulhi3`, `__adddf3`, …) never touch I (abi.md
    § Registers), so the bracket may hold a call.
  - **POP F restores N, Z, V and C.** The generator must not test flags from inside a bracket after
    it, and the peephole pass must treat `POP F` as defining every flag. Both are tested:
    `if (x += 1)` on an atomic `x`.
  - The peephole pass treats `DI`, `EI`, `PUSH F` and `POP F` as barriers. No load or store moves
    across them.
- **Memory orders.** There is one core and no cache, so every order is `seq_cst`.
  `atomic_thread_fence` and `atomic_signal_fence` are compiler barriers: an empty asm-level
  barrier the peephole pass will not move code across. `memory_order` takes clang's values 0–5.
- **Builtins** (C9) are type-generic, checked like `__builtin_va_arg`, and generate inline bracketed
  code:
  - `__b8_atomic_load(p, mo)`
  - `__b8_atomic_store(p, v, mo)`
  - `__b8_atomic_exchange(p, v, mo)`
  - `__b8_atomic_compare_exchange(p, expected, desired, mo_s, mo_f)`, which answers `_Bool` and
    writes `*expected` on failure (§7.17.7.4p2)
  - `__b8_atomic_fetch_op(p, v, mo)` for op ∈ add, sub, or, xor, and. `add` and `sub` on an atomic
    pointer step by elements (§7.17.7.5p3, DR 486).
  - `__b8_atomic_is_lock_free(p)`, which is constant 1.

  Objects over 8 bytes (an atomic struct) call **libb8rt helpers** for the byte work, bracketed by the
  caller:
  - `__b8_atomic_copy(dst, src, n)`;
  - `__b8_atomic_cmpxchg(p, expected, desired, n)`, which compares representations (DR 431).
- **`stdatomic.h`** (L4) is macros over these:
  - the 28 generic functions;
  - `atomic_flag`, a struct of one `_Atomic unsigned char`: `test_and_set` is an exchange with 1,
    `clear` a store of 0, and `ATOMIC_FLAG_INIT` is `{0}`;
  - `kill_dependency(y)` is `(y)`;
  - `ATOMIC_VAR_INIT(v)` is `(v)`, obsolescent;
  - the 37 `atomic_*` typedefs.

### 2.3 Sizes

| Item | Cost |
| --- | --- |
| A bracket | 3 bytes: `PUSH F`, `DI`, `POP F` |
| An atomic `long` `+=` | the plain sequence and 3 bytes |
| The struct helpers | about 100 bytes, linked only when used |
| Effect on code without atomics | none |

### 2.4 `_Thread_local` and `threads.h`

- **One thread, so thread storage is static storage.** A `_Thread_local` object goes in `.data` or
  `.bss` like a `static` one, and the checker keeps the difference only where C sees it:
  - the §6.6p9 address-constant rule (§1.1 row 7);
  - the storage-class constraints;
  - `_Generic` and `sizeof` are unaffected.
- **An `__interrupt` handler** shares the one thread's objects, as a signal handler does.
- **`threads.h`** (L3) is standalone. It does not wait for posix4's pthreads (D8).
  - `thrd_create` answers **`thrd_error`** (posix4's F rule; §7.26.5.1p2 keeps `thrd_nomem` for
    memory).
  - `thrd_current` answers the one thread's id. `thrd_equal` compares ids.
  - `thrd_detach` and `thrd_join` of the current thread answer `thrd_error`.
  - `thrd_exit` runs the tss destructors (up to `TSS_DTOR_ITERATIONS`, 4) and then `exit(res)`.
    §7.26.5.5p2: the program ends once the last thread has.
  - `thrd_sleep` goes over `clock_nanosleep`. `thrd_yield` returns.
  - `mtx_*`: a mutex records its type and a lock count.
    - Locking a mutex the thread already holds is `thrd_error`, or a count step if it is
      `mtx_recursive`.
    - `mtx_trylock` answers `thrd_busy`.
    - `mtx_timedlock` on a held, non-recursive mutex sleeps until the time and then answers
      `thrd_timedout`.
  - `cnd_signal` and `cnd_broadcast` succeed.
  - `cnd_wait` answers `thrd_error`: no other thread could ever signal.
  - `cnd_timedwait` unlocks, sleeps until the time, relocks, and answers `thrd_timedout`.
  - `call_once` runs once through the flag.
  - `tss_*` is a static table (`TSS_DTOR_ITERATIONS` 4, 8 keys).
  - `thread_local` is `_Thread_local`.

## 3. `_Complex`

### 3.1 Layout

§6.2.5p13: the representation and alignment of an array of two of the real type, real part first.

| Type | Size by default | Size at `-mdouble=32` |
| --- | --- | --- |
| `float _Complex` | 8 | 8 |
| `double _Complex` | 16 | 8 |
| `long double _Complex` | 16 | 8 |

The real part comes first, little-endian, low word first, with alignment 1 (abi.md § Data types).

### 3.2 ABI

This follows abi.md § Calls, treating the value as the struct of its two parts:
- **An argument** is copied onto the stack, 8 or 16 bytes, the real part at the lower address. It
  travels the same way in a variadic call: no default promotion applies (§6.5.2.2p6 promotes only
  `float`). `va_arg(ap, double _Complex)` steps 16.
- **A return** is always through the hidden pointer, with the result space reserved before the
  arguments, as for `long long` and `double`. After the call the value sits on the top of the stack.
  This is the generator's home for every value wider than 4 bytes (cc.md § Code generation).
- `double _Complex` at `-mdouble=32` is 8 bytes and follows `float _Complex`'s rules.

### 3.3 Operations and helpers

- **Inline, as calls of the existing real helpers.** `+`, `-`, unary `-`, `==`/`!=` (two `__cmp*`),
  the conversions, `!`/`_Bool`, and real-by-complex `*` and `/` (two real operations, per
  §6.3.1.8p1).
- **Complex × complex and complex ÷ complex** call new runtime helpers with clang's and libgcc's
  names and Bitty8's convention: `__mulsc3`, `__muldc3`, `__divsc3`, `__divdc3`.
  - The four parts are pushed, a's then b's, each operand as its 8 or 16 bytes.
  - The result is written over a, and the caller removes b. This is abi.md's 64-bit helper rule,
    widened.
- **The helpers follow G.5.1p4**, without claiming Annex G (D5):
  - an infinite operand and a nonzero operand give an infinity;
  - a zero gives a zero;
  - a finite divided by an infinity gives a zero.

  They use G.5.1's EXAMPLE algorithms: multiplication with the NaN recovery, and division scaled by
  `logb`/`scalbn` so a finite quotient does not overflow or underflow needlessly, plus DR 426's
  reading.
- **D9: where the helpers live.** Recommend **C sources in `rt/`** (`rt/complex/*.c`), compiled by
  b8cc into `libb8rt.b8a` at `--make-sysroot`. G.5.1's examples are C, and the helpers call the
  soft-float helpers anyway. The alternative is hand-written assembly, about 4 times the work for no
  gain. They must not go in mica: a `-nostdlib` complex program would not link.
- **Constant folding**: `+ - *` and `/` on complex constants fold in sysl by the same algorithm as
  the helpers, bit for bit. A test compares every folded case with the run-time helper's answer. The
  folding is needed so static initializers like `1.0 + 2.0*I` work.
- **`#pragma STDC CX_LIMITED_RANGE`** (§7.3.4) stays dropped. Its default, OFF, is the full
  algorithm, and ON permits but does not require the simple formula.

### 3.4 `_Imaginary`

Recommend out (D4). Annex G is optional (G.1p1, footnote 375), and `complex.h` then defines no
`imaginary`/`_Imaginary_I`, so `I` is `_Complex_I` (§7.3.1p4–p5). `_Imaginary` keeps a refusal,
reworded: "'_Imaginary' types are not supported (Annex G is not claimed)".

### 3.5 Sizes

| Item | Cost |
| --- | --- |
| Each `*`/`/` helper | about 0.6–1.5 KB, linked only on use |
| An inline `+` | 2 helper calls plus moves |
| Effect on code without complex | none |

## 4. The library inventory (mica)

Abbreviations: **has** = exists, **chg** = an existing member changes, **new** = to write.

| Item | C11/C17 clause | mica | Part |
| --- | --- | --- | --- |
| `complex.h`: `complex`, `_Complex_I`, `I`, `CMPLX`, `CMPLXF`, `CMPLXL`, and 22 functions × 3 forms = **66** (`cacos casin catan ccos csin ctan cacosh casinh catanh ccosh csinh ctanh cexp clog cabs cpow csqrt carg cimag conj cproj creal`, each with `f` and `l`) | §7.3 | new | L5a–c |
| `tgmath.h`: **60** generic macros. 17 have complex forms: `acos asin atan acosh asinh atanh cos sin tan cosh sinh tanh exp log pow sqrt fabs`. 38 are real only: `atan2 cbrt ceil copysign erf erfc exp2 expm1 fdim floor fma fmax fmin fmod frexp hypot ilogb ldexp lgamma llrint llround log10 log1p log2 logb lrint lround nearbyint nextafter nexttoward remainder remquo rint round scalbn scalbln tgamma trunc`. 5 are complex only: `carg cimag conj cproj creal`. | §7.25 | new | L6 |
| `stdatomic.h`: 28 generic functions + `kill_dependency`, `ATOMIC_VAR_INIT`, `ATOMIC_FLAG_INIT`, 10 `_LOCK_FREE` macros, `memory_order` (6), `atomic_flag`, 37 `atomic_*` types | §7.17 | new | L4 |
| `stdalign.h`: `alignas alignof __alignas_is_defined __alignof_is_defined` | §7.15 | new | L1 |
| `stdnoreturn.h`: `noreturn` | §7.23 | new | L1 |
| `threads.h`: 25 functions, `thread_local`, `ONCE_FLAG_INIT`, `TSS_DTOR_ITERATIONS`, the enums, 7 types | §7.26 | new | L3 |
| `uchar.h`: `char16_t char32_t mbstate_t size_t`; `mbrtoc16 c16rtomb mbrtoc32 c32rtomb`, over mica's BMP UTF-8 (posix4 §uchar.h; a `char32_t` past U+FFFF is EILSEQ, as `wcrtomb` gives; a lone surrogate is EILSEQ; DR 488's pair is EILSEQ because mica's multibyte set is the BMP) | §7.28 | new | L2 |
| `stdlib.h`: `aligned_alloc` over `posix_memalign` (an alignment that is not a power of two answers NULL, per C17/DR 460's reading; any power of two is accepted, since `posix_memalign` already handles ≥ 2 and 1 is `malloc`), `at_quick_exit` (at least 32 entries, §7.22.4.3p2), `quick_exit` (runs them in reverse, then `_Exit`; flushes nothing) | §7.22.3.1, §7.22.4.3, §7.22.4.7 | new ×3 | L1 |
| `_Noreturn` on `exit`, `_Exit`, `abort`, `quick_exit`, `longjmp`, `thrd_exit`, and POSIX's `_exit` | §7.22.4, §7.13.2.1, §7.26.5.5 | chg (headers) | L1 (thrd_exit in L3) |
| `timespec_get`, `TIME_UTC`, `struct timespec` | §7.27.2.5 | **has** | — |
| `float.h`: `FLT_/DBL_/LDBL_` `DECIMAL_DIG`, `HAS_SUBNORM` (1), `TRUE_MIN`, from `__*_DECIMAL_DIG__`, `__*_HAS_DENORM__` and `__*_DENORM_MIN__`, which b8cc already predefines | §5.2.4.2.2p11 | new ×9 | L1 |
| `stddef.h`: `max_align_t`, a `long double`, alignment 1 | §7.19p2 | new | L1 |
| `assert.h`: `static_assert` → `_Static_assert` | §7.2p3 | new | L1 |
| `stdio.h`: the `x` mode of `fopen`/`freopen` ("wx", "wbx", "w+x", "w+bx", "wb+x": O_EXCL, failing on an existing file, §7.21.5.3p5). **Today `fopen.c` ignores the `x` and truncates.** | §7.21.5.3 | chg | L1 |
| `stdio.h`: **`gets` removed** (C11 Foreword p6; POSIX.1-2024 removed it too). Declared only under `__STDC_VERSION__ < 201112L`; the member stays for C99 programs. | §7.21.7 | chg | L1 |
| `fenv.h` (C99's, never done): 11 functions, `fenv_t`, `fexcept_t`, `FE_*`, `FE_DFL_ENV` | §7.6 | new | L7 (+R1 per D10) |
| `realloc(p, 0)` | DR 400 (C17 §7.22.3.5: implementation-defined) | has; docs say what it does | F |
| Annex K (`__STDC_WANT_LIB_EXT1__`, `*_s`) | Annex K | out (D6) | — |
| `wchar.h`, `string.h`, `math.h`, `time.h` (beyond `timespec_get`), `locale.h`, `signal.h` | — | no C11 additions | — |

**Counts.** 66 + 25 + 4 + 3 + 11 = **109 functions**, + **29 generic functions** (stdatomic with
`kill_dependency`) = **138** callable interfaces to write. Beside them: **60** tgmath macros, about
70 macros and types, and 5 existing members or headers that change (fopen, freopen, stdio.h's
`gets`, the `_Noreturn` declarations, float.h).

**complex.h accuracy (D11).** Recommend these contracts:
- **Exact:** `creal`, `cimag`, `conj`, `cproj`, `CMPLX`.
- **As their real kernels:** `carg` as `atan2`, `cabs` as `hypot`, so within 1 ulp.
- **Everything else:**
  - **within 4 ulps per part** wherever that part's magnitude is at least 2⁻²⁶ (binary64) or 2⁻¹²
    (binary32) of the result's modulus;
  - **normwise within 4 ulps of the modulus** everywhere else. Cancellation makes a tiny part's
    relative error unbounded for every library, so no stricter promise is honest.
- **Every special value of G.6** as the table gives it (signs of zero, infinities, NaNs, branch
  cuts), even without claiming G. These cases are exact and testable.
- The oracles are sysl programs in `tests/gen/` over the existing transcendental oracles, as for
  `math.h`.
- There is one tier: `-mmath=small` changes nothing in complex.h except through the real kernels it
  calls.

**tgmath.h** is `_Generic` alone, with no builtin.
- One argument dispatches on `_Generic((x), float: f, long double: l, float _Complex: cf,
  double _Complex: c, long double _Complex: cl, default: d)`. Integers fall to `default`, which is
  `double` (§7.25p3).
- Two or three arguments dispatch on `_Generic` of a sum of per-argument *type tokens*, e.g.
  `__TG(x) + __TG(y)`, where `__TG` maps each type to `0.0f`, `0.0`, `0.0L` or a complex zero and an
  integer to `0.0`. The controlling expression is not evaluated, so each argument is evaluated once.
- `-mdouble=32` is unaffected: `long double` is still its own type.

**fenv.h (D10).** There are two options.
- **(a) Minimal (posix4's plan).** `FE_TONEAREST` alone and no exception macros: §7.6p6 defines each
  `FE_` exception only if it is supported.
  - The exception functions succeed for an argument of 0.
  - `fesetround` refuses anything but `FE_TONEAREST`.
  - `FLT_ROUNDS` stays 1.
  - Cost: 11 small members.
- **(b) Full**, over Bitty8's soft float in `rt/` (part R1).
  - **Rounding modes.** A byte `__b8_fe_round` holds the mode. The rounding step of `sfcore.s` and
    `dfcore.s` reads it (nearest, toward zero, up, down), and so do the conversions `__fix*` and
    `__float*`.
  - **Exception flags.** A sticky byte `__b8_fe_flags` records each of the five exceptions:
    - FE_INEXACT on any rounding;
    - FE_OVERFLOW and FE_UNDERFLOW (tininess after rounding, defined once and documented);
    - FE_DIVBYZERO on finite ÷ 0;
    - FE_INVALID on 0/0, ∞−∞, 0×∞, out-of-range `__fix*`, and ordered comparisons of NaN (F.9.3).
  - The helpers grow by about 10–20% and slow by a few instructions.
  - **`FLT_ROUNDS`** becomes `__b8_flt_rounds()` (§5.2.4.2.2p8 makes it follow `fesetround`).
  - **The compiler honours `#pragma STDC FENV_ACCESS`** (§7.6.1). With ON, b8cc folds no floating
    operation outside required constant expressions. Recommend that its default be ON, since it
    folds little anyway. The floating fold tests then pin what still folds.
  - mica's `math.h` stays correct only under round-to-nearest. C17 does not require
    the transcendental functions to honour the rounding mode (Annex F, unclaimed, is where that
    would come from). libc.md says so.
  - The library must not leak spurious flags where C17 requires it not to: `nearbyint` raises no
    inexact, and the `fe*` functions themselves. Other functions document what they raise.
- **Recommend (b).** It is complete and it is ours, and size does not limit it.
  `__STDC_IEC_559__` stays undefined until an Annex F audit (D5).

**mica's language level.** The core stays plain C99 wherever it can. Only the new headers' sources
(`stdatomic.h`'s users, `threads.h`'s `thread_local`, `_Noreturn` declarations) need C11. The public
headers spell `_Noreturn` only under `__STDC_VERSION__ >= 201112L`, so a C99 toolchain still reads
them. README's "plain C99" becomes "C99 core, C17 headers".

## 5. The parts

Each part is one agent, about 150k tokens. Compiler parts are branches off Bitty8 `dev`, tested per
cc.md § Testing. Library parts are branches off mica `dev`, each with a **Bitty8 companion branch**
that updates `cc/…/libc_sources.sysl` (members, headers) and the `tests_mica.sysl` pins (program,
run and kind counts), and bumps the `libc/` submodule. Each part leaves `-std=c99` behaviour as it
was.

**C1 — modes, keywords, the small declarations** (Bitty8)
- What:
  - `-std=` (§1.1 row 17) and `Target.std`.
  - The seven C11 keywords.
  - `__STDC_VERSION__`.
  - The interim `__STDC_NO_ATOMICS__`, `__STDC_NO_COMPLEX__` and `__STDC_NO_THREADS__`.
  - `_Static_assert`.
  - `_Noreturn`, with its warnings and no code change.
  - `_Alignas` and `_Alignof` at fundamental alignment 1, with extended alignments refused by a
    diagnostic until C10.
  - Typedef redefinition.
  - DR 448, 466, 483 and 489 checks.
  - The §1.3 tests split by mode.
- Tests: §1.1 rows 1, 3–5, 9, 11 and 17's edges, and the driver's `-std` errors. The library byte
  pin is unchanged.

**C2 — anonymous structures and unions** (Bitty8). Row 8 and DRs 413, 492, 496, 499 and 502.
- Tests: layout, nested levels, duplicates, initializers (braced, elided, designated), `offsetof`,
  a flexible array member, and runs at both widths.

**C3 — Unicode literals and identifiers** (Bitty8). Rows 10 and 13, `char16`/`char32` target
fields, `__CHAR16_TYPE__`/`__CHAR32_TYPE__`, and `__STDC_UTF_16__`/`__STDC_UTF_32__`.
- Tests:
  - every prefix, including surrogates;
  - concatenation, including refused mixes;
  - `#if`;
  - `-std=c99` lexing;
  - C11 versus C99 identifier ranges at range ends;
  - array initialization from each prefix.

**C4 — `_Generic`** (Bitty8). Row 2 and DRs 423 and 481. `tests_types`' clang-confirmed types are run
as b8cc programs.

**C5 — `_Thread_local` and the hosted claim's compiler side** (Bitty8). Row 7 (§6.6p9), and row 16's
compiler and crt0 work: `argc`/`argv`, `-ffreestanding`, and `main`'s specifier constraint behind
`Target.hosted`. The macro value is set per D3 in F.
- Tests: storage-class combinations, address constants, a block-scope `static _Thread_local`, and
  `main(argc, argv)` printing `0` and `(nil)`.

**C6 — `_Complex` I** (Bitty8). Row 14 apart from complex-by-complex `*` and `/`.
- Types, layout and ABI (§3.1–3.2).
- Conversions, `+ - == != !`, casts, `va_arg`, calls, returns, and static initializers.
- `__builtin_complex` (row 15).
- Folding of `+ -`.
- `-mdouble=32`.
- DRs 435 and 447.
- Run tests are captured from host clang (`-std=c17`), printing the parts with `%a`.

**C7 — `_Complex` II** (Bitty8).
- `__mulsc3`, `__muldc3`, `__divsc3` and `__divdc3` (D9: `rt/` C sources and the sysroot building
  them).
- G.5.1p4's properties and DR 426.
- Real-by-complex domain rules, compound assignment, and folding of `* /` bit-equal to the helpers.
- Tests: G.5.1's infinities and NaNs, overflow-avoiding division, signed zeros, a folded-versus-run
  table, and runtime.md's helper section.

**C8 — `_Atomic` I** (Bitty8). Row 6 as types, and code generation per §2.2.
- Single-instruction 1- and 2-byte access, the `PUSH F/DI/POP F` bracket, `POP F` and flags in the
  generator and the peephole pass, and barriers.
- DR 434 and 495.
- Tests: every operator on every width (including `-mint32`'s 4-byte `int`), floating `op=`,
  structs, `if (x += 1)`, and a pinned assembly sequence.
- An IRQ test: an emulator program whose `__interrupt` handler increments an atomic `long` while
  `main` does too. The total must be exact. This needs b8emu's IRQ injection; if b8emu has none, it
  is a stop-and-report.

**C9 — `_Atomic` II** (Bitty8). The `__b8_atomic_*` builtins (§2.2), the libb8rt struct helpers
(DR 431), fences, and DR 486 pointer steps. abi.md gains a section "Atomic operations".

**C10 — extended alignment** (Bitty8; only if D1 = honour). The work:
- the assembler's `.align n` and `.balign`;
- object-format section alignment, which the linker honours when it places sections;
- static objects aligned;
- struct members padded before an `_Alignas` member, with the record's size rounded to its
  alignment;
- automatic objects aligned by a Y frame, as VLAs are (abi.md § Stack and frames);
- `_Alignof` reporting it.

It may need two agents: toolchain, then compiler. `target_problem`'s "any alignment but 1" applies
to *types'* alignment and stays.

**R1 — the floating environment in the runtime** (Bitty8; only if D10 = full). Rounding modes and
flags in `rt/` sf/df (§4 fenv (b)), `FENV_ACCESS`, and `FLT_ROUNDS`'s helper.
- Tests: every operation × 4 modes on ties and halfway cases, each flag's trigger and non-trigger,
  and conversions. The expected values are worked from IEEE 754 by a sysl oracle.

**L1 — the small C11 library** (mica + Bitty8 companion): `stdalign.h`, `stdnoreturn.h`,
`static_assert`, `max_align_t`, float.h's nine, `_Noreturn` declarations, `gets` hidden from C11,
`fopen`/`freopen` `x`, `aligned_alloc`, `quick_exit` and `at_quick_exit`.
- Tests: each mode string, including `x` on an existing file; `quick_exit` ordering and its
  not-flushing; 33 registrations; `aligned_alloc` at 1, 2, 64 and 3; and `gets` absent at C17 but
  present at `-std=c99`.

**L2 — `uchar.h`** (after C3). 4 functions.
- Tests: the BMP, surrogates, EILSEQ, partial sequences, and the `(size_t)-3` path that never fires.

**L3 — `threads.h`** (after C5). 25 functions and `thread_local` (§2.4). Removes
`__STDC_NO_THREADS__`. posix4's P8b drops threads.h.

**L4 — `stdatomic.h`** (after C9). Removes `__STDC_NO_ATOMICS__`.
- Tests: every generic function on every type, `atomic_flag`, the lock-free macros in `#if`, and
  `kill_dependency`.

**L5a — `complex.h` I** (after C7). The header, `CMPLX*`, `creal cimag conj cproj carg cabs`, and
`cexp clog cpow csqrt` (× f, l), with the sysl complex oracle.

**L5b — `complex.h` II.** `ccos csin ctan ccosh csinh ctanh` (× f, l).

**L5c — `complex.h` III.** `cacos casin catan cacosh casinh catanh` (× f, l). Removes
`__STDC_NO_COMPLEX__`.

Each `complex.h` part tests:
- the D11 bound over oracle vectors;
- every G.6 special-value line;
- branch cuts with both signed zeros;
- `-mdouble=32` (`.double32.out`).

**L6 — `tgmath.h`** (after C4 and L5c). 60 macros.
- Tests: each macro with every argument type, mixed two- and three-argument promotion (`int` +
  `float` → `double`), complex selection, and single evaluation of each argument.

**L7 — `fenv.h`** (after R1 if D10 = full; any time if minimal). 11 functions. posix4's P15 drops
fenv.h.
- Tests: each function, and `feholdexcept`/`feupdateenv` round trips. Under (b), flags raised by
  real arithmetic and modes changing `printf("%.20g")` of `1.0/3.0`.

**F — final** (Bitty8 + mica).
- `__STDC_HOSTED__` set per D3.
- Docs:
  - cc.md: the accepted language, the refused table (`_Imaginary`), the target's new fields, and
    `-std`;
  - abi.md: complex, atomics, alignment;
  - runtime.md: the new helpers;
  - libc.md: headers, sizes, the "no `fenv.h`" lines;
  - mica README: C17, headers, layout, original work.
- The posix4 plan's §6.1 X list struck out.
- The can-fail mutation pass over every part's tests.
- The full gate at both widths ± peephole, portable and math-small, and `-mdouble=32`.
- The sizes table.
- READY.

**Order.**
- C1 comes first.
- After C1, these are independent: C2, C3, C4, C5, C6, C8, C10, R1 and L1.
- C6 → C7 → L5a → L5b → L5c → L6 (L6 also needs C4).
- C8 → C9 → L4.
- C3 → L2.
- C5 → L3.
- R1 → L7.
- F is last.

C2–C8 all touch `parse_decl`/`check*`. They are merged one train at a time, so conflicts are the
director's small edits. **19 parts**, or **17** without C10 and R1.

## 6. Decisions for the user

- **D1 — extended alignment (`_Alignas(n)`, n > 1).** Either honour it (C10: assembler, linker and
  frames) or refuse it with a diagnostic, which C17 allows (§6.2.8p3, §6.7.5p3). **Recommend honour.**
  Portable code writes `_Alignas(16)`, and refusing it breaks that code.
- **D2 — `-std`.** **Recommend keeping `-std=c99`**, which keeps the existing C99-captured tests
  meaningful, with **`-std=c17` the default** and `c11` accepted.
- **D3 — `__STDC_HOSTED__`.** **Recommend 1 for a sysroot link** (crt0 passes `argc` 0 and
  `argv {NULL}`), with `-ffreestanding` giving 0. Once these parts land, mica supplies everything
  §4p6 requires of a hosted implementation.
- **D4 — `_Imaginary`.** **Recommend out**, since Annex G is optional.
- **D5 — Annexes F and G.** **Recommend claiming neither macro** (`__STDC_IEC_559__`,
  `__STDC_IEC_559_COMPLEX__`), while still giving the complex `*`/`/` helpers and complex.h G's
  special values. An Annex F audit can come later.
- **D6 — Annex K (bounds-checking) and Annex L (analyzability).** **Recommend out.** Both are
  optional.
- **D7 — `ATOMIC_*_LOCK_FREE` for types wider than 2 bytes.** **Recommend 2 (always).** Interrupt
  masking is not a lock. The caveat is that an NMI handler sees only 1- and 2-byte plain accesses
  whole. The alternative is 1.
- **D8 — `threads.h` standalone or over posix4's pthreads.** **Recommend standalone, now**, as §2.4.
  posix4's pthread may later share its objects.
- **D9 — where the complex helpers live.** **Recommend C in `rt/`**, compiled into libb8rt.
- **D10 — `fenv.h` minimal or full.** **Recommend full** (R1 + L7).
- **D11 — complex.h accuracy.** **Recommend 4 ulps per part where the part is not cancellation-small,
  4 ulps normwise otherwise, and G.6's special values exact.**

## 7. C23 (ISO/IEC 9899:2024), for reference only — not designed, not scheduled

**Language:**
- `bool`/`true`/`false`, `static_assert`, `alignas`, `alignof`, `thread_local` as keywords;
  `static_assert` with one argument;
- `nullptr`/`nullptr_t`, `constexpr` objects, `typeof`/`typeof_unqual`, `auto` inference;
- `[[attributes]]`: `deprecated`, `fallthrough`, `maybe_unused`, `nodiscard`, `noreturn`,
  `unsequenced`, `reproducible`;
- `_BitInt(N)`, enums with a fixed underlying type;
- `0b` literals, `'` digit separators, `u8'x'` and `char8_t`;
- `{}` empty initializers; labels before declarations and at a block's end; unnamed parameters in
  definitions;
- `()` meaning `(void)`, old-style definitions removed, two's complement required, trigraphs removed;
- compound literals with storage classes;
- `#elifdef`/`#elifndef`, `#embed`, `#warning` (which b8cc refuses today), `__has_include`,
  `__has_c_attribute`, `__VA_OPT__`;
- optional decimal floating `_Decimal32/64/128`;
- `__STDC_VERSION__` 202311L.

**Library:**
- `stdbit.h`, `stdckdint.h`;
- `memset_explicit`, `memalignment`, `free_sized`, `free_aligned_sized`, `unreachable()`;
- `strdup`/`strndup`/`memccpy`, `gmtime_r`/`localtime_r`/`timegm` (mica has these from POSIX);
- IEEE 754-2019 math (`fmaximum*`, `roundeven`, `nextup`/`nextdown`, `rootn`, `compoundn`, `pown`,
  `pi` functions, …);
- `printf` `%b` and `%wN`/`%wfN`;
- `realloc(p, 0)` undefined.
