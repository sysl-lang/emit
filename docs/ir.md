# EMIT IR — specification

This page defines EMIT's intermediate representation: what a module holds, what every value and
operation means, and how the IR is written as text. The reference interpreter implements this page;
where they disagree, one of them has a bug. MIR, the target-level form, has its own page.

The reasons behind the choices are in [`design.md`](design.md). Every section ends with what is
**decided**: by the user, or by Claude under the user's delegation of 2026-12-10, cited as `D<n>`
from the decision log, [`decisions.md`](decisions.md), which gives each one's alternatives, reasons
and trigger for revisiting.

## Overview

A **module** holds types, constants, globals and functions. A **function** body is a list of
**blocks**; a block has **parameters** and a list of **operations** ending in a **terminator**. An
operation takes values and produces zero or more values. Some operations hold **regions** — nested
lists of blocks — which give structured control flow (`if`, `loop`, `block`).

The IR is in SSA form: every value is defined exactly once, and every use is dominated by its
definition. Values flow between blocks as block arguments, not through `phi`.

```
emit 1

func @sum(%p: ptr, %n: i64) -> i64 {
    %r = loop (%i = i64 0, %acc = i64 0) -> i64 {
        %done = cmp.uge %i, %n
        if %done { break %acc }
        %off = mul.wrap %i, i64 8
        %q = ptr.add.inbounds %p, %off
        %x = load i64, %q, align 8
        %acc2 = add.trap.s %acc, %x
        %i2 = add.wrap %i, i64 1
        continue %i2, %acc2
    }
    ret %r
}
```

## Types

| type | meaning |
|---|---|
| `i1` … `iN` | an integer of N bits, 1 ≤ N ≤ 2²³ − 1. It has no sign: signedness belongs to the operations that read it |
| `f16` `bf16` `f32` `f64` `f128` | IEEE 754 binary floating point (`bf16`: bfloat16) |
| `ptr`, `ptr(a)` | a pointer in address space `a` (default 0); its width comes from the target's data layout |
| `<n x T>` | a fixed-length vector of `n` integers, floats or pointers |

These are the **value types**: the only things an SSA value can be.

Aggregates are not values. A struct or array exists only in memory, described by a **layout**:

```
layout %pair = struct { i32 @0, f64 @8 } size 16 align 8
layout %buf  = array 16 x i8 size 16 align 1
layout %hdr  = struct { i8 @0, i32 @1 } size 5 align 1
layout %u    = struct { i32 @0, i8 @0 } size 4 align 4
layout %rows = array 2 x %pair size 32 align 8
```

A layout states every field's type and offset, and its own size and alignment: the front end, which
knows its language's rules, computes them, and EMIT only checks them (each field inside the size, the
size a multiple of the alignment, the alignment a power of two). A packed struct is one whose offsets
are packed; a union is fields that overlap; a field may be another layout, defined before it. Every
layout is named. Layouts are what signatures use to pass a struct by value (see Calls), what a global
of aggregate type is (see Functions, globals and attributes), and what `layout.offset`, `layout.size`
and `layout.align` fold to constants.

**Decided (Claude, 2026-12-10, D102):** explicit layouts only; an earlier draft had EMIT compute
offsets from the target's C rules, which put a second copy of the front end's rules in EMIT, one that
could disagree with the front end's `sizeof`.

The **store size** of a value type — the bytes a `load` or `store` of it touches — is ⌈N/8⌉ for `iN`
(an `i13` is 2 bytes, an `i65` 9), the format's size for a float, the pointer width for `ptr`, and the
elements' for a vector.

Types and layouts are interned in the module: two equal types have one `TypeId`.

**Decided:** any-width integers, with signedness on the operation. **Decided (Claude, 2026-12-10,
D9):** the float set; vectors of fixed length; aggregates only as memory layouts, never as SSA values
(LLVM's first-class aggregates — `insertvalue`, struct-typed loads — are a long-standing source of
poor code and special cases). **Decided (Claude, 2026-12-10, D10):** `f80` joins the float set when
an x86 target arrives, as the x87 extended format; PowerPC's double-double never does. **Decided
(Claude, 2026-12-10, D11):** scalable vectors, when an SVE or RVV target arrives, are a type kind of
their own with no static size, taking an explicit active length beside the mask. **Decided (Claude,
2026-12-10, D16):** a vector of `i1` is the mask; there is no mask type (Vectors).

## Values

A value is one of:

- a **block parameter**,
- a **result** of an operation,
- a **constant**: an integer, float or vector literal, `null`, `poison T`, the address of a global
  (`@name`) or of a function's label (`label(@f, 2)`, § Labels as values), or a constant expression over
  those (`ptr.add(@table, i64 16)`, parenthesised so it reads as one operand).

A constant expression is a **relocation form**, something an object file can express, and nothing
else: `ptr.add(@g, k)` with a constant integer `k`, anywhere a constant may be; and, in a global's
initialiser only, an address difference `ptr.diff(@a, @b)`, optionally `+ k`, stored as an integer
of a width the target can relocate (C's `&a - &b` in static data, a relative jump table), or the
distance between two labels of one function, `i32 label.diff(@f, 1, 0)`, which needs no relocation.
Arithmetic, comparisons, casts and divisions are never constant expressions: a front end folds them
or computes them in code.

In the text, values are `%name`; a constant may be written inline wherever a value is expected, with
its type: `i64 1`, `f64 0.5`, `poison i32`, `ptr null`. Constants are interned in the module, so an
inline constant is a reference, not a new definition.

**Decided (Claude, 2026-12-10, D12):** this list, and constant expressions as relocation forms only.

## Poison and freeze

There is one deferred-error value, **poison**. There is no `undef`.

- An operation whose result "is poison" under its own rules (an overflow marked `poison`, an
  out-of-bounds `ptr.add.inbounds`, a too-large shift marked `poison`) produces poison.
- Every pure operation with a poison operand produces poison, except `select` (poison only if the
  chosen operand, or the condition, is poison) and `freeze`.
- **`freeze %x`** returns `%x` if it is not poison, and otherwise *some fixed value of its type*, a
  pointer so chosen having no provenance, so that no byte may be accessed through it.
  Each execution of a `freeze` picks one value and every use of that result sees the same one. Two
  `freeze`s of the same value may be merged into one (choosing the same value is an allowed outcome);
  one may never be duplicated into two.
- Poison in memory is tracked **per byte**: a store of poison writes poison bytes; a load of a byte
  that is poison yields poison in the bits that byte supplies (for integers, the whole value is
  poison; for vectors, the lanes that byte belongs to). Memory nobody has written — a fresh slot,
  `alloca` or allocation — holds poison bytes too, and the two are told apart: a byte **nobody wrote**,
  and one **poison was stored in**. Only `load.indet` and `copy` treat them differently.
- So a `copy` is not equivalent to integer loads and stores: an `i64` load of a struct with padding
  would make its defined bytes poison too, and a pointer copied through an integer loses its
  provenance. `copy` stays an operation until selection, where MIR (which has neither poison nor
  provenance) expands a small one into register moves.
- **`load.indet`** reads memory that was only partly written: each byte nobody wrote gives some value,
  chosen each time the load runs, and every other byte gives itself (§ Memory). A `freeze` of a plain
  load cannot do this, since by then one poison byte has spoilt the bytes beside it. So a
  front end updating a bit-field reads the storage unit with a `load.indet` before masking in the new
  bits, and the neighbouring fields keep their values.
- Using poison where a decision is made is **undefined behaviour** (below): a branch condition, a
  `switch` selector, an `if` condition, a load or store address, a call target, a `copy`'s or
  `fill`'s pointers and length (even a length of zero), an `alloca`'s size, a `stack.restore`'s
  mark, a `fenv.set.round`'s or `fenv.set.flags`'s operand, a host function's argument, and a byte a
  host function decides on (`strlen`, `memcmp`). A
  value stored, or a `fill`'s byte, is not a decision: it writes poison bytes. A poison operand of
  an operation in a `trap` mode, a division's divisor among them, is undefined behaviour too, as an
  item of its own (8, below).

The interpreter tracks poison exactly, per bit-group as the rules above say, and reports undefined
behaviour at the operation that commits it. Its `freeze` picks zero by default and a random value
under `--freeze=random`, so a program that depends on the choice is caught.

**Decided (Claude, 2026-12-10, D13):** all of it, with poison per byte in memory, uninitialised
memory as poison, and `copy` kept whole until selection.

## Undefined behaviour

The IR's undefined behaviour is this list and nothing else. The interpreter detects every item: 1 to 6
and 8, and the parts of item 7 that exist (`assume`, `copy` overlap, the runtime divisions, `noalias`,
`effects` but for a call that never returns, which no finite run shows).
It finds a data race (item 4) between any two accesses a run makes, whatever schedule made them; one that
only a weak-memory outcome leads to it does not reach (`interpreter.md` § Threads). The parameter promises
`nonnull` and `readonly` are reserved (§ Reserved promises and attributes), so nothing yet checks them.

1. An access — a load, a store, a `copy`, a `fill`, or a host function's read or write — through a
   pointer whose provenance does not cover every byte accessed, or whose allocation is dead; a write
   to a `constant` global; freeing anything but the start of a live allocation that an allocation
   function made (a double free, a slot, an interior pointer); and a `stack.restore` of anything but
   a mark this activation took and no outer restore has freed past.
2. A load or store whose address is not a multiple of the alignment the operation states.
3. Poison where a decision is made (the list in the previous section).
4. A data race: two accesses to the same byte from different threads, at least one a write, not
   ordered by happens-before (the C11 model), unless both are atomic and of exactly the same bytes.
   Freeing memory is a write to all of it (D2256).
5. Reaching `unreachable`.
6. A call whose signature does not match the callee's definition, or a `br.label` to an address that is
   not one of its function's labels (D2455).
7. Breaking a promise the IR states: an `assume` whose condition is false, a `copy` (or `memcpy`) whose
   source and destination overlap, a runtime division (`__divti3` and its kin) given a zero divisor
   or the signed MIN / −1 (D95), a **write** to a byte whose last write is on the other side of a
   `noalias` parameter in force (§ The noalias promise; a *read* of such a byte is poison, not undefined), a
   call doing what its function's `effects` do not say (§ Effects, D2626).
8. A poison operand of an operation in a `trap` mode: `add`, `sub`, `mul`, `neg` and `abs` in
   `trap.s`, `trap.u` or `trap.su`, `div.*.trap` and `rem.*.trap` (either operand), and `ftoi.*.trap`.
   Compiled code checks whatever bits the register holds, so it may trap or not, and the IR can
   promise neither a trap nor a poison result (§ Integer arithmetic).

The parameter promises `nonnull`, `deref`, `readonly` and `nocapture` are not items of this
list yet: each joins it, with its interpreter check, when it enters the IR (§ Reserved promises and
attributes, D970). Alias classes are not an item and promise nothing.

Everything else is defined: either it produces a value (possibly poison) or it **traps**. A trap
ends the program abnormally and is observable; an optimisation may neither remove one nor introduce
one.

Two things are, by that rule, **not** undefined:

- **A loop that never ends is defined.** There is no forward-progress assumption: an optimiser may
  not delete a loop because it has no effects unless it proves the loop terminates. A front end
  whose language assumes progress says so with `assume` or `unreachable`.
- **Running out of stack** ends the program abnormally, but it is not a trap that optimisations must
  preserve: a pass may change how much stack a program uses (inlining, spilling). In the interpreter
  it is a recursion limit, so the run is inconclusive (`interpreter.md`).

**Decided (Claude, 2026-12-10, D14):** the list, the rule that it is exhaustive, and the two
exclusions above. **Decided (director, 2026-12-10, D87):** item 8, which extends the list; the list
stays exhaustive. **Decided (Claude, 2026-12-10, D92):** item 1 names the other ways memory is
misused — a write to a `constant` global, a bad free, a bad `stack.restore` — and item 7 names an
overlapping `copy`. Each is something compiled code cannot be made to catch: a constant global may
sit in writable memory once merged or placed by a linker, `free` and `mov sp` trust their operand,
and `memcpy` copies in whatever order its implementation likes. Before, the list was silent on all
four, which by its own rule made them defined.

## Operations

Every operation has an opcode, its operands, its results, its **effects**, and a source location.
Its name carries every choice that affects its meaning; nothing about an operation's semantics is
implied by context.

Every opcode has one **descriptor**, written in sysl and folded at compile time. It gives the
opcode's effect set, whether it is commutative, whether it is a terminator, whether it names target
blocks, the kind of regions it owns and how many, whether those regions are isolated from values
defined outside them, and its typing rule. Passes, the verifier and the rule engine ask the
descriptor; none of them switches on opcodes to learn a property (`design.md § What EMIT takes from
MLIR`). The set of opcodes is closed: it grows only through this specification.

A descriptor belongs to an operation, not to a bare opcode name, because the modes in the name
change its properties: `add.trap.s` has `traps` and `add.wrap` has none, `flag` modes give a second
result, and `observe` and `volatile` add effects. It is computed from the whole operation and folds
wherever the operation is a constant. A call's effects come from its callee, as below; the
descriptor gives a call every effect, which is right when the callee is unknown.

- **Commutative** means the first two operands may be swapped without changing any result or
  effect. The commutative operations are `add` and `mul` in every overflow mode (the overflow
  condition and the flag are symmetric in the operands, so a trap, a poison or a flag happens on
  the same inputs either way round); `and`, `or`, `xor`; the four integer `min`/`max`; `cmp.eq` and
  `cmp.ne` (on pointers too, which compare addresses only); `fadd`, `fmul`, `fmin`, `fmax`,
  `fminnum` and `fmaxnum`, in either exception mode; `fma`, whose first two operands are its
  factors; and `fcmp` with a symmetric predicate (`oeq`, `one`, `ord`, `ueq`, `une`, `uno`). The
  other comparisons are not commutative: swapping their operands gives the *mirrored* predicate
  (`slt` becomes `sgt`), which is a different operation and a rewrite rule of its own. `sub`, the
  divisions, the shifts, the rotates and `select` are not commutative. The float operations are
  commutative because the payload of a NaN result is not specified (Floating point, below).
- **Region kinds** are `arm` (an `if`'s, one or two: left only by `yield`), `loop` (a `loop`'s body,
  exactly one: `break` leaves it and `continue` re-enters it) and `block` (a `block`'s body, exactly
  one: `break` leaves it). Every other operation owns none, and the verifier holds every operation
  to its count. *Graph* regions are reserved (`design.md`) and are not a kind until an operation
  owns one.
- **Isolated** is false for every operation today: an arm or a body uses the values around it. The
  function body is the isolated region; an outlined region will be the first operation's.
- **The typing rule** is the operand count (or "the operation's own", for calls, `ret`, `yield`,
  `break`, `continue`, `loop` and `switch`) and the **result rule**: none; the first operand's type;
  that and an `i1` in its shape (a `flag` mode); an `i1` in the first operand's shape (a
  comparison); the second operand's type (`select`); the type the name holds; a pointer-width
  integer in the first operand's shape (`ptr.addr`, `ptr.expose`); `ptr`; the callee's or the
  signature's results; or the operation's own (a structured operation's, written with it). The
  checks on the operands' types (both operands the same integer type, a pointer first, a
  multiple-of-8 width for `bswap`) are not in the descriptor. Each is a refusal with its own message
  in the verifier, and no pass asks about them, so data would only add a second encoding of them.

