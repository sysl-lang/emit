# EMIT — design

EMIT is a compiler back end written in sysl: a library that takes a program in its own intermediate
representation and produces machine code, object files and executables. It is a fresh design. It
owes nothing to LLVM's IR, API or output and does not try to be comparable with it; it does try to
avoid the problems LLVM has accumulated, and each decision below names the problem it answers.

This page is the design under discussion. Every section ends with what is **decided**: by the user,
or by Claude under the user's delegation of 2026-12-10. Claude's decisions, each with its
alternatives, its reasons and its trigger for revisiting, are logged in
[`decisions.md`](decisions.md) and cited here as `D<n>`.

## What LLVM gets wrong, and what EMIT does instead

| LLVM | EMIT |
|---|---|
| `undef`, `poison` and `freeze`, with semantics refined over a decade and still the source of miscompiles | One deferred-error value, **poison**, and `freeze`. No `undef`. The semantics are written down, and a reference interpreter executes them |
| Pointer provenance unspecified; `inttoptr`/`ptrtoint` round trips and pointer comparisons miscompile | A stated provenance model, with integer↔pointer casts given meaning in the interpreter |
| The C ABI is the front end's job — every front end re-implements clang's argument classification | **EMIT owns the ABI.** A front end describes a signature in C terms (struct by value, varargs) and EMIT lowers it per target |
| Three instruction selectors (SelectionDAG, FastISel, GlobalISel) and two pass managers | One selector and one pass manager, at every optimisation level |
| TableGen, a separate language for target descriptions | Target descriptions are sysl data, checked by the sysl compiler and built at run time, each form once per thread when first asked for (heap data cannot fold; D900, D2677) |
| 8- and 16-bit targets second-class (AVR and MSP430 limp; the 6502 needed a fork) | Small targets are first-class: legalisation splits any width, `int` may be 16 bits, pointers 16 bits, and few registers is a normal case |
| Wide integers (`i128` division, `i256`) handled unevenly across back ends | Any width is legal in the IR; legalisation lowers every operation for every target |
| Global state (`LLVMContext`, `cl::opt`): hard to run in parallel or embed | No global state. A module is a value; functions compile in parallel; output is deterministic |
| Debug information as metadata that passes silently drop | A source location is a field of every instruction; the verifier checks that one is present (a pass that drops a location is refused); a pass that merges operations fuses their locations, and in test builds every pass is checked to keep each source place, alone or fused, unless it declared deleting the code there (`ir.md` § Source locations, D1470–D1480) |
| Strict floating point (`constrained` intrinsics) bolted on afterwards | The floating-point environment (rounding, exceptions) is an attribute of each operation from the start |
| An unstable C++ API and unversioned textual IR | A stable sysl API, and textual and binary IR forms that carry a version |
| `-O0` that is still slow | Compile speed is a requirement: index-based storage, few allocations, a fast path for unoptimised code |

**Decided (Claude, 2026-12-10, D6):** every row is a commitment, realised in a section of the IR
spec, [`ir.md`](ir.md), or of [`mir.md`](mir.md) and [`aarch64.md`](aarch64.md). A change that would
undo a row needs a superseding entry in the decision log.

## The shape

```
front end (cmit, later sysl, …)
        │  builder API or textual IR
        ▼
      IR  ── verify · interpret · optimise
        │  legalise, select
        ▼
      MIR ── register allocation · scheduling · peephole
        │  encode
        ▼
  object file (ELF, Mach-O) ── link
```

- **IR**: typed SSA with **block parameters** (no `phi`), explicit control flow, explicit memory,
  integers of any width with signedness on the operation (not the type), atomics with orderings, and
  calls carrying their convention. Every operation's overflow is one of: wraps, traps, or produces
  poison — chosen per instruction, never implied.
- **MIR** ([`mir.md`](mir.md)): the same function with virtual registers, then physical ones; target instructions; stack
  slots; register-class constraints. One representation from selection to encoding, and it
  shares its skeleton with the IR (What EMIT takes from MLIR, below).
- **No high-level IR above the IR, inside EMIT.** Aggregates stay memory layouts; structured
  control flow is in the IR itself (below), not in a layer of its own. A front end may keep its own
  high-level IR above EMIT's, as Flang keeps HLFIR, Rust MIR and Swift SIL; array fusion and
  temporary elimination belong there. **Decided (Claude, 2026-12-17, D974).**
  A shared, optional layer for that is designed in [`array.md`](array.md) (D2763).
- **The optimiser** ([`optimizer.md`](optimizer.md)): an acyclic e-graph over the IR's pure
  operations on its effect skeleton, with rules that are proved data and selection done as
  extraction over the same graph (D250, D258).

