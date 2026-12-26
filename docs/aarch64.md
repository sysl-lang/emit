# EMIT on AArch64 — the first target

This page describes how EMIT targets 64-bit Arm: the platform it starts on, the registers, the data
layout, the calling convention, how IR operations become instructions, the frame, and the Mach-O
object files it writes. The machine-level form is on [`mir.md`](mir.md).

Statements about the platform's convention were checked against what Apple's clang emits on this
machine (`clang -O2 -S`, macOS 27, arm64), and say so where the check matters. Every section ends with
what is **decided**: by the user (AArch64 first), or by Claude under the user's delegation of
2026-12-10, cited as `D<n>` from the decision log, [`decisions.md`](decisions.md).

## Platform

The first platform is **macOS on Apple silicon** (`arm64-apple-macos`): the machine EMIT is built on,
so every test runs natively. Linux on AArch64 (`aarch64-linux-gnu`, ELF, the standard AAPCS64)
follows with the ELF writer; the two differ only in the places this page marks **Darwin**.

The baseline is **the feature set of Apple's M1**, which every later M-series chip has, named feature
by feature rather than as an architecture version (LLVM models the M1 as Armv8.4-A plus selected
later features): LSE atomics (`ldadd`, `swp`, `cas`; FEAT_LSE), RCpc loads (`ldapr`; FEAT_LRCPC and
LRCPC2), half-precision arithmetic (FEAT_FP16), `frint32x`-style rounding (FEAT_FRINTTS), the
flag-manipulation instructions (FEAT_FlagM), and the crypto and dot-product extensions. Selection
uses exactly this list. Pointer authentication (`arm64e`) is not used: ordinary macOS programs are
`arm64`.

Linux on AArch64 starts from Armv8.0-A, where LSE is not guaranteed: its atomics go through outline
helpers that pick LSE at run time, unless a feature flag names LSE.

**Decided:** AArch64 first. **Decided (Claude, 2026-12-10, D39):** macOS first, `arm64` not
`arm64e`, and the baseline as the M1's named features (changed from "Armv8.5-A").

## Registers

| registers | class | role (Darwin AAPCS64) |
|---|---|---|
| `x0`–`x7` | `gpr64` / `gpr32` (`w0`–`w7`) | arguments and results |
| `x8` | | indirect result address (`sret`) |
| `x9`–`x15` | | scratch (caller-saved) |
| `x16`, `x17` | | scratch the linker's stubs may clobber; EMIT uses them only between two instructions it emits together (the stack-probe call) |
| `x18` | | **reserved by the platform — never used** (Darwin) |
| `x19`–`x28` | | callee-saved |
| `x29` | | frame pointer — **always maintained** (Darwin) |
| `x30` | | link register |
| `sp` / `xzr` | | register 31 is the stack pointer or zero by instruction |
| `v0`–`v7` | `fpr64` / `fpr32` (`d0`–`d7`, `s0`–`s7`); `fpr128` (`q0`–`q7`) | float and vector arguments and results |
| `v8`–`v15` | | callee-saved, **low 64 bits only** |
| `v16`–`v31` | | scratch |
| `nzcv` | flags | not allocated (`mir.md § SSA in MIR`) |

That leaves 26 general registers for allocation in a leaf function (x0–x17, x19–x28; x16/x17 only
in leaves that call nothing through a stub) and 32 vector registers.

**As built, floating point** (`a64/…/regs.sysl`, `target.sysl`): `f32` lives in the `s` view of a
`v` register (class `fpr32`) and `f64` in the `d` view (`fpr64`), two views of one register as `w`
and `x` are. The `v` registers are a second bank for the shared allocator, all 32 allocatable, the
24 a call destroys handed out first; a value live across a call takes one of `d8`–`d15`, whose low
64 bits — all an `s` or a `d` value has — a callee keeps. One number names one register in either
file: `x0`–`x30` are 0–30 and `v0`–`v31` are 64–95. **Decided (Claude, 2026-12-12, D362).** A vector
lives in the `q` view (`fpr128`), all 128 bits. A callee keeps no such register whole, so a vector live
across a call is in memory while the call runs (D2487), and `d8`–`d15` are saved and restored as 64 bits
however they were used. **Decided (Claude, 2026-12-24, D2506).**

## Data layout

| C type / IR type | size, align |
|---|---|
| `char` | 1, 1 — **signed** (Darwin) |
| `short`, `int`, `long`, `long long`, pointer | 2, 4, 8, 8, 8 — LP64 |
| `float`, `double` | 4, 8 |
| `long double` | **8, 8 — the same as `double`** (Darwin; checked: a `long double` to `double` conversion compiles to nothing). On Linux it is `f128` |
| `_Float16`, `__bf16` | 2, 2 |
| `i128` | 16, 16 |
| vectors | in C, their lanes' bytes rounded up to a power of two; aligned to that size, up to 16 |
| stack | 16-byte aligned at every call |

The legal value types after legalisation: `i32`, `i64` (in `gpr`), `f16`, `f32`, `f64` (in `fpr`),
and the 128-bit vectors of `i8`, `i16`, `i32`, `i64`, `f32` and `f64` (NEON), with their masks and carriers
(§ Vectors). `i128` is legal for loads, stores
and atomics (`ldp`/`stp`, `casp`) and expanded for arithmetic. `bf16` is converted through `f32`.
`f128` is softened into calls.

## The calling convention (Darwin AAPCS64)

EMIT owns the lowering of `cc c` signatures (`ir.md § Calls`); on Darwin it follows Apple's variant
of AAPCS64. Each rule below that differs from the standard AAPCS64 is marked, and each was checked
against clang's output.

- **Integers and pointers** go in `x0`–`x7` in order; **floats and vectors** in `v0`–`v7`; the two
  sequences count independently.
- **Narrow integers are widened by the caller** to 32 bits, as the signature's `sext`/`zext` says;
  the callee may rely on it (**Darwin**; checked: the caller emits `sxtb`/`and #0xffff`, the callee
  does nothing). Standard AAPCS64 leaves the upper bits unspecified.
- **Stack arguments** are packed at their natural size and alignment, not in 8-byte slots
  (**Darwin**; checked: a `char`, `short`, `char` land at `sp+0`, `+2`, `+4`). The caller stores only
  the C width, so the extension the register rule above gives for free is the callee's on the stack: it
  loads a signed narrow argument with `ldrsb`/`ldrsh`/`ldrsw` and an unsigned one with `ldrb`/`ldrh`/`ldr
  w` (D170). The caller stores a 64-bit value of a 4-byte C type through its 32-bit view.
