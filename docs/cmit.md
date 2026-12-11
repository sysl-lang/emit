# cmit — lowering C to EMIT IR

cmit is EMIT's C front end, and it aims for **C17** (user, 2026-12-10). Its preprocessor, parser
and checker came from Bitty8's `cc` and read C99 today. [`c17.md`](c17.md) inventories what C11 and
C17 add, designs each addition for EMIT, and orders the work. This page describes the part cmit
does not have yet: **lowering** a checked translation unit to an EMIT IR module ([`ir.md`](ir.md)).

**Decided (Claude, 2026-12-10, D46):** the lowering described on this page, with the bit-field rule
below (D13); the reasons are in the decision log, [`decisions.md`](decisions.md).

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
| a bit-field | its storage unit's integer type, with shifts and masks around each access; a store loads the unit, **freezes** it, masks in the new bits and stores it, so a fresh struct's other fields do not turn the stored one to poison (`ir.md § Poison and freeze`) |

## Storage of locals

Every local variable gets a stack slot, and every use of it is a `load` or `store`, exactly as the
C abstract machine describes it. EMIT's `mem2reg` turns the slots whose address does not escape into
SSA values. Lowering stays simple, and the IR it produces is checked by the interpreter against the
C semantics directly. A variable-length array is an `alloca`.

## Arithmetic, and what C's undefined behaviour becomes

C's undefined behaviour maps onto the IR's **poison**, so EMIT may optimise exactly as C allows and
the interpreter still reports the program that relied on it.

| C | default lowering | under `-fcheck` |
|---|---|---|
| signed `+ - *`, unary `-` | `add.poison.s` … | `add.trap.s` … |
| unsigned `+ - *` | `add.wrap` … | the same — unsigned arithmetic is defined |
| `/` `%` | `div.s.poison`, `rem.u.poison` … | `div.s.trap` … |
| `<<` `>>` | `shl.poison`, `shr.s.poison`/`shr.u.poison` (an amount ≥ the width is poison) | an amount check that traps |
| signed `<<` overflow | the bits are lost (C's UB is defined to wrap here) | a check that traps |
| `-fwrapv` | signed ops use `wrap` | — |

**`-fcheck`** makes every arithmetic undefined behaviour trap at its source location: an
UBSan-style mode that costs a compare and branch per operation, not a runtime library.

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
| `goto`, labels | the function is lowered as **plain blocks throughout**: no regions at all |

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

## Functions, calls, globals

- A function's signature comes from its prototype; `...` makes it variadic; `va_start`, `va_arg`,
  `va_copy` and `va_end` become the IR's `va.*` operations.
- A struct parameter is `byval L`; a struct result is `sret L`. EMIT decides how it travels.
- A narrow integer parameter carries `sext` or `zext` from its C type, so EMIT can follow the
  platform's widening rule (`aarch64.md § The calling convention`).
- A call through an unprototyped declaration builds its signature at the call from the promoted
  argument types (C99 § 6.5.2.2).
- `static` storage becomes `global`, with `internal` linkage unless `extern`-visible; `_Thread_local`
  is `thread_local`; tentative definitions are `common` only under `-fcommon`.
- Static initialisers are IR constants: integers, floats, string bytes, `null`, and address-plus-offset
  (`&arr[3]`, `&s.f`).
- String literals are `constant` globals with `internal` linkage, one per distinct literal.
- Every operation carries the location of the expression or statement it came from.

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
