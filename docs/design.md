# EMIT — design

EMIT is a compiler back end written in sysl: a library that takes a program in its own intermediate
representation and produces machine code, object files and executables. It is a fresh design. It
owes nothing to LLVM's IR, API or output and does not try to be comparable with it; it does try to
avoid the problems LLVM has accumulated, and each decision below names the problem it answers.

This page is the design under discussion. Every section ends with what is **decided** and what is
**open**.

## What LLVM gets wrong, and what EMIT does instead

| LLVM | EMIT |
|---|---|
| `undef`, `poison` and `freeze`, with semantics refined over a decade and still the source of miscompiles | One deferred-error value, **poison**, and `freeze`. No `undef`. The semantics are written down, and a reference interpreter executes them |
| Pointer provenance unspecified; `inttoptr`/`ptrtoint` round trips and pointer comparisons miscompile | A stated provenance model, with integer↔pointer casts given meaning in the interpreter |
| The C ABI is the front end's job — every front end re-implements clang's argument classification | **EMIT owns the ABI.** A front end describes a signature in C terms (struct by value, varargs) and EMIT lowers it per target |
| Three instruction selectors (SelectionDAG, FastISel, GlobalISel) and two pass managers | One selector and one pass manager, at every optimisation level |
| TableGen, a separate language for target descriptions | Target descriptions are sysl data, checked by the sysl compiler and folded at compile time |
| 8- and 16-bit targets second-class (AVR and MSP430 limp; the 6502 needed a fork) | Small targets are first-class: legalisation splits any width, `int` may be 16 bits, pointers 16 bits, and few registers is a normal case |
| Wide integers (`i128` division, `i256`) handled unevenly across back ends | Any width is legal in the IR; legalisation lowers every operation for every target |
| Global state (`LLVMContext`, `cl::opt`): hard to run in parallel or embed | No global state. A module is a value; functions compile in parallel; output is deterministic |
| Debug information as metadata that passes silently drop | A source location is a field of every instruction; the verifier checks it survives |
| Strict floating point (`constrained` intrinsics) bolted on afterwards | The floating-point environment (rounding, exceptions) is an attribute of each operation from the start |
| An unstable C++ API and unversioned textual IR | A stable sysl API, and textual and binary IR forms that carry a version |
| `-O0` that is still slow | Compile speed is a requirement: index-based storage, few allocations, a fast path for unoptimised code |

**Decided:** none yet. **Open:** this list is the starting point for the IR spec; each row becomes a
section of it.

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
- **MIR**: the same function with virtual registers, then physical ones; target instructions; stack
  slots; register-class constraints. One representation from selection to encoding.
- **No high-level IR to start with.** Structured control flow, aggregates and loops are a possible
  later layer above the IR (for WebAssembly or GPU targets); adding it later costs nothing the
  two-level design depends on.

**Open:** whether the IR keeps structured regions optionally from the start (cheap now, valuable for
WebAssembly later).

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
- **The reference interpreter is the specification.** It executes IR (poison and provenance
  included); every pass is tested by running programs before and after it.
- **Differential testing**: C programs through cmit → EMIT, against the same programs through host
  clang, compared on their output. A random-program generator and a reducer make it automatic.

## Targets

A target is a sysl value: registers and classes, instructions with encodings and operand
constraints, selection patterns, legal types, the calling conventions, data layout. Behaviour that
cannot be described as data goes in sysl code beside it.

**Open — the first target.** My recommendation is **AArch64 first**, because it is this machine's
CPU: programs run natively, real speed can be measured, and Mach-O is needed anyway. **Bitty8 second**
— its emulator already exists, and an 8-bit target with 16-bit pointers exposes every width assumption
early. CRAFT-2 and RV32 follow as soon as the target-description shape is settled.

## The repository

A workspace (`sysl.hocon`): the back end's members, the front end it is developed against, and
the tools around them.

| member | what it is |
|---|---|
| `cmit/` | the C99 front end (copied from Bitty8's `cc`), to grow a lowering into EMIT's IR |
| *core members, to be named once the IR spec settles* | IR, verifier, interpreter, passes, MIR, targets, object writers |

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
2. The reference interpreter; cmit lowers C to the IR, and the corpus runs in the interpreter.
3. Pass manager, dominators, liveness; `mem2reg`, constant folding, DCE, CFG simplification, SCCP,
   GVN.
4. MIR, selection, a linear-scan allocator, encoding, Mach-O: the first native target.
5. The second, very different target.
6. Better allocation, scheduling, inlining, loop passes; ELF; debug information; LTO.