**Decided (Claude, 2026-12-10, D3):** the commutativity set above.

### Effects

Each operation has an effect set drawn from:

| effect | meaning |
|---|---|
| `traps` | may end the program (a `trap`-mode overflow, a checked division) |
| `reads` | reads memory |
| `writes` | writes memory |
| `sync` | an atomic, a fence, or a `volatile` access: ordered with other threads or devices |
| `fpenv` | reads or writes the floating-point environment (a float op in `observe` mode) |
| `control` | transfers control (terminators, calls that may not return, `if`/`loop`/`block`) |
| `exposes` | changes or reads the set of exposed allocations (`ptr.expose`, `ptr.from_exposed`, and a `load` of anything but pointers, which exposes the pointers whose bytes it reads) |

An operation with the empty set is **pure**: it may be moved, merged, speculated or deleted when its
result is unused. `freeze` is pure with one restriction: it may be merged or hoisted but never
duplicated, rematerialised, or sunk where it would run more often, because each execution makes a
choice of its own (see Poison and freeze). Operations with effects keep their relative order within a block — the block's
*effect skeleton* — and pure operations are placed only by their data dependences; the textual order
of pure operations has no meaning beyond dominance. (This is the split that e-graph optimisation,
Cranelift-style, needs.)

A call's effects are its callee's (a function attribute, below), or all of them when the callee is
unknown, with `reads` where it passes a `byval` argument and `writes` where it takes an `sret` result, since
the call itself copies them. The attribute is what the source declared, or what the optimiser found where it has
read the body (`optimizer.md § (e)`).

**Decided (Claude, 2026-12-25, D2626):** the attribute is a promise, and a call that breaks it is undefined
behaviour (item 7), which the interpreter checks (`interpreter.md § The effects promise`). A call has `writes`
where memory from before it is changed when it returns, so a function may use what it puts back. A function
without `control` always returns or traps, and one without `traps` as well always returns.

**Decided (Claude, 2026-12-25, D2628):** the floating-point environment counts as memory a function with `reads`
may read, because a source language's promise to read state only takes the rounding mode in. So such a call
keeps its order with `fenv.set.round`, `fenv.set.flags` and a call that has `fpenv`. A function without `reads`
and `fpenv` gives the same whatever the environment.

**Decided (Claude, 2026-12-25, D2750):** a function without `fpenv` leaves the rounding mode and what `observe`
operations say as it found them, and may raise flags all the same, since an `ignore` operation may: on a machine every
such operation does, and `frem` is a call of `fmod`. So what is in the flags after such a call is as unspecified as after
such an operation.

**Decided (Claude, 2026-12-25, D2629):** a call may be deleted when no result of it is used and its effects are at
most `reads`. `traps` or `control` keeps it, since it may be where the program ends, and so does `exposes`, since
a later `ptr.from_exposed` may need what it exposed.

**Decided (Claude, 2026-12-24, D2541):** a call has `control` only where its callee does. A callee without it
returns or traps, so what follows the call is reached unless the callee has `traps`. A call without effects may
be merged with an equal one, or moved to where the program would have come to it anyway; it is not
speculated, because the callee's body may be undefined for the arguments, which no effect says. `exposes`
without `sync` says that a callee only adds to the set of exposed allocations; one that also reads the set, by
`ptr.from_exposed`, has `sync` too.

A load of a non-pointer type has `exposes` (D94, Pointers and provenance): a pass may drop that
effect for one load — delete it unused, move it across another `exposes` operation, treat it as pure
— only after proving its bytes hold no pointer fragment.

### Integer arithmetic

The modes that decide what happens when the mathematical result does not fit:

| mode | meaning |
|---|---|
| `wrap` | the result is taken modulo 2ᴺ |
| `trap.s`, `trap.u`, `trap.su` | traps if the result overflows as signed, as unsigned, or as either |
| `poison.s`, `poison.u`, `poison.su` | the result is poison under the same conditions |
| `flag.s`, `flag.u`, `flag.su` | two results: the wrapped value and an `i1` (a vector of `i1` for vector operands) set under the same conditions |

