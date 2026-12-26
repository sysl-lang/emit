# The reference interpreter

The interpreter executes EMIT IR exactly as [`ir.md`](ir.md) defines it, and is the oracle every
pass and every target is tested against. It is not fast and need not be; it is **complete**:
every value, every mode, poison, provenance and every item of the undefined-behaviour list.

**Decided (Claude, 2026-12-10, D49):** the design on this page, with D1's NaN rule among the
choices; the reasons are in the decision log, [`decisions.md`](decisions.md).

## What it is for

- **The specification, executable.** Where the interpreter and `ir.md` disagree, one has a bug.
- **Testing passes.** A function is run before and after a pass on the same inputs, and the two
  runs are compared by the rules below.
- **Testing targets.** Legalised IR runs in the interpreter too (`mir.md § Legalisation`), and native
  code from the AArch64 back end is compared with it.
- **Running C.** cmit's corpus runs here before EMIT has any back end.

## What a comparison checks

A pass is correct when the transformed program **refines** the source: every outcome it can have is
an outcome the source could have had. Equality is the special case for runs with no choices in them.

- **An outcome** is the observable trace — output written, calls to host functions with their
  arguments, `volatile` accesses — followed by how the run ended: results, a trap of a given kind at
  a given location, or undefined behaviour. A step or recursion limit is not an outcome; a run that
  hits one is *inconclusive* and is reported as such, never as a pass or a failure.
- **A defined, deterministic run** (no `freeze` of poison, one thread) must give exactly the same
  outcome before and after. A trap must keep its kind and the trace before it.
- **A source run that reaches undefined behaviour** permits any outcome from that point on; the
  transformed run must still match the trace up to it.
- **Choices** — a `freeze` of poison, the sign and payload of an arithmetic NaN result, a `cmpxchg`
  comparing a poison side, a thread schedule — make a set of outcomes. A seeded run is one sample of
  the set, and a sample of the transformed program must be *allowed* by the source, not equal to the
  source's sample under the same seed. **Built (Claude, 2026-12-17, D1430–D1439):** the interpreter
  **enumerates** the choices (`interp/…/choice.sysl`) and checks set inclusion directly: merging two
  freezes into one passes (it removes outcomes), splitting one freeze into two fails (it adds them),
  and swapping the operands of an `fadd` passes although the NaN it gives may change. A
  `ptr.from_exposed` is not a choice here: the interpreter's gaps leave it one candidate at most
  (D91, D1434).

**What is enumerated and what is sampled (D1430–D1435).** A run is replayed from a *script*, the
alternative to take at each choice point it meets, and the default run takes the first everywhere, so
every caller that does not enumerate sees exactly what it saw before. `enumerate` walks the tree depth
first, one run per path, up to a budget of runs (256 unless the caller says otherwise).

| choice point | alternatives |
|---|---|
| `freeze` of a poison `i1`–`i8` | every value: the first zero (or the seeded value under `--freeze=random`), each next one more |
| `freeze` of a poison wider integer, `f32`, `f64` or `ptr` | **sampled**: one alternative, zero or the seeded value |
| an arithmetic NaN result, where its bits are first read | the canonical quiet NaN, then each NaN operand's payload quietened (converted to the result's format), each with either sign |
| a `load.indet` of an integer with one byte nobody wrote, or an atomic access that settles one | every value of the bits the integer has in that byte, the first zero (or the seeded value) |
| a `load.indet` or an atomic access with more such bytes than one, or of a float or a pointer with any | **sampled**: one alternative, zeros or seeded bytes |
| a `cmpxchg` whose expected value is poison | equal, or not, the first as `same_value` takes it |
| which of several threads goes on | under `Options.all_schedules`, each that can; otherwise **sampled**, one point for the whole schedule (D2258) |
| the first access weaker than `seq_cst`, or `cmpxchg.weak`, of a run of several threads | **sampled**: what an interleaving cannot show (D2259) |

A NaN result is held *pending*: the operations whose answer does not depend on a NaN's bits (the
float arithmetic, comparisons and conversions to integers, `select`, `freeze`, passing to a block, a
region, a caller or a callee with a body) keep it pending, and every other operation decides it (D1432).
A NaN made from a pending NaN may take its payload, so deciding the one decides the other first, and
`fneg` and `fabs` of one read it through a sign operation; the outcomes are exactly the combinations
the IR allows, and a NaN never read costs no run. At most 4,096 NaNs are held and a chain of sources
is at most 64 long; past either, a NaN is decided where it is made.