- **Variadic arguments** — everything after the `...` — go on the stack, never in registers
  (**Darwin**; checked). Each takes a slot of at least 8 bytes, aligned to its own alignment when
  that is more: `vf(1, 2, (__int128)3, 4)` puts `2` at offset 0, the `__int128` at 16 (not 8) and
  `4` at 32 (checked). `va_list` is a plain pointer into that area (8 bytes, aligned 8), so the
  `va.*` operations are selected directly (D220): `va.start` stores `$in` plus the parameters'
  stack-argument bytes rounded up to 8; `va.arg T` loads the pointer, loads `T` from it and stores it
  8 bytes on; `va.copy` copies the pointer; `va.end` is nothing. Legalisation leaves no `va.arg`
  wider than 8 bytes, so no selected slot needs aligning beyond 8.
- **An integer of 65 to 128 bits after the `...`** takes a 16-byte slot at 16-byte alignment, low
  half first (**Darwin**; checked). Legalisation splits its `va.arg`: the list is rounded up to 16,
  then two `va.arg i64` read it. **Decided (Claude, 2026-12-22, D2111).** A call passing one lists
  every argument after the `...` that its signature does not, so the limbs say which integer they
  make; a direct `call @f` so listed is written `call.indirect` of `@f`'s address, which is still a
  `bl` (D2180). **Decided (Claude, 2026-12-22, D2112).**
- **A struct after the `...`** — an argument the call's signature lists there as `byval %L`
  (`ir.md § Calls`, D420) — is on the stack like every variadic argument, and no register carries any
  of it (**Darwin**; each line checked against clang):
  - a homogeneous floating aggregate, or any other struct of 16 bytes or fewer, is **copied into the
    area**, in a slot of its bytes rounded up to 8: three `float`s take 12 bytes and the next argument
    is 16 on; four `double`s take 32, though no other 32-byte struct lies there;
  - a larger one is the **address of the caller's copy**, in a slot of 8 (five `double`s, a 24-byte
    mixed struct);
  - a layout aligned to more than 8 takes a slot **aligned to 16** when it is copied (a struct of one
    `__int128` after an `int` lies at 16, not 8); the address of a large one needs no such padding;
  - an **empty struct takes no slot**.

  `va.arg %L, %ap into %dst` reads the same way round: it rounds the list up to 16 for a layout
  aligned to more than 8, copies the struct from the list — or from behind the address its slot holds
  — and moves the list past the slot. **Decided (Claude, 2026-12-12, D423).**
- **A struct passed `byval`**:
  - a **homogeneous floating aggregate** goes in consecutive `v` registers if enough remain
    (checked: a struct of four `float` arrives in `s0`–`s3`). This covers the HFA, made of one float
    type, and the HVA, made of one short-vector type of 8 or 16 bytes. The classifier decides it on
    the layout's fields **after flattening**, as AAPCS64 § 5.9.5 does:
    - nested structs and arrays are opened down to their scalar elements;
    - the overlapping fields of a union-shaped layout count too;
    - a `_Complex` is two elements (`c17.md § 3.4`).

    The layout is homogeneous when every element has the same float type, or the same vector type,
    when there are 1–4 of them, and when they tile the layout with no padding. So
    `struct { float v[3]; }`, `struct { struct { double a; } x; double b; }` and
    `double _Complex` are HFAs. `struct { float a; int b; }` and any layout with a bit-field are
    not;
  - otherwise, 16 bytes or fewer go in one or two `x` registers;
  - otherwise the caller copies it to memory and passes a pointer.

  The callee's pointer to the struct is at the layout's alignment however the struct came: the slot it is
  stored in from registers has that alignment; one on the stack is at a multiple of it from `sp`, which is
  enough up to 16, and above 16 it is copied to such a slot; and above 16 that slot and the caller's
  copy are an aligned address inside a larger one (D2553).

  An aggregate is never split between registers and the stack. **The classifier keeps state**, one
  counter per register bank, and an HFA that does not fit in the `v` registers left goes to the stack
  *and closes the `v` bank*: every later float argument goes to the stack too. Checked: after seven
  `double`s, a two-`float` HFA lands at `[sp]` and the `double` after it at `[sp+8]`, though `v7` was
  free. The integer bank is untouched by that: after eight `double`s, an HFA goes to `[sp]` while
  the next `int` still goes in `w0` (checked). The same rule closes the `x` bank: after seven `long`s,
  a 16-byte struct goes to `[sp]` and the `long` after it to `[sp+16]`, leaving `x7` unused
  (checked).
- **A struct returned `sret`**: an HFA in `v0`–`v3`; 16 bytes or fewer in `x0`/`x1`; otherwise the
  caller passes the destination in `x8` (checked).
- **Callee-saved**: `x19`–`x28`, `x29`, `x30`, and the low halves of `v8`–`v15`.

**Tested against clang, both directions.** The convention's test table is a set of signatures, each
compiled as a caller by EMIT with the callee by clang, and as a callee by EMIT with the caller by
clang, linked, and run. The callee checks every argument and returns a value derived from all of
them. The table centres on where the classifier changes state:
- register exhaustion in each bank: an HFA that finds too few `v` registers, the floats after it,
  and a 16-byte aggregate that finds one `x` register left;
- mixed aggregates (an `int` with a `float`, which is not an HFA);
- a large result through `x8`;
- signed and unsigned narrow arguments and returns;
- a by-value struct passed to and from a callback;
- variadic arguments that need padding (`__int128`, a 16-byte-aligned struct);
- packed stack arguments of mixed sizes.

**Tail calls** jump with `b` (or `br` for an indirect callee) after the epilogue has restored the
callee-saved registers and `x29`/`x30`, and with the callee's stack arguments written into the
caller's incoming area. That area belongs to the caller's caller, so it is the limit: a callee
needing more stack-argument space than the caller received cannot be tail-called under `cc c`.
`cc fast` reserves a fixed incoming area, so that every `fast`-to-`fast` tail call fits.

`cc fast` (EMIT's own) is the same at first. It departs from `cc c` only where a measurement pays
for it, in this order: several results in registers (`x0`–`x7`, `v0`–`v7`); no caller widening of
narrow integers; no bank closing; then more argument registers. It may change between EMIT versions,
so objects built by two versions of EMIT call each other through `cc c`.

**As built** (`a64/…/abi.sysl`, `calls.sysl`): one classifier gives a signature's boundary; a call's
operands are its register arguments, its stack arguments are stores into `$out` before it, and an
entry's are `arg` instructions and loads from `$in`. A `byval` struct of 16 bytes or fewer is loaded
an eightbyte to a register, never past its end, and stored back into a slot of the callee's; a larger
one is copied by the caller to a slot of its own. An `sret` struct of 16 bytes or fewer is built in a
slot of the callee's and comes back in `x0`/`x1`. A narrow argument's stack size is the C width its
legal signature records (`i32 sext from i8`). **Decided (Claude, 2026-12-10, D124).**

A `cc c` integer of 65 to 128 bits takes the next two of `x0`–`x7`, low limb first, with **no
even-register rule**; where two are not left it goes on the stack whole, 16 bytes at 16-byte
alignment, and no later integer takes a register; a result comes back in `x0`/`x1`. D124 said "an
even register pair on Darwin", which Apple clang does not do (D1658). Legalisation marks each limb
(`i64 limb 0 of i100`, D1760) and `classify` places them as the one integer. The sender writes zero
above the width and the receiver assumes nothing there (D98); clang's caller may leave garbage, and
its callee re-extends. After a `...` it lies in the variadic area as above. An integer wider than
128 bits is refused by name, passed, returned or read by `va.arg`: AAPCS64 would pass it by address,
but Apple's compiler has no such type, so there is nothing to agree with. **Decided (Claude,
2026-12-18, D1761, D1762; 2026-12-22, D2110).**