**Decided (user, 2026-12-06): structured control flow is in the IR from the start.** A function body
may hold structured regions (`if`, `loop`, `block` with exits) beside plain blocks; a front end that
has structure keeps it, and a target that needs it (WebAssembly, GPUs) never has to re-derive it.
LLVM IR has none: its WebAssembly back end rebuilds structure from the CFG (`CFGStackify`, plus a
pass to fix irreducible loops) and its GPU back ends run a structurizer. Only MLIR, a separate
framework in the LLVM project, keeps it (the `scf` dialect).

**Decided (Claude, 2026-12-10, D7):** regions do not go further, to a region-based dataflow form
(RVSDG, below), as the IR's own form. The IR keeps its effect skeleton; explicit state, where an
optimisation wants it, is a derived analysis built on demand and never stored. Revisited if the
e-graph mid-end meets a memory optimisation the skeleton plus that view cannot do.

## Aiming at the newest code-generation ideas

**Decided (user, 2026-12-06): the design must leave room for current research and, later, very
efficient code.** Compile speed matters, but not at the cost of closing these doors:

- **E-graphs / equality saturation** — the mid-end rewrites by adding equalities rather than
  destructively, then extracts the cheapest program, so pass order stops mattering. Cranelift's
  "aegraph" is a production version. Needs pure operations to be separable from effects in the IR.
- **Rewrite rules as data, checked by a solver** — peephole and selection rules written once in sysl,
  each one proved correct (as Alive2 does for LLVM after the fact, and Cranelift's rule-verification
  work does for ISLE). `sysl prove` already speaks Why3; the rules could be its first big client.
- **SSA-based register allocation** — the SSA interference graph is chordal, so allocation and
  spilling decouple and coalescing is principled. Needs SSA kept all the way into MIR.
- **RVSDG** (regionalised value-state dependence graph) — a structured, dataflow form where state
  (memory, I/O) is an explicit value, which makes many optimisations local. EMIT takes it as a
  derived view for the optimisations that want it, not as the IR's form (D7).
- **Copy-and-patch** — a very fast baseline compiler that stitches precompiled templates, for `-O0`
  and JIT use, beside the optimising path.
- **Superoptimisation** (Souper, STOKE) and **learned heuristics** (MLGO's inlining and eviction
  models) — later, as clients of the rule and cost-model interfaces.

What this asks of the IR now: effects explicit on every operation, pure values separable from
effectful ones, SSA preserved into MIR, rules and costs as data rather than code.

## What EMIT takes from MLIR

MLIR is the LLVM project's newer framework for IRs. It is a toolkit for building many IRs, which
it calls dialects, and lowering between them. EMIT is one IR, so it does not take MLIR's
architecture. It takes the structural ideas that make MLIR more modern than LLVM IR, and it leaves
out the ones that would cost EMIT its stated semantics or its compile speed.

**Taken:**

1. **Nested regions.** An operation may own regions of blocks. EMIT's structured control flow is
   this idea, decided above.
2. **Operation properties as data.** In MLIR, passes ask an operation about its traits and
   interfaces instead of switching on opcodes. In EMIT, every opcode has one **descriptor**: its
   effect set, purity, commutativity, whether it is a terminator, whether it names target blocks,
   its region kinds, whether its regions are isolated, and its typing rule. Passes, the verifier and the rule engine read
   descriptors. An opcode is added by writing its descriptor, not by editing every pass. The
   descriptor is ordinary sysl, folded at compile time.
3. **One container from IR to encoding.** In MLIR, lowering is step by step inside one framework.
   In EMIT, the IR and MIR share one function skeleton: the arenas, typed IDs, blocks with
   parameters, regions, locations, use lists, the printer and parser framework, the verifier
   framework and the pass manager. A level supplies only its operation set, its operand kinds and
   its verifier rules. As a result, SSA reaches the register allocator with no conversion,
   locations cannot be dropped at a representation boundary, and every stage prints, parses and
   verifies through the same code (`mir.md § Overview`).
4. **Legalisation as a legal set plus rewrite patterns.** MLIR's dialect conversion declares which
   operations and types a target accepts, then rewrites until everything is accepted. EMIT's
   legality table is that declaration, and legalisation, selection and peepholes all run on one
   pattern engine. The patterns are sysl data, so each one can be proved with `sysl prove`
   (above).
5. **Isolated regions as the unit of parallel work.** A region that cannot refer to values defined
   outside it, such as a function body or an outlined region, may be transformed on its own
   thread. The pass manager schedules work by isolation, not only by function.
6. **Locations that record merges.** MLIR has fused locations, for one operation made from
   several, and call-site locations, for inlined code. EMIT already has inlined-at scopes
   (`ir.md § Source locations`). A **fused** location is added so that CSE, GVN and if-conversion
   keep every source position they merge. A fused location is not built yet, so the verifier checks
   only that a location is present; the survival check that would stay honest with it is
   `foundation.md` ranked item 8 (C13).
