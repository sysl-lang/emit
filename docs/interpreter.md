# The reference interpreter

The interpreter executes EMIT IR exactly as [`ir.md`](ir.md) defines it, and is the oracle every
pass and every target is tested against. It is not fast and need not be; it is **complete**:
every value, every mode, poison, provenance and every item of the undefined-behaviour list.
Everything here is **proposed**.

## What it is for

- **The specification, executable.** Where the interpreter and `ir.md` disagree, one has a bug.
- **Testing passes.** A function is run before and after a pass on the same inputs; the results,
  the output and the trap or UB report must agree, or the pass may only have refined a UB run.
- **Testing targets.** Legalised IR runs in the interpreter too (`mir.md § Legalisation`), and native
  code from the AArch64 back end is compared with it.
- **Running C.** cmit's corpus runs here before EMIT has any back end.

## Values

| IR value | interpreter value |
|---|---|
| `iN` | its bits (one `u64` per 64, as the module's constants are held) and a poison flag |
| float | its IEEE bits and a poison flag; arithmetic in the format's own precision and rounding mode, including `f16`, `bf16` and `f128` in software |
| `ptr` | an address, a provenance (an allocation, or none, or "wildcard over the exposed set" for `ptr.from_exposed` before it is resolved), and a poison flag |
| vector | one of the above per lane |

Poison is exact: an operation's result is poison by the IR's rules and no others, and `select`
and `freeze` follow their own. `freeze` of poison picks zero, or a seeded random value under
`--freeze=random`; running both ways catches a program that depends on the choice.

## Memory

- An **allocation** is a global, a stack slot, an `alloca`, or the result of a function marked
  `allocates` (`malloc` among the host functions). Each has an id, a base address, a size, a
  liveness flag and an exposed flag.
- **Addresses are concrete and deterministic**: allocations are laid out in a simulated address space
  with gaps between them, so address arithmetic and `ptr.expose` behave as on a machine, and the run
  is reproducible.
- Each byte holds its value, a poison flag, and, when it is part of a stored pointer, a
  **provenance fragment** (which allocation, which byte of the pointer), so a pointer copied byte by
  byte keeps its provenance and a pointer rebuilt from integers does not.
- A `load` or `store` checks the access against its provenance (UB 1) and its alignment (UB 2)
  before touching anything.

## Undefined behaviour and traps

The run ends with one of: the function's results, a **trap** (with its location and kind), or an
**undefined-behaviour report** naming the list item, the operation, its location, and for a memory
fault the allocation and the offset. Each item of `ir.md § Undefined behaviour` has its check:

| item | checked by |
|---|---|
| 1 out-of-provenance or dead access | the provenance and liveness of every access |
| 2 misaligned access | the address against the stated alignment |
| 3 poison at a decision | every branch condition, selector, address, callee, `trap`-mode divisor |
| 4 data race | vector clocks per thread, a last-access record per byte |
| 5 `unreachable` | reaching it |
| 6 a call that does not match its callee | the call's signature against the callee's |
| 7 a broken promise | `noalias` (the accesses through each), `nonnull`, `readonly`, `assume` |

## Threads

Threads run one at a time, switching only at `sync` operations, by a seeded schedule; the same seed
replays the same interleaving. Happens-before is tracked with vector clocks, so a race is reported
whether or not the schedule made it visible. Weak-memory outcomes (`relaxed` reordering) are not
explored here.

## Calls out of the module

A `decl` without a body is looked up among the **host functions**, written in sysl inside the
interpreter, with exactly the IR's semantics: enough of libc for the C corpus (`printf` family,
`puts`, `putchar`, `malloc`/`calloc`/`realloc`/`free`, `memcpy`/`memmove`/`memset`/`memcmp`,
`strlen` and the string functions, `exit`, `abort`), each checking its own preconditions as UB. A
call to an unknown function is an error naming it.

## How it runs

The interpreter walks the IR directly over the function's arenas: a frame holds a value per
`ValueId`; a block's operations run in order; structured regions run as nested loops over their
blocks, `break`/`continue`/`yield` unwinding to the region they name. Use lists and dominance are not
needed to execute, only the verifier's guarantee that the function is well formed, so the
interpreter runs only verified modules.

`emit run file.emit [--entry @main] [--freeze=random] [--seed n] [-- args…]` runs a module; `main`'s
`argc`/`argv` are built in interpreter memory.

## Open

1. Exploring weak-memory outcomes (a model checker) as a separate tool.
2. Whether host functions should instead be IR, written once and linked in.
