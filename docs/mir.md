# EMIT MIR — specification

MIR is EMIT's machine-level form: one function's code as a target's own instructions, from the
moment they are selected until they are encoded as bytes. This page defines what MIR holds, the
stages it passes through, and the passes that move it from one stage to the next. The IR is on
[`ir.md`](ir.md); AArch64, the first target, is on [`aarch64.md`](aarch64.md).

Every section ends with what is **decided**: by the user, or by Claude under the user's delegation
of 2026-12-10, cited as `D<n>` from the decision log, [`decisions.md`](decisions.md).

## Overview

```
IR (verified)
  │  legalise     — IR to IR: only types and operations the target can hold
  │  flatten      — structured regions become plain blocks (targets that do not want them)
  │  select       — IR to MIR: target instructions on virtual registers, still SSA
  ▼
MIR, stage "selected"
  │  allocate     — spill, assign physical registers, leave SSA
  ▼
MIR, stage "allocated"
  │  frame        — stack slots get offsets; prologue, epilogue, callee-saved registers
  │  peephole · schedule (optional)
  ▼
MIR, stage "final"
  │  encode       — bytes and fixups, branch relaxation
  ▼
object file (Mach-O, ELF)
```

One data structure serves every stage; a function records the stage it is in, and the verifier knows
what each stage permits. There is no third representation between selection and encoding.

**Every compile checks itself** (D194–D196). The object path verifies the IR it is handed, and after
each stage runs that stage's checkers before the next stage reads its code: legalised IR — the IR
verifier, then the legality checker; flattened IR — the IR verifier; selected MIR — the MIR verifier;
allocated MIR — the MIR verifier, then the allocation checker; final MIR — the MIR verifier, the final
register checker, then the frame checker. The first checker to refuse stops compilation with an
internal error naming the checker, the stage and each function's lines. `CodegenOptions.verify`
(`cmit --no-verify`) turns them off; they are on by default.

**MIR is not a second container.** The IR and MIR share one function skeleton (`design.md § What
EMIT takes from MLIR`): arenas and typed IDs, blocks with parameters, regions, locations, use
lists, and the frameworks for printing, parsing, verifying and running passes. MIR is a **level**
of that skeleton. It supplies the target's operation set, the operand kinds below, and the
verifier rules for each stage. Selection rewrites a function from the IR level to the target's
level. It does not copy it into a different structure, so block identities, region nesting and
every location carry through, and SSA reaches the allocator unchanged.

A level is a **type parameter** of the skeleton: `Func[L]`, over a level trait that supplies the
operation type, its descriptor, the operand kinds and the verifier rules. The IR is
`Func[IrLevel]` (`Function` for short); AArch64's MIR is `Func[A64]`. The IR and every target's MIR
are therefore separate types, code over the skeleton is monomorphised with no dispatch, and each
target owns its operation type in its own module; no enum holds every target's opcodes.

The shared back-end passes (allocation, frame layout, branch relaxation, the object writers) are
generic over a `Target` trait whose associated `Level` is the target's MIR level, and are
monomorphised per target; see D129.

The trait, `Level` (`ir/…/level.sysl`), declares four associated types: `Op`, the operation;
`Ty`, what a value is typed by (an IR type, a register class); `Rule`, the descriptor's typing part;
and `Env`, what the level's rules read beside the function (the IR's module). Its members, all
without a receiver, are `desc`, `word`, `ty_text`, and the verifier's two hooks, `refers` and
`check`. The descriptor `OpDesc[R]` is shared: every field but `results` means the same at every
level. Only an operation's `op` and a value's `ty` depend on the level, so every ID (`ValueId`,
`InstId`, `BlockId`, `RegionId`) means the same entity at every level, and selection keeps them. A
non-register operand (an immediate, a condition, a symbol, a frame object) is part of the level's
`Op`, as the IR's alignment, type and slot are, so the operand pool holds only values.

The verifier is shared as a framework (`Checker[L]`): placement, dominance, terminators, operand and
region counts, and targets are checked once for every level, and the level's rules run inside the
same walk. The printer and the parser are still the IR's own; they are split when the MIR text form
is built.

**Decided (user, 2026-12-10):** one shared skeleton for the IR and MIR. **Decided (Claude,
2026-12-10, D4):** a level is a type parameter of it. **Decided (Claude, 2026-12-10, D75, D76):**
the level trait's members, level-independent IDs, and how far the shared frameworks go. **Decided
(Claude, 2026-12-10, D25):** this pipeline, and one MIR level per target for every stage.

## Legalisation

Legalisation is an IR-to-IR pass that runs on a copy of the function the target will compile. After
it, every value has a type the target holds in one register (or a register pair the target names),
and every operation is one the target's selection rules cover. It is written once, driven by the
target's **legality table**:

| what the target cannot hold | what legalisation does |
|---|---|
| an integer narrower than a register (`i1`, `i13`) | **promote**: computed in the next legal width, with an explicit `ext` or mask where the narrower width shows (comparisons, division, shifts right, stores, calls) |
| an integer wider than a register (`i128`, `i1000`) | **expand**: split into register-width limbs; `add` becomes a carry chain, `mul` a schoolbook product of limbs, `div`/`rem` a call into EMIT's runtime |
| a vector narrower than a register | **widen**: pad with poison lanes; an operation that could trap or raise a flag is done a lane at a time, on the vector's own lanes alone (§ Vectors) |
| a vector wider than a register | **split** into registers |
| a vector of an illegal element type, or an operation no vector instruction does | **scalarise** |
| a float type with no hardware (`f32` and `f64` on Bitty8 and the 48K) | **soften**: the integer of its bits, and a call into the runtime per operation (below) |
| an operation with no instruction (`popcnt` on Bitty8, `frem`) | **expand** into other operations, or **call** the runtime |
| an atomic wider than the target's lock-free width | **call** the runtime |
| a `slot` or an `alloca` aligned above what the stack pointer keeps (`slot_align`, 16 on AArch64) | **place** it at an aligned address inside storage that much larger |

Legalisation keeps every operation's effects and location. Because it produces IR, the verifier and
the interpreter both check it: a function legalised for AArch64 still runs in the interpreter and
must give the same results.

**Stack storage aligned above the stack.** Let S be the table's `slot_align`, the alignment the stack
pointer always has, and A what a slot asks for. The slots of a function with A > S share one slot of
alignment S, `$aligned`, sorted by alignment and then size and A − S bytes larger than they need (A the
largest). The entry computes `ptr.with_addr %p, (ptr.addr %p + (A − S)) & −A` once, and each slot is a
`ptr.add` from it. One that some `slot.end` names is instead alone in storage of its own, aligned the same way, so
that its end stays (**Decided (Claude, 2026-12-25, D2656)**). An `alloca` with A > S allocates A − S bytes more and answers the aligned address the
same way; a size too near the top of the address space for that is clamped, never wrapped, so it fails
where the original would. A size narrower than an address is zero-extended first. The result is ordinary
IR: the interpreter runs it, and no target writes anything for it. A table whose `slot_align` is 0 places
nothing, and its frame pass refuses what it cannot align. **Decided (Claude, 2026-12-24, D2553).**

