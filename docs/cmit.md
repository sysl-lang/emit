# cmit — lowering C to EMIT IR

cmit is EMIT's C front end, and it aims for **C17** (user, 2026-12-10). Its preprocessor, parser
and checker came from Bitty8's `cc` and read C99 today. [`c17.md`](c17.md) inventories what C11 and
C17 add, designs each addition for EMIT, and orders the work. This page describes the part cmit
does not have yet: **lowering** a checked translation unit to an EMIT IR module ([`ir.md`](ir.md)).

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
| `--emit-ir` | each C input's EMIT IR |
| `-o <file>` | the output's name; `-S`, `-E` and `--emit-ir` print to standard output without it |
| `-I <dir>` | search `<dir>` for `#include`, in order, before cmit's own headers |
| `-D <name>[=<value>]`, `-U <name>` | define (to 1 when no value is given) or undefine, in order |
| `-L <dir>`, `-l <name>` | passed to the linker in place |
| `--target <name>` | `aarch64-darwin`, the one target (`--version` lists them) |
| `--no-verify` | skip the checks EMIT runs on its own work after each stage (D194, D195); the same bytes for a program that passes them |
| `--version`, `--help` | print and exit 0 |

An operand may be joined to its flag (`-oout`, `-DN=1`, `-Iinc`). Two of `-c`, `-S`, `-E`,
`--emit-ir` together, `-o` twice, `-o` with several inputs and a per-input product, a link input with
a product that links nothing, an unknown option, a missing operand, a missing file, a directory and an
input that is not `.c`, `.o` or `.a` are each refused as `cmit: error: <why>` (D189). A compile
diagnostic is one line, `file:line:col: error: message`. The exit status is 0, 1 for a refusal or a
compile error, or the linker's own status, its messages passed through. A checker's refusal is
`file: error: internal error (a bug in EMIT, not in the program): the <checker> refuses <stage's
code>:` followed by its lines, and exits 1 like a compile error (D194).

### Headers