A set is **complete** when its runs are every outcome the function can have. It is incomplete, with
the first reason kept, when a run meets a sampled choice point, when the budget ends the walk, when a
run meets more than 65,536 choice points, or when a run is inconclusive or cannot be made. `included`
(D1436) holds each run after to some run before, by the caller's refinement of a pair: an outcome
outside a *complete* set before is a refutation; anything undecided — an incomplete set either side, a
pair that proves nothing — is *unknown*, never a pass. Translation validation (`opt/…/validate.sysl`,
D1437) and the fuzzer's oracle (`fuzz/…/oracle.sysl`, D1438) both compare by it. Wider freezes stay
sampled: their sets are 2¹⁶ runs and up, and a symbolic treatment of a frozen value (solving for the
outcomes it can reach) is not built.

- **NaN results** (`ir.md § Floating point`, D1, D1432): an arithmetic operation whose result is a
  NaN gives one of the canonical quiet NaN (positive, only the quiet bit set in the payload) and each
  NaN operand's payload quietened, with either sign; a single run takes the canonical NaN. Native code
  is compared the same way: AArch64's NaN (the first NaN operand's, quietened) is one allowed outcome.
  `fneg`, `fabs`, `bitcast`, `select`, loads and stores keep the payload exactly and make no choice.

A run's outcome counts the choice points it met (`Outcome.choices`): a `freeze` of poison, a NaN
decided, a poison comparison, a sampled point included (**Decided (Claude, 2026-12-17, D1439)**,
superseding D1019's count of freezes alone). A run with none is deterministic, and equality is owed.
A run with some is one run of its set.

Two executions of one `freeze` operation choose independently; the uses of one result all see the
same choice. So a pass may merge two `freeze` operations, or hoist a loop-invariant one out of a loop (the
iterations then share one choice, which removes outcomes), but may never duplicate one or sink it
into a loop.

## Values

| IR value | interpreter value |
|---|---|
| `iN` | its bits (one `u64` per 64, as the module's constants are held) and a poison flag |
| `f32`, `f64` | its IEEE bits in an integer's words, a poison flag and a float mark; arithmetic in the format's own precision, rounding in the operation's mode and raising its flags (D542, D544); a NaN result by the rule above |
| `f16`, `bf16`, `f128` | not interpreted: an operation reading or making one is refused by name |
| `ptr` | an address, a provenance (an allocation, or none, or "wildcard over the exposed set" for `ptr.from_exposed` before it is resolved), and a poison flag |
| vector | one of the above per lane, each with its own poison flag. An operation is done a lane at a time from lane 0, each as the scalar operation of its lanes; the first that traps or is undefined ends the run. **Decided (Claude, 2026-12-24, D2503)** |

Poison is exact: an operation's result is poison by the IR's rules and no others, and `select`
and `freeze` follow their own. `freeze` of poison picks zero, or a seeded random value under
`--freeze=random`; running both ways catches a program that depends on the choice. The random value
is drawn from `sysl.rand`'s generator seeded with `--seed`, a 64-bit draw per word, least significant
word first, cut to the width.

**Decided (Claude, 2026-12-10, D82):** an integer is its words, as a constant's, and one poison flag;
a poison value's words are zero. A value of a type not interpreted (`f16`, `bf16` and `f128`)
has width 0, and an operation reading one is refused by name. **Decided (Claude, 2026-12-11,
D300–D304):** an `f32` or `f64` is its bits in the same words with a float mark, so every operation
that only moves a value keeps a NaN's payload; the rounding operations are the host's own arithmetic
in the value's format, and `itof` and `ftoi` are computed on the bits for an integer of any width; an
arithmetic NaN result is always the canonical quiet NaN (the earlier text's host-dependent choice and
its `--nan=random` are not built). **Decided (Claude, 2026-12-12, D542, D544, D545), superseding
D303:** the machine holds the floating-point environment — the rounding mode's code and the five flags,
starting from the default — which the four `fenv.*` operations read and write; a `dyn` operation rounds
in the mode held and an `observe` one raises its flags into those held, while an `ignore` one's are
dropped. The four modes the hardware has are the host's own arithmetic in a `@strict_fp` body, the
host's mode set through `sysl.fenv` and its flags read back; `rna` is computed in a wider format and
rounded by hand (`round_bits`), which also rounds `itof` from an integer of any width in every mode;
the exact operations' flags are computed from their operands. Underflow is detected before rounding,
as the AArch64 host detects it (D546). The C library's functions the interpreter hosts (`sqrt`,
`fmod`, `fabs`) follow the environment and raise their flags, as libSystem's do.
A `ftoi.*.trap` out of range ends the run as `trap (conversion)`. **Decided (Claude, 2026-12-10, D90):**
a pointer is its address in the same words, the target's pointer width (8 to 64 bits, whole bytes),
and its provenance, an allocation or none; `ptr.from_exposed` resolves at the cast (D91), so no
wildcard is held. `freeze` of a poison pointer gives an address with no provenance (`null`, or a
seeded one), and a returned pointer is written `ptr 0x10028 ($s in @main + 4)`. **Decided (director,
2026-12-10, D87, superseding D83):** a poison operand in a `trap` mode is undefined behaviour, item 8;
a `flag` mode gives a poison value and a poison flag (`ir.md § Integer arithmetic`).

## Memory

- An **allocation** is a global, a stack slot, an `alloca`, or the result of a function marked
  `allocates` (`malloc` among the host functions). Each has an id, a base address, a size, a
  liveness flag and an exposed flag.
- **Addresses are concrete and deterministic**: allocations are laid out in a simulated address space
  with gaps between them, so address arithmetic and `ptr.expose` behave as on a machine, and the run
  is reproducible.
- A fresh allocation's bytes are poison until written (`ir.md § Poison and freeze`).
- Each byte holds its value, a poison flag, and, when it is part of a stored pointer, a
  **provenance fragment** (which allocation, which byte of the pointer), so a pointer copied byte by
  byte keeps its provenance and a pointer rebuilt from integers does not.
- A `load` or `store` checks the access against its provenance (UB 1) and its alignment (UB 2)
  before touching anything.
- A poison byte also says whether nobody wrote it or poison was stored in it. A `load.indet` chooses a
  value for each of the first kind and gives poison for one of the second; it leaves the memory as it
  was, still poison to a plain load. An atomic access chooses for both and writes what it chose into the
  memory (`ir.md § Memory`, D2350, D2352). A comparison of two memories holds the kinds apart: a byte
  nobody wrote may become any value, and not stored poison. So a program that reads an atomic object
  nobody wrote is not reported, and `--freeze=random` shows one that depends on what it reads.

**Decided (Claude, 2026-12-10, D90):** the layout. No address below `0x10000` is allocated, so `null`
and small integers reach nothing; in an address space smaller than 2²⁰ bytes the floor is a
sixteenth of it, `0x1000` at 16 bits, so a 16-bit target's module still runs (**Decided (Claude,
2026-12-17, D1216)**). Globals are laid out first, in the module's order, then a
zero-byte allocation for each function's address, then one for each function whose labels are named or
gone to, an address four bytes on for each label (D2455): nothing may be read there, and `br.label` compares
the address it is given with them; slots when their call starts; `alloca`s, heap
allocations and marks when made. Each allocation leaves 16 bytes free before it and sits at a
multiple of its alignment that is **never a multiple of twice it**, so an access stating more
alignment than its allocation promises is misaligned from its first byte, whatever the run. A dead
allocation keeps its identity, so every use after free is caught; its address is handed out again
only as a machine's stack would: after a `stack.restore`, or a call's return, that leaves nothing
made since the mark, or since the call began, alive (D241, D323). A slot that some `slot.end` names has,
from the first time its activation gives a pointer to it away until the next end, a second identity that
those pointers carry: accesses through either reach the same bytes, and the end kills the second alone, so a
pointer kept past the end is caught, `$s in @f is dead: a `slot.end` ended what it held`, while the
activation's own go on (D2554). A byte holds its value, a poison flag
and a fragment (the stored pointer's allocation and the byte's index in it); a pointer loaded keeps
its provenance only when its bytes are one pointer's fragments, in order. A load of any other type
exposes the allocation of every fragment among its bytes, poison or not (D94); a pointer load, a
`copy`, and `memcmp` and `strlen`, which return no bytes, expose nothing. A stack slot is named
`$s in @f`, an `alloca` `alloca #k in @f`, a heap allocation `@malloc #k` (k counts every
allocation of the run), a mark `mark #k in @f`. A call of a variadic function lays the arguments
after its parameters out in an allocation of its own, `the variadic arguments of @f`, in Darwin
AArch64's slots (8 bytes at 8, a wider value aligned to its size up to 16), which dies with the call;
`va.start` points a list at it, `va.arg` reads a slot and moves the list on, and `va.end` writes
poison into the list, so reading past the last argument, or through an ended or never-started list,
is caught (D220). The live allocations may hold `max_bytes` (16 MiB by
default); a run that needs more, or fills the address space, is inconclusive. A mark is an
allocation of no bytes recording how many `alloca`s its activation had made, so no access goes
through it; restoring it frees those made since and the marks taken since.

