# EMIT MIR — specification

MIR is EMIT's machine-level form: one function's code as a target's own instructions, from the
moment they are selected until they are encoded as bytes. This page defines what MIR holds, the
stages it passes through, and the passes that move it from one stage to the next. The IR is on
[`ir.md`](ir.md); AArch64, the first target, is on [`aarch64.md`](aarch64.md).

Every section ends with what is **decided** and what is **proposed**, and lists what is **open**.
Nothing on this page is decided yet.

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

**MIR is not a second container.** The IR and MIR share one function skeleton (`design.md § What
EMIT takes from MLIR`): arenas and typed IDs, blocks with parameters, regions, locations, use
lists, and the frameworks for printing, parsing, verifying and running passes. MIR is a **level**
of that skeleton. It supplies the target's operation set, the operand kinds below, and the
verifier rules for each stage. Selection rewrites a function from the IR level to the target's
level. It does not copy it into a different structure, so block identities, region nesting and
every location carry through, and SSA reaches the allocator unchanged.

**Decided (user, 2026-12-10):** one shared skeleton for the IR and MIR. **Proposed:** this
pipeline, and one MIR level for every stage.

## Legalisation

Legalisation is an IR-to-IR pass that runs on a copy of the function the target will compile. After
it, every value has a type the target holds in one register (or a register pair the target names),
and every operation is one the target's selection rules cover. It is written once, driven by the
target's **legality table**:

| what the target cannot hold | what legalisation does |
|---|---|
| an integer narrower than a register (`i1`, `i13`) | **promote**: computed in the next legal width, with an explicit `ext` or mask where the narrower width shows (comparisons, division, shifts right, stores, calls) |
| an integer wider than a register (`i128`, `i1000`) | **expand**: split into register-width limbs; `add` becomes a carry chain, `mul` a schoolbook product of limbs, `div`/`rem` a call into EMIT's runtime |
| a vector narrower than a register | **widen**: pad with poison lanes |
| a vector wider than a register | **split** into halves until legal |
| a vector of an illegal element type | **scalarise** |
| a float type with no hardware (`f128` on AArch64) | **soften**: a call into EMIT's runtime per operation |
| an operation with no instruction (`popcnt` on scalar AArch64, `frem`) | **expand** into other operations, or **call** the runtime |
| an atomic wider than the target's lock-free width | **call** the runtime |

Legalisation keeps every operation's effects and location. Because it produces IR, the verifier and
the interpreter both check it: a function legalised for AArch64 still runs in the interpreter and
must give the same results.

**Proposed:** legalisation as IR-to-IR, driven by a table; EMIT's own runtime library (`emitrt`, in
sysl and assembly, shipped with EMIT) for the calls. **Open:** whether `emitrt` reuses compiler-rt's
symbol names where they exist (`__udivti3`, `__addtf3`), so object files link against either.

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

**Proposed:** rules as data, BURS-style cost covering per tree, proof as the target's quality
measure. **Open:** whether selection later moves to e-graph extraction over the whole function,
which would let one rule set serve both the optimiser and selection.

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

**Proposed:** all of the above. MIR does not copy the IR's arena shape (`docs/ir.md § Storage`); it
is that shape, at another level.

## SSA in MIR, and register allocation

MIR stays in SSA from selection until allocation, with block parameters as in the IR. The allocator
is SSA-based, in the decoupled style of Hack, Braun and others:

1. **Spill** first. Walk each block with the next-use distance of every live value (Braun and Hack's
   MIN-based spiller), so that at no point do more values live in a class than it has registers.
   Spills and reloads are inserted as SSA values; reloads may be rematerialised (constants, frame
   addresses) instead of loaded.
2. **Assign**. With pressure at most k everywhere, the SSA interference graph is chordal: walking the
   dominator tree in order and giving each definition a free register never fails. No graph is built.
3. **Coalesce**. Affinities (a copy's two sides, a block argument and its parameter, tied operands,
   precoloured call and return registers) are honoured by choosing among free registers, then
   improved by recolouring within the k-colourable space.