`add`, `sub`, `mul`, `neg` and `abs` take exactly one mode: `add.wrap`, `mul.trap.s`, `neg.poison.s`,
`abs.flag.s`. Every one of them takes every mode, `flag` included: a mode is one idea, and a
checked negation or absolute value needs the overflow bit as much as a checked sum does (C's
`__builtin_sub_overflow(0, x, &r)`, Rust's `overflowing_neg`).

A sign says which interpretations of the operands the mathematical result is judged under: `su`
overflows if it overflows as signed *or* as unsigned (`mul.trap.su` traps when either product does
not fit). With one operand two of those spellings would say nothing new, and the text form gives each
meaning one spelling, so they are refused:

- `neg` takes `s` and `u`. `neg.u` overflows for every operand but 0 (an unsigned value's negation
  fits only when it is 0); `neg.s` only for the minimum, which is not 0, so `neg.su` would be `neg.u`
  and is refused.
- `abs` takes `s` alone. The absolute value of every N-bit integer, read as signed, fits in N
  unsigned bits, so `abs.u` would never overflow (it is `abs.wrap`), and `abs.su` would be `abs.s`.

| operation | meaning |
|---|---|
| `add.M` `sub.M` `mul.M` `neg.M` | arithmetic in mode M |
| `add.flag.S` `neg.flag.S` (and `sub`, `mul`, `abs`) | two results: the wrapped value and the overflow bit |
| `div.s.M` `div.u.M` `rem.s.M` `rem.u.M` | M is `trap` (divisor zero, or MIN / −1 signed: traps) or `poison` (the same cases give poison, so the operation is pure and may be speculated) |
| `and` `or` `xor` `not` | bitwise |
| `shl.M` `shr.s.M` `shr.u.M` | M is `mod` (the amount is taken modulo N) or `poison` (an amount ≥ N gives poison). A shift has no overflow mode: bits shifted out are lost. A front end that must check a left shift (C's signed `<<`) writes the check, or uses `mul` by a power of two in the mode it needs |
| `rotl` `rotr` | rotate; the amount is taken modulo N |
| `clz` `ctz` `popcnt` `bswap` `bitrev` | count and permute; `bswap` needs N a multiple of 8 |
| `min.s` `min.u` `max.s` `max.u` `abs.M` | `abs` of MIN overflows, in mode M |
| `mul.high.s` `mul.high.u` | the high N bits of the exact 2N-bit product, the operands read as signed or unsigned; N is any width, and the operands are scalars. **Decided (Claude, 2026-12-25, D2603)** |
| `cmp.eq` `cmp.ne` `cmp.slt` `cmp.sle` `cmp.sgt` `cmp.sge` `cmp.ult` `cmp.ule` `cmp.ugt` `cmp.uge` | result `i1` |
| `select %c, %a, %b` | `%c` is `i1` (or a vector of `i1` for vector operands) |
| `ext.s T` `ext.u T` | widen to T |
| `trunc.wrap T` `trunc.poison.s T` `trunc.poison.u T` | narrow to T; the poison forms give poison if the value does not fit |
| `freeze` | see Poison |

**Poison in a checked operation.** A poison operand of an operation in a `trap` mode — either
operand, for a division the dividend as well as the divisor — is **undefined behaviour** (item 8).
Compiled code checks whatever bits the register holds: the overflow, zero or MIN / −1 test on them
may fire or not, and a trap is observable, so neither "traps" nor "gives poison" is a behaviour every
target can refine. It is the same shape as branching on poison. The other modes keep propagating
poison: `wrap` and `poison` give poison, a `flag` mode (which never traps) gives a poison value and a
poison flag, and `div.*.poison` and `rem.*.poison` give poison for a poison operand as for a zero
divisor. A zero divisor with no poison operand traps in the `trap` mode.

**Decided (director, 2026-12-10, D87):** poison in a checked operation, above; it supersedes D83,
which let a `trap` mode give poison.

All of these but `mul.high` apply elementwise to vectors (see Vectors).

#### Carry chains

A number of several limbs is added limb by limb, each with the carry of the one below. The carry is an
ordinary `i1` value:

| operation | meaning |
|---|---|
| `add.carry.M %a, %b, %c` | a + b + c, for an `i1` `%c`, in mode M |
| `sub.borrow.M %a, %b, %c` | a − b − c, in mode M |
| `cmp.borrow.C %a, %b, %c` | whether a and b + c, neither wrapped, are in the order C: `slt`, `sge`, `ult` or `uge` |

```
%lo, %c = add.flag.u %a0, %b0
%hi     = add.carry.wrap %a1, %b1, %c
```

The mode judges the whole result, the carry included, once: `flag.u` gives the carry out, which is the
carry in of the next limb, and `flag.s` at the top limb is the signed overflow of the whole number. A
borrow is `i1` 1 where one was taken, whatever a target's flag says. A comparison starts with `cmp.ult` of
the bottom limbs, goes on with `cmp.borrow.ult`, and ends with the order wanted. `gt` and `le` are not
among its conditions: with the operands exchanged they are `lt` and `ge`, and no one subtraction gives
them otherwise.

**Decided (Claude, 2026-12-24, D2536):** the carry is a value and the links are operations, above.

### Vectors

Every integer, float and pointer operation above applies to vectors of matching shape, lane by lane:
`add.wrap %a, %b` on two `<4 x i32>` adds four pairs. A comparison of vectors gives a vector of
`i1`; `select` takes either an `i1` (choosing whole vectors) or a vector of `i1` (choosing per lane).
Poison is per lane: a lane that overflows in a `poison` mode is poison, and the other lanes are not.
A `trap` mode traps if any lane overflows.

| operation | meaning |
|---|---|
| `vec.splat <n x T>, %x` | every lane is `%x` |
| `vec.extract %v, %i` | lane `%i` (any integer type); poison if `%i` ≥ n |
| `vec.insert %v, %x, %i` | `%v` with lane `%i` replaced; poison if `%i` ≥ n |
| `vec.shuffle %a, %b, [i₀, i₁, …]` | a vector of the mask's length; lane k is lane iₖ of `%a` ++ `%b` (0 ≤ iₖ < 2n), or poison where the mask says `_`. The mask is a constant |
| `vec.reduce.R %v` | one scalar: R is `add.wrap`, `mul.wrap`, `and`, `or`, `xor`, `min.s`, `min.u`, `max.s`, `max.u` |
| `vec.reduce.fadd.seq %acc, %v`, `vec.reduce.fmul.seq` | float reduction in lane order, starting from `%acc`; with `reassoc` the order is free |
| `vec.reduce.fmin` `vec.reduce.fmax` | float reductions, with `fmin`'s rules for NaN |
| `vec.load T, %p, %mask, %pass, align A` | load the lanes whose mask bit is set; other lanes are `%pass`. Only the selected lanes' bytes need be accessible |
| `vec.store %v, %p, %mask, align A` | store the lanes whose mask bit is set |
| `vec.gather T, %ptrs, %mask, %pass, align A` | load lane k from pointer lane k where the mask is set |
| `vec.scatter %v, %ptrs, %mask, align A` | store lane k to pointer lane k where the mask is set; lanes write in lane order |
| `bitcast` | between a vector and a scalar or vector of the same total width; lane 0 is the least significant |

A vector of any length and element type is a valid value type; legalisation (`mir.md`) splits or
widens what the target cannot hold in one register. A plain `load` or `store` of a vector accesses
every lane, as one access of the whole width.

A vector of `i1` is the **mask**: there is no mask type of its own. Where a target keeps masks (SVE's
and AVX-512's predicate registers, NEON's all-ones lanes, a bitmask in a general register) is a
legalisation and selection choice. A vector whose element width is not a multiple of 8 (`<8 x i1>`,
`<4 x i3>`) has **no memory form**: `load`, `store` and their `vec.` forms refuse it, each with its
own verifier message, and a program stores one by `bitcast` to an integer (lane 0 the least
significant bit) or by widening its lanes.

**Decided (Claude, 2026-12-10, D15):** the list, poison per lane, fixed constant shuffle masks,
ordered float reductions by default. **Decided (Claude, 2026-12-10, D16):** `<n x i1>` is the mask,
and a vector of lanes narrower than a byte has no memory form. Scalable vectors are D11 (Types).

A **vector constant** is written with its type and its lanes, `<4 x i32> [1, 2, _, 4]`, a poison lane as
`_`; it is an operand anywhere a value is, and a global's piece. One whose every lane is poison is the
constant `poison`, so equal constants are one. **Decided (Claude, 2026-12-24, D2500).** A shuffle's mask is
such a constant of `i32` lanes, held in the operation and not as an operand. **Decided (Claude, 2026-12-24,
D2501).** `va.arg` reads a vector as the target's C passes one after the `...`; lanes that are not whole
bytes are refused there as in memory. **Decided (Claude, 2026-12-24, D2502).**

Built: the elementwise operations, `vec.splat`, `vec.extract`, `vec.insert`, `vec.shuffle`, `bitcast`, and
plain `load` and `store`. The reductions, the masked `vec.load` and `vec.store`, `vec.gather` and
`vec.scatter` are specified and not built: no front end makes them.

### Floating point

`fadd` `fsub` `fmul` `fdiv` `frem` `fma` `fneg` `fabs` `fsqrt` `fmin` `fmax` `fminnum` `fmaxnum`,
`fcmp.<pred>` (the 14 IEEE predicates, ordered and unordered), and the conversions `fext`, `ftrunc`,
`ftoi.s.M`, `ftoi.u.M` (M is `sat`, `trap` or `poison` for out-of-range and NaN inputs), `itof.s`,
`itof.u`, and `bitcast`.

Every float operation carries its **environment**:

- a rounding mode: `rne` (round to nearest, ties to even), `rtz`, `rup`, `rdn`, `rna`, or `dyn`
  (read the current mode at run time);
- an exception mode: `ignore` (status flags are not observed) or `observe` (the operation reads and
  writes the status flags).

An operation in `dyn` or in `observe` has the `fpenv` effect, since it reads the environment or writes
it; one in a static mode that ignores the flags has none (**Decided (Claude, 2026-12-12, D540)**).

The default is `rne ignore` and is not printed: `fadd %a, %b` is `fadd.rne.ignore %a, %b`.

**What each mode promises** (**Decided (Claude, 2026-12-12, D545)**). A static directed mode (`rtz`,
`rup`, `rdn`, `rna`) rounds as it says whatever mode is in force, and `dyn` by the mode in force. `rne
ignore` may assume the mode in force is round-to-nearest: run while another mode is, its result is rounded
either to nearest or by that mode — C's `FENV_ACCESS OFF` contract, which spares every target a mode
change around each operation. `rne observe` promises to nearest as a directed mode promises its own, since
what follows the environment closely enough to observe it may have changed the mode (**refined, Claude,
2026-12-25, D2751**). An `ignore` operation's effect on the flags is unspecified: the machine
may raise them, the interpreter raises nothing. An `observe` operation raises exactly IEEE 754's flags,
and **underflow is detected before rounding** — raised when the result is inexact and the exact value is
below the smallest normal, even where it rounds up to it — as AArch64 detects it while `FPCR.AH` is clear
(**Decided (Claude, 2026-12-12, D546)**). The exact operations raise only for a signalling NaN, `frem`
also for an infinite dividend or a zero divisor, `ftoi` invalid out of its result type's range and
inexact for a dropped fraction.

**A static mode is a property of the operation, not of the place it stands** (**Decided (Claude, 2026-12-25,
D2751)**). The operations that round — `fadd`, `fsub`, `fmul`, `fdiv`, `fsqrt`, `fma`, `ftrunc` and `itof` —
each take any mode, scalar or vector, and it stands after the operation, before whether the flags are
observed: `fadd.rup` (printed whole, `fadd.rup.ignore`), `fma.rtz.observe`, `itof.s.rdn`. It follows that:

- one in a static mode that ignores the flags is **pure**. It is numbered, hoisted, sunk and vectorised as
  any pure operation is, and two of different modes are different operations, in no order;
- one that observes keeps its place among the operations with the `fpenv` effect, whatever their modes, and
  no writing of the mode changes what a static one answers;
- a **fold** must compute the exact result and round it once in the operation's own mode, and may stand for
  an observing operation only where that raises nothing. Today's optimiser folds no arithmetic of
  floats; cmit's checker folds C's constant expressions under these rules (`cmit.md` § Floating point);
- a **call** neither takes nor gives a mode: the function called runs in the mode in force, which is the one
  the last `fenv.set.round` left. How a target puts an operation's mode in its control register
  is its own affair, and is never seen by a call, a return, `fenv.round` or another operation
  (`mir.md` § Rounding modes).

`fcmp.P.signal` is IEEE 754's signalling comparison: it raises invalid for any NaN operand, where
`fcmp.P` raises it only for a signalling NaN. The predicate's value is the same (**Decided (Claude,
2026-12-12, D543)**).