`#include <stdio.h>` reads **cmit's own headers**, compiled into the binary and found under the
directory `<cmit>` after every `-I` (D187): `stddef.h`, `stdbool.h`, `stdint.h`, `limits.h`, `stdio.h`
(with the `v…printf` family), `stdlib.h`, `string.h` and `stdarg.h` (Darwin's `va_list`, a `char *`,
and the four macros over cmit's `__builtin_va_*`, D220), written for libSystem on arm64; the tests link
every function they declare.
The SDK's own headers are not read: they need clang's extensions (`__attribute__`, `__asm` labels,
nullability, `__has_include`) and its predefined architecture macros. Not there yet: `math.h`, `float.h` and the `double`
functions of `stdlib.h` (floating point is not lowered), and `ctype.h`, `errno.h`, `assert.h`,
`time.h`, `signal.h`, `setjmp.h`, `locale.h`, `wchar.h`, `iso646.h`.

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
| a bit-field | an integer of its own width (`unsigned v : 13` is an `i13`), read from just the bytes holding it — a load of `i(8n)` at its first byte, a shift, a `trunc.wrap` — and promoted; a store loads those bytes, **freezes** them, masks in the new bits and stores them, so a fresh struct's other fields do not turn the stored one to poison (`ir.md § Poison and freeze`). Its layout names each byte a bit-field holds as an `i8` (D105) |

## Storage of locals

Every local variable gets a stack slot, and every use of it is a `load` or `store`, exactly as the
C abstract machine describes it. EMIT's `mem2reg` turns the slots whose address does not escape into
SSA values. Lowering stays simple, and the IR it produces is checked by the interpreter against the
C semantics directly. A variable-length array is an `alloca` (§ Variable-length arrays).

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
which is exactly C's result. `__builtin_add_overflow`, `sub` and `mul` compute in the narrowest
integer holding every value of their three types, as clang does — signed if any is, one bit wider
for an unsigned type beside a signed one — so `long long` and `unsigned long long` meet in `i65`:
`add.flag.s`, the result wrapped to `*r`'s type, and the answer true when either the flag or the
wrapping lost something (D106).

Floating point is `rne ignore` by default (C's `FENV_ACCESS OFF`); `#pragma STDC FENV_ACCESS ON`
switches the operations in its scope to `dyn observe`. `FP_CONTRACT ON` (the default, as clang's)
adds `contract` to the operations of one expression.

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
| `goto`, labels | the function's statements are lowered as **plain blocks throughout**, each label a block of its name; its expressions keep their `if` regions (`?:`, `&&`), which no jump enters or leaves |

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
graph is reducible. Every other function keeps its regions. A `case` label inside a statement nested
in its `switch` (Duff's device) would jump into that statement's region, so a structured function
refuses it as not yet lowered; a function of plain blocks takes it. Code after a terminator that
nothing reaches is not lowered, unless a label inside it can reach it (D109).

A function whose end is reached returns: nothing from a `void` function or through `sret`, 0 from
`main` (§5.1.2.2.3), and poison from any other, since using that value is undefined (§6.9.1p12).

## Functions, calls, globals

- A function's signature comes from its prototype; `...` makes it variadic; `va_start`, `va_arg`,
  `va_copy` and `va_end` become the IR's `va.*` operations on the address of the `va_list` object
  (D220). `va_arg(ap, T)` reads T's default argument promotion — what the caller passed — and
  converts it to T, so a promotable T (undefined by C, and warned of) reads its promotion's low bits.
- A struct parameter is `byval L`; a struct result is `sret L`. EMIT decides how it travels. The
  caller passes a `byval` argument as the address of a copy it made in a slot, so the callee may
  change its parameter; it passes a slot for an `sret` result, and `return` copies into the
  destination. A struct assignment is a `copy.overlap`, since `*p = *q` may have `p == q` (D110).
- An integer parameter or result narrower than `int` carries `sext` or `zext` from its C type
  (`_Bool` is an `i1 zext`), so EMIT can follow the platform's widening rule (`aarch64.md § The
  calling convention`).
- A call through an unprototyped declaration builds its signature at the call from the promoted
  argument types (C99 § 6.5.2.2).
- `static` storage becomes `global`, with `internal` linkage unless `extern`-visible; `_Thread_local`
  is `thread_local`; tentative definitions are `common` only under `-fcommon`.
- Static initialisers are IR constants: integers, floats, string bytes, `null`, and address-plus-offset
  (`&arr[3]`, `&s.f`). An aggregate's are its layout's pieces, the bits of the bit-fields sharing
  bytes gathered into one run of bytes; a later initializer replaces one it overlaps (§6.7.8p19).
  A local aggregate's bytes are zeroed by `fill` and each initialized scalar stored.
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
pieces, and its address is an address constant. A designator naming a member found only through an
anonymous struct or union designates that anonymous member and goes on inside it; the items after
it fill the rest of that member and then what follows it.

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
- **A size that is not greater than zero** is undefined in C. Under `-fcheck` it traps where the
  size is written, and an index into the array is checked against the evaluated count (D48).
  Without `-fcheck` a size of zero is an array of no bytes and a negative one wraps to a count no
  stack holds (D322).

The spec once said one `stack.save`/`stack.restore` pair around the declaring block (D65). A mark
for each array replaces it, because a `goto` back to a label between two arrays of one block ends
the second's life and not the first's (D320).

## Not lowered yet

Each of these is refused at its place with `cmit cannot lower <what> yet` (D112): floating point,
wide string literals, a struct passed to a variadic
function, a struct or union read by `va_arg` (both wait on a call's variadic arguments carrying
`byval`, `ir.md § Calls`), an integer converted to a pointer in a static initializer, and a `case`
label inside a nested statement of a structured
function. `_Atomic`, `_Thread_local` and `_Complex` are refused by the parser before lowering.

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