The runtime calls use the established names wherever a routine with the same meaning exists:
compiler-rt's and libgcc's (`__udivti3`, `__addtf3`) and the `__atomic_*` generic ABI, so a wide
atomic shares its lock with C code touching the same object. Where the platform's libraries already
supply a routine (Darwin's compiler-rt builtins, through the `clang` driver), EMIT calls theirs;
`emitrt` supplies only what is missing, and its routines with no counterpart (division of any width
over N limbs) are named `__emitrt_…`.

**Decided (Claude, 2026-12-10, D26):** legalisation as IR-to-IR, driven by a table, widening that
never traps; EMIT's own runtime library (`emitrt`, in sysl and assembly, shipped with EMIT) for the
calls. **Decided (Claude, 2026-12-10, D27):** the established symbol names, as above.

The pass is the member `legal/` (module `org.emitcode.legal`). It covers integers, pointers and the
float formats the table lists, and vectors of them; a float format the table does not list is refused by
name (`the pass legalises integers, pointers, f32 and f64; f128 is outside it`) until its row of
the table exists.

**Carry chains.** A table row, `add with a carry`, lists the widths at which a register adds and subtracts
with a carry in. Where it lists the limb's, a wide `add`, `sub`, `neg` and order, and the sums inside a
wide product, are links (`ir.md` § Carry chains): `add.flag.u`, then `add.carry.flag.u` for each further
limb, the top one in the operation's own mode, so its overflow is that link's. Bottom limbs that add 0
pass through and the chain starts above them. An order's equal limbs (one value, or both 0) are no link,
and at the top they end the chain below them, in the unsigned order: two zero-extended values compare as
their low limbs do. Where the row does not list it, each link is written out: two adds,
and an `or` of their carries. A wide operation in a `poison` mode gives the wrapped value, which is one of
the values poison may be, and computes no overflow. **Decided (Claude, 2026-12-24, D2537, D2540).**

**The high half of a product.** A table row, `mul.high`, lists the widths at which an instruction gives it.
Where it lists the limb's, each limb product of a wide `mul` is `mul` and `mul.high.u`, and the product of two
operands that are each one limb extended the same way is that one pair, signed or unsigned. Elsewhere the
high half is a shift of the product at twice the width, where that is one instruction, or is made from the
products of halves. **Decided (Claude, 2026-12-25, D2603).**

#### Division by a constant

A division or remainder at a register's width, up to 64 bits, by a constant that is not 0, 1 or, signed, −1
is a multiplication where the table has the `mul.high` row. **Decided (Claude, 2026-12-25, D2604, D2605).**

- **A power of two** is a shift, or for the remainder an `and`; signed, 2ᵏ − 1 is first added to a negative
  dividend, so the shift goes towards zero.
- **Any other d** has the least p for which m = ⌈2ⁿ⁺ᵖ/d⌉ is close enough: m·d − 2ⁿ⁺ᵖ ≤ 2ᵖ for unsigned
  dividends, ≤ 2ᵖ⁺¹ for signed ones, whose magnitude has a bit less. Then ⌊m·x/2ⁿ⁺ᵖ⌋ is ⌊x/d⌋ for every
  x ≥ 0, and one less than the quotient for every x < 0. An unsigned m may need n + 1 bits: an even d is
  then divided by its power of two first, which spares that bit, and an odd one adds x to the high half in
  a sum that cannot carry.
- **The remainder** is x − q·d.

What makes a constant special is that the division can neither trap nor be poison, so both modes give the same
code and no check is left. The bound is the theorem's hypothesis, and the choice of m and p is by that bound
alone, so the tests check it against division itself: every divisor and dividend up to 8 bits, and the edges at
16, 32 and 64.

**Softening.** A table may instead list float formats it computes in software (`soft.formats`: 32 and
64 on Bitty8 and the 48K, 32 alone on Bitty8 under `-mdouble=32`). A step of its own, `soften`, runs
before the type step and rewrites every function so that a value of such a format is the integer of
its width, with the same bits: constants keep their bits, loads, stores, `select`, block arguments,
calls, returns and `bitcast`s move the integer, `fneg` and `fabs` flip and clear its sign bit, and every
other operation is a call. The arithmetic rows' routines are called as above (`__addsf3`). A
comparison is one or two integer tests of the answers of the table's comparison routines, each stated
by what it answers for less, equal, greater and unordered, and the tests are found by search, not
written per predicate (`ole` on Bitty8 is `__cmpsf2 slt 1`; `ueq` on the 48K is `__lesf2 ne -1 and
__gesf2 ne 1`). A conversion calls the routine the table names for its two types, the narrowest that
holds the integer (libgcc's names: `__extendsfdf2`, `__fixunsdfsi`, `__floatdisf`); `ftoi` is softened
in `poison` mode only. The software keeps no floating-point environment: an operation that observes
it, or one that rounds under a static mode other than `rne`, is refused by name. The type step then
holds the integers as it holds any (`f64` is four `i16` limbs on Bitty8), so a soft-float convention
passes a float exactly as it passes the integer. A table that softens nothing never runs the step
(**Decided (Claude, 2026-12-17, D1400–D1405)**).

**Floats.** The table lists the float widths the target computes in a register (`floats`: 32 and 64
on AArch64). A value of a listed format is legal as it is, so every float operation is copied
untouched, with its environment, but these:

- **An operation its row has no instruction for** at its format is a call of the row's routine of
  that format: `frem` is the C library's `fmod` (`fmodf` for `f32`), declared as the runtime divisions
  are and refused by name where the module declares it with another signature. Its operands are frozen
  first: a poison operand gives poison in the original, and a call must not be handed one. A row with
  no routine of the format refuses the operation by name (`<target> has no instruction, routine or
  expansion for fadd on f32`); a float row never expands, and a comparison's or a conversion's row
  names no routine, since the table states no contract for one (**Decided (Claude, 2026-12-17,
  D1213)**).
- **`ftoi` to an integer narrower than a register** (a condition among them) is the conversion to
  the register's width in the same mode, then the narrow type's limits: `sat` clamps to them with
  `min`/`max`; `trap` re-raises the trap by the same operation on a NaN exactly when the register's
  value is outside them, so its kind, name and place survive; `poison` adds nothing. Under `nnan` or
  `ninf` the register's conversion may be poison where the original is poison too, so the limits are
  judged on a frozen value and only for a finite operand. Observed (and not `trap`), the flags are
  read before the conversion and, where the value is outside the narrow type, written back with
  invalid added, so the narrow conversion raises what IR says it does (**Decided (Claude, 2026-12-12,
  D549)**).
- **`itof` from an integer narrower than a register** extends it first, by the conversion's sign.
- **An operation that rounds in a static mode** is legal as it stands, so what runs on legal IR still sees
  one pure operation; the mode is set later (§ Rounding modes, D2752). `rna`, which no environment holds, is
  refused by name on a target whose table says no instruction names a mode (AArch64), and by `legal_errors`.

Selection therefore converts only between a float register and a 32- or 64-bit one. **Decided
(Claude, 2026-12-12, D360, D361).** `ftoi` to and `itof` from an integer wider than a register call
the table's conversion routines (`wide_convs`: compiler-rt's `__fixdfti`, `__floattidf` and their kin
on A64), `ftoi` handing the routine only an operand in range and making the mode's out-of-range value
around the call (**Decided (Claude, 2026-12-18, D1783)**). A routine rounds to nearest and raises no
flag, so where the environment is observed, `itof` rounds otherwise, or the table has no routine, an
integer of two limbs converts **through one limb** and calls nothing (**Decided (Claude, 2026-12-23,
D2425, D2426)**):

- `itof` shifts the integer left until its top limb has no spare sign bit, ors 1 into that limb where
  any bit below it is set, converts the limb, and multiplies by the power of two the shift took away.
  The limb keeps at least two bits below the significand, so the one conversion rounds as the whole
  integer does, in whatever mode; the product is exact, or overflows where the whole conversion does.
- `ftoi` makes one conversion to an unsigned limb raise every flag. It is given the operand's magnitude
  below 2^l (inexact for a dropped fraction), zero for a larger magnitude in range (an integer already,
  built from its bits by shifts), and the operand itself out of range (invalid, as no limb holds it).
  Every other step works on the bits and raises nothing.

It needs a register of the float's width, whose limb then has room under the significand, which
holds for `f32` and `f64` on a 64-bit limb and `f32` on a 32-bit one. Any other conversion in such an
environment is refused by the name of the routine it would call, and one with no routine for having
none. A volatile
access of exactly two limbs aligned to its size is the relaxed `.pair` access, one `ldp`/`stp` on A64
(**Decided (Claude, 2026-12-18, D1782)**). Its rules:

- **The table is data** (`LegalTable`): register widths (the widest is the limb), the widths one
  access moves, whether `i1` is a condition, the conventions the target names, and a **row per
  operation family** (D997): `mul`, `div`/`rem`, a shift by a variable, a shift by a constant, `clz`,
  `ctz`, `popcnt`, and each float operation. A row is the widths an instruction covers (an instruction
  being whatever selection covers in one form, which may be several machine instructions, D1215); the
  routines above them by ascending width, each a name per operation of the family and the name of the
  convention it is called by, the IR call being a plain call of that signature (D1202); whether an
  expansion covers the rest; and, for a shift by a constant, its steps (the amounts one instruction
  shifts by at a width, D1206). A width takes the narrowest instruction or routine at least as wide (a
  float format only its own), an instruction where the two tie, then the expansion, then nothing
  (D1200). `table_errors` checks a table before the pass reads it — two rows for a family, an
  instruction off the registers, routines out of order or at a width neither a register nor whole
  limbs, a wrong count of names, a convention the target does not define, steps off the shift by a
  constant or without 1, a float row that expands, a register width nothing covers — and the pass
  refuses a table with any (`the table: …`, D1203). AArch64's rows: every integer family an
  instruction at 32 and 64 bits and expanded above; division compiler-rt's at 128 bits; every float
  operation an instruction at `f32` and `f64` but `frem`. Rewrites are a pattern table keyed by an
  operation's family and the class of the type it is judged by, one pattern a key; the engine is
  shared with selection and peepholes. **Decided (Claude, 2026-12-10, D100; 2026-12-17, D1200–D1203,
  D1210).**
- **Two steps** (D1201). The first legalises the types as above, reading the rows wherever an
  expansion would call a routine (a product or a shift of two or more limbs, a division). The second
  runs only on a function holding an operation of a family at a register's width that its row has no
  instruction for, and leaves the types as they are: the operation is done on a wider register's
  instruction (operands extended by the operation's sign, the result narrowed; a shift's amount taken
  below the narrow width first), by the row's routine on the operands frozen, by the steps of a
  shift by a constant (largest first), or by the expansion — `popcnt` the sum of bit fields with no
  multiplication, `clz` the `popcnt` of the zeros a smear leaves, `ctz` the `popcnt` of the trailing
  zeros made ones, or the width less the `clz` of them where `clz` is an instruction (D1207). A
  product that overflows (`trap`, `flag`) is the full product at twice the width, by an instruction or
  a routine there, judged against its own extension; with nothing there it is refused (D1205). A raise
  — a `trap` operation whose results are unused — stays at its width, and selection owes its
  test-and-trap form (D1204). A shift's amount below its width must fit the one limb it is held in
  (D1214). `legal_errors` checks that every such operation left is an instruction's, or a raise.
- **Promotion** leaves the bits above the width unspecified; an operation that reads them extends
  first, and a narrow overflow is checked with the operands at the top of the register. **Decided
  (Claude, 2026-12-10, D96).** Expansion uses limbs of the widest register (64 bits on AArch64, 16 on
  Bitty8), least significant first, the top limb's
  spare bits unspecified the same way. **Decided (Claude, 2026-12-10, D97).**
- **Calls and returns** pass a promoted value zero-extended and an expanded one with its top limb
  zero-extended; a receiver assumes neither until the IR's `zext`/`sext` marks say so. **Decided
  (Claude, 2026-12-10, D98).** Signatures keep their attributes: `byval`/`sret` stay, a promoted
  `i8 sext` becomes `i32 sext from i8`, and a `sext` value crosses sign-extended. **Decided
  (Claude, 2026-12-10, D125).** A limb says which limb of which integer it is (`i64 limb 0 of
  i100`), and an expanded value's `sext`/`zext` is not kept. **Decided (Claude, 2026-12-18,
  D1760).**