4. **Leave SSA**. Each branch's block arguments become a parallel copy on the edge, sequenced with a
   scratch register only where the copies form a cycle; critical edges are split first.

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
  through a spill slot; integer cycles of two may use three `eor`s instead.

The post-allocation verifier checks unit overlap (two live values never share a unit), that no
value whose units a call clobbers is live across it, and tied and early-clobber constraints. Tests:
a `<4 x f32>` live across a call on Darwin must not be left in `v8`; a rotation of every argument
register at a call with every other register live must go through the stack.

The flags register (NZCV on AArch64) is not allocated. Selection only emits a flags use in the same
block as its def, with no flags-writing instruction between; the verifier checks it, and
rematerialisation never moves a flags def.

**Proposed:** SSA-based allocation as EMIT's only allocator, replacing the roadmap's "linear scan
first" — it is little more code than linear scan, gives better results, and keeps SSA in MIR as
`design.md` asks. The `-O0` path is copy-and-patch, later, not a second allocator. **Open:** whether
a later global pass (live-range splitting around loops) is needed for good spill placement.

## The frame

After allocation, the frame pass:

- assigns each frame object an offset; objects are sorted by alignment, then size, to waste least;
- decides whether the function needs a frame pointer (the target may require one always, as Darwin
  does) and which callee-saved registers it used;
- inserts the prologue and epilogue: saves, the stack adjustment, a stack probe when the frame is
  large enough to skip a guard page;
- rewrites every `frame f + n` operand to a base register and offset, choosing the stack pointer or
  the frame pointer by which gives an encodable offset;
- records what the unwinder needs (where each callee-saved register went, how to find the caller's
  frame) for the object writer's unwind tables.

**Proposed:** the pass. **Open:** shrink-wrapping (saving only on the paths that need it).

## Peephole and scheduling

Both are optional, and both are rules or models in the target's data.

- **Peephole** rules match short instruction sequences in a block (after allocation, so they see real
  registers) and rewrite them; like selection rules, each one can be proved.
- **Scheduling** is list scheduling within a block, by the target's latency model, respecting
  register, flags and effect dependences. Wide out-of-order cores (Apple's) gain little from it; it
  exists for in-order targets (Bitty8, CRAFT-2).

**Proposed:** both as optional passes, off by default on AArch64.

## Encoding and fixups

The encoder turns each final instruction into bytes using its descriptor's encoder, and records a
**fixup** wherever a byte depends on an address not yet known: a branch to a block, a reference to a
symbol. Within a function, branch fixups resolve immediately; a branch whose distance exceeds its
range is **relaxed** (on AArch64, `b.cond` beyond ±1 MiB becomes an inverted `b.cond` over a `b`),
and relaxation repeats until no branch moves. Fixups against symbols become relocations in the object
file.

The output is a target-neutral **object model**: sections (name, kind, alignment, bytes), symbols
(name, section, offset, binding, kind), relocations (section, offset, kind, symbol, addend). A
format writer turns it into Mach-O or ELF; nothing above the writer knows which.

**Proposed:** this split. **Open:** whether EMIT writes executables itself (its own linker) or always
hands object files to the platform's linker.

## The verifier, for MIR

At each stage, for every instruction: the opcode's operand kinds and register classes match; every
immediate fits its encoding; tied and early-clobber constraints hold. In SSA stages, each virtual
register is defined once and dominates its uses. After allocation: no virtual register remains, no
two live values share a physical register, a call's clobbered registers are dead across it, and
the flags rule above holds. After the frame pass: every frame operand is resolved, and the stack
pointer is aligned at every call.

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

**Proposed:** the form above. **Open:** the exact operand syntax for constraints.

## Open questions, collected

1. `emitrt`'s symbol names: its own, or compiler-rt's.
2. Selection by e-graph extraction over the whole function.
3. Global live-range splitting before spilling.
4. Shrink-wrapping.
5. EMIT's own linker, or the platform's.
6. MIR text syntax for constraints.
7. How a level is expressed in sysl: a type parameter of the shared skeleton, or a variant of one
   operation enum (`design.md § What EMIT takes from MLIR`).