An undefined-behaviour report for memory names the operation's role, the allocation and the offset:
`load: 4 bytes at offset 6 leave $s in @main, which has 8`, `copy: its source: the pointer is null`,
`store: @malloc #10 is dead: @free freed it`, `store: @g is constant`, `load: the address 0x10026
($s in @main + 2) is not a multiple of 4`, `call: @free of @malloc #10 + 1, which is not its start`.
An `extern` global has an address but no bytes, so reading or writing one is an error, not an
outcome.

**Decided (Claude, 2026-12-10, D113):** a global of a layout is one allocation of its layout's size, at
the stricter of the layout's alignment and the global's own. Every byte starts as zero (`ir.md §
Functions, globals and attributes`: a byte no piece names is zero, so `{}` is all zeros), not poison,
and each piece is then written: a byte string's bytes at its offset, a constant over its store size
(⌈N/8⌉ bytes, little-endian, an `i13` as two bytes with the bits above 13 zero), a float as its bit
pattern, a pointer constant as pointer fragments with the provenance of its target, which may be a
global defined later or a function. A poison constant leaves its bytes poison. A constant layout
global is read-only as any constant global is; an `extern` one, with no pieces, has no bytes. A
vector is written lane by lane, a poison lane's bytes poison (D2503).

## The noalias promise