7. **Graph regions.** A region kind whose operations are not ordered by SSA dominance. Nothing uses
   it yet. It is reserved for an e-graph held in the IR, and arrives with it (D5).

**Left out:**

- **Open dialects.** If any user may add operations, no one can give them a fixed meaning. The
  interpreter could not run every program, the poison and provenance model would stop at dialect
  boundaries, and the solver could not check rules over operations it has never seen. Those three
  are EMIT's answer to LLVM. EMIT's operation set is **closed** and grows only through its
  specification. Its levels, the core IR and each target's MIR, are fixed by EMIT.
- **Generic operation storage.** MLIR keys attributes by string, dispatches dynamically and
  generates its operations from TableGen. That costs compile speed. EMIT keeps fixed-size records
  in arenas (Storage, below) and descriptors written in sysl.
- **High-level dialects** (`linalg`, `tensor`, `affine`). "No high-level IR above the IR" is
  decided above, and it means inside EMIT (D974): a front end that needs array operations keeps
  them in its own IR and lowers them to EMIT's loops. Polyhedral loop work, if it comes, is an
  analysis over the IR's loops, which stay structured.

**Decided (user, 2026-12-10):** the seven ideas taken above, with a closed operation set and no
open dialects.

**Decided (Claude, 2026-12-10, D4):** a level is a **type parameter** of the shared skeleton,
`Func[L]` over a level trait that supplies the operation type, its descriptor, the operand kinds and
the verifier rules: the IR is `Func[IrLevel]`, AArch64's MIR `Func[A64]`. The IR and each target's
MIR are then separated statically, code over the skeleton is monomorphised with no dispatch, and each
target owns its operation type. It is not a variant of one operation enum. The trait's members and
how far the shared frameworks go are D75 and D76 (`mir.md § Overview`).

**Decided (Claude, 2026-12-10, D5):** graph regions arrive with the first e-graph work, not before.
**Decided (Claude, 2026-12-11, D252):** the e-graph mid-end ([`optimizer.md`](optimizer.md)) holds
its graph in the session and not in the IR, so the kind stays reserved and unbuilt.

## Storage

- Every entity is an index into an arena owned by its function or module: `ValueId`, `BlockId`,
  `InstId`, `TypeId`, `FuncId` — distinct types, not interchangeable integers.
- Types and constants are interned.
- Use lists are dense arrays rebuilt on demand, not linked lists of pointers.
- A function is the unit of parallel work and of caching.

This is deliberately a stress test of sysl: arenas, generics over the ID types, `Buf`-heavy code and
threads.

## Correctness first

- **The verifier comes before any optimisation.** It checks dominance, types, terminators, use-def
  consistency and, on MIR, register constraints and target legality. It can run after every pass.
- **Compilation runs its own checkers, by default** (D194, D195). The object path checks the IR it is
  handed and what each stage makes — the IR verifier, the legality checker, the MIR verifier, the
  allocation checker, the final register and frame checks — and a refusal is an internal error, a bug
  in EMIT reported at compile time rather than a binary that crashes. `--no-verify` turns them off.
- **The reference interpreter is the specification.** It executes IR (poison and provenance
  included); every pass is tested by running programs before and after it.
- **Differential testing**: C programs through cmit → EMIT, against the same programs through host
  clang, compared on their output. A random-program generator and a reducer make it automatic.

## Targets

A target is a sysl value: registers and classes, instructions with encodings and operand
constraints, selection patterns, legal types, the calling conventions, data layout. Behaviour that
cannot be described as data goes in sysl code beside it.

**Decided (user, 2026-12-06): AArch64 first** — this machine's CPU, so programs run natively, speed
can be measured, and Mach-O comes with it.

**Decided (Claude, 2026-12-10, D8): Bitty8 second** — its emulator exists, and an 8-bit target with
16-bit pointers exposes every width assumption early. CRAFT-2 and RV32 follow once the
target-description shape is settled.

**Decided (Claude, 2026-12-11, D129):** many backends, as in LLVM, with the target as a static
contract and one dynamic seam. Each target is its own workspace member (`a64/`, later `bitty8/`,
`rv32/`, `x64/`); shared members never import a target, so a new backend edits no shared code. A
`Target` trait with an associated `Level` supplies the legal table, flattening, selection, register
file, ABI classifier, frame hooks, encoding and object format; allocation, frame layout, branch
relaxation, the object writers and the pass manager are written once, generic over `T: Target`, with
no virtual calls in hot loops. The only run-time choice is a `Backend` interface,
`compile(module, options) -> object`, held in the driver's explicit list: no global registry. Target
identity is structured data (arch, os, abi, typed features), not a triple string. cmit will take C
sizes from the target's data layout. One conformance suite runs against every target: the member
`conform/`, a corpus of C and IR programs with their recorded output and status, held on every path a
target has — the interpreter, natively, its simulator, its emulator — at each level (D1550–D1557,
`backends.md § The conformance suite`).