- **Division** at a width its row gives a routine (65 to 128 bits on AArch64) calls it with each
  operand as limbs, after the
  zero divisor and MIN / −1 are checked and the operands frozen, so the routine never sees what it
  leaves undefined (D95). Wider division is not a call into `emitrt` but a shift-and-subtract `loop`
  over the limbs, which needs no runtime and suits a target with no divide at all; when `emitrt`
  ships an N-limb routine, the table moves wide division to it. **Decided (Claude, 2026-12-10,
  D95, D99).** This replaces "`div`/`rem` a call into EMIT's runtime" in the table above for widths
  above 128 bits.
- **After legalisation** every value is a register's width (`i32`, `i64` on AArch64; `i8` and `i16`
  on Bitty8), a pointer or a condition `i1`, with any other width one access moves only as a load
  feeding `ext` or a `trunc.wrap` feeding a store or a fill; `legal_errors` checks it. A `volatile`
  access the table cannot move in one is refused, since a volatile access is one access; a wide
  length saturates. **Decided (Claude, 2026-12-10, D101; the register widths 2026-12-17, D1210).**

### Vectors

The vector step is legalisation's first (`legal/…/vector.sysl`), and runs only on a module that has a vector
type. Two entries of the table drive it: `vec_bits`, the width of the target's one vector register or 0, and
`vec_abi`, how C passes a vector. With a register, these vector types are legal, and nothing else is:

- **a register**, `<k x T>` of exactly that width, `T` an `i8`, `i16`, `i32`, `i64` or a float of 32 or 64
  bits the target computes. A vector of `n` lanes is ⌈n/k⌉ registers, the lanes past its own poison;
- **a mask**, `<k x i1>` for each such `k`: a register whose lanes are all ones or all zeros. `k` alone says
  how wide its lanes are. A mask passed on, to a block, a call or a return, is its lanes as `i1`s;
- **a carrier**, two lanes or more in 32 or 64 bits, which is only loaded, stored, passed, and widened to a
  register or cut from one, by a `vec.shuffle` that moves no lane. So a short vector's access touches its own
  bytes and no more.

Every other lane type (`i1`, `i128`, `i24`), and every vector where the table has no register, is held as its
lanes, and the steps after this one see scalars only. Bitty8 and the 48K run vectors so, with no code of
their own.

**An operation is done to whole registers** where an instruction does it: wrapping `add`, `sub`, `neg`, and
`mul` up to 32 bits; the bitwise ones; the shifts in `poison` mode; every `cmp`; `fadd`, `fsub`, `fmul`, `fdiv`
and `fsqrt` in an environment not observed; `fneg` and `fabs`; the five ordered `fcmp`s, which the other nine
are made of; `select` by a mask; and `ext` and `trunc` between lanes of 8 to 64 bits, to twice or half the width at a
time. Those are made of three shuffles of two registers, the only ones that are legal: their low halves lane by
lane, their high halves, and every other lane of both (`vec_perm`, D2566). **Any other is done a lane at a
time**, on the vector's own lanes only: division, a `trap` mode, 64-bit `mul`, conversions to and from floats. That is why nothing pads with a neutral value (this
page once asked for one): a padding lane is never computed where it could be seen.

A lane named by a constant is one `vec.extract` or `vec.insert`. One named by a value goes through a slot of
the frame, its index kept within the slot, since a lane past the last is poison and not an access.

`legal_errors` refuses a vector that is none of the three shapes and an operation outside the list.
**Decided (Claude, 2026-12-24, D2505).**

## Rounding modes