**As built, structs holding floats** (D421, D422): the classifier flattens a `byval` or `sret`
layout — nested layouts and arrays opened, fields at one offset counted once, an empty layout no
element — and calls it a homogeneous floating aggregate when every scalar is the one of `f32` and
`f64`, there are one to four of them, and they fill the layout. Such a parameter is an `arg` per
member from its `s` or `d` register, stored into a slot of the callee's; an argument is a load per
member into those registers; a result is built in a slot and returned a member a register in
`v0`–`v3`, which the caller stores through its destination. One that finds too few registers is
copied into the stack-argument area at its own size and alignment (three `float`s: 12 bytes at 4)
and closes the `v` bank. Any other struct holding floats travels as a struct of its size does: 16
bytes or fewer in `x` registers and `x0`/`x1`, a larger one by the address of a copy and through
`x8`. A layout holding `f16`, `bf16` or `f128` is refused by the type's name, passed or
returned or read by `va.arg`: such a struct sent through `x` registers as bytes would be a silent
disagreement with every other compiler. One C program in two translation units prints the same with each unit compiled by cmit
or by clang, in all four pairings, at `-O0` and `-O1` (`driver/…/tests_struct_abi.sysl`).

**As built, floats** (D372): an `f32` or `f64` parameter is an `arg` from `v0`–`v7`, counted apart
from the integers, or a load from `$in` at its own size and alignment — an `f32` on the stack takes
4 bytes at 4-byte alignment, Darwin's packing (checked: clang passes a ninth `float` at `[sp]` and a
tenth at `[sp, #4]`). A call's float arguments are operands in `d0`, `d1`, … and stores from the
float register into `$out`; a float result is a def from `d0`, and several results come back in
`d0`, `d1`, … beside the integers' `x0`, `x1`, …. Every variadic argument, a float too, is stored in
an 8-byte slot of `$out` and no `v` register carries it; `va.arg f64` loads the slot into a float
register. A variadic `f32` is stored and read as its 4 bytes: C's promotion to `double` is the
front end's. libSystem's `sqrt`, `fmod` and `printf` with `%f` are called this way and run natively
(`driver/…/tests_float_native.sysl`).

**As built, vectors** (each row checked against clang 21 on Darwin):

| a vector of | as an argument | as a result |
|---|---|---|
| 4 bytes or fewer | an `i32` in a `w` register, the lanes from bit 0 up | one lane: `s0`; two: a `<2 x i32>` in `d0`; four: a `<4 x i16>` in `d0`; three: an `i32` each in `w0`–`w2` |
| 5 to 8 bytes | a `d` register | `d0` |
| 9 to 16 bytes | a `q` register | `q0` |
| one `__int128` | a `q` register | `x0` and `x1` |
| more | the address of a copy | through `x8` |

After the `...`, one of 4 bytes or fewer is an `i32` in an 8-byte slot, one of 8 bytes has an 8-byte slot, one
of 16 is aligned to 16, and a larger one is its copy's address. A struct of one to four vectors, all of 8 bytes
or all of 16, is an HVA, whatever the lanes of each; with a float or an integer beside them it is not, and
travels as any struct of its size. The IR passes a vector as a value up to 16 bytes and the front end passes a
larger one `byval` and `sret`; the vector step puts each into the types above (`mir.md § Vectors`), so the
convention itself sees only integers, floats and vectors of 8 and 16 bytes. **Decided (Claude, 2026-12-24,
D2507).** One program in two units prints the same with either unit compiled by either compiler, over 41
types (`driver/…/tests_vector_abi.sysl`), but for one case clang has two answers to: it passes an HVA of 16-byte
vectors after the `...` at the next multiple of 8 and its `va_arg` reads the next multiple of 16. EMIT passes it
at 16, so either compiler's callee reads it; a clang caller's callee, clang's own included, may not.

**Decided (Claude, 2026-12-10, D40):** all of the above. **Decided (Claude, 2026-12-10, D41):** how
far `cc fast` departs, and in what order, as above. **Decided (Claude, 2026-12-10, D73):** the HFA
test runs on the flattened fields.

**The branch of a call.** A `call`, and a `call.indirect` whose callee operand is the address of a
function at offset 0, is `bl` with a `branch26` relocation against the function, whether it is
defined here, declared, or `weak`; the arguments and results are placed by the signature the call is
made at, which for a `call.indirect` is the one written at it, so what is passed where is the same as
through `blr`. Any other callee, an address past a function's start, a global's or a thread-local's
among them, is read into a register for `blr`. **Decided (Claude, 2026-12-22, D2180).**

## Selection

The selection rules cover, among others:

| IR | AArch64 |
|---|---|
| `add.wrap` and friends, with a constant | `add`/`sub` with a 12-bit immediate, shifted by 0 or 12; otherwise the constant is built in a register |
| a constant | `movz` + up to three `movk`, or `movn`, or `orr` with a logical immediate — whichever is shortest |
| `add`, `sub` with a shifted or extended operand | the shifted/extended register forms (`add x0, x1, w2, sxtw #3`) |
| `sub` from 0 | `neg`, and `negs` where the flags are read: `sub` from the zero register, with its operand shifted where a shift feeds it (`neg w0, w1, lsl #3`); never rotated (D2433, D2434) |
| `neg` of a `mul` | `mneg`; of a product of two extended words, `smnegl` and `umnegl` (D2475) |
| `add`, `sub`, `neg` wider than a register | `adds`, `adcs`, …, `adc`; `subs`, `sbcs`, …, `sbc`; `negs`, `ngcs`, …, `ngc` (§ Carry chains) |
| an order of integers wider than a register | `cmp`, then `sbcs` into the zero register for each further limb, and one condition |
| equality of integers wider than a register, to 8 registers | `cmp`, then `ccmp …, #0, eq` for each further one; beyond, `eor` and `orr` |
| `mul` + `add` | `madd`, `msub`; `mul` by a power of two is a shift, by 2ᵏ+1 `add x0, x1, x1, lsl #k`, by 1−2ᵏ the same `sub`, by −2ᵏ `neg` shifted, by 2ᵏ−1 `lsl` and `sub` (D2432) |
| `add.trap.s` | `adds` + `b.vs` to a trap block (checked: clang's `__builtin_add_overflow` + trap) |
| `add.trap.u` | `adds` + `b.cs`; `sub` uses `b.cc` |
| `mul.trap.s` (64-bit) | `mul` + `smulh`, compare the high half with the low half's sign; 32-bit: `smull` + compare with `sxtw` |
| `div.s.poison`, `div.u.poison` | `sdiv`, `udiv` alone — the hardware gives 0 for a zero divisor and wraps MIN / −1, both allowed outcomes of poison |
| `div.s.trap` | a `cbz` on the divisor and a MIN / −1 check, branching to trap blocks, then `sdiv` |
| `rem` | `sdiv`/`udiv` + `msub` |
| `div`, `rem` by a constant | a multiplication and shifts, `smulh`/`umulh` at 64 bits (`mir.md § Division by a constant`) |
| `mul.high.s`, `mul.high.u` | `smulh`, `umulh` at 64 bits; at 32 the `x` product shifted |
| `cmp.*` feeding `br.if` | `cmp` + `b.cond`; `cbz`/`cbnz` for equality with 0, `tbz`/`tbnz` for one bit or the sign (§ Conditions) |
| `cmp.*` of an `and` with 0 | `tst` |
| `and`, `or`, `not` of comparisons, as a condition | `cmp`, then `ccmp`/`ccmn`/`fccmp` for each further one (§ Conditions) |
| `cmp.*` feeding `select` | `cmp` + `csel`; `select` of 1/0 is `cset`, of x/x+1 is `csinc` |
| `ext`, `trunc` | `sxtb`/`uxtb`/…, or free (a 32-bit write zeroes the upper half) |
| `ftoi.s.sat`, `ftoi.u.sat` | `fcvtzs`/`fcvtzu` alone — the hardware saturates and gives 0 for NaN, exactly the `sat` mode |
| `fma` | `fmadd`; `contract` lets `fmul`+`fadd` fuse into it |
| float rounding modes | every arithmetic instruction rounds by `FPCR.RMode`: `dyn` and `rne` are the instruction; a static mode is `FPCR` set around it and its neighbours before selection (`mir.md` § Rounding modes, D2752); `rna` is refused (no environment holds it) |
| `load`/`store` with `ptr.add` of a constant | the scaled 12-bit unsigned offset form, or the unscaled 9-bit `ldur`/`stur` |
| `load`/`store` with `ptr.add` of a scaled index | the register-offset form (`ldr w0, [x1, x2, lsl #2]`) |
| `load`/`store` with `ptr.add` of an extended index scaled by another size than the access's | an extended `add`, and the access of its result (`add x3, x1, w2, sxtw #2`; `ldr q0, [x3]`) (D2707) |
| two adjacent loads/stores | `ldp`/`stp` (§ Pairs) |
| `store` of a constant whose bits are all 0, up to 64 of them | `str xzr`, `str wzr`, `strh wzr`, `strb wzr`: no register is taken (D2726) |
| `load.atomic acquire` | `ldapr` (checked); `seq_cst`: `ldar` |
| `store.atomic release`, `seq_cst` | `stlr` |
| `rmw.add` etc. | LSE: `ldadd`, `ldclr` (and with the complement), `ldeor`, `ldset`, `ldsmax`…, `swp`, with `a`/`l`/`al` for the ordering (checked: `seq_cst` fetch-add is `ldaddal`) |
| `cmpxchg` | `cas` with its ordering suffix; `i128`: `casp` |
| `load.atomic relaxed`, `store.atomic relaxed` | `ldr`, `str` (single-copy atomic when aligned) |
| `rmw.sub`, `rmw.and` | `neg` then `ldadd`; `mvn` then `ldclr` |
| `rmw.nand`, the float `rmw`s | a loop of `cas` (legalisation's) |
| `load.atomic.pair`, `store.atomic.pair` | `ldp`, `stp`, with `dmb` for the ordering (D485) |
| `fence` | `dmb ish` (`dmb ishld` for `acquire`) |
| `fence.signal` | nothing |
| `switch` | a compare tree, or a bounds check and a jump table; a switch that only maps values to constants becomes a table lookup in the optimiser, before selection |
| `br.label` | `br`, in a copy of its block at each jump there (D2456) |
| `label(@f, k)` | `adr.label`: `adrp` and `add` of `@f`'s symbol, with the label's offset as the addend |
| `trap` | `brk #1` (checked) |

### Conditions

A condition is made where it is read, in the flags. A `not` of one is the opposite condition and no
instruction, also where it is wanted as a value: `cset` under the opposite (D2735). Comparisons joined by `and` and `or`, or by the `select`s `&&` and `||` become, are a chain: a
`cmp`, then for each further one a `ccmp`, which compares where the chain so far leaves the outcome open and
elsewhere sets the flags to a value that decides it. A constant from −31 to 31 is in the instruction (`ccmn`
for a negative one). At most 8 conditions join. **Decided (Claude, 2026-12-25, D2598, D2599).**

A comparison joins only if it waits for its one user, so it is pure: what loads, traps or raises an observed
floating-point flag never runs early. Integer comparisons that several `select`s and branches of one block read
are made once, before the first, and stay in the flags while nothing else writes them; so a wide `select` is one
`cmp` and a `csel` for each limb. **Decided (Claude, 2026-12-25, D2610).**

An `and` that waits and is compared with 0 is `tst`, of a logical immediate or of two registers. `tst` clears C,
which `cmp` with 0 sets, so only equality and the signed orders are read after one; `x > 0` unsigned is `x != 0`
first, and `x < 0` and `x >= 0` unsigned are left to `cmp`. No `ccmp` tests bits, so a `tst` goes first in a chain
where it can, and is an `and` and a `ccmp` where it cannot. **Decided (Claude, 2026-12-25, D2606).**

A branch on a comparison with 0 reads the register: `cbz` or `cbnz` for equality, `tbz` or `tbnz` for one bit of an
`and` and for the sign (`slt`, `sge`). The bit is found through a shift by a constant, an extension from 32 bits
and a truncation. These write no flags and need no instruction before them. The branch stays `b.cond` where the
flags already hold the comparison for an earlier reader, where several bits are tested (`tst`), and in a chain.
**Decided (Claude, 2026-12-25, D2607, D2611).**

### Extensions

An extension from 32 to 64 bits costs nothing where:

- its user extends the register it reads: the second operand of `add`, `sub` and `cmp`, shifted left by up
  to 4, and an address's index, shifted by the access's size;
- it is of a loaded value read by nothing else: `ldrsb`, `ldrsh`, `ldrsw`, or the plain load, which clears the
  upper half;
- it is unsigned, and an instruction that computed in a `w` register made the value, which cleared the upper
  half. It is then a copy, and the MIR checker accepts a copy from a `w` value to an `x` one only where it
  finds that instruction. An argument, a call's result and a block's parameter are not such values, since the
  calling convention leaves their upper halves undefined.

A shift left and an arithmetic shift right by the same constant, which is how legalisation extends the sign of a
narrow value, are one `sbfx` (`sxtb`, `sxth`), or the load's own extension where they read a loaded value.

**Decided (Claude, 2026-12-25, D2600–D2602).**

### Pairs

After selection, above `-O0`, two loads or two stores of neighbouring bytes, each 4 bytes or more and into one
register class, from one base or in one frame object, are one `ldp` or `stp`. The second load moves up to the
first, or the first store down to the second, over at most 12 instructions, and only over what cannot touch
its bytes: an access is known apart where it has the same base and no byte in common, and a call, a fence or
an operation of unknown effect stops the search. Volatile and atomic accesses never join. A stored zero joins another
or a general register, as `stp xzr, xzr` or `stp x1, xzr`; it does not join a floating-point register. **Decided (Claude,
2026-12-25, D2608, D2609, D2726).**

**Trap blocks**: every trapping check branches to a cold block at the end of the function holding
`brk #k`, one per source location, so the debugger and the crash report point at the operation that
trapped. `k` encodes the trap's kind (overflow, division, explicit `trap`).

**As built** (`a64/…/rules.sysl`): `k` is 0 for `unreachable`, 1 `trap`, 2 overflow, 3 division by
zero, 4 division overflow, 5 a float conversion out of range, and a trap block is shared by the checks of one kind at one source place.
A two-sign (`su`) check catches both conditions with `cset` and `orr` and branches with `cbnz`; the
signed division check is `cmn b, 1` and `negs a` (which overflows exactly at the minimum), caught and
`and`ed; a constant divisor skips the checks it cannot fail. 32-bit `mul.trap.u` tests the `umull`
product's high half with `tst`. `popcnt` is counted in a SIMD register: `fmov`, `cnt v.8b`,
`addv b` and `fmov` back, through the `s` view up to 32 bits and the `d` view at 64; a wider value is
the sum of its 64-bit limbs' counts, which legalisation writes. **Decided (Claude, 2026-12-22,
D2140):** this sequence.
`copy` and `fill` of a constant length up to 64 bytes are inline, every load before every store;
longer or unknown lengths call `memcpy`, `memmove` or `memset`. **Decided (Claude, 2026-12-10,
D123):** the checked sequences and trap blocks. **Decided (Claude, 2026-12-10, D126):** `copy` and
`fill`.

**As built, floating point** (`a64/…/float.sysl`, D363–D371). `f32` and `f64` only; each operation is
the instruction that computes exactly what `ir.md § Floating point` says, or the shortest sequence
that does:

| IR | AArch64 |
|---|---|
| `fadd` `fsub` `fmul` `fdiv` | `fadd` `fsub` `fmul` `fdiv` |
| `fneg` `fabs` `fsqrt` | `fneg` `fabs` `fsqrt` — the first two change the sign bit alone, a NaN's included |
| `fmin` `fmax` | `fmin` `fmax`: IEEE 754-2019 `minimum`/`maximum` exactly (a NaN gives a NaN, −0 below +0) |
| `fminnum` `fmaxnum` | `fminnm x, x` on each operand, then `fminnm` (`fmaxnm`): the instruction answers a NaN for a signalling NaN beside a number, the IR the number, so the operands are made quiet first; a constant that is no signalling NaN is not (D368) |
| `fma` | `fmadd` |
| `frem` | a call of `fmod`/`fmodf`, made by legalisation (D360) |
| `fcmp.P` as a value | `fcmp` + `cset`; folded into the `select` (`csel`, `fcsel`) or `br.if` (`b.cond`) that alone reads it |
| the predicates | after `fcmp a, b`: `oeq` eq, `olt` mi, `ole` ls, `ogt` gt, `oge` ge, `ord` vc, `uno` vs, `une` ne, `ult` lt, `ule` le, `ugt` hi, `uge` pl; `one` and `ueq` add `fccmp a, b, #0100, vc` and are then ne and eq (D367) |
| `select` of floats | `fcsel` |
| `fext`, `ftrunc` | `fcvt` |
| `itof.s`, `itof.u` | `scvtf`, `ucvtf` from the `w` or `x` register |
| `ftoi.s.M`, `ftoi.u.M`, M `sat` or `poison` | `fcvtzs`, `fcvtzu` into the `w` or `x` register |
| `ftoi.*.trap` | the bounds, `fcmp x, lo`, `fccmp x, hi, #0000, gt` (`ge` where `lo` is itself in range), `b.pl` to a trap block (`brk 5`, kind `conversion`), then the conversion (D369) |
| `bitcast` between an integer and a float | `fmov` between the register files; within a file, the operand's register |
| `load`, `store` of a float | `ldr`/`str` of an `s` or `d` register, in every addressing mode an integer access has |
| a float constant | +0: `fmov d, xzr`; one of the 256 `fmov` immediates: that `fmov`; any other: its bits in a general register, then `fmov d, x`. No literal pool (D365) |

A rounding operation is its instruction in `rne ignore` and `dyn`; in any other static mode it has
become `dyn` between `fenv.set.round`s before selection (`mir.md` § Rounding modes), which refuses one
handed to it as it stands; `rna` is refused by legalisation. `observe`, `nnan`, `ninf`, `nsz` and the permissions select
the same instruction (D371, D547).

**The environment** (**Decided (Claude, 2026-12-12, D548)**):

| IR | AArch64 |
|---|---|
| `fenv.round` | `mrs x, fpcr`; `ubfx x, x, #22, #2` |
| `fenv.set.round %m` | `ubfx x1, %m, #0, #2`; `mrs x, fpcr`; `and x, x, #~(3 << 22)`; `orr x, x, x1, lsl #22`; `msr fpcr, x`. A constant goes in as an immediate: `orr x, x, #(m << 22)`, no `orr` for 0 and no `and` for 3 (D2754) |
| `fenv.flags` | `mrs x, fpsr`; `ubfx x, x, #0, #5` |
| `fenv.set.flags %f` | the same over `fpsr`'s bits 0 to 4 |
| `fcmp.P.signal` | `fcmpe` in place of `fcmp`, as a value and as a condition |

The registers' other bits — flush-to-zero, default-NaN, the trap enables, `FPSR`'s input-denormal and
saturation flags — are left as they were. `mrs` and `msr` have the `fpenv` effect in MIR, and selection
defers a pure operation that rounds to its user only where nothing between them touches the
environment. The MIR interpreter holds `FPCR` and `FPSR`, rounds by `FPCR.RMode` and raises into `FPSR`.

A pure operation read once, in its own block, waits for its reader, which may fold it. At most 256 wait for one another,
each for the next; one that would wait deeper is selected where it stands, so the stack selection takes has a bound
whatever the length of a block. **Decided (Claude, 2026-12-25, D2672).**

`contract` does not yet fuse a multiply and an add, the rounding operations (`frint*`) have no IR
operation yet, and `fcmp` against zero does not use the immediate form. `f16`, `bf16` and `f128` are
refused by legalisation (D361).

### Carry chains

`add.carry`, `sub.borrow` and `cmp.borrow` (`ir.md` § Carry chains) read C. The carry between two links is
a value, which the link that makes it puts in a register with `cset`, as any flag is. A link that takes it
asks one question: was the instruction that made it the last in this block to write C?

- If so the link reads C, and the `cset` is taken back if the link is its only reader.
- If the carry is a comparison that waits for its reader, and leaves the carry in C itself (`ult` for a
  borrow, `uge` for an add's carry), the comparison is emitted there.
- Otherwise C is set from the register: `cmp w, #1` for an add, `negs w` for a subtraction, whose C is
  the absence of a borrow.

So whatever comes between two links costs instructions and never the answer. After selection the state
verifier (`mir.md`, "Machine state is values") refuses any later pass that puts a write of the flags between a link and the
setter it reads. A link's operands are made before its carry is set. `0 + 0 + c` is `cset`.

**Decided (Claude, 2026-12-24, D2538; equality D2539):** as above; it supersedes D2476, which matched
`ngc` alone.

### Vectors

Every NEON instruction is used in its 128-bit form; a shorter vector is a register whose upper lanes nobody
reads, which costs nothing and halves the number of forms.

| IR on a register | AArch64 |
|---|---|
| `add` `sub` `neg` `mul` (8–32 bits) | `add` `sub` `neg` `mul` |
| `and` `or` `xor` `not` | `and` `orr` `eor` `mvn` |
| `mul` of 32-bit lanes and `fmul`, by a splat of a lane or of a float that only such products read | `mul` `fmul` by element, `v.s[k]` or `v.d[k]`, and the splat is not made (D2646, D2730) |
| `add` of a product and a vector that dies there, `sub` of a product from one (8–32 bits) | `mla` `mls`, by element as `mul` is (D2733) |
| `or` or `xor` of `m & a` and `~m & b` | as `select` by `m` |
| shifts by one constant | `shl` `sshr` `ushr`; nothing where it is 0, or poison for being the lane's width or more |
| shifts by a vector | `ushl`; right, `sshl` or `ushl` of the amounts negated |
| `cmp` | `cmeq` `cmgt` `cmge` `cmhi` `cmhs`, operands swapped for the others, `mvn` for `ne` |
| `fadd` `fsub` `fmul` `fdiv` `fsqrt` `fneg` `fabs` | their own |
| `fcmp` `oeq` `ogt` `oge` `olt` `ole` | `fcmeq` `fcmgt` `fcmge` |
| `cmp` and `fcmp` with zero, on either side | `cmeq` `cmgt` `cmge` `cmle` `cmlt` and their `f` forms with `#0`; `mvn` for `ne`; unsigned `ult`, `ugt` and `uge` hold the zero |
| `select` by a mask | `bsl`, which writes over the mask; where the mask is read again, `bit` over the last arm or `bif` over the first, whichever nothing else reads |
| `ext.s` of a mask, `bitcast` between registers | nothing: the same register |
| `vec.splat` | `dup`, of a lane straight from its register (D2730); a float lane that is read as a scalar too is lane 0 of what the `dup` fills (D2732) |
| `vec.extract` | `umov`, `smov` where its sign is wanted, `dup` for a float; nothing for a float's lane 0 |
| `vec.insert` | `ins` |
| `vec.shuffle` of two registers: low halves, high halves, every other lane | `zip1` `zip2` `uzp1`, which widen and halve lanes (D2566) |
| a constant whose lanes are alike, a poison lane being like any | `movi` of a byte, of a byte shifted within a lane of 16 or 32 bits, of one shifted within 32 with ones below it (`msl`, D2734), or of bytes of ones and zeros; `mvni`; `fmov` of an 8-bit float; else `dup` of a general register, or of the scalar where the block has made the same float (D2731) |
| any other constant | its two halves by `fmov` and `ins` |

A mask is a register of all-ones and all-zeros lanes, which is what the comparisons give and `bsl` reads.
**Decided (Claude, 2026-12-24, D2506).** The forms that hold a constant, a zero or a lane's number, and the choice
among `bsl`, `bit` and `bif`: **Decided (Claude, 2026-12-25, D2644–D2648).**

**Global addresses**:

| what | how (checked) |
|---|---|
| a global defined in this object, not preemptible | `adrp x, sym@PAGE` + `add x, x, sym@PAGEOFF` |
| a global defined elsewhere | `adrp x, sym@GOTPAGE` + `ldr x, [x, sym@GOTPAGEOFF]` |
| a function call | `bl sym` (the linker adds a stub for an imported one) |
| a thread-local global | `tlv @x + off`: `adrp x0, sym@TLVPPAGE` + `ldr x0, [x0, sym@TLVPPAGEOFF]` + `ldr x16, [x0]` + `blr x16`; the address is returned in `x0`. The call preserves every register but `x0`, `x16`, `x17`, `lr`, so the pointer goes through `x16` (clang uses `x8`, destroying one more), and with the result elsewhere `x0` is pushed and popped around it: to the allocator it destroys nothing it hands out, and the function keeps its frame record. At `-O0` each use is its own `tlv`. At `-O1` the back session makes each thread-local's address one node and places it for its uses (`optimizer.md` § Two placements of one engine): not on a path that does not need it, and before a loop that does; an offset folds into the access. **Decided (Claude, 2026-12-13, D615; 2026-12-22, D2285, which supersedes D616).** |

## The frame (Darwin)

```
        caller's frame
        ───────────────  ← sp on entry (16-aligned)
        x29, x30           saved pair; x29 points here
        callee-saved pairs (x19–x28, d8–d15) as used
        locals and spill slots
        outgoing stack arguments (fixed area, the largest any call needs)
        ───────────────  ← sp in the body
```

- The frame pointer is always set up (`stp x29, x30, [sp, #-16]!`, `mov x29, sp`) except in leaf
  functions that call nothing, save nothing and keep their slots within the red zone (D167); Apple's
  tools and profilers walk frames by it. At every call `x29` addresses the record at the top of the frame.
- Callee-saved registers are saved in pairs with `stp`. The `d8`–`d15` a function uses follow its
  `x` registers in the save area and pair with each other (`stp d8, d9, [sp, #16]`); a pair is of one
  register file, so where the `x` registers end on an odd count the last of them and the first `d`
  register share sixteen bytes as a `str` each (D364).
- **Stack probe**: a frame — save area and locals — larger than 4096 bytes is probed with `mov x9,
  #locals; bl ___chkstk_darwin` after `x29` is set and before `sp` moves over the locals (checked: 4000
  bytes is not probed, 5000 is). The `bl` destroys `x30`, which the record already holds (D167).
- The layout as built (D165): the lowest saved pair is stored with a pre-indexed `stp` that allocates the
  save area, the record is above the pairs, `add x29, sp, #save-16` sets the frame pointer, and the
  locals are one or two `sub sp`. Every address is `sp`-relative (D166), the caller's stack arguments at
  `sp + frame size`. A leaf with no calls, no saved registers and slots within 128 bytes has no frame (D167).
- `alloca` moves `sp` at run time, so a function with one addresses its locals from `x29`.
  **Decided (Claude, 2026-12-11, D242), as built:** a function with an `alloca` or a `stack.restore`
  always has a frame; its slots, spill slots and incoming arguments are reached from `x29`, its
  outgoing argument area from `sp`, and its epilogue starts `sub sp, x29, #save-16`. `alloca %n` is one
  pseudo-instruction: `add x16, xn, #15`, `and x16, x16, #-16`, `sub x17, sp, x16`, a loop stepping `sp`
  down a page at a time and storing to each page (`sub sp, sp, #4096`, `cmp sp, x17`, `b.ls`, `str xzr,
  [sp]`, `b`), `mov sp, x17`, `ldr xzr, [sp]`, then `add xd, sp, #out`, so every allocation is probed and
  the outgoing area stays below the storage.
- `stack.save` is `mov xN, sp` and `stack.restore` is `mov sp, xN` (`ir.md § Memory`).
- Darwin user code may use 128 bytes below `sp` (the red zone) in leaf functions.

**Alignment above 16.** No frame is realigned. A slot or an `alloca` that asks for more, as C's
`_Alignas(64)` does, is an aligned address inside storage A − 16 bytes larger, and legalisation computes
it (`mir.md § Legalisation`), so the frame pass meets no alignment above 16 and refuses one that comes
to it unlegalised:
- the slots that ask for more share one, aligned 16; the function's entry computes its aligned address
  once (`add`, `add`, `and`), an ordinary value that is allocated, spilled and folded as any other;
- everything else in the frame keeps its fixed distance from `sp`, or from `x29` beside an `alloca`: no
  register is reserved, and the prologue, the epilogue, the incoming arguments, the probe and the compact
  unwind entry are those of any frame.

**Stack protectors** are not built yet; their shape is fixed. The IR function attribute
`protect(strong | all)` asks for one. The frame pass places the canary between the saved `x29`/`x30`
pair and the locals, with the guarded arrays next to it, loads `___stack_chk_guard` in the prologue,
and checks it before every return and every `tail call`, calling `___stack_chk_fail` on a mismatch
(as clang does under `-fstack-protector`).

**Decided (Claude, 2026-12-10, D42):** the layout. **Decided (Claude, 2026-12-10, D43):** stack
protectors as above, built when cmit gains `-fstack-protector` or a user asks. **Decided (Claude,
2026-12-24, D2553):** alignment above 16 without realigning a frame, as above; it replaces D72's masked
`sp` with `x19` as a base pointer.

## Encoding

Every AArch64 instruction is 32 bits. Each form is drawn as the Arm ARM draws it, a 32-character bit
pattern with lettered fields (`"sxy01011hh0mmmmmiiiiiinnnnnddddd"`, D155), filled by the shared
`encode_pattern` (`backend/encoding.sysl`); `a64/encode.sysl` maps each final operation to its patterns
and fields. Its tests assert exact words, each read once from the system assembler (`clang -c -arch
arm64`, then `objdump -d`) and recorded, at every immediate's limits and one past them, for `w` and `x`,
and for registers 0, 30, `sp` and `xzr`. The same pattern reads each field back out of a word, the round
trip that needs no decoder. **Decided (Claude, 2026-12-11, D171):** patterns now, ahead of the
description (`backends.md § Migrating the A64 member`); they move into `describe` unchanged.

A register field reads 31 as `sp` or as `xzr`, never both, and the encoder refuses the other one by name
(`operand 0 cannot be sp`) rather than writing 31 for it (D177). A load or store at an offset takes the
scaled unsigned form when it fits and the unscaled signed one otherwise (D178).

The output is a **text section**: the bytes, one fixup per reference out of the function (`call26`,
`page21`, `pageoff12`, `got.page21`, `got.pageoff12`, each with a target and an addend), and each defined
function's offset and size, at 4-byte alignment. Every call is a fixup, even to a function of the same
module, as `.subsections_via_symbols` lets the linker move it (D172). The address of a symbol of this
module is `adrp` and `add` with the offset as both fixups' addend; one defined elsewhere is loaded from
its GOT entry and the offset added after (D173). The probe is `mov w9, #bytes` and `bl
___chkstk_darwin` (D174).

Blocks are laid out in the body's order; a jump to the next block is dropped, a conditional branch whose
taken target is next is inverted, and one with neither next is followed by a `b` (D175). The body's order is a pass's to
choose (`mir.md` § The order of the blocks, D2613).

Branch ranges: `b`/`bl` ±128 MiB, `b.cond`/`cbz` ±1 MiB, `tbz` ±32 KiB. A conditional branch that cannot
reach becomes its inverse over a `b`, repeated to a fixed point (lengths only grow); a `b` that cannot
reach, in a function over 128 MiB, is refused (D176). Selection uses `tbz` without regard to its range (D2612).

**A block that asks for an alignment** (`mir.md` § The alignment of loops) has `nop`s before it, up to the next multiple or none if
that is too far. The padding is a piece of the function's code like any other, so distances, fixups, labels and the function's size
count it, and it is measured again each time a branch becomes long. It may shrink then; a long branch stays long, so
the rounds still end, and they end only with every short branch in reach of its target as the padding finally is. Offsets
are from the function's start, so a function with such a block starts at a multiple of the largest alignment in it, behind
`nop`s that belong to no function, and the text section has the largest of its functions'. A linker that moves functions
apart keeps each one's place modulo the section's alignment. **Decided (Claude, 2026-12-25, D2621).** AArch64 asks for 32
bytes, the eight instructions a wide core decodes at once, with at most 16 of padding (D2620).

## Mach-O

EMIT writes **relocatable object files** (`MH_OBJECT`, `CPU_TYPE_ARM64`), one per module, with:

- `__TEXT,__text` (code), `__TEXT,__const` (read-only data, jump tables, switch tables),
  `__TEXT,__cstring`, `__DATA,__data`, `__DATA,__bss`, `__DATA,__thread_vars` / `__thread_data` /
  `__thread_bss` for thread-locals, `__DATA,__mod_init_func` for the functions run before the program (D2519);
- symbols prefixed `_` (C's `main` is `_main`), local labels `l`-prefixed;
- `.subsections_via_symbols` set, so the linker may drop and reorder functions;
- relocations: `ARM64_RELOC_BRANCH26`, `PAGE21`, `PAGEOFF12`, `GOT_LOAD_PAGE21`, `GOT_LOAD_PAGEOFF12`,
  `TLVP_LOAD_PAGE21`, `TLVP_LOAD_PAGEOFF12`, `UNSIGNED`, `SUBTRACTOR`, `POINTER_TO_GOT`, with
  `ADDEND` where the addend does not fit in the instruction;
- `LC_BUILD_VERSION` naming macOS and the minimum version;
- unwind information as **compact unwind** entries (`__LD,__compact_unwind`) for frames of the
  standard shape above, and `__eh_frame` CFI for any other.

Linking is done by the platform's linker (`ld`, through `clang` as the driver, so the SDK path and
`libSystem` are found as for C); on arm64 `ld` also signs the executable ad hoc, which macOS requires
to run it. Checking the writer: every object EMIT writes is read back by `otool`/`objdump` in the
tests, and linked and run.

Debug information, when it comes, is **DWARF 5** in the object's `__DWARF` sections, left there for
the linker's debug map, with `dsymutil` making the `.dSYM`, as clang does (checked: Apple clang 21's
`clang -g` writes DWARF version 5). Its variable locations come from the IR's side table
(`ir.md § Source locations`).

**Decided (Claude, 2026-12-10, D44):** the writer as described, and the system linker; no EMIT
linker on a hosted target (`mir.md § Encoding and fixups`, D37). **Decided (Claude, 2026-12-10,
D45):** DWARF 5 and the debug map, built with debug information (roadmap step 6).

**Built (D179–D185).** The writer is target-neutral, in the member `obj/` (D179); A64 gives it only its
text section, a table from fixup kind to relocation, and its CPU and platform (`a64/object.sysl`):

| fixup | relocation | addend |
|---|---|---|
| `call26` | `ARM64_RELOC_BRANCH26`, pc-relative | an `ARM64_RELOC_ADDEND` before it, when not zero |
| `page21` | `ARM64_RELOC_PAGE21`, pc-relative | the same |
| `pageoff12` | `ARM64_RELOC_PAGEOFF12` | the same |
| `got.page21` | `ARM64_RELOC_GOT_LOAD_PAGE21`, pc-relative | none (refused) |
| `got.pageoff12` | `ARM64_RELOC_GOT_LOAD_PAGEOFF12` | none (refused) |
| a pointer in data | `ARM64_RELOC_UNSIGNED`, 8 bytes | in the bytes (D181) |

The object has one unnamed `LC_SEGMENT_64`, then `LC_BUILD_VERSION` (macOS, minimum 11.0, no tools),
`LC_SYMTAB` and `LC_DYSYMTAB`, and `MH_SUBSECTIONS_VIA_SYMBOLS`. Sections are made only when a global
needs one, `__text` always (D180); `__TEXT,__const` holds read-only data with no pointer, `__DATA,__const`
read-only data with one. Symbols are ordered locals by address, then definitions and undefined ones by
name (D183); a local C string is an `l_` label (D182). How a module's globals become bytes is D184.
`driver/` writes the file and links it with `clang -arch arm64`; its tests run what it links and read the
object back with `nm -m`, `otool -l`, `otool -rv` and `objdump -d --reloc` (D185). **Not yet written:**
compact unwind and `__eh_frame` (for debuggers and crash reports alone, D2783), thread-local sections, `SUBTRACTOR` and
`POINTER_TO_GOT` (no fixup asks for them yet), and DWARF.

**EMIT's own format (D560–D572).** Beside Mach-O, A64 writes EMIT objects (`toolchain.md`) from the same
code and data, each fixup a kind of its own table: `abs64`, `call26`, `page21`, `pageoff12`,
`got.page21` and `got.pageoff12` (`a64_target`, `a64/object.sysl`), with its stub (`adrp`/`ldr`/`br x16`
through the GOT) and its branch island (`adrp`/`add`/`br x16`). `cmit --ld=emit` links them with EMIT's
linker instead of `clang`; Mach-O and the system linker stay the default.

## Runtime (`emitrt`)

What the AArch64 lowering calls rather than emits: `i128` and wider division and remainder, `f128`
arithmetic and conversions, any-width multiplication beyond an inline threshold, and `copy`/`fill`
beyond an inline size (the platform's `memcpy`/`memmove`/`memset`). Where Darwin's own libraries
supply one of these, EMIT calls theirs by its established name, and `emitrt` supplies only the rest
(`mir.md § Legalisation`, D27).

**Atomics** wider than 16 bytes have no lock-free sequence on this target. They become calls to the
generic `__atomic_*` functions in **libSystem**, and never to `emitrt`, so that a clang-compiled
object touching the same atomic takes the same lock (`ir.md § Atomics`, D71). Everything up to 16
bytes is inline: LSE, LSE2's single-copy-atomic `ldp`/`stp`, and `casp`.

**Decided (Claude, 2026-12-12, D484):** legalisation writes every atomic over the integer of its
bits (a float by `bitcast`), in the table's shape: a `w` or `x` register or a pointer as it is; a byte
or half at its own width (`ldaddb`, `casb`); sixteen bytes as the `.pair` forms; above sixteen, the
generic calls. `nand`, the float operations and every `rmw` of sixteen bytes become a loop of weak
`cmpxchg` from a `relaxed` load; above sixteen bytes, every `rmw` but `xchg` (`__atomic_exchange`) is
a loop over `__atomic_compare_exchange`. A volatile atomic that would become a loop or a call is
refused. **Decided (Claude, 2026-12-12, D485):** selection is clang's mapping, word for word, but for
a `seq_cst` sixteen-byte load, which is `dmb ish; ldp; dmb ishld` (clang omits the first barrier, so
an earlier `seq_cst` `stlr` may pass the `ldp`); `casp` takes its pairs fixed in `x0`–`x3`, and counts
as a call for allocation until the allocator can move a live-through value out of a fixed register
(D488).
**Decided (Claude, 2026-12-12, D486):** the generic calls take frame buffers and C's order numbers,
`__atomic_compare_exchange` answers an `i1`, and the sized functions are never called, since every
width up to sixteen bytes is inline here.

C's `_Complex` `*` and `/` helpers (`__muldc3`, `__divdc3` and their `sc3` forms) also come from
libSystem. `emitrt` carries C copies only for the interpreter and for targets without compiler-rt
(D62).

## Deferred, collected

No question on this page is open. These are decided in shape and built when their trigger arrives
(`decisions.md` gives each one's reasons):

1. Stack protectors (D43): when cmit gains `-fstack-protector`, or a user asks.
2. Shrink-wrapping (D34, shared with `mir.md`): when profiles show hot early-exit paths paying a
   prologue.
3. DWARF 5 and `dsymutil` (D45): with debug information.
4. `cc fast`'s departures (D41): each when the benchmark corpus shows it pays.