How a backend is written, meaning the target description with semantics, the checks run on it, the
CC as data, the closed hooks and the bring-up ladder, is in [`backends.md`](backends.md) (D150–D163).

**Decided (Claude, 2026-12-16, D990):** Bitty8 and the 48K are the next targets, ahead of RISC-V. Both
descriptions are built first, and the 48K runs before Bitty8. What the description and the pipeline
must gain for them (flag units as values, register units, slots as allocation locations, guarded
encodings, a per-family legal table, the frame without a link register) and the build plan are in
[`retro-targets.md`](retro-targets.md) (D990–D1009).

## The repository

A workspace (`sysl.hocon`): the back end's members, the front end it is developed against, and
the tools around them.

| member | what it is |
|---|---|
| `cmit/` | the C front end (copied from Bitty8's `cc`), aiming for C17, to grow a lowering into EMIT's IR |
| `ir/` | the IR: module, functions, operations, builder, printer, parser and verifier |
| `interp/` | the reference interpreter |
| `legal/` | legalisation and flattening |
| `backend/` | what every target shares: the `Target` trait, the allocator, the frame layout, the bit patterns |
| `a64/` | the AArch64 target, down to its encoder and its relocation table |
| `obj/` | object files for every target and format: the model, a module's data, the Mach-O writer (D179), EMIT's own format and its relocation engine (`toolchain.md`, D561) |
| `ld/` | `emit-ld`, EMIT's linker: EMIT objects to a signed macOS/arm64 executable (D560–D571) |
| `objdump/` | `emit-objdump`, `emit-nm` and `emit-size`, for EMIT objects of any target |
| `driver/` | a module to an object file on disk and a linked executable, through the system's linker or EMIT's (D572); the native tests (D185) |

The specification is in `docs/`:

| page | what it specifies |
|---|---|
| [`design.md`](design.md) | this page: the reasons and the shape |
| [`ir.md`](ir.md) | the IR: types, values, operations, semantics, text form, verifier |
| [`mir.md`](mir.md) | MIR and the back-end pipeline: legalisation, selection, allocation, frame, encoding |
| [`backends.md`](backends.md) | how a backend is written: the target description, its checks, CC as data, hooks, bring-up |
| [`aarch64.md`](aarch64.md) | the first target: Darwin AAPCS64, selection, frame, Mach-O |
| [`cmit.md`](cmit.md) | lowering C to the IR |
| [`c17.md`](c17.md) | cmit's C17 plan: every C11/C17 change, its design on EMIT, and the parts |
| [`interpreter.md`](interpreter.md) | the reference interpreter, and what a comparison checks |
| [`decisions.md`](decisions.md) | the log of Claude's design decisions, `D<n>`, for the user's review |

Tools worth building, in roughly this order:

1. **`emit` CLI** — `verify`, `run` (the interpreter), `opt` (named passes, IR in and out), `compile`
   (IR to object or executable), `--dump-after <pass>`.
2. **The reference interpreter**, as a library the CLI and the tests both use.
3. **A C test corpus runner** — C programs with their expected output, each run through
   cmit → EMIT.
4. **A random program generator** (C and IR) for differential testing.
5. **A reducer** — shrinks a failing IR or C program to a minimal case.
6. **An object-file inspector** for the ELF and Mach-O EMIT writes.

## Roadmap

1. IR data model, textual form (printer and parser), verifier.
2. **The thin slice, end to end, before any optimisation**: one small C file through cmit, the
   verifier, the interpreter, legalisation, selection, allocation, the frame, encoding and a Mach-O
   object, linked and run natively. It holds a loop with block arguments, a struct passed by value
   to a function in a *separately compiled* object (clang's, and the other way round), a checked
   integer operation, a trap with its source location, and one odd width (`i13` arithmetic, an
   `i65` carry) so host-width assumptions show up while the code is small. Each stage is only as
   wide as the slice needs.
3. Widen every stage: the whole IR in the interpreter, the C corpus through cmit, the full AArch64
   selection table and calling convention ([`mir.md`](mir.md), [`aarch64.md`](aarch64.md)).
4. Pass manager, dominators, liveness; `mem2reg`, constant folding, DCE, CFG simplification, SCCP,
   GVN — each checked against the interpreter (`interpreter.md § What a comparison checks`).
5. The second, very different target.
6. Better allocation, scheduling, inlining, loop passes; ELF; debug information; LTO.