**Decided (Claude, 2026-12-25, D2752, D2753).** A machine whose instructions round by a control register
(AArch64's `FPCR`) needs an operation's static mode to be in that register when it runs. `backend/modes.sysl`
writes the changes, over legal and flat IR, just before selection; a target whose table names a mode on the
instruction skips it. Afterwards every operation that rounds is `dyn` or `rne ignore`.

- **What an operation asks.** One in `rup`, `rdn` or `rtz`, or in `rne observe`, needs its mode. One in `dyn`
  or `rne ignore`, `fenv.round`, `fenv.set.round`, a call, a tail call, a return and a floating `rmw` need the
  **ambient** mode, the program's own. Anything else runs in either.
- **Inside a block** a change is written just before the first operation that needs it, so neighbours of one mode share
  one change, with whatever asks for nothing between them.
- **Between blocks** the ends of blocks that branches join must agree on a mode: a *join*. For each mode the
  joins that hold it are the smaller side of a minimum cut between the blocks that need it and those that need
  another, a block's cost being 8 to the depth of its loops. A loop that needs one mode has it set
  before it and put back after it; one whose body calls does not.
- **The mode put back** is the one read where the ambient mode was left: the value itself where one place leaves it
  on every path in, and a stack slot where several do.
- **The flags** are not touched: a change of mode raises nothing, and no operation moves.

## Selection

Selection turns legal IR into MIR on virtual registers.

- **Rules are data.** A target's selection rules are a list of `pattern → template` pairs written as
  sysl values: the pattern is a tree of IR operations with predicates on constants and types; the
  template is a sequence of target instructions with the pattern's leaves as operands.
- **Trees are cut at the effect skeleton.** A pure operation whose single use is in the same block may
  fold into its user's pattern; an operation with several uses, or with effects, is a tree root. A
  load may fold into an instruction only if no effectful operation sits between them.
- **Matching is cost-based.** Each rule has a cost from the target's model; the matcher picks the
  cheapest cover of each tree by dynamic programming (bottom-up rewriting, as BURS does), not by first
  match.
- **Every rule can be proved.** A rule's pattern has IR semantics and its template has the target's
  instruction semantics, so `sysl prove` can check that they agree for every input, poison included.
  Unproved rules are allowed while a target is young, and the target's report says how many there are.
- **Calls, returns, block parameters and switches** are selected by code in the target, not rules:
  they follow the calling convention and need the whole function's context.

After selection, a MIR function has no poison and no `freeze`: a register always holds some value, so
`freeze` becomes a plain use of its operand. That is sound only if **an operation in a `poison` mode
is selected to code that cannot trap**: where the IR lets a program continue past a poison result,
the machine must too. On AArch64 `sdiv`/`udiv` never trap, so `div.s.poison` is one instruction; on a
target whose divide traps (x86's `idiv`), the rule for `div.*.poison` must guard the divisor. Every
target's rule set is tested with a poison-mode divide by zero whose result is unused, and one whose
result is frozen and printed.

**As built (member `a64/`, module `org.emitcode.a64`).** `flatten` (`legal/`) runs after
legalisation, an IR pass the interpreter checks, so selection takes plain blocks and refuses an
operation with regions. Selection gives each operation to the one rule its key names (family and
class of the type it is judged by) on legalisation's engine. A pure operation used once in its own
block waits for its user, which folds it (a comparison into `b.cond`/`csel`, an `addr` or a
`ptr.add` into an address, a constant into an immediate, an identity into its operand) or asks for its
value. Selection makes a new `Func[A64]`: IDs are new, the location table is copied, and every
instruction has its IR operation's location. **Decided (Claude, 2026-12-17, D1471):** the copy is
the whole of the function's source positions — its locations, its pool of fused-location members and
its inlined scopes — so MIR prints and holds what the IR did (`#{2:5, 7:3 in 1}`), and the object
writer reads a fused location as the IR does. An instruction that covers several IR operations holds
their locations fused, and the survival check runs after selection, allocation and the frame pass
(D1479, `ir.md` § Source locations). Poison constants are made as zero, `freeze` is its
operand's register, a `poison` mode is the `wrap` instruction. What legal IR may contain that no rule
covers is refused by name (`@f: frem: …`, `tail call`). Selected MIR runs in an interpreter over its virtual registers, against the
IR's interpreter, on edge values. **Decided (Claude, 2026-12-10, D120):** one rule per key, folding at
the user, BURS covering and proved rules deferred until two rules compete for one tree; this
supersedes the covering part of D28. **Decided (Claude, 2026-12-10, D121):** flattening as an IR pass;
selection keeps locations, not IDs — "block identities carry through" in § Overview no longer holds.
**Decided (Claude, 2026-12-10, D122):** poison as above. **Decided (Claude, 2026-12-10, D128):** the MIR
interpreter as selection's oracle.

**Decided (Claude, 2026-12-10, D28):** rules as data, BURS-style cost covering per tree, proof as
the target's quality measure (the covering superseded by D120). **Decided (Claude, 2026-12-10, D29):** selection does not move to
e-graph extraction over the whole function for now, but a rule's pattern is written over IR
operations and their descriptors, never over tree-only structure, so the same rules could drive
extraction later; revisited once the e-graph mid-end exists and tree cuts at multi-use values are
measured to cost code. **Decided (Claude, 2026-12-11, D258):** that design is
[`optimizer.md`](optimizer.md) `§ Selection is extraction`: at `-O1` and above, selection is
extraction over the optimiser's graph with the same rule table, and this section's selector is the
same matcher reading the IR directly at `-O0`. It supersedes D29.

## The MIR data model

A MIR function is the shared skeleton at the target's level. Blocks and instructions keep the
skeleton's IDs (`BlockId`, `InstId`); what the level adds is:

| entity | what it is |
|---|---|
| block (`BlockId`) | a list of instructions, its parameters (virtual registers, while in SSA), its successors |
| instruction (`InstId`) | an opcode from the target's table, a range of operands, a source location |
| virtual register (`VReg`) | a register class and, while in SSA, its one definition (the skeleton's value, typed by a class instead of an IR type) |
| physical register (`PReg`) | an index into the target's register table |
| frame object | a stack slot: size, alignment, and after the frame pass an offset |
| constant-pool entry, jump table | data the function's code refers to, emitted beside it |

An **operand** is one of:

| operand | meaning |
|---|---|
| `def r`, `use r` | a register written or read; `r` is virtual or physical |
| `def.early r` | written before the instruction's uses are read (it may not share their register) |
| `use.tied k` | read and also written: must get the same register as the instruction's def `k` |
| `imm n` | an immediate, checked against the opcode's encoding range |
| `block b` | a branch target |
| `sym s + n` | a global or function plus an offset |
| `frame f + n` | a frame object plus an offset |
| `cond c` | a condition code |

Each opcode's **descriptor** in the target table, of the same shape as an IR opcode's descriptor,
gives its operand kinds and register classes, its
implicit defs and uses (a flags register, a link register), its effects (the IR's effect set:
`reads`, `writes`, `sync`, `traps`, `control`), its latency and cost, and its encoder.

**A call** is one instruction with: its argument registers as uses of physical registers, its result
registers as defs, and a **clobber mask** — the set of physical registers the convention says the
callee may change. Moving arguments into place is ordinary copies before the call.

**The convention is one classifier.** For each signature, the target computes a **boundary
description** once: for every parameter and result, its physical registers, stack offsets, hidden
pointer, and widening; plus the clobber set and the size of the stack argument area. Function entry,
direct calls, indirect calls, returns and tail calls are all lowered from that one description, so
the caller's and the callee's view of a signature cannot disagree. A `tail call` (`ir.md § Calls`)
is checked against the caller's and callee's descriptions before any MIR is made: the callee's stack
arguments fit in the caller's incoming area, the result locations match (an `sret` destination is
the caller's own), and the callee-saved registers are restored before the jump. A tail call that
fails the check is a compile error at its location.

**Pseudo-instructions** every target has: `copy`, `pcopy` (a parallel copy of several registers at
once), `spill`, `reload`, `frame.setup` / `frame.destroy` (around calls that need outgoing stack
space beyond the fixed area), `ret`, `trap`, and `kill` (a value's last use, for liveness).

**Decided (Claude, 2026-12-10, D30):** all of the above. MIR does not copy the IR's arena shape
(`docs/ir.md § Storage`); it is that shape, at another level. **Decided (Claude, 2026-12-10, D118):**
AArch64's level as built: classes `gpr32`/`gpr64` (views of one register) and `fpr32`/`fpr64` (the
`s` and `d` views of a floating-point register, D362); the
descriptor's typing part gives the result's class and the operands'; the flags are implicit state
operands derived from each form's effects (§ SSA in MIR; D118's flags rule is superseded by D1182); the
verifier checks
classes, every immediate's encoding, `arg` placement, and the registers of returns and calls — a
general class in a general register, a floating-point class in `d0`–`d7`.

**Floating point at the A64 level** (D363, D364): one operation per instruction family with its format
a field — `fadd.d`, `fsqrt.s`, `fmadd.d`, `fcmp.d`, `fccmp.d`, `fcsel.d`, `fcvt.d.s`, `scvtf.d.x`,
`fcvtzs.w.d`, `fmov.d 1.5`, `fmov.d xzr`, `fmov.d.x`, `fmov.x.d` — the views named in the assembler's
order, result first. A float is loaded and stored by the integer operations with a float access
(`ldr.d`, `str.s`), so every addressing mode and the frame pass serve it. `fccmp` reads the flags and
leaves flags, so a reader after it is satisfied by the `fcmp` before it. The physical registers are
one numbering: 0–30 `x0`–`x30`, 31 `sp`, 32 `xzr`, 64–95 `v0`–`v31`. The MIR interpreter computes each
float instruction as the architecture defines it, its NaNs included (D366), and the differential
tests hold its results to the IR interpreter's bit for bit, except that an arithmetic NaN agrees
with any quiet NaN.

## SSA in MIR, and register allocation

MIR stays in SSA from selection until allocation, with block parameters as in the IR. The allocator
is SSA-based, in the decoupled style of Hack, Braun and others:

1. **Spill** first. Walk each block with the next-use distance of every live value (Braun and Hack's
   MIN-based spiller), so that at no point do more values live in a class than it has registers.
   Spills and reloads are inserted as SSA values; reloads may be rematerialised (constants, frame
   addresses) instead of loaded. Which values are live where is found by following each read back to
   its definition, so a value read only in its own block costs nothing in the others (D2658).
2. **Assign**. With pressure at most k everywhere, the SSA interference graph is chordal: walking the
   dominator tree in order and giving each definition a free register never fails. No graph is built.
3. **Coalesce**. Affinities (a copy's two sides, a block argument and its parameter, tied operands,
   precoloured call and return registers) are honoured by choosing among free registers, then
   improved by recolouring within the k-colourable space.
4. **Leave SSA**. Each branch's block arguments become a parallel copy on the edge, among registers and
   spill slots, sequenced with a scratch register only where the copies form a cycle; a critical edge
   is split where it has something to move.

The chordal argument holds for one unconstrained class. A real target adds constraints, and the
allocator makes each one explicit **before** assignment, so the greedy walk never meets a demand
it cannot satisfy:

- **Pressure is counted in register units**, not values: a value occupies the units of the register
  it needs (an `i128` in a `gpr` pair takes two; on AArch64 `w`/`x` and `b`/`h`/`s`/`d`/`q` are views
  of one register and take one unit). At each instruction, pressure counts the units of everything
  live plus what its defs and early-clobbers need.
- **Precoloured operands** (call arguments and results, fixed-register instructions) and **tied
  operands** are isolated by copies inserted at the instruction, so the constrained value is a
  short-lived copy and the original keeps its freedom; coalescing removes the copies that turn out
  unnecessary.
- **Calls clobber by unit, and partially**: on Darwin `v8`–`v15` keep only their low 64 bits across a
  call, so a 128-bit vector live across a call is clobbered like a scratch register and must be in
  memory or a different register; the spiller sees the call's clobber mask per unit.
- **A cyclic parallel copy with no free register** (every register in the class live) is broken
  through a spill slot (D136; the `eor` swap of two integers is not used).

The post-allocation verifier checks unit overlap (two live values never share a unit), that no
value whose units a call clobbers is live across it, and tied and early-clobber constraints. Tests:
a `<4 x f32>` live across a call on Darwin must not be left in `v8`; a rotation of every argument
register at a call with every other register live must go through the stack.

**Decided (Claude, 2026-12-11, D130–D140), as built.** The allocator is `backend/`'s, written once over a
`Target` (D130). **Spilling** is MIN with a store at each spilled value's definition and a fresh reload
before every later use, so no value is defined twice and nothing needs SSA repair (D131); reloads are
loads, not rematerialised (D140); one-instruction constants wanted past calls are made again before allocation
(§ Constants across calls). A function with calls splits each bank into the registers a call
keeps, for values live across one, and the rest (D132). **Fixed registers** are parallel copies at the
operation, a copy after a fixed result that is live across a later call, and a copy before a tied
operand that is still live (D133). **Assignment** walks the dominator tree with hints; copies whose two
sides share a register are deleted (D134). **Leaving SSA** keeps the block parameters: the arguments are
the results of copies, in the parameters' registers, on split edges where a branch has other targets;
the handoff itself moves nothing (D135). Cycles go through a free register, else a fresh slot (D136),
and spill slots are frame objects with symbolic offsets (D137). The allocated stage is the selected
function with a table of registers; its checker and interpreter are physical (D138); and `arg` may be
followed by a copy or a spill store (D139). The post-allocation checker's rules, with the messages
they give, are in `backend/check.sysl`.

**Decided (Claude, 2026-12-24, D2483–D2487): block parameters in memory (`backend/edge.sysl`).** A branch's
arguments are not operands of the branch, and a block parameter need not be in a register. The spiller keeps
a parameter in a spill slot where its part of the file is full, or where arriving in a register would gain
nothing, and takes it off its block; so no number of parameters, and no pressure where control flow meets, is
refused. Each edge is one parallel copy:

| argument | parameter in a register | parameter in memory |
|---|---|---|
| in a register | a copy, or none if it is the same register | a store |
| in its slot | a reload | nothing if they share the slot, else a load and a store |

An argument and its parameter share a slot wherever their lives do not meet, so a variable a loop changes
has one. The moves through memory are ordered and counted before registers are given: a slot is
written once nothing on the edge still reads it, a ring of slots is parted through a slot of the edge's
own, and a move from slot to slot has a register because the plan leaves one. An edge has a block of its own
only where its branch has other targets and there is something to do. A parameter nothing reads is dropped.
Where a bank has no register that a call keeps, what lives across a call is in memory while it runs.

### Constants out of loops

**Decided (Claude, 2026-12-24, D2544; `backend/hoist.sysl`).** Selection makes a constant's register where the
constant is read. At `-O1` and above a pass over selected MIR, before allocation, makes the constants of
loops once, before them: an address (`adr @g`), a number with no immediate form, a chain such as `movk` over `movz`. The
stage it ends is the **hoisted MIR**, checked by the MIR verifier and by the survival check.

- A **constant** has no effects, touches no machine state, has no fixed result register and reads only constants, so it may run
  anywhere.
- It moves only for a read that takes a register of any number. A read in a fixed register, or one tied to a result, takes a
  copy anyway.
- Loops are taken outermost first. The new place is the end of the nearest block that dominates the loop's head and is in
  no loop the head is not in.
- It moves only while every point it would then live through has a register to spare in its part of the file, two kept
  back. Across a call that is a register the function saves, which only a constant of two instructions or more is worth
  (`Stages.constant_cost`), and only one a call keeps whole: a 128-bit vector would wait in memory (D2506).
- Equal constants of a loop leave as one, and the registers to spare are counted without the copies it replaces (D2728).
- A file with registers made of others is left alone: nothing lives there in a register from block to block (D1571).

### Constants across calls

**Decided (Claude, 2026-12-25, D2654; `backend/remake.sysl`).** At `-O1` and above, just before constants leave loops, a
constant read after a call is made again where it is read, if that is no dearer than keeping it across the call.
A slot's address is the usual one: it is one `add` from `sp`, and it is often passed to one call after another.

- **What:** a constant, as above, that reads nothing and is one instruction (`Stages.constant_cost`).
- **Which reads:** those with a call before them on some path from the constant. A call's own arguments are read
  before it. The other reads keep the first, which goes when it has none.
- **Free:** a read in a fixed register, one tied to a result, a copy, and an argument of an edge. Each takes a copy
  wherever the value is, and the constant is made in its place.
- **Paid:** any other read, one instruction for each stretch of a block between calls. All of a constant's together
  may cost one, and none may be in a deeper loop than the constant. One is what a kept register costs: its save and its
  restore are each half of an instruction that moves two.
- Where the registers a call keeps are over-subscribed, or none holds the value whole, keeping it means memory, and
  it is made again whatever that costs.
- A file with registers made of others is left alone (D1571).

### Branches past empty blocks

**Decided (Claude, 2026-12-24, D2547; `backend/straight.sysl`).** At `-O1` and above, once a function is framed, a branch
to a block that is only a jump goes to where the block goes, and the block leaves the body. What the block had as
parameters each branch passes on. The entry stays, and so does a block that an operation goes to by its address
(`Stages.names_blocks`: `br.label`'s labels). A loop whose way back needed no moves then ends in one branch.

### The order of the blocks

Code is written in the order of the function's body, and a branch to the next block costs nothing. At `-O0` that is the
order flattening, selection and allocation left: the source's order, a block made on an edge after the block it leaves,
and the blocks that trap wherever selection made them. **Decided (Claude, 2026-12-25, D2613–D2619;
`backend/freq.sysl`, `backend/place.sysl`):** at `-O1` and above a pass over final code, after the one above, orders the body.

**How often a block runs** is estimated from the function's shape, in integers (D2614). A block is **cold** if it ends in a
trap (`trap`, `unreachable`, a failed check) or can go only to cold blocks; a way into it from other code is taken once in 1024.
A loop's head runs 8 times for each time the loop is entered, and a way out of a loop is taken once for 7 times a way that
stays is. Any other branch goes each way as often.

**A branch with weights** (`ir.md § Weights`) goes each way as they say instead (D2671). MIR's branches carry them from selection on, in
the order of their targets, and print them. A way of no more than one in 1024 is **rare**, and a block is cold too if every way into
it is rare or from a cold block, the ways round a loop back to its head not counted. A rare way out of a loop is not believed if the
loop has no other way out but to a trap or by a way as rare: the loop is left once each time it is entered, whatever its test says, so
`while (likely(x))` does not make the code after it cold.

**What an order costs** (D2615) is, summed over the runs, 1 for a branch taken and 2 for a jump, which is an instruction of its
own as well. A way to a cold block counts for nothing.

**The order** is made from the innermost loop outwards (D2616). Blocks are joined end to start into chains, the pair whose
fall-through saves most first. A loop's blocks are then laid in one run, beginning where that costs least: a loop tested at its top
ends in its test, and the moves of a way back stand before the body, so either has one branch a trip. The loop is one piece of the
loop around it. The cold blocks follow everything else, those of a loop too, so a rare side of a loop is out of its way. The function's first block stays first. Equal savings go to the pair the body
already has together, and then to the earlier, so one function has one order.

The new order is taken only if it costs less than the body's own, or as much with fewer blocks standing inside
loops they are not of (D2618). So the pass never makes the estimate worse, and code already in a good order is not disturbed.

**Two edits go with it.** Where neither way of a branch is next, a jump follows the branch, and the way taken more often must
be the branch's own: the pass turns the branch round if it is not (`Stages.turned`, D2617). Where the machine's branch has one
target and falls to the other, which must be next (D1497), and is not, a block with a jump to it is made after the branch (D2619).

Nothing else about a block changes. Each instruction carries its source place with it, the prologue is in the first block and each
epilogue in the block that returns, so locations and frames are right in any order.

### The alignment of loops

**Decided (Claude, 2026-12-25, D2620):** at `-O2`, the block that comes first of an innermost loop asks to start at a multiple
of `Stages.loop_align`'s bytes, unless that takes more than its `skip` bytes of padding. The loop has at most 64 operations and no
call. The request is a property of the block in final code (`Block.align`, `Block.skip`), printed after its parameters:
`^l(%x1:gpr64) align 32 skip 16:`. A loop's cold blocks count for none of this, and a loop that is cold is not aligned. The block
before is never one of the loop's others, so the padding does not run in the loop; it runs at most once each time the loop is
entered. The encoder makes the padding (`aarch64.md` § Encoding).

**Machine state is values (D992, D1180–D1185; `backend/state.sysl`).** Each instruction uses and
defines units of state (`nzcv.z`, Bitty8's `f.c`) as **implicit operands**, derived from its form's
effects and never stored or printed. A read is a use, a set is a definition, and a clobber is the
definition of a dead value. Each unit is a class of exactly one register, the unit itself. A use reads
the value of the nearest operation before it that sets the unit, on every path. A state declared
`entry` (A64's `fpcr` and `fpsr`, Bitty8's `sp`) is defined where the function starts. Any other state
is undefined until something sets it.

The verifier checks **liveness**, not adjacency. On every path a use finds a setter, and no clobber
in another block stands between that setter and the use. Once allocated, no clobber or call stands
between them in one block either. Before allocation, a clobber between a setter and its use in one
block is the allocator's to repair. It runs first: it **recomputes the setter** just before the use
where the setter has no effects, reads no state, and overwrites nothing live. Otherwise it **brackets
the clobber** with the target's `save_state` and `restore_state` roles, where the description fills
them. Otherwise it refuses the function. A state value is never spilled; a saved copy is an ordinary
value. Setting the flags beside their reader is therefore what A64's selection happens to do, not a
rule. Bitty8's `ADD D / ST / LD / ADC D` is legal MIR, because the load sets N, Z and V and keeps C.

**Spec change (2026-12-17, D1182).** This replaces "Selection only emits a flags use in the same block
as its def, with no flags-writing instruction between; the verifier checks it, and rematerialisation
never moves a flags def." That rule is the special case in which every state value lives for one
instruction, and it cannot express a carry kept across a load.

**Decided (Claude, 2026-12-10, D31):** SSA-based allocation as EMIT's only allocator, replacing
the roadmap's "linear scan first" — it is little more code than linear scan, gives better results,
and keeps SSA in MIR as `design.md` asks. The `-O0` path is copy-and-patch, later, not a second
allocator. **Decided (Claude, 2026-12-10, D32):** no global live-range splitting pass for now; the
spiller's next-use distances are global, with loop exits weighted. If splitting is added, it inserts
SSA copies at loop entries and exits before spilling, inside the decoupled design; the trigger is
spill code inside loops, in the benchmark corpus, that such a split would move out.

## The frame

After allocation, the frame pass:

- assigns each frame object an offset: small ones nearest the stack pointer, sorted by alignment, then size,
  to waste least, then the larger from the smallest up (below);
- decides whether the function needs a frame pointer (the target may require one always, as Darwin
  does) and which callee-saved registers it used;
- inserts the prologue and epilogue: saves, the stack adjustment, a stack probe when the frame is
  large enough to skip a guard page;
- rewrites every `frame f + n` operand to a base register and offset, choosing the stack pointer or
  the frame pointer by which gives an encodable offset;
- records what the unwinder needs (where each callee-saved register went, how to find the caller's
  frame) for the object writer's unwind tables.

**Built (D164–D169, 2026-12-11):** the stage after allocated is **final**. The shared layout
(`backend/frame.sysl`) sorts the slots, and the target's `frame` hook writes the
prologue and epilogues and turns every `$slot`/`$in`/`$out` into a distance from `sp`; a distance an
instruction cannot encode is built in the target's scratch register. The final verifier requires no
symbolic address and every offset in range. Shrink-wrapping is not done. Unwind
tables are the object writer's, from `Frame`.

**Decided (Claude, 2026-12-24, D2559):** where a target gives no slot a gain (D1355), slots of at most 16 bytes
come first, in order of alignment and then size, and larger ones after them from the smallest up. A spill slot
or a scalar is then within reach of every load and store form, a pair's among them, whatever arrays the
function has; only an array's own distance grows, and an array is reached through its address anyway.

**Decided (Claude, 2026-12-24, D2558):** spill slots are shared by lifetime. After the arguments and parameters
that share one (D2485), any two slots of one type whose values are never there at once become one, but for the
slots block parameters are in: sharing those costs the edges moves. The function's own slots are shared
earlier, on legal IR (`optimizer.md § Slot sharing`).

**Decided (Claude, 2026-12-10, D33):** the pass; a stack protector (`aarch64.md § The frame`, D43)
overrides the size-and-alignment order for the objects it guards. **Decided (Claude, 2026-12-10,
D34):** no shrink-wrapping (saving only on the paths that need it) for now. When profiles show hot
early-exit paths paying a prologue, it comes as one save point and one restore point per function,
chosen from the dominator and post-dominator trees, and such a function gets full CFI unwind
information rather than the compact form.

## Peephole and scheduling

Both are rules or models in the target's data. Peephole runs by default on every target; scheduling
is optional.

- **Peephole** rules match short instruction sequences in a block (after allocation, so they see real
  registers) and rewrite them; like selection rules, each one can be proved.
- **Scheduling** is list scheduling within a block, by the target's latency model, respecting
  register, flags and effect dependences. Wide out-of-order cores (Apple's) gain little from it; it
  exists for in-order targets (Bitty8, CRAFT-2).

**Decided (Claude, 2026-12-10, D35):** peephole on by default on every target, since its rules are proved
and cheap, and scheduling optional, off by default on AArch64. D35 put AArch64's `ldp`/`stp` pairing in this
stage; it is done over selected MIR instead, before allocation (`aarch64.md § Pairs`). **Decided (Claude,
2026-12-25, D2609).**

## Encoding and fixups

The encoder turns each final instruction into bytes using its descriptor's encoder, and records a
**fixup** wherever a byte depends on an address not yet known: a branch to a block, a reference to a
symbol. Within a function, branch fixups resolve immediately; a branch whose distance exceeds its
range is **relaxed** (on AArch64, `b.cond` beyond ±1 MiB becomes an inverted `b.cond` over a `b`),
and relaxation repeats until no branch moves. Fixups against symbols become relocations in the object
file.

**A jump to the block that ends in `br.label` is given that block's code** (`ir.md § Labels as values`)
when it is at most 32 instructions: a `br`, each side of a conditional branch, and falling into it. Each
computed jump of the source then ends in an indirect branch of its own, which a branch predictor
keeps a history for. It is done as the code is written, at every level, after allocation: one block before
that keeps the flow graph small and gives every pass one dispatch to work on, and the copies need nothing
but bytes, for the block's registers are already settled. The block itself is written only where
something still arrives at it: the function's entry, or a label of its own.

**The dispatch computes only its jump.** The optimiser writes a value several labels compute once, above them
all (D345), which is the dispatch: each jump would compute what any label wants, and a large interpreter's dispatch
would grow past what is copied. So as a function with a `br.label` is selected, each value its dispatch makes from its
operands alone and doesn't read is computed instead where the labels' code begins, once in each part of the function
the dispatch immediately dominates that reads it (`a64/labels.sysl`). **Decided (Claude, 2026-12-24, D2463).**

**Two labels at one place are parted by a `nop`**, so that their addresses differ. Each function's labels are
recorded as offsets into it, and a reference to one becomes its function's symbol plus the offset: no
symbol splits a function in two.

**Decided (Claude, 2026-12-23, D2456):** the copies, at encoding. **Decided (Claude, 2026-12-23, D2458):**
the `nop`s and offsets.

The output is a target-neutral **object model**: sections (name, kind, alignment, bytes), symbols
(name, section, offset, binding, kind), relocations (section, offset, kind, symbol, addend). A
format writer turns it into Mach-O or ELF; nothing above the writer knows which.

**Decided (Claude, 2026-12-10, D36):** this split. **Decided (Claude, 2026-12-10, D37):** EMIT has
no general linker: on a hosted target it hands object files to the platform's linker. Two narrow
pieces are part of the design: a **flat-image locator** for bare targets with no platform linker
(Bitty8), static and with no dynamic linking; and, with copy-and-patch or JIT use, an **in-memory
loader** that applies EMIT's own relocations to code it has just generated.

## The verifier, for MIR

At each stage, for every instruction: the opcode's operand kinds and register classes match; every
immediate fits its encoding; tied and early-clobber constraints hold. In SSA stages, each virtual
register is defined once and dominates its uses. After allocation: no virtual register remains, no
two live values share a physical register, a call's clobbered registers are dead across it, and
every state value is live in its unit at each use, with no clobber or call between it and its setter
(§ SSA in MIR, D1182). After the frame pass: every frame operand is resolved, and each distance
from the stack pointer fits the instruction that reads it (the frame checker, D194); and each
callee-saved register a value lives in, general or floating-point, is saved by the prologue and
restored before every return (D370). An argument's `arg` is at the top of the entry, after nothing but
other `arg`s, the copies and spill stores beside them, the prologue, and the address of a spill slot its
store cannot encode; and nothing before it writes the register the argument waits in, which the checker
of live values cannot see, an argument being no value before its `arg` (D2315). That the stack
pointer is 16-aligned at every call is the frame layout's guarantee — its areas are rounded to the
target's stack alignment — and not yet a check of its own; the interpreter of final code, like the machine, refuses an `sp`
that is not 16-aligned where it is a base register.

## Text form

MIR prints and parses, like the IR, so a stage's output can be saved, checked into a test, and fed
to the next pass:

```
mir 1 aarch64 selected

func @add3(x0: %a:gpr64, x1: %b:gpr64, x2: %c:gpr64) -> x0 {
    %t:gpr64 = add.x %a, %b          #3:5
    %u:gpr64 = add.x %t, %c          #3:9
    ret %u -> x0
}
```

The text names the target and the stage; the parser checks them. Instruction names are the target's
own assembly mnemonics with a size suffix where the mnemonic alone is ambiguous.

Operands are written in words, one per operand kind:

- defs to the left of `=`, uses to the right;
- a virtual register's class only at its definition (`%t:gpr64`), a physical register by its name
  (`x0`);
- an early-clobber def as `early %t:gpr64`, a use tied to def k as `tied(k) %a`;
- immediates bare (`17`, `0x1234`), block targets `^b`, symbols `@s + n`, frame objects `$f + n`,
  condition codes by name (`eq`, `hs`);
- implicit defs and uses come from the opcode's descriptor and are not printed; a call's clobber set
  is printed as its signature (`sig %s`), from which the boundary description is computed.

```
%d:gpr64 = movk tied(0) %s, 0x1234, 16
early %ok:gpr32 = stlxr %v, %p
bl @f sig %s
```

**Decided (Claude, 2026-12-10, D38):** the form above, and the operand syntax for constraints.
**Decided (Claude, 2026-12-10, D119):** as built, an incoming argument is `%a:gpr64 = arg x0` at the
top of the entry (a stack one a load from `$in`), not a header parameter; a call prints where each
operand goes and each result comes from, `%r:gpr64 = bl @g(x0: %a, w1: %b) -> x0`, and a return
`ret x0: %r`, not `sig %s`; a load's mnemonic names what it moves (`ldrb`, `ldr.w`, `ldrsh.x`); frame
objects are `$slot + n`, `$in + n`, `$out + n`. The parser comes with the first pass that reads
saved MIR.

## Deferred, collected

No question on this page is open. These are decided in shape and revisited when their trigger
arrives (`decisions.md` gives each one's reasons):

1. Selection by e-graph extraction over the whole function (D29): once the e-graph mid-end exists
   and tree cuts are measured to cost code.
2. Global live-range splitting before spilling (D32): when the benchmark corpus shows spill code in
   loops that a loop-boundary split would move out.
3. Shrink-wrapping (D34): when profiles show hot early-exit paths paying a prologue.
4. A general linker (D37): only if link time comes to dominate an edit-compile loop.