**Decided (Claude, 2026-12-23, D2334, D2335).** What `ir.md` § The noalias promise says is checked as it is
said (`interp/…/alias.sysl`):

- Each activation gives the pointer it receives as a `noalias` parameter a **tag** of its own, whose parent
  is the tag the pointer had. A pointer value carries its tag beside its provenance, and a stored pointer's
  fragments carry it too, so it goes wherever provenance goes, and nowhere else. Derived from the parameter
  means: the tag is the parameter's or a descendant of it.
- `ptr.from_exposed` gives a tag of another kind, which is on **neither** side of a parameter exposed before
  the cast and outside every other.
- Each byte keeps its **last write**: its pointer's tag, how many tags there were (so whether an activation
  had begun), its thread and epoch, and the operation. Reads are not recorded.
- An access is held to every tag in force that it or the last write is derived from. A write on the other
  side ends the run:
  `store: 4 bytes at offset 0 of @x are written through a pointer derived from noalias parameter 0 of @f,
  and were written through one that is not at 3:1 in @f: store`. A read on the other side reads poison, and
  the first one is kept in `Outcome.hidden`; a run that ends in item 3 or 8 after one says so
  (`br.if: its condition is poison; a noalias promise made a read poison at …`).
- In a run of several threads, a write is during the activation unless it happens before its start, by the
  clocks of § Threads.

**The cost.** Nothing of it exists until a run calls a function with a `noalias` parameter: an access tests
one empty field, and a value is a word longer. A loop of loads and stores and one that moves a pointer through
memory together retire 2.0 % more instructions than before, and 1.8 times as many with the first loop's
parameter `noalias` as well. Nothing is recorded while no such activation is in progress, but in a run of several threads
that may start one. The run may make 16,777,215 tags, the most a fragment holds (`Options.max_tags` sets
fewer); a run that needs more is inconclusive: `the limit of N noalias tags was reached`.

## The effects promise

**Decided (Claude, 2026-12-25, D2626).** A call of a function with fewer than all effects (`ir.md` § Effects) is
held to them while it is in progress (`promise.sysl`), a function outside the module and the target of a
`tail call` included. Broken, the report names the function and the effect it lacks: `@f is called without the
effect `writes`, and leaves byte 0 of @x changed`.

| effect | what needs it |
|---|---|
| `reads` | a read of memory from before the call that is not `constant` |
| `writes` | a byte from before the call holding something else at the return; heap memory made and left; heap memory from before that it frees |
| `exposes` | exposing an allocation from before the call that was not exposed |
| `sync` | an atomic, a fence, a volatile access, `ptr.from_exposed`, a thread function, output |
| `fpenv` | another environment at the return than at the call; an operation reading one that is not the default, unless the function has `reads` |
| `traps` | a trap |
| `control` | ending the program or the thread |

- **A write is judged at the return**, against what the byte held at the call: nobody can see a change that was
  put back.
- **The struct a call returns through memory and the ones passed by value are the caller's**, as `ir.md` gives them
  to the call and not to the function.
- **The function a run starts in** is held to nothing, as nothing called it.
- **A call that never returns** is not seen, since no finite run can: the run is inconclusive, as any that reaches
  the step limit. A promise to return is the one part of this that is believed without a check.

**The cost.** Nothing of it exists until a run calls such a function. After that an access looks at the innermost
call that may not make it and no others, whatever the depth, unless it reaches a struct being returned.

## Undefined behaviour and traps

The run ends with one of: the function's results, a **trap** (with its location and kind), or an
**undefined-behaviour report** naming the list item, the operation, its location, and for a memory
fault the allocation and the offset. Each item of `ir.md § Undefined behaviour` has its check below,
and every one is built except item 7's reserved promises, `nonnull` and `readonly`:

| item | checked by |
|---|---|
| 1 out-of-provenance or dead access | the provenance, liveness and bounds of every access (a host function's too), a store's target against `constant`, every `free` and `realloc` against the live heap allocations' starts, every `stack.restore` against its activation's live marks |
| 2 misaligned access | the address against the stated alignment |
| 3 poison at a decision | every branch condition, selector, address, callee, length, `alloca` size, mark, host function argument, and byte a host function decides on |
| 4 data race | in a run of several threads, every access against the earlier ones of the same bytes, by a vector clock per thread; both accesses are named (§ Threads) |
| 5 `unreachable` | reaching it |
| 6 a call that does not match its callee, or a jump to no label | the call's signature against the callee's; the address `br.label` is given against its function's labels |
| 7 a broken promise | `assume`; the ranges of a `copy` and a `memcpy` against each other; a runtime division's zero divisor and MIN / −1; every write against the last write of each byte and the `noalias` parameters in force (§ The noalias promise); what a call does against its function's effects (§ The effects promise). `nonnull` and `readonly` are reserved (`ir.md` § Reserved promises and attributes, D970), so nothing checks them |
| 8 poison in a trap mode | every operand of a `trap`-mode operation, a division's dividend and divisor included, before any overflow or zero check; the report names the first poison operand (`add.trap.s: operand 1 is poison`) |

A trap's kind is `overflow` (a `trap`-mode operation), `division by zero`, `division overflow` (MIN /
−1) or `trap` (the operation). A host function decides on its arguments (what to write, what status
to exit with), so a poison argument is item 3, and a declaration whose signature is not the host's is
item 6 at the call. An outcome is written as one line, and the tests assert it exactly:

```
ret i32 7, i65 0x10000000000000000
exit 3
trap (overflow) at "f.c":3:9 in @main: add.trap.s
UB 3 (poison at a decision) at 4:5 in @main: br.if: its condition is poison
inconclusive: the call-depth limit of 10000 frames was reached
error: `load` of f128 is not interpreted yet; 2:3 in @main
```

An **error** is not an outcome of the program: the text did not parse or verify, there was no entry
function, or the run reached something the interpreter does not run yet.

**Decided (Claude, 2026-12-10, D85):** the outcome and the limits. **Decided (Claude, 2026-12-10,
D86):** `putchar` and `exit` as the first host functions, their signatures and arguments checked.
**Decided (Claude, 2026-12-10, D93):** the memory host functions, below.

## Threads

Threads run one at a time, each on a stack of its own over the one memory, by a seeded schedule; the
same seed replays the same interleaving. Happens-before is tracked with vector clocks, so a race is
reported whether or not the schedule made it visible. A run of one thread records nothing and is the run
it always was.

**How threads begin and end (D2250, D2252).** `run_threads` starts several functions of a module at
once, a thread each, with nothing ordering one with another. A program makes its own through the pthread
functions (§ Calls out of the module). Thread 1 is the first function; the rest are numbered as they are
made, 256 at most. The run ends when every function it was given has returned, with their results in the
threads' order, so a `main` that returns ends the threads it made, as a C program's does. A function
that ends by `pthread_exit` leaves the others running, and the run then ends with status 0 after the last
thread. `exit`, a trap and undefined behaviour end every thread.

**The schedule (D2251).** A thread is picked before each operation another thread could notice: a `sync`
one (an atomic, a fence, a `volatile` access), a call out of the module, a thread's last return, `trap`
and `unreachable`. The seed picks among the threads that can go on, each as likely as another, from
numbers apart from the ones `freeze` draws. Three things vary it:

- `Options.preempt` picks before every memory access too. No program without a race can tell; in one with
  a race it changes which accesses meet first.
- A thread that runs 4,096 operations without a pick gives up its turn, so one that spins on a plain
  variable, which is a race, lets the other thread reach the store.
- `Options.all_schedules` makes each pick a choice point, so `enumerate` and `enumerate_threads` run
  every schedule (D2258). A thread that waits by spinning has endless schedules, and the budget or the step
  limit ends the walk.

A trap other than the `trap` operation (an `add.trap.s` that overflows) is not a place to switch, so a run
may miss the outcome where another thread wrote something just before it.

**Waiting for ever.** When every thread left waits to join another, the run is inconclusive, since a
program that never ends has no outcome: `inconclusive: deadlock: thread 1 at 9:2 in @main: call, which waits
for thread 2; thread 2 at …`. Threads that wait by spinning run until the step limit, and the report then
says where each one is.

**Happens-before (D2253, D2254).** Each thread has a vector clock, and moves to a new epoch when it
releases. An atomic value carries the clocks of the releases whose sequences it belongs to:

| operation | effect on the clocks |
|---|---|
| a releasing store or read-modify-write | the value carries the thread's clock |
| an acquiring load or read-modify-write | the thread's clock joins those the value carries |
| a release fence | later non-releasing stores of the thread carry the clock it had at the fence |
| an acquire fence | the thread's clock joins those its earlier non-acquiring reads met |
| a `seq_cst` fence | both; on its own it orders the values read, which the interleaving does, and no plain access |
| a store | the value keeps only the releases of its own thread (C17's release sequence) |
| a read-modify-write | the value keeps the releases of every thread |
| a `cmpxchg` | a read-modify-write of its success ordering, or a load of its failure ordering |
| `pthread_create`, `pthread_join` | the new thread starts from its maker's clock; the joiner takes the ended thread's |

`fence.signal` orders nothing between threads.

**The race check (D2255, D2256).** Every byte keeps the accesses a later one could race with: the thread,
its epoch, whether it wrote, whether it was atomic, its extent and its operation. Two conflict when one
writes and they are not atomic accesses of exactly the same bytes, so atomic accesses of different sizes
race as plain ones do (D482). Host functions' accesses are checked too; `free` and `realloc` count as a
write of the whole block, and `calloc`'s zeros as writes. The report is item 4, at the later access:

```
UB 4 (data race) at 5:1 in @r: load: thread 2's read of 4 bytes at offset 0 of @x is not ordered with thread 1's write of 4 bytes at offset 0 at 2:1 in @w: store
```

Only accesses that ran are compared, so a schedule that never reaches one of the two reports nothing. The
end of a slot's life is not an access: a thread using another's dead slot is caught as item 1, when it
does so after the slot died.

**What an interleaving cannot show (D2259).** Every read gives the newest value, so a run is always one that
sequential consistency allows. These outcomes are allowed by the IR and never shown:

- **store buffering**: two threads that each store and then load the other's variable both reading the old
  value, which every ordering but `seq_cst` allows;
- **load buffering** and any other reordering of `relaxed` accesses to different variables;
- **a stale read**: a load giving an older value than the newest one, where happens-before allows it, and
  so two readers that disagree on the order of two writers' stores;
- **a spurious failure** of `cmpxchg.weak`.

So a race that only such an outcome leads to is missed. A set of runs that met an ordering weaker than
`seq_cst`, or a `cmpxchg.weak`, is marked incomplete (`what `relaxed` allows beyond an interleaving is
sampled`), even over every schedule. A program with no race whose atomics are all `seq_cst` has no other
outcomes, and its set is complete. The weaker outcomes are for a **separate tool**, later, reusing the
interpreter's step function: stateless model checking of RC11 (the IR's model) in the GenMC style (D50).
The AArch64 atomic mapping is checked on its own against the published RC11-to-Armv8 mappings with `herd7`
litmus tests.

**What a thread has of its own (D2257).** Thread 1's copy of a `thread_local` global is the global, so a
single-threaded program runs as it does on the machine (D613). Every other thread gets copies made from the
initialisers when it starts (`@t of thread 2`), which end with it. Another thread may reach one through a
pointer, and races on it as on any memory. A new thread starts in its maker's rounding mode and status
flags (C17 § 7.6p2), and changes only its own.

## Calls out of the module

A `decl` without a body is looked up among the **host functions**, written in sysl inside the
interpreter, with exactly the IR's semantics: enough of libc for the C corpus (`printf` family,
`puts`, `putchar`, `malloc`/`calloc`/`realloc`/`free`, `memcpy`/`memmove`/`memset`/`memcmp`,
`strlen` and the string functions, `exit`, `abort`), each checking its own preconditions as UB. A
call to an unknown function is an error naming it.