A NaN result's sign and payload are **not specified**: each execution gives either the canonical quiet
NaN (only the quiet bit set in the payload) or the payload of one of the operation's NaN operands,
quietened and converted to the result's format (the fraction moved to the top of a wider field or cut
from the top of a narrower one), and either sign (**narrowed, Claude, 2026-12-17, D1432**: every target
gives one of these, and the set is small enough for the interpreter to enumerate). IEEE 754 leaves the choice between two NaN operands' payloads open, and
hardware differs (x86 and AArch64 keep the first NaN operand's, RISC-V always gives its canonical NaN). Pinning one down would
make `fadd`, `fmul` and `fma` not commutative and cost a target that disagrees an extra instruction.
The operations that only move a value or change its sign bit — `fneg`, `fabs`, `bitcast`, `select`,
loads and stores — are not arithmetic: they keep a NaN's payload exactly, and `fneg` and `fabs`
change only the sign bit.
`fmin` and `fmax` are IEEE 754-2019 `minimum` and `maximum`, and `fminnum` and `fmaxnum` are
`minimumNumber` and `maximumNumber`. All four order −0 below +0, so each is commutative too.

**Decided (Claude, 2026-12-10, D1; narrowed 2026-12-17, D1432):** a NaN result's sign and payload
are unspecified among the canonical NaN and its NaN operands' payloads; the non-arithmetic operations
keep it. **Decided (Claude, 2026-12-10, D2):** the
2019 minimum and maximum operations, with −0 below +0.

`frem` is the truncated remainder, C's `fmod`: its result has the dividend's sign, is smaller in
magnitude than the divisor, and is exact, so it never rounds. `ftoi` truncates toward zero whatever
its rounding mode says; a value is in range when its truncation is a value of the integer type (so
`-0.5` is in range for `ftoi.u`), and NaN and the infinities never are. Out of range, `sat` gives
the nearest end of the range and 0 for a NaN, `trap` traps, and `poison` gives poison. `itof`
rounds by its mode, and an integer past the format's largest finite value gives an infinity under
`rne`. The operations that are exact — `fneg`, `fabs`, `frem`, `fext`, the comparisons, and the
four minimum and maximum operations — do not read their rounding mode.

**Decided (Claude, 2026-12-11, D305):** `frem` is `fmod`. **Decided (Claude, 2026-12-11, D306):**
`ftoi` truncates, and its range is judged on the truncation.

**Assumptions** may be added: `nnan` and `ninf` (a NaN or infinite operand or result is poison) and
`nsz` (the sign of a zero result is unspecified). **Permissions** may be added: `reassoc`,
`contract`, `arcp`, `afn` — these license rewrites and do not change what the interpreter computes.
An assumption applies to every float operand and to a float result of every float operation, the
sign operations, comparisons and conversions included; where the result is not a float (`fcmp`,
`ftoi`) it is poison when an operand breaks the assumption (**Decided (Claude, 2026-12-11, D307)**).

### The floating-point environment

The environment is a dynamic rounding mode and five sticky status flags, as IEEE 754 defines them. A
program starts with the mode round-to-nearest and no flag raised. Four operations read and write it,
each with the `fpenv` effect alone:

| operation | what it does |
|---|---|
| `%m = fenv.round` | the mode in force, as an `i32` code: `rne` 0, `rup` 1, `rdn` 2, `rtz` 3 |
| `fenv.set.round %m` | makes the mode the one `%m`'s low two bits name |
| `%f = fenv.flags` | the flags raised, as an `i32`: invalid 1, divide-by-zero 2, overflow 4, underflow 8, inexact 16 |
| `fenv.set.flags %f` | makes the flags `%f`'s low five bits |

A writing's operand being poison is undefined behaviour (a decision, item 3 below); every other operand
is defined. The codes are AArch64's `FPCR.RMode` order and `FPSR`'s bit order, so the first target moves
them with no table; no code names `rna`, which no environment holds, or `dyn`, which is no mode
(**Decided (Claude, 2026-12-12, D541)**).

### Pointers and provenance

A pointer value is an **address** together with a **provenance**: the allocation it may access, or
none. Allocations are globals, stack slots, `alloca` results, and memory a function marked
`allocates` returns.

| operation | meaning |
|---|---|
| `ptr.add %p, %off` | address + offset (signed, any integer width), provenance kept |
| `ptr.add.inbounds %p, %off` | the same, but poison if the exact result leaves the allocation (one past the end is in bounds; the allocation need not be alive; with no provenance only an offset of 0 is in bounds) |
| `ptr.addr %p` | the address as an integer of the pointer's width; provenance is dropped and *not* exposed |
| `ptr.expose %p` | the address as an integer; the allocation becomes **exposed**. Effect `exposes` (below) |
| `ptr.from_exposed %a` | a pointer with the address `%a` and the provenance of whichever exposed allocation makes the program defined, if any (the C `(T*)int` cast) |
| `ptr.with_addr %p, %a` | the address `%a` with `%p`'s provenance |
| `cmp.eq` … `cmp.uge` on pointers | compare addresses only; provenance never affects the result |

Exposure is state, not a value: deleting a `ptr.expose` because its integer result is unused would
shrink the set a later `ptr.from_exposed` may choose from, and could turn a defined program into an
undefined one (the address can be recovered from an integer computed independently). So both
operations carry the `exposes` effect and keep their order with each other and with calls; a
`ptr.expose` is deleted only when no `ptr.from_exposed` and no call that may perform one can follow
it while the allocation lives. An exposed allocation stays exposed until it dies.

The integer operand of `ptr.from_exposed` and `ptr.with_addr` may be of any width; it is read as
unsigned and cut or zero-extended to the pointer's width, as `ptr.addr`'s result widened back would
be. `ptr.from_exposed` chooses at the cast: the live exposed allocation whose footprint, one past
its end included, holds the address. Two can only when one ends where the next begins, and then the
first access decides (PNVI-ae-udi); the interpreter leaves gaps between allocations, so it never
meets the case. A call through a pointer reaches the function at its address; code is not an
allocation that an access reads, so its provenance is not consulted. **Decided (Claude, 2026-12-10,
D91).**

**A load that reads a pointer's bytes as anything but a pointer exposes.** A `load` of a non-pointer
type whose bytes include any pointer fragment (one byte of a stored pointer is enough) exposes, at the
load, each allocation those fragments point to; the loaded value has no provenance. This is C's rule
that reading an object's representation exposes it (TS 6010), and a front end cannot always state it
itself: a `memcpy` through `void *`, a `char` loop or a union may carry a pointer's bytes into an
integer without the front end knowing. A `load` of a pointer (or a vector of pointers), a `copy`, and
a `store` of a pointer expose nothing. So a load's descriptor carries `exposes`, and
`Module.inst_effects` removes it for a load of pointers. **The rule passes follow:** an integer (or
float, or vector) load may be deleted when unused, moved across another `exposes` operation, or
treated as pure **only when the pass proves its bytes hold no pointer fragment** — mem2reg seeing
every store to the slot be an integer's, say. Otherwise it keeps its place among the `exposes`
operations, as a `ptr.expose` does. A host function exposes only if it hands bytes back as an
integer; `memcmp` and `strlen` decide on bytes and return none, so they do not. **Decided
(director, 2026-12-10, D94, superseding D91's exposure rule).**

`null` has no provenance. Integer arithmetic never creates provenance; only `ptr.from_exposed` and
`ptr.with_addr` turn an integer into a usable pointer, so an optimiser can tell exactly which
allocations an unknown pointer may reach: the exposed ones and those it was derived from. This is the
PNVI-ae model the C committee published, and close to Rust's strict and exposed provenance.

### Memory

| operation | meaning |
|---|---|
| `load T, %p, align A` | reads `T`; effects `reads` (and `traps` only if marked `.trap`, for guarded loads) |
| `load.indet T, %p, align A` | the same, but each byte nobody wrote reads as some value, not as poison (below); the same effects |
| `store %v, %p, align A` | writes; effect `writes` |
| `load.volatile`, `load.volatile.indet`, `store.volatile` | add `sync`; never merged, split, removed or reordered with other `sync` operations, and always one access of the stated width |
| atomics | see the next section |
| `copy %dst, %src, %n, align A` / `copy.overlap` | `memcpy` / `memmove` |
| `fill %dst, %byte, %n, align A` | `memset` |
| `addr $slot` | the address of a stack slot |
| `alloca %n, align A` | a dynamically sized stack allocation, freed when the function returns or by a `stack.restore` |
| `%m = stack.save` | a **mark** of the current function's `alloca`s: a `ptr` with no provenance, which no access may go through |
| `stack.restore %m` | frees every `alloca` made by this activation since `%m` was taken |
| `slot.end $slot` | what the slot held is gone (§ The end of a slot's life); effect `writes` |

**Values in memory.** An `iN` takes ⌈N/8⌉ bytes, least significant first (every target EMIT has is
little-endian); a `store` writes the bits above N in its last byte as zero, and a `load` ignores
them, so an `i13` stored and read back as an `i16` gives its zero extension. A `ptr` takes the
target's pointer width in bytes. A `copy` or `fill` of zero bytes touches nothing, so its pointers
need no provenance, no live allocation and no alignment; they and the length are still decisions,
so none of them may be poison. **Decided (Claude, 2026-12-10, D90):** whole bytes, the upper bits
zero when stored and ignored when loaded — a legalised `i13` lives in a wider register whose upper
bits are unspecified, so the back end masks before a store (one `and`, or a zero-extending
legalisation it already does) and needs nothing at a load (`ldrh` then `ubfx`), and a program that
reads the storage wider sees the same zeros the interpreter does.

**`load.indet`** is how a front end reads memory whose bytes its language calls unspecified: C's
padding, the rest of a union past the member last stored, an allocated object nobody wrote. Its rules,
**Decided (Claude, 2026-12-23, D2350, D2351):**

- **Per byte.** A byte that was written reads as itself. A byte nobody wrote reads as *some* value of a
  byte, any at all, of which the type keeps the bits it has there. Every use of one result sees the
  same value.
- **Poison that was stored is read back as poison.** One byte of it makes the result poison, as in a
  plain load. So a value stored whole is the value read back, whatever it was, and an optimiser puts one
  for the other with nothing between; and an overflow whose result went through memory is still an
  overflow. A language that gives unwritten bytes values says nothing of these: whatever made the
  poison was already undefined.
- **A `copy` carries the difference.** A byte nobody wrote, copied, makes the byte it lands on one
  nobody wrote, except where poison was stored there, which stays. So a `copy` of memory nobody wrote
  may always be left out: what its destination held is one of the values a `load.indet` may read there.
- **The memory is not changed.** The bytes chosen are not written back, so two loads of one location may
  differ where nobody wrote it. One load may therefore stand for two (they chose alike), and one may be
  hoisted out of a loop that does not change its memory; it may never be duplicated, or sunk into a
  loop, where the copies' results must agree.
- **Provenance.** A pointer read whole, every byte one pointer's in order, keeps its provenance, as with
  a plain load. A pointer with a chosen byte in it has none, so it may be compared and not accessed
  through. Read at any other type it exposes what a plain load does.
- **Everything else is a plain load's.** The address, the alignment and the bounds are held to the same
  rules, and a race is a race. Memory nobody wrote is readable; memory that is not there is not.
- **`load.volatile.indet`** is one access of the stated width, as `load.volatile` is, and chooses byte by
  byte within it. `volatile` alone does not choose: `load.volatile` of a byte nobody wrote is
  poison (**Decided (Claude, 2026-12-23, D2360)**).
- A plain `load` may always be made a `load.indet`, since any value refines poison. The reverse is
  allowed only where every byte read was written. A byte nobody wrote may be made any value, and stored
  poison may be made either; neither may be made stored poison.

No target does anything for the flag: real memory has a value in every byte, and the load reads it.

An alignment is always written; `align 1` is the honest value when nothing better is known. Loads and
stores will be able to carry an **alias class** (`!class 3`), but **it is reserved**: the IR as built
has no alias classes, the parser refuses `!` (`this character has no meaning here`), and no item of
the undefined-behaviour list covers a breach, so under the closed list (D14) a class promises
nothing. Alias rule 4 of D265 (different classes do not alias) therefore cannot be built from this
page; it waits for the item below (§ Reserved promises and attributes, D970, D465).

**Marks** give `alloca` a lifetime shorter than the function's. C's variable-length arrays need
this: a VLA declared in a loop body dies at the end of each iteration (C17 §6.2.4p7), and an
`alloca` freed only at return would grow the stack on every pass.
- `stack.restore %m` ends the life of each `alloca` allocation the activation made after `%m`. An
  access to one afterwards is the dead-allocation item of the UB list.
- Marks nest. Restoring an outer mark also frees what an inner mark covered.
- Restoring a mark after an outer restore has already freed past it is undefined behaviour, and so
  is restoring a mark taken in another activation.
- Both operations have the effects `reads` and `writes`, so no memory access moves across them.
- The interpreter ends the allocations' lives exactly. When nothing made after the mark is still
  alive, it also gives their addresses back, so storage freed on every pass of a loop lands where it
  did before, as on a machine; a pointer to the dead storage keeps its provenance and is still caught
  (D241). The AArch64 back end saves `sp` and moves it back (`aarch64.md § The frame`, D242).
- A call that returns leaving nothing it made alive gives its addresses back the same way (D323), so
  an address taken before a call and one taken after compare as they do on a machine.

A front end restores on every edge that leaves the scope: a branch, a `break`, or a `goto` lowered
as plain blocks. A `ret` or a `tail call` needs no restore.

**Decided (Claude, 2026-12-10, D68):** marks with `stack.save` and `stack.restore`. Restoring a
mark that is no mark of this activation, or that an outer restore freed past, is item 1 of the
undefined-behaviour list (D92); a mark may be restored any number of times until then.
**Decided (Claude, 2026-12-11, D240):** marks stay rather than an `alloca` whose life is a structured
region's. A front end with a `goto` writes plain blocks, which never cross a region boundary, so a
jump out of a VLA's scope — which C allows — could not be written; and the mark's lifetime is already
exact in the semantics, which the interpreter checks.

**Stack slots** are declared in the function header, not created by an operation:

```
func @f() -> i32 {
    slot $tmp : %pair
    slot $buf : 64 align 16

    %p = addr $tmp
    ...
```

### The end of a slot's life

`slot.end $s` says that what `$s` held is wanted no more, so another slot may use its bytes from there.
**Decided (Claude, 2026-12-24, D2554):** an end, and nothing that marks a beginning. Its meaning is that of
an ordinary write to the slot, with one thing more:

- **Every byte of the slot becomes one nobody wrote**, as at the activation's start.
- **A pointer to the slot that the activation gave away is dead from there**: one it stored, passed to a
  call, returned from a callee it was passed to, or exposed. An access through it is item 1 of the
  undefined-behaviour list. It stays dead whatever is done with the slot later.
- **The activation's own pointers still reach the slot**: an `addr`'s, and what `ptr.add`, `select`,
  `freeze`, `ptr.with_addr`, a parameter or a region's result makes of one. A store through one after the
  end is a store to the slot, and a pointer given away after the end is alive until the next.
- Where a pointer given away before an end is compared as an address with another slot's, they may be equal.
- It is no access of another thread's concern: like a return, it races with nothing.

So nothing done to a function's code can make an end wrong. A front end may leave one out, which only says less. A
pass that deletes one must see that no `load.indet` or `copy` after it can then read poison stored before it, since the
bytes were ones nobody wrote (**Decided (Claude, 2026-12-25, D2655)**).
Doing one twice is doing it once. An operation on the slot's memory does not move across one because it does
not move across a write to that memory, a rule every pass has already; and if a pass did use the slot past
an end, the slot would be in use there, not dead, and whoever gives slots their places sees the use. LLVM's
`lifetime.start` and `lifetime.end` fail on each count: an access outside the pair is undefined, so every
pass that moves an access, merges two slots or copies a block must know of the markers.

A jump into a block needs nothing, because no operation starts a life. A front end writes `slot.end` where it
knows a scope is left; one it does not write costs stack. A `ret` ends every slot by itself.

### Atomics and the memory model

The memory model is C11's (C17 § 5.1.2.4, as repaired by C++20's `seq_cst` changes): every atomic
operation has an **ordering**, and a data race between non-atomic accesses is undefined behaviour
(item 4 of the UB list).

| ordering | allowed on |
|---|---|
| `relaxed` | every atomic operation |
| `acquire` | loads, read-modify-writes, `cmpxchg`, fences |
| `release` | stores, read-modify-writes, `cmpxchg`, fences |
| `acq_rel` | read-modify-writes, `cmpxchg`, fences |
| `seq_cst` | every atomic operation |

C's `consume` is written `acquire`, as every compiler treats it.

| operation | meaning |
|---|---|
| `load.atomic O T, %p, align A` | an atomic load |
| `store.atomic O %v, %p, align A` | an atomic store |
| `rmw.OP O %p, %v, align A` | atomically replace `*p` with `*p OP %v`; the result is the old value. OP is `xchg`, `add`, `sub`, `and`, `or`, `xor`, `nand`, `min.s`, `min.u`, `max.s`, `max.u`, `fadd`, `fsub`, `fmin`, `fmax` |
| `cmpxchg O_ok O_fail %p, %expected, %new, align A` | two results: the old value and an `i1` that is set when it equalled `%expected` and `%new` was stored. `O_fail` is not `release` or `acq_rel`, and may be stronger than `O_ok`. `cmpxchg.weak` may fail spuriously |
| `fence O` | a fence; O is not `relaxed` |
| `fence.signal O` | orders only with a signal handler on the same thread (C's `atomic_signal_fence`): a compiler barrier, no instruction; O is not `relaxed` |
| `load.atomic.pair O T, %p, align A` | two results of integer type `T`: the halves of one atomic access of twice `T`'s bytes, the low half (at `%p`) first |
| `store.atomic.pair O %lo, %hi, %p, align A` | one atomic store of two halves |
| `cmpxchg.pair O_ok O_fail %p, %elo, %ehi, %nlo, %nhi, align A` | three results: the old halves and the `i1`, set when both halves equalled the expected ones |

The `.pair` forms are what legalisation writes for an atomic two registers wide (`ldp`/`stp` and
`casp` on AArch64); a front end may write them too. Each takes `.volatile`, and `cmpxchg.pair` takes
`.weak`, written after it (`cmpxchg.pair.weak.volatile`).

**Decided (Claude, 2026-12-12, D481):** a failure ordering may be stronger than the success ordering
(C++17's P0418); the rule C17 states bought an implementation nothing, since every target makes the
combination, and refusing it only moved the strengthening into each front end.

- An atomic access is of an integer, float or pointer type, its alignment is at least the bytes it
  moves, and an integer is a power-of-two number of whole bytes (`i8`, `i16`, … `i256` and wider;
  never `i1`, `i12`, `i24` or `i100`). **Decided (Claude, 2026-12-12, D480):** an odd width is
  refused, not rounded up: rounding would make the access touch, and carry into, a byte the type does
  not cover, and a front end already knows its container (clang lays `_Atomic _BitInt(24)` out in
  four bytes). Wider than the target's native atomic width is legal. The target
  lowers such an access to a lock-free sequence if one exists. Otherwise it becomes a call into the
  **`__atomic_*` ABI**: the sized functions (`__atomic_load_16`, `__atomic_fetch_add_8`, …) up to
  16 bytes, and the generic ones (`__atomic_load(n, p, ret, order)`, …) above that.
  - Where the platform's library has these functions (libSystem's compiler-rt on Darwin), the call
    goes there.
  - Where it has none, `emitrt` supplies them under the same names and with the same lock discipline
    (D27).
  
  It is never a private EMIT lock table: C code compiled by another compiler that touches the same
  object must take the same lock.
- An object whose size is not a power of two (a 24-byte C struct) has no atomic value type. A front
  end reaches it by calling the generic `__atomic_*` functions itself, as ordinary `decl`s. The
  interpreter knows them as host functions, each one indivisible and `sync`, so its race checking
  sees them as atomic accesses.
- **`.volatile`** may be added to any atomic access (`load.atomic.volatile`,
  `store.atomic.volatile`, `rmw.OP.volatile`, `cmpxchg.volatile`, C's `volatile _Atomic`). The
  access then also follows `load.volatile`'s rules: it is never removed, even when its result is
  unused, never merged, split or duplicated, and it happens exactly once per execution.
- Every atomic operation and fence has the `sync` effect, and the atomic accesses also `reads`
  and/or `writes`. A `relaxed` load may still not be merged with another load, nor removed; it may be
  removed only if its result is unused and its address is known valid.
- Comparison in `cmpxchg` is bitwise (a float `-0.0` does not match `+0.0`; a NaN matches itself
  bit for bit). **Decided (Claude, 2026-12-12, D483):** a poison expected value is a frozen value, so
  the comparison may go either way and is never undefined.
- **An atomic access never reads poison: it settles it.** Before an atomic operation reads its bytes,
  each poison one among them, never written or stored so, takes some value, and the memory *keeps*
  it, so every later access of any kind reads the same. This is `load.indet`'s choice made once and for
  good, and atomics need no flag. A choice made anew at each access would let a `cmpxchg` loop on a
  fresh object run for ever, each failure reporting a value the next try no longer finds, which no
  machine does. No optimisation is lost, as an atomic access is `sync` and is never forwarded to.
  **Decided (Claude, 2026-12-23, D2352)**, superseding D483 for the memory's side. A `store.atomic` reads nothing and writes a poison
  value as poison bytes.
- Mixing atomic and non-atomic accesses to the same bytes is allowed when happens-before orders
  them (initialisation before publication is the common case). Mixing atomic accesses of different
  sizes to overlapping bytes is undefined behaviour when happens-before does not order them, a data
  race in the model's terms. **Decided (Claude, 2026-12-12, D482):** accesses one thread sequences
  never race, so a mix of sizes there (memory reused at another size, a union) is defined; the
  earlier text made every mix undefined.
- **Decided (Claude, 2026-12-12, D487):** every atomic and fence is pinned by its `sync` alone: no
  pass needs a rule of its own for them, and an unused `relaxed` load stays until a pass proves its
  address valid.

- **Decided (Claude, 2026-12-22, D2254):** a **release sequence** is C17's: a releasing store, and the
  stores after it in the modification order that are its own thread's or read-modify-writes of any
  thread. C++20 dropped the same-thread stores. The IR keeps them, since a program written to C17 may
  rely on them, and dropping them buys nothing on a target EMIT has.

The interpreter runs a program's threads one at a time, switching at `sync` operations, and checks
every access against the vector clocks happens-before gives, so a race is reported where it happens
(`interpreter.md` § Threads). It does not explore the weaker outcomes that orderings below `seq_cst`
allow, nor a spurious failure of `cmpxchg.weak`; a model checker for those is a separate, later tool
(D50). The scope word of D18 is not built (Deferred, item 7).

**Decided (Claude, 2026-12-10, D17):** C11's model and orderings (RC11), the operation list, float
read-modify-writes, runtime calls for widths with no lock-free sequence, through the `__atomic_*`
generic ABI so that a lock is shared with C code touching the same object. **Decided (Claude,
2026-12-10, D18):** a scope, when a target needs one (a GPU's workgroup and device), is an optional
word on an atomic operation or fence from a closed set this spec names, `system` by default and not
printed; single-thread ordering is already `fence.signal`. **Decided (Claude, 2026-12-10, D70):**
volatile atomics as a `.volatile` suffix. **Decided (Claude, 2026-12-10, D71):** wide atomics go
through the platform's `__atomic_*` ABI, or `emitrt`'s copy of it, and objects whose size is not a
power of two are reached through the generic calls.

### Calls

```
%r = call @f(%a, %b)
%r = call.indirect (i32, i32) -> i32, %fp(%a, %b)   // the signature is written in place
tail call @f(%a)                              // a terminator
```

A `call.indirect` calls the function its first operand is the address of, at the signature written
in place, which must be that function's own, or its own with arguments listed after its `...`
(below); any other call is undefined. So `call.indirect (sig), @f(…)` with `sig` exactly `@f`'s is
`call @f(…)`, and the optimiser writes it so, before the inliner reads the call graph and again
where an address has folded to a function's. A signature that differs in a parameter, an
attribute, a result, the `...` or the convention, or that lists arguments, stays indirect.
**Decided (Claude, 2026-12-22, D2181).**

A `weak` function's body replaces no call of it: the link may keep another definition of the name.
**Decided (Claude, 2026-12-22, D2182).**

A **signature** is written in C terms, and EMIT lowers it per target: which registers, which stack
slots, what is split, what goes by hidden pointer.

```
sig %s = (i32, ptr, byval %pair, ...) -> sret %pair  cc c
```

- `byval L` passes a struct of layout `L`: the caller gives a pointer to it, and EMIT copies or splits
  it as the target's C convention says.
- `sret L` returns a struct of layout `L`: the call takes a destination pointer, `call @g(%a) into %dst`,
  and EMIT decides whether it travels in registers or memory. In the signature's arrays the
  destination is the first parameter, a `ptr`, and the function returns no values; the text writes it
  as the result. A function definition names it after `into`:
  `func @mk(%a: i32) -> sret %pair into %dst { … }`, where `%dst` is the first of its parameters.
- `...` marks a variadic function. `va.start`, `va.arg`, `va.copy` and `va.end` are operations,
  lowered per target. Each takes `%ap`, the **address** of a `va_list`: memory the front end
  allocates at the size and alignment the target's C ABI gives it (8 and 8 on Darwin AArch64, where
  it is a pointer; 32 and 8 under AAPCS64), whose contents only these operations read or write.
  An address, not a value, because C passes a list around by its address (`vprintf(fmt, ap)` on
  AAPCS64, `va_list *`), and the same IR then serves every convention. **Decided (Claude,
  2026-12-11, D220).**
  - `va.start %ap` starts the list at the function's first argument after its parameters. Only a
    variadic function may hold one (the verifier checks); the others may still read, copy and end a
    list they were passed.
  - `%v = va.arg T, %ap` takes the next argument as a value of the scalar type `T` and moves the
    list past it. Reading past the last argument is undefined.
  - `va.copy %dst, %src` makes the list at `%dst` a copy of the one at `%src`; each then moves on its
    own.
  - `va.end %ap` ends the list's life; reading or copying it again is undefined, ending it again
    is not.
  - `va.arg %L, %ap into %dst` copies the next argument, passed as a `byval L`, into the memory at
    `%dst`, which must hold `L`. It serves C's `va_arg` of a struct, a union or a `_Complex`,
    wherever the convention put that argument: in the variadic area, behind a pointer, or, on a
    target that passes variadic aggregates in registers, in the register save area. `%L` after
    `va.arg` is a layout's name; a type there is the scalar form.
  - **The signature a call is made at may list arguments after its `...`**, each written as a
    parameter is: `call.indirect (i32, ..., byval %pt, i32) -> i32, %f(%n, %p, %k)`. That is how an
    argument after the parameters carries an attribute, and so how a struct is passed to a variadic
    function by value: the operand is a pointer to it, as for any `byval`. Arguments the signature
    does not list follow those it does and are passed plainly, by their own types, as a call of
    `(i32, ...)` passes all of them. Such a call reaches a function whose signature is the part
    before the `...` — `(i32, ...) -> i32` here — and no other; a `func` or a `decl` lists nothing
    after its own `...`, and the verifier refuses one that does. A direct `call @f` is made at
    `@f`'s own signature, so a call passing a struct after the dots is written `call.indirect` with
    `@f` as its callee. **Decided (Claude, 2026-12-12, D420).**
- `cc` names the convention: `c` (the platform's C), `fast` (EMIT's own, free to change), `cold`,
  `preserve_all`, or a target-specific one.
- integer parameters narrower than the convention's register say how to widen: `i8 zext`, `i16 sext`
  — the C convention's own rule, stated once in the signature. A result may say so too
  (`-> i8 zext`): Darwin's callee widens a narrow result, and a caller may then rely on it.
  **Decided (Claude, 2026-12-10, D103):** extension on results, and `sret` as the first parameter.
  A register-width integer that carries a narrower C one says so: `i32 sext from i8`, `i32 zext from
  i16` — what legalisation makes of a promoted `i8 sext`, so the target keeps the C width (a stack
  argument's size) and the extension. The width must be below the type's. **Decided (Claude,
  2026-12-10, D125).** Each limb of an integer legalisation expanded says which it is, `i64 limb 0
  of i100`, `i64 limb 1 of i100`, so a target places the limbs as the one integer they make: only
  an integer is a limb, of an integer wider than itself, its index below its count of limbs, and
  the limbs of one value stand together, in order and complete. **Decided (Claude, 2026-12-18,
  D1760).** A `byval` parameter is the callee's own copy: its writes never reach the
  caller's struct, and the copy dies with the callee; the interpreter makes it. **Decided (Claude,
  2026-12-10, D127).**

**Tail calls.** There are two kinds, and they never blur:

- A `call` followed by `ret` of its results is an ordinary call. The back end *may* turn it into a
  jump when the target's convention allows; nothing depends on it.
- `tail call` is a **promise**: the caller's frame is gone before the callee runs, so unbounded
  mutual recursion through tail calls runs in constant stack. The back end checks it against the
  target's lowered description of both signatures — argument locations, stack arguments, hidden
  result pointers, widening, callee-saved registers. If the callee's stack arguments do not fit in
  the caller's incoming argument area, the conventions differ, or a `byval` or `sret` would need
  storage in the frame being discarded, compilation fails with an error at the `tail call`'s
  location naming the argument or the convention that prevents it. It is never silently compiled as
  a call and a return.

A `tail call` forwards the caller's own `sret` destination, if it has one, as the callee's. A `byval`
argument whose source is in the caller's frame is copied into the outgoing area before the frame is
released. `cc fast` is designed so that a `tail call` between two `fast` functions always succeeds.

**Decided (Claude, 2026-12-10, D69):** `va.arg` of a layout, written into memory. **Decided (Claude,
2026-12-10, D74):** a layout carries no "complex" marker yet. AArch64's HFA rule classifies C's
`_Complex` correctly as `struct { T, T }`. The marker comes with the first target whose convention
tells the two apart (below).

### Control flow

Terminators end every plain block:

| terminator | meaning |
|---|---|
| `br ^b(%x, …)` | jump, passing block arguments |
| `br.if %c, ^t(…), ^f(…)` | two-way branch on an `i1` |
| `switch %v, ^default(…) [0: ^a(…), 7: ^b(…)]` | multi-way branch |
| `br.label %p [0: ^a(…), 1: ^b(…)]` | jump to the label whose address is `%p` (§ Labels as values) |
| `ret %v, …` | return |
| `tail call …` | a **guaranteed** tail call: the callee replaces the caller's frame and returns to the caller's caller (below) |
| `trap` | trap, always |
| `unreachable` | undefined behaviour if reached |

**`assume %c`** promises that the `i1` `%c` is 1 wherever the operation is reached: 0 there is
undefined behaviour (item 7 of § Undefined behaviour), and poison is a decision made on poison (item
3). It is no terminator, has no result and no effect, and computes nothing; it is held in place by
having no result, and a pass may delete it (dropping a promise is always sound) but never move it
earlier. The optimiser reads it as a condition known from the next operation on in everything the
`assume` dominates, and then drops it, so the condition is never computed for the promise alone;
legalisation drops any that reach it (`optimizer.md § Facts`). **Decided (Claude, 2026-12-13, D696).**

#### Labels as values

GNU C's `&&label` and `goto *p`, with which threaded interpreters are written, need a code address that
is data and a jump to it.

- **`br.label %p [0: ^a(…), 1: ^b(…)]`** takes a pointer and goes to the target whose label's address it
  is. The targets are numbered from 0 in order, each with arguments of its own, and two may name one
  block. It is a decision, so a poison `%p` is item 3 of § Undefined behaviour, and an address that is
  not one of the function's labels is item 6.
- **`label(@f, k)`** is the address of label `k` of `@f`: a constant `ptr`, in code and in initialisers,
  in any function. `ptr.add` of one is a constant too.
- **`iN label.diff(@f, j, k)`** is label `j`'s address less label `k`'s, in a global's initialiser only.
  It is settled when the function's code is laid out, so it needs no relocation; one that does not fit
  `iN` as a signed number is refused then.

**A label is a target of the `br.label`, not a block.** `label(@f, 2)` names the function and the third
way out of its jump, so a pass may split, merge, replace or move the block that way leads to, as with any
other branch, and no address goes stale. What it may not do is renumber the targets.

**A function has at most one `br.label`**, so each label is one place; the verifier refuses a second. A
front end with several computed jumps gives them one block holding the `br.label`, with the address as
its parameter, so N jumps to M labels are N + M edges and not N × M. That costs no speed: the back end
gives each jump to that block its own copy of it (`mir.md § Encoding and fixups`).

**Every label's address is distinct** and is no other object's, and reaches no memory. Naming one label more than
the `br.label` has is refused. A function with none may still have its labels named (a jump that nothing
reached was deleted): they are addresses, distinct from each other and from the function's own, that nothing
goes to. A function is reached by whatever reaches one of its labels from outside it. One with a `br.label` is not
inlined, since a second copy of it would have a second set of labels, and a `static` table only one.

**Decided (Claude, 2026-12-23, D2455):** the operation, the constant, and labels as targets.
**Decided (Claude, 2026-12-23, D2457):** the difference. **Decided (Claude, 2026-12-23, D2458):** distinct
addresses. **Decided (Claude, 2026-12-23, D2459):** no inlining.

#### Regions

**Structured regions** sit beside plain blocks. Each is an operation, so it may appear anywhere in a
block's operation list, and it produces results:

```
%m = if %c -> i32 { yield %a } else { yield %b }

%r = loop 'outer (%i = i64 0) -> i64 {
    ...
    continue %i2            // to the head of the innermost loop, or 'outer
    ...
    break %i                // out of the innermost loop or block, or 'outer, with its results
}

%v = block 'found -> ptr {
    ...
    break 'found %p
    ...
    yield ptr null
}
```

- A region is a list of blocks; its first block is its entry. Inside, plain branches may jump between
  that region's own blocks, never across a region boundary, and never to an entry block. An entry
  block's parameters are written in its owner's header (the function's parameters, a `loop`'s
  `(%i = …)`), so the text gives it no label line; a function body is a region in the same way.
- A region ends with `yield` (falls out with the operation's results), `break` and `continue` (to an
  enclosing `loop` or `block`, named by label or the innermost one), `ret`, `trap` or `unreachable`.
- A region sees every value that dominates its operation; values defined inside are visible outside
  only as the operation's results.
- `if` without results may omit `else`.

A front end that has structure keeps it; one that has a CFG writes plain blocks. The `flatten` pass
turns regions into plain blocks for targets that do not care; a `structurize` pass rebuilds regions
from a reducible CFG for targets that need them.

**Exceptions and unwinding** are not built yet, but their shape is fixed, so nothing built before
them changes when they come:

- Unwinding is part of the `control` effect: a callee without `control` neither unwinds nor fails to
  return.
- A plain `call` whose callee unwinds propagates the unwind through the caller; every function
  already has unwind tables (`mir.md § The frame`).
- A call that catches is a terminator, `call.try @f(%a) to ^ok unwind ^pad`. `^ok` receives the
  results as block arguments and `^pad` the personality's payload (for Itanium-style unwinding, an
  exception pointer and a selector) as block arguments; there is no landing-pad instruction. Both
  targets are in the call's own region. `resume %payload…` continues unwinding.
- The personality is a function attribute, `personality @p`.

**Decided:** structured regions in the IR from the start. **Decided (Claude, 2026-12-10, D19):** the
three forms, labels, and the rule that plain branches never cross a region boundary. **Decided
(Claude, 2026-12-10, D20):** the shape of unwinding above, built when the first front end that
unwinds is lowered. **Decided (Claude, 2026-12-10, D7):** `loop` does not gain RVSDG-style explicit
state; state is a derived analysis.

### Weights

**Decided (Claude, 2026-12-25, D2622), after D269.** An operation that chooses where to go may say how often it goes each way
against the others:

```
br.if %c, ^a, ^b weights(2000, 1)
%r = if %c -> i32 weights(1, 9) { … }
switch %x, ^d [3: ^a, 4: ^b] weights(1, 90, 9)
br.label %p [0: ^a, 1: ^b] weights(5, 6)
```

There is one weight for each way out, in the order the ways are written: a `switch`'s default first, and for an `if` its first arm and
then its second, or with no `else` what follows it. Each is a whole number of at most 32 bits, and only their ratio means anything. The
text is after the operation's operands and results, before an `if`'s arm or the location.

**A weight is a hint.** It changes no result, makes nothing undefined, and is no promise: a way of weight 0 may be taken. The
interpreter does not read it. An operation without weights says nothing, and is written as if there were no such thing.
A pass that writes a branch again keeps them, by the rules of `optimizer.md § Weights`.

The verifier refuses weights on an operation with fewer than two ways, a number of them that is not the number of ways, and
weights that are all 0.

## Functions, globals and attributes

```
func @name(%a: i32, %p: ptr) -> i32  cc c  effects(reads, traps)  file "f.c" { … }
decl @puts(ptr) -> i32  cc c
global @count : i64 = i64 0, align 8
global @msg : %a6.i8 = { 0: "hello\00" }, align 1, constant
global @tab : ptr = @msg, align 8
global @pt : %pair = { 0: i32 7, 8: f64 2.5 }, align 8, export
global @zero : %pair = {}, align 8
```

- **Initialisers**: a global of a value type is initialised by a constant of that type; a global of a
  layout by **pieces**, each at a byte offset: a constant (whose store size it fills) or a string of
  bytes, written with printable characters as they are and any other byte, `"` and `\` as `\` and two
  hex digits. Pieces are in increasing order and do not overlap, and each ends inside the layout;
  every byte no piece names is zero, so `{}` is all zeros. A bit-field's bits are bytes like any
  others. **Decided (Claude, 2026-12-10, D104).**
- **Linkage**: `export`, `internal` (the default), `weak`, `common`; imports are `decl`s, and an
  imported global is `global @errno_val : i32, extern`. A `decl` or an `extern` global that is `weak`
  may be left undefined by the link, and its address is then null: no pass takes it for non-null, and
  the object's reference to it is a weak one. **Decided (Claude, 2026-12-24, D2493).**
- **`thread_local`** on a global gives each thread its own copy (C's `_Thread_local`). Its address,
  `@name`, is the current thread's copy, so it is not a link-time constant: it may appear as an operand
  of an operation, alone or as `ptr.add(@name, k)`, and never in a global's initialiser or pieces,
  which the verifier refuses. Within code it is a constant: a function runs on one thread, and a call
  on its caller's, so every evaluation one activation makes is the same address, and every pass may
  treat it as any global's. A `thread_local` global is never `common`. The target decides how it is
  reached (on Darwin, a call through the variable's descriptor). **Decided (Claude, 2026-12-13, D610,
  D611, D612).**
- **`used`** on a `func` or a defined `global` keeps it through the module phase though nothing in
  the module names it (C's `__attribute__((used))`, a table found by section, a symbol named from
  assembly), whatever its linkage. A `decl` or an `extern` global is defined elsewhere and is never
  `used`; the parser refuses it. A function writes it after its linkage, a global after
  `thread_local`. **Decided (Claude, 2026-12-13, D671).**
- **`section "name"`** on a defined global places it in the section its producer names, not the one
  its kind would choose (C's `__attribute__((section))`): `global @f : %s = {…}, align 1, constant,
  section "__TEXT,__oslogstring,cstring_literals"`. The IR holds any non-empty name; the object
  writer says which it can write (`toolchain.md` § Sections). An `extern`, a `thread_local` and a
  `common` global are placed elsewhere and never have one; the verifier refuses it. It is written
  after `used`, before the linkage. **Decided (Claude, 2026-12-16, D834).**
- **Function attributes** (built): `effects(…)` (its effect set; omitted means every effect),
  `inline.always` and `inline.never`, and `file`. `inline.always` and `inline.never` are written after `used`; a
  `decl` takes neither (it has no body to inline), and one function does not take both
  (**Decided (Claude, 2026-12-16, D871)**). A producer marks `inline.never` every function holding a call
  that may return more than once, as C's `setjmp` does: its second return is into that function's own
  frame (**Decided (Claude, 2026-12-24, D2470)**). Two more arrive with their features: `personality @p` with
  unwinding (Control flow, D20) and `protect(strong | all)` with stack protectors
  (`aarch64.md § The frame`, D43).
- **Parameter and result attributes** (built): `sext`, `zext` (and `sext from iN`, `zext from iN`),
  `limb K of iN`, `byval %L` and `sret %L`. A definition's pointer parameter may also be `noalias`,
  written last (`%p: ptr noalias`, `%s: byval %L noalias`, `sret %L into %d noalias`): a promise of the
  function's body, not of its signature (§ The noalias promise).

### Aliases

```
decl @log(ptr) -> i32 weak alias @default_log
global @limit : i32, align 4, export, alias @default_limit
```

**Decided (Claude, 2026-12-24, D2520).** `alias @b` on a `decl` or on a `global` with no initialiser makes
it a second name for `@b`, at the same address. `@b` is a definition in this module, of the same kind, and
no alias itself, so a chain is written as each name's own alias of the one definition. The two have one
signature, or one value type or layout and one `thread_local`; an alias's effects cover its target's; it is
`constant` only where its target is, and no more strictly aligned. Neither is `common`. The verifier checks
each of these. The linkage is the alias's own: `internal`, `export` or `weak`.

An alias is a declaration on purpose. It has no body and no initialiser, so whatever a pass concludes from
those it cannot conclude of an alias, and one that has never heard of aliases treats it as a symbol defined
elsewhere, which is right: a `weak` alias may be exactly that, since another object's definition of the name
replaces it. What is left to say is said in four places:

- the module phase keeps `@b` while `@a` is reached, and counts a name for it as a way to reach it: the
  function does not go when its last call does, and the global may be written from elsewhere;
- memory analysis takes the address of an alias for an unknown pointer, never for an object apart from
  every other;
- above `-O0` the module phase writes `@b` for `@a` where that is sure: neither of them is `weak`. A `weak`
  `@a` may be another object's, and `@a` of a `weak` `@b` is this module's `@b` even where another's
  replaces it, so neither is resolved, and a weak body is relied on through no name;
- the interpreter runs the module as the whole program, so an alias there is its target.

### Functions run around the program

```
init @setup, priority 101
init @start
fini @finish
```

**Decided (Claude, 2026-12-24, D2519).** `init @f` has the platform call `@f` before the program's entry
function, and `fini @f` as the program ends, by a return from the entry function or by `exit`. `@f` is
defined in the module, with the convention `c`, and is called by the platform's rules for such a function:
what it passes, if anything, is the platform's, and a result is dropped. A function may be named by several
hooks. The priority is 0 to 65535, 65535 where none is written.

Within a module an `init` of a lower priority runs before one of a higher, and those of one priority run in
the order written; `fini`s run in just the opposite order, so what was set up first is taken down last.
Between modules the order is the linker's. Hooks are roots of the module phase's reachability, and no pass
changes them.

They are items of the module, not a table in a global of a reserved name: nothing has to be kept from
taking the table for data, and no target's layout is in the IR. How each is written is the object format's
business (`toolchain.md § Functions run around the program`).

### The noalias promise

**Decided (Claude, 2026-12-23, D2330–D2335).** `noalias` on a parameter of a function definition says that
what the function writes through that pointer it does not also reach some other way. Exactly:

- **Derived.** Within one activation of the function, a pointer is *derived from* the parameter when it is
  the pointer the activation received, or was made from a derived one by an operation that keeps
  provenance: `ptr.add`, `ptr.with_addr` (from its first operand), `select` and `freeze` (from what they
  gave), a block's or region's parameter or result, a call and its return, and memory (a pointer stored and
  loaded, or moved by a `copy`). Nothing else derives. A comparison does not: where `%p` equals `%q`,
  `select %c, %q, %p` is `%q`. An integer computed from the parameter's address does not: `%q` moved by
  `%p − %q` is `%q` still.
- **From an address.** A pointer `ptr.from_exposed` makes may stand for one derived from any `noalias`
  parameter **exposed** before the cast (a pointer derived from it given to `ptr.expose`, or its bytes read
  as an integer), and is held to nothing about those. Of a parameter not exposed by then it is not derived.
- **The promise.** While the activation lasts, take any access to a byte and the last write of that byte
  before it. If that write was made during the activation, and one of the two is through a pointer derived
  from the parameter and the other is not, then **a write is undefined behaviour (item 7), and a read reads
  that byte as poison**, whatever load it is: the byte was written, so a `load.indet` chooses nothing for
  it, and an atomic load of it is poison too (**Decided (Claude, 2026-12-24, D2362)**).
- **Reads leave no trace.** Bytes that are only read are reached by anyone, and a read never makes a later
  access wrong.
- **Whose accesses.** Every one: the function's own, its callees' (whose pointers are derived from the
  caller's parameter when they came from it) and other threads'. Another thread's write is before the
  activation only if it *happens before* the activation's start; otherwise it was made during it. Every
  `rmw.*` and `cmpxchg` is a write, whether or not it stores. Freeing memory is not an access.
- **How long.** From the call to the return. A `tail call` ends the activation before its target begins. A
  function that calls itself makes a promise each time.
- **A null or a poison argument** promises nothing: no access goes through it.

So an optimiser may take a load derived from the parameter back past a write that is not, and a load that is
not back past a write that is; move it out of a loop, or before a call, that writes only the other way;
give it the value stored before such writes; and exchange two such writes. A program that could
tell got poison, or was undefined. It may **not** move a load *later* past such a write, or
a write *earlier* past such a load: a read followed by the other side's write is defined, and must read what
was there. That is the price of reads that leave no trace, and what it buys is that **a load may be put
anywhere**: one moved out of a branch or a loop never breaks a promise its function or a caller made, and
its value is poison only where nothing needed it.

**Inlining drops the promise** (D2333): the callee's parameters become the caller's values, and nothing says
of them what the callee said. Dropping a promise only removes undefined behaviour and poison, so it is always
sound, and the callee was optimised with its promise before it was inlined. The caller's own promises are
untouched. `noalias` is not part of a function's signature: a `decl` has no body to keep one, a call does
not state one, and two units that disagree about it disagree about nothing (D2332).

A front end emits it where its language gives at least this: C's `restrict` on a parameter (`cmit.md`
§ restrict), a Fortran dummy argument that is neither `POINTER` nor `TARGET`, a Rust `&mut T` to a type
with no interior mutability. Each of those languages forbids more, so each may.

### Reserved promises and attributes

**Decided (Claude, 2026-12-16, D970):** a promise (anything whose breach is undefined behaviour and
which an optimiser may assume) is part of the IR only when its exact statement as an item of the
undefined-behaviour list, its check in the reference interpreter, and the parser, printer and
verifier support exist together. The following are **reserved**: specified, with the spelling they
will have, but not part of the IR, and a parser refuses them. Each enters with its own decision.

| reserved | intended meaning | what the parser says today |
|---|---|---|
| parameter `nonnull` | the pointer is not null (UB item 7). cmit says it with an `assume` before the call (D2631) | `` `,` expected, found `nonnull` `` (after a parameter's type) |
| parameter `align A` | the pointer is a multiple of `A` | `` `,` expected, found `align` `` |
| parameter `deref N` | at least `N` bytes are dereferenceable | `` `,` expected, found `deref` `` |
| parameter `readonly` | the callee does not write through it (UB item 7) | `` `,` expected, found `readonly` `` |
| parameter `nocapture` | the callee does not keep the pointer | `` `,` expected, found `nocapture` `` |
| memory `!class N` | accesses of different classes do not alias; C's type rules would become classes. It needs its UB item before alias rule 4 of D265 can use it | `this character has no meaning here` (at the `!`) |
| function `noreturn` | the function does not return (reaching its return is UB). A front end says it with an `unreachable` after the call, as cmit does (D2634) | on a `func`, `` `{` expected, found `noreturn` ``; on a `decl`, `` `layout`, `global`, `init`, `fini`, `decl` or `func` expected, found `noreturn` `` |
| function `allocates` | a returned pointer is a fresh allocation | the same, at `allocates` |
| function `cold` | the function is rarely run; D269's frequency estimate names it. Not a promise, reserved because unbuilt. (`cc cold` is a different thing and is built: a calling convention) | the same, at `cold` |
| function `denormals(preserve \| flush)` | the function's floating-point denormal mode. Not a promise | the same, at `denormals` |

A front end written from this table gets the refusals above, never a silent drop. The parameter
promises with their interpreter checks were `interpreter.md`'s item 7 as first written (C2); each comes
back as `noalias` did (D2330), with its statement and its check.

## Source locations

Every operation, block and region has a location: a file, line, column and **inlined-at scope** (the
chain of call sites it was inlined through), or the explicit `nowhere` for code with no source
(prologues, compiler-generated copies). There is no "missing" location, so the verifier can insist
that every pass keeps them: an operation that comes out of a pass without one is a verifier error,
naming the pass.

In the text a location follows the operation: `%x = add.wrap %a, %b  #12:7`, with the file taken
from the function's `file`, `#"other.h":3:1` for another file, and `#12:7 in 4` for code inlined
through scope 4.

**Decided (Claude, 2026-12-16, D877):** the scopes are declared in the body, not the header, one
line each after the slots and before the first block: `inlined 2 = @c  #"b.h":7:12 in 1` says scope
2 is the body of `@c`, inlined at that call, whose own location is in scope 1. Scopes are numbered
from 1 in order, and a scope's call is in an earlier scope or none, so the chain of call sites ends;
the parser and the verifier refuse anything else, and an operation in a scope the function does not
declare. A location's scope is part of the interned location, so two copies of one body at two
calls are two locations. The interpreter reports a trap in the innermost inlined function, so a run
says the same before and after inlining (D191). The spec had them in the header; a header line of
twenty scopes is unreadable, and the scopes are body content, made and moved by the passes that
move the body.

An operation that a pass makes from several others (CSE, GVN, if-conversion, a merged store) gets a
**fused** location: the set of the merged operations' locations, an entry of the location arena like
any other. A debugger
or a profiler may show any of them, and a test can check that none was lost. Fusing a location with
itself, or with `nowhere`, gives the location unchanged.

A fused location is written `#{12:7, 14:3, "util.h":3:1 in 2}`: its members in the ordinary
location syntax, separated by commas, inside braces. The printer writes them deduplicated and sorted
by file, line, column and scope; the parser takes any order. A set of one member prints as that
member.

**Decided (Claude, 2026-12-17, D1470):** a fused location is an entry of the function's location
arena like any other, whose members are a range of a per-function pool (`Func.fused`). Its members
are **places** — single locations, never `nowhere`, never fused — at least two, each place once,
sorted by file, line, column and scope. Fusing flattens (a fused location of fused locations lists
their places) and is unbounded: a set holds every place that contributed. Fusing makes nothing new
when the result is one of its operands' sets (fusing with `nowhere`, with itself, with a subset), so
repeated merging of one class does not grow the arena. Fusing any number of locations at once makes at
most one new one (D2472). Two places are compared as places (file,
line, column, scope), not by id.

**Decided (Claude, 2026-12-17, D1472):** "sorted by file" is by the file's **name**, not its index in
the module's table, so printing a module that was read back gives the same text whatever order the
module met its files in; members of the function's own file print without a name and sort by it. The
parser refuses an empty set (`a fused location has at least one member`) and a set inside a set (`a
fused location's members are places, not fused locations`); a member names a declared scope like any
location.

**Decided (Claude, 2026-12-17, D1473):** the verifier checks every fused location of a function, used
or not: at least two members (`location 3 is fused from 1 member; a fused location has at least
two`), all in the pool, none `nowhere`, none missing, none fused, each after the one before (`… does
not sort after member 0: each place once, by file, line, column and scope`). An operation's scope
check and an inlined scope's "called from an earlier scope" check read every member. An error about an
operation at a fused location names its first place.

**The survival check (Decided, Claude, 2026-12-17, D1474, D1475).** In test builds every pass is
checked to keep the places it was given: each place an operation (or an inlined scope's call) held
before the pass is held after it, alone or fused, or the pass **declared** deleting the operation
that held it. A pass declares a deletion with `Func.drop_loc` at the point it deletes: the operation
was dead (unreachable, or after code nothing falls out of), or it was replaced by a value no operation
computes — a constant, a block parameter, an operand. Deletion is told from loss by that declaration
alone: a place gone and undeclared is **lost**, and the pass is refused —
``@f: pass `egraph` lost the source location #12:7: no operation holds it after the pass, and the pass
deleted none there``. The declarations are per pass: a function written again starts with none. The
check runs on the optimiser's validation switch (D1380) — every rewrite the pass manager or the module
phase writes, legalisation, flattening, selection, allocation and the frame pass — so the suites, the
bench's compiles and the fuzzer run it, and a plain `cmit` compile does not.

**Decided (Claude, 2026-12-17, D1477):** inlining keeps a call's place as the inlined scope's call
(`inlined 2 = @c  #7:12`), which the survival check counts as held — MLIR's `callsite(callee at
caller)` chain, stored once per scope rather than in every location. A fused location of the callee
is fused again from its places in the new scope. **Decided (Claude, 2026-12-24, D2474):** a body brings at most 64
locations, members and scopes for each of its operations and one more. Past that it brings only what its
operations name, and past that still, the first place of each and the scopes it was inlined through, so
chains of calls that fold away do not double the tables at each level.

**Decided (Claude, 2026-12-17, D1476):** in an e-graph session a class's location is the fusion of the
locations of every operation that became one of its nodes — a hash-cons hit, a union, a redundant load
or pinned operation found again — and the operation elaboration writes for the class carries it. A
class nothing writes (folded to a constant, rewritten to an operand) is declared deleted; a skeleton
operation that reads a class only through a leaf carries the leaf's places with its own. A machine
node holds the places of every node its form's pattern matched.

**Decided (Claude, 2026-12-17, D1478):** legalisation gives each operation of an expansion the location
of the operation it expands; it declares deleted an unreached block and an operation it rewrites to no
operation. Promotion declares deleted the access it replaces by a value and the code after a block's
end; rotation's guard `yield` and latch `break` leave in the stead of the top test's `break`, and fuse
its place with their own.

**Decided (Claude, 2026-12-17, D1479):** selection gives each MIR instruction its IR operation's
location, fused with the location of every operation the instruction folds (an address, an offset,
a shift amount). A trap block is shared by the checks at one source position — the file, line and
column of the first place of the check's own location — and its `brk` holds every
sharing check's location fused. An IR operation selected as no instruction, and a block the walk never
reaches, are declared deleted.

**Variable locations** (what DWARF and the debugger see for a source variable) are a **side table**,
not operations. A function has a table of source variables (name, type or layout, scope) and a list
of **bindings**: from a point in the effect skeleton, variable 3 is `%v` (or a constant, a slot, or a
short expression over values, when the value was optimised into another form). Bindings have no
effects, count toward no heuristic, and are not uses; the skeleton's value-replacement routine
rewrites them, and a deleted value's binding is salvaged to an expression or marked optimised out.
The text prints a binding on its own line at its position, `dbg var 3 = %v`, and the parser attaches
it to the table. So a module compiled with and without debug information gives the same code bytes,
and a test checks it.

**Decided (Claude, 2026-12-10, D21):** locations on every operation, and `nowhere` instead of
absence. **Decided (user, 2026-12-10):** fused locations (`design.md § What EMIT takes from MLIR`).
**Decided (Claude, 2026-12-10, D22):** the text form of a fused location above; built, with the
survival check it promised, by D1470–D1480. **Decided (Claude,
2026-12-10, D23):** variable locations as a side table of bindings, built with DWARF.

## Storage

In memory a module is a set of arenas, and every entity is a typed index into one:

| ID | arena |
|---|---|
| `TypeId`, `LayoutId`, `ConstId` | the module's interning tables |
| `GlobalId`, `FuncId`, `SigId` | the module |
| `BlockId`, `InstId`, `ValueId`, `RegionId`, `SlotId`, `LocId` | the function |

An operation is a fixed-size record — opcode, flags (mode, effects, environment), a range in the
function's operand pool, a range of results, its child regions, its location. A value records its
definition (block parameter, operation result, or constant) and its type. Use lists are computed on
demand into dense arrays. A function owns all of its arenas, so functions are independent: they can
be compiled on separate threads.

A function's **cache key** cannot be its arenas' bytes alone: an index such as a `TypeId` means
nothing outside the module that numbered it. The key hashes the function's operations with every
module entity they reach replaced by that entity's *contents* (types, layouts, constants,
signatures, the names and attributes of globals and callees), plus the target, its features and
ABI, the options that affect code, and EMIT's own version. Output is independent of the order in
which functions are compiled: two builds that compile them in different orders, or on different
numbers of threads, write identical object bytes, and a test checks it.

## Text form

- The first line is `emit <version>`. The IR's version is one integer, raised whenever the meaning of
  any existing text changes; a reader refuses a version it does not know.
- Sigils: `%value`, `^block`, `@global`, `$slot`, `'label`, `#location`. Comments are `//`.
- An operation's result types are written where the operands do not determine them (`load`, `call`,
  conversions, constants); elsewhere they are inferred, and the printer omits them.
- Names are for people: the printer keeps the front end's names where it has them, and numbers the
  rest (`%7`, `^3`); two equal names become `%t`, `%t.1`. A parsed module prints back as the same
  text. The names the printer made up are not kept as front-end names: a name of digits alone is
  read as unnamed, and `t.1` as `t` when `t` is already a name in the same namespace.
- A use may come before its definition: a plain block may be printed before a block that dominates
  it, and a value or block it names is resolved once the whole function has been read.
- A float operation's environment is written `.<round>.<exceptions>` then its assumptions and
  permissions; either half of the default `rne ignore` may be left out, and the printer writes both
  halves or neither. Every dot is followed by one of those words, so `fadd.` and `fadd.nnan..ninf`
  are refused for their empty part.
- A `break` or `continue` without a label goes to the innermost enclosing region it may leave. The
  printer writes a label whenever the region has one, and numbers an unnamed region (`'0`) only when
  a jump that is not to the innermost one reaches it.
- A location follows its operation (`#12:7`); code with no source location has no `#`.
- **Lines.** Each top-level item (`global`, `decl`, `func`), slot, block label and statement starts
  its own line. The rest of a line belongs to the thing that starts it: `ret`, `yield`, `break` and
  `continue` take their operands, a jump its label, and an operation its location only from their own
  line, so a second statement on the line would be read as one of those (`ret %a %b = …`). Only a
  comment and a closing `}` may follow a statement on its line. Spaces, tabs and carriage returns
  are otherwise interchangeable, and the printer writes four spaces per depth.
- **Decimal numbers.** No decimal number of two digits or more starts with `0` — a literal, a
  type's width (`i8`, never `i08`), an address space (`ptr(0)`, never `ptr(00)`), a lane count, an
  alignment, a slot's size, a switch case, a location's line and column, the version. C reads `010`
  as eight, so a text that reads it as ten would mislead, and a canonical form needs no second
  spelling. `0`, `-0` and `0.5` are single zeros; the digits after `0x` may have leading zeros (a
  float's bits are written with every digit), and so may an exponent (`1e05`).
- **Integer literals** are decimal at any width (`i128 340282366920938463463374607431768211455`) or
  `0x` hex, and a literal of `iN` ranges from the signed minimum −2ᴺ⁻¹ to the unsigned maximum
  2ᴺ − 1: a constant has no signedness, so `i8 255`, `i8 -1` and `i8 0xff` are one constant. The
  printer writes decimal up to 64 bits, negative when the top bit is set (`i8 -1`), `i1` as `0` or
  `1`, and hex above 64 bits, where decimal would be long and hard to check against the bits.
- A `func` and a `decl` write the same attributes after the signature, each only when it is not the
  default: linkage, `used` (a `func` only), `effects(…)`, then `file "name"`. A declaration's file says where the front end
  saw it (a header), so a round trip keeps it as it keeps a definition's.
- **Float literals.** A finite `f32` or `f64` is written in decimal, as the fewest digits that read
  back to the same bits (`0.1`, `-1.5`, `16777216`). Where it is strictly shorter, the printer writes
  the exponent form `d.ddde<N>`: one digit before the point, the rest after it (no point when there is
  one digit), a lowercase `e`, a `-` only for a negative exponent, and no `+` or leading zero in it.
  So `1e3`, `1e-3`, `5e-324`, `1.7976931348623157e308`, but `100` and `0.01`, where the two tie. Without
  an exponent the ends of a format would be hundreds of digits long, and writing them as bits instead
  would make the most-checked constants the least readable. The reader takes any decimal spelling
  (`1E+3`, `1000.0`, `0.1e4`) and rounds it correctly. An infinity or NaN, and every `f16`, `bf16` and
  `f128` (which have no decimal reader), is written as its bits in hex with every digit
  (`f32 0x7fc00000`); a finite `f32` or `f64` may be written as its bits too, and prints back in decimal.

A binary form, for caching and for handing IR between processes, carries the same version. It is a
little-endian, sectioned file: a header (magic `EMIT`, the version, the target), a string table, the
module's interning tables (types, layouts, constants, signatures), the globals, then one
length-prefixed section per function, each decodable on its own, so functions load lazily, decode
in parallel and cache one by one. Integers are LEB128, and every reference is an index into a table,
never a file offset. Text → binary → text round-trips exactly, and one module always gives the same
bytes.

**Decided (Claude, 2026-12-10, D24):** the binary form's layout above, built when caching or handing
IR between processes is.

## The verifier

The verifier checks, for a module:

- every value is defined once, and every use is dominated by its definition (regions included);
- every operation's operand and result types match its opcode's rule, and its mode suffixes are
  complete (an `add` without a mode is an error, not a default);
- every plain block ends with exactly one terminator, and every region with a region terminator;
  branches stay within their region; `break` and `continue` name an enclosing region whose result
  types match;
- block arguments match block parameters in number and type;
- weights are one for each way out of an operation with two or more, and not all 0;
- calls match their signatures; `byval` and `sret` operands are pointers;
- an operation's recorded effects are its opcode's (or its callee's) — a pass may not drop an effect;
- every operation has a location or `nowhere`;
- alignments are powers of two; integer widths are within range; layouts are well formed;
- use lists, when present, agree with the operations.

It reports every error it finds, each with the function, the operation and its location.

## Deferred, collected

No question on this page is open. These are decided in shape and built, or revisited, when their
trigger arrives (`decisions.md` gives each one's reasons):

1. Scalable vectors (D11): when an SVE or RISC-V V target is started.
2. `f80` (D10): when an x86 target is started.
3. Exceptions and unwinding (D20): when the first front end that unwinds is lowered, or a Windows
   target (funclets) is started.
4. Variable locations (D23): with DWARF (`aarch64.md`, D45).
5. Region-based dataflow, RVSDG (D7): not the IR's form; revisited if the e-graph mid-end meets a
   memory optimisation that the effect skeleton plus a derived state view cannot do. The effect
   classes are chosen so that a stricter form could still be added without changing what any
   operation means.
6. The binary form (D24): when caching or handing IR between processes is built.
7. `syncscope` (D18): when a GPU or other multi-scope target is started.
8. A complex marker on a `byval`/`sret` layout (D74): when an x86-64 target is started. Its SysV
   convention passes `long double _Complex` (class COMPLEX_X87) unlike a struct of two
   `long double`s.