**Provided now (D86, D93):** `putchar`, `exit`, `malloc`, `calloc`, `realloc`, `free`, `memcpy`,
`memmove`, `memset`, `memcmp` and `strlen`, with `size_t` the pointer's width (`(i64) -> ptr` for
`malloc` on a 64-bit target). A heap allocation is aligned to 16 and its bytes are poison (`calloc`'s
zero). `malloc(0)` is a unique allocation of no bytes; a size above half the address space, or a
`calloc` product that overflows, gives `null`; `realloc(p, 0)` frees `p` and gives an allocation of
no bytes, as Darwin's does; `realloc` moves the bytes whole, fragments and poison included, and on a
refused size leaves `p` alive. `memcmp` gives the difference of the first differing bytes, as
unsigned bytes. `memcpy` and friends check their accesses as `copy` and `fill` do, with the
function's name in the report (`@memcpy's source: …`).

**Provided (D95):** compiler-rt's `i128` divisions `__divti3`, `__udivti3`, `__modti3` and
`__umodti3`, the calls legalisation makes. Each is taken with C's signature, `(i128, i128) -> i128`,
or with legalisation's, each `i128` two `i64` limbs least significant first, `(i64, i64, i64, i64) ->
(i64, i64)`, and gives its result the same way. A zero divisor, or `__divti3`/`__modti3` on the signed
minimum and −1, is undefined behaviour (item 7, `@__udivti3's divisor is zero`, `@__divti3
overflows: MIN / -1`), since compiler-rt leaves both undefined.

**Provided (D1783):** compiler-rt's conversions between `i128` and the float formats, `__floattidf`,
`__floatuntidf`, `__floattisf`, `__floatuntisf`, `__fixdfti`, `__fixunsdfti`, `__fixsfti` and
`__fixunssfti`, taken with C's signature (`(i128) -> f64`, `(f32) -> i128`) or with the `i128` as its two
marked limbs. A conversion from the integer rounds to nearest with ties to even and raises no flag;
one from a float the integer does not hold (a NaN, an infinity, a value past either end) is undefined
behaviour (item 7, `@__fixdfti's operand is outside the integer's range`), as C leaves it.

**Provided (D600):** the C library's `fmod`/`fmodf`, `sqrt`/`sqrtf`, `fabs`/`fabsf` and `fma`/`fmaf`,
each the IR's operation (`frem`, `fsqrt`, `fabs`, `fma`) in `dyn observe`: it rounds in the mode in
force and raises its flags there, as libSystem's do (Annex F). `fma` rounds once.

**Provided (D2252):** the pthread functions that make, name and end threads, in Darwin's signatures, a
handle being a pointer to an object of no bytes: `pthread_create` (its attributes must be null),
`pthread_join`, `pthread_detach`, `pthread_exit`, `pthread_self` and `pthread_equal`. A thread starts in a
`(ptr) -> ptr` of the module (item 6 otherwise). Joining or detaching a thread already joined or detached,
or something that is no handle, is a broken promise (item 7, `@pthread_join of thread 2, which was joined
already`). A thread joining itself gets Darwin's `EDEADLK`, 11. `pthread_create` writes the handle after
the thread may have started, so the new thread reading that variable is a race, as POSIX leaves it.

**Not provided (D646, D2252):** the mutexes, condition variables, `pthread_once` and thread-specific data
that the rest of cmit's `<threads.h>` calls. A program's first such call ends the run as any unknown
function's does (`error: @pthread_mutexattr_init has no body and is not a host function this interpreter
provides; …`).

The `__atomic_*` ABI is among the host functions (`ir.md § Atomics`, D71). That covers the generic
functions (`__atomic_load(n, p, ret, order)`, `__atomic_store`, `__atomic_exchange`,
`__atomic_compare_exchange`) and the sized ones that a wide atomic lowers to. Each call is one
indivisible `sync` step with its ordering, so race checking treats it as an atomic access of its
`n` bytes.

**Provided (D486):** the four generic functions, with `size_t` the pointer's width and the orders
`i32`: `(i64, ptr, ptr, i32)` for `__atomic_load` and `__atomic_store`, `(i64, ptr, ptr, ptr, i32)`
for `__atomic_exchange`, and `(i64, ptr, ptr, ptr, i32, i32) -> i1` for `__atomic_compare_exchange`.
Each moves its `n` bytes whole, poison and fragments included, checking them as `memcpy` does; an
order outside C's 0–5 is a broken promise (item 7, `@__atomic_load's ordering 6 is not one of C's
memory orders`). The object's own poison bytes are settled first, except by a store, which reads none
(D2352). The compare-exchange compares byte by byte, a poison byte of the expected value equal to
none. The sized functions are not provided: no target EMIT has yet calls them (D486).

The bytes of every atomic operation move as a plain access's do, a read-modify-write and a `cmpxchg`
check that the bytes are writable even when they store nothing, and `cmpxchg.weak` never fails
spuriously. In a run of several threads each also synchronises by its ordering (§ Threads), and the
buffers a generic `__atomic_*` call reads and writes are plain accesses beside its atomic one.

Once cmit lowers the corpus, the host functions shrink to a **small host interface** — write and read
a stream, exit, allocate and free (an allocation's identity is interpreter state), the clock — and
everything above it (`string.h`, `memcmp`, the `printf` family's formatting) becomes an **IR libc**:
C, lowered by cmit and linked into every interpreted run, so its undefined behaviour is checked by
the interpreter like the program's own.

## How it runs

The interpreter walks the IR directly over the function's arenas: a frame holds a value per
`ValueId`; a block's operations run in order; structured regions run as nested loops over their
blocks, `break`/`continue`/`yield` unwinding to the region they name. Use lists and dominance are not
needed to execute, only the verifier's guarantee that the function is well formed, so the
interpreter runs only verified modules.

Nothing recurses. Frames sit on the machine's own stack, and each frame keeps a stack of **cursors**,
one per region it is inside: the operation that owns a region stays its cursor until the region is
left, and then gets its results. `yield` pops one cursor; `break` pops up to and including its
region's; `continue` pops those inside its loop and starts the loop's entry block again with the new
parameters. A `tail call` replaces the top frame, so a million tail calls run in one frame. A run
executes at most its options' `max_steps` operations (every operation is a step; a billion by
default) and holds at most `max_depth` frames (ten thousand); reaching either makes it inconclusive.

**Decided (Claude, 2026-12-10, D84):** the machine, its frames and its region cursors.

`emit run file.emit [--entry @main] [--freeze=random] [--nan=random] [--seed n] [-- args…]` runs a
module; `main`'s
`argc`/`argv` are built in interpreter memory. Until the command exists, `emit run` is the library
function `run_text` (`interp/`): parse, verify, run the entry with no arguments, give the outcome;
`run_func` runs any function of a verified module with integer and pointer arguments (a pointer from
outside has no provenance). `run_func_with` (D1384) also takes arguments that are memory: a fresh
object of given bytes, an offset into an earlier argument's object, or an offset into a global. It
answers the outcome, the count of allocations made before the call, and the final bytes, poison and
provenance of every global and object. `Options.pad` moves each allocation the run makes, which is
how translation validation finds an outcome that depends on where an allocation lands (D1382).

### The whole program

**Decided (Claude, 2026-12-24, D2522).** The interpreter's module is the whole program: nothing is linked to
it. So an alias (`ir.md § Aliases`) is its target, `weak` or not, one function and one object under two
names. `run_program` runs a program as the platform would: the module's `init`s in their order, the entry
function, then its `fini`s, whether the entry returned or something called `exit`. `run_func` runs one
function and no hook. A run that does not end well runs no more hooks. A hook runs on one thread, and one
that takes parameters, or calls `exit` or a thread's functions, is an error naming it: what the platform
passes it, and what a second `exit` does, are not modelled.

## The fuzzer

`fuzz/` (`emit-fuzz`) is D272 item 6. It generates valid IR from a seed, runs each program wherever
EMIT can run it, holds every run to this interpreter's, and shrinks a program that disagrees.

- **The generator** (`gen.sysl`) is deterministic per seed. Its programs have no undefined behaviour
  by construction (D1012). They use:
  - every integer operation in every mode, at widths drawn from `i1`, `i8`, `i32`, `i64` and a few
    of `i2`–`i128` per program;
  - loads and stores through every way a pointer is made, volatile and atomic accesses, `copy`,
    `fill`, `alloca` with `stack.save` and `stack.restore`;
  - direct and indirect calls of helper functions, and tail calls when unlimited;
  - `if`, `loop` and `block` nested to a depth, loops carrying counters of one family (D1029),
    loops that start, step and are tested every way the loop phase reads (D2307), escapes by `break`
    and `continue`;
  - diamonds, switches, jumps to labels (one a function, D2455) and loops of plain blocks;
  - floats observed through their bits with NaN made one (D1015);
  - `trap` and `unreachable` in arms never taken;
  - what `-O2` acts on: counted loops over arrays, alone and nested (`gen_strips.sysl`, D2746);
    functions that call themselves, and loops that call a function which only computes
    (`gen_calls.sysl`, D2747); vectors, and weights on every operation that chooses
    (`gen_lanes.sysl`, D2748).

  `Config.only` restricts a program to one family. `Config.limits` leaves out what the AArch64 back
  end refuses today (D1013).
- **The oracle** (`oracle.sysl`, D1017–D1020, D1438) takes as its reference this interpreter's set
  of outcomes of `@fuzz() -> i64`, its choices enumerated. It holds to that set the runs below, at
  `-O0`, `-O1` and `-O2`:
  - this interpreter at every IR stage, enumerated and compared by inclusion, then one run under
    each of two random `freeze` seeds;
  - the MIR interpreter on the selected, hoisted (above `-O0`), allocated and final MIR;
  - the program linked by EMIT's own linker and run natively.

  `-O2` starts with the module phase, as the driver's does, so calls are inlined there; `--whole`
  starts `-O1` with it too (D2745).

  A program whose reference made no choice *agrees* when nothing disagrees; one whose reference made
  a choice is *proved* when every set is complete and included, and is an undecided *choice* otherwise
  (`choice (sampled)`, `choice (budget)`, `choice (other)`), never an agreement.
- **The reducer** (`reduce.sysl`, D1021–D1022) shrinks the program's model while the oracle's key
  holds. That key is the verdict, the first run that disagreed, and a refusal's or a crash's text. It
  writes the reduced IR text.
- **Campaigns** run as marshal jobs of kind `fuzz` (D1023):
  - `emit-fuzz campaign --seed S --count N [--native] [--unlimited] [--whole] [--log FILE]` runs a
    campaign, a few seeds a child process. With a log, one that was stopped goes on where it was.
    `--choices N` gives a program's choices N runs at each stage in place of 256: a program of more
    is an undecided choice either way, and a campaign spends most of its time on those.
  - `emit-fuzz reduce --seed S` shrinks a program.
  - `emit-fuzz judge FILE` judges a program.
  - `emit-fuzz mir FILE [--level L]` prints a program's selected MIR.
  - `emit-fuzz reach --seed S --count N [--level L]` prints how often each pass rewrites, per
    thousand programs (D2749).

  The suite keeps seeds 0–199 (500 before `-O2`, whose runs double a program's), and each reduced case as its own test (D1024).

`--nan=random`, programs of several threads, and observing host calls and `volatile` accesses as a trace
are not built in the fuzzer.

## Deferred, collected

1. **Decided (Claude, 2026-12-10, D50):** weak-memory outcomes in a separate model checker
   (Threads), built when the first concurrent program enters the corpus or the AArch64 atomic
   selection rules are written.
2. **Decided (Claude, 2026-12-10, D51):** host functions split into a small sysl host interface and
   an IR libc above it, made once cmit lowers the corpus.
