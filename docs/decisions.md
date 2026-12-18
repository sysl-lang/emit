# EMIT — design decisions

This is the log of the design decisions Claude made for EMIT under the user's delegation of
2026-12-10: *"make decisions based on your vast knowledge of code generation, and new ideas and
approaches and how it can be improved. the goal is a modern codegen framework that incorporates new
and better ideas, while avoid some of the mistakes of the past, and improves on llvm at the basic
design level. record the decisions for future review"*. It is written for the user's review.

Each entry names the question, the decision, the alternatives and why they lost, and the prior art
behind it. A deferred decision still fixes the design's **shape** wherever that shape affects
something built earlier, and names the trigger that brings it back. The spec pages mark each one
`**Decided (Claude, 2026-12-10, D<n>):**`. Decisions the user made are marked `Decided (user, …)` on
the pages and are not in this log.

A decision is never edited away. One that is overturned later gets a new entry that **supersedes**
it, and the old entry stays, with a line pointing to the new one.

D1–D5 were made by the director before this log was opened and are recorded here first. The rest are
ordered by spec page (`design.md`, `ir.md`, `mir.md`, `aarch64.md`, `cmit.md`, `interpreter.md`),
then by section.

---

## D1. What is a NaN result's sign and payload?
*2026-12-10 · `ir.md` § Floating point; `interpreter.md` § What a comparison checks*

**Decision:** Unspecified. Each execution of an arithmetic float operation whose result is a NaN gives
*some* quiet NaN, sign included. Operations that only move or change the sign bit (`fneg`, `fabs`,
`bitcast`, `select`, loads and stores) are not arithmetic: they keep a NaN's payload exactly. The
interpreter treats an arithmetic NaN result as a choice, as it treats a `freeze` of poison: canonical
by default, any quiet NaN under `--nan=random`, and a choice in set-inclusion comparisons.
**Alternatives:** *Propagate the first NaN operand's payload* (x86 and AArch64 behaviour) — makes
`fadd`, `fmul` and `fma` non-commutative, and costs RISC-V (which always gives its canonical NaN) an
extra instruction per operation. *Always canonical* — costs x86 and AArch64 a fix-up per operation
(AArch64 has `FPCR.DN`, but setting it is a global mode change). *LLVM's old reading*, where a NaN
result's bits were silently assumed in folding while the LangRef said nothing — the source of
long-running constant-folding disagreements, finally written down as "unspecified" in 2023.
**Why:** WebAssembly made exactly this choice (non-deterministic NaN bits, with sign and payload
preservation for the bit operations) and it is the only rule that every target can meet at zero cost
and that keeps the algebra (commutativity, CSE of float operations) sound.
**Note (2026-12-17, D1432):** narrowed: the NaN is the canonical quiet NaN or a NaN operand's payload,
quietened, with either sign — every target's behaviour, and a set the interpreter can enumerate.

## D2. What do `fmin`, `fmax`, `fminnum` and `fmaxnum` mean?
*2026-12-10 · `ir.md` § Floating point*

**Decision:** `fmin`/`fmax` are IEEE 754-2019 `minimum`/`maximum` (a NaN operand gives NaN);
`fminnum`/`fmaxnum` are `minimumNumber`/`maximumNumber` (a NaN operand is ignored unless both are
NaN). All four order −0 below +0, so each is commutative.
**Alternatives:** *IEEE 754-2008 `minNum`/`maxNum`* — not associative when a signalling NaN is
involved and unspecified on signed zeros; IEEE 754-2019 deleted them for those reasons. *C's
`fmin`* — the 2008 semantics, with the same faults. *LLVM's history*: `llvm.minnum` was defined as
2008 `minNum`, then `minimum`/`maximum` were added (2018), then `minimumnum` (2024), leaving three
families with different signed-zero rules.
**Why:** the 2019 operations are the ones with clean algebra (associative, commutative, a total order
on zeros). AArch64's `fmin`/`fmax` are `minimum`/`maximum` exactly, and its `fminnm`/`fmaxnm` agree
with `minimumNumber`/`maximumNumber` on every input but a signalling NaN, which the selection rule
quiets first.
Getting this right in the first spec avoids LLVM's decade of additions.

## D3. Which operations are commutative?
*2026-12-10 · `ir.md` § Operations*

**Decision:** The set in the descriptor list is confirmed: `add` and `mul` in every overflow mode,
`and`/`or`/`xor`, the integer `min`/`max`, `cmp.eq`/`cmp.ne`, `fadd`, `fmul`, the four float min/max
operations, `fma` in its factors, and `fcmp` with a symmetric predicate. Mirrored comparisons are
separate rewrite rules.
**Alternatives:** *Treat `cmp.slt` as commutative with predicate swap* (LLVM's `swapOperands`) — it
makes "commutative" mean "commutative after a change of opcode", which the rule engine and the solver
would each have to special-case. *Exclude float operations* — required only if NaN payloads are
pinned, which D1 rejects.
**Why:** commutativity is a property the descriptor states and the rule engine uses for canonical
operand order (Cranelift's and MLIR's `Commutative` trait). Keeping it literal ("swap the first two
operands, same operation, same results and effects") keeps it provable.

## D4. How is a level expressed in sysl?
*2026-12-10 · `design.md` § What EMIT takes from MLIR; `mir.md` § Overview*

**Decision:** A level is a **type parameter** of the shared skeleton: `Func[L]` over a level trait
that supplies the operation type, its descriptor, the operand kinds and the verifier rules. The IR
is `Func[Ir]`; AArch64's MIR is `Func[A64]`, and each target owns its own operation type.
**Alternatives:** *A variant of one operation enum* holding the IR's operations and every target's
— every match over operations sees every target's opcodes, a target cannot be added without editing
the shared enum, and an IR function can hold an AArch64 instruction until the verifier says no. *A
level tag checked at run time* (MLIR's dialect registry) — dispatch cost on every operation query,
and a whole class of errors moved from compile time to the verifier.
**Why:** the IR and each target's MIR are separated statically; code over the skeleton is
monomorphised, so a descriptor query folds with no dispatch; and a target is a self-contained sysl
module. This is MLIR's one-container idea without MLIR's open, dynamically typed operation storage.

## D5. When do graph regions arrive?
*2026-12-10 · `design.md` § What EMIT takes from MLIR*

**Decision:** With the first e-graph work, not before.
**Alternatives:** *Now, as an unused region kind* — an untested kind that every region walker must
nonetheless handle, whose rules would be guessed before a client exists.
**Why:** MLIR's graph regions were specified ahead of most uses and their dominance rules remain a
corner few passes handle correctly. The region-kind machinery is already general (`ir.md` §
Operations), so adding a kind later costs a descriptor entry and the verifier rule for it.
**Revisit when:** the e-graph mid-end is started (and D7 does not add a second client).

## D6. Is the "what LLVM gets wrong" table a commitment?
*2026-12-10 · `design.md` § What LLVM gets wrong*

**Decision:** Yes. Every row of the table is a design commitment, and each is realised in a section
of `ir.md`, `mir.md` or `aarch64.md`. A change that would undo a row needs a superseding entry here.
**Alternatives:** *A list of aspirations, decided row by row later* — leaves the spec pages without
a fixed reference point; every row has since been specified in detail anyway.
**Why:** the rows are the reason EMIT exists. Naming them as commitments makes the landing review's
question ("does this change re-introduce an LLVM mistake?") answerable.

## D7. Does the IR become a region-based dataflow form (RVSDG)?
*2026-12-10 · `design.md` § The shape; `ir.md` § Control flow*

**Decision:** No — not as the IR's form. The IR keeps an **effect skeleton** (effectful operations
ordered within a block, pure operations placed by data dependence) with structured regions. Explicit
state, where an optimisation wants it, is a **derived analysis**: a memory-dependence view (state
edges partitioned by the effect classes and, later, alias classes) built on demand and discarded,
never stored in the IR. `loop` does not gain explicit state operands.
**Alternatives:** *RVSDG as the IR* (Reissmann et al., TOPLAS 2020; the `jlm` compiler) — makes
many optimisations local, but every pass must thread state values through every region, irreducible
control flow must be converted before entry, and construction and destruction add two passes to
every compile. jlm's published results show the optimisation benefit but at compile times far from
a production budget. *Memory SSA stored in the IR* (LLVM's MemorySSA is an analysis, kept beside the
IR for good reason: stored, it must be updated by every pass).
**Why:** Cranelift's aegraph mid-end gets the e-graph benefits from exactly this skeleton split, with
no state threading. The effect classes were chosen so a stricter form can still be added without
changing any operation's meaning.
**Revisit when:** the e-graph mid-end exists and a measured optimisation (store-to-load forwarding
across loops, loop-invariant memory motion) cannot be done with the skeleton plus the derived view.

## D8. Which target comes second?
*2026-12-10 · `design.md` § Targets*

**Decision:** Bitty8, as proposed.
**Alternatives:** *RV32 or RV64* — easy, but so close to AArch64 in shape (load/store, 32 registers,
no flags) that it would test little the first target did not. *x86-64* — commercially important,
but its difficulties (two-address forms, flags everywhere, variable-length encoding) are well
understood and test the framework less than width does.
**Why:** an 8-bit machine with 16-bit pointers and few registers exercises every place EMIT claims
small targets are first-class (`design.md` § What LLVM gets wrong): expansion of every width,
16-bit `int`, register pressure as the normal case, and in-order scheduling. Its emulator exists, so
tests run.

## D9. The float set, fixed vectors, and aggregates only in memory
*2026-12-10 · `ir.md` § Types*

**Decision:** Confirmed: `f16`, `bf16`, `f32`, `f64`, `f128` as value types; fixed-length vectors;
structs and arrays only as memory layouts, never as SSA values.
**Alternatives:** *First-class aggregates* (LLVM's `insertvalue`/`extractvalue`, struct-typed loads
and stores) — a struct-typed load is a known source of poor code (it is split late, after the
optimiser has given up on it), and every pass must handle aggregate values it rarely sees. Cranelift
and Wasm both work without them. *An open set of float formats* (MLIR's `f8E4M3…` family) — adds
types the interpreter and every target must soften before any target uses them.
**Why:** a value is something that fits a register or a register tuple; an aggregate is memory with
a layout. The ABI is where aggregates cross a call, and EMIT owns the ABI (`ir.md` § Calls).
**Revisit when:** an 8-bit float format (machine-learning targets) is needed; it joins the set by a
spec change, as `bf16` did.

## D10. `f80`, and other non-IEEE-binary long doubles
*2026-12-10 · `ir.md` § Types*

**Decision:** Not now. When an x86 target arrives, `f80` joins the float set as the x87 extended
format (64-bit significand with explicit integer bit), legal only where x87 exists and softened
elsewhere; its layout size and alignment come from the data layout (10 bytes of value, 16 in memory
on x86-64). PowerPC's double-double is **never** a float type: a front end that needs it uses a
library over pairs of `f64`.
**Alternatives:** *Add `f80` now* — no target, no test. *Model `long double` as an opaque
target-defined type* — then constant folding and the interpreter cannot handle it. *LLVM's
`ppc_fp128`* — not an IEEE format, so it breaks every identity the folder relies on; LLVM has carried
special cases for it for twenty years.
**Revisit when:** an x86 or x86-64 target is started.

## D11. Scalable vectors (SVE, RVV)
*2026-12-10 · `ir.md` § Types, § Vectors*

**Decision:** Not now; the shape is fixed. A scalable vector `<vscale × n × T>` is a **separate type
kind**, not a fixed vector with a flag. It has no static size: it may not be a layout member, a
global, a slot's static type or an operand of `layout.size`, and a query for its static size is a
type error rather than a "possibly scalable" quantity. Its operations are the fixed ones plus an
explicit active vector length operand (`%evl`) beside the mask, so RVV's `vsetvl` and SVE's
`whilelt` predicates are both lowering choices of the same IR. It reaches memory only through
`vec.load`/`vec.store` with a length.
**Alternatives:** *LLVM's design* — scalable vectors share `VectorType` with fixed ones and every
size query returns a `TypeSize` that may be scalable; years of crashes and silent wrong sizes came
from code that called `getFixedValue()` on it. The explicit-length (VP) intrinsics were added years
later as a second vocabulary. *Only fixed vectors, with a vector-length-agnostic loop lowering in the
target* — forfeits SVE/RVV's main benefit (one binary for every vector length).
**Why:** making "no static size" a type distinction means the compiler, not review, finds every
place that assumed one. Apple's cores have no SVE outside streaming mode, so nothing earlier depends
on this.
**Revisit when:** a target with SVE or the RISC-V V extension is started.

## D12. Values, and how far constant expressions go
*2026-12-10 · `ir.md` § Values*

**Decision:** The list of values is confirmed. A constant expression is a **relocation form** and
nothing else: `ptr.add(@g, k)` with a constant integer `k`, usable anywhere a constant is; and, in a
global's initialiser only, an address difference `ptr.diff(@a, @b) + k` written into an integer of a
width the object format can relocate (Mach-O `SUBTRACTOR`, ELF PC-relative forms). Arithmetic,
comparisons, casts and division never appear in a constant expression; a front end folds them first
or computes them in code.
**Alternatives:** *LLVM's `ConstantExpr`* — any operation as a constant, including ones that trap
(`udiv` by zero) or cannot be relocated; LLVM spent releases 15–19 removing most of them because
they could not be materialised, hid undefined behaviour in constants, and complicated every pass that
walks operands. *Only address-plus-offset* — leaves C's `&a - &b` in static data and switch tables
of label differences (relative jump tables) inexpressible.
**Why:** the rule is "a constant is what the object file can express", so every constant can be
emitted, and the interpreter's constants are values, never deferred computations.

## D13. Poison granularity in memory, and what uninitialised memory is
*2026-12-10 · `ir.md` § Poison and freeze*

**Decision:** Poison is tracked **per byte** in memory. Memory that has not been written —
a fresh slot, `alloca` or allocation — holds poison bytes. A scalar load of a value that touches a
poison byte is wholly poison; a vector load is poison per lane. Two consequences are part of the
decision:
- **`copy` is not a sequence of integer loads and stores.** Copying padding (poison) through an
  `i64` would poison the defined bytes beside it, and copying a pointer through an integer would drop
  its provenance. `copy` therefore stays an operation until selection, where MIR, which has neither
  poison nor provenance, expands small copies into register moves.
- **A front end freezes the storage unit before a bit-field read-modify-write** (`cmit.md` § Types),
  so setting one field of an uninitialised struct does not poison its neighbours.
**Alternatives:** *Per bit* — eight times the interpreter's shadow memory, and it buys nothing
unless SSA values are per-bit poison too, which would break `add` and `mul`'s semantics. *Undef
memory* — LLVM's `undef`, whose per-use nondeterminism was the root of the miscompiles EMIT exists to
avoid. *A byte type* (Lopes et al., "A byte type for LLVM", 2021) — the principled fix for
`memcpy`-as-loads in LLVM, but it adds a type every pass must respect; keeping `copy` as an
operation until MIR gets the same soundness with no new type.
**Why:** per-byte matches C's and Rust's abstract machines (MiniRust's per-byte initialisation,
CompCert's per-byte `Vundef`) and the freeze-for-bit-fields rule is the one Lee et al. proposed in
"Taming Undefined Behavior in LLVM" (PLDI 2017).

## D14. The undefined-behaviour list, and what is not on it
*2026-12-10 · `ir.md` § Undefined behaviour*

**Decision:** The seven items are confirmed, and the list is exhaustive. Two things are stated as
**not** undefined:
- **A loop that never ends is defined**: it simply does not terminate. There is no forward-progress
  assumption.
- **Running out of stack** ends the program abnormally, but it is not a trap in the sense that
  optimisations must preserve: a pass may change how much stack a program uses (inlining, spilling).
  The interpreter's step and recursion limits make such a run inconclusive, as they do today.
**Alternatives:** *C++'s forward-progress rule* — LLVM applied it to every language, miscompiling
Rust's and C's infinite loops until `mustprogress` was introduced (2020) to make it opt-in. A front
end for a language with that rule can express its intent with `assume` or `unreachable`. *Stack
overflow as a preserved trap* — would forbid inlining.
**Why:** a closed list is what lets the interpreter check every item and the solver prove rules.
Each item left off is one fewer way for an optimiser to surprise a front end.

## D15. The vector operations
*2026-12-10 · `ir.md` § Vectors*

**Decision:** Confirmed as listed: poison per lane, `trap` modes trapping if any lane overflows,
constant shuffle masks, and float reductions ordered (in lane order) unless the operation carries
`reassoc`.
**Alternatives:** *Variable shuffle masks* — those are a different operation (a table lookup, AArch64
`tbl`), to be added as one when needed, not a generalisation of `vec.shuffle`. *Unordered float
reductions by default* — would make a vectoriser's output differ from the scalar loop without the
front end's permission.
**Why:** the same rule as for every float operation: rewrites that change results need an explicit
permission.

## D16. Is a vector of `i1` a mask type of its own?
*2026-12-10 · `ir.md` § Vectors*

**Decision:** No. `<n × i1>` is the mask; how a target holds it (SVE and AVX-512 predicate
registers, NEON's all-ones lanes, a bitmask in a general register) is a legalisation and selection
choice. A vector whose element width is not a multiple of 8 (`<8 × i1>`, `<4 × i3>`) has **no memory
form**: `load` and `store` refuse it, and a program stores it by `bitcast` to an integer (lane 0 the
least significant bit) or by widening it.
**Alternatives:** *A distinct mask type* — doubles the bitwise and select operations and forces every
pass to convert between the two, to encode in the IR what is a register-class fact. *LLVM's rule*,
where storing `<8 x i1>` packs bits in some back ends and bytes in others — a long-lived source of
cross-target miscompiles.
**Why:** the IR says what a value is; the target decides where it lives. Removing the ambiguous
memory form costs nothing that `bitcast` does not already express.

## D17. The memory model and the atomic operations
*2026-12-10 · `ir.md` § Atomics and the memory model*

**Decision:** Confirmed: C11's model with C++20's `seq_cst` repair (RC11, Lahav et al., PLDI 2017),
the listed orderings and operations, float read-modify-writes, and runtime calls for widths with no
lock-free sequence. The runtime calls use the `__atomic_*` generic ABI (D27), so a lock is shared
with C code touching the same object.
**Alternatives:** *Java's or Linux's model* — neither matches the C front end's source semantics.
*A weaker IR model (LLVM's `unordered`)* — exists for Java's non-volatile accesses; no front end
here needs it, and it can be added as one more ordering.
**Why:** RC11 is the repaired, published model with proven compilation mappings to AArch64, so the
selection rules can be checked against a known-correct mapping.

## D18. `syncscope`
*2026-12-10 · `ir.md` § Atomics and the memory model*

**Decision:** Not now; the shape is fixed. A scope is an optional, printed-only-when-not-default
word on an atomic operation or fence, from a **closed** set named by this spec (`system` by
default); single-thread ordering is already `fence.signal`. A target that needs scopes (a GPU's
workgroup and device) adds its words to the spec.
**Alternatives:** *LLVM's target-defined string scopes* — an open namespace whose meaning the IR
cannot state, the open-dialect problem in miniature.
**Revisit when:** a GPU or other multi-scope target is started.

## D19. The structured control-flow forms
*2026-12-10 · `ir.md` § Control flow*

**Decision:** Confirmed: `if`, `loop`, `block`, labels, and the rule that plain branches never cross
a region boundary or enter an entry block.
**Alternatives:** *Wasm's `br_table` into regions, or `loop` with an implicit back edge at its end* —
the explicit `continue` makes the back edge a visible operation that carries its arguments, as a
block argument does in plain blocks.
**Why:** the three forms are what C, sysl and Wasm need, and the no-crossing rule is what makes
`flatten` and `structurize` exact inverses on reducible code.

## D20. Exceptions and unwinding
*2026-12-10 · `ir.md` § Control flow*

**Decision:** Not now; the shape is fixed so that nothing built earlier must change.
- **Unwinding is part of the `control` effect.** A callee without `control` neither unwinds nor fails
  to return, so no new effect class is needed and today's descriptors stay correct.
- **A plain `call` whose callee unwinds propagates the unwind** through the caller. Unwind tables
  are already emitted for every function (`mir.md` § The frame), so this costs nothing.
- **A call that catches is a terminator, `call.try`**, with two successors: `^ok(results…)` and
  `^unwind(payload…)`. Both pass values as block arguments, like every other edge; there is no
  `landingpad` instruction and no `phi`-like special block. The unwind block's parameters are the
  personality's payload (for Itanium-style unwinding, an exception pointer and a selector). The
  unwind target lies in the same region, so the no-crossing rule holds; `resume %payload` continues
  unwinding.
- **The personality is a function attribute.**
**Alternatives:** *LLVM's `invoke` + `landingpad`* — a landing block must start with a special
instruction, may not be shared, and edges into it need splitting rules of their own; then Windows
needed a second model (`catchswitch`, funclets). *Cranelift's `try_call`* (2025) is essentially this
design, with exception payloads as block parameters, and is the model followed. *Structured `try`
regions* — map well onto Windows funclets, and remain possible later as sugar over `call.try`.
**Revisit when:** the first front end that unwinds (C++, or sysl if it gains unwinding) is lowered,
or a Windows target is started (then funclets are decided).

## D21. Locations on every operation, and `nowhere`
*2026-12-10 · `ir.md` § Source locations*

**Decision:** Confirmed: every operation, block and region has a location or the explicit
`nowhere`, and an operation leaving a pass without one is a verifier error naming the pass.
**Alternatives:** *Optional locations* (LLVM's `!dbg`) — dropped silently by passes, which is why
LLVM's debug-info quality is policed by after-the-fact tooling (`debugify`).
**Why:** a mandatory field makes loss a compile-time or verify-time error, not a quality metric.

## D22. The text form of a fused location
*2026-12-10 · `ir.md` § Source locations*

**Decision:** `#{12:7, 14:3, "util.h":3:1 in 2}`: braces around the member locations, each in the
ordinary location syntax, separated by commas. The set is interned, so the printer writes the members
deduplicated and sorted (by file, line, column, then scope); the parser accepts any order. A fused set
of one member prints as that member.
**Alternatives:** *MLIR's `fused[...]` with metadata* — EMIT's fused locations carry no metadata, and
`#` already marks a location, so a keyword is redundant. *Printing only the first member* — loses
exactly what fusing exists to keep.
**Why:** one spelling per set keeps the text canonical, and a test can compare fused locations by
text.

## D23. Variable locations for debug information
*2026-12-10 · `ir.md` § Source locations*

**Decision:** A **side table**, not operations. A function has a table of source variables (name,
type or layout, scope) and a list of **bindings**: "from this point of the effect skeleton, variable
3 is `%v`" (or a constant, a slot, or a short expression over values when the value was optimised
into another form). Bindings are not operations: they have no effects, never count toward any
heuristic, and never appear in use lists. The skeleton's value-replacement routine rewrites them, so
a pass that replaces a value keeps its bindings without trying; a deleted value's binding is salvaged
to an expression or marked optimised out. The text form prints a binding on its own line, `dbg var 3
= %v`, at its position; the parser attaches it to the table.
**Alternatives:** *Operations* (`dbg.value %v, var 3` beside the values) — exactly LLVM's
`llvm.dbg.value` intrinsics, which made code generation differ with `-g` (instruction counts fed
heuristics) and were dropped by passes; LLVM spent 2023–2024 replacing them with non-instruction
"debug records" (the RemoveDIs project) to fix both. *Attach the variable to the value* — cannot
express a variable that changes value at a point where no operation does.
**Why:** EMIT gets the end state of LLVM's migration from the start, and gains a testable guarantee:
a module compiled with and without debug information gives identical code bytes.
**Revisit when:** DWARF is built (D45).

## D24. The binary form's layout
*2026-12-10 · `ir.md` § Text form*

**Decision:** Built later; the shape is fixed now. A little-endian, **sectioned** file: a header
(magic `EMIT`, the IR version, the target), a string table, the module's interning tables (types,
layouts, constants, signatures), globals, then one **length-prefixed section per function**, each
decodable on its own. Integers are LEB128; every reference is an index into a table, never an offset
into the file. Bytes are deterministic: text → binary → text round-trips exactly, and two writers
of one module write the same bytes.
**Alternatives:** *LLVM bitcode* — the bitstream's abbreviation machinery is complex and slow to read,
and decades of backward-compatibility readers. *A raw arena dump* — fast but neither portable across
versions nor safe to read untrusted. *Protobuf or FlatBuffers* — a dependency and a schema language
for a format EMIT owns.
**Why:** per-function sections give lazy loading, parallel decoding and per-function caching
(`ir.md` § Storage) for free; Wasm's binary format shows that sections plus LEB128 are compact and
fast to read.
**Revisit when:** caching or handing IR between processes is built.

## D25. The pipeline, and one MIR level for every stage
*2026-12-10 · `mir.md` § Overview*

**Decision:** Confirmed: legalise, flatten, select, allocate, frame, peephole and schedule, encode,
with one MIR level per target (D4) whose stage is recorded on the function and checked by the
verifier.
**Alternatives:** *Separate pre- and post-allocation representations* (LLVM's SelectionDAG then
MachineInstr; GCC's RTL before and after reload) — a conversion boundary where information is lost.
**Why:** one level, many stages is MLIR's progressive lowering inside one container, without a third
representation.

## D26. Legalisation as IR-to-IR, driven by a table, with EMIT's own runtime
*2026-12-10 · `mir.md` § Legalisation*

**Decision:** Confirmed, with one rule added: **widening never introduces a trap**. A vector widened
to a register's lane count is padded with poison lanes only for operations that cannot trap; a
`trap`-mode operation or a division is padded with a neutral value (zero, or one for a divisor), so
a padding lane can neither trap nor make a decision on poison.
**Alternatives:** *Legalisation on the selection DAG* (LLVM's SelectionDAG legaliser) — runs on a
form the interpreter cannot execute, so its bugs surface only as wrong native code.
**Why:** legalised IR stays executable, so the interpreter checks the legaliser the way it checks any
pass. The padding rule closes a hole the poison-lane rule opened.

## D27. `emitrt`'s symbol names
*2026-12-10 · `mir.md` § Legalisation*

**Decision:** Use the established names wherever a routine with the same semantics exists:
compiler-rt/libgcc names (`__udivti3`, `__addtf3`, `__fixtfdi`) and the `__atomic_*` generic ABI.
Where the platform's own libraries supply a routine (Darwin's compiler-rt builtins, reached through
the `clang` driver), EMIT calls it and `emitrt` does not ship it; `emitrt` fills only what is missing.
Routines with no counterpart (any-width division over N limbs) are `__emitrt_`-prefixed.
**Alternatives:** *EMIT's own names throughout* — objects from EMIT and clang could not share one
runtime, and wide atomics would use a different lock table from C's, which breaks atomicity for an
object touched by both.
**Why:** link compatibility is part of owning the ABI; the atomic lock-table argument makes it a
correctness requirement, not a convenience.

## D28. Selection: rules as data, cost covering per tree, proof as quality
*2026-12-10 · `mir.md` § Selection*

**Decision:** Confirmed.
**Alternatives:** *Hand-written selectors* (LLVM's per-target `ISelDAGToDAG` C++) — unprovable and
duplicated. *First-match ordered rules* (ISLE's priority) — cheaper to run, but makes rule order
semantically load-bearing; BURS's dynamic programming makes the cheapest cover the answer.
**Why:** Cranelift's ISLE plus its verification work (Crocus, VeriISLE, ASPLOS 2024) showed that
rules as data can be proved, and found real bugs doing so.

## D29. Selection by e-graph extraction over the whole function
*2026-12-10 · `mir.md` § Selection*

**Decision:** Not as the first selector. The rule format is kept extraction-ready: patterns are over
IR operations and their descriptors, never over tree-only structure, so the same rules could later
drive extraction.
**Alternatives:** *Extraction now* — optimal extraction with shared subterms (DAG cost) is NP-hard,
and the ILP-based extractors in the egg/egglog literature are far outside a compile-time budget;
Cranelift deliberately kept ISLE lowering separate from its aegraph mid-end.
**Revisit when:** the aegraph mid-end exists and measurement shows code lost to tree cuts at
multi-use values.

## D30. The MIR data model
*2026-12-10 · `mir.md` § The MIR data model*

**Decision:** Confirmed as written: operands by kind, descriptors per opcode, calls with clobber masks,
one boundary description per signature, the pseudo-instructions.
**Why:** the one-classifier rule is the heart of "EMIT owns the ABI": entry, calls, returns and tail
calls cannot disagree because there is only one description to disagree with.

## D31. SSA-based register allocation as the only allocator
*2026-12-10 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** Confirmed: spill first (Braun–Hack MIN), assign on the dominator tree, coalesce by
preference, leave SSA by parallel copies; constraints made explicit before assignment. The `-O0`
path is copy-and-patch, later, not a second allocator.
**Alternatives:** *Linear scan first* — almost as much code, worse results, and it needs SSA
destroyed first. *regalloc2* (Cranelift's backtracking allocator with live-range splitting) —
excellent results but a large, intricate code base whose behaviour is tuned rather than derived.
*LLVM's four allocators* (fast, basic, greedy, PBQP) — the multiple-implementations problem EMIT
avoids.
**Why:** decoupling spilling from assignment (Hack's thesis; Braun and Hack, CC 2009) makes each
part simple and each correct by construction.

## D32. Global live-range splitting before spilling
*2026-12-10 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** Not now. The spiller's next-use distances are computed globally, with loop exits
weighted, which already places most spills outside loops. If splitting is added, it is the
inserting of SSA copies at loop entries and exits before spilling, so it stays inside the decoupled
design.
**Alternatives:** *Build splitting now* — regalloc2's experience is that splitting matters, but
it matters most for an allocator that does not spill first.
**Revisit when:** the benchmark corpus shows spill or reload code inside loops that a loop-boundary
split would move out, compared with `clang -O2`.

## D33. The frame pass
*2026-12-10 · `mir.md` § The frame*

**Decision:** Confirmed. When a stack protector is on (D43), it overrides the size-and-alignment
order for the objects it guards.

## D34. Shrink-wrapping
*2026-12-10 · `mir.md` § The frame; `aarch64.md` § The frame*

**Decision:** Not now. When built: one save point and one restore point per function, chosen from
the dominator and post-dominator trees (LLVM's `ShrinkWrap` shape), and a function so wrapped gets
`__eh_frame` CFI, since compact unwind describes only frames set up at entry.
**Alternatives:** *Per-register multi-point wrapping* (GCC's separate shrink-wrapping) — more gain,
much more complexity and unwind-table size.
**Revisit when:** profiles show hot early-exit paths paying a prologue they do not need.

## D35. Peephole and scheduling: on or off
*2026-12-10 · `mir.md` § Peephole and scheduling*

**Decision:** **Changed.** Peephole is **on** by default on every target; scheduling is optional and
off by default on AArch64.
**Alternatives:** *Both off on AArch64* (the proposal) — but `ldp`/`stp` pairing is a peephole
(`aarch64.md` § Selection), and it is one of the cheapest, largest code-size wins on AArch64.
**Why:** peephole rules are proved and cheap to run; list scheduling gains little on Apple's wide
out-of-order cores, so it stays for in-order targets.

## D36. Encoding, fixups, and a target-neutral object model
*2026-12-10 · `mir.md` § Encoding and fixups*

**Decision:** Confirmed.
**Why:** a format writer that knows nothing about instructions is what lets ELF follow Mach-O with
no change above the writer (LLVM's `MCObjectWriter` split, which is one of its good designs).

## D37. EMIT's own linker
*2026-12-10 · `mir.md` § Encoding and fixups; `aarch64.md` § Mach-O*

**Decision:** No general linker. On hosted targets EMIT writes object files and the platform's
linker makes executables. Two narrow exceptions are part of the design: a **flat-image locator** for
bare targets with no platform linker (Bitty8), static and with no dynamic linking; and, with
copy-and-patch or JIT use, an **in-memory loader** that applies EMIT's own relocations to code it
just generated.
**Alternatives:** *A full linker* (Zig's self-hosted linkers; lld; mold) — Mach-O executables need
code signing, chained fixups and load commands that Apple changes between releases (ld64 was
replaced by a new linker in 2023); that is a product of its own.
**Revisit when:** link time dominates an edit-compile loop, so an incremental linker would pay.
**Superseded by D560** (2026-12-12): the user asked for EMIT's own object format and linker beside the
system's.

## D38. The MIR text form and the syntax for constraints
*2026-12-10 · `mir.md` § Text form*

**Decision:** The form is confirmed. Constraints are written in words, mirroring the operand kinds:
defs to the left of `=` and uses to the right; a virtual register's class only at its definition
(`%t:gpr64`); a physical register by its name (`x0`); an early-clobber def as `early %t:gpr64`; a
tied use as `tied(k) %a`, k being the def it is tied to; immediates bare; block targets `^b`; symbols
`@s + n`; frame objects `$f + n`; condition codes by name. Implicit defs and uses come from the
descriptor and are not printed; a call's clobber set is printed as its signature (`sig %s`).
**Alternatives:** *LLVM MIR's flags* (`implicit-def dead $nzcv`, `killed`, `undef`, `early-clobber`)
— prints facts the descriptor already holds, so text and descriptor can disagree.
**Why:** one source of truth for every constraint (the descriptor), and the text says only what
varies per instruction.

## D39. The platform and the architecture baseline
*2026-12-10 · `aarch64.md` § Platform*

**Decision:** macOS first and `arm64`, not `arm64e`, confirmed. **Changed:** the baseline is stated
as **the feature set of Apple's M1** — FEAT_LSE, FEAT_LRCPC (and LRCPC2), FEAT_FP16, FEAT_FRINTTS,
FEAT_FlagM, the crypto and dot-product extensions — not as "Armv8.5-A": LLVM models the M1 as Armv8.4-A
plus selected later features, and the list is what selection actually uses. Linux on AArch64 starts
from Armv8.0-A, where LSE is not guaranteed, and reaches the LSE atomics through outline helpers or
an explicit feature flag.
**Alternatives:** *An architecture version as the baseline* — names features EMIT does not use and
hides ones it does. *`arm64e`* — pointer authentication changes the ABI of every function pointer
and is not available to ordinary third-party programs.
**Revisit when:** Apple opens `arm64e` to third-party binaries, or an M-series feature beyond M1 is
worth a second baseline.

## D40. The Darwin calling convention
*2026-12-10 · `aarch64.md` § The calling convention*

**Decision:** Confirmed as written, with each Darwin difference checked against clang, and the
two-direction test table.
**Why:** the classifier's state (bank closing) is exactly where hand-written ABI lowering in other
front ends goes wrong, which is why EMIT owns it and tests it in both directions.

## D41. How far `cc fast` departs from the C convention
*2026-12-10 · `aarch64.md` § The calling convention*

**Decision:** `cc fast` departs only where a measurement pays for it, in this order: several results
in registers (`x0`–`x7`, `v0`–`v7`); no caller widening of narrow integers; no bank closing; then
more argument registers. Its fixed incoming area, which makes every `fast`-to-`fast` tail call fit,
is already part of it. `cc fast` may change between EMIT versions, so objects from two EMIT versions
call each other through `cc c`.
**Alternatives:** *Departing now* — guesses without a benchmark. *Never departing* — leaves the
multiple-result gain on the table that Swift's `swiftcc` and GHC's convention show is real.
**Revisit when:** the benchmark corpus exists and a sysl front end makes multi-result calls.

## D42. The Darwin frame layout
*2026-12-10 · `aarch64.md` § The frame*

**Decision:** Confirmed: frame pointer always kept, pairs saved with `stp`, `___chkstk_darwin`
probes beyond 4096 bytes, the 128-byte red zone in leaves.

## D43. Stack protectors
*2026-12-10 · `aarch64.md` § The frame*

**Decision:** Not now; the shape is fixed. A function attribute `protect(strong | all)` in the IR;
the frame pass places the canary between the saved `x29`/`x30` pair and the locals, puts the guarded
arrays next to it, loads `___stack_chk_guard` in the prologue and checks it before every return and
every `tail call`, calling `___stack_chk_fail` on mismatch.
**Alternatives:** *The front end inserts the canary* — it would need the frame layout, which only
the back end knows (the ABI-in-the-front-end mistake again). *Always on* — a cost C programs do not
ask for.
**Revisit when:** cmit gains `-fstack-protector`, or a user asks.

## D44. The Mach-O writer
*2026-12-10 · `aarch64.md` § Mach-O*

**Decision:** Confirmed as described: the listed sections, symbols, relocations, `LC_BUILD_VERSION`,
compact unwind with `__eh_frame` for other frames, the system linker (D37), and every object read
back by `otool` in the tests.

## D45. Debug information format
*2026-12-10 · `aarch64.md` § Mach-O*

**Decision:** DWARF 5, in the object's `__DWARF` sections, left there for the linker's debug map,
with `dsymutil` making the `.dSYM`, as clang does. Checked on this machine: Apple clang 21 emits
DWARF 5 by default (`dwarfdump` of a `clang -g` object reports `version = 0x0005`). Variable
locations come from the side table (D23).
**Alternatives:** *DWARF 4* — older, larger (no `.debug_str_offsets`/`.debug_addr` indirection),
and no longer clang's default here. *A format of EMIT's own* — no debugger reads it.
**Revisit when:** debug information is built (roadmap step 6).

## D46. cmit's lowering design
*2026-12-10 · `cmit.md`*

**Decision:** Confirmed: the target as one value, the type table, every local in a slot with
`mem2reg` after, C's undefined behaviour as poison with `-fcheck` as traps, the pointer table, the
canonical loop forms, flat lowering for functions with `goto`. One addition, from D13: a bit-field
store loads its storage unit, **freezes** it, then masks and stores.
**Why:** a front end that states the C abstract machine directly lets the interpreter check the
lowering against C's own rules; all cleverness is EMIT's job (clang's `-O0` IR shape, minus clang's
ABI work).

## D47. Strict aliasing in cmit
*2026-12-10 · `cmit.md` § Open*

**Decision:** Confirmed: no alias classes at first (as `-fno-strict-aliasing`); classes come later
behind a flag.
**Why:** a wrong class miscompiles silently, and C's effective-type rules are unsettled at their
edges (unions, `memcpy`'d objects); Linux and many C projects build with strict aliasing off.
**Revisit when:** the interpreter can check alias classes (an effective-type shadow per byte), so a
wrong class is reported, not silently miscompiled.

## D48. Does `-fcheck` check pointer arithmetic?
*2026-12-10 · `cmit.md` § Open*

**Decision:** Only where the bound is **known statically in the front end**: indexing an array whose
size is in its type (`int a[10]; a[i]`) checks `i` against the size and traps. Nothing that needs
allocation sizes at run time. Full bounds checking is the interpreter's job, which checks every
access exactly.
**Alternatives:** *Run-time allocation bounds* (fat pointers, SoftBound, ASan's shadow memory) — a
runtime library and an ABI change, against `-fcheck`'s promise of a compare and branch and no
library.
**Why:** this is what UBSan's `-fsanitize=array-bounds` does and why: the static bound is free to
know and catches the common case.

## D49. The interpreter's design
*2026-12-10 · `interpreter.md`*

**Decision:** Confirmed: refinement as the comparison, choices as outcome sets with enumeration for
small cases, exact poison, per-byte provenance fragments, concrete deterministic addresses, vector
clocks for races. D1's NaN rule is added to the choices: an arithmetic NaN result is a choice point,
enumerated over a small representative set (the canonical NaN and each input NaN's payload, with
either sign) when comparing.
**Why:** this is Alive2's and Miri's approach, combined: refinement as the correctness criterion
(Alive2) and an executable abstract machine that reports the exact operation at fault (Miri).

## D50. A weak-memory model checker
*2026-12-10 · `interpreter.md` § Open*

**Decision:** A separate tool, later, reusing the interpreter's step function: stateless
model-checking of RC11 in the GenMC style (dynamic partial-order reduction over execution graphs).
The AArch64 atomics mapping is checked separately against the published RC11-to-Armv8 mappings
with `herd7`'s litmus tests.
**Alternatives:** *Exploring weak outcomes inside the interpreter* — slows every run for a property
few tests need.
**Revisit when:** the first concurrent program or lock-free library enters the corpus, or the AArch64
atomic selection rules are written.

## D51. Host functions in sysl, or as IR
*2026-12-10 · `interpreter.md` § Open*

**Decision:** Both, split by what they touch. A **small host interface** stays in sysl — write and
read on a stream, exit, allocate and free (allocation identity is interpreter state), the clock.
Everything above it (`string.h`, `memcmp`, the `printf` family's formatting) becomes an **IR libc**,
written in C, lowered by cmit and linked into every interpreted run, so its undefined behaviour is
checked by the interpreter like user code.
**Alternatives:** *All in sysl* — every function must re-state its own UB checks, a second
specification of C's library. *All as IR* — I/O and allocation cannot be expressed in IR.
**Why:** KLEE's model (klee-uclibc compiled to the IR it executes) over a small set of primitives
is the one that scales to a real libc; Miri does the same for Rust's standard library over a small
set of shims.
**Revisit when:** cmit lowers the corpus (the IR libc needs cmit), until then the sysl host functions
stand.

## D52. cmit's editions and `-std`
*2026-12-10 · `c17.md` § 1*

**Decision:** `-std=c99|c11|c17`, plus the aliases `c18` and `iso9899:1999/2011/2017/2018`. The
last one given wins, and c17 is the default. C11's keywords and `_Generic` are keywords in every
edition. `-std=gnu*` is refused with the accepted list.
**Alternatives:**
- *Accepting `gnu17`*, clang's default, would oblige cmit to GNU keyword spellings (`typeof`,
  `asm`) and `__STRICT_ANSI__` rules that nothing has designed yet.
- *Dropping c99* would lose the copied tests that pin C99 answers. With twins, both editions stay
  meaningful.

**Why:** this is b8cc's C1, already landed in Bitty8 at `65ccb36`, so the port is mechanical. Clang
and GCC also keep C11's keywords in C99 mode, since they are reserved identifiers there.
**Revisit when:** a real build passes `-std=gnu*` to cmit.

## D53. Darwin arm64 first, with real alignment from the first part
*2026-12-10 · `c17.md` § 1, § 3.1*

**Decision:** cmit's first target uses the platform's sizes and alignments, with `long double` the
same as `double`. Bitty8's target, where every alignment is 1, stays as a second `Target` value.
**Alternatives:** *Keeping alignment 1 for now* would make every layout, every ABI test and every
`_Alignof` change twice.
**Why:** EMIT links with clang-compiled code and with libSystem, so the layouts are ABI.

## D54. Extended alignment is honoured
*2026-12-10 · `c17.md` § 3.1*

**Decision:** every power of two up to 2²⁸ is honoured for objects, members, slots and `alloca`s.
On Darwin `max_align_t` is 8, so this includes the common `_Alignas(16)`.
**Alternatives:** *Refusing extended alignments*, which §6.7.5p3 permits, would reject ordinary
SIMD and cache-line code.
**Why:** clang and GCC honour them. The cost is frame realignment (D72), which every production back
end has, LLVM's `stackrealign` among them.

## D55. cmit writes every layout explicitly
*2026-12-10 · `c17.md` § 3.1*

**Decision:** every layout cmit emits states its field offsets, its size and its alignment.
**Alternatives:** *Letting EMIT compute layouts from its C rules* would put C's layout algorithm in
two places, which would have to agree on bit-fields and `_Alignas`.
**Why:** the checker must compute the layout anyway, for constant expressions. Clang does the same:
`CGRecordLayout` lowers its own `ASTRecordLayout` to an LLVM struct with explicit padding.

## D56. `_Atomic` layout follows clang
*2026-12-10 · `c17.md` § 3.2*

**Decision:** an atomic type of up to 16 bytes is padded to a power of two and aligned to its size.
Above 16 bytes it keeps `T`'s size and alignment.
**Alternatives:**
- *GCC's rule*, which pads but aligns only power-of-two sizes, is incompatible with clang on this
  platform.
- *Keeping `T`'s layout always* gives up lock-freedom for a 3-byte struct.

**Why:** atomic layout is ABI on Darwin, where clang is the system compiler (checked:
`_Atomic struct { char a, b, c; }` is 4 bytes, aligned 4).

## D57. C atomics up to 16 bytes are IR atomics; larger ones call the platform's libatomic
*2026-12-10 · `c17.md` § 3.2*

**Decision:** up to 16 bytes, cmit emits `load.atomic`, `store.atomic`, `rmw` and `cmpxchg`, which
are lock-free on Armv8.5 through LSE, LSE2 and `casp`. So every `ATOMIC_*_LOCK_FREE` is 2. Above 16
bytes cmit calls the generic `__atomic_*` functions in libSystem.
**Alternatives:**
- *An `emitrt` lock table* would let a clang-compiled unit and a cmit-compiled one lock the same
  object with different locks.
- *An IR atomic of any size* fails for a 24-byte struct, which has no power-of-two type (D71).

**Why:** this is the libatomic ABI that GCC, clang and compiler-rt share, and Darwin ships it
(checked: clang calls `___atomic_load` for a 24-byte struct). It applies D17 and D27 to C.

## D58. Atomic compound assignment: `rmw` where it is exact, a `cmpxchg` loop otherwise
*2026-12-10 · `c17.md` § 3.2*

**Decision:** integer `+ - & | ^` and pointer steps become one `rmw`. Everything else becomes a
weak-`cmpxchg` loop, and so does every signed operation under `-fcheck`, which then traps at the
source location.
**Alternatives:** *Always looping* is slower under contention, and LSE's `ldadd` exists.
**Why:** clang emits `atomicrmw` for the same five operations and a cmpxchg loop for the rest.
Truncation from the promoted type commutes with exactly those five, so the narrow `rmw` is exact.

## D59. Two atomic builtin families, with clang's header readable unchanged
*2026-12-10 · `c17.md` § 3.2*

**Decision:** cmit provides clang's `__c11_atomic_*` family and GCC's `__atomic_*` family, with
clang's predefined order and lock-free macros. A memory order that is not a constant becomes
`seq_cst`, and so does an invalid constant, after clang's warning.
**Alternatives:** *A private `__cmit_atomic_*` set* would mean nothing written for clang or GCC
compiles.
**Why:** clang's `stdatomic.h` then reads unchanged, which gives a free oracle. GCC also treats an
unknown order as `seq_cst`.

## D60. `_Complex` has no IR type
*2026-12-10 · `c17.md` § 3.4*

**Decision:** in lowering a complex value is a pair of SSA scalars. In memory and in signatures it
is `struct { T, T }`.
**Alternatives:**
- *An IR complex type*, like MLIR's `complex` dialect or GCC's `COMPLEX_TYPE` (which GIMPLE's
  `tree-complex.c` lowers early), adds a type, operations and verifier rules for one front end's
  convenience.
- *`<2 x f64>`* is wrong for the ABI: the vector convention passes it in one `q` register, not as an
  HFA in `d0`/`d1`.

**Why:** LLVM has no complex type either. Clang lowers to pairs, and AAPCS64's HFA rule (D73)
gives the right registers without a marker (D74).

## D61. Complex `*` inline with a NaN fallback, `/` by call, no contraction
*2026-12-10 · `c17.md` § 3.4*

**Decision:**
- `*` is the textbook formula inline, with a cold call to `__mul*c3` only when both parts come out
  NaN.
- `/` always calls `__div*c3`.
- The expansion is never contracted.
- `#pragma STDC CX_LIMITED_RANGE ON` inlines the textbook formulas for both.

**Alternatives:**
- *Always calling for `*`* makes the common finite product pay for a call.
- *Inlining Smith's division* is not enough: Annex G's infinities need G.5.1's full algorithm, which
  is too large to inline at every `/`.

**Why:** this is exactly clang's code on this machine (checked: four `fmul`, an `fcmp`, `___muldc3`
on the slow path, and a tail call to `___divdc3`), and GCC's default too, so results match bit for
bit.

## D62. Complex helpers: libSystem on Darwin, C copies in `emitrt`, one algorithm folded in sysl
*2026-12-10 · `c17.md` § 3.4*

**Decision:** native code calls compiler-rt's helpers in libSystem. `emitrt` holds C versions of
G.5.1's algorithms, compiled by cmit with contraction off, for the interpreter and for later targets
without compiler-rt. The checker folds complex constants with the same algorithm, written in sysl,
and tests tie all three implementations together.
**Alternatives:**
- *Linking emitrt's copies natively* duplicates libSystem's symbols, against D27.
- *Hand-written assembly* is several times the work for no gain.

**Why:** this is b8cc's plan's answer (helpers in C), adjusted for a host that already has
compiler-rt. Writing the helpers in
C also has cmit compile part of its own runtime.

## D63. Annexes F and G not claimed; `_Imaginary` out
*2026-12-10 · `c17.md` § 2.1, § 3.4*

**Decision:** cmit defines neither `__STDC_IEC_559__` nor `__STDC_IEC_559_COMPLEX__`. G.5.1's
behaviour is still met, and `_Imaginary` is refused with a reason.
**Alternatives:** *Claiming Annex G* requires `_Imaginary` and an audit of the library.
**Why:** clang on Darwin claims neither annex (checked), and Annex G is optional (G.1p1).
**Revisit when:** someone audits Annex F for EMIT's float lowering together with libSystem's math
library.

## D64. GNU imaginary constants and complex brace initializers are accepted
*2026-12-10 · `c17.md` § 3.4*

**Decision:** constants in the style of `1.0iF`, and `(double _Complex){re, im}`, are accepted in
every edition.
**Alternatives:** *A private `complex.h`* would shadow the SDK's declarations of 66 functions.
**Why:** the SDK's own `complex.h` uses both (checked), so the host's header cannot be read without
them.

## D65. VLAs are supported and freed at block exit
*2026-12-10 · `c17.md` § 3.6*

**Decision:** VLAs stay. Each is an `alloca` inside a `stack.save`/`stack.restore` pair around the
block that declares it (D68), and `__STDC_NO_VLA__` stays undefined.
**Alternatives:** *Defining `__STDC_NO_VLA__`* would discard support cmit's checker already has,
and clang supports VLAs.
**Why:** clang frees VLA storage at every scope exit, and C requires it (§6.2.4p7).

## D66. Thread-locals use the IR's `thread_local`
*2026-12-10 · `c17.md` § 3.3*

**Decision:** a `_Thread_local` object becomes a `thread_local` global. The checker refuses its
address in constant expressions (§6.6p9) before lowering runs.
**Alternatives:** none worth having, since the IR already has the feature.
**Why:** on Darwin it lowers to the TLV descriptors clang emits (checked).

## D67. cmit ships a header directory
*2026-12-10 · `c17.md` § 3.8*

**Decision:** cmit ships the headers the SDK leaves to the compiler: `stdarg.h`, `stdalign.h`,
`stdnoreturn.h`, `stdbool.h` and `stdatomic.h`. The directory is searched after `-I` and before the
SDK.
**Alternatives:** *Borrowing clang's resource headers* fails because they depend on clang-only
builtins and on `__has_feature`.
**Why:** clang and GCC each ship such a directory, and the SDK lacks these headers (checked).

## D68. Short-lived `alloca`s: marks with `stack.save` and `stack.restore`
*2026-12-10 · `ir.md` § Memory*

**Decision:** `%m = stack.save` gives a mark, a `ptr` with no provenance. `stack.restore %m` ends
the lives of every `alloca` that the activation made after the mark. Marks nest. Restoring a mark
already freed past is undefined behaviour, and so is restoring one taken in another activation.
Both operations read and write memory. On AArch64 they are `mov` to and from `sp`.
**Alternatives:**
- *An `alloca` scoped to its region* fails because a function with a `goto` is lowered as plain
  blocks (`cmit.md`), so there is no region to scope it to.
- *An `alloca.free %p` per allocation* must still be LIFO, which a mark states directly, and it
  needs one operation per VLA where a mark needs one per block.
- *Leaving `alloca` function-scoped* lets a VLA in a loop grow the stack without bound.

**Why:** these are LLVM's `stacksave` and `stackrestore` (and Cranelift's dynamic stack slots solve
the same problem), made precise in terms of allocation lifetimes, so the interpreter checks each use
after a restore.

## D69. `va.arg` of a layout
*2026-12-10 · `ir.md` § Calls*

**Decision:** a second form, `va.arg %L, %ap into %dst`, copies the next argument, passed as a
`byval L`, into memory, beside the value form `va.arg T`.
**Alternatives:**
- *Front ends walking the `va_list` themselves* would put the target's variadic convention in every
  front end, which is exactly what EMIT owns.
- *Returning a pointer into the argument area* leaves the result dangling on targets that pass
  aggregates in registers.

**Why:** it mirrors `byval` and `sret`, so EMIT owns every part of the convention. C's `va_arg` of a
struct, a union or a `_Complex` needs it.

## D70. Volatile atomics
*2026-12-10 · `ir.md` § Atomics*

**Decision:** a `.volatile` suffix on any atomic access. Such an access is never removed, merged,
split or duplicated, and it happens exactly once per execution.
**Alternatives:** *Lowering `volatile _Atomic` to the plain atomic* is wrong, because the IR may
remove an unused relaxed load, and a volatile one must stay.
**Why:** C allows `volatile _Atomic`, and LLVM likewise marks its atomic loads and stores
`volatile`. It reuses `load.volatile`'s rules rather than adding new ones.

## D71. Wide and odd-sized atomics through the `__atomic_*` ABI
*2026-12-10 · `ir.md` § Atomics; `aarch64.md` § Runtime; `interpreter.md` § Calls out of the module*

**Decision:** this makes D17 and D27 concrete. An IR atomic with no lock-free sequence lowers to the
sized `__atomic_*` functions up to 16 bytes and to the generic ones above that, taken from the
platform's library (libSystem on Darwin), or from `emitrt` under the same names where the platform
has none. Never a private lock table. An object whose size is not a power of two has no IR atomic,
so the front end calls the generic functions itself. The interpreter knows them all as
indivisible `sync` host functions.
**Alternatives:** *Any-size IR atomics* (`load.atomic` of a layout) would add an operation whose
only lowering is the same call.
**Why:** this is the libatomic ABI that GCC, clang and compiler-rt share. A lock must be shared with
code from other compilers, or the object is not atomic.

## D72. AArch64 frame realignment above 16 bytes
*2026-12-10 · `aarch64.md` § The frame*

**Decision:**
- When a slot or an `alloca` asks for more than 16 bytes of alignment, the prologue masks `sp`
  (`sub x9, sp, #size`, then `and sp, x9, #-A`).
- Incoming arguments are reached from `x29`, and locals from `sp`.
- With an `alloca` present as well, `x19` becomes a reserved base pointer.
- The epilogue restores `sp` from `x29`.
- The stack probe counts the slack.
- Such a frame uses `__eh_frame` CFI.

**Alternatives:**
- *Over-allocating and aligning each object by hand* wastes stack per object and complicates
  addressing.
- *Refusing alignments above 16* is ruled out by D54.

**Why:** this is LLVM's AArch64 frame lowering, which uses `x19` as its base pointer for exactly
this case, and clang's output on Darwin.

## D73. HFA classification on flattened fields
*2026-12-10 · `aarch64.md` § The calling convention*

**Decision:** the classifier opens nested structs and arrays and counts union-shaped overlapping
fields, so a `_Complex` counts as two elements. A layout is homogeneous when 1–4 elements of one
float type, or of one 8- or 16-byte vector type, tile it with no padding. Any bit-field disqualifies
it.
**Alternatives:** *Counting only the top-level fields* misclassifies `struct { float v[3]; }` and
nested structs, which AAPCS64 § 5.9.5 calls HFAs.
**Why:** AAPCS64 defines it this way, and the both-directions tests against clang check it.

## D74. No complex marker on layouts yet
*2026-12-10 · `ir.md` § Calls*

**Decision:** a `byval` or `sret` layout carries no "complex" flag. On AArch64, `struct { T, T }`
classifies exactly as `_Complex T` does (D73).
**Alternatives:** *Adding the marker now* designs for a convention no target here has.
**Why:** like `f80` (D10) and scalable vectors (D11), the marker arrives with the target that needs
it. Its shape is fixed now: a word on the layout, read only by the classifier.
**Revisit when:** an x86-64 target is started. SysV passes `long double _Complex` (class
COMPLEX_X87) unlike a struct of two `long double`s.

## D75. The level trait, and what depends on the level
*2026-12-10 · `mir.md` § Overview; `ir/…/level.sysl`, `func.sysl`, `desc.sysl`*

**Decision:** `trait Level` has four associated types — `Op` (the operation), `Ty` (what a value is
typed by: an IR type, a register class), `Rule` (the descriptor's typing part) and `Env` (what the
level's rules read beside the function: the IR's `&Module`) — and five members with no receiver:
`desc(op) -> OpDesc[Rule]`, `word(op)`, `ty_text(env, t)`, and the verifier hooks `refers` and
`check`. Only `Inst[L].op` and `Value[L].ty` depend on the level; `ValueId` and `InstId` index tags
(`ValueTag`, `InstTag`), so every ID means the same entity at every level. The descriptor is one
generic `OpDesc[R]`, every field but `results` shared. A non-register operand (immediate, condition,
symbol, frame object) is part of the level's `Op`, as the IR's alignment, type and slot already are,
so the operand pool holds only values and the skeleton checks every use's dominance without asking
the level. The IR's level is named `IrLevel`, not `Ir`, because a type may not share its package's
name up to case; `Function` is `Func[IrLevel]`.
**Alternatives:** *IDs per level* (`Id[Inst[L]]`) — an IR `BlockId` would not be a MIR one, against
"selection keeps block identities". *An operand type per level* (`type Operand`, MIR's `def`/`use`/
`imm`/… in the pool) — every walk and the dominance check then need a hook to find the values among
the operands, for a distinction the opcode already carries. *A descriptor type per level* — the
skeleton's verifier would need a trait to read terminator, targets and region counts back out of it.
*Members with a receiver* (a level as a value) — a value nobody needs, and the query would not fold.
**Why:** a second level in the tests (`tests_level.sysl`'s `TestLevel`: four operations, values
typed by a class number) builds, walks and verifies through the skeleton with nothing else, and the
IR's tests pass through the same trait. sysl took all of it without a workaround: associated types,
projections in fields and signatures (`Buf[Inst[L]]`, `[]const L::Ty`), receiverless members called
through a parameter (`L.desc(op)`), and a trait member whose parameter is a generic type over `Self`
(`*Checker[Self]`).
**Revisit when:** the AArch64 level is written: its register-class values, its tied and early
operands (expected in its `Rule`) and its implicit defs test whether the trait needs a member more.

## D76. How far the shared frameworks go now
*2026-12-10 · `design.md` § What EMIT takes from MLIR (item 3); `mir.md` § Overview; `ir/…/check.sysl`*

**Decision:** The **verifier** is shared: `Checker[L]` checks what every level owes — each operation
listed once and located, non-empty blocks ending in their one terminator, dominance of every use with
regions nested, operand and region counts from the descriptor, slot alignment, and each target being
a block of its own region other than the entry, passed its parameters' types — and calls the level's
`refers` before the operand checks and its `check` after them, inside the same walk, so errors come in
block order. The IR's rules (types, results, calls, `break`/`continue`, alignments, target counts)
are its `check`. The **printer** and the **parser** stay the IR's until the MIR text form (D38) is
built. **Use lists** and the **pass manager** do not exist yet at any level; they are written over the
skeleton when they are written.
**Alternatives:** *A generic printer now*, with a hook per operation — its level-independent part is
the namer, the block headers and the location suffix (about sixty lines); the rest is the IR's
structured syntax (`if`/`loop`/`block`, implicit `break` labels), and the hook shapes would be guessed
for a text form that has no code. *A generic parser now* — the same, over 1,700 lines. *The IR's
verifier untouched, with a second structural one for MIR* — two copies of dominance.
**Why:** the verifier's skeleton part is the largest piece of level-independent logic, and a second
level (the tests' `TestLevel`) uses it unchanged. Each target's checks now run before the IR's type
rules and its target count for that operation, a reordering visible only where one operation breaks
both; no existing test changed.
**Revisit when:** the AArch64 MIR text form is implemented: split the printer into `Printer[L]` (namer,
blocks, locations) plus an operation hook, and the parser likewise.

## D77. `_Alignas` on the definition is judged per declaration, as clang does
*2026-12-10 · `c17.md` § 2.1, row 4*

**Decision:** §6.7.5p7 is checked at each declaration of an object as it merges with the earlier
ones. A definition without an alignment specifier — tentative or with an initializer — after a
declaration with one is the error, at that definition. A declaration with one after a definition
with an initializer that had none makes that definition the error. A tentative definition before
it does not. Each offending declaration draws its own error, in clang's wording.
**Alternatives:** *One check at the end of the unit against "the" definition* — the one with an
initializer, or else the last tentative one — is b8cc's C1. It is silent on `_Alignas(1) char i =
1; char i;`, which clang refuses, and reports one error where clang reports two.
**Why:** cmit's diagnostics follow clang's words and places, and the per-declaration rule is what
clang's `mergeAlignedAttrs` does; probing clang 21 settles every case in the tests.

## D78. Darwin arm64's record layout is clang's, with the generic zero-width rule
*2026-12-10 · `c17.md` § 3.1*

**Decision:** on Darwin arm64 a member sits at its alignment, or at its `_Alignas` when that is
stricter. A bit-field starts at the next free bit unless it would then cross a boundary of its
type's alignment, and then it starts at that boundary. A named bit-field raises the record's
alignment to its type's, and an unnamed one does not. A zero-width bit-field moves to its type's
alignment and leaves the record's alignment alone. In a union a bit-field takes its width in whole
bytes. `long long` bit-fields are taken. Bitty8 keeps its packed layout as a second `Platform`.
**Alternatives:**
- *The AAPCS64 rule that a zero-width bit-field raises the record's alignment*, which 32-bit ARM
  applies, gives `struct { char a; int : 0; char b; }` 8 bytes. Clang gives Darwin arm64 5, so it
  would break the ABI.
- *One algorithm for both targets* with Bitty8's alignments set to 1 is not Bitty8's layout. Its
  bit-fields cross bytes freely, and its zero-width bit-field rounds to the type's size.

**Why:** the layout is ABI, and clang on this machine is the oracle. Every rule above was probed,
with over 70 records in the tests and each bit-field's first bit found by setting it in a zeroed struct.

## D79. The alignment limit stays 2²⁸, below clang 21's 2³²
*2026-12-10 · `c17.md` § 3.1*

**Decision:** `_Alignas` is honoured up to 2²⁸. Past it the refusal is `requested alignment must be
268435456 bytes or smaller`, clang's words with cmit's limit. A value past 2³² is refused that way
before it is checked for being a power of two, which is clang's order.
**Alternatives:** *Clang 21's limit of 2³²*, which it reports as `requested alignment must be
4294967296 bytes or smaller`. Clang accepts 2²⁹ to 2³² but honours none of them. A struct with an
`_Alignas(2²⁹)` member has `sizeof` and `_Alignof` 1, a global gets no `.p2align`, and a local's
frame is not realigned. Matching that acceptance would mean matching wrong code or silently
honouring what clang drops.
**Why:** 2²⁸ is the largest alignment clang both accepts and keeps, and older clangs gave exactly
this text. The spec said 2²⁸ was "clang's limit"; that reason was wrong, and `c17.md` § 3.1 now
gives this one.

## D80. Darwin arm64 is the default target, and Bitty8's tests name theirs
*2026-12-10 · `c17.md` § 5, part 2*

**Decision:** `default_target()` is `darwin_arm64()`, and `bitty8()` is the old ABI. The copied
tests that pin Bitty8's answers check for `bitty8()` explicitly, through a `target` parameter on
the test helpers. A Darwin target that differs from `darwin_arm64()` in an ABI fact is refused,
naming the fact. Plain `char`'s signedness, the edition, hosting and the epoch may still vary. The
largest object on Darwin is 2⁶¹ − 1 bytes, and that bounds a struct as well as an array.
**Alternatives:**
- *Keeping Bitty8 as the default* would make every new test name Darwin, and the spec makes
  Darwin first.
- *Leaving structs unbounded, as clang does*: a struct of two 2⁶⁰-byte arrays has 2⁶⁴ bits, which
  cmit's layout counts in a `u64`.

**Why:** a default of Darwin keeps the first target's tests short. Pinning Bitty8 explicitly keeps
its several hundred answers meaningful.

## D81. Redeclared alignments must agree, as clang judges it
*2026-12-10 · `c17.md` § 2.1, row 4*

**Decision:** a declaration of an object with an alignment specifier must give the alignment the
earlier ones gave. That alignment is the stricter of the specifiers' and the type's, so
`_Alignas(0)` counts as the type's. It is compared with the strictest earlier one, and a mismatch is
`redeclaration has different alignment requirement (new vs old)` at the last specifier accepted.
The object keeps the strictest (`Sym.align`).
**Alternatives:** *Comparing with the previous declaration only.* Clang compares with the merged,
strictest one: after `16, 8, 4` it reports `8 vs 16` and `4 vs 16`, and after `8, 16, 16` it
reports only the second.
**Why:** this is §6.7.5p7's "equivalent alignment", which part 1 could not reach while every
alignment was 1. Clang's words and places are cmit's.

## D82. The interpreter's integer values: 64-bit words and a poison flag
*2026-12-10 · `interpreter.md` § Values; `interp/…/value.sysl`, `bits.sysl`*

**Decision:** An integer value is its width, its bits as the module's constants hold them (64-bit
words, least significant first, every bit above the width zero) and a poison flag. A poison value's
words are all zero, so nothing ever reads bits out of one. Every operation is written once over words
(`bits.sysl`) and returns fresh words, so values share their words freely. A width of 0 marks a value
of a type the interpreter does not run yet (a pointer, a float, a vector), and every operation that
would read one refuses it by name. Overflow is judged on the exact result: a product is formed at 2N
bits, signed and unsigned, and fits when the N-bit product extends back to it.
**Alternatives:** *sysl's own `uN`* — sysl's widths are any size, but fixed when sysl compiles, and an
IR width is known only when the program runs; an `i100` would need a `u128` path, an `i8388607` one
more. *An inline `u64` for widths up to 64 and words beyond* — every operation written twice for a
speed the oracle does not need; the run of a million tail calls takes about half a second as it is.
*Poison as a mask per bit* — the IR's poison is per value for integers (`ir.md` § Poison and freeze),
so a mask would hold nothing the flag does not.
**Why:** one representation for every width makes `i1`, `i13`, `i65` and `i8388607` the same code, so
the odd widths the thin slice carries test the same paths as `i64`. Division is restoring division a
bit at a time from the dividend's top one: exact, and quadratic in the width.
**Revisit when:** a program divides values of millions of bits (then Knuth's algorithm D).

## D83. Poison in a checked operation
*2026-12-10 · `ir.md` § Integer arithmetic; `interp/…/eval.sysl`*

**Decision:** An operation in a `trap` mode with a poison operand gives poison and does not trap; in
a `flag` mode both results are poison. A division has two exceptions: a poison divisor in the `trap`
mode is undefined behaviour (item 3, as the spec already said), and a zero divisor traps whatever the
dividend, poison included. A poison dividend over −1 gives poison.
**Alternatives:** *Trap whenever some value of the poison would overflow* — makes the trap depend on a
value nobody chose, so a pass that freezes the operand could remove a trap. *Undefined behaviour for
any poison operand of a checked operation* — widens item 3 beyond the decisions it lists, and a
checked add of a value computed under `poison.s` is an ordinary program.
**Why:** a pure operation's rule is "poison in, poison out", and a `trap` mode's trap is decided by
the operands' values, which poison does not have. A zero divisor is the exception that proves it:
there the trap does not depend on the dividend at all, so every value of the poison traps.
**Superseded by D87:** a poison operand in a `trap` mode is undefined behaviour.

## D84. The interpreter's machine: frames and region cursors on its own stacks
*2026-12-10 · `interpreter.md` § How it runs; `interp/…/machine.sysl`*

**Decision:** Nothing in the interpreter recurses. A call pushes a frame (the function, a value per
`ValueId`, a stack of cursors) on the machine's stack; entering an `if` arm, a `loop` or a `block`
pushes a cursor on its frame's, and the operation that owns the region stays the cursor below it
until the region is left. `yield` pops one cursor and gives the owner its results; `break` to region
R pops cursors up to and including R's; `continue` to R pops those inside R and starts R's entry
block again with its new parameters. A `tail call` replaces the top frame, so tail recursion runs in
one frame. Block arguments are all read before any parameter is set.
**Alternatives:** *A recursive evaluator* (a sysl call per IR call or region) — the IR's depth would
become the host's, and a deep tail recursion would overflow the host's stack, which the IR promises
does not happen. *Unwinding regions by a result code returned up nested loops* — the same stack, kept
implicitly in sysl frames.
**Why:** the cursor stack makes `break 'outer` a pop to a known depth, and the explicit frame stack
gives the call-depth limit (D85) and constant-space tail calls for free.

## D85. The interpreter's limits and its outcome
*2026-12-10 · `interpreter.md` § What a comparison checks, § Undefined behaviour and traps;
`interp/…/value.sysl`, `machine.sysl`*

**Decision:** A run executes at most `max_steps` operations (every operation is a step, the
structured ones and terminators included; a billion by default) and holds at most `max_depth` frames
(the entry function's is one; a `tail call` adds none; ten thousand by default). Reaching either
makes the run **inconclusive** (D14), naming the limit. An outcome is the bytes written and how the
run ended: `ret` with its results; `exit` with its status; a **trap** with its kind (`overflow`,
`division by zero`, `division overflow`, `trap`), the function, the operation's full name and its
location; **undefined behaviour** with its item, what broke it, the function, the operation and the
location; **inconclusive**; or an **error** — the text does not parse or verify, there is no entry, or
something not interpreted yet (an operation, a type, a host function) was reached. An outcome is
written as one line (`trap (overflow) at "f.c":3:9 in @main: add.trap.s`), which the tests assert.
**Alternatives:** *A time limit* — not reproducible. *Counting only calls and back edges* — a
straight-line body could not be bounded, and the count would depend on how the IR is shaped.
*Reporting "not interpreted yet" as undefined behaviour* — it is the interpreter's gap, not the
program's fault.
**Why:** refinement checks compare outcomes, so an outcome is data with every part a comparison
needs, and its text is stable enough to assert exactly.

## D86. The first host functions: `putchar` and `exit`
*2026-12-10 · `interpreter.md` § Calls out of the module; `interp/…/machine.sysl`*

**Decision:** Until the IR libc (D51), the host gives `putchar` (`(i32) -> i32`, writing the low byte
and returning it) and `exit` (`(i32)`, ending the run with its status). A declaration of either with
another signature is undefined behaviour item 6 at the call; a poison argument is item 3, since a host
function decides on its arguments (what to write, the status). A call to any other declaration is an
error naming it.
**Alternatives:** *A `printf` now* — formatting belongs to the IR libc; the tests print through
`putchar`. *Accepting any signature with the right name* — a C front end that declares `putchar`
wrongly must be caught where the program is wrong.
**Why:** the smallest host set that lets a program write output and end with a status, each part of
it checked as the IR's own calls are.

## D87. A poison operand in a `trap` mode is undefined behaviour
*2026-12-10 · decided by the director · `ir.md` § Integer arithmetic, § Undefined behaviour (item
8); `interpreter.md` § Undefined behaviour and traps; `interp/…/eval.sysl`*

**Supersedes D83.**
**Decision:** A poison operand of an operation in a `trap` mode — `add`, `sub`, `mul`, `neg` and
`abs` in `trap.s`, `trap.u` or `trap.su`; `div.*.trap` and `rem.*.trap`, dividend or divisor; and
`ftoi.*.trap` — is undefined behaviour, a new item 8 of the list, which stays exhaustive (D14). The
interpreter checks it before any overflow, zero or MIN / −1 check and reports `operand k is poison`,
naming the first poison operand. The poison-trap-mode divisor leaves item 3 for item 8. The other
modes keep propagating poison: `wrap` and `poison` give poison; a `flag` mode, which never traps,
gives a poison value and a poison flag; `div.*.poison` and `rem.*.poison` give poison for a poison
operand or a zero divisor. A zero divisor with no poison operand still traps in the `trap` mode.
**Alternatives:** *D83, poison in and poison out with no trap* — compiled code cannot honour it: the
register holds some bits, the check on them may fire, and a trap is observable, so legalised and
selected code would disagree with the interpreter whenever the bits trip the check. *Trap whenever
some value of the poison would* — compiled code cannot honour that either, for the bits that do not.
*Folding it into item 3* — item 3 is the list of decisions; an operand of an arithmetic operation is
not one, and its own item gives the report its own name.
**Why:** undefined behaviour is the only rule that every outcome of compiled code refines. It is the
same shape as branching on poison, and a front end that wants a checked operation on a maybe-poison
value freezes it first.

## D88. An anonymous member binds its qualifiers and its `_Alignas` as a named member does
*2026-12-10 · `c17.md` § 2.1, row 8*

**Decision:** a member reached through a qualified anonymous structure or union has that member's
qualifiers added to its own, every level's together: in `struct { const struct { int a; }; } v;`,
`v.a` is `const int` and `v.a = 1` is refused. An `_Alignas` on an anonymous member is checked by
§6.7.5p4 as on a named one, so one weaker than the member's own alignment is `requested alignment
is less than minimum alignment of 4 for type 'struct <anonymous>'`. A stricter one moves the member,
as clang moves it.
**Alternatives:** *clang's behaviour*, which lets `v.a = 1` through and accepts `_Alignas(1)
struct { int x; };` silently, keeping the alignment of 4.
**Why:** §6.7.2.1p13 makes the anonymous member's members the enclosing record's members, but their
bytes are still the anonymous member's, and §6.7.5p4 constrains every member being declared. b8cc's
C2 already refuses the write. Clang's silence is a gap in its checks, not a layout rule: it lays the
records out the same way.

## D89. `wchar_t` is `int` on Darwin, so `_Generic` cannot tell them apart
*2026-12-10 · `c17.md` § 2.1, row 2*

**Decision:** § 2.1 row 2 no longer lists `wchar_t` against `int` among the distinct types a
selection must keep apart. On Darwin arm64 `wchar_t` is a typedef of `int` (`__WCHAR_TYPE__` is
`int`), so `_Generic(1, int: 1, __WCHAR_TYPE__: 2)` is refused for compatible types, and `L'a'`
chooses an `int` association. The distinct pairs that are tested are `long` against `long long`,
`unsigned long` against `unsigned long long`, `double` against `long double`, and `char` against
`signed char` and `unsigned char`.
**Alternatives:** *a distinct `wchar_t` type*, which is C++'s, not C's.
**Why:** C defines `wchar_t` as a typedef of an integer type (§7.19p2), and clang gives these
answers on this machine.

## D90. The interpreter's pointers and memory: allocations, bytes and fragments
*2026-12-10 · `interpreter.md` § Values, § Memory; `ir.md` § Memory; `interp/…/memory.sysl`, `machine.sysl`, `value.sysl`*

**Decision:** A pointer is an address, held in the integer's words at the target's pointer width (whole
bytes, at most 64 bits), and a provenance: an allocation, or none. An allocation is a global, a
function's address (no bytes), a slot, an `alloca`, a heap allocation or a `stack.save` mark (no bytes);
it has a name for reports, a base, a size, a life, an exposed flag, and per byte a value, a poison flag
and a fragment (the stored pointer's allocation and the byte's index in it). A pointer loaded keeps its
provenance only when its bytes are one pointer's fragments in order; integer bytes, `fill`, or bytes out
of order give an address with none. An `iN` takes ⌈N/8⌉ bytes, little-endian, its upper bits written as
zero and ignored when read. Addresses start at `0x10000`; every allocation leaves a 16-byte gap and sits
at an odd multiple of its alignment; addresses are never reused. Every access is checked before it
touches a byte: poison address (item 3), provenance, `extern`, liveness, bounds, `constant` (item 1),
then alignment (item 2). The live allocations may hold `max_bytes` (16 MiB by default); past it, or past
the address space, the run is inconclusive.
**Alternatives:** *Addresses packed with no gap* — then one allocation's one-past-the-end is the next's
start, and `ptr.from_exposed` would need a wildcard resolved at first use. *Bases at their alignment
exactly* — a slot of `align 4` would often sit at 8 or 16, hiding a load that states `align 8`. *Reusing
freed addresses* — what a real allocator does, but a use after free could then land in a live
allocation of another provenance and be reported confusingly or, through an integer, not at all.
*Provenance per whole value in memory* (a side table of pointer stores) — a pointer copied a byte at a
time, as `copy` must allow, would lose it. *Upper bits of an `iN` as poison* — per-byte poison would
then poison the value itself on reload.
**Why:** each choice makes a bug the deterministic outcome on every run: the odd-multiple base turns an
over-stated alignment into item 2 at offset 0, the gaps and no reuse turn every stale or out-of-range
pointer into item 1, and the fragments are the exact per-byte model `copy` exists to preserve (D13).
Every rule is one compiled code can honour: zeroing the upper bits is one mask before a store.
**Revisit when:** a program needs more than 16 MiB, or a target is big-endian.

## D91. Exposure, casts to pointers, `inbounds`, and calls through pointers
*2026-12-10 · `ir.md` § Pointers and provenance; `interp/…/machine.sysl`*

**Decision:** `ptr.from_exposed` chooses at the cast the live exposed allocation whose footprint, one past
the end included, holds the address; the interpreter's gaps make it unique, and the spec says the first
access decides where two touch (PNVI-ae-udi). An allocation that dies stops being exposed. The integer
operand of `ptr.from_exposed` and `ptr.with_addr` is read as unsigned at any width and cut or
zero-extended to the pointer's. A pointer's bytes loaded as an integer expose nothing. `ptr.add.inbounds`
judges the exact result (an offset that does not fit 64 bits signed is never in bounds) against the
allocation's footprint, alive or not; with no provenance only offset 0 is in bounds. `call.indirect`
reaches the function whose address the pointer holds, whatever its provenance, and its signature must be
the call's (item 6); no function there is item 6 too.
**Alternatives:** *A wildcard provenance resolved at first access* — exact for adjacent allocations, which
the interpreter never has. *Exposing on an integer load* (TS 6010) — `load` would need the `exposes`
effect, and deleting an unused load would become a transformation that can make a program undefined.
*Requiring the address operand to be pointer-width* — sound, but a tightening of the verifier that no
front end has asked for; zero extension is what `ptr.addr` widened back gives. *Checking provenance on
calls* — code is not data an access reads, and compiled code cannot tell.
**Why:** the cast stays a pure function of the state at the cast, and `load` stays deletable.
**Superseded in part by D94:** an integer load of a pointer's bytes exposes; the rest stands.

## D92. The undefined-behaviour list names every misuse of memory
*2026-12-10 · `ir.md` § Undefined behaviour, § Poison and freeze, § Memory; `interpreter.md` § Undefined behaviour and traps*

**Decision:** Item 1 covers every access (a host function's too), a write to a `constant` global,
freeing anything but the start of a live heap allocation, and a `stack.restore` of anything but a live
mark of this activation. Item 3's decisions include a `copy`'s and `fill`'s pointers and length (even
zero), an `alloca`'s size, a restore's mark, and a byte a host function decides on. Item 7 covers an
overlapping `copy` or `memcpy`. A `copy` or `fill` of zero bytes touches nothing.
**Alternatives:** *Leaving them off* — the list is exhaustive (D14), so each would be defined, and the
interpreter would have to give a value where compiled code crashes or corrupts memory. *A trap for a
write to a constant global* — merged or relocated constants may sit in writable memory, so compiled
code cannot promise to trap. *Requiring live, aligned pointers for zero bytes* (C's `memcpy(NULL, …,
0)`) — nothing compiled reads them, and C2y drops the rule.
**Why:** the soundness check: for each, compiled AArch64 code can neither be made to trap nor to give
the defined answer (a store to a constant may succeed or fault, `free` and `mov sp` trust their
operand, `memcpy` copies in any order, a poison length is a garbage count), so undefined behaviour is
the only rule every compiled outcome refines.

## D93. The memory host functions
*2026-12-10 · `interpreter.md` § Calls out of the module; `interp/…/machine.sysl`*

**Decision:** The host adds `malloc`, `calloc`, `realloc`, `free`, `memcpy`, `memmove`, `memset`,
`memcmp` and `strlen`, with `size_t` the pointer's width. Heap allocations are aligned to 16 and
poison (`calloc`'s zero). `malloc(0)` is unique; a size above half the address space or an overflowing
`calloc` gives `null`; `realloc(p, 0)` frees `p` and gives an empty allocation (Darwin); `realloc`
copies bytes whole and leaves `p` alive when refused. `memcmp` gives the difference of the first
differing unsigned bytes. `puts` and the formatting functions wait for the IR libc (D51).
**Alternatives:** *`null` for `malloc(0)`* — C allows it, but Darwin, the default target (D80), does not
do it. *`memcmp`'s sign only* — what C promises; the difference is what Darwin returns, and a
comparison against compiled code needs one value.
**Why:** enough of `stdlib.h` and `string.h` to write tests of the memory model in IR, each function
checking its accesses exactly as `copy` and `fill` do.

## D94. An integer load of a pointer's bytes exposes its allocation
*2026-12-10 · decided by the director · `ir.md` § Effects, § Pointers and provenance; `interpreter.md` § Memory; `ir/…/desc.sysl`, `module.sysl`; `interp/…/memory.sysl`*

**Supersedes D91's exposure rule.**
**Decision:** A `load` of anything but a pointer (or a vector of pointers) whose bytes include any pointer
fragment exposes, at the load, each allocation those fragments point to; the value loaded has no
provenance. One fragment is enough, and a load that comes out poison still read its fragments. A
pointer-typed load, a `copy`, and a `store` of a pointer expose nothing. A host function exposes only
if it returns bytes as an integer; `memcmp` and `strlen` decide on bytes and return none, so they do
not. A load's descriptor carries `exposes`, since it cannot see its type; `Module.inst_effects`
removes it for a load of pointers. A pass may delete a non-pointer load unused, move it across another
`exposes` operation, or treat it as pure only when it proves the bytes hold no pointer fragment.
**Alternatives:** *D91: expose nothing, and let the front end write `ptr.expose`* — cmit cannot know
which copies carry pointer bytes (`memcpy` through `void *`, a `char` loop, a union), so
`memcpy(&u, &p, sizeof p); *(int *)u = 1;`, defined in C17 with TS 6010, would be undefined in EMIT,
and an optimiser trusting that `ptr.from_exposed` pointers miss unexposed allocations would
miscompile it. *Exposing on every copy* — a `copy` keeps the fragments, so the pointer is still a
pointer and nothing about it has been revealed. *Exposing on a pointer load* — the provenance travels
with the value; nothing is lost that exposure would have to stand in for.
**Why:** it is the one place an address escapes its provenance without an operation saying so, which
is LLVM's provenance-bug class; the cost is that dead integer loads need a proof to delete, which
mem2reg and store-to-load forwarding already have.

## D95. Wide division up to 128 bits calls compiler-rt, which never sees what it leaves undefined
*2026-12-10 · `mir.md` § Legalisation; `ir.md` § Undefined behaviour (item 7); `interpreter.md` §
Calls out of the module; `legal/…/expand.sysl`, `table.sysl`; `interp/…/machine.sysl`*

**Decision:** A `div`/`rem` of 65 to 128 bits becomes a call to `__divti3`, `__udivti3`, `__modti3`
or `__umodti3`, declared with each `i128` as two `i64` limbs, least significant first —
`(i64, i64, i64, i64) -> (i64, i64)`, AAPCS64's own passing of `__int128` — and its operands extended
to 128 bits as the operation's signedness says. Before the call the legalised code checks the zero
divisor and the original width's MIN / −1 on the operands as they are: the `trap` mode raises each
with a 64-bit division of the same kind that traps just then, so the trap keeps its kind, operation
and location; the `poison` mode selects poison. The call gets frozen operands and a divisor of one in
place of a bad one, so the routine never sees poison, zero or an overflow. The interpreter hosts the
four routines under both signatures, the C one with `i128`s and the limb one, and treats a zero
divisor or MIN / −1 reaching them as undefined behaviour (item 7, a broken promise), as compiler-rt
leaves it.
**Alternatives:** *The routines trap in the interpreter* — compiler-rt promises no trap (and an
AArch64 `udiv` by zero gives 0 rather than trapping), so a legaliser that let a zero through would
pass the differential test while compiled code returned garbage. *An `i128` signature in the legalised module* —
`i128` is not a type AArch64 holds, so the declaration itself would be illegal. *EMIT's own routine*
— D27 already chose the established names, and Darwin's libraries supply these.
**Why:** the checks are cheap next to the call, and making the host's undefined behaviour exactly
compiler-rt's is what lets the interpreter catch a legaliser that leaves a check out.

## D96. A promoted value's bits above its width are unspecified
*2026-12-10 · `mir.md` § Legalisation; `legal/…/promote.sysl`*

**Decision:** An integer narrower than a register (`i8`, `i13`, `i40`) lives in the narrowest
register that holds it (`w` or `x`), and the bits above its width are unspecified: an operation that
leaves garbage there (`add.wrap`, `shl`, `not`, a `mul`) does not clean it up. An operation that reads
those bits extends its operands first — a comparison, a division, a right shift, a shift's amount,
a count, `min`/`max`, `ext`, a `switch`, an address — as its signedness says. An operation whose
overflow is judged at the narrow width (`add.trap.s` on `i13`) works on operands shifted to the top of
the register, where the register's own overflow is exactly the narrow one, and shifts the result back
down. Those bits are never poison unless the value is.
**Alternatives:** *Keep every promoted value zero- or sign-extended* (an invariant, as LLVM's
`ZExtPromotedInteger`/`SExtPromotedInteger` each enforce per use) — every `add.wrap` pays a mask to
keep it, and most of those masks are dead. *Extend only at the boundary of a basic block* — the walk
would have to know which values cross one; nothing here needs to.
**Why:** the extensions land exactly where a narrow width shows, and AArch64 has the instructions for
them for free (`sxtb`, `uxth`, an extending compare `cmp w0, w1, sxth`, `ubfx`), so selection folds
most of them away.

## D97. An expanded integer is register-width limbs, least significant first
*2026-12-10 · `mir.md` § Legalisation; `legal/…/expand.sysl`*

**Decision:** An integer wider than the widest register is held in ⌈N / 64⌉ limbs of 64 bits, least
significant first, the top limb's bits above the width unspecified as a promoted value's are (D96).
`add`/`sub` are carry and borrow chains of flag operations, `mul` a schoolbook product of 64 × 64 →
128-bit partial products, comparisons run from the top limb down, shifts move whole limbs and then
bits, and every overflow is judged at the original width from the top limbs or from the product's
bits above the width; a trap is raised by the original operation over operands chosen to trap just
then. A call's or a return's value is the limbs in order, as AAPCS64 passes `__int128` in a register
pair.
**Alternatives:** *Halving* (LLVM's `ExpandIntegerResult` splits an `i256` into two `i128`s and
legalises again) — it walks the type down a power of two at a time, so an `i100` is first an `i128`
and then two `i64`s with a ragged top; the limb count is known at once, and one level of rewriting is
easier to check. *Byte limbs on every target* — wastes the register.
**Why:** the shape a limb loop wants is the shape selection wants; the top limb's unspecified bits
follow the promoted rule, so there is one rule, not two.

## D98. Values cross a call or a return with zero above their width, and a receiver assumes nothing
*2026-12-10 · `mir.md` § Legalisation; `legal/…/emit.sysl` (`at_boundary`)*

**Decision:** A promoted value passed to a call, a tail call or an indirect call, or returned, is
zero-extended to its register first; an expanded one has its top limb zero-extended. The receiver —
the callee reading a parameter, the caller reading a result — still treats the bits above the width
as unspecified (D96). The signature's types become registers and limbs. When the IR's `zext`/`sext`
marks on narrow parameters (`ir.md` § Calls) are implemented, a marked parameter is extended as its
mark says and a receiver may rely on it, as Darwin's convention lets a callee rely on its caller's
`sxtb`; until then nothing is marked, and nothing is assumed.
**Alternatives:** *Pass the register as it is* — a C callee compiled by clang relies on Darwin's
caller-side extension, so EMIT code calling it would break. *Sign-extend* — `ext.u` would then cost a
mask at every callee; zero is right for every unsigned type and for `bool`, and C's signed types will
name `sext`. *Assume the extension in the receiver* — sound only once both sides are EMIT's or the
mark says so.
**Why:** a caller that extends and a callee that does not assume is correct against every caller and
callee, EMIT's or clang's; the cost is one extension per narrow argument, which Darwin pays anyway.

## D99. Division above the runtime's width is a shift-and-subtract loop over the limbs
*2026-12-10 · `mir.md` § Legalisation; `legal/…/expand.sysl` (`divide_loop`), `table.sysl`*

**Decision:** A `div`/`rem` wider than the table's runtime limit (128 bits on AArch64) is legalised
in place to a structured `loop` over the limbs: the dividend's magnitude is shifted into a remainder
one bit a turn, the divisor's magnitude subtracted wherever it fits and that choice shifted into the
quotient, once for each bit of the limbs, after which the quotient takes the operands' sign and the
remainder the dividend's. The zero divisor and MIN / −1 are checked first and the operands frozen and
replaced as for the call (D95), so the loop decides only on its counter. No width is refused.
**Alternatives:** *Refuse* — `design.md` makes every width legal and every operation lowered for every
target; a refusal is a hole in that. *A trap for widths with no routine* — D26 forbids legalisation
inventing traps. *Call an `__emitrt_` N-limb routine* (D27's name for it) — it does not exist yet on
any platform, so the program would not link; when `emitrt` ships it, raising the table's limit or
adding a row for it moves wide division to the call without touching the pattern. *Knuth's
algorithm D inline* — far more code for an operation this rare, and each step needs a 128 / 64
division AArch64 does not have.
**Why:** it is correct by construction for every width, self-contained (no runtime, no new host
function, checked by the interpreter like any IR), and the same loop is what a target with no
divide instruction at all (`design.md`'s first-class small targets) needs for every width.

## D100. Legalisation's legal set is a table, its rewrites a keyed pattern table, and the engine is
shared
*2026-12-10 · `design.md` § What EMIT takes from MLIR (item 4); `mir.md` § Legalisation;
`legal/…/table.sysl`, `engine.sysl`, `patterns.sysl`*

**Decision:** A target's legal set is data, a `LegalTable`: its register widths (the widest is the
limb), the widths one access moves, whether `i1` is held as a condition, the widest division an
instruction does and a runtime call covers, and the routines' names. Every hold the pass needs —
legal, condition, promoted to a register, expanded into limbs — is answered by the table and nothing
else. Rewrites are a pattern table from a **key** (here an operation's family and the class of the
type it is judged by) to one pattern; a key with a second pattern is refused by name, so the order
patterns are added in never decides anything; an operation whose key has none is copied with its
operands mapped. The engine (`Patterns[C, K]`, `apply`) knows nothing about legalisation, so
selection and peepholes reuse it with their own keys and contexts. The pass covers integers and
pointers; an operation on floats or vectors, or a value of their type, is refused by the exact
message `the pass legalises integers and pointers; f32 is outside it`.
**Alternatives:** *MLIR's dialect conversion* — patterns with benefits, tried in order, legality by
callback; the result depends on which pattern wins a tie, and "illegal after conversion" is found at
run time. *LLVM's `TargetLowering` action tables* (`setOperationAction(ISD::SDIV, MVT::i128,
LibCall)`) — a table per (operation, type), but the actions are interpreted by a legaliser full of
target hooks, so the description and the code drift apart.
**Why:** one pattern per key makes the rewrite a function, which is what a reviewer can check and a
test can cover key by key; the table keeps every target fact in one place, so a second target is a
second table.

## D101. Bytes and halves only at memory, `i1` as a condition, and a volatile access stays one
*2026-12-10 · `mir.md` § Legalisation; `legal/…/convert.sysl`, `check.sysl` · A64's row since D997,
D1210: a table whose registers include 8 or 16 bits holds `i8` or `i16` values as they are*

**Decision:** After legalisation every value is a register width (`i32`, `i64`), a pointer, or an
`i1` a condition does (comparisons give it; `br.if`, `if`, `select`, logic, `freeze`, block arguments,
calls and `ext` take it). The one other integer is a width one access moves (`i8`, `i16`), and only in
the shapes selection makes `ldrb`/`strb` of: a `load` used only by `ext`, or a `trunc.wrap` used only
as a stored value or a fill's byte. A load or store of any other width becomes the table's accesses,
least significant first, each at its offset's alignment; a store writes zero above the width
(`ir.md` § Memory). A `volatile` access the table cannot move in one access is refused — `ir.md`
makes a volatile access always one access of the stated width — with the message `a volatile i24
takes 2 accesses on aarch64, and a volatile access must be one access`. A length (`alloca`, `copy`,
`fill`) is read unsigned; an expanded one above the limb's range saturates to the limb's maximum, a
count no allocation or access can have, so the operation fails as the original's would.
`legal_errors` checks all of this and is run on every legalised module the tests make.
**Alternatives:** *Promote `i1` like any narrow width* — every condition would round-trip through a
register and a compare. *Split a volatile access* — breaks its one guarantee, silently. *Cut a wide
length to its low limb* — turns 2⁶⁴ + 4 bytes into 4, a defined program out of an undefined one.
**Why:** the legal set says exactly what selection must cover, and `legal_errors` makes that a
checked promise rather than a convention.

## D102. Layouts state every offset, their size and their alignment
*2026-12-10 · `ir.md` § Types; `ir/…/layout.sysl`, `module.sysl`, `print.sysl`, `parse.sysl`, `verify.sysl`*

**Spec change.**
**Decision:** A layout is named and written whole: `layout %pair = struct { i32 @0, f64 @8 } size 16
align 8`, `layout %buf = array 16 x i8 size 16 align 1`. A field is a value type or a layout defined
before it; a union is fields at one offset; a packed struct is one whose offsets are packed, so there
is no `packed` keyword. The verifier checks the alignment is a power of two, the size a multiple of it,
each field (an array's elements) inside the size, and each layout a field names defined before it.
**Alternatives:** *EMIT computes offsets from the target's C rules (ir.md's first draft)* — a second
copy of the front end's rules, one that could disagree with the front end's `sizeof` and
`offsetof`, which are constants the program has already used. *Anonymous layouts written inline* — a
signature, a global and a field all name the same struct, and one name keeps them one layout.
**Why:** the front end decides the layout of its language's aggregates; EMIT needs only to know it.

## D103. Signatures carry how a narrow integer widens, results too, and `sret` as the first parameter
*2026-12-10 · `ir.md` § Calls; `ir/…/module.sysl`, `print.sysl`, `parse.sysl`, `verify.sysl`*

**Spec change.**
**Decision:** Each parameter and result of a signature has an attribute: none, `sext`, `zext` (an
integer only), `byval %L` (a parameter only, passed as a `ptr`) or `sret %L`. `sret` is the first
parameter, a `ptr`, of a signature with no results; the text writes it as the result, `-> sret %L`,
a definition names it `-> sret %L into %dst`, and a call `call @mk(%a) into %dst`. A signature whose
attributes are all none stores none, so it is the signature it was before.
**Alternatives:** *Extension on parameters only (ir.md's first draft)* — Darwin's callee widens a
narrow result and its callers rely on it, so the result needs the same word. *`sret` as a result
value* — there is no value: the caller owns the memory, and the callee writes it through a pointer
that is a parameter at every level below the text.
**Why:** the C convention's rules, stated once in the signature, are what the back end lowers.

## D104. A global of a layout is initialised by pieces; a value's store size is ⌈N/8⌉ bytes
*2026-12-10 · `ir.md` § Types, § Functions, globals and attributes; `ir/…/layout.sysl`, `module.sysl`, `print.sysl`, `parse.sysl`, `verify.sysl`*

**Spec change.**
**Decision:** `global @g : %L = { 0: i32 7, 8: @x, 16: "ab\00" }`: pieces at byte offsets, each a
constant or a run of bytes (printable characters as they are; any other byte, `"` and `\` as `\` and
two hex digits), in increasing order, not overlapping, each inside the layout; every other byte is
zero, and `{}` is all zero. A global of a value type keeps its constant initialiser. The store size
of `iN` is ⌈N/8⌉ bytes. The interpreter does not lay out a global of a layout yet; cmit's tests of
programs using one are ignored until it does.
**Alternatives:** *`array 6 x i8 = "hello\00"` (ir.md's first draft)* — covers strings, not a struct
holding a pointer, a string and a bit-field, which C's static data needs in one object. *A constant
aggregate type* — aggregates are never values (D9); pieces describe memory, as a relocation table
would. *Every byte written out* — a large zeroed array would be its size in text.
**Why:** static data is bytes and relocations, and pieces are exactly that.

## D105. A bit-field is accessed through the bytes holding it, as an integer of its width
*2026-12-10 · `cmit.md` § Types; `cmit/…/lower_expr.sysl`, `lower.sysl`*

**Spec change.**
**Decision:** A bit-field `w` bits wide starting `s` bits into byte `k` is read by loading the
⌈(s + w)/8⌉ bytes from `k` as one integer, `shr.u` by `s`, `trunc.wrap` to `iw`, and extending to its
promoted type; a store loads those bytes, freezes them, clears the field's bits, ors the new ones in
and stores them. The record's layout lists each byte bit-fields hold as an `i8` field.
**Alternatives:** *The storage unit's integer type (cmit.md's first draft)* — a 4-byte load for a
3-bit field reaches bytes of other members, and since poison is per byte (D13), a neighbour never
written would make the field read poison, though C defines it; it could also read past a struct
whose last bit-field ends before the unit does.
**Why:** each access touches exactly the bytes C says the field occupies.

## D106. Where cmit's odd widths come from
*2026-12-10 · `cmit.md` § Arithmetic; `cmit/…/lower_expr.sysl`, `check_expr.sysl`*

**Decision:** Two C constructs give EMIT's odd widths. A bit-field is a value of its own width
(D105), and `++`/`--` on one narrower than `int` is `add.wrap iW`: its promotion cannot overflow and
the conversion back keeps the low bits, so that is C's result. `__builtin_add_overflow`, `sub` and
`mul` (checked as clang checks them, with clang's messages) compute in the narrowest integer holding
every value of their three types — signed if any is signed, one bit wider for an unsigned type beside
a signed one — so `long long` and `unsigned long long` meet in `i65`; `op.flag.s` or `.u`, the result
wrapped to `*r`'s type and stored, and the answer the flag or'd with whether the wrapping changed it.
**Alternatives:** *`_BitInt(N)`* — C23, outside cmit's C99 and C17. *Promoting a bit-field's `++`
to `int`* — exact too, but no odd-width arithmetic would reach the back end from C at all.
**Why:** the thin slice needs `i13` arithmetic and an `i65` carry from real C, and both are the exact
semantics of what the programmer wrote.

## D107. Where each operation's location is
*2026-12-10 · `cmit.md` § Functions, calls, globals, § Arithmetic; `cmit/…/lower.sysl`, `lower_expr.sysl`, `lower_stmt.sysl`*

**Decision:** A binary operator's operations, and the conversions of its operands to its type, are
at the operator: the first place after the left operand's end past white space, comments, closing
parentheses and line splices where the operator is written, and the right operand's start when it is
not there (inside a macro's expansion). A postfix `++`/`--` is at its operator, a prefix one at the
expression's start, every other expression at its start; a parameter's store at its declarator; a
region's closing `yield` and terminator at its statement; the return made at a function's end at its
closing brace. The file and line are the presumed ones (`#line`).
**Alternatives:** *Every operation at its expression's start* — a trap at `a + b` would point at
`a`, and two operators of one expression would share a place.
**Why:** a trap under `-fcheck` reports where clang and UBSan report it.

## D108. The names lowering gives
*2026-12-10 · `cmit.md` § Functions, calls, globals; `cmit/…/lower.sysl`, `lower_stmt.sysl`, `lower_init.sysl`*

**Decision:** A local's slot is its C name, or `x.1`, `x.2` for later locals of that name; a parameter
value is its C name, and an `sret` destination `%sret`; temporaries are unnamed. A block-scope
`static` is the internal global `f.x`; a string literal `str.K`, one per distinct literal. A layout is
`struct.tag`, `union.tag` or `struct.anon`, then `.1` for a later one of that name; an array layout
`aN.` followed by its element's name (`a4.i32`, `a2.a3.i8`, `a2.struct.s`). Regions are `'for`,
`'while`, `'do`, `'body` and `'switch`, and a label's block is the label.
**Alternatives:** *Numbered names only* — the printed IR could not be read against its C.
**Why:** the IR reads as the C it came from, and no C name can clash with one containing a dot.

## D109. Control flow lowering's rules beyond cmit.md's table
*2026-12-10 · `cmit.md` § Control flow; `cmit/…/lower_stmt.sysl`*

**Spec change.**
**Decision:** In a function holding a `goto`, the statements are plain blocks and the expressions
keep their `if` regions (`?:`, `&&`, `||`, `-fcheck`'s traps), since no jump enters or leaves an
expression. A structured function refuses a `case` label inside a statement nested in its `switch`
as not yet lowered; a function of plain blocks takes it. Statements after a terminator are not
lowered unless a label inside them can be reached; their declarations still make their slots. A
function reaching its end returns nothing (`void`, `sret`), 0 (`main`) or poison.
**Alternatives:** *No regions at all in a `goto` function (cmit.md's first draft)* — an expression's
`if` region is a tree no jump can cross, and flattening it would only lengthen the IR.
*Lowering Duff's device by making the function plain blocks* — possible, and the obvious next step;
refused for now so the switch lowering stays one shape.
**Why:** each rule is the smallest that keeps every jump legal in the IR.

## D110. Structs as values: copies the caller owns
*2026-12-10 · `cmit.md` § Functions, calls, globals; `cmit/…/lower_expr.sysl`, `lower_stmt.sysl`*

**Decision:** A struct expression's value is the address of its bytes. A `byval` argument is the
address of a slot the caller copied it into; an `sret` call gets a fresh slot, which is its value; a
`return` copies into the destination with `copy.overlap`; struct assignment is `copy.overlap`; a
struct initialized from an expression is a `copy`; `?:` of structs yields one of two addresses.
**Alternatives:** *Passing the original's address as `byval`* — the callee may write its parameter,
and C gives it a copy. *`copy` for assignment* — `*p = *q` with `p == q` is defined C, and `copy`
requires disjoint ranges.
**Why:** every copy C's semantics make is explicit and checked by the interpreter.

## D111. `-fcheck`'s checks, and division under `-fwrapv`
*2026-12-10 · `cmit.md` § Arithmetic; `cmit/…/lower_expr.sysl`*

**Decision:** A shift checks `cmp.uge` of its promoted amount against the width, so a negative one
traps too, then narrows a wider amount with `trunc.wrap` (the check made it exact); a signed `<<`
traps when its result is negative or `shr.s` of it is not the operand. A constant amount inside the
width and a constant index inside its array's bound need no check. An array index is converted to
`ptrdiff_t` and compared unsigned. `-fwrapv` wraps signed `+ - *` and negation only: `/` and `%` stay
poison for `INT_MIN / -1`, as clang's `-fwrapv` leaves them undefined.
**Alternatives:** *Checking every constant* — a trap that can never fire is noise in every module.
**Why:** the checks are UBSan's, made where the operator is.

## D112. What lowering refuses as not yet lowered
*2026-12-10 · `cmit.md` § Not lowered yet; `cmit/…/lower*.sysl`*

**Decision:** `cmit cannot lower <what> yet`, at the construct, once per place: floating point;
variable-length arrays and `sizeof` of one; variadic definitions and `va_*`; old-style definitions;
compound literals; wide string literals; a struct passed to a variadic function; a designator naming
a member of an anonymous struct or union; an integer converted to a pointer in a static initializer;
a `case` label inside a nested statement of a structured function. A unit with any error gets no
functions. Calls through unprototyped declarations are lowered (cmit.md), through a signature built
from the promoted arguments and the function's address.
**Alternatives:** *Lowering a placeholder silently* — a module that verifies but means something else.
**Why:** the thin slice needs none of them, and each refusal is a test that turns into a feature.

## D113. How the interpreter lays out a global of a layout
*2026-12-10 · `interpreter.md` § Memory; `interp/…/machine.sysl`*

**Decision:** a global of a layout is one allocation of its layout's size at the stricter of the
layout's and the global's own alignment. Its bytes start as zero, not poison; each piece is then
written (byte strings as they are, constants little-endian over ⌈N/8⌉ bytes, floats as bit patterns,
pointers as fragments with their target's provenance, poison as poison bytes). An `extern` layout
global has no bytes. A piece of a type not interpreted yet is a run error naming the global.
**Alternatives:** *Poison for uncovered bytes* — contradicts `ir.md`, which says every byte no piece
names is zero, and C's rule for a static object. *Only the global's own alignment* — a global declared
with less alignment than its layout would make a layout's own access misaligned.
**Why:** the interpreter must agree with the zeros compiled code finds in `.data`/`.bss`; the
stricter alignment keeps every access the layout allows well aligned.

## D118. The A64 level: its operations, classes, flags and verifier
*2026-12-10 · `mir.md` § The MIR data model, § The verifier, for MIR; `a64/…/ops.sysl`, `regs.sysl`,
`level.sysl`*

**Decision:** AArch64's MIR is `Func[A64]`. An operation (`MOp`) is a mnemonic with everything that is
not a register in it — a width (`.w`/`.x`), an immediate, a condition, an addressing mode, a frame object
(`$slot`, `$in`, `$out`), a symbol, a callee — so the operand pool holds only virtual registers.
Values are typed by register class: `gpr32` and `gpr64`, two views of one general register, and `fpr`,
declared and defined by nothing yet. The descriptor's level part (`ARule`) says the class of the result,
the class of every operand (or "the operation's own", checked by hand for `copy`, `arg`, `ret`, calls,
stores and a narrow `sbfx`), and whether the operation sets, reads or clobbers the flags. The flags are
not a value: a reader must find a setter before it in its own block with no call between, and the
verifier checks exactly that. It also checks every immediate against its encoding (move shifts, the
12-bit arithmetic immediate, logical immediates, shift amounts, bit fields, scaled and unscaled
offsets, index scales), `arg` only at the top of the entry, the registers a return and a call name,
and a call's stack bytes a multiple of 16. A `gpr32` read as a `gpr64` is refused except by an
extraction that reads only the low 32 bits (`uxtw`, `sxtb.x`…), since the upper half of a `w` view is
not known to be zero once a `copy` makes one.
**Alternatives:** *Flags as an SSA value of a `flags` class* — explicit, but every rematerialisation and
the allocator would then have to treat a class of one register that cannot be spilled; the same-block
rule gives the same guarantee for what selection makes. *One class for both views* — the allocator would
then not know a `w` write's upper half is zero, nor the printer which name to write.
**Why:** everything a later pass must not break is a property the verifier reads from the descriptor
and the operation, so the level stays one table.
**Superseded in part (2026-12-17, D992, D1180–D1185):** the flags are no longer outside the values.
They are implicit state operands, SSA values of one-register classes, and the verifier checks their
liveness, not the same-block rule. The rejected alternative above turned out to be the general case:
the class of one register needs only rematerialisation or the save roles, never a spill.

## D119. The MIR text form, as built
*2026-12-10 · `mir.md` § Text form (supersedes part of D38); `a64/…/print.sysl`*

**Spec change.**
**Decision:** Three departures from D38's sketch. (1) An incoming argument is an instruction, `%a:gpr64 =
arg x0`, at the top of the entry, rather than the function header `func @f(x0: %a:gpr64)`; a stack
argument is a load from `$in`. (2) A call prints where each operand goes and where each result comes
from, `%r:gpr64 = bl @g(x0: %a, w1: %b) -> x0`, and a return likewise, `ret x0: %r`, rather than `sig
%s`. (3) A load's mnemonic names what it moves (`ldrb`, `ldrh`, `ldr.w`, `ldr.x`; the sign-extending
ones with the width they extend to, `ldrsb.x`), since a zero-extending load may define either view.
The parser is deferred: no pass reads saved MIR yet; it comes with the first that does (the
allocator's tests), and the text is already unambiguous for it.
**Alternatives:** *The header form* — a stack argument has no register to name, and the entry would need
the boundary to be recomputed by every reader. *`sig %s`* — names the signature, not the values: a
`byval` struct split into two registers, a variadic call, or an `sret` in registers has operands the
signature does not list.
**Why:** the text says what the instruction does with its operands, which is what a test of selection
has to see.

## D120. Selection: one rule per key on the shared engine, folding at the user
*2026-12-10 · `mir.md` § Selection (supersedes the covering part of D28); `a64/…/select.sysl`,
`rules.sysl`*

**Spec change.**
**Decision:** Selection walks each function in reverse postorder and gives each operation to the one
rule its key names (family and the class of the type it is judged by), on legalisation's engine
(D100). A pure operation with one result used once in its own block waits for its user; the user's
rule either folds it — a comparison into `b.cond`/`csel`, an `addr` or a `ptr.add` of a constant or of
a scaled index into an address, a constant into an immediate, an identity (`add 0`, `and -1`, `mul 1`)
into its operand — or asks for its value, and then it is selected just before the user. Rules are sysl
functions; their keys are data. BURS covering by dynamic programming and proved rules stay the
target, revisited when two rules compete for one tree (a second target, or `madd`/shifted-operand
forms); until then every fold here strictly removes instructions, so the greedy cover is the cheapest.
The rule count is 52, none proved yet; they are checked differentially instead (D128).
**Alternatives:** *BURS now* — a matcher and a cost model with nothing yet to choose between.
*LLVM's SelectionDAG* — a second graph per block, built and thrown away.
**Why:** one function per key is what a reviewer can read and a test can cover; deferring at the user
gives tree-shaped folding without building trees.

## D121. Flattening is an IR pass before selection; selection keeps locations, not IDs
*2026-12-10 · `mir.md` § Overview, § Selection; `legal/…/flatten.sysl`*

**Spec change.**
**Decision:** `flatten` (IR to IR, in `legal/`) turns `if`, `loop` and `block` into plain blocks of the
body: a continuation block whose parameters are the operation's results, `yield` and `break` as
branches to it, `continue` to the loop's head; unreachable blocks are dropped. Selection takes flat IR
and refuses an operation with regions. Selection makes a new `Func[A64]`, so block, operation and value
IDs are new; the location table is copied, so every `LocId` names the same place, and every
instruction carries its IR operation's location. `mir.md`'s "block identities … carry through" is
replaced by this.
**Alternatives:** *Flatten inside selection* — then nothing checks the flattening; as IR, the
interpreter runs it. *Keep IDs* — one IR operation becomes several instructions and a trap check splits
its block, so IDs cannot survive; locations are what a debugger needs.
**Why:** each pass small, and each checked by running it.

## D122. What selection emits for poison
*2026-12-10 · `mir.md` § Selection; `a64/…/select.sysl`*

**Decision:** A poison constant is made as zero; `freeze` is its operand's register, so every use sees
one value; an operation in a `poison` mode is the instruction of its `wrap` mode (every one is total on
AArch64: `sdiv` by zero gives 0, MIN / −1 wraps, a shift amount is taken modulo the width), so nothing
the IR lets run past poison traps. Tested with a poison division by zero whose result is unused and one
frozen and returned.
**Alternatives:** *An undefined register* (`implicit_def`) — one instruction cheaper, but an `i1` must be
exactly 0 or 1 for `cbnz` and `eor 1` to mean what the IR says.
**Why:** zero is one instruction and sound for every use.

## D123. Checked operations: the sequences and the trap blocks
*2026-12-10 · `aarch64.md` § Selection; `a64/…/rules.sysl`*

**Decision:** Overflow: `adds`/`subs` with `vs` (signed), the carry (`hs`) or the borrow (`lo`)
(unsigned); 64-bit `mul` with `smulh` against the low half's sign (`cmp hi, lo, asr 63`) or `umulh`
against zero; 32-bit `mul` with `smull`/`umull` against the product's own `sxtw` or high half (`tst`);
`neg` as `negs`; `abs` as `negs` + `csel mi`, overflowing on `vs`. A `su` mode catches both conditions
with `cset` and `orr`, and branches with `cbnz`. Division: `cbz` on the divisor, then for a signed one
`cmn b, 1` and `negs a` (which overflows exactly at the minimum) caught and `and`ed; a constant divisor
skips the checks it cannot fail. Each check branches to a trap block at the end of the function,
holding `brk k`, one per kind and source place: `k` is 0 for `unreachable`, 1 `trap`, 2 overflow, 3
division by zero, 4 division overflow.
**Alternatives:** *`ccmp` chains* for the two-condition checks — fewer instructions, and kept for the
peephole pass, which sees real registers.
**Why:** each sequence is the one clang emits for the same builtin, and each is checked against the
interpreter on every pair of edge values at both widths.

## D124. Calls, entries and returns from one boundary
*2026-12-10 · `aarch64.md` § The calling convention; `a64/…/abi.sysl`, `calls.sysl`*

**Decision:** `classify` computes a signature's boundary once (Darwin's rules, D40). A call is one
`bl`/`blr` whose operands are the values in their registers and whose results come back in theirs;
stack arguments are stores into `$out` before it; it clobbers what the convention lets a callee
clobber, the flags included. A `byval` struct of 16 bytes or fewer is loaded an eightbyte to a
register (an odd tail by exact loads, never past its end), and stored back into a slot of the callee's;
a larger one is copied by the caller into a slot of its own and passed by address. An `sret` struct of
16 bytes or fewer is built in a slot of the callee's and returned in `x0`/`x1`, which the caller stores
through its destination; a larger one goes through `x8`. Every variadic argument goes on the stack in
an 8-byte slot. A narrow argument's stack size is its C width (`sext from i8` is one byte). A `cc c`
signature with an integer wider than 64 bits is refused before legalisation, since Darwin passes a
128-bit integer in an even register pair, which its separate limbs no longer say. A variadic
definition is refused until `va.start` is selected.
**Alternatives:** *Placement in the call's descriptor only* — the stack stores would then be invisible
to every pass before the frame.
**Why:** entry, call and return read one description, so they cannot disagree; and every store is an
instruction a later pass can see.

## D125. Signatures keep their attributes through legalisation
*2026-12-10 · `ir.md` § Calls, `mir.md` § Legalisation (completes D98); `ir/…/layout.sysl`,
`legal/…/legalise.sysl`, `emit.sysl`*

**Spec change.**
**Decision:** Legalisation used to drop a signature's attributes. Now `byval` and `sret` stay on their
pointers, each limb of an expanded value has none, and a promoted `i8 sext` becomes `i32 sext from
i8` — a new attribute (`PaSextFrom`, `PaZextFrom`, printed `sext from iN`) on a register-width
integer that carries a narrower C one. A value marked `sext` crosses a call or a return sign-extended
from its width, as Darwin's caller (or, for a result, callee) does; `zext` and unmarked values still
cross zero-extended (D98). The verifier refuses a `from` width that is not below the type's.
**Alternatives:** *Keep `i8 sext` on the original type* — then the legal signature would not match the
values passed. *Recompute from the original signature in the target* — an indirect call's signature
is replaced by legalisation, so the original is gone.
**Why:** the target needs the C width for stack placement, and the sign for the extension Darwin
requires; legalisation is the last pass that knows both.

## D126. `copy` and `fill`: inline up to 64 bytes
*2026-12-10 · `aarch64.md` § Runtime; `a64/…/calls.sysl`*

**Decision:** A constant length up to 64 bytes is inline: loads of 8, 4, 2 and 1 bytes, every load
before any store (so `copy.overlap` is right too), then the stores; `fill` spreads its byte by a
multiply by 0x0101010101010101 (or makes the spread constant) and stores the pieces. Longer or unknown
lengths call `memcpy`, `memmove` or `memset`.
**Alternatives:** *`ldp`/`stp` pairs* — the peephole's job (D35). *A larger threshold* — eight
registers live at once is what the allocator can always give.
**Why:** a struct copy (the common case) is a handful of instructions, and the calls are the
platform's own.

## D127. A `byval` parameter is the callee's own copy, in the interpreter too
*2026-12-10 · `ir.md` § Calls; `interp/…/machine.sysl`*

**Decision:** `ir.md` says EMIT copies a `byval` struct for the callee; the interpreter passed the
caller's address, so a callee's write reached the caller. It now copies the bytes (with their poison
and provenance) into an allocation of the callee's frame, which dies with it. cmit already passes a
fresh copy (D110), so no C program changes meaning.
**Alternatives:** *Make the IR's `byval` a borrowed pointer* — compiled code copies (registers, or a
caller's slot), so the interpreter would disagree with every target.
**Why:** the interpreter is the oracle compiled code is checked against; it must mean what the spec
says.

## D128. An interpreter of selected MIR checks selection
*2026-12-10 · `mir.md` § Selection; `a64/…/run.sysl`*

**Decision:** Until there is an allocator and an encoder, selected MIR runs in an interpreter over its
virtual registers: 64-bit registers with `w` writes clearing the upper half, the NZCV flags, flat
little-endian memory with globals and a frame of slots and argument areas per call, the convention's
registers at calls and returns, `memcpy`/`memmove`/`memset` as host routines, `brk` as a trap with its
place. Every selection test runs its function both ways on edge values and requires the same results
(low bits), the same trap kind, function and place, or undefined behaviour in the IR.
**Alternatives:** *Exact text only* — catches a changed sequence, not a wrong one. *Run on the machine*
— needs the allocator, frame, encoder and object writer first.
**Why:** it is the cheapest oracle that sees semantics, and it carries over: the allocated stage runs in
it unchanged once physical registers replace the virtual ones.

## D114. `u`, `U` and `u8` lower as constant arrays of their element size; `L` stays refused
*2026-12-10 · `c17.md` § 3.5; `cmit/…/lower_init.sysl`*

**Decision:** a `u8"…"` string is a constant internal global of `array N x i8`, a `u"…"` one of
`array N x i16` aligned 2 and a `U"…"` one of `array N x i32` aligned 4, each with its terminating zero
element; the element type is the target's `char16_t`/`char32_t`. Two literals are one global when
their element size and bytes are the same. `L"…"` is still refused ("a wide string literal"): its
units are 16-bit while Darwin's `wchar_t` is 32 bits wide, so the two disagree until `wchar_t`'s own
encoding is decided.
**Alternatives:** *Refuse all new kinds* — the layout and pieces machinery already carries them, so a
refusal would be a feature left out for nothing. *Make `L` follow the target's `wchar_t`* — a change to
the wide-string token's encoding, outside this part.
**Why:** the lowering costs a few lines and every new kind is checked in the interpreter.

## D115. Annex D by edition, and a UCN in a literal may name printable ASCII
*2026-12-10 · `c17.md` row 13; `cmit/…/annex_d.sysl`, `literals.sysl`*

**Decision:** an identifier's characters follow the edition: C99 its own Annex D table (digits may not
begin one), C11 and C17 their D.1 ranges, the planes 1 to 14 each but their last two code points, and
D.2's combining ranges (U+0300–036F, U+1DC0–1DFF, U+20D0–20FF, U+FE20–FE2F) as characters that may not
begin one. The lexer reads the edition. cmit does not take the characters clang treats as white space
inside an identifier (U+1680, U+180E, U+2000–200A, U+2028–2029, U+202F, U+205F, U+3000): they are
refused as not allowed. In a character constant or string literal a universal character name may name
printable ASCII (`A`), as clang accepts it; control characters, surrogates and values past
U+10FFFF stay refused. In an identifier a UCN below U+00A0 is still refused.
**Alternatives:** *Treat those characters as white space* — an extension no program needs and which
makes `int  ;` mean nothing. *Keep refusing ASCII UCNs in literals* — clang's behaviour and C's
use of `A` in a string make it the one more programs hit.
**Why:** C11 changed the table, so a lexer with one table is wrong for one edition; the refusals stay
exact.

## D116. `__STDC_UTF_16__` and `__STDC_UTF_32__` are predefined and protected in every edition
*2026-12-10 · `c17.md` row 12; `cmit/…/target.sysl`, `pp.sysl`*

**Decision:** both are 1 in every edition, as clang defines them even under `-std=c99`; a program may
neither define nor undefine them in any edition (they join `__STDC__` and `__STDC_VERSION__`, not the
C11 conditional-feature macros that C99 programs may define). `__CHAR16_TYPE__` and `__CHAR32_TYPE__` name
the target's types.
**Alternatives:** *Define them from C11 on only* — clang's output differs under `-std=c99`.
**Why:** a predefined macro that a program can redefine breaks the guarantee they state.

## D117. Different prefixes in a concatenation are refused at the second prefix, each piece read as the joined one
*2026-12-10 · `c17.md` row 10; `cmit/…/ctoken.sysl`*

**Decision:** adjacent strings join under the first prefix any has (`u8` and no prefix join as plain);
a literal with another prefix is refused with clang's "unsupported non-standard concatenation of
string literals", at that literal, and the rest is read under the first. An unprefixed literal joined to
a `u` or `U` one is read with that prefix, so its `\x` escapes are checked against the element's range.
**Alternatives:** *Accept `L` with `u8`* as C11's implementation-defined case — clang refuses.
**Why:** the oracle's behaviour is the one a user compares against.

## D129. Many backends: one member per target, a `Target` trait, one dynamic seam
*2026-12-11 · `design.md` § Targets; `mir.md` § Overview*

**Decision:** (1) **One workspace member per target**: `a64/` now, `bitty8/`, `rv32/` and `x64/` later.
The shared members (`ir`, `interp`, `legal`, and the future shared back-end member) never import a
target. Adding a backend adds a member and edits no shared code. (2) **A `Target` trait**, in a shared
member, with an associated `Level` (D4, D25, D75, D76). It supplies the target's `LegalTable`
(D99/D100), whether it wants flattening, selection, the register file (classes, allocatable,
callee-saved and reserved registers), the ABI boundary classifier (EMIT owns the ABI), the frame
lowering hooks, encoding and the object format. Register allocation (D31), frame layout, branch
relaxation, the object writers (Mach-O, ELF) and the pass manager are written once, generic over
`T: Target`, and monomorphised per target: no virtual calls in hot loops. (3) **One dynamic boundary**:
a `Backend` interface, `compile(module, options) -> object`, the only place a target is chosen at run
time. The driver (the `emit` CLI) holds an explicit list of backends; there is no global registry
filled by static initialisers, and a tool links only the target members it names. (4) **Target
identity is structured data**: arch, os, abi and a typed feature set, not a triple string parsed in
many places and not feature strings like "+neon,-fp-armv8". (5) **cmit derives its C type sizes and
alignments from the backend target's data layout** instead of restating them; cmit's own `Target`
values stay until that change is built. (6) **One shared conformance suite**: the same IR programs run
on the IR interpreter and through each target's selected-MIR interpreter (D128), and natively or on an
emulator where available, against every target rather than each target keeping its own tests.
**Alternatives:** *One member holding every target* — each backend edits shared code and every tool
links every target. *Virtual `TargetInstrInfo`/`TargetRegisterInfo` objects* (LLVM) — dispatch in
every hot loop of allocation and encoding. *A global registry filled by static initialisers*
(`InitializeAllTargets`, TargetRegistry) — link-order and initialisation hazards, and every tool pays
for every target. *Triple strings and feature strings* — parsed in many places, spelling errors found
at run time. *cmit keeping its own size tables* — clang and LLVM keep two copies of the datalayout, a
known source of mismatches. *Per-target test suites* — the same program is checked differently on
each target.
**Why:** a static contract makes the target a type, so shared passes are specialised with no dispatch
and the compiler refuses a missing hook; one dynamic seam keeps run-time selection where a user
needs it and nowhere else. Structured identity and one datalayout leave a single place for each fact.
**Revisit when:** a second target is built and the `Target` trait shows a hook that most targets
leave empty, or when a tool must load targets as plugins.

## D130. The shared back-end member is `backend`; its `Target` trait is the part allocation reads
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation; `backends.md` § Roles and the closed set of hooks*

**Decision:** The shared member D129 names is `backend/` (module `sh.sysl.emit.backend`). It depends on
`ir` only and imports no target. Its `Target` trait holds only what the allocator and the checker of
allocated code read: the associated `Level`; the banks and each value's bank; the allocatable,
callee-saved, reserved and call-clobbered registers per bank; which operations are calls; the fixed
registers of an operation's operands and results; the one tied operand; and the roles copy, spill,
reload and jump (D158) as functions from types to an operation. A64 implements it (`A64T`) in `a64/`.
Registers are numbers within a bank; a value occupies one. This is the minimal form of what the target
description (D150) will derive, so the description replaces the implementation and not the callers.
**Alternatives:** *Put the allocator in each target* — the duplication D129 was written to prevent.
*Wait for the description* — the allocator would then be written against a design not yet built, and
the trait's gaps (the fixed registers, the tied operand) would be found late. *Virtual register-info
objects* — dispatch in the allocator's inner loops (D129).
**Why:** the allocator is written once, monomorphised per target, and tested through A64 and through a
second small implementation of the same trait with four caller-saved registers and one callee-saved
(`A64Tiny`, tests only), which makes pressure of exactly k, k+1 and well over k small enough to write.
**Revisit when:** the description (D150) is built; or a target has values of several register units
(Bitty8's pairs, D162), which the one-register-per-value rule here does not count.

## D131. Spilling is MIN with per-use reloads, stores at definition, and no SSA repair
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** The spiller walks each block forward with the set W of values in registers and evicts, where
a part of the file is full, the value whose next use is farthest (Braun and Hack's MIN; distances are
global and a loop exit adds a weight of 1000 per level). A value that leaves W is stored **once, right after
its definition** (a block parameter's at the top of its block), and every later use reads a **fresh
reload made just before it**, which dies at that operation. A reload is not kept in W. So a value is never
defined twice and no SSA reconstruction (block parameters added to existing blocks) is needed. W on
entry to a block holds the parameters and the live-in values every already-walked predecessor ended
with, nearest use first; a back edge that ends without a value its header assumed bans the value from
the header's W, and the function is walked again until nothing is banned. A block with more parameters
than registers is refused (`^h has more parameters than its registers hold`).
**Alternatives:** *Braun–Hack's coupling code with SSA reconstruction* — reloads on edges define a
value a second time, which needs phis in blocks that already have parameters; the skeleton keeps a
block's parameters contiguous, so that is an edit to `ir` for a gain the loop benchmark cannot yet
show. *Spill everywhere (one decision per value)* — simplest, but a value spilled for the whole
function even where registers are free. *Linear scan* (D31).
**Why:** per-point decisions as MIN makes them, with the repair left out: the cost is a reload per use
instead of one for a run of uses, and a store at the definition even on paths that never evict.
**Revisit when:** the benchmark corpus shows reloads of one value in consecutive operations, or stores
on paths that never spill, that keeping a reload in W or sinking the store would remove.

## D132. A function with calls splits each bank into the registers a call keeps and the ones it destroys
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** In a function with a call, a value live across a call (in the function as selected) is
allocated from the registers the call does not destroy, every other value from the rest; each part is
counted and spilled for separately, so the greedy walk over the dominator tree cannot meet a value
whose only free registers are the wrong ones (list colouring is not chordal-safe). A value keeps its
part even where its pieces after spilling no longer cross a call. A function with no call uses the whole
file for every value.
**Alternatives:** *One pool, greedy, preferring caller-saved for short values* — fails when callee-saved
registers fill with short values and a long one finds none (the case was constructed, not observed).
*Spill everything live across a call* — what the first Cranelift register allocator did; slow code.
*Live-range splitting around calls* (D32) — the right answer and not built.
**Why:** correct by construction, and what a call costs is visible in the code: a value kept across a
call is in `x19`–`x28` or in memory.
**Revisit when:** D32's trigger fires: with splitting, a value could use caller-saved registers
between calls and the partition could go.

## D133. Fixed registers: parallel copies at the operation, an isolating copy after a fixed result
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** An operand a register is fixed for (a call's argument, a return's value) is moved at the
operation by one **parallel copy** into new values that live in the fixed registers and die at the
operation; a source already in its fixed register is left. A result born in a fixed register that is live
across a later call gets a copy after the operation, in a callee-saved register, and every other use
reads the copy (done before spilling, so the spiller sees the final values). A tied operand
(`movk`'s) that is still live after the operation is copied first, into the result's register. A fixed
register the target does not allocate is refused (`` `bl` wants operand 4 in x4, which is not
allocatable ``).
**Alternatives:** *Constrain each operand in the assignment walk, evicting what holds a register* —
needs undoing assignments, which the dominator walk avoids. *Copies for every fixed operand, left to
coalescing* (D31 as written) — correct but the arguments of one call are one parallel copy, which
must be sequenced as a whole to be correct.
**Why:** the copies are emitted once, where the registers are known, and are minimal by construction.
**Revisit when:** a target has fixed operands in an operation that reads them over several cycles
(early-clobber results), which this trait does not describe.

## D134. Assignment prefers the hinted register; coalescing deletes copies that ended in one register
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** Each definition takes the register of the value it is paired with (a copy's other side,
a branch argument and its parameter) if that is free and in its part, else the first free one in the
target's order. After assignment and edge lowering every copy whose source and result share a register
and a type is deleted and its result read as the source. There is no recolouring pass.
**Alternatives:** *Recolouring within the k-colourable space* (D31's third step) — improves results; not
built. *Biased colouring by affinity weights* — needs profile data.
**Why:** hints remove the copies that cost nothing to remove, in the same walk.
**Revisit when:** copies remain in loops the benchmark corpus shows a recolouring would remove.

## D135. Leaving SSA keeps the block parameters: a branch's arguments are the copies' results, in the parameters' registers
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** After allocation a function is still SSA: each branch argument that is not already in its
parameter's register is the result of a copy, placed before the branch, in a new block on the edge
when the branch has other targets (a critical edge), with its register that of the parameter. The
**handoff of an argument to its parameter moves nothing**: the checker requires the same register,
and the interpreter of allocated code does not move arguments. Cycles of copies are broken through a free
register, and when none is free through a spill slot.
**Alternatives:** *Remove parameters and arguments and write the moves as plain copies* — the same code,
but a value then has several definitions and the skeleton's verifier no longer applies to the allocated
stage. *Split every critical edge first* — more blocks than the edges that need a copy.
**Why:** the one verifier and one printer work at every stage, and an allocation that forgot a move is
caught by the interpreter, not hidden by it.
**Revisit when:** the frame pass or the encoder prefers explicit moves to arguments.

## D136. A parallel copy is sequenced by readiness, then through a scratch register, then through a slot
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** A move is emitted when no pending move still reads its destination. When every pending
destination is read (cycles), a register of the bank that nothing live, no source and no destination
occupies breaks the first cycle by a copy; with none free, the value the first cycle's move overwrites is
stored to a **fresh spill slot** (`swapN`) and its move later reloads it. Integer swaps by `eor` are not
used.
**Alternatives:** *Three `eor`s for a swap of two* (`mir.md` as written) — no extra register, but a
dependency chain and only integers; the slot path already covers the case it was for. *A reserved scratch
register* — a register lost everywhere to a rare case.
**Why:** a scratch is almost always free, and the slot path is correct with every register live.
**Revisit when:** the slot path appears in the benchmark corpus.

## D137. Spill slots are frame objects, one per spilled value, never shared; offsets are the frame pass's
*2026-12-11 · `mir.md` § The frame*

**Decision:** Every value that leaves W gets a slot of its type's size (`spillN`, N its value number),
every cycle through memory its own (`swapN`), added to the function's slots and addressed `$slot + 0`,
so the frame pass lays them out like any slot. They are not shared between values whose lives do not
overlap.
**Alternatives:** *Colour the slots* — the frame pass can do it from the same liveness; it is its job.
**Why:** the allocator makes no frame decision.
**Revisit when:** the frame pass is built (it may colour slots).

## D138. The allocated stage is the selected function and a table of registers; its interpreter is physical
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation; `interpreter.md`*

**Decision:** The allocator rewrites the selected `Func[A64]` in place and answers `Assignment` (a
register per value; the numbers of spill and swap slots). `AllocModule` pairs the module with the tables;
the text writes each value as its register (`%x19:gpr64`). The checker (`backend/check.sysl`, with the
level's own rules first) refuses: a defined value with no register, in a register the target does not
allocate, two live values in one register of a bank, a fixed operand or result in another register, a
value live across a call in a register it destroys, a tied operand in another register than the result,
and a branch argument in another register than its parameter. The interpreter of allocated code keeps
the 256 registers in one file per call, starting as garbage; a call overwrites `x0`–`x17`; a callee's
file is its own, which models its saving the callee-saved registers; branches move nothing.
**Alternatives:** *A second level `A64R` with a physical type* — duplicates the level's rules.
**Why:** one level, one printer, one verifier, and every missed move or clobber is a wrong answer in a
differential test.
**Revisit when:** the frame pass needs the stage to carry more than registers.

## D139. `arg` may be followed by a copy or a spill store, and still precede only `arg`s
*2026-12-11 · `mir.md` § The verifier, for MIR*

**Decision:** The rule that `arg` is only at the top of the entry now accepts a `copy` or a `str`
between the `arg`s (`follows an operation that is not an `arg`, a `copy` or a `str``), since the copy
that moves an argument into a callee-saved register, and the store that spills it, sit beside its `arg`.
**Alternatives:** *Move those after the last `arg`* — a generic pass would need to know which
operations are entry pseudo-ops; *a stage-dependent rule* — the level's check has no stage.
**Why:** the weaker rule still refuses an arithmetic operation among the `arg`s.
**Revisit when:** the checker is given the stage.

## D140. What allocation does not do yet
*2026-12-11 · `mir.md` § SSA in MIR, and register allocation*

**Decision:** Refused or deferred, each with its trigger: rematerialisation of constants and frame
addresses (reloads are loads); values of several register units and floating-point classes (the
`fpr` class has no bank, and a value of it is refused: `value 0 is of a class no register bank holds`);
live-range splitting beyond what spilling gives (D32); recolouring (D134); sharing a reload between
uses; a function with regions (flattening is a precondition: `register allocation takes a flat
function`); the frame, prologue and epilogue.
**Alternatives:** *Build them now* — the slice and the differential tests do not need them.
**Why:** the allocator is correct without them and each is an optimisation or a later pass.
**Revisit when:** the benchmark corpus names the first one that matters.

## D150. One target description in sysl data, read by shared code written once
*2026-12-11 · `backends.md` § The target description, § What is derived*

**Decision:** Each target is one `TargetDesc` value, built from module-level `val`s and helper
functions in its own member. Each instruction's operands, constraints, encoding, syntax and semantics
are stated there and nowhere else. The encoder, the decoder and disassembler, the printer, the
assembly parser, the MIR verifier, the MIR interpreter step and a simulator of encoded bytes are
shared code written once, which reads the description. Derived tables such as the decode tree fold at
sysl compile time. There is no separate generator.
**Alternatives:** *A TableGen-like DSL plus hand-written code* (LLVM): the facts are split across two
languages and drift. *Hand-written facets per target* (A64 today): `madd` is stated five times.
*A generator that emits sysl from the data*: a build step and generated code to review. It stays the
fallback if interpreting the description proves slow.
**Why:** a fact stated once can't disagree with itself. Encoding as OR-ed fields is as fast read from
data as generated, and sysl's compile-time folding gives TableGen's precomputation without a second
tool.
**Revisit when:** measurement shows the folded description slows the build, or the encoder shows up
in a profile.

## D151. An instruction form is an enum variant with finite parameters; immediates are operands
*2026-12-11 · `backends.md` § Instructions*

**Decision:** A form is a variant of the target's op enum, and its parameters are finite enums only
(size, kind, condition). Immediates, shift amounts and labels are operands. `describe(op) -> Desc` is
an exhaustive `match`, so a form with no description does not compile, and the forms can be
enumerated for every check.
**Alternatives:** *A table indexed by integer IDs* (LLVM opcodes): loses exhaustiveness and type
safety in hand-written code. *Immediates as parameters* (A64's `MMovz(sz, imm, shift)` today): the
form set is unbounded, so overlap and round-trip checks can't visit it.
**Why:** the sysl compiler then checks totality for free, and the description checks can visit every
form.
**Revisit when:** sysl's lack of a derived variant list forces a hand-kept list. That is a Rule 9
report before it is built.

## D152. Instruction semantics as data, in the IR's own operations plus a few machine primitives
*2026-12-11 · `backends.md` § The semantic vocabulary*

**Decision:** Each form carries a list of effects. The expressions are the IR's own bit-vector
operations, under `ir.md`'s definitions. The machine primitives are register read and write (each
register class states what a write does to the rest of the register), named flags, memory load and
store, branches, `trap`, `call`/`ret` (handed to the shared machine model), `unspec`, and `let`. The
semantics is total: no poison and no undefined behaviour. What the architecture leaves unspecified is
`unspec`, read as any value.
**Alternatives:** *No semantics* (LLVM's MC layer): no derived interpreter and nothing to check
selection against. *Full Sail or ASL*: complete, but large, slow to check, and in a vocabulary
foreign to the IR. *GCC RTL*: semantics beside the pattern, but a second language.
**Why:** a vocabulary shared with the IR makes an instruction and the IR it implements comparable term
by term, and makes the interpreter and the simulator derived rather than written.
**Revisit when:** a target needs vector or floating semantics that the IR's operations don't name.
The vocabulary then grows with the IR, never on its own.

## D153. Selection rules and peepholes are checked by running them on templates, in three tiers
*2026-12-11 · `backends.md` § Checking selection and peepholes; refines D28/D120's "proof as quality"*

**Decision:** Rules stay as sysl functions (D120). For each key and each side-condition class, the
rule runs on the smallest IR fragment with that key. The output MIR's semantics, taken from the
description, must refine the IR's: poison or undefined behaviour in the IR permits anything, only the
low bits count (D96), and every `unspec` choice must agree. There are three tiers: boundary values in
every `sysl test`; exhaustive inputs at widths ≤ 8 in every `sysl test`; SMT later, offline. Peepholes
are checked the same way, MIR against MIR.
**Alternatives:** *A rule DSL so rules can be analysed statically* (ISLE): a second language for
something that running the rule already exposes. *Differential tests only* (D128 today): they see only
the programs someone wrote. *SMT only*: slow and a dependency in every test run.
**Why:** VeriISLE and Alive2 show that checking lowering against semantics finds real bugs, and running
rules on templates gets most of that without a DSL or a solver.
**Revisit when:** BURS covering arrives and rules become patterns, so they can be checked
symbolically without running them.

## D154. The description is checked when the compiler is tested, by one shared `verify_target`
*2026-12-11 · `backends.md` § Checks on the description itself*

**Decision:** The shared back-end member provides `verify_target[T]()`, and each target's tests call
it. It checks:

- every legal (op, type) has a rule under every named CPU's features;
- rules emit only instructions available under their features;
- no two encodings overlap, and every bit is accounted for;
- encode/decode and print/parse round-trip for every form × operand boundary;
- one past every range is refused;
- the register file and the roles are consistent;
- the CC is complete;
- every form has semantics;
- there are no dead forms.

Each defect is refused with an exact message.
**Alternatives:** *Run-time assertions* (LLVM's "Cannot select", `llvm_unreachable`): the user finds
the gap. *TableGen-time checks*: cover only what TableGen sees, not the C++ half.
**Why:** each of these defects is decidable from the description alone, so none should reach a user
compile.
**Revisit when:** a check becomes too slow for every test run. It then moves to the release gate, and
it is never dropped.

## D155. Encodings as manual-style bit patterns with field transforms; units for variable length
*2026-12-11 · `backends.md` § Encoding*

**Decision:** An encoding is a bit-pattern string drawn as the architecture manual draws it. Its
fields are bound through transforms (`reg`, `imm`, `scaled`, `pcrel`, `split`, `neg`, a named
predicate). A variable-length ISA uses a sequence of units. Short and long forms link with
`relaxes_to`. The decoder is a decision tree built from masks.
**Alternatives:** *Field lists with explicit offsets* (LLVM's `Inst{31-21} = …`): correct, but harder
to compare with the manual. *Hand-written encoders* (most JITs): no decoder, no overlap check.
**Why:** a pattern that matches the manual's drawing can be reviewed against it line by line, and the
same data gives the encoder, the decoder and the overlap check.
**Revisit when:** x86 is built and the unit model proves insufficient for its prefixes.

## D156. Assembly syntax as templates, aliases as entries with a preference
*2026-12-11 · `backends.md` § Assembly syntax*

**Decision:** The syntax is a template of literal text and operand holes. The printer and the parser
both use it. Aliases (`mov`, `cmp`, `cset`) are their own entries with a condition and a `preferred`
flag. Per-format operand-modifier spellings are a table.
**Alternatives:** *LLVM's AsmString plus hand-written AsmParser and InstPrinter C++*: three sources.
*Printer only*: no parser, so the round trip can't be checked.
**Why:** one template gives print → parse → equal for every form, and a checkable preferred
disassembly.
**Revisit when:** a target's syntax needs context the template can't carry.

## D157. Calling conventions as rule lists read by one classifier; front ends never classify
*2026-12-11 · `backends.md` § Calling conventions*

**Decision:** A CC is an ordered list of rules. Each rule's condition is over the type class, size,
alignment, position, attributes and whether the argument is variadic. Its action is one of `reg`,
`regs`, `stack`, `indirect`, `split`, `promote` and `shadow`. The C aggregate rules are a fixed set of
classifier primitives (`hfa`, `eightbytes`, `size_le`, `has_unaligned`). One generic classifier gives
D124's `Boundary`. Front ends lower structs to layouts and do no ABI. `classify_override` is the
escape hatch, and each use of it is logged.
**Alternatives:** *LLVM CC TableGen plus the C ABI in every front end*: N copies of the aggregate
rules, and mismatches between them. *A hand-written classifier per target* (A64's `abi.sysl` today):
works, but can't be checked for completeness.
**Why:** EMIT owns the ABI (D129), so it should exist once, as data that the completeness check can
visit.
**Revisit when:** a convention (Win64 variadic, x86-32 `thiscall`) needs a primitive outside the set.

## D158. Generic passes ask for instructions by role; the target hooks are a closed list of nine
*2026-12-11 · `backends.md` § Roles and the closed set of hooks*

**Decision:** Copy, spill, reload, jump, branch, calls, return, stack adjust, constant load and frame
address are **roles**: data mapping to a form and its operands. What can't be data is one of nine
hooks:

- `materialize`
- `expand_pseudo`
- `frame`
- `classify_override`
- `legalize_custom`
- `peephole_custom`
- `fixup_apply`
- `object_extras`
- `operand_predicate`

Every hook but the last has a working default. Adding a hook is a decision of its own.
**Alternatives:** *LLVM's TargetLowering, TargetInstrInfo and TargetRegisterInfo*: hundreds of virtual
hooks, no stated minimum, and defaults that hide bugs. *Everything as data*: constant
materialisation and frames have target judgement that data would encode badly.
**Why:** a closed list tells a new target exactly what it may write, and roles let the shared passes
and the checks reason about the target without calling into it.
**Revisit when:** two targets need the same new hook.

## D159. Features are a typed set with implications; forms, rules and legality declare what they require
*2026-12-11 · `backends.md` § Features and subtargets*

**Decision:** Each target has `enum Feature` and a `FeatureSet` bitset. Implications are data. A CPU
is a named set. Forms, rules, legal entries and aliases carry `requires`. The legal table is computed
per set. `abi` features can't vary per function, and a mismatch is refused at verify time.
**Alternatives:** *Feature strings* (LLVM): typos found at run time. *Separate subtarget classes*:
duplication across CPUs.
**Why:** legality and selection read the same set, so they can't disagree. The coverage check runs per
named CPU.
**Revisit when:** a target has so many features (x86) that per-CPU coverage checking is slow.

## D160. Scheduling and cost data are optional and absent until measured
*2026-12-11 · `backends.md` § Scheduling and cost*

**Decision:** Without a model, size comes exactly from the encoding, cost defaults to 1, and no
latency-driven pass runs. A model, when added, is a per-form latency, resource and throughput table
per CPU, importable from uops.info and `llvm-mca` data.
**Alternatives:** *A mandatory model* (LLVM's SchedMachineModel for every target): a large burden at
bring-up for little benefit until a scheduler exists.
**Why:** LLVM's model shape is adequate, so matching it is right. Making it optional is the
improvement, and it is consistent with D35.
**Revisit when:** a scheduler or BURS covering needs latencies.

## D161. Fixup kinds as data; relocations as a per-format table; the format follows the os
*2026-12-11 · `backends.md` § Assembler and objects*

**Decision:** A fixup kind is a field, a transform, a range and an overflow policy. Fixups resolved
locally use the encoder's own field code. Unresolved ones map through `reloc(format, kind)`. The os
picks the format: Mach-O for darwin, ELF, or the flat image (D37) for `none`. The checks require every
fixup kind to have a relocation in each supported format, or to be marked `local_only`.
**Alternatives:** *LLVM's per-target `AsmBackend::applyFixup` and `ObjectWriter::getRelocType` C++*:
the field layout is stated a second time, by hand.
**Why:** the field already knows how to place a value, so applying a fixup is encoding, and the
format writers stay instruction-blind (D36).
**Revisit when:** a relocation needs more than one field (some x86 TLS sequences, linker relaxation on
RISC-V).

## D162. The register file in register units, sub-registers and class write semantics
*2026-12-11 · `backends.md` § Register file, § Small and odd targets*

**Decision:** Registers are sets of units. Classes are sets of registers, each with a width and a
write semantics. Sub-registers are named. Pairs (Bitty8's 16-bit pointers) are registers of two
units. Reserved and callee-saved registers come from the CC and the platform, not the ISA.
**Alternatives:** *Alias lists* (older LLVM, GCC): quadratic and error-prone. *A special pair
mechanism for 8-bit targets*: a special case where none is needed.
**Why:** register units are one of LLVM's good designs: interference is exact and cheap. Keeping them,
in one value whose consistency is checked, is right.
**Revisit when:** a target's register file can't be described in units (banked or windowed registers).

## D163. A seven-rung bring-up ladder, and A64 migrates in eight steps
*2026-12-11 · `backends.md` § The bring-up ladder, § Migrating the A64 member*

**Decision:** A target climbs these rungs in order, and the conformance suite reports the highest one
reached:

1. the description verifies;
2. encoding matches a reference assembler, recorded as expected values;
3. selection covers the legal table and passes the semantic check;
4. allocation;
5. the frame;
6. the slice runs, natively, on an emulator, or in the derived simulator;
7. conformance.

A64 migrates in eight steps, each one proving the derived facet equal to the hand-written one before
deleting it:

1. shared types and checks, with a toy target;
2. immediates move to operands;
3. operands and syntax;
4. semantics;
5. the rule check;
6. encodings, checked against `llvm-mc`;
7. the CC as data;
8. roles and hooks.

**Alternatives:** *A big-bang rewrite of A64*: no green state in between. *Bring-up by porting an
existing backend* (LLVM's usual path): copies its mistakes.
**Why:** each rung is testable without the next one, and rungs 1–3 need no hardware, so a target can
be correct in selection before anything runs.
**Revisit when:** the second target (Bitty8) climbs the ladder and a rung proves misplaced.

## D164. The frame pass is a shared layout and the target's `frame` hook; the stage after allocated is `final`
*2026-12-11 · `mir.md` § The frame; `backends.md`*

**Decision:** `backend/frame.sysl` lays the frame out once for every target (`Frame`: outgoing bytes,
each slot's distance from `sp`, locals, saved registers, save area, whether there is a frame) from the
allocation's saved registers, and calls the target's `frame` hook (D158), which rewrites addresses and
writes the prologue and epilogue. `Target` gains `stack_align`, `frame_pointer`, `link_register`,
`frame_record`, `red_zone`, `out_bytes` (the stack bytes a call stores), `scratch` and `frame`. **The
hook is the one exception to D158's "every hook but the last has a working default"**, until the roles
exist: a working default would write the prologue from the store-pair, stack-adjust and frame-address
roles (D150, D158), and `Target` has no roles yet — only A64's hand-written `MOp`s. A default that
refuses ("this target has no frame pass") would compile a target that cannot finish a function, which is
the hidden-default trap D158 names; a missing method is a compile error, which says it sooner. Trigger:
the roles land with the second target's description, and the default is written over them then.
The stage after allocated is **final**: no `$slot`, `$in` or `$out` remains, every offset encodes, and the
prologue and epilogues are operations of the function. `FinalModule` is the allocated module, its
register table (extended by what the pass made) and each function's `Frame`.
**Alternatives:** *The whole pass per target* — every target would redo the sorting, the pairing and the
red-zone decision. *A hook per rewrite* (LLVM's `eliminateFrameIndex`, `emitPrologue`, `emitEpilogue`,
`hasFP`, `hasReservedCallFrame`…) — a closed list is D158's rule.
**Why:** the layout is the part with no target judgement; what the layout becomes in instructions is.
**Revisit when:** the second target is framed.
**Revisited (2026-12-17, D1353, D1357, D1358):** the roles exist, so the hook has its working default
(`resolve_frame`) and the prologue and epilogue are written by the shared pass from them for every
target; A64 overrides the hook only for the address rewrite its undescribed forms need.

## D165. The layout: record on top, saved registers below it, then slots by alignment and size, then the outgoing area
*2026-12-11 · `aarch64.md` § The frame*

**Decision:** From the caller's `sp` down: the frame record (`x29`, `x30`) at the top of the save area,
callee-saved registers below it in ascending order, paired from the lowest (an odd one is a lone store,
the area padded to 16); then the slots, largest alignment first and within it largest size first, then the
outgoing stack arguments at `sp`. The lowest pair is stored with a pre-indexed `stp`, which allocates the
save area; `add x29, sp, #save-16` follows; then the locals are one or two `sub sp`. The epilogue mirrors
it, the lowest pair loaded post-indexed. Spill and swap slots are slots like any other (D137), and are
not shared: slot colouring is not done (trigger: measured frame sizes). Shrink-wrapping stays D34's.
**Alternatives:** *The record at the bottom* (one `stp` for the lot) — puts the record away from the
caller's frame, against `aarch64.md`'s picture; *`sub sp` first, plain stores* — one more instruction.
**Why:** this is clang's Darwin sequence, and every offset in the save area is under the pair range
(512) for up to ten saved registers.
**Refined (2026-12-17, D1355, D1357):** the slots are ordered by gain per byte before alignment and
size, which leaves A64's order unchanged (one tier, no gain); the sequence is now the shared pass's
pair-style one, with A64's `stp`/`ldp` as its roles.

## D166. After the frame pass every address is `sp`-relative; `x16` reaches what an instruction cannot
*2026-12-11 · `mir.md` § The frame*

**Decision:** `$slot`, `$in` and `$out` addresses become `FrSp` offsets (`[sp, #d]`, `add xd, sp, #d`),
including `$in` at `sp + frame size`. `x29` is set and kept but never addressed from (no dynamic `sp`
movement exists yet). A load or store whose offset does not encode (scaled 12 bits, or unscaled 9) reads
an address built in the target's scratch register, `x16`, just before it (`add x16, sp, #hi`, `add x16,
x16, #lo`), or `sub` for a negative distance (a constant `ptr.add` below a red-zone slot folds into
the access, so a negative far distance is reachable); a frame address that does not encode is built in
its own result register, either sign. The final checker
accepts a value in the scratch register and nothing else reserved. `arg` may now follow the prologue
(extends D139). Offsets and frames reach 2^24 − 1; beyond that the pass refuses
(`the frame is N bytes, more than the 16777215 two `sub sp` instructions reach`).
**Alternatives:** *Address from `x29`* — only needed once `sp` moves; *a pseudo-instruction expanded at
encoding* — hides the far case from the verifier.
**Why:** `sp` offsets are positive and aligned, so nearly all encode; the rest cost two instructions,
visible in the text and the checker.
**Revisit when:** `alloca` or realignment is built.
**Generalised (2026-12-17, D1352, D1359, D1363):** a target with frame twins has them rewritten to its
stack-relative forms by the shared pass, through an address in a virtual register (made before
allocation by the bound) where they are far; `x16` remains A64's alone.

## D167. A leaf with no calls, no saved registers and slots within 128 bytes has no frame
*2026-12-11 · `aarch64.md` § The frame*

**Decision:** Such a function adjusts nothing: its slots are at negative `sp` offsets (the red zone) and
its stack arguments at `sp + off`. A call, a saved register, or locals above the red zone gives it a
full frame with a record. Apple's ABI allows both: a leaf may skip the frame record, and the 128 bytes
below `sp` are not touched by signal delivery. A frame is **probed** (`probe n`, standing for `mov x9,
#n; bl ___chkstk_darwin`) when the whole frame — save area and locals — takes more than 4096 bytes (D42).
The probe sits after `add x29` and before the first `sub sp`: it is a call, so `sp` is aligned and `x29`
is a valid record there, and, being a `bl`, it destroys `x30` (already in the record) as well as `x9`,
`x16`, `x17` and the flags; arguments in `x0`–`x8` survive it, which is why it may precede the `arg`s.
**Probe: `___chkstk_darwin`, not an inline loop (amended 2026-12-11).** The inline probe (LLVM's
stack-clash loop, `sub`/`str xzr` a page at a time) needs no symbol and suits a bare-metal target, but on
Darwin the platform routine is what Apple's clang emits, it checks against the thread's real stack bounds
rather than assuming a guard-page size, and it is one instruction pair in every frame instead of a loop
whose scratch registers the prologue would have to own. A bare-metal target chooses the inline loop in
its own `frame` hook. A 4096-byte threshold is a quarter of Darwin arm64's 16 KiB guard page, so the at
most one unprobed page a caller leaves plus the callee's never skip the guard.
**Alternatives:** *Always a frame record* — Darwin's clang omits it in leaves; D42 allows it. *Inline
probe* — above.
**Why:** the common small leaf costs nothing.

## D168. `alloca`, `stack.save`/`stack.restore` and frame realignment (D72) stay refused
*2026-12-11 · `aarch64.md` § The frame*

**Decision:** Not built. A slot asking for more than 16 bytes of alignment is refused by the frame pass
(`slot $s asks for 32-byte alignment, above the stack's 16; frame realignment is not built yet`);
`alloca` and `stack.save`/`stack.restore` keep their selection refusals, reworded now that the frame
exists (`it moves the stack pointer at run time, and dynamic stack allocation is not built yet`), as is
`tail call`'s (`a tail call tears this frame down and reuses its incoming argument area, and tail calls are
not built yet`). D72 covers `alloca` only with realignment, and a plain `alloca` moves `sp` under the
outgoing-argument area, which needs the dynamic-`sp` addressing and call frames D72 describes together.
Trigger: cmit needs `alloca`, a VLA or `_Alignas(32)`.
**Alternatives:** *Build alloca alone* — it would be redone for D72's base pointer.

## D169. The final interpreter shares one register file and checks what a callee must preserve
*2026-12-11 · `interpreter.md`*

**Decision:** `run_final` keeps `x0`–`x30` and `sp` in one file for the whole run, with the program's own
stack. A call sets `x30` to a token; a callee that returns with `x18`–`x30` or `sp` other than at entry is
an error (`@f returns with x19 not restored`; `x18` is Darwin's and never written), as is a call with `sp`
off 16 bytes. Every register but the arguments starts as garbage, and a call leaves `x0`–`x17` garbage.
**Amended 2026-12-11, what else a run checks:** at every call and every probe, `x29` must sit 16 bytes
below the entry `sp` and hold the caller's `x29` and the return address (a valid frame record at the top
of the frame); every `sp`-based access (`stp`, `ldp`, `[sp, #d]`) needs `sp` 16-aligned, as the hardware's
stack-alignment check does; a probe also clobbers `x9`, `x16`, `x17`, `x30` and the flags, and a `sub sp`
may land at most a page below the entry `sp` or the bottom of the last probe; a pre-indexed save, a probe
or a `sub sp` into the globals is `@f: sub.sp: the stack is exhausted`, naming the operation, so a test
can tell which of them ran out.
**Why:** a missed save or restore, or a wrong frame size, is a wrong answer or a named error at once.

## D170. A narrow stack argument is extended by the callee's load; the caller stores the C width
*2026-12-11 · `aarch64.md` § The calling convention*

**Decision:** Darwin packs a stack argument at its C size, so a `char` is one byte in memory and no
caller-side extension survives the trip. The callee's entry loads a `sext from` parameter narrower than
its register sign-extending (`ldrsb`, `ldrsh`, `ldrsw`) and every other one zero-extending (`ldrb`,
`ldrh`, `ldr w`), so the value in the register is what the register rule (the caller extends to 32 bits)
promises. The caller stores the C width; a 64-bit value whose C type is 4 bytes or fewer is stored through
its 32-bit view (a `copy` to `gpr32`), as `str.w`, `strh` and `strb` take a `w` register. Found by the
frame pass's run of mixed-size stack arguments: the entry loaded a `signed char` with `ldrb`, and a call
storing an `i64 sext from i32` failed the MIR verifier.
**Alternatives:** *Store 8-byte slots* — AAPCS64's rule, which Darwin's callers do not follow, so a
clang-compiled caller would be read wrongly. *Extend after a zero-extending load* — one more instruction
for what the load does itself.
**Why:** the boundary is one classifier (D157); both sides of it must agree with what Apple's clang emits
and reads.

## D171. A64's encoder comes first, through shared bit patterns, ahead of the description
*2026-12-11 · `aarch64.md` § Encoding, `backends.md` § Migrating the A64 member*

**Decision:** A64 gets its encoder now, before migration steps 1–5 (D163). Each form is a manual-style
bit pattern (D155) filled by one shared, target-neutral `encode_pattern` in the back-end member, which
refuses a malformed pattern, a missing, repeated or unknown field, and a value too wide for its field,
each by message. `a64/encode.sysl` is a `match` over `MOp` choosing patterns and field values. The same
pattern reads a field back out of a word (`pattern_field`, `pattern_matches`), the decoder-free round
trip. The probe the brief asked for found that sysl *does* enumerate an enum's variants (`T::Variants`,
`T::Make`), so `backends.md`'s open question is closed and no hand-kept `all_forms()` is needed.
**Alternatives:** *Do steps 1–5 first*: weeks before the slice can be linked, and the encodings are the
part that least depends on them. *Shifts and ORs per form* (most JITs, LLVM's hand-written
`getBinaryCodeForInstr` helpers): unreviewable against the manual, and no round trip.
**Why:** the patterns are exactly what `describe` will hold, so the step-6 migration moves strings, not
logic. Above LLVM's MC layer: one string per form gives encoding, field placement for fixups and the
round trip, where LLVM has TableGen bits plus a hand-written C++ operand encoder per operand kind plus
a separate `applyFixup`.
**Revisit when:** migration step 6 lands and the patterns move into `describe`.

## D172. A fixup is a target kind, a target, an addend and a section offset; every call is one
*2026-12-11 · `aarch64.md` § Encoding*

**Decision:** the encoder's output is a text section: bytes, fixups, and each defined function's offset
and size. A fixup names a target kind (`call26`, `page21`, `pageoff12`, `got.page21`, `got.pageoff12`),
a target (a module symbol, or a runtime routine by its C name), an addend, and its byte offset in the
section; the field it fills is left zero. Every reference out of the function is a fixup, calls to
functions of the same module included. The Mach-O writer maps kind to `ARM64_RELOC_*` (an addend
becomes an `ARM64_RELOC_ADDEND` pair), knowing no instruction.
**Alternatives:** *Resolve calls within the module*: breaks `.subsections_via_symbols`, which lets the
linker dead-strip and reorder functions. *Fixups as Mach-O relocation numbers*: ties the encoder to one
format (D36). *Per-function sections*: the writer would merge them anyway.
**Why:** matches clang's output (checked with `objdump -r`), keeps the encoder format-blind, and the
kinds are exactly the A64 entries of D161's table.
**Revisit when:** thread-locals (`TLVP_LOAD_*`) or data relocations (`UNSIGNED`, `SUBTRACTOR`) are
needed; they are new kinds, not a new shape.

## D173. A symbol's address: `adrp`/`add` with the addend for one defined here, the GOT for one elsewhere
*2026-12-11 · `aarch64.md` § Encoding*

**Decision:** `adr @g + off` becomes `adrp` and `add` with `off` as both fixups' addend when `g` is
defined in the module (a global with a value, a function with a body); otherwise `adrp` and `ldr x` of
its GOT entry, then `add` or `sub` of `off`, refused when `off` is not an arithmetic immediate.
**Alternatives:** *Always the GOT*: a load more for every local global. *Always direct*: ld64 cannot
reach a symbol of a dylib with `PAGE21`. *An addend on the GOT fixup*: would address past the GOT slot,
not past the symbol.
**Why:** what clang emits for both cases (checked); the linker relaxes a GOT load of a symbol it finds
local, never the other way.
**Revisit when:** an offset beyond an arithmetic immediate is needed for an external symbol (a second
`add`, or `materialize`).

## D174. The stack probe is `mov w9, #bytes` and `bl ___chkstk_darwin`
*2026-12-11 · `aarch64.md` § Encoding, § The frame*

**Decision:** `probe` encodes as `movz w9` of the low half, `movk w9, lsl #16` of the high half when
it is not zero, and a `call26` fixup to `__chkstk_darwin`.
**Alternatives:** *clang's `adrp x16`/`ldr x16` of the GOT and `blr x16`*: three instructions where
one does; the linker's stub already uses only `x16` and `x17`, which the probe declares destroyed.
**Why:** the size in `w9` (bytes, not pages) is what clang passes (checked: a 70016-byte frame gives
`mov w9, #0x1180`, `movk w9, #0x1, lsl #16`).
**Revisit when:** a target without lazy-binding stubs (static linking) needs the probe.

## D175. Blocks in the body's order; the next block is reached by falling through
*2026-12-11 · `aarch64.md` § Encoding*

**Decision:** blocks are laid out in the body's order. A `b` to the next block is dropped. A conditional
branch whose fall target is next is emitted as is; one whose taken target is next is inverted to the
other; one with neither next is followed by a `b`.
**Alternatives:** *A layout pass choosing the order* (LLVM's `MachineBlockPlacement`): profile-driven
and worth having later as its own pass, not in the encoder. *Always two branches*: an instruction per
conditional.
**Why:** the encoder must not change semantics, only choose spellings; order is a decision for a pass
with the information to make it.
**Revisit when:** block placement exists.

## D176. Branch relaxation is a fixed point over kinds stated as data
*2026-12-11 · `aarch64.md` § Encoding, `backends.md` § Encoding*

**Decision:** a branch is a piece with a kind: `b` (26 bits), `b.cond` (19, inverted by bit 0), `cbz`
(19, bit 24) and `tbz` (14, bit 24). All start short; each round marks long every short conditional
that cannot reach, until a round marks none. A long one is its inverse over 8 bytes and a `b`. A `b`
that cannot reach is refused by message; there is no veneer inside a function.
**Alternatives:** *LLVM's `MCRelaxableFragment` and per-target `mayNeedRelaxation`/`relaxInstruction`
C++*: the reach and the inversion stated as code. *Start long and shrink*: can oscillate. *Veneers*: a
function over 128 MiB is not worth the machinery.
**Why:** growth only, so the iteration ends; the kinds are data a future description supplies
(`relaxes_to`, D155). `tbz` is in the table and tested though selection does not emit it yet.
**Revisit when:** a function over 128 MiB is real, or Thumb's narrow branches arrive.

## D177. A register field says whether 31 is `sp` or `xzr`, and the other is refused
*2026-12-11 · `aarch64.md` § Encoding*

**Decision:** every register field is read either as "31 is the zero register" or "31 is the stack
pointer", and handing it the other one is refused (`operand 0 cannot be sp`). A copy to or from `sp` is
`add #0`, not `orr`.
**Alternatives:** *Write 31 for both* (what any encoder fed a bad register does silently): an `add x0,
sp, x1` that adds `xzr` instead.
**Why:** the distinction is the commonest A64 encoding bug; LLVM keeps it in register classes, and the
encoder is where EMIT's register numbers become 31, so the check belongs there.
**Revisit when:** the description's register classes carry it, and the check is derived.

## D178. A load or store offset takes the scaled form first, then the unscaled one
*2026-12-11 · `aarch64.md` § Encoding*

**Decision:** an offset that is non-negative, a multiple of the access size and at most 4095 sizes uses
the scaled unsigned form; otherwise one in −256..255 uses the unscaled `ldur` form; otherwise it is
refused. This is exactly `is_mem_offset`, which the verifier already applies to final code.
**Alternatives:** *Prefer `ldur` for small offsets*: the same length, but not what assemblers choose
for `[x1, #8]`.
**Why:** one rule shared by the verifier and the encoder, matching the assembler's choice.
**Revisit when:** pre- and post-indexed loads are selected outside the frame.

## D179. Object files are a member of their own, `obj`, shared by every target and format
*2026-12-11 · `backends.md` § Assembler and objects; `aarch64.md` § Mach-O*

**Decision:** a workspace member `obj/` (module `sh.sysl.emit.obj`) holds the object model (sections by
kind, symbols by C name, relocations already in a format's numbers), the assembly of a module's code
and data into one object, and the Mach-O writer; ELF will sit beside it. It imports `ir` and no
target. A target contributes exactly three things: its encoded text (bytes, function places, and one
reference per fixup), a table from fixup kind to the format's `RelocType`, and its `MachoTarget`
facts (CPU, platform, minimum OS) — A64's are 40 lines in `a64/object.sysl`.
**Alternatives:** *The writer in `a64/`*: Mach-O is not A64's (x86-64 Darwin uses it), so a second
target would copy it. *The writer in `backend/`*: `backend` is the allocator and the passes over
MIR; object files read none of it. *LLVM's MC layer*: an `MCAssembler` with fragments, an
`MCObjectWriter` per format and, per target, an `MCAsmBackend` and an `MCObjectTargetWriter` whose
`getRelocType` is a C++ switch over fixup kinds and instruction variants.
**Why:** above LLVM: the target's object knowledge is data (one `RelocType` per fixup kind, D161),
not virtual methods, so the writer is instruction-blind by construction and its tests need no target
at all. The data layout of globals, which LLVM's `AsmPrinter` does per target through
`emitGlobalConstant`, is written once here, from the IR's constants.
**Revisit when:** a second object format arrives; the model's `AddendMode` is then checked against it.

## D180. A section kind is what it holds; the format names it, and a zero section goes last
*2026-12-11 · `aarch64.md` § Mach-O*

**Decision:** six kinds: code, read-only, read-only-relocated, merged C strings, writable, zero. Mach-O
names them `__TEXT,__text` (pure and some instructions), `__TEXT,__const`, `__DATA,__const`,
`__TEXT,__cstring` (`S_CSTRING_LITERALS`), `__DATA,__data`, `__DATA,__bss` (`S_ZEROFILL`). Every section
lives in one unnamed `LC_SEGMENT_64`, at addresses from 0 each aligned to its own alignment, with the
file offset `data start + address`; zero sections take addresses after every other and no file bytes.
`__text` is always present, even empty; the others only when a global needs them.
**Alternatives:** *Sections by name in the model* (LLVM's `MCSectionMachO`): the format's spelling leaks
into every producer. *`.rodata`-style read-only for relocated constants*: on Darwin a relocated pointer is
written by `dyld` at load, so it must be in `__DATA` (clang puts it in `__DATA,__const` for this reason).
**Why:** a producer says what the bytes are; the writer knows where its format puts them.
**Revisit when:** thread-locals (`__thread_vars`/`__thread_data`/`__thread_bss`) and jump tables arrive.

## D181. A relocation's addend goes where its format's table says: none, a pair, or the bytes
*2026-12-11 · `backends.md` § Assembler and objects; `aarch64.md` § Mach-O*

**Decision:** every `RelocType` carries an `AddendMode`: `AmNone` (an addend is refused: A64's GOT
loads), `AmPaired(type)` (a relocation of that type goes first carrying the addend in its 24-bit symbol
field: `ARM64_RELOC_ADDEND` before `BRANCH26`, `PAGE21`, `PAGEOFF12`), or `AmInPlace` (the writer writes
it little-endian into the relocated bytes: `ARM64_RELOC_UNSIGNED`). A zero paired addend emits no pair.
Each limit is checked by the writer, with the relocation named.
**Alternatives:** *Always a pair*: `UNSIGNED` takes none. *The addend in the instruction*: Apple's arm64
linker reads none from `adrp`/`add`/`bl`. *The writer knowing per type* (LLVM's
`AArch64MachObjectWriter::recordRelocation`): instruction and format knowledge mixed in one function.
**Why:** where an addend lives is a property of the (format, type) pair, so it belongs in the same table
entry as the type number; ELF's RELA will be `AmNone`-free with its addend in the entry, a fourth mode.
**Revisit when:** ELF arrives (`AmEntry` for RELA).

## D182. Symbol spelling: `_` and the C name; a local C string is an `l_` label
*2026-12-11 · `aarch64.md` § Mach-O*

**Decision:** the model holds C names; Mach-O adds `_`. A local symbol in the C-string section is spelled
`l_<name>`, the linker-private label clang uses for string literals, so it never reaches the executable's
symbol table and the linker may merge the string with an equal one. A global may be placed in the
string section only when it is internal, constant, aligned to at most 1, and exactly one C string (its
only NUL last); any other constant goes to `__TEXT,__const`. Every relocation is external, to a symbol,
including local ones. `LC_BUILD_VERSION` names macOS 11.0, the first arm64 macOS, with no tools listed,
so an object links into any deployment target without a "built for newer macOS" warning.
**Alternatives:** *`L` labels* (assembler-temporary): not in the symbol table, so a relocation would have
to be section-relative, which arm64 ld64 does not accept for `PAGE21`. *The SDK's current version as
minimum*: warns when linking for an older deployment target.
**Revisit when:** a front end asks for a deployment target (`-mmacosx-version-min`).

## D183. Symbol order: locals by address, then definitions, then undefined, each of these by name
*2026-12-11 · `aarch64.md` § Mach-O*

**Decision:** `LC_DYSYMTAB` needs three runs: locals, defined externals, undefined (and common). Locals
are ordered by address, then name; the other two by the bytes of their spelled names, as `ld64` and
`dyld` binary-search them. Relocations are renumbered to the final order and written by ascending offset
(stable at equal offsets), each paired addend directly before its relocation. Weak definitions get
`N_WEAK_DEF`, weak undefined `N_WEAK_REF`, and a common symbol is undefined-external with its size as
value and log₂ of its alignment (at most 2¹⁵) in `n_desc`. Two symbols of one spelling are refused.
**Alternatives:** *Creation order for locals* (LLVM): depends on the order a producer happened to visit.
*Relocations in reverse* (LLVM's habit): nothing reads them in order, and ascending order reads better in
`otool -r`.
**Why:** an object that is a function of its module only, byte for byte.

## D184. A module's globals become data once, for every target
*2026-12-11 · `aarch64.md` § Mach-O; `ir.md` § Functions, globals and attributes*

**Decision:** `assemble` lays each defined global out from its constant or its pieces (D104): integers
and floats little-endian at their store size, `null` and `poison` as zeros, an address as zero bytes and
a pointer relocation (the target's `RelocType`) with the offset as addend. A global of no bytes takes one,
so no two share an address. A constant global goes to strings, read-only or read-only-relocated
(D180, D182); a writable one of only zeros to the zero section, others to data. A `common` global must
start as zeros, and is a common symbol; a `common` function is refused. A `decl` no code names gets no
symbol. A reference by C name (`__chkstk_darwin`, `memcpy`) is the module's own symbol when it defines
one of that name, else one undefined symbol shared by every reference. A function and a global of one
name are refused (`` `x` is defined twice in the object ``).
**Alternatives:** *Per-target data emission* (LLVM `AsmPrinter::emitGlobalConstant`, with target hooks):
the IR already says every byte; nothing in it is target-specific but the byte order and the pointer
relocation, which the target passes in.
**Revisit when:** a big-endian target arrives (the byte order becomes a target fact), or thread-locals.

## D185. The driver is a member of its own, and the writer is proved by linking and running
*2026-12-11 · `design.md` § The repository; `aarch64.md` § Mach-O*

**Decision:** a member `driver/` (module `sh.sysl.emit.driver`) is the one member that requires `os`: it
compiles a module (`a64.macho_object`: legalise, flatten, select, allocate, frame, encode, assemble,
write), writes the object, and links through `clang -arch arm64`, which finds the SDK and `libSystem` and
signs the executable (D37). Its tests link each object with the system linker, run it, and assert the
exit status and standard output exactly; others read the object back with `nm -m`, `otool -l`, `otool
-rv` and `objdump -d --reloc` and assert their text exactly, and assert that the linker takes it with no
warning. C programs go through cmit to an executable the same way.
**Alternatives:** *Native tests in `a64`*: they would make the target library require `os`. *A
hand-written Mach-O reader as the only check*: it would share the writer's misunderstandings; Apple's
tools are the oracle (`obj`'s own reader pins the layout, Apple's confirms it).
**Revisit when:** a second target runs natively or under an emulator; the driver's link step then
follows the target's os.

## D186. The `cmit` command: a binary of `driver`, choosing its target through one `Backend` seam
*2026-12-11 · `cmit.md` § The `cmit` command; D129*

**Decision:** the command is `driver/bin/cmit.sysl`, a binary of the `driver` package whose whole body is
`exit(cmit_main(args))`; everything it does is `driver.cmit_main`. The dynamic seam of D129 (3) is built
now: `trait Backend` in `backend` (`id`, `object`, `machine_text`), implemented by `a64.A64Darwin`, and
`TargetId` as data (`Arch`, `Os`, `Abi` enums). The driver's `registered()` is the explicit list of
targets, each a backend with cmit's `Target` and the headers for it; the first is the default.
`--target <name>` is matched by comparing the typed text with each listed id's `name()`
(`aarch64-darwin`); nothing parses a target string, and any other text is refused naming the list.
**Alternatives:** *A workspace member of its own (`cmitc/`)* — one more manifest for a three-line
program, while `driver` already owns `os` and the link. *A triple (`arm64-apple-macosx11.0`) parsed into
parts* (clang's `-target`) — a parser, its aliases and its normalisation are where clang's driver
grows its bugs, and a misspelling becomes a guess. *The registry in `backend`* — it would import every
target, which D129 forbids.
**Why:** the seam is where D129 put it, and a second target is one more `push` in `registered()`. A name
compared against a list cannot be half-understood: it is a target, or the refusal says which ones are.

## D187. cmit carries its own hosted headers, compiled into the binary
*2026-12-11 · `cmit.md` § Headers · **Superseded by D760 (2026-12-16)**: the hosted headers are the
SDK's; `<cmit>` keeps what a compiler supplies (D776)*

**Decision:** `#include <stdio.h>` reads cmit's own headers, held in `cmit/headers.sysl` and served
from a directory named `<cmit>` that no file system has, searched after every `-I`. They are written
in plain C for the libSystem ABI on arm64: `stddef.h`, `stdbool.h`, `stdint.h`, `limits.h`, `stdio.h`,
`stdlib.h`, `string.h`. `FILE` is incomplete; `stdin`/`stdout`/`stderr` are libSystem's `__stdinp`,
`__stdoutp`, `__stderrp`; constants are the SDK's values. A driver test takes the address of every
function they declare and links it against libSystem, so a declaration of a name the library does not
export fails the suite. The SDK's headers were probed: `cmit -E -I $(xcrun --show-sdk-path)/usr/include`
on `#include <stdio.h>` stops in `sys/cdefs.h` on `#warning` and on `#error Unsupported architecture`
(it wants `__arm64__`, `__GNUC__` and friends), before the parser would meet `__attribute__`, `__asm`
labels, nullability qualifiers and `__builtin_va_list`.
**Alternatives:** *Read the SDK, defining the extensions away* (`#define __attribute__(x)`,
`#define __asm(x)`) — it silently drops the `__asm` symbol renames and availability, so a program would
link against a symbol its declaration does not name; and every SDK update can add a construct.
*Grow the clang dialect in cmit* — the right long-term reading of the SDK, and a large front-end piece
of its own. *Headers on disk beside the binary* (clang's resource directory) — they can go missing or
belong to another version; inside the binary they cannot.
**Why:** a program using the standard library works today, with declarations whose every name is
checked against the library it links. The SDK route stays open: when cmit reads clang's dialect,
`<cmit>` keeps the freestanding headers (as clang keeps its own) and the hosted ones come from the SDK.
**Revisit when:** cmit reads `__attribute__`, `__asm` labels and `__has_include`, or a program needs a
header these do not cover (`stdarg.h` waits for `va_list` in lowering; `math.h`, `float.h` for floats).

## D188. `-S` prints final MIR, not assembler source
*2026-12-11 · `cmit.md` § The `cmit` command*

**Decision:** `-S` prints each input's final A64 MIR (`mir 1 aarch64 final`: registers allocated,
frames laid out, each instruction with its C line and column) — the text the encoder reads, which
`a64.final_text` makes and `Backend.machine_text` answers. It is not assembler source and the help says
so; the object comes from EMIT's own encoder, never from an assembler.
**Alternatives:** *Apple `as` syntax* — a second printer of everything the encoder knows (directives,
relocation operators, data), whose only reader would be a tool EMIT does not use. *Leave `-S` out* —
the final code is what a user asking for `-S` wants to read.
**Why:** it shows exactly the code that is encoded, with its source places, with no second
representation to keep in step.
**Revisit when:** someone needs to assemble EMIT's output with another toolchain.

## D189. The command line: one product, text to standard output, refusals instead of guesses
*2026-12-11 · `cmit.md` § The `cmit` command*

**Decision:** (1) **A run makes one kind of product**: an executable (the default), or one per C input
of `-c` (object), `-S` (final MIR), `-E` (tokens) or `--emit-ir` (IR). Two of those flags together are
refused (`'-c' and '-S' ask for different outputs; give one`); the same one twice is one. (2) **A text
product goes to standard output unless `-o` names a file; an object goes to a file** (`<name>.o` in the
current directory, `-o` with one input), an executable to `a.out` or `-o`. (3) **`-o` with several
inputs and a per-input product is refused**, and so is `-o` twice. (4) **Link inputs keep their order**:
`.o`, `.a`, `-l` and `-L` go to the linker where they stood, each C input's object in its place; given
with a product that links nothing, each is refused rather than ignored. (5) An input that is not `.c`,
`.o` or `.a`, a missing file and a directory are refused before anything is compiled. (6) Every input is
compiled and every error reported before the link is skipped. (7) **Diagnostics are one line each**,
`file:line:col: severity: message` at the place `#line` presumes; the driver's own are `cmit: error:
…`. (8) **The exit status is 0, 1 for a refusal or a compile error, or the linker's own status**, with
the linker's standard error passed through unchanged. (9) `-D name[=value]` and `-U name` become
`#define`/`#undef` lines of `<command line>`, in order; each operand flag takes its operand joined or
as the next argument.
**Alternatives:** gcc's and clang's drivers take the last of `-c`/`-S`/`-E`, write `-S` to a file but
`-E` to standard output, ignore `-l` under `-c` with a warning, and warn of an unused `.o` — each a
guess the user learns of late or never.
**Why:** a command line either means one thing or is refused saying why; one rule for where text goes.

## D190. The command's tests fork a process that runs `cmit_main`
*2026-12-11 · `cmit.md` § The `cmit` command*

**Decision:** each test forks (`sysl.process.fork`); the child moves to the test's own directory,
points descriptors 1 and 2 at two files (`dup2`), runs `cmit_main` — the whole of `bin/cmit.sysl` — and
ends with `exit_now` of its status. The parent asserts the status and both streams exactly, then runs
what was built.
**Alternatives:** *Run `driver/cmit` as built by `sysl build`* — `sysl test` does not build it, so a
test would run a stale binary or start a nested build of the tree under test. *Call `cmit_main`
in the test's own process* — the status, the streams and the current directory would be the test
runner's.
**Why:** a real process with real descriptors, exit status and directory, running the code the binary
runs, with no build inside a test.

## D191. Every cmit run test is also a native run, held to the interpreter's
*2026-12-11 · `cmit.md` § Lowering; `interpreter.md`*

**Decision:** `ran_with`, through which every cmit test that runs a program passes, runs `main` in
EMIT's interpreter as before and then, when the target is Darwin arm64 and the interpreter's run ended
in a way a machine can be held to, lowers the unit again, compiles it through the driver
(`write_object`), links it with the system's linker, runs it, and requires agreement: a `ret` of one
defined integer is `exit` with its low 8 bits and the same standard output; the host's `exit` the
same; a trap is SIGTRAP (its output is not compared — a signal loses what stdio buffered). Undefined
behaviour, a poison or pointer result, a limit or an interpreter error leave the native run out. A
disagreement fails the test with both answers. cmit takes `driver` as a dev dependency for this —
`driver` depends on `cmit` for the command, and a dev dependency closes no cycle in the build of
either package.
**Alternatives:** *Move the run tests to `driver`* — the programs live beside the features they test;
moving several hundred would split each feature's tests across two packages. *Native as the only
oracle* — the interpreter names undefined behaviour and the place of a trap, which a native run cannot.
*A separate sweep* — a corpus run once is a report, not a guard; in `ran_with` every future run test is
differential without anyone remembering to make it so.
**Why:** D128/D129's rule is that the interpreter checks every stage; the native run is the last
stage, and it found two classes of fault on its first day (an allocator bug, D193; programs that only
linked because the interpreter never called a missing function). The cost is one link per program.

## D192. A waiting run test names the exact refusal it waits for, and runs only at Darwin
*2026-12-11 · `cmit.md` § Lowering*

**Decision:** `pending_run(text, out, what)` skips only while lowering's diagnostics contain `cmit
cannot lower <what> yet` — `what` is the refusal's own words (`floating point`, `a variadic function
definition`, `a compound literal`, `a variable-length array`, `an old-style function definition`, `a
designator naming a member of an anonymous struct or union`). Any other refusal fails the test. The
tests that called a `runs` that always skipped now use `runs` (= `expect_ran`) or `pending_run`, and
run at Darwin arm64 only.
**Alternatives:** *Skip on any refusal* (before) — a test could sit skipped for a reason other than the
one it names, and its TODO would lie. *Also run the b8cc-ported programs at Bitty8 in the interpreter*
— Bitty8 has no native target, and its 16-bit space runs out under the interpreter's allocations for
several of them (`inconclusive`), which is noise, not a check.
**Why:** an ignored test's reason must be current; tying the skip to the exact diagnostic makes it so
by construction.

## D193. An unfixed operand sitting where a fixed one goes moves first
*2026-12-11 · `mir.md` § Register allocation*

**Decision:** when an operation's fixed-register operands are placed by one parallel copy, any operand
with no fixed register whose value sits in one of those destinations — a `blr`'s address in `x0` when
an argument is bound for `w0` — joins the same parallel copy, moving to the first allocatable register
that nothing holds and no fixed operand wants; the operation then reads it there. With no such
register the allocator refuses by name.
**Alternatives:** *Let the value die there* (before) — the allocator saw the address's last use at the
call and let the argument's copy overwrite it; the checker reported it, but the object path does not
run the checker, so the program jumped to the argument (SIGBUS). *Constrain the address away from
argument registers in selection* — a hint, not a guarantee, and every target would repeat it. *Spill
the address when no register is free* — reachable only on a target with almost no registers; a
refusal is honest and testable.
**Why:** the fix sits where the hazard is — the one place fixed operands are met — and holds for any
target and any operation with a mix of fixed and unfixed operands.

## D194. The object path runs every checker after the stage it checks; a refusal is an internal error
*2026-12-11 · `mir.md` § Overview, `design.md` § Correctness first*

**Decision:** `compile_object`, `macho_object`, `final_text` and the `Backend` seam compile through one
pipeline (`a64/pipeline.sysl`) that checks six points: the **input IR** (the IR verifier), the
**legalised IR** (the IR verifier, then the legality checker `legal_errors`), the **flattened IR** (the
IR verifier), the **selected MIR** (the MIR verifier at level A64), the **allocated MIR** (the MIR
verifier, then the allocation checker `checkAllocation`), and the **final MIR** (the MIR verifier, the
final register checker `checkFinal`, then the frame checker `final_offsets`). Within a stage the
checkers run in that order and the first that refuses is reported, every line of it, every function;
a refusal stops the pipeline. The error reads `internal error (a bug in EMIT, not in the program): the
<checker> refuses <the stage's code>:` and then the checker's own lines, each of which already names
its function (`@main: …`). A stage's own refusal (an `i128` at a boundary, a frame beyond reach) is not
an internal error and keeps its wording. `compile` (selected MIR, used by the selection tests) stays
unchecked: those tests run the verifier themselves and assert on its text.
**Before:** no checker ran on the object path. The allocation bug of D193 was one the allocation
checker reports, yet it reached a binary and crashed with SIGBUS.
**Alternatives:** *Check only at the end (final MIR)* — cheaper, but a fault is reported stages after
the pass that made it, in terms of code the pass never saw. *Check inside each pass* — every pass
would repeat the plumbing, and a pass's test could not separate its output from its check. *Report
every checker's lines at once* — a later checker reading code an earlier one refused reports
consequences, not causes. *Call the input IR's refusal a user error* — EMIT's only front end is
cmit, so malformed IR is EMIT's bug; a library user handing over unverified IR reads the same text
and knows which side made the module.
**Why:** a checker that does not run catches nothing. Checking after each stage names the pass at
fault, and saying "internal error" tells a user it is not their program, which a crashing binary
never does. LLVM keeps its MachineVerifier behind `-verify-machineinstrs` and clang passes
`-disable-llvm-verifier` in release builds, so a back-end bug ships as a miscompile. Cranelift's
`enable_verifier` setting is on by default but checks only its IR, and its register-allocation checker
is a fuzzing option. EMIT checks every level it has, the allocation included, on every compile.

## D195. The checkers are on by default; `--no-verify` turns them off
*2026-12-11 · `cmit.md` § The `cmit` command, `backend.sysl`*

**Decision:** `CodegenOptions { verify: bool = true }` travels through the `Backend` seam
(`object(m, o)`, `machine_text(m, o)`), and `cmit --no-verify` sets it false. Off, the pipeline runs the
same stages with no checks, and writes the same bytes as on for a program that passes them.
**Measured** (a generated C program of 150 functions with loops, switches, calls and struct access,
debug build, mean of five compiles after a warm-up): the back end takes 73 ms unchecked and 117 ms
checked, +61%. Per stage: input IR 3.2 ms, legalised 3.5, flattened 3.7, selected 3.2, allocated
13.7, final 13.8 — the two register checks dominate, as each recomputes liveness. An `-O2` build
measured the same (72 → 117 ms). Per function that is about 0.3 ms, beside a link and a run that each
cost tens of milliseconds in every cmit run test.
**Alternatives:** *Always on, no opt-out* — a checker with a false positive would then block a
correct program with no way past it but a new release. *Off by default, on in tests* (LLVM's
`-verify-machineinstrs`) — the bug of D193 is exactly what that misses: the tests passed, a user's
program crashed. *A per-checker switch* — nobody needs to keep the cheap IR check while dropping the
expensive one yet; one switch, until a measurement says otherwise.
**Why:** while EMIT is young, a wrong binary costs far more than 0.3 ms a function. On by default
means every user and every test is a checker run, and the switch is there for measuring the cost and
for getting past a checker's own bug. Revisit when the back end has an optimiser whose cost the
checks are measured against.

## D196. A test plants a fault through a hook on the pipeline, not by breaking code
*2026-12-11 · `a64/pipeline.sysl`*

**Decision:** `Checks` carries `tamper: Option[&Fn(Stage, MirModule, Buf[Buf[PReg]])]`, called with
each stage's code after the stage and before its checkers. An IR stage passes the module with no
functions selected and no registers. Production passes `None` (`checked()`); a test passes a closure
that rewrites one operation or one register, and asserts the checker's exact refusal through
`macho_object_with`.
**Alternatives:** *Build bad MIR by hand and call the checker* — tests the checker, not that the
pipeline calls it; un-wiring it would leave such a test green. *A test-only build flag* — sysl has no
cheaper seam than a value, and an `Option` that is `None` costs one branch a stage.
**Why:** the property under test is "the object path runs this checker after this stage", and only a
fault planted inside the object path can show it. Each test fails when its checker is un-wired.

## D197. cmit's include paths are `sysl.path`'s: `normalize`, `parent` and `join`
*2026-12-11 · `cmit/files.sysl`, `cmit/pp.sysl` · Decided (Claude, 2026-12-11, D197)*

**Decision:** an `#include` candidate is `normalize(join(dir, name))`, where `dir` is the including
file's `parent` (none for a bare name) or a search directory, and the in-memory table compares
`normalize`d names. cmit's own `normal_path` and `dir_of` are gone. Three edges move with it: a `..`
above the root stays at the root (`/../x.h` is `/x.h`, as the file system has it; the old code kept
`/../x.h`, which named no file it held); an empty search directory is the current one (the old code
made `/x.h` of it); and a path that cancels to nothing is `.`, not the empty name.
**Alternatives:** *Keep cmit's own normaliser* — a second copy of library machinery, which the
project's rule forbids, and it was wrong at the root. *`file_name`/`stem` for the driver's output
names too* — refused: `stem(".c")` is `.c` by the dotfile rule, where clang names that object `.o`;
the driver keeps its own two-line `with_ext`, which follows clang.
**Why:** path surgery is general machinery, and the library's answers are the file system's. Each
moved edge has a test in `tests_pp.sysl`.

## D198. cmit lowers an old-style definition as clang does: promoted parameters, `_Bool` by truncation, extra and missing arguments accepted
*2026-12-11 · `cmit/lower_stmt.sysl`, `cmit/lower_expr.sysl` · Decided (Claude, 2026-12-11, D198)*

**Decision:** an old-style definition's IR function takes each parameter as its promotion (the type
the checker already gives the function); on entry each is converted to the declared type into its
slot, an integer by `conv`, a `_Bool` by keeping the low bit (`trunc` to one bit), so `bo(2)` is
false. A call whose callee's type lists parameters without a prototype converts each argument to that
promotion as by assignment; arguments past the list are default-promoted. A call with a different
argument count from the definition's is accepted with the checker's warning and lowered as written
(C leaves it undefined, §6.5.2.2p6; clang does the same).
**Alternatives:** *Convert a `_Bool` as §6.3.1.2 does (nonzero is 1)* — the C-conformant reading of
"converted on entry", but it disagrees with every clang-built program the tests were captured from;
a program relying on either is relying on undefined behaviour at the call's other side. *Refuse a
count mismatch* — stricter than the compiler cmit is held against, and the checker already warns.
**Why:** the oracle for cmit is clang's observable behaviour, and the test values come from it.

## D199. The benchmark harness is a member of its own, measuring CPU time against clang -O0/-O1/-O2
*2026-12-11 · `bench/`, `docs/bench.md` · Decided (Claude, 2026-12-11, D199)*

**Decision:** a workspace member `bench/` (module `sh.sysl.emit.bench`, command `bench/emit-bench`)
holds the C corpus (`bench/programs/`) and the harness. Each program is built five ways — cmit, cmit
`--no-verify`, clang `-O0`, `-O1`, `-O2` — each to an object first (`-c`), so the `__text` measured is
the code linked, and then linked by `clang -arch arm64`. **Times are the child's CPU time, user plus
system, from `wait4`'s `rusage`** (`sysl.process` `wait_usage`), **the median of N timed repetitions
after W untimed ones** (default 5 and 1), for the compile and for the run alike. cmit compiles in a
`fork` of the harness running `cmit_main`, the way the driver's own tests run it (D190). Every build's
output must equal clang -O0's, every timed run's output its first run's, and the `--no-verify` object
EMIT's checked one, byte for byte; a difference is a failure that is collected, printed loudly, and
exits 1, while the other programs are still measured. `__text` is read by `size -m`.
**Alternatives:** *A subcommand of the `cmit` driver* — the driver is the compiler users run; a
benchmark loop, clang, and a corpus do not belong in it, and the harness's tests are slow enough to
want their own member. *Run the built `driver/cmit` executable* — measures the product as shipped,
but a stale binary is the classic benchmarking mistake, and the harness would need a path option and
a build step before every run; a fork runs exactly the code at the harness's commit. *Wall-clock time
from `sysl.time.monotonic`* — the machine is shared with other sessions' builds, and wall time charges
a run for every other process the scheduler preferred; CPU time does not (it still moves with cache
and frequency effects, which `docs/bench.md` says). *Mean or minimum* — the median ignores an outlier
either way; the minimum is optimistic on a noisy machine and hides a bimodal program. *EMIT's own
Mach-O reader* — there is none; reading back is `size`'s job until EMIT needs a reader for itself.
*Measure `--no-verify` runs too* — its code is EMIT's checked code, and the byte comparison proves it,
so running it again would only measure noise.
**Why:** the yardstick is the distance to LLVM, today and after each optimiser change; the numbers
must be cheap to rerun, hard to fool (a wrong answer is a failure, not a fast row), and stable on a
machine other work shares.

## D200. A report is Markdown for people and JSON through `sysl.codec` for programs
*2026-12-11 · `bench/report.sysl`, `bench/render.sysl` · Decided (Claude, 2026-12-11, D200)*

**Decision:** the results are a `Report` value (`derives Codec`). Standard output gets Markdown: three
tables (run time, `__text` bytes, compile time), a row a program plus a geometric-mean row over the
ratio columns, and the failures. `--json <file>` writes the same `Report` with
`sysl.encoding.json.to_json`; a missing measure is `null`.
**Alternatives:** *CSV/TSV* — flat, so the per-build structure and the failures need a convention of
their own, and quoting the outputs (which hold newlines) is a format of its own; *a private text
format* — needs a private parser; *JSON written by hand* — the library has a derived codec and reads
the file back (`from_json[Report]`), which is what a later comparison of two runs will do.
**Why:** a derived codec is no code to maintain, round-trips exactly (tested), and every tool reads
JSON. The geometric mean is the summary of ratios: an arithmetic mean lets one 11× outweigh ten 1×.

## D201. A global of the zero section carries its size, never its bytes
*2026-12-11 · `obj/assemble.sysl` · Decided (Claude, 2026-12-11, D201)*

**Decision:** `GlobalData` gains `size`; a writable global with no value and no pieces is zero
without its bytes being made, and any global whose section is the zero section drops its bytes. Every
place that measured a global by `bytes.len()` reads `size`.
**Found by** the benchmark: `trees.c`'s 48 MiB static node pool took 106 ms to compile against 3 ms
for its neighbours — `global_data` filled a buffer of the global's whole size with zeros, then scanned
it, for a section that is zero-fill and writes no bytes.
**Alternatives:** *Scan the IR value for zeros before filling* — still allocates for the common
`= {}`; *a sparse byte map* — machinery no other section needs.
**Why:** the zero section's whole point is that its size costs nothing in the file; it should cost
nothing to assemble either. A terabyte-sized zero global is a test: made, its bytes would not fit.

## D220. Variadic arguments are four target-neutral operations on the address of a `va_list`
*2026-12-11 · `ir/ops.sysl`, `interp/machine.sysl`, `legal/legalise.sysl`, `a64/rules.sysl`,
`cmit/lower_expr.sysl` · Decided (Claude, 2026-12-11, D220)*

**Question:** how the IR spells C's `<stdarg.h>`, and who owns the ABI of reading a variadic
argument.
**Decision:** four operations, each taking `%ap`, the **address** of a `va_list` the front end
allocated at the size and alignment the target's C ABI gives it: `va.start %ap` (writes; only in a
variadic function, which the verifier checks), `%v = va.arg T, %ap` (reads the next argument as a
scalar `T` and moves the list past it), `va.copy %dst, %src` and `va.end %ap`. Nothing below the
front end lowers them except the target: AArch64 Darwin selects them directly (a list is a pointer
into the caller's stack-argument area; `va.start` stores `$in + va_at`, `va.arg` loads through the
list and stores it 8 bytes on, `va.copy` copies the pointer, `va.end` is nothing). Legalisation
reads a narrow `va.arg` at its register's width and refuses one wider than a register by name. The
interpreter lays a call's extra arguments out in an area of the callee's own (Darwin's slots), which
dies with the call; `va.end` writes poison into the list, so reading an ended or never-started list
is caught. A front end reads `va_arg(ap, T)` as T's default argument promotion and converts.
**Alternatives:** *LLVM's `va_arg` instruction* — it covers only the trivial cases, so every front end
lowers `va_arg` itself, per target, which is the ABI leaking into every front end; EMIT owns the ABI
(`design.md`). *cmit lowering `stdarg` to pointer arithmetic* — Darwin-only, and the AAPCS64 and
SysV forms (a register save area, a 24- or 32-byte `va_list`) would need a second front-end path.
*The list as an SSA value* — on AAPCS64 a `va_list` is a struct in memory whose address C passes
around (`vprintf(fmt, ap)` passes it, `va_list *` reaches it); an address is what C has, and an
SSA value would need a hidden slot anyway. *An opaque `valist` IR type* — the front end must still
know its size for `sizeof(va_list)` and struct members, so the size is the target's data either
way, and memory of that size is the simplest carrier.
**Why:** the IR stays the same for every target; a new convention is a new selection (and, for
AAPCS64, a prologue that spills `x0`–`x7`/`v0`–`v7` to a save area) with no change to the IR, the
verifier, the interpreter or a front end. Not built yet: `va.arg %L, %ap into %dst` (a struct read
by `va_arg`) and a struct passed to a variadic function, which need a call's extra arguments to
carry `byval`; and a `va.arg` wider than a register.

## D240. Dynamic stack allocation keeps D68's marks, not an `alloca` scoped to a region
*2026-12-11 · `ir.md` § Memory · Decided (Claude, 2026-12-11, D240)*

**Question:** LLVM's dynamic `alloca` with `stacksave`/`stackrestore` gives storage an implicit
lifetime. EMIT has structured regions: should a dynamic allocation's life be a region's
(`%p = alloca.scoped %n { … }`, freed wherever control leaves the region), so that freeing on every
exit is the IR's job, not the front end's?
**Decision:** no. `alloca` with `stack.save`/`stack.restore` marks stays (D68). It is already better
than LLVM's at the level that matters: a mark is not a bare stack pointer but a recorded lifetime, so
every misuse is undefined behaviour the interpreter names exactly (an access after the restore, a
mark freed past, a mark from another activation), and storage never outlives the activation.
**Alternatives:** *A region-scoped `alloca`* is the cleaner form where it applies, but cmit lowers a
function with a `goto` as plain blocks (D109), and plain branches never cross a region boundary
(D19), so a `goto` out of a VLA's scope could not be written at all. C allows exactly that jump
(only a jump *into* the scope is refused, §6.8.6.1p1). A region form beside marks would be two
mechanisms for one thing, and `flatten` turns every region into blocks before selection anyway, where
it would become marks again. *Restoring by a verifier-checked pairing* (every path from a `stack.save`
reaching its function's exit through a restore) would refuse correct code: a `ret` needs no restore.
**Why:** one mechanism that serves both structured and flat front ends, with the lifetime made exact
by the semantics rather than by the syntax.

## D241. The interpreter gives a mark's addresses back when nothing made after it lives on
*2026-12-11 · `interpreter.md` § Memory · Decided (Claude, 2026-12-11, D241)*

**Decision:** when `stack.restore %m` leaves no allocation made after the mark alive, the next
allocation's address goes back to where it was before the mark was taken. Storage made and freed on
every pass of a loop lands at the same address each time, as it does on a machine.
**Alternatives:** *Fresh addresses for ever* — the interpreter's earlier rule — makes a C program that
checks its VLAs do not grow the stack (`before == after`, a common test) print a different answer
from every real compiler, and the interpreter is the reference native runs are held to (D191).
*Reusing the addresses of every dead allocation* would change heap and slot addresses as well, and
nothing asks for it.
**Why:** pointer identity is by provenance, not address (D90), so a dead allocation keeps its own:
an access through a pointer to the freed storage is still undefined behaviour, caught, even when a
live allocation now has the same address.

## D242. AArch64's dynamic stack: an inline probe loop, `x29`-relative fixed objects, and the outgoing area kept at `sp`
*2026-12-11 · `aarch64.md` § The frame · Decided (Claude, 2026-12-11, D242); supersedes D168 for `alloca`
and `stack.save`/`stack.restore`*

**Decision:**
- `alloca %n` is one pseudo-instruction, `MAlloca`: `add x16, xn, #15`, `and x16, x16, #-16`, `sub
  x17, sp, x16`, then a loop that steps `sp` down a page at a time and stores to each page before the
  next (`sub sp, sp, #4096`, `cmp sp, x17`, `b.ls`, `str xzr, [sp]`, `b`), then `mov sp, x17`, `ldr
  xzr, [sp]`, and `add xd, sp, #out`. Every allocation is probed whatever its size, `sp` stays
  16-aligned, and the result is `out` bytes above `sp`, so the outgoing argument area stays at the
  bottom of the stack, below the storage.
- `stack.save` is `mov xd, sp`, `stack.restore` is `mov sp, xn`.
- A function with an `alloca` or a restore (`Target.moves_sp`) always has a frame. The frame pass
  reaches its slots, spill slots and incoming arguments from `x29` (a new frame reference, `FrFp`),
  the outgoing area from `sp`, and its epilogue sets `sp` from `x29` (`sub sp, x29, #save-16`) before
  restoring the pairs.
- The final checker refuses an `sp`-relative address outside the outgoing area in such a function,
  an `x29`-relative one in any other, and an `alloca` whose `out` is not the area's size.
- An `alloca` aligned above 16 is refused (realignment, D72, is still not built).

**Alternatives:** *`bl ___chkstk_darwin` per allocation* — clang's choice for large static frames —
takes the size in `x15` and clobbers registers the allocator may hold live in mid-body; the inline loop
uses only `x16`/`x17`, which EMIT never allocates. *Probing only above a page* needs a compare and a
branch around the loop anyway; the loop already costs one iteration for a small size. *A base
pointer* (`x19`) is only needed with realignment; without it `x29` is a fixed distance from every
fixed object. *Moving the outgoing area into a call sequence* (`sub sp` before each call) adds two
instructions per call in every such function; reserving it under the storage costs nothing.
**Why:** a VLA is the only dynamic allocation C has, and C programs loop over them; each must be safe
against the guard page on its own, and fixed objects must not move when `sp` does.

## D250. The optimiser is an acyclic e-graph over pure operations, on the IR's effect skeleton
*2026-12-11 · `optimizer.md` § The architecture · Decided (Claude, 2026-12-11, D250)*

**Decision:** a function is optimised in a **session**: a short list of conventional skeleton passes,
then one walk in dominance order that leaves effectful operations in place and hash-conses pure ones
into a graph where every matching rule adds an alternative (a union node) instead of replacing; then a
loop phase, extraction by cost, and elaboration that places each chosen node once. It is Cranelift's
ægraph form, extended in memory (D254), scoped facts (D256), loops (D264), refinement (D251) and
selection (D258).
**Alternatives:** *A pass pipeline* (LLVM, GCC) — phase ordering answered by running InstCombine
eight times, and three copies of the simplifier (InstCombine, DAG combiner, SCEV); kept only as the
fallback (D275). *Full equality saturation* (egg) — no termination under associativity and
commutativity without limits, seconds a function, NP-hard extraction, no production compiler; ruled
out by D270's contract. *Sea of nodes* — V8 left it after ten years: effects end up pinned, the graph
is slow to walk and scheduling gives back the gains. *RVSDG as the optimiser's form* — D7 keeps the
skeleton; loop-carried values and state are already block parameters and D254's versions.
**Why:** the IR was specified with the pure/effect split this needs, so the form costs no conversion;
it is the only e-graph design with a production record at compile speeds near EMIT's; and nothing
destroyed means no order among pure rewrites.
**Revisit when:** D275's signs appear.

## D251. Unions are directed views with no union-find, so a rule need only be a refinement
*2026-12-11 · `optimizer.md` § The nodes · Decided (Claude, 2026-12-11, D251)*

**Decision:** rewriting `A` to `B` makes `union(A, B)` the value for `A`'s key only; `B`'s key still
names `B` alone. No structure merges the two classes.
**Alternatives:** *A classic e-graph with union-find and congruence closure* — every rule must then
be an equivalence, because either member may be extracted for either user; with poison most useful
rewrites (`sub x, x ⇒ 0`, widening a `poison`-mode add) are refinements, and merging them is a
miscompile. *Equivalences only* — gives up exactly the rules the overflow modes exist to enable.
**Why:** an optimiser is allowed refinement, and it is the weaker thing to prove. The cost is a
missed merge between users reaching one computation through different views; elaboration's scoped
map recovers most of it.

## D252. The e-graph is a session structure; graph regions stay unbuilt
*2026-12-11 · `optimizer.md` § The nodes; `design.md` § What EMIT takes from MLIR · Decided (Claude, 2026-12-11, D252)*

**Decision:** the e-graph is never stored in the IR. No graph region kind is added. This answers
D5's trigger ("with the first e-graph work") with "not needed by it"; the kind stays reserved.
**Alternatives:** *An e-graph in IR text, as a graph region* — union directions, scopes and facts
would need a stable textual meaning, a verifier and an interpreter, for no consumer.
**Why:** every stage boundary EMIT checks is IR or MIR; a session's graph lives between two of them.
A debugging dump needs no reader.

## D253. One engine in two places: a back session on legal IR to MIR, a mid session on IR to IR
*2026-12-11 · `optimizer.md` § Two placements of one engine · Decided (Claude, 2026-12-11, D253)*

**Decision:** legalisation stays an IR-to-IR pass (D26). The back session (`-O1`, `-O2`) runs per
function on legal IR with target-independent and target rules in one graph and extracts MIR. The mid
session (`-O2`, module phase) runs before legalisation with target-independent rules and extracts IR,
for inlining, summaries and wide integers. One rule table, one cost table.
**Alternatives:** *Legalisation as rules inside one graph* — a wide value would need a "parts"
representation and a wide division becomes a loop, a skeleton change no rule can make; it would also
give up the interpreter's check of legal IR. *One session before legalisation only* — selection could
not share the graph. *One session after legalisation only* — inlining would work on limbs and
target-shaped code.
**Why:** the phase boundary that remains is narrow (the back session re-derives alternatives from the
form it is given), and the rules that run on both sides are the same data, unlike LLVM's DAG combiner.
**Revisit when:** measured code is lost at the mid session's extraction.
**Note (2026-12-17):** the back session is built (D1250–D1254). D1250 revises the levels: the session
before legalisation runs at `-O1` too, and the back session extracts IR for selection to cover.

## D254. Memory enters the graph as versions: a derived memory SSA over partitions
*2026-12-11 · `optimizer.md` § Memory and effects · Decided (Claude, 2026-12-11, D254)*

**Decision:** the session partitions memory (non-escaping slots and globals each their own, each
alias class its own, one for the rest; capped), gives each partition versions defined by the skeleton
operations that may write it, and makes a `load` a node with its partition's version as an operand.
Redundant-load elimination, store-to-load forwarding and load hoisting then need no pass. The view is
built per session and never stored: it is D7's derived state analysis.
**Alternatives:** *Loads stay in the skeleton with a last-store analysis* (Cranelift) — four fixed
categories, no hoisting of loads. *Memory SSA stored in the IR* — every pass must update it (D7).
**Why:** it makes memory optimisations instances of the graph's two mechanisms, hashing and placement.

## D255. Loads, `trap`-mode operations, `freeze` and exposing loads are pinned nodes
*2026-12-11 · `optimizer.md` § Memory and effects · Decided (Claude, 2026-12-11, D255)*

**Decision:** a load is placed only where an original load of that address and version was
anticipated, or its address is proved dereferenceable. A `trap`-mode operation keeps its skeleton
position; a dominated duplicate takes the first's value; a proof it cannot trap gives a `poison`-mode
alternative. `freeze` merges, is placed once dominating its uses, no deeper in a loop nest, never
rematerialised. A non-pointer load keeps `exposes` until proved free of pointer fragments (D94).
**Alternatives:** *Keep all four out of the graph* — no merging of checked arithmetic or loads.
*Treat `trap`-mode operations as pure once operands are equal* — could move a trap across an
observable effect, which `ir.md` forbids.
**Why:** each rule is the IR's own statement about that operation, restated as a placement rule.

## D256. Facts are computed per node and scoped by dominance; a rewrite under a scoped fact is tagged
*2026-12-11 · `optimizer.md` § Facts · Decided (Claude, 2026-12-11, D256)*

**Decision:** known bits, ranges, not-poison, not-null, alignment and pointer base-and-offset are
computed as nodes are created. Branch conditions and `assume`s add facts to a scoped table during the
dominance-order walk. A union made using a scoped fact is entered in that scope only and tagged with
its block, above which elaboration never places it.
**Alternatives:** *Separate passes* (LLVM's LazyValueInfo, CorrelatedValuePropagation,
ConstraintElimination) — three engines with three precisions, each needing a pipeline slot. *No path
facts* (Cranelift) — bounds checks and `trap`-mode operations dominated by their own guard stay.
**Why:** the walk already carries a scoped table for hashing; path facts cost one more entry in it.

## D257. Control-flow changes are a short fixed list of skeleton passes
*2026-12-11 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-11, D257)*

**Decision:** `promote`, `sccp`, `simplify-cfg`, `rotate`, `dse`, and later `unswitch`, `unroll` and
`vectorise`, are conventional passes in a fixed order before the build; a branch on a constant is
folded during the build. The no-phase-order claim is made for pure rewrites only.
**Alternatives:** *Control flow in the graph* (RVSDG `gamma`/`theta` nodes as e-nodes, as in
equality-saturation research) — loops as nodes make the graph cyclic and saturation unbounded.
*Claim no phase ordering at all* — false, and the page should not say it.
**Why:** an acyclic graph cannot be optimistic across a back edge or copy a loop body; saying so
keeps the conventional part small and named.

## D258. Selection is extraction: one rule table, one matcher over a value view (supersedes D29)
*2026-12-11 · `optimizer.md` § Selection is extraction; `mir.md` § Selection · Decided (Claude, 2026-12-11, D258)*

**Decision:** in the back session, selection rules add machine nodes to the graph and extraction
covers the function with them, emitting MIR on virtual registers under D128's check. At `-O0` the
same matcher and table read the IR directly (one node a value, no graph). D120's keyed rule functions
are each key's fallback entry, so coverage stays total (D154). Flag setter and reader are one fused
rule. D29's trigger, an e-graph mid-end, is this design.
**Alternatives:** *Keep tree covering after the mid-end* (D28) — two cost models, cuts at every
shared value, patterns matched against one spelling. *A second, fast selector for `-O0`* — LLVM's
FastISel: a second rule set per target, undoing a row of D6. *The graph at `-O0` too* — hashing
cost for no rewrites.
**Why:** it is the measured cause 3, and it is where "optimise" and "select" stop disagreeing on cost.
**Revisit when:** D275's extraction sign appears.
**Note (2026-12-17, D1290):** built at level 0 with the hand selector kept as each operation's fallback
priced at its own cost, not at infinity, and with picks carried to selection instead of MIR emitted by
elaboration; see D1290–D1295.

## D259. Extraction is greedy over the DAG, frequency-weighted, with the target's cost
*2026-12-11 · `optimizer.md` § Extraction and elaboration · Decided (Claude, 2026-12-11, D259)*

**Decision:** node cost is the covering machine form's cost and size (D160), times the estimated
frequency of its placement; a first pass picks by tree cost and up to three more re-cost with chosen
nodes free; a value live across a call or an unused loop pays a fixed charge. Elaboration places a
node where frequency is lowest among safe points. An integer-programming extractor runs offline on
the corpus as a yardstick, its gap recorded in `bench.md`.
**Alternatives:** *Tree cost only* (Cranelift) — overcharges sharing. *ILP in the compiler* —
NP-hard, outside the contract. *A register-pressure model in extraction* — research; the allocator
decides spills, helped by D276.
**Why:** published comparisons put greedy-DAG extraction within a few percent of optimal on most
inputs; the yardstick tests that for EMIT's.

## D260. Rules are data and none is unproved; a rule fires only at widths it is proved for
*2026-12-11 · `optimizer.md` § Rules as data, proved · Decided (Claude, 2026-12-11, D260)*

**Decision:** every rewrite is a sysl data value (left pattern, right pattern, side condition over
facts). Three proof tiers: exhaustive at `i1`–`i8` in every `sysl test`; solver at 16, 32, 64 and 128
bits through `sysl prove` before a release; generic over any N for ring and lattice identities. A
rule's record lists its tiers and it fires only at those widths.
**Alternatives:** *Hand-written peepholes* — InstCombine. *Unproved rules allowed with a count* (D28
for a young target's selection) — acceptable for a fallback selector, not for rewrites that change
programs' meaning under poison. *Small-width proof taken as all-width* — false for rules whose truth
depends on width; cheap to forbid.
**Why:** a rule table that refuses unproved rules is the only form of "verified" that cannot rot.

## D261. A rule is proved as refinement under `ir.md`: UB, traps, poison and flags
*2026-12-11 · `optimizer.md` § What is proved · Decided (Claude, 2026-12-11, D261)*

**Decision:** for every input including poison: left undefined ⇒ right free; else right traps exactly
when left does; left not poison ⇒ equal values; left poison ⇒ right free; both results of a `flag`
mode compared; side conditions assumed and decidable from facts. The oracle is the interpreter's own
operation semantics.
**Alternatives:** *Equivalence* — refuses legal rules (D251). *A separate semantics for the prover*
(Alive2 beside LLVM) — two definitions to keep equal.
**Why:** one deferred-error value, modes in the operation's name and an exhaustive UB list make the
obligation short enough to state in five lines, which LLVM's never was.

## D262. Selection rules are derived from instruction semantics in four levels, never trusted
*2026-12-11 · `optimizer.md` § Rules derived from instruction semantics · Decided (Claude, 2026-12-11, D262)*

**Decision:** level 0, inversion: a form whose semantics is one pure register write is its own
pattern. Level 1, composition: fused pairs by substituting semantics and simplifying. Level 2,
parameterised idioms: target-independent rules (division by a constant) whose side condition is the
theorem's hypothesis. Level 3, offline synthesis into a checked-in table CI regenerates. Every
derived rule passes D153's and D261's checks.
**Alternatives:** *Hand-written patterns* (TableGen, ISLE) — one per spelling, per target.
*Synthesis in the compiler's build* — slow and non-deterministic solver time in every build.
*Trust the derivation* — one bug would be every target's.
**Why:** the description already holds semantics for the encoder's and interpreter's sake (D152); a
back-end author gets selection from what they had to write anyway.
**Note (2026-12-17, D1296):** level 0 is built (`backend/…/derive.sysl`), and its rules pass D153's check
in the gate (D1299). Some forms the spec listed as level 0 are not: they read the flags, compute on their
immediates, or need a width the legal graph never holds.

## D263. Promotion is EMIT's pass; cmit keeps lowering locals to slots
*2026-12-11 · `optimizer.md` § (a) Promotion · Decided (Claude, 2026-12-11, D263)*

**Decision:** `promote` does scalar replacement and SSA construction on slots at `-O1`, and again
after inlining. An unwritten range reads as `poison`; a range holding a pointer read as an integer,
or read at an incompatible type, stays in memory.
**Alternatives:** *The front end builds SSA* (Braun et al.; Go, Cranelift's builder) — does not
remove the pass: aggregates live only in memory (D9), inlining exposes new slots, each front end
would repeat it, and `-O0` debugging wants slots. *Both* — two paths to test.
**Why:** one implementation, checked once against the interpreter, for every front end.

## D264. Recurrences are facts on values; strength reduction adds alternatives
*2026-12-11 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-11, D264)*

**Decision:** "in loop L this value is `{a, +, b}`" is a fact whose `a` and `b` are graph values;
no-wrap comes from the step's mode or a range; trip counts from the exit comparison. Strength
reduction adds a loop parameter unioned with the original value; the set of induction variables is
chosen per loop by the extractor's cost function. Loops are `loop` regions, or natural loops of plain
blocks; irreducible cycles are left alone.
**Alternatives:** *A SCEV expression language* — LLVM's third simplifier, with its own cache and
invalidation. *Destructive LSR guided by a target query* — the guess D258 removes.
**Why:** the graph already is an expression language with a simplifier.

## D265. Alias analysis rests on provenance, escape, offsets, stated classes and `noalias`
*2026-12-11 · `optimizer.md` § (g); `ir.md` § Functions, globals and attributes · Decided (Claude, 2026-12-11, D265)*

**Decision:** two accesses do not alias when their base allocations differ, when one's allocation
has not escaped and the other is not derived from it, when offsets are disjoint, when their `!class`
differs, or when exactly one derives from a `noalias` parameter. The `noalias` promise is stated
exactly: during the activation, every byte written through a pointer derived from the parameter is
accessed only through pointers derived from it; read-only bytes are unconstrained. **Spec change**
to `ir.md`.
**Alternatives:** *Type-based analysis inferred by EMIT* — the IR has no source types; classes are
the front end's statement. *Heuristics over pointer shapes* (BasicAA) — needed only because LLVM's
provenance is unspecified.
**Why:** each rule is a consequence of something `ir.md` already makes undefined to violate.

## D266. Inlining is callees-first with optimised bodies, judged by trial under a growth budget
*2026-12-11 · `optimizer.md` § (e) · Decided (Claude, 2026-12-11, D266)*

**Decision:** SCCs callees-first; a callee no costlier than its call sequence, and `inline.always`,
always; at `-O2` other sites are trial-inlined into a copy, re-optimised, and ranked by cost saved
times frequency per byte added, taken from one queue until a module growth budget is spent. Trials
are limited by callee size, site heat or argument facts, and a cap per caller.
**Alternatives:** *Threshold on an estimate* (LLVM `InlineCost`) — a second model of the optimiser.
*Summaries and a queue without trials* (GCC) — the fallback (D275). *A learned policy* (MLGO) — a
client of the same interface later.
**Why:** a session costs milliseconds, so the optimiser can answer the question itself.

## D267. Two scheduling units, analyses cached by modification count, summaries as data
*2026-12-11 · `optimizer.md` § (e) · Decided (Claude, 2026-12-11, D267)*

**Decision:** the module phase schedules SCCs and the function phase functions; an analysis is a
function of a `Func`, cached with its modification count; no pass declares preserved analyses.
Interprocedural facts are summaries stored on functions: effects, parameter promises, partitions
read and written, result facts.
**Alternatives:** *Preserved-analysis sets* (both LLVM pass managers) — wrong declarations are a
standing source of stale-analysis bugs. *A CGSCC pipeline interleaving function passes* — its
invalidation rules are the complexity being avoided.
**Why:** recomputing a linear analysis is cheaper than one stale one; "one pass manager" (D6) stays.

## D268. SLP is graph rules; loop vectorisation is a skeleton pass judged by trial; both after scalar work
*2026-12-11 · `optimizer.md` § (f) · Decided (Claude, 2026-12-11, D268)*

**Decision:** as titled; vector forms are selected by D258 like any other. An independence promise
on `loop` is foreseen and left undecided until then.
**Alternatives:** *Two vectorisers with a target-query cost model* (LLVM) — the guess again. *A
polyhedral framework* — no client yet.
**Why:** packing is an equality, which is what the graph stores; widening a loop copies a body,
which is what skeleton passes do.

## D269. One frequency interface; `weights` and entry counts in the IR when profiles arrive
*2026-12-11 · `optimizer.md` § (h) · Decided (Claude, 2026-12-11, D269)*

**Decision:** every consumer reads an estimated execution count per block, computed from structure
or taken from a profile. **Proposed IR change:** `weights` on `br.if`, `switch` and `if`, and a
function entry count; instrumentation is ordinary IR.
**Alternatives:** *Metadata that passes may drop* (LLVM `!prof`) — D6's debug-information row,
repeated. *Per-pass profile plumbing* — each pass tuned separately.
**Why:** profile-guided optimisation then changes numbers and no code.

## D270. Three levels with a compile-time contract; budgets are counted, not timed
*2026-12-11 · `optimizer.md` § Opt levels · Decided (Claude, 2026-12-11, D270)*

**Decision:** `-O0` is today's pipeline, unchanged within 5%. `-O1` (skeleton passes, trivial
inlining, one back session) costs at most 2× `-O0`'s compile time; `-O2` (module phase, larger
budgets, loop-copying passes) at most 5×. Sessions cap nodes, alternatives per value, rewrite depth
and partitions; a reached cap stops rewriting only, and is reportable. Size preference changes cost
weights, not the level.
**Alternatives:** *Wall-clock budgets* — non-deterministic output. *No contract* — LLVM's `-O0`.
*More levels* — each is a test matrix column.
**Why:** on `bench.md`'s baseline the contract keeps `-O2` under clang's `-O0` compile time.

## D271. `CodegenOptions` carries the level; the optimiser is the member `opt/`; no new hooks
*2026-12-11 · `optimizer.md` § Opt levels · Decided (Claude, 2026-12-11, D271)*

**Decision:** `CodegenOptions` gains `opt: OptLevel` (default `O0`), `prefer: Speed | Size` and an
optional profile; the `Backend` trait's methods (D186) are unchanged. `opt/` (`sh.sysl.emit.opt`) is
target-independent and reads a view of the description: rule, cost and legal tables. D158's hook
list does not grow. `--emit=ir` at a level prints the last IR-producing stage's output.
**Alternatives:** *An optimiser per target member* — duplication. *A `TargetTransformInfo`-style
query trait* — code where data suffices, and a second cost model.
**Why:** the seam already carries options, and the description already is the target's data.

## D272. The optimiser's checks: verifiers per stage, rule proofs in CI, differential runs, class consistency, an audit, a fuzzer
*2026-12-11 · `optimizer.md` § Correctness · Decided (Claude, 2026-12-11, D272)*

**Decision:** the seven items of that section, plus the shuffled-rule-table test. Class consistency
(in test builds, every alternative of every union is run on sampled inputs through the interpreter
and must refine its partner in scope) is the session's translation validation.
**Alternatives:** *Full translation validation per compile* (an SMT query per function) — outside
the contract. *Output-only differential testing* — finds that something is wrong, not which union.
**Why:** the interpreter is the specification, and a union is the smallest unit a bug can live in.

## D273. `assume %c` is an operation
*2026-12-11 · `ir.md` § Undefined behaviour, § Operations · Decided (Claude, 2026-12-11, D273)*

**Decision:** `assume %c` takes an `i1`, has no result, is undefined behaviour when `%c` is false or
poison, stays in the skeleton to scope its fact by dominance, and is dropped at elaboration. **Spec
change:** `ir.md` names it in UB item 7 and gave it no row.
**Alternatives:** *`if not %c { unreachable }`* — works, but adds control flow the optimiser must
then remove. *An attribute on a value* — a fact has a scope; an attribute has none.
**Why:** D256 needs a front end's facts to enter the same scoped table as branch conditions.

## D274. The order of work: promote, graph core, loops, selection by extraction, inlining, vectorisation
*2026-12-11 · `optimizer.md` § The inventory · Decided (Claude, 2026-12-11, D274)*

**Decision:** the order (a)–(h) of that section, each landing with its measured number against
`bench.md`'s 3.84× of clang `-O2`: ≤ 2.5× after promotion, ≤ 2.0× after the core, ≤ 1.7× after
loops, ≤ 1.5× and size ≤ 1.1× after selection by extraction, ≤ 1.3× after inlining, ≤ 1.1× after
vectorisation.
**Alternatives:** *Selection first* — cause 3 is real but third, and derived rules need the
description's migration. *Inlining early* — the kernels are not call-bound.
**Why:** the order of the measured causes.

## D275. Each risk's fallback reuses the skeleton, the analyses and the rule table
*2026-12-11 · `optimizer.md` § Risks · Decided (Claude, 2026-12-11, D275)*

**Decision:** the table of that section: conventional LSR/LICM and GVN-PRE as skeleton passes; tree
covering (D28) for selection; one alternative per value as the compile-time escape; summary-based
inlining; hand-written proved rules beside derived ones.
**Alternatives:** *No stated fallback* — a design whose central bet cannot fail gracefully.
**Why:** the bet on the e-graph is strong for straight-line code and unproven for loops; the design
should survive losing the second.

## D276. A MIR value may carry a rematerialisation recipe
*2026-12-11 · `optimizer.md` § Extraction and elaboration; `mir.md` § SSA in MIR · Decided (Claude, 2026-12-11, D276)*

**Decision:** an elaborated pure value keeps its node and operands; the allocator may recompute it
at a use instead of spilling. `freeze` never has one. **Proposed change** to `mir.md`.
**Alternatives:** *The allocator rediscovers rematerialisable values* — it sees instructions, not
purity. *Limit hoisting instead* — gives up LICM's gains to avoid its one cost.
**Why:** hoisting lengthens live ranges; the session knows which of them are cheap to redo.

## D280. The optimiser's analyses run on one flow graph of block segments, regions included
*2026-12-11 · `optimizer.md` § (a) Promotion · Decided (Claude, 2026-12-11, D280)*

**Question:** dominators and loops are defined on a graph, but a function is plain blocks *and*
structured regions, and `optimizer.md` did not say what the graph's nodes are.
**Decision:** a node is a **segment** of a block: a run of operations ended by a structured
operation or by the terminator. An `if` goes to its arms (and to its continuation when it has no
`else`), `loop` and `block` to their entry, `yield` and `break` to the continuation of the operation
they leave, `continue` to the loop's entry. Dominators (Cooper–Harvey–Kennedy), frontiers and the
loop forest are written once over this graph, and a `loop` region and a cycle of plain blocks are
the same thing to them.
**Alternatives:** *Flatten first, optimise a plain CFG* — throws away the structure the later loop
passes and WebAssembly-like targets want, and `--emit-ir -O1` would no longer read like the source.
*A hierarchical analysis per region* — every analysis written twice, with a seam at each boundary.
*Reuse the back end's `Cfg`* (`backend/cfg.sysl`) — it is over flat MIR blocks and cannot see a region.
**Why:** one graph makes every textbook algorithm apply unchanged, and the mapping back to structure
is small: a parameter at a continuation is a result of the operation, one at a loop's entry is a
`loop` parameter.

## D281. The modification count is the pass manager's, and moves when a pass replaces a function
*2026-12-11 · `optimizer.md` § (e) · Decided (Claude, 2026-12-11, D281)*

**Question:** D267 caches an analysis with "the function's modification count", but a `Func` is
append-only arenas and every pass (legalise, flatten) writes a new function.
**Decision:** the `Manager` holds one count per function. A pass answers a new function or none; the
manager stores a new one and moves the count; an analysis is recomputed when its recorded count
differs. `Func` gains no field.
**Alternatives:** *A counter in `Func` bumped by every mutator* — the mutators only append, and a
rewritten function is a new object whose counter would restart. *Compare function identity* — two
rewrites could reuse an address.
**Why:** it is D267's rule with the count where the replacement happens; a pass still declares nothing.

## D282. The loop forest is natural loops; a cycle with two entries is listed, not made a loop
*2026-12-11 · `optimizer.md` § (a) · Decided (Claude, 2026-12-11, D282)*

**Decision:** a loop is a head with the nodes that reach one of its back edges (edges whose target
dominates their source); back edges to one head make one loop; loops nest by containment. A
retreating edge whose target does not dominate its source is recorded in `irreducible` and makes no
loop.
**Alternatives:** *Havlak's or Ramalingam's forests*, which give irreducible cycles a loop with
several entries — every client then needs a multi-entry case. *Node splitting* to make the graph
reducible — code growth for input no front end here produces.
**Why:** cmit and structured front ends produce reducible flow; a loop pass that needs every cycle
to be a loop checks that the list is empty and otherwise leaves the function alone.

## D283. This landing of `promote` takes whole slots at one type; anything it does not know escapes
*2026-12-11 · `optimizer.md` § (a) Promotion · Decided (Claude, 2026-12-11, D283)*

**Decision:** a slot is promoted when every use of its `addr` is the address of a non-volatile
`load` or `store`, all at one type that fits the slot. Any other use — a call, `ptr.add`, a stored
or compared address, a block or `yield` argument, `copy`, `fill`, and every operation the pass has
no case for (`va.start`, `alloca`, whatever comes) — keeps it in memory. A function holding a
region-bearing operation the pass does not know is not touched. Scalar replacement of byte ranges
(`ptr.add` by a constant, `copy`/`fill` of a range, an integer read as a truncation) is D263's and
is built on this next.
**Alternatives:** *A list of operations that escape* — a new operation would be promoted through
by default. *All of D263 at once* — the whole-slot case is what the kernels' locals are, and it
carries the measured gain.
**Why:** the default must be the safe one, so new IR operations merge without touching this pass.

## D284. A structured operation gets a result for a slot whose value after it was made inside it
*2026-12-11 · `optimizer.md` § (a) Promotion · Decided (Claude, 2026-12-11, D284)*

**Question:** the dominance frontier places a parameter only where two values meet. `block { %n = …;
store %n, $x; yield }` has one exit, so nothing meets, yet `%n` is not visible after the block.
**Decision:** beside the frontier's parameters (pruned by liveness), the continuation of a
structured operation gets a result for a slot that is live there and whose reaching value was
stored or joined inside the operation. The check walks the dominator tree and repeats until no
continuation changes, since a new result is itself a definition. An `if` with no `else` that gains
a result gains an `else` yielding the value from before it.
**Alternatives:** *A result for every slot stored anywhere inside* — correct, and measured to add
results that carry an outer value straight through. *Let such values escape their region* — the
verifier's rule (`ir.md § Control flow`) exists so regions can be moved and copied whole.
**Why:** it is the least that keeps the region rule; `optimizer.md` said only "`loop` parameters and
`if` results" and had not met the one-exit case. **Spec change:** the sentence is added there.

## D285. `promote` writes only what a path reaches; a function with nothing to promote is not rewritten
*2026-12-11 · `optimizer.md` § (a) Promotion · Decided (Claude, 2026-12-11, D285)*

**Decision:** the rewritten function holds the blocks reachable on the flow graph, each after its
dominators; what follows a structured operation nothing falls out of becomes `unreachable`. With no
promotable slot the function is left exactly as it was.
**Alternatives:** *Keep unreached code* — it has no dominator to take a slot's value from, so each
load there needs a made-up value. *Always rewrite* — a pass that changes nothing would still move
the modification count and reorder blocks.
**Why:** unreached code cannot run, legalisation and flattening already drop it, and "unchanged
means untouched" keeps the analyses cached.

## D286. One pipeline stage per optimiser pass; `-O2` is `-O1` until its passes exist; `-Os` waits
*2026-12-11 · `optimizer.md` § Opt levels · Decided (Claude, 2026-12-11, D286)*

**Decision:** `optimise(m, level, after)` calls `after(pass)` when each pass is done; the AArch64
pipeline maps the pass to a `Stage` (`StPromoted`), so the tamper hook and the verifier see it
(D272 (1)). `OptLevel` lives in `opt/` and `backend/` imports it for `CodegenOptions.opt`. `-O2`
runs `-O1`'s passes. `CodegenOptions.prefer` and `.profile`, and cmit's `-Os`, are not added until
something reads them; `-Os` is refused as an unknown level.
**Alternatives:** *A field nothing reads* — untestable, and a flag that silently does nothing.
*One stage for the whole optimiser* — a checker's refusal would not name the pass.
**Why:** every option has a test that can fail. **Spec change:** `optimizer.md § Opt levels` says so.

## D300. The interpreter's floats: IEEE bits in the integer words, with a float mark
*2026-12-11 · `interpreter.md` § Values · Decided (Claude, 2026-12-11, D300)*

**Question:** how does the interpreter hold an `f32` or an `f64`?
**Decision:** as its IEEE bits in the words an integer of that width uses, with the poison flag and
one more flag saying it is a float. Loads, stores, `select`, `freeze`, block arguments, calls and
`bitcast` therefore move a float without looking at it, and a NaN's payload cannot change by being
held. A float is written as the IR's constant syntax writes one (`f64 0.5`, `f32 0x7fc00000`).
**Alternatives:** *A host `f64` per value* — a signalling NaN is quietened by some host moves, and
`f32` would be held in the wrong precision. *A separate value type* — every operation that only
moves a value would grow a second arm.
**Why:** the spec's rule that non-arithmetic operations keep a payload exactly (D1) becomes true by
construction rather than by care.

## D301. Rounding operations are the host's own; `itof` and `ftoi` are computed on the bits
*2026-12-11 · `interpreter.md` § Values · Decided (Claude, 2026-12-11, D301)*

**Question:** what computes a float result?
**Decision:** `fadd`, `fsub`, `fmul`, `fdiv`, `fsqrt`, `fma` and `ftrunc` run as sysl's `f32` and
`f64` arithmetic, each in its own format (never an `f32` operation in `f64`), so the result is the
correctly rounded one the machine gives. `frem`, `fext`, the comparisons and the four
minimum/maximum operations are exact and are also the host's or plain bit tests. `itof` and `ftoi`
are written out on the bits — find the top bit, round to nearest even with a sticky bit; shift the
significand and compare lengths — because their integer is of any width.
**Alternatives:** *A software float for everything* — needed for directed rounding and for `f16`,
`bf16` and `f128` (D303, D304), and a second implementation to prove against the first for no gain
at `rne`. *Convert wide integers through sysl's own `iN` conversions* — the width is a run-time
number here, not a type.
**Why:** IEEE 754 fixes these results to the bit, so the host's unit is an oracle, not an
approximation; the two conversions are short enough to check by hand and by their boundary tests.

## D302. An arithmetic NaN result is the canonical quiet NaN; `--nan=random` waits
*2026-12-11 · `interpreter.md` § What a comparison checks · Decided (Claude, 2026-12-11, D302)*

**Question:** which of the quiet NaNs D1 allows does the interpreter give?
**Decision:** always the canonical one (positive, only the quiet bit), for every arithmetic
operation: the four basic ones, `frem`, `fsqrt`, `fma`, `fext`, `ftrunc`, and `fmin`/`fmax` and
`fminnum`/`fmaxnum` when they give a NaN. The host's NaN (the first operand's, quietened) is
replaced, so a run does not depend on the machine the interpreter runs on. The seeded random NaN of
`--nan=random` is not built: it needs a field in `Options`, which every front end constructs.
**Alternatives:** *Keep the host's NaN* — makes the reference depend on the host's architecture.
**Why:** a reference has one answer per input; a differential run against native code compares
NaN results as a set (any quiet NaN), which is `interpreter.md`'s rule already.
**Note (2026-12-17, D1432):** a single run still gives the canonical NaN; enumeration gives the rest of
the set (the canonical NaN and each NaN operand's payload, either sign), so `--nan=random` is no longer
needed and is not built.

## D303. Only `rne` rounds in the interpreter; `dyn` and `observe` run in the default environment
*2026-12-11 · `ir.md` § Floating point; `interpreter.md` § Values · Decided (Claude, 2026-12-11, D303)*

**Question:** what does the interpreter do with an operation's rounding mode and exception mode?
**Decision:** the mode is data on the operation and is read per operation; there is no global
state. An operation that rounds (`fadd`, `fsub`, `fmul`, `fdiv`, `fsqrt`, `fma`, `ftrunc`, `itof`)
runs in `rne`, and in `dyn` because no operation or host function of the interpreter changes the
dynamic mode, so it is always the default. In `rtz`, `rup`, `rdn` or `rna` it is refused by name
(`` `fadd.rtz` is not interpreted: the interpreter rounds to nearest, ties to even ``). An exact
operation runs in every mode. `observe` computes the same value: the flags it would write have no
reader in the interpreter.
**Alternatives:** *Change the host's rounding mode around each operation* — global state in the
interpreter's own process, and `rna` does not exist in hardware. *Derive directed results from the
`rne` result and an error-free transformation* — exact for most inputs but wrong at underflow
without more care than this item has; it is the route to take when the modes are built.
**Why:** a refusal by name is safe; a silently wrong rounding in the reference is the worst
failure a reference can have.

*Superseded by D542 (every mode, the environment as machine state) and D544 (`rna`).*

## D304. `f16`, `bf16` and `f128` are not interpreted
*2026-12-11 · `interpreter.md` § Values · Decided (Claude, 2026-12-11, D304)*

**Question:** which float formats does the interpreter run?
**Decision:** `f32` and `f64`. A value of `f16`, `bf16` or `f128` keeps width 0 (D82), so an
operation reading one is refused by name, and an operation that would make one (`fext`, `ftrunc`,
`itof`, `bitcast`, `load`) is refused as `` `fext` to f128 is not interpreted yet ``.
**Alternatives:** *Run them on sysl's own `f16`, `bf16` and `f128`* — possible, but `fma` at
`f16` through `f32` rounds twice, and no back end runs them yet to compare with.
**Why:** the formats arrive with the first target that needs them, with their own boundary tests.

## D305. `frem` is the truncated remainder
*2026-12-11 · `ir.md` § Floating point · Decided (Claude, 2026-12-11, D305)*

**Question:** `frem` was listed and never defined: IEEE 754's `remainder` (quotient rounded to
nearest) or C's `fmod` (quotient truncated)?
**Decision:** `fmod`: the result has the dividend's sign and a magnitude below the divisor's, and
is always exact, so `frem` does not read its rounding mode. `x frem 0` and `∞ frem y` are NaN;
`x frem ∞` is `x`.
**Alternatives:** *IEEE `remainder`* — what no source language's `%` means; it can be added as an
operation of its own.
**Why:** matching LLVM is right here because every front end's `%` on floats is `fmod`.

## D306. `ftoi` truncates toward zero whatever its mode; out of range is judged on the truncation
*2026-12-11 · `ir.md` § Floating point · Decided (Claude, 2026-12-11, D306)*

**Question:** which values are in range for `ftoi`, and does its rounding mode apply?
**Decision:** `ftoi` truncates toward zero and ignores its environment's rounding mode. A value is
in range when its truncation is a value of the integer type, so `-0.5` is in range for `ftoi.u`
(0), `-2147483648.5` for `ftoi.s` to `i32`, and `255.9` for `ftoi.u` to `i8`; NaN and the
infinities never are. Out of range, `sat` gives the nearest end (0 for a NaN), `poison` gives
poison, and `trap` traps with the kind `conversion`. A poison operand in `trap` mode is undefined
behaviour item 8, as for every `trap` mode (D87).
**Alternatives:** *Round by the mode* — a rounding conversion is a different instruction on every
target and a different function in every language; it belongs in an operation of its own
(`fround` then `ftoi`). *LLVM's `fptosi`* — poison only, so a front end wanting Rust's or Java's
saturation writes three compares and two selects that the back end must recognise again.
**Why:** the three modes are the three behaviours languages specify (saturate, check, assume), and
AArch64's `fcvtzs` is exactly `sat`.

## D307. `nnan` and `ninf` are checked on every float operand and on a float result
*2026-12-11 · `ir.md` § Floating point · Decided (Claude, 2026-12-11, D307)*

**Question:** which operations do the assumptions apply to?
**Decision:** every float operation, `fneg`, `fabs`, the comparisons and the conversions included:
a float operand that breaks the assumption, or a float result that does, makes the result poison
(an `i1` for `fcmp`, the integer for `ftoi` — in every `ftoi` mode, `trap` included, since the
assumption speaks before the conversion does). `nsz` and the four permissions change nothing the
interpreter computes: it gives the IEEE zero, which is one of the results `nsz` allows.
**Why:** one rule for every operation; an assumption that exempted some would have to list them.

## D308. What remains refused for floats below the interpreter
*2026-12-11 · `aarch64.md`; `mir.md` · Decided (Claude, 2026-12-11, D308)*

**Decision:** legalisation, selection and the AArch64 back end still refuse floating point by
name; their refusals are unchanged by the interpreter's work and are the next item's list.
**Why:** the interpreter is the reference every later stage is compared with, so it lands first
and alone.
**Superseded in part (2026-12-12, D360):** legalisation no longer refuses `f32` and `f64`. Selection
and the AArch64 back end still do, by name.
**Superseded (2026-12-12, D362–D372):** selection and the AArch64 back end compute `f32` and `f64`;
what they still refuse is a struct holding floats at a boundary and a directed rounding mode.

## D320. cmit gives each variable-length array a mark of its own, and restores on every edge out of its scope
*2026-12-11 · `cmit.md` § Variable-length arrays · Decided (Claude, 2026-12-11, D320)*

**Decision:** a VLA's declaration is `stack.save`, then `alloca`. Lowering keeps the marks of the
arrays in scope, outermost first. Each edge that leaves scopes restores the mark of the outermost
array it leaves, which frees the inner ones too: the end of a compound statement or of a `for`,
`break` and `continue` (to the depth the loop or `switch` was entered at), and a `goto` (to the depth
at its label, which a scan of the body records before lowering, since a label may follow its
`goto`). A `return` restores nothing. This refines D65, which put one pair around the block.
**Alternatives:** *One mark per block, at its first VLA* (D65's wording, and what clang's scope
cleanups amount to) is wrong for a `goto` back to a label that follows one array and precedes
another: C ends the second array's life there (§6.2.4p7) and the first's not, and a block mark can
only free both or neither — clang frees neither, so its stack grows on every pass. *Marks in slots
rather than SSA values* is not needed: no jump may enter a VLA's scope (§6.8.6.1, §6.8.4.2, which the
checker enforces), so a declaration dominates every point of its scope, in plain blocks too.
*The checker's `label_vms`/`goto_vms`* count every variably modified identifier, typedefs and
pointers too, and are per function while checking; lowering wants only arrays that hold storage.
**Why:** a mark costs one `mov` from `sp`, and with one per array every C lifetime is exact, which
the interpreter checks.

## D321. A VLA size is evaluated once into a slot, as a `size_t` count, and every size is computed from the counts
*2026-12-11 · `cmit.md` § Variable-length arrays · Decided (Claude, 2026-12-11, D321)*

**Decision:** each size expression of a variably modified type is evaluated once, converted to
`size_t` and stored in a slot of its own (`$vla`, `$vla.1`, …): at the declaration or typedef that
writes it, in the order written; on entry for a parameter's, after every parameter is stored; with
the cast or `sizeof` for a type name's. `sizeof`, indexing, pointer `+ - ++ -- += -=` and pointer
difference over such a type load the counts and multiply. `sizeof` evaluates its operand exactly
when the operand's type is a variable-length array; `sizeof(short (*)[n++])`, a pointer type, is a
constant and evaluates nothing, as clang reads it. The outermost array of a parameter is a pointer,
so its size is not evaluated. A slot read before any evaluation wrote it is poison.
**Alternatives:** *The count as an SSA value* fails dominance where a conditional's composite type
names the size its other arm evaluated. *The byte size of each array type in the slot* saves a
multiply per use, but the sizes of one declarator are written outermost first and an outer array's
byte size needs the inner ones evaluated before it; promotion and the optimiser fold the products.
**Why:** it is the storage rule every other local follows (D263), so nothing new is needed
downstream.

## D322. A VLA size that is not greater than zero: `-fcheck` traps; otherwise zero is an empty array and a negative size wraps
*2026-12-11 · `cmit.md` § Variable-length arrays · Decided (Claude, 2026-12-11, D322)*

**Decision:** C leaves a size that is not greater than zero undefined (§6.7.6.2p5). Under `-fcheck`
every evaluated size is tested where it is written and traps when it is zero or negative. Without
`-fcheck` the size is converted to `size_t` unchecked: zero gives `alloca` of no bytes, which the IR
defines (an allocation with an address and no storage), and `sizeof` 0; a negative size becomes a
huge count, whose `alloca` exhausts the stack — the interpreter's memory limit, a fault natively.
`-fcheck` also checks an index into a VLA against its evaluated count, as D48 does for a constant
length.
**Alternatives:** *Poison for a non-positive size* in plain mode needs a compare and a select at
every declaration to reach an outcome no program may rely on anyway. *Trapping only on negative
sizes* would let a zero-size array through the mode whose purpose is to catch what C forbids;
UBSan's `vla-bound` draws the same line.
**Why:** none of the ported programs declares an empty array; the plain mode costs nothing and the
checked mode reports the C rule.

## D323. The interpreter gives a returned call's addresses back when nothing it made lives on
*2026-12-11 · `ir.md` § Memory; `interpreter.md` § Memory · Decided (Claude, 2026-12-11, D323)*

**Decision:** when a call returns and no allocation made since it began is alive — its slots,
`alloca`s and marks are dead, and it left nothing on the heap — the next allocation's address goes
back to where it was when the call began. This extends D241 from `stack.restore` to `ret`.
**Alternatives:** *Leaving it* makes `before == after` around a call print 0 in the interpreter and
1 on every machine, and a native run is held to the interpreter's output (D191): a C program that
checks a VLA inside a called function did not grow the stack could not be tested.
**Why:** the same as D241: identity is by provenance, so the dead frame's storage is still caught.

## D340. `opt` depends on `interp`: folding and every rule's proof use the interpreter's `eval_int`
*2026-12-11 · `optimizer.md` § (b) · Decided (Claude, 2026-12-11, D340)*

**Decision:** the optimiser imports the reference interpreter. An operation over integer constants
is folded by calling `eval_int`, at every width, and is not a rule; the exhaustive prover evaluates
both sides of a rule through the same function.
**Alternatives:** *A folder of the optimiser's own* — a second definition of each operation, which
is how a folder and an interpreter come to disagree (LLVM's `ConstantFold` against its
`ExecutionEngine`). *Move `eval_int` into `ir/`* — possible later; the dependency is one line either
way and `interp` needs only `ir`.
**Why:** one definition of what `div.s.poison` of constants is.

## D341. This landing's graph holds pure one-result operations; facts and partitions of memory wait
*2026-12-11 · `optimizer.md` § (b) · Decided (Claude, 2026-12-11, D341)*

**Decision:** a node is an operation with no effect, one result and no region, of a kind listed in
`graph_kind`. Everything else is skeleton and its results are leaves: stores and calls, `flag` modes
(two results), and any operation added to the IR that the list does not name. Loads, `trap` modes
and `freeze` are skeleton too, pinned as D348 says. Facts (D256) are not computed, so the only side
conditions are over matched constants and types. A float operation is a node unless its rounding
mode is `dyn`, which reads state a call may change; no rule names a float operation.
**Alternatives:** *Everything in § The architecture at once* — scoped facts and alias partitions are
each a design's worth of tests; the core is measured first, as (b) itself says of selection.
**Why:** each part left out is sound to leave out: a leaf is the most conservative thing a value
can be. **Spec change:** `optimizer.md § (b)` lists what is built and what is not.

## D342. Rules are one term language; conditions are terms that fold to `i1 1`; types are slots
*2026-12-11 · `optimizer.md` § Rules as data · Decided (Claude, 2026-12-11, D342)*

**Decision:** a `Rule` is a left `Term`, a right `Term` and conditions. A term is a variable, a
constant variable, a literal or an operation. A computed constant (`log2 C`, `C + D`, `C − 1`) is
written as an operation over constant variables (`ctz C`, `add.wrap C, D`) and folds when the
replacement is built; a condition on constants (`is_pow2 C`) is a term that must fold to `i1 1`
(`cmp.eq (popcnt C), 1`). The type an `ext` or `trunc` names is a numbered slot, with conditions
"narrower than" and "same as" between slots.
**Alternatives:** *A table of named helper functions* (`log2`, `is_pow2`) — each a second definition
the prover would have to trust. *Hand-written matchers* — D260 forbids them.
**Why:** the session and the prover then read exactly the same data, and the only semantics either
uses is the interpreter's.

## D343. A rule fires where every type it touches is proved: within the exhaustive tier, or all at solver widths
*2026-12-11 · `optimizer.md` § What is proved · Decided (Claude, 2026-12-11, D343)*

**Decision:** `prove(rule)` checks refinement at every assignment from `i1` to `i8` (`i4` with three
variables), poison included, in every `sysl test`. `Rule.solver` is the widest solver width the rule
is proved at (D347). A match fires when the type of the root, of every variable and of every `ext`
or `trunc` in it is an integer, and either all are within the exhaustive tier or all are solver
widths up to the rule's. Folding, hash-consing and placement are not rules and work at every width.
**Alternatives:** *Fire at 32 and 64 bits on the strength of the small widths* — the page forbids
it, rightly. *Mix the tiers in one match* (`i3` extended to `i32`) — no proof was run at that pair.
**Why:** the proof and the use cannot drift apart.

## D344. Extraction counts one a node, a constant nothing, and a tie goes to the refinement
*2026-12-11 · `optimizer.md` § Extraction and elaboration · Decided (Claude, 2026-12-11, D344)*

**Decision:** until a session is given a target's cost table (D259), a node costs 1, a leaf and a
constant 0, and where a union's two sides cost the same the refinement is picked. Three rounds at
most, nodes already needed free from the second.
**Alternatives:** *A latency table in `opt/`* (multiply 3, divide 20) — a target's numbers in the
member that imports no target. *A tie to the original* — strength reduction would never be picked
at unit cost.
**Why:** every rule in the table moves toward a normal or a cheaper form, so its direction is the
best evidence there is when the costs say nothing.

## D345. Placement is the latest point of least loop depth; hoisting falls out, before `rotate` exists
*2026-12-11 · `optimizer.md` § Extraction and elaboration · Decided (Claude, 2026-12-11, D345)*

**Decision:** a picked node goes to one flow node: start at the nearest common dominator of its
users, walk up the dominator tree as far as the first node where its operands exist, and keep the
latest node of the least loop depth. Inside that flow node it is written just before its first user
there, or before the operation that ends the node. So a value used on two paths is written once
above them, a value used on one path sinks into it, a value made before a loop is never moved into
it, and a loop-invariant value leaves the loop. Frequency is loop depth alone until (h). A function
with a cycle that is not a natural loop (D282) is left alone, since depth says nothing there.
A value written inside a region is not seen after it, though every path to what follows a `block`
passes through the block, so "dominates" here is the flow graph's dominance *and* the user being
in the node's region or one inside it; pinned twins (D348) are held to the same.
**Alternatives:** *Cranelift's elaboration at first use in a dominator walk* — it recomputes a value
on a path through two sibling blocks. *The common dominator alone* — it sinks a value into a loop.
*Wait for `rotate`* — without a guarded preheader a value used only past the exit test is computed
once per entry to the loop where it might not have been at all; that is one pure operation per
entry, never a trap, and it buys every invariant out of every loop now.
**Why:** it is the page's own rule with the one frequency estimate that exists. **Consequence
recorded:** a pure operation that is poison where a machine would fault (`div.*.poison` by zero)
is speculated; A64's divide does not fault, and a target whose divide does must select it guarded.

## D346. A commutative node's key has a constant second, then the older operand first
*2026-12-11 · `optimizer.md` § The nodes · Decided (Claude, 2026-12-11, D346)*

**Decision:** before the hash lookup the first two operands of a commutative operation are ordered:
a constant after a value, otherwise by age. The written operation keeps that order.
**Alternatives:** *Order by age alone* — `add 40, %a` stays as written and misses a target's
immediate form. **Why:** one key for both orders, and the order selection wants.

## D347. The solver tier is z3 over SMT-LIB written from the rule data, at 1, 8, 16, 32 and 64 bits
*2026-12-12 · `optimizer.md` § What is proved · Decided (Claude, 2026-12-12, D347)*

**Decision:** `rule_queries` writes a rule, at each assignment of solver widths to its variables and
named types, as a quantifier-free bit-vector query: each term a value and a poison bit, an overflow
as "the result at twice the width is not the extension of the result". `unsat` is the proof. The
driver's tests run z3 once over every query of the table in every `sysl test` and require each rule
to be proved up to the width it records; they require z3 to refuse five wrong rules; and they run
the same queries at `i1`–`i5`, where the answer must be the interpreter's. Each rule records its
widest proved width: 64 for 86 rules, 32 for `div.u.poison x, C` and `rem.u.poison x, C` by a
power of two, which z3 does not settle at 64 bits in a minute. The widths are 1, 8, 16, 32, 64:
`i1` because every comparison and `select` has one; 128 is dropped until something proves at it.
**Alternatives:** *`sysl prove` through Why3*, as the page said — a WhyML program per rule is a
third statement of the semantics between the rule and the solver, and Why3 adds nothing to a
quantifier-free bit-vector goal. *A gate before a release only* — a rule added between releases
would fire unproved; the run costs under a minute. *A generic proof for all widths* — still wanted
for odd widths, and it does not replace this.
**Why:** the solver sees exactly the data the session matches. The encoding is a second statement
of the operations, so it is tested against the first. **Costs:** `sysl test` of `driver` needs
`z3` on `PATH` and fails without it. **Spec change:** `optimizer.md § What is proved`.

## D348. Pinned operations are twins by dominance; memory has one partition and a version per straight path
*2026-12-12 · `optimizer.md` § Memory and effects · Decided (Claude, 2026-12-12, D348)*

**Decision:** loads, `trap`-mode operations and `freeze` stay in the skeleton at their own place
(D255). The build keeps, per key, the last such operation met — its **site**. A later operation of
the same key whose site's flow node dominates it is not written and takes the site's value. The
key of a `trap`-mode operation is its operation and operands; of a `freeze`, its operand; of a
load that is not volatile, its type, its address and the **version** of memory. There is one
partition. A version is a number: a flow node with one predecessor starts at that predecessor's
last version, any other node at a new one, and an operation that may write memory, synchronise, or
change what is exposed (a load apart) makes a new one. A store that is not volatile is then the
site of a load of its value's type at its address, at the version it made.
**Alternatives:** *Loads as free nodes with a version operand, placed by elaboration* (D254 as
written) — needs "anticipated or dereferenceable" at every candidate place; a twin by dominance
never moves a load, so it needs neither. *Version parameters where paths meet* — they find a load
that is redundant on every path into a join; that and partitions (D265) are (g)'s, and slot into
the same key.
**Why:** it is the part of D254/D255 that is right without alias analysis, and it is small: nothing
moves, so nothing can fault or trap where it did not. **Spec change:** `optimizer.md § (b)`.

## D349. The union audit runs in every checked compile; class consistency runs in the tests
*2026-12-12 · `optimizer.md` § Correctness · Decided (Claude, 2026-12-12, D349)*

**Decision:** `Session.audit` checks that every operand is older than its user, that a union joins
two values of one type, and that applying the union's rule again to the node at the bottom of its
chain gives the union's refinement. The `egraph` pass runs it before writing each function when the
pipeline verifies (`optimise_with(…, verify, …)`), and its refusal is an internal error naming the
function. `Session.consistent(n)` evaluates every union's two sides through the interpreter on `n`
sampled assignments of the integer leaves (0, 1, −1, the least value and poison among them) and is
run by the optimiser's tests on every session they build. A rule whose right side contains its own
left side cannot be audited this way and is refused by the audit; the table has none, and such a
rule can never be picked, being dearer than what it rewrites.
**Alternatives:** *Class consistency in every compile* — it runs the interpreter per union per
sample; the page puts it in a test build.
**Why:** each catches a different bug at the union where it happened: the audit a wrong
construction, consistency a wrong rule or a union seen from the wrong side.

## D360. Legalisation holds `f32` and `f64` as they are; it lowers only `frem` and the narrow conversions
*2026-12-12 · `mir.md` § Legalisation · Decided (Claude, 2026-12-12, D360)*

**Question:** what does legalisation do with floating point on a target that computes it?
**Decision:** the table lists the float widths the target computes (`LegalTable.floats`), and a
value of a listed format is legal, so float operations are copied untouched with their environment.
Three are rewritten. `frem` becomes a call of the C library's `fmod`/`fmodf` on frozen operands.
`ftoi` to an integer narrower than a register becomes the conversion to the register's width plus
the narrow limits in IR: `min`/`max` for `sat`, a re-raised `ftoi.trap` of a NaN for `trap` (judged
on a frozen value and only for a finite operand when `nnan` or `ninf` could make the wide result
poison), nothing for `poison`. `itof` from a narrow integer extends it first. `ftoi` to and `itof`
from an integer wider than a register are refused by name: they are compiler-rt routines
(`__fixdfti`, `__floattidf`) whose 128-bit halves cross the boundary a wide integer does not cross
yet.
**Alternatives:** *Leave narrow conversions to selection* — selection would need the original
narrow type after promotion has erased it, or every target would repeat the clamp. *Lower `frem`
in selection* — each target would declare the routine again; LLVM does it in its legaliser for the
same reason. *An inline `frem`* (`x − trunc(x/y)·y`) — wrong whenever the quotient does not fit the
significand; `fmod` is exact (D305). *Check the narrow `trap` range on the float* — the bounds
`−2^(m−1) − 1` are not all representable in `f32`; the integer check after conversion is exact.
**Why:** a target's selection then meets one conversion shape per register width, which is what
its instructions are (`fcvtzs` saturates at 32 and 64 bits only), and the narrow semantics are
written once, in IR, where the interpreter checks them against the original.

## D361. `f16`, `bf16` and `f128` are refused by legalisation, by name
*2026-12-12 · `mir.md` § Legalisation · Decided (Claude, 2026-12-12, D361)*

**Question:** what happens to a float format the table does not list?
**Decision:** it is refused wherever it appears — a signature, an operand, a result, a block
parameter — as `the pass legalises integers, pointers, f32 and f64; f128 is outside it`. `bf16` is
refused even by a table that listed 16 bits, since `f16` and `bf16` share a width and not a format.
`legal_errors` names a value of such a format as it names an integer the table does not hold.
**Alternatives:** *Soften `f128` now* (compiler-rt's `__addtf3` and its kin, `mir.md`'s table) —
the interpreter does not run `f128` (D304), so there would be nothing to compare the calls with.
*Promote `f16` to `f32`* — double rounding in `fma` and `fsqrt` needs its own proof.
**Why:** the same boundary as the interpreter's (D304): a format arrives everywhere at once, with
its boundary tests.

## D362. The floating-point registers are a second bank, numbered 64–95, seen as `fpr32` or `fpr64`
*2026-12-12 · `aarch64.md` § Registers; `mir.md` § SSA in MIR · Decided (Claude, 2026-12-12, D362)*

**Question:** how do `v0`–`v31` enter the register model, the shared allocator and the frame pass?
**Decision:** two register classes, `fpr32` (the `s` view) and `fpr64` (the `d` view), two views of
one register exactly as `gpr32` and `gpr64` are, replacing the single placeholder `fpr`. The
registers are a second bank of the `Target` trait. A physical register is one number whichever
file it is in: 0–30 `x0`–`x30`, 31 `sp`, 32 `xzr`, 64–95 `v0`–`v31`. A call destroys `v0`–`v7`
and `v16`–`v31`; `v8`–`v15` are callee-saved in their low 64 bits, which is all an `s` or a `d`
value holds. The allocation order puts the registers a call destroys first.
**Alternatives:** *Numbers that restart at 0 in each bank* (what the trait's words allow) — then
`MArg(r)`, `MRet`, `MCall`'s register lists, `MSaveRegs` and `Assignment.saved` would each need a
bank beside every number, in `backend/` and in every target. *One class `fpr` for both formats* —
the level checker could not tell an `fadd.s` given a `d` value from a right one, and a spill slot
would always be 8 bytes. *A class per vector width now* — nothing selects vectors yet.
**Why:** disjoint numbers made the whole change local to the A64 member: `backend/` was already
written over banks and needed no edit. Matching LLVM's separate `FPR32`/`FPR64` classes is right
because the instruction set itself distinguishes the two views in every encoding.

## D363. One machine operation per float instruction family, its format a field
*2026-12-12 · `mir.md` § The MIR data model; `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D363)*

**Question:** what are the machine operations of scalar floating point, and how is each written?
**Decision:** `MFAlu` (`fadd fsub fmul fdiv fmax fmin fmaxnm fminnm`), `MFUn` (`fneg fabs
fsqrt`), `MFMadd`, `MFCmp`, `MFCcmp`, `MFCsel`, `MFCvt`, `MIToF`, `MFToI`, `MFMovI`, `MFZero`,
`MFFromG`, `MGFromF`, each carrying its format `Fz` (`s` or `d`); a copy between two float
registers is the existing `copy`, encoded as `fmov`. In text a mnemonic names its views in the
assembler's order, result first: `fadd.d`, `scvtf.d.x` (`scvtf d0, x1`), `fcvtzs.w.s`,
`fcvt.d.s`, `fmov.x.d`. `fmov` of an immediate prints the float it encodes (`fmov.d 1.5`) and of
the zero register `fmov.d xzr`. No float operation is marked commutative: the machine's NaN
depends on operand order.
**Alternatives:** *Reuse `Sz` for the format* — `.w`/`.x` would name `s`/`d` registers wrongly in
text and in messages. *One `MOp` per mnemonic* — forty arms where thirteen do.
**Why:** the shape the integer operations already have (`MAlu(k, sz, …)`), so every pass that
matches on families gains one arm per family.

## D364. Float loads and stores are two more accesses; saves pair within a register file
*2026-12-12 · `mir.md` § The MIR data model; `aarch64.md` § The frame · Decided (Claude, 2026-12-12, D364)*

**Question:** how are floats moved to and from memory, spilled, and saved in the frame?
**Decision:** `Access` gains `AcFS` and `AcFD` — the same `ldr`/`str` instructions with the `V`
bit set — so every addressing mode, the frame pass's rewriting of slot addresses and its scratch
path serve floats unchanged; a float load carries the general width as wide as it (`SzW` for
`s`), so one operation has one spelling. A spill slot is 4 bytes for `fpr32` and 8 for `fpr64`.
The callee-saved `d8`–`d15` a function uses follow its `x` registers in the save area, 8 bytes
each, and are stored in pairs (`stp d8, d9`). A pair is two registers of one file, so where the
`x` registers end on an odd count the last `x` register and the first `d` register share 16
bytes of the area as a lone `str` each.
**Alternatives:** *Separate `MFLdr`/`MFStr` operations* — the frame pass, the final checker and
the interpreter would each match two more operations doing the same thing. *Pad the `x` registers
to an even count* — 8 bytes more of stack in half the functions that save both kinds, to save one
instruction clang does not save either. *Save 16 bytes of each `v` register* — the convention
keeps only the low 64.
**Why:** the encoding says they are one instruction with one more bit; the model follows it.

## D365. Float constants are built in registers; there is no literal pool
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D365)*

**Question:** how does a float constant reach a register?
**Decision:** +0 is `fmov d, xzr`; a constant `fmov`'s 8-bit immediate encodes (±(16…31)/16 ×
2^(−3…4)) is that `fmov`; any other is its bits built in a general register (`movz`/`movk`,
`movn`, or a logical immediate, whichever is shortest) and moved across with `fmov d, x`. A
`bitcast` of a constant is made directly in the file it ends in. `obj/` is unchanged.
**Alternatives:** *A literal pool* (`adrp` + `ldr d, [x, lo12]` from `__TEXT,__literal8`, what
clang does for most doubles) — 8 bytes of code and 8 of data against at most 20 bytes of code
here (four moves and the `fmov`; one or two moves for most constants a program writes), but it
needs a new section kind, pooling and two fixups in `obj/`, and a load whose latency exceeds the
moves' when the page is cold. *`movi`/`fmov` vector immediates* — more constants in one
instruction, once selection uses the vector forms.
**Why:** the pool is an optimisation with a measurable trade (code size against a memory
dependency); it belongs with the measurement that pays for it, after the benchmark runs floats.

## D366. The MIR interpreter gives the machine's NaNs; a float NaN result agrees with any quiet NaN
*2026-12-12 · `mir.md` § Selection; `interpreter.md` § What a comparison checks · Decided (Claude, 2026-12-12, D366)*

**Question:** the IR's interpreter answers the canonical NaN for arithmetic (D302) and the machine
answers the NaN its operands propagate. Which should the MIR interpreter compute, how does the
differential harness compare, and which rule is the better specification?
**Decision:** the MIR interpreter computes what AArch64 computes, written out (`fp.sysl`): the
first signalling NaN operand, else the first quiet one, made quiet (`FPProcessNaNs`, the addend
first for `fmadd`), and the default NaN for an invalid operation on numbers — not the host's
arithmetic, so it does not depend on the machine it runs on. The harness holds a result to the
IR's bit for bit, except that where the IR's result is a float NaN any quiet NaN of that format
agrees. What must keep a payload (`fneg`, `fabs`, `select`, a load, a `bitcast`) is tested by
returning the bits as an integer, which is compared exactly. The IR's rule — an arithmetic NaN's
sign and payload are unspecified (D1) — stays.
**Alternatives:** *Make the IR match the hardware* — `fadd` and `fmul` would stop being
commutative in the IR, and RISC-V, which always gives the canonical NaN, would pay an instruction
per operation. *Canonicalise in selected code* — a compare and a select after every operation to
agree with a choice nobody observes. *Use the host's arithmetic for NaNs in the MIR interpreter*
— right on this machine and wrong the day the tests run on x86.
**Why:** D1 is the better specification; a reference picks one of the allowed answers and the
comparison says which answers are allowed.

## D367. Every float predicate is one condition; `one` and `ueq` take a conditional compare
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D367)*

**Question:** `fcmp` sets four flag patterns and twelve of the fourteen predicates are a condition
on them; `one` (less or greater) and `ueq` (equal or unordered) are not. How are those selected?
**Decision:** `fcmp a, b` then `fccmp a, b, #0100, vc`: where the operands are ordered the second
compares them again, and where they are not it sets Z alone, after which `ne` is `one` and `eq`
is `ueq`. So every predicate yields exactly one condition, and a `cset`, a `csel`/`fcsel` or a
`b.cond` follows as for an integer comparison. The conditions: `oeq` eq, `olt` mi, `ole` ls,
`ogt` gt, `oge` ge, `ord` vc, `uno` vs, `une` ne, `ult` lt, `ule` le, `ugt` hi, `uge` pl.
**Alternatives:** *Two conditions* (LLVM: `b.mi` then `b.gt`; `cset` then `csinc`) — a branch on
`one` becomes two branches and a split block, and the flags would have to live across the block
boundary, which MIR's flags rule forbids (a reader's flags are set in its own block); every user
of a comparison would grow a two-condition path. *Swap operands to reach a single condition* —
no swap makes `one` or `ueq` one condition.
**Why:** one instruction more, no extra branch, and selection's users of a comparison stay
single-condition. This is better than LLVM's lowering for the branch (one predictable branch
instead of two) and equal for the value.

## D368. `fmin`/`fmax` are the instructions; `fminnum`/`fmaxnum` quiet their operands first
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D368)*

**Question:** the IR's four minimum and maximum operations are IEEE 754-2019's (D2). Which
instructions compute them exactly?
**Decision:** `fmin` and `fmax` are `minimum` and `maximum` exactly (a NaN operand gives a NaN,
−0 is below +0). `fminnm` and `fmaxnm` are the 2008 `minNum`/`maxNum`: they answer the number
beside a quiet NaN but a NaN beside a signalling one, where 2019's `minimumNumber` answers the
number. So `fminnum a, b` is `fminnm x, x` for each operand (which makes a signalling NaN quiet
and leaves every other value as it is) and then `fminnm` of the two; a constant operand that is
not a signalling NaN is not quietened.
**Alternatives:** *The bare instruction* (the nearest one) — wrong for a
signalling NaN operand, which the IR's interpreter and the tests catch. *Change the IR to the
2008 operations* — 2008's are not associative, which is why 2019 replaced them. *A compare and
select sequence* — longer, and wrong on the zeros without more.
**Why:** two cheap instructions buy the exact, associative semantics; `nnan` will let the
optimiser drop them when it reads the flag.

## D369. `ftoi`: `sat` and `poison` are `fcvtz`; `trap` checks the range with one branch
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D369)*

**Question:** how are the three modes of `ftoi` (D306) selected at 32 and 64 bits?
**Decision:** `fcvtzs`/`fcvtzu` alone for `sat` (the instruction's own behaviour) and for
`poison` (one of its allowed outcomes). `trap` first holds the value to its range: the two bounds
as constants, `fcmp x, lo`, `fccmp x, hi, #0000, gt` (or `ge`), and `b.pl` to a trap block
holding `brk 5` (kind `conversion`), then the conversion. Where the first comparison fails —
below the range, or a NaN — the `fccmp` clears N; where it holds, N says the value is below
`hi`. Unsigned, the range is above −1 and below 2^m. Signed, it is below 2^(m−1) and above
−2^(m−1) − 1 where the format holds that number (`f64` to `i32`), and at or above −2^(m−1)
everywhere else, since no float lies between the two.
**Alternatives:** *Convert, then read FPSR's invalid-operation bit* — cumulative state that must
be cleared before and read after, two system-register moves per conversion. *Two compares and
two branches* — a block more for nothing. *Convert back and compare* — wrong for every fraction.
**Why:** exact at every bound (tested at and one float past each), one branch, and no state.

## D370. The frame checker holds a function to its callee-saved registers
*2026-12-12 · `mir.md` § The verifier, for MIR · Decided (Claude, 2026-12-12, D370)*

**Question:** nothing static said a function that keeps a value in `x19` or `d8` saves and
restores it; only running final code in the MIR interpreter showed it. Should a checker?
**Decision:** yes, in the frame checker of final MIR (`final_saves`): each callee-saved register
of either file that a value lives in is stored by an `stp`/`str` of the entry block and loaded
back in every block that returns, by name (`a value lives in d8, which a callee keeps, and the
prologue does not save it`; `ret: returns without restoring d8, which the prologue saved`).
**Alternatives:** *Leave it to the interpreter* — that checks one path of one test's inputs, and
the object path does not run it.
**Why:** a clobbered callee-saved register corrupts the caller, far from the fault; it is the
kind of bug D194's checkers exist to stop at its stage.

## D371. Rounding by the mode in force: `rne` and `dyn` are selected, a directed mode is refused
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D371)*

**Question:** what does selection do with an operation's rounding mode, exception mode,
assumptions and permissions (D303, D307)?
**Decision:** what the interpreter runs is selected. An operation that rounds (`fadd`, `fsub`,
`fmul`, `fdiv`, `fsqrt`, `fma`, `ftrunc`, `itof`) is its instruction in `rne` and in `dyn`: the
instruction rounds by FPCR, which is `dyn` exactly and `rne` in a program that leaves the mode
alone. In `rtz`, `rup`, `rdn` or `rna` it is refused by name (`rounds `rtz`, and selection
computes only `rne` (to nearest, ties to even) and `dyn` (the mode in force at run time)`). An
exact operation is selected in every mode. `observe`, `nnan`, `ninf`, `nsz` and the permissions
select the same instruction.
**Alternatives:** *Set FPCR around a directed operation* — correct and slow; it is what to build
when a front end emits directed modes, with the pass that hoists the mode changes. *Treat `rne`
as "set FPCR to nearest first"* — every operation would pay for programs that change the mode,
which are rare and say `dyn`.
**Why:** the same boundary as the reference (D303), so nothing is selected that cannot be
checked against it.

*Superseded by D547 (legalisation sets a directed mode around the operation) and D548.*

## D372. Floats at Darwin's boundary: `v0`–`v7`, the stack at their own size, variadic ones in slots
*2026-12-12 · `aarch64.md` § The calling convention · Decided (Claude, 2026-12-12, D372)*

**Question:** how do `f32` and `f64` cross a `cc c` boundary?
**Decision:** as `aarch64.md` already said and clang does: in `v0`–`v7`, counted apart from the
integer registers; then on the stack at their own size and alignment (an `f32` takes 4 bytes at
4-byte alignment, Darwin's packing); a result in `v0`, several results in `v0`, `v1`, … beside
the integers' `x0`, `x1`, …; a variadic float on the stack in an 8-byte slot like every variadic
argument, read by `va.arg` straight into a float register. The back end does not widen a
variadic `f32`: C's promotion to `double` is the front end's, and an `f32` passed variadically
is stored as its 4 bytes and read as them. A struct holding floats (an HFA, or a mixed one)
stays refused. The MIR interpreter's entry places a test's arguments by the same classifier.
**Alternatives:** *Promote a variadic `f32` in selection* — the IR would then mean two things by
one type; the front end knows the callee is C.
**Why:** the convention is the platform's; the one judgement is where promotion lives.

## D380. A floating value converted to an integer that cannot hold it is poison; under `-fcheck` it traps
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D380)*

**Question:** C leaves a floating-to-integer conversion undefined when the truncated value is not
one the integer type holds, and for an infinity or a NaN (§6.3.1.4p1). The IR has `ftoi` in three
modes, `sat`, `trap` and `poison`. Which does cmit emit?
**Decision:** `ftoi.s.poison` or `ftoi.u.poison` to the integer type's own width (`i8` for a
`char`, so the range judged is the C type's), and `ftoi.….trap` under `-fcheck`, trapping at the
conversion's place. A conversion to `_Bool` is `fcmp.une` against zero and has no range. `-fwrapv`
changes nothing here: it is about integer overflow. A constant the checker folds (`(int)1e10` as an
arithmetic constant) keeps the checker's saturated value, which is one of the outcomes undefined
behaviour allows and what the machine's `fcvtzs` gives.
**Alternatives:** *`sat` always* — what AArch64's `fcvtzs` does, so the instruction would be the
whole conversion; but it would promise a value C does not, stop the optimiser from using what C
allows, and silence the interpreter on a program that relies on it, where every other undefined
arithmetic result in cmit is poison (`cmit.md` § Arithmetic). *`trap` always* — a compare and a
branch on every conversion in unchecked code. *Convert to `int` and truncate for a narrow type*,
as clang's code does — `(unsigned char)300.0` would then be 44 in the interpreter and undefined in
C; converting to the type's own width makes `-fcheck` report exactly the C rule.
**Why:** the same line as D322 and the table of § Arithmetic: undefined behaviour is poison, and
`-fcheck` turns each case into a trap at its source location.

## D381. cmit's floating operations are `rne ignore` and never `contract`; the `STDC` pragmas are dropped
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D381)*

**Question:** `cmit.md` said `#pragma STDC FENV_ACCESS ON` switches operations to `dyn observe`
and that `FP_CONTRACT ON`, the default as in clang, adds `contract`. Neither was built: the
preprocessor drops every `#pragma`. What do floating operations carry?
**Decision:** every operation cmit emits is `rne ignore` with no permission flag. `FP_CONTRACT` is
off and stays off whatever the pragma says — C lets an implementation contract or not
(§6.5p8), and the pragma only *allows* it — and `FENV_ACCESS ON` is not honoured: cmit has no
`<fenv.h>`, and a program that changes the rounding mode or reads the flags is outside what it
translates. `FLT_ROUNDS` is 1. The spec page now says this.
**Alternatives:** *`contract` by default, as clang on arm64* — the machine would fuse `a * b + c`
into `fmadd`, rounding once, while the interpreter rounds twice (a permission does not change
what it computes, `ir.md`), and every run test holds the machine to the interpreter (D191); it is
also the default that makes clang's results differ between targets and optimisation levels, which
is the kind of mistake this project is meant to avoid. *Parse the pragmas now* — the scoping
rules of §7.6.1 and §7.12.2 need the pragma to reach the parser as a token, and the interpreter
runs `dyn` and `observe` in the default environment anyway (D303), so nothing could be tested.
**Why:** one result for a C expression on every target and at every level is worth more than a
fused multiply nobody asked for; a program that wants one calls `fma`.

*Superseded in part by D550 (the pragmas are honoured), D553 (`<fenv.h>`) and D554 (`FLT_ROUNDS`);
D551 keeps `contract` off.*

## D382. `va_arg(ap, float)` reads the low four bytes of the `double` that was passed
*2026-12-12 · `cmit.md` § Functions, calls, globals · Decided (Claude, 2026-12-12, D382)*

**Question:** a `float` is passed to `...` as a `double`, so `va_arg(ap, float)` is undefined
(§7.16.1.1p2); the checker warns. cmit's rule for a promotable type is "read the promotion, take
its low bits" (D220). What are a `float`'s low bits?
**Decision:** `va.arg f64`, then `bitcast i64`, `trunc.wrap i32`, `bitcast f32`: the low four
bytes of the slot, as a `float`'s bits. That is what clang's code reads on arm64-apple-macos (the
list steps eight bytes and loads four), so the ported test prints what clang's program printed.
**Alternatives:** *Convert the `double` to `float`* (`ftrunc`) — friendlier, and b8cc's answer,
but it is not what "the promotion's low bits" means for any other type and not what the host
does. *`va.arg f32`* — would leave the slot's size to each back end.
**Why:** one rule for every promotable type, stated in IR, the same in the interpreter and on the
machine.

## D383. A NaN's sign across `float` and `double` is not promised; cmit folds the conversion to the canonical NaN
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D383)*

**Question:** `static double d = -NAN;` with a `float` NaN: clang on arm64 prints a negative NaN,
because the machine's `fcvt` keeps the sign; the IR leaves an arithmetic NaN's sign open (D1) and
the interpreter's `fext` gives the canonical one (D302). What does cmit's constant folder give, and
what do the tests hold?
**Decision:** the checker folds a conversion between the formats as the interpreter computes it:
a NaN becomes the canonical quiet NaN. Within one format nothing is converted and `fneg` flips the
sign, so `-NAN` stays negative in a `float`, and a `double` NaN in a `double` or a `long double`.
The ported test (`ff_a_nan_keeps_its_sign_where_the_format_does_not_change`) now makes its
`double`s from a `double` NaN; b8cc's program converted the `float` one, and its expected line
was what clang's `fcvt` gave.
**Alternatives:** *Fold as AArch64 does* — the folded constant would then differ from the same
conversion run in the interpreter, and from a RISC-V machine, whose `fcvt.d.s` gives the
canonical NaN. *Make the interpreter's `fext` keep the sign* — that narrows D302 for one target's
habit, and `fadd` of a NaN would still differ.
**Why:** a program that reads the sign of a NaN it converted is reading something no target
agrees on; the fold and the reference agree, and the test asserts only what is promised.

## D384. `<math.h>`'s classification macros and quiet comparisons are builtins; the infinities and the NaN are constant quotients
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D384)*

**Question:** `isnan`, `isinf`, `isfinite`, `isnormal`, `signbit`, `fpclassify` and `isgreater` …
`isunordered` must be macros that take any real floating type, examine the value in that type,
and evaluate the argument once. How does cmit's `<math.h>` define them, and `INFINITY`, `NAN` and
`HUGE_VAL`?
**Decision:** twelve builtins under clang's names — `__builtin_isnan`, `__builtin_isinf`,
`__builtin_isfinite`, `__builtin_isnormal`, `__builtin_signbit`, `__builtin_fpclassify` (clang's
six-argument form) and the six comparisons — checked by name and lowered to IR: `fcmp.uno x, x`;
`fabs` compared with the infinity (`oeq`, `one`) and with the smallest normal; the sign bit read
by `bitcast` and `cmp.slt`; `select`s for `fpclassify`; `fcmp.ogt` `oge` `olt` `ole` `one` `uno`
in the common type. A classification builtin refuses a non-floating argument in clang's words;
the header's macro passes an integer as a `double` through `_Generic`, which evaluates nothing
twice. `HUGE_VAL`, `HUGE_VALF`, `HUGE_VALL` and `INFINITY` are `1.0 / 0.0` in their types and `NAN`
is `0.0f / 0.0f`, which the checker folds to the constant. The interpreter also hosts `fabs` and
`fabsf` (the IR's `fabs`, which is libSystem's too).
**Alternatives:** *Macros over comparisons* (`((x) != (x))`) — evaluate the argument twice.
*`static inline` helpers in the header* — every program including `<math.h>` would carry them,
and a `float` routed through a `double` helper has its NaN's sign changed by `fext`.
*`__builtin_inff()` and `__builtin_nanf("")`* — more builtins for values a constant expression
already states. *Lowering `fabs`, `sqrt` and their kin as IR operations when called* — a
recognised library call is the optimiser's business (`afn`), not the front end's.
**Why:** the classification operations exist in the IR exactly (none rounds, none reads a NaN's
payload), so the macros cost one or two operations and behave the same in the interpreter and on
every target.

## D400. `rotate` is a skeleton pass before `egraph`, over `loop` regions whose test is pure
*2026-12-12 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-12, D400)*

**Question:** is rotation a pass before the session or a part of it, which loops does it take, and
what does it write?
**Decision:** a pass, `rotate`, between `promote` and `egraph`, ending its own checked stage
(`StRotated`, the IR verifier). It takes a `loop` region whose entry block starts with a **test**:
at most four operations the graph would hold (pure, one result, no region), then an `if` with no
`else` whose one block is a bare `break` of that loop. It writes the test three ways: before the
loop on the values the loop starts with (the **guard**, an `if` whose first arm yields what the
`break` carried and whose `else` holds the loop), at every `continue` on the values it carries,
and — the operations only, not the `if` — at the loop's top, for the body's own uses. A copy over
constants is folded through the interpreter (D340); a guard that folds to 0 is not written. Left
alone: a test with an effect, a loop with no reached `continue`, a test followed at once by the
`continue` (the bottom form already, so the pass is idempotent), more than sixteen copied
operations over a loop's `continue`s, and cycles of plain blocks.
**Alternatives:** *Inside the session* — the session does not change the skeleton (D257), and the
guard is a new region. *Rotate plain-block cycles too* — it needs block splitting and a new
preheader block where the structured form needs an `if`; cmit emits `loop` regions for every C loop
that is not built from `goto`, so the cases left are rare and are named. *Copy a test with effects*
(LLVM's rotation copies loads and calls, bounded by a size threshold) — sound, but a copied load
is a second pinned site for the session to merge, and no loop of the corpus needs it; it is the
natural extension. *Rotate only when the guard folds* — the loops that matter most have a variable
bound. *Leave the test's operations out of the loop's top* — they may have other users; the session
drops the unused ones for free.
**Why:** the test is evaluated on the same values in the same order, so a run is the same run,
branches on poison included, and no proof is needed beyond that reading. After it every `continue`
is dominated by "the test did not leave", and the loop's entry by the same for the first values:
those two scoped facts are the induction that gives a wrapping counter its range (D402) and an exit
its trip count (D403). What the session hoists runs only when the body does. **What it does not buy
yet:** a branch per trip. The flattened latch is a conditional branch to the `break`'s edge block
and a jump to the head; turning that into one conditional branch to the head is the back end's
block layout (an edge block with no moves is skipped), which this step does not touch.

## D401. Facts are three kinds, each with one reader: ranges, scoped truths, recurrences
*2026-12-12 · `optimizer.md` § Facts · Decided (Claude, 2026-12-12, D401)*

**Question:** § Facts lists known bits, ranges, "not poison", "not null", alignment and pointer
bases, all scoped. Step (c) needs a counter's range and a recurrence. What is built, and in what
shape, so the rest slots in?
**Decision:** a session holds, by graph value:
- a **range** — unsigned and signed bounds for integers of 64 bits or fewer, true wherever the value
  is not poison — made with the value: a constant is itself, `ext` holds what the narrower type
  holds, a union holds what both sides hold (the refinement equals the original wherever the
  original is a value);
- **scoped truths** — the build records, for each `if` and `br.if`, the condition's value in what
  each side alone reaches. `holds(cc, x, y, at)` answers whether a comparison is known in a flow
  node: by a truth on that comparison, its inverse, or either with the operands swapped (four
  hash lookups, no new node), by folding two constants, or by the two ranges. This is D256's
  "the range of `%i` narrows in that arm" kept symbolic: the bound is a value of the graph, not an
  interval, which is what a loop's limit is;
- a **recurrence** (D402).

Not built, each sound to leave out because a missing fact only loses a rewrite: known bits,
"not poison", "not null", alignment, a pointer's base and offset; `assume`; and **scoped unions**
— a rewrite that used a scoped truth and is valid only below it. No rule of the table reads a fact
yet: the facts' one reader is the loop phase, whose unions hold through the whole loop and need no
scope. `and`, shifts and `select` have no range rule; the first rule that wants one adds it.
**Alternatives:** *A lattice per value with a transfer function per operation* (LLVM's
`ConstantRange`/`KnownBits`, Cranelift's none) — the whole of it is the right end state, and this
is its first rows; building rows nothing reads would be untested design. *Intervals narrowed per
scope* (LLVM's LVI) — an interval cannot say `%i < %n`, which is the fact every loop has.
**Why:** each fact kind is general (by value, made at creation or by the build walk, queried by
flow node) and none is a side table of the loop phase, so known bits and the scoped rewrites join
by adding a field and a rule, not by redesign.

## D402. A recurrence is `{a, +, b}` in wrapping arithmetic, with "does not wrap" as two flags
*2026-12-12 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-12, D402)*

**Question:** what exactly does "in loop L this value is `{a, +, b}`" say, given poison and the
modes, and what carries it?
**Decision:** on the n-th arrival at L's head since L was entered (n from 0), **wherever the value
is not poison it is `a + n·b` modulo 2^width**, `a` and `b` being values that nothing defined in L
feeds. `nsw` adds: where it is not poison on arrival n, `a + m·b` did not wrap as signed numbers
for any m ≤ n; `nuw` the same unsigned. A value's recurrence is in the innermost loop one of its
operands has one in; the other operand must be invariant there.
- **Found** for a head parameter (a `loop` region's or a plain block's, with one way in) whose
  every way round carries one graph value that is the parameter `add`/`sub` an invariant, or a
  pointer `ptr.add` an invariant of its width. `nsw`/`nuw` come from the step's mode (`poison.s`,
  `trap.s`, `.u`, `.su`): a step that wrapped made poison or trapped. `sub` of a constant keeps
  `nsw` unless the constant is the least number, and never `nuw`.
- **From a range**, for a constant step whose mode says nothing: every way round is dominated by
  a truth that bounds the parameter (`%i < limit` and a step of 1, or a constant limit far enough
  from the type's end), or bounds what goes round *and* holds of the first value at the loop's
  entry — the induction a rotated loop's guard and latch give (D400).
- **Carried** by `add`, `sub`, `mul` by an invariant, `shl` by a constant, `ext`, `trunc` and
  `ptr.add`, their `a` and `b` built as ordinary nodes in `wrap` modes (non-`inbounds` for
  pointers), so the ordinary rules fold them. `ext.s` needs `nsw` and `ext.u` needs `nuw`: that is
  the whole of "the index's extension disappears". An offset narrower than a pointer is
  sign-extended by `ptr.add`, so it needs `nsw` too. Flags survive `add`/`sub`/`mul` in a checking
  mode where the first value is known to fit, because a recurrence is linear and so lies between
  its first value and its value on arrival n.
- `nsw` from a constant start and step that are not negative implies `nuw`.
**Alternatives:** *Recurrences in the step's own mode* (`{a, +, b}<nsw>` meaning the additions are
`poison.s`) — then the added parameter is poison where the original was merely unused, and the
union is not a refinement. *LLVM's SCEV with `<nsw>`/`<nuw>` on add recurrences* — the same
information, in a second expression language with its own simplifier and a flag semantics that
took years to pin down (flags on an AddRec are about the recurrence, flags on the IR instruction
about one execution); here the statement is one sentence about arrivals and is checked by
stepping the parameter in the interpreter (D405). *No `trunc`* — the page left it out; it is a ring
homomorphism like the others and costs four lines.
**Why:** wrapping arithmetic makes every carried recurrence true by algebra alone (the operations
are homomorphisms modulo 2^n and poison only removes obligations), so only the two extensions and
the narrow offset need an argument, and the modes supply it. **Not built:** a recurrence whose
step is computed inside the loop from invariants (it is hoisted only when written); an unsigned
count *down* (it wraps as an unsigned sum at every step, and needs a third flag); products of two
recurrences and anything of higher degree.

## D403. A trip count is the arrival an exit leaves on, as a value with a bound
*2026-12-12 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-12, D403)*

**Question:** which exits get a trip count, and in what form?
**Decision:** an **exit** is a structured `if` in the loop (and in no loop inside it) with one side
outside the loop, on a comparison of a recurrence that steps by 1 or -1 with an invariant limit.
Its **trip count** is the arrival n on which it leaves, as a graph value of the counter's type,
with a constant upper bound:
- left when the counter is no longer below the limit, step 1: `limit - start`, provided the first
  value is at most the limit at the loop's entry — known directly, or because the value one step
  back was strictly below it (the guard). The bound is the distance between the two ranges.
- the mirror for a count down by -1;
- left on equality: the distance modulo the width, with no proviso;
- "at most"/"at least" a constant is the strict form against its neighbour.

Any other test has none: a step that is not ±1, a loose test against a value (its trip count
overflows when the limit is the type's end), a `br.if` of a plain-block loop.
**Alternatives:** *A backedge-taken count for the whole loop* (SCEV) — a loop with two exits has
two counts and neither is the loop's; an exit's own count is what moving that exit's test needs.
*Counts for any constant step* — `(limit - start + step - 1) / step` is right only where the
counter does not wrap first, and the test cannot become an equality without proving it lands
exactly; the candidates are common in neither corpus.
**Why:** this is the form the one consumer needs: "on arrival n, and on none before" lets the test
be rewritten as an equality on any other recurrence (D404), and the bound says when that
recurrence cannot come round to the same value early.

## D404. The choice is per loop, greedy, over recurrences as candidates; only the chosen become parameters
*2026-12-12 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-12, D404)*

**Question:** the page adds a parameter and a union for every recurrence used in a loop and lets
extraction price them, with a per-loop search for the set. How is that built so that a counter can
die, without growing the graph by every candidate?
**Decision:** the **recurrence fact is the alternative**; a parameter exists only for a candidate
the choice takes. After a first extraction, for each loop from the innermost out:
- **cost** of the loop = one for each needed node that changes in it, plus one for each added
  parameter's step, plus one for a moved test. An address the target forms for nothing costs
  nothing: `ptr.add` used only as the address of loads and stores, with any offset (`indexed`),
  or with a value shifted by the size read (`scaled`, the shift free too when every user is such
  an address). The two flags are `Costs`, handed to the session by the target's pipeline; AArch64
  sets both, `opt`'s default is neither. (A third flag for base-plus-constant alone was built and
  removed: no loop could be made to choose differently by it.)
  A head parameter with a recurrence costs its step only while something else reads it.
- **candidates** = the loop's needed nodes with a recurrence in it (at most 24).
- **search** = greedy: try each candidate alone and with each exit's test moved to it (and a test
  moved to a parameter already taken); take the cheapest strictly cheaper reading; repeat, to at
  most four parameters and one moved test.
- **made**: a leaf for the parameter, its step `leaf + b` as a node, a union of the node with the
  leaf by `recurrence`, and the node picked as the leaf by every user (an override extraction
  reads, since users made before the phase hold the node itself and not a union). A moved test is
  `cmp.eq` (or `ne`) of the parameter with `a + trips·b`, unioned with the old condition by `exit`.
  It is made only where the step times the trip count's bound is less than the parameter's whole
  range, so it meets that value on no earlier arrival.
- **after the last extraction**, what a recurrence parameter starts as and what goes round are
  uses of the skeleton only if something else reaches the parameter; otherwise the parameter, its
  start and its step are not written (D406).

The unit-cost extractor of D344 is unchanged; the address forms enter only this choice.
**Alternatives:** *The page's form: add every alternative, let extraction pick* — per-value
extraction prices a parameter at zero (a leaf) or at its step, and in neither case sees that a
counter dies only when its last use moves; and it adds two values and two start/step nodes per
candidate to every session. *Exhaustive search over subsets* (LLVM's LSR solves a formula-cover
problem with pruning heuristics and a 65535-combination cutoff) — optimal sets for a handful of
candidates differ from greedy ones rarely, and greedy is linear in candidates per round. *Charge
register pressure* — a strict improvement of at least one operation per trip is the charge; a
parameter that only ties is not taken.
**Why:** the search is costed by one function that counts the nodes extraction would write, with
the target's address forms, so "scaled index or pointer bump" is decided by the same numbers on
every target and nothing guesses (LSR asks `TargetTransformInfo` for an addressing-mode opinion
and the expander then emits code no cost model saw). **Spec change:** `optimizer.md` § (c) said
the phase unions a parameter for every used recurrence; it now says the choice comes first.

## D405. A loop union's soundness is an induction over arrivals; it is audited by re-derivation and sampled by stepping
*2026-12-12 · `optimizer.md` § Correctness · Decided (Claude, 2026-12-12, D405)*

**Question:** the 88 rules are refinements of one node by another over the same leaves, proved
exhaustively and by the solver. A recurrence union joins a node to a *new leaf*, and an exit union
joins a test to a different test that agrees only on the arrivals the loop reaches. Neither fits
the provers. What holds them?
**Decision:**
- **The argument (recurrence union).** By D402 the node is `a + n·b` on arrival n wherever it is
  not poison. The parameter starts as `a` and each way round carries `parameter + b` in `wrap`
  mode (or non-`inbounds` `ptr.add`), so it is `a + n·b` on arrival n, by induction on n, always.
  So it refines the node at every point of the loop, on every arrival. Every propagation rule of
  D402 is a homomorphism modulo 2^n except the two extensions and the narrow offset, which use
  the flags.
- **The argument (exit union).** By D403 the old test leaves on arrival n = trips and on none
  before; the new one compares a recurrence with its value on that arrival, and by the bound of
  D404 takes that value on no earlier arrival. Arrivals after it do not happen. So on every
  arrival reached the two agree wherever the old one is not poison — and where it is poison the
  old program's branch was undefined.
- **The audit**, in every checked compile beside D349's: a union by `recurrence` must join a node
  to a parameter whose start and step are exactly what `derived` gives the node again; a union by
  `exit` must join the test to exactly what `exit_test` gives the recorded exit again. A graph
  that fails is refused with the same internal-error wording as a rule union.
- **The samples**, in the tests beside D349's class consistency: each loop parameter with a
  recurrence — the function's own and the added ones — is sampled as what it starts as, stepped
  by its own operation `k mod 4` times through the interpreter's `eval_int`, pointers as their
  addresses. An added parameter is then compared with the node it stands for on that arrival, so
  each propagation rule is run against the interpreter on values, poison included. Exit unions
  are not sampled (a sample knows nothing of which arrivals are reached); they are held by the
  audit and by the corpus, which runs every cmit test in the interpreter at `-O1`.
**Alternatives:** *Encode the induction for the solver* — a recurrence over an unbounded n is not
QF_BV; bounded unrollings prove the samples' cases again. *Translation validation of the whole
loop* (Alive2-style, with loop unrolling) — the right tool for the exit union and noted for the
fuzzer step; nothing short of it checks "agrees on reached arrivals" directly.
**Why:** the recurrence union gets a real semantic check on values through the one definition of
the operations (D340), which is what would catch a wrong propagation rule; the exit union's proof
obligations are three sentences and are recorded here.

## D406. A head parameter nothing reads is not written; the session drops it with its start and step
*2026-12-12 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-12, D406)*

**Question:** the page says the original counter dies when every use moves. A parameter is
skeleton, and D257 keeps skeleton changes out of the session. Who removes it?
**Decision:** the session, at elaboration, for head parameters **with a recurrence** only: the
parameter, the value each way in carries for it, and nothing else. Its uses by the edges into the
head are held apart as *carried* uses; after the last extraction they become real uses only if
some other use reaches the parameter. A parameter whose step is a `trap`-mode operation is read
by that operation and stays.
**Alternatives:** *A skeleton pass after the session* (dead-parameter elimination) — it needs a
second session to remove the now-dead step, or a second DCE. *Any dead parameter* — one with no
recurrence may be carried by an operation with an effect; its liveness is a dataflow problem over
the skeleton that `sccp`/`simplify-cfg` will own.
**Why:** dropping an argument list entry changes no control flow, and the session already decides
which nodes are written by reachability from uses; a carried use is the one kind of use that
should not count on its own. It is what makes the choice of D404 pay: the counter's step and the
old comparison go.

## D420. The signature a call is made at lists the arguments after its `...`
*2026-12-12 · `ir.md` § Calls; `ir/module.sysl`, `parse.sysl`, `print.sysl`, `verify.sysl`,
`interp/machine.sysl`, `legal/legalise.sysl` · Decided (Claude, 2026-12-12, D420)*

**Question:** D69 and D220 left a struct passed to a variadic function unbuilt, because "a call's
arguments after the parameters must carry `byval`". Where does an argument after the `...` keep an
attribute?
**Decision:** in the signature the call is made at. A signature may list arguments after its
`...`, each written as a parameter is — `(i32, ..., byval %pt, i32) -> i32` — and `Sig` counts how
many of its parameters those are (`extras`). Only the signature written at a `call.indirect` lists
any; a `func`'s and a `decl`'s end at the dots (the parser and the verifier refuse otherwise).
Arguments a signature does not list still follow, passed plainly by their own types, as before.
A call made at such a signature reaches a function whose signature is the part before the dots
(`Module.sig_reaches`), which is what the interpreter's check of an indirect call now asks. The
callee reads the struct with `va.arg %L, %ap into %dst` (D69, now built). A direct `call @f` is
still made at `@f`'s own signature, so a front end passing a struct after the dots writes
`call.indirect` with `@f`'s address as the callee.
**Alternatives:** *LLVM's way: attributes on each call site's arguments, in a table beside the
instruction* — a second carrier of ABI facts next to the signature, which every transform that
rebuilds a call must remember to copy, and which may contradict the callee's; a dropped `byval`
is a silent miscompile. Here an operation's payload is one `SigId`, which no pass can lose.
*A marker operation* (`%a = byval %L, %p`, usable only as a variadic argument) — a value that is
not a value: it could reach a block parameter or a store, and the interpreter and the verifier
would have to chase definitions to learn what a call passes. *A side table on the function
keyed by instruction* — lost by legalisation and the optimiser, which rebuild functions. *A
signature on every call, direct ones too* — the cleaner end state, since a call through an
unprototyped or mismatched C declaration wants it as well; it changes `OpCall` everywhere and is
left for when a second need pays for it.
**Why:** everything a target must know to place a call's arguments is in one interned value, the
verifier checks listed arguments by the rule it already has for parameters, and legalisation
makes them legal by the code that does parameters. The cost is that a direct call with a struct
after the dots is spelled indirectly (D424).

## D421. Whether a struct is a homogeneous floating aggregate is the target's classifier's to say, from the layout
*2026-12-12 · `aarch64.md` § The calling convention; `a64/abi.sysl`, `calls.sysl` · Decided
(Claude, 2026-12-12, D421)*

**Question:** a struct of one to four `float`s or `double`s travels in `v` registers on AArch64,
one mixing floats with integers in `x` registers or memory. Which layer decides which a struct
is: the front end, legalisation, or the target?
**Decision:** the target's one classifier (`classify`, D124), on the IR layout flattened as
AAPCS64 § 5.9.5 flattens it (D73): nested layouts and arrays opened to their scalars, fields at one
offset counted once (a union), an empty layout no element; homogeneous when every scalar is the
one of `f32` and `f64`, there are one to four, and they fill the layout. A front end says only
`byval %L` and `sret %L`; legalisation passes both through. Entries, calls and returns are all
selected from the boundary the classifier answers, so the two sides of a call cannot disagree,
and the classifier's answers are tested against what clang does with the same C struct.
**Alternatives:** *The front end classifies and passes each member as a scalar* (clang's way for
LLVM: `{float, float}` becomes two `float` parameters, or `[2 x float]`, per target) — the ABI
leaks into every front end, each must know every target's rules, and the all-or-nothing rule and
the bank closing need the classifier's register counts, which a front end cannot see. *A flag on
the layout* (`hfa`) — the layout already holds the facts; a flag could contradict them.
*Legalisation rewrites the signature* — it is target-neutral below the table, and the choice
between registers and the stack depends on the arguments before it.
**Why:** EMIT owns the C convention (`design.md`, D40, D220); a C front end for EMIT never
reads an ABI document.

## D422. A struct holding `f16`, `bf16`, `f128` or a vector is refused at a boundary, by the type's name
*2026-12-12 · `aarch64.md` § The calling convention; `a64/abi.sysl` · Decided (Claude,
2026-12-12, D422)*

**Question:** the classifier places `f32` and `f64` members. What of a `byval` or `sret` layout
holding another float format or a vector?
**Decision:** refused, passed or returned or read by `va.arg`, naming the layout and the first
such type it holds: ``passes `%h16` by value, and a struct holding `f16` is not placed``. The
old refusal of every struct holding floating point is gone.
**Alternatives:** *Treat such a struct as bytes* (16 or fewer in `x` registers, larger by
address) — right for a mixed struct, wrong for one that the platform's rule makes homogeneous: two
`_Float16`s travel in `h0`, `h1`, four `float` vectors in `v0`–`v3`. EMIT's code would link
against clang's and read garbage, with nothing saying so.
**Why:** a refusal that names the type costs a user one message; a silent disagreement at a
boundary costs a debugging session. The refusal goes when half floats and vectors are placed.

## D423. A struct after the `...` on Darwin: copied into the argument area, or its address there
*2026-12-12 · `aarch64.md` § The calling convention; `a64/abi.sysl`, `rules.sysl`,
`interp/machine.sysl` · Decided (Claude, 2026-12-12, D423)*

**Question:** where does AArch64 Darwin put a struct passed after the `...`, and how does
`va.arg %L, %ap into %dst` find it?
**Decision:** as clang does, each line checked in its output. On the stack, never in registers; a
homogeneous floating aggregate or any struct of 16 bytes or fewer copied into the variadic area in
a slot of its bytes rounded up to 8, aligned to 16 when the layout is aligned to more than 8; a
larger struct the address of the caller's copy, in an 8-byte slot; an empty struct no slot.
`va.arg` of a layout is selected directly (D220): load the list, round it up to 16 where the
layout asks, copy from it — or from behind the address its slot holds — and store the list moved
past the slot. The classifier and the selection of `va.arg` share the two predicates
(`va_in_place`, `va_align`), so a caller and a callee compiled by EMIT cannot differ. The IR
interpreter, which is target-neutral, copies every such struct into its variadic area itself,
whatever its size, aligned the same way: no program can tell.
**Alternatives:** *Lower `va.arg` of a struct in the front end to pointer arithmetic* — refused by
D220: it is this target's convention, and AAPCS64 proper and SysV read a register save area.
**Why:** the platform fixes the placement; ours is only that the knowledge sits in one file.

## D424. cmit lists every argument after the dots when one of them is a struct, and calls through the function's address
*2026-12-12 · `cmit.md` § Floating point; `cmit/lower_expr.sysl`, `lower.sysl` · Decided (Claude,
2026-12-12, D424)*

**Question:** how does cmit lower `v(1, c, s, x)` where `v` has a prototype ending in `...` and
`s` is a struct, and `va_arg(ap, struct p)`?
**Decision:** when a struct or union is among the arguments after the dots, the call is made at a
signature listing all of them as they are passed — each promoted scalar by its type, each struct
`byval` its layout, the address of a copy the call owns as its operand (D110) — and is a
`call.indirect` whose callee is the function's address or the pointer called through (D420). With
no struct after the dots the call is the plain one it was. `va_arg` of a struct or union is
`va.arg %L, %ap into` a temporary, which the expression names as any struct rvalue is named.
**Alternatives:** *List the arguments of every variadic call* — one spelling, but every existing
`call @printf(…)` would become indirect for nothing. *List only the structs* — the signature
lists a prefix of the arguments after the dots, so a scalar before a struct must be listed
anyway; listing all of them is the rule with no case analysis.
**Why:** the smallest change that states what C says. Its cost on AArch64 today: such a call
is `adr` and `blr`, not `bl`, since selection does not yet see that an indirect callee is a known
function; that is a selection rule to add, and nothing in the IR stands in its way.

## D440. cmit offers Annex G's imaginary types
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D440) · supersedes the refusal in D63*

**Question:** C17 makes `_Imaginary` a keyword and Annex G gives it three types. Clang and GCC
offer none, and D63 refused them. Does cmit have them?
**Decision:** yes: `float _Imaginary`, `double _Imaginary` and `long double _Imaginary`, each one
value of its real type's format, with §G.4's conversions and §G.5's operator tables — a sum of
imaginaries is imaginary, their product and quotient real, a real times an imaginary imaginary, a
real plus an imaginary complex. `I` is `_Imaginary_I` (§7.3.1p4).
**Alternatives:** *Refuse them, as clang does* — the user asked for every optional part of C17, and
without the type `x + y*I` multiplies a zero real part by `y`, so an infinite `y` puts a NaN in the
real part; clang needs `__builtin_complex` and a brace-pair extension to write `CMPLX` at all.
*Parse the type and treat it as complex with a zero real part* — the zero is exactly what Annex G's
tables exist to avoid.
**Why:** an imaginary type costs one float and a domain tag in the checker, and it makes complex
construction exact in the language itself: `CMPLX` is the standard's own expression, and the
header needs no extension.

## D441. A complex number is two SSA values, and two scalar arguments at a call; `byval` only where one register is left
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D441) · refines D60*

**Question:** D60 made a complex value a pair of SSA scalars in lowering and `struct { T, T }` in
signatures (`byval`, `sret`). The AArch64 back end does not pass a struct of floats yet. How does
a complex number cross a call?
**Decision:** a complex result is two results; a complex parameter is two parameters, the real
part first. That is exactly where AAPCS64's homogeneous-aggregate rule puts the pair — two
floating registers, or two stack slots at the parts' own size once the registers are gone — in
every case but one: when exactly one floating register is left, the convention passes the
aggregate on the stack whole and closes the bank (§6.8.2 C.2–C.3). In that case, and only then,
the parameter is `byval %complex.fN`. cmit counts the registers the earlier arguments take
(`FloatRegs`): 1 for a real or imaginary float, 2 for a complex number, a struct's or union's
floating members when it is a homogeneous aggregate of one format and at most four members, and
all that are left when such an aggregate does not fit. `Target.float_arg_regs` is the count (8 on
Darwin arm64; 0 on Bitty8, where nothing is ever passed whole).
**Alternatives:** *`byval`/`sret` always, as D60 said* — right by construction, but every complex
call on the machine would wait for the back end's aggregate support, and a result would go through
memory in the IR. *Two scalars always* — wrong in the one-register case, silently: the real part
would ride in `v7`. *A complex marker on a scalar pair in the IR signature* — a new IR concept for
one front end; D74 already found the layout sufficient.
**Why:** the pair is the aggregate wherever the convention does not look at it as a whole, so the
common case needs nothing from the back end and keeps both parts in SSA values. The cost is that
cmit knows one number about the target's convention; clang's front end knows the whole of it.
When the back end passes homogeneous aggregates the `byval` case and a struct holding a complex
number go live by themselves — their tests wait, quoting the refusal.

## D442. `z * w` and `z / w` are Annex G's algorithms, written in C and compiled into the unit
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D442) · supersedes D62 and D61's `CX_LIMITED_RANGE`*

**Question:** complex multiplication and division must give §G.5.1's infinities and zeros. D61
chose clang's shape (the product inline with a call when both parts are NaN, the quotient a call)
and D62 put the callee in libSystem for the machine and in a C copy for the interpreter. Where do
the functions live?
**Decision:** in the unit. `complex_rt.sysl` holds their C text — §G.5.1's two examples,
`__cmit_cmul` and `__cmit_cdiv`, with a `copysign`, a `logb` and a `scalbn` on the value's bits —
once for both formats; a unit that multiplies or divides complex numbers gets the functions it
called lowered into its own module as internal functions. The product stays inline with the
NaN-guarded call (D61). `#pragma STDC CX_LIMITED_RANGE` is dropped: it is a permission, and one
arithmetic for every program is worth more than the instructions it would save.
**Alternatives:** *libSystem's `__muldc3`/`__divdc3` on the machine* (D62, clang) — the interpreter
cannot run them, so the interpreter and the machine would run different code, and they do differ:
libSystem's are built with floating-point contraction and fuse `a*c + b*d`, so
`(1e300 + 1e300i) / (1e300 + 1e300i)` is `1 - 1.2e-17i` there and exactly `1 + 0i` unfused. *Host
functions in the interpreter* — a third implementation to hold equal. *Building the algorithm with
the IR builder* — some 150 operations written by hand where 60 lines of C say it. *A runtime
library (`emitrt`)* — a build, a link step and an ABI for four functions.
**Why:** the interpreter is the reference the machine is held to (D191), so both must run the same
operations; a function in the module is visible to the optimiser, inlinable, and needs nothing at
link time; and writing it in C has cmit compile its own runtime. Where cmit's quotient differs
from a clang-built program's it is by libSystem's contraction, and cmit's is the value compiler-rt's
source gives when built as written: the tests' oracle is that source built with
`-ffp-contract=off`.

## D443. `~`, `++`, `--` and the relational operators refuse a complex or imaginary operand
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D443)*

**Question:** GNU C reads `~z` as the conjugate and clang takes `z++`; ISO C has neither, and gives
`<` no meaning for a complex number. Which does cmit follow?
**Decision:** the standard: `~` needs an integer (§6.5.3.3p1), `++` and `--` a real or pointer
type (§6.5.2.4p1, §6.5.3.1p1), `< <= > >=` real operands (§6.5.8p2) — an imaginary operand is not
real either. Each is refused by name. The conjugate is `conj`, a builtin in line.
**Alternatives:** *GNU's `~`* — an operator whose meaning changes with its operand's domain, for
something `conj` says. *Ordering imaginaries by their value* — Annex G does not.
**Why:** each is a constraint, and a program that needs the extension says so in a diagnostic
rather than computing something a conforming compiler would not.

## D444. `I` is the builtin `__builtin_imaginary_i`; `CMPLX` is the standard's expression; no GNU complex extensions
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D444) · supersedes D64*

**Question:** `<complex.h>` must define `_Imaginary_I`, `_Complex_I`, `I` and `CMPLX` as constant
expressions. D64 planned GNU's `1.0iF` constants and clang's brace-pair initializer, to read the
SDK's header. What does cmit's own header use?
**Decision:** one builtin, `__builtin_imaginary_i`: a constant of type `float _Imaginary` whose
value is 1. `_Imaginary_I` is it, `I` is `_Imaginary_I`, `_Complex_I` is it cast to
`float _Complex`, and `CMPLX(x, y)` is §7.3.9.3's `((double complex)((double)(x) + _Imaginary_I *
(double)(y)))`. Lowering makes a product with the constant 1 no operation, so the expression is
the pair `(x, y)`. GNU imaginary constants, brace-pair complex initializers, `__builtin_complex`,
`__real__` and `__imag__` are not accepted.
**Alternatives:** *The `i` suffix* — in GNU C `1.0i` is complex, so with an imaginary type the same
spelling would have another type than in every other compiler. *`__builtin_complex`* — needed
only where `x + I*y` is inexact, which here it is not.
**Why:** cmit ships its own headers (D187), so nothing forces the SDK's spellings, and the
imaginary type lets the standard's text be the implementation.

## D445. A complex number after the `...` is passed, and read by `va_arg`, as the layout of its parts
*2026-12-12 · `cmit.md` § Complex numbers; `cmit/lower_expr.sysl`, `lower.sysl` · Decided (Claude, 2026-12-12, D445)*

**Question:** on Darwin a variadic complex argument goes to the stack as the aggregate it is — 16
bytes for `double _Complex`, one 8-byte slot holding both floats for `float _Complex` — and under
AAPCS64 proper it may ride in registers. Does cmit pass the parts?
**Decision:** no: it passes the aggregate, exactly as a struct after the dots (D420, D424). The call
lists every argument after the dots, a complex one `byval %complex.fN` (the address of a copy the
call owns), and goes through the function's address; `va_arg(ap, T _Complex)` is `va.arg
%complex.fN, %ap into` a temporary, whose two parts are then loaded into SSA values. The target
places the layout (D421, D423), so cmit's caller and callee and clang's agree by construction.
**Alternatives:** *Two `f64` arguments for `double _Complex`* — the right bytes on Darwin, where
each takes a slot, and wrong under AAPCS64 proper. *A `float _Complex` packed into an `i64`* — a
front end forging a slot's bytes. *Refuse it until the IR could say it* — what this entry first
decided, while the variable part's arguments were scalars only.
**Why:** the IR's signature is written in C terms so that the target lays it out (D40); encoding
Darwin's stack in the front end would have to be undone for the next target. An imaginary value is
a scalar and passes as one.

## D446. The checker folds complex constants with the steps lowering emits
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D446)*

**Question:** a static initializer of complex type is an arithmetic constant expression (§6.6p8).
How is `(1 + 2*I) / (3 - 4*I)` evaluated at compile time?
**Decision:** `check_complex.sysl` folds `+ - * /` over the operands' domains exactly as
`lower_complex.sysl` emits them: each step rounded in the operands' format, a real or imaginary
operand supplying one part, and §G.5.1's product and quotient in sysl with `sysl.math`'s `ilogb`
and `scalbln`. A constant carries its real part and, when its type is complex, its imaginary part.
**Alternatives:** *Fold only `+` and `-`* — a quotient could not initialize a static object.
*Run the C helper in the interpreter at compile time* — the checker would depend on lowering.
**Why:** a constant must equal what the program would compute (D191's rule, at compile time), so
the folder mirrors the lowering; tests print both for the same expressions, special values
included.

## D447. A `float _Imaginary` argument is promoted to `double _Imaginary`
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D447)*

**Question:** the default argument promotions name `float` (§6.5.2.2p6); Annex G does not say what
a `float _Imaginary` becomes in a variadic call or a call without a prototype.
**Decision:** a `double _Imaginary`, and `va_arg(ap, float _Imaginary)` draws clang's
promotable-type warning. A `float _Complex` is not promoted (the paragraph does not name it, and
its ABI is its own).
**Alternatives:** *No promotion* — a `float` in the variable part, which no convention has.
**Why:** an imaginary value travels as its one float does, and a `float` there travels as a
`double`.

## D448. `<tgmath.h>` is generic selections; an imaginary argument counts as complex
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D448)*

**Question:** §7.25's sixty macros choose a function by their arguments' types. How does cmit's
header choose, and what of §G.7's rules for imaginary arguments?
**Decision:** each macro is a `_Generic` over the sum of a typed zero for each generic argument
(`__cmit_tg`): the usual arithmetic conversions of the zeros give §7.25p3's type — `float` only
when every argument is, `double` for an integer, complex when any is. An imaginary argument's zero
is the complex one of its real type, so `cos(I * y)` calls `ccos`.
**Alternatives:** *A compiler builtin per macro* (GCC's `__builtin_tgmath`) — sixty names in the
compiler for what C11 can say. *§G.7's table* (`cos` of an imaginary is the real `cosh`) — a second
selection per macro for a result that differs only in type.
**Why:** `_Generic` is the feature C11 added for this; the value is right, and Annex G is not
claimed (D449).

## D449. `__STDC_IEC_559_COMPLEX__` is not defined; `__STDC_NO_COMPLEX__` is gone
*2026-12-12 · `cmit.md` § Complex numbers · Decided (Claude, 2026-12-12, D449) · keeps D63's first half*

**Question:** cmit has the imaginary types and §G.5's arithmetic. Does it claim Annex G?
**Decision:** no. `__STDC_NO_COMPLEX__` is no longer defined, since the types and `<complex.h>`
are there; `__STDC_IEC_559_COMPLEX__` stays undefined.
**Alternatives:** *Define it as 1* — the macro promises the whole annex: the floating-point
exceptions its operators raise (cmit's operations are `ignore`, D381, and Annex F is not claimed),
§G.6's special values for all 66 library functions (libSystem's to meet, unaudited), and §G.7's
`<tgmath.h>` (D448).
**Why:** a feature macro is a promise to programs that test it. What cmit does meet — the types,
the conversions, the operator tables, the infinities of `*` and `/` — it does without the macro.
**Revisit when:** Annex F is claimed for EMIT's float lowering and libSystem's complex functions
are audited against §G.6.

## D460. What is a partition of memory: a slot or an internal global whose address never escapes
*2026-12-12 · `optimizer.md` § Memory and effects, § (g); `opt/memory.sysl` · Decided (Claude,
2026-12-12, D460)*

**Question:** D254 gives each non-escaping slot or global a partition, each alias class one, and
"everything else" one. What exactly escapes, which allocations count, and how is the cap applied?
**Decision:** an allocation is a slot (`addr $s`) or a global (a constant address), and an address
belongs to it through any chain of `ptr.add`. Its address **escapes** when it, or anything derived
from it, is used by anything but: the address of a `load` or a `store`, a pointer of a `copy` or a
`fill`, the base of a `ptr.add`, a `ptr.addr`, or a comparison. So storing it as a value, passing
it to a call (the IR has no `nocapture` yet), returning it, carrying it to a block or out of a
region, a `select`, a `freeze`, a `bitcast`, `ptr.expose` and `ptr.with_addr` all make it escape.
A global escapes, besides, when it is not `internal`, when it is defined elsewhere, when its address
escapes in any function of the module, or when a global's initialiser holds it; that is read off
the whole module once per `egraph` pass. Partitions are given in the order the function first names
each non-escaping allocation, up to the budget's count (16 at `-O1`, 32 at `-O2`, "everything
else" included, at most 64); the rest share partition 0 but keep their escape status, which the
walk's rule 2 still reads. An `alloca` is in partition 0 and is no allocation to the rules. Alias
classes get no partition: the IR carries none (D465).
**Alternatives:** *Partitions for escaped allocations too* — a load through an unknown pointer reads
one version, so every escaped allocation would have to be in the partition that pointer reads;
that is partition 0 by another name. *An `alloca` its own partition* — each execution is a new
allocation and `stack.restore` frees them; nothing in the corpus needs it yet. *Cap by access count*
— better in a large function, but the order of first naming is deterministic and testable, and
the budget is rarely reached after promotion.
**Why:** escape is exactly the condition under which no pointer the function did not compute can
hold the address (`ir.md` § Pointers and provenance: an unknown pointer reaches the exposed
allocations and those it was derived from), so the partition needs no heuristic. Every use not on
the list is treated as escaping, so an operation added to the IR later is safe by default.

## D461. What each operation writes
*2026-12-12 · `optimizer.md` § Memory and effects; `opt/memory.sysl` (`writes_of`) · Decided
(Claude, 2026-12-12, D461)*

**Question:** which partitions get a new version at each skeleton operation?
**Decision:** a `store`, a `copy` or a `fill` writes the partition of its destination. Any other
operation that writes, synchronises or changes what is exposed — a call, an atomic, a `va_*`
operation, `stack.restore`, `ptr.expose`, `ptr.from_exposed` — writes partition 0 and the partition
of every global; a volatile access writes those as well as its own. No such operation writes a
slot that never escaped, because nothing can reach one but through its address, and every operand
position that could carry it to such an operation makes it escape (D460).
**Alternatives:** *An exposing operation writes every partition*, as the session did with one
partition. Exposure is monotone: a second identical load of a slot exposes nothing the first did
not, so merging it across a `ptr.expose` cannot shrink the exposed set, and a non-escaped slot
cannot be exposed by the operation itself. *Calls write only partition 0*, as the brief for this
step had it ("everything else plus any partition whose allocation escaped") — wrong for globals: a
callee in the module names an internal global directly, and it never escapes for that.
**Why:** each choice is the least that the IR's semantics allow, and the global rule repairs a
gap in D254's wording (§ Memory and effects now says it).

## D462. The version at a join is the dominator's, for each partition nothing between writes
*2026-12-12 · `optimizer.md` § Memory and effects; `opt/memory.sysl` (`versions_in`) · Decided
(Claude, 2026-12-12, D462)*

**Question:** D254 says a block with several predecessors takes a version parameter. When is that
parameter just an older version?
**Decision:** a flow node with one predecessor starts with its versions. Any other node takes, for
each partition, its immediate dominator's version at the end of that node when no node on a path
from there to the join writes the partition — the nodes reached backward from the join without
passing the dominator, the join itself included when a path comes round to it — and a fresh version
(its parameter) otherwise. A loop head is the case that matters: a loop that writes no byte of a
partition reads the version from before it. Each node's write mask is computed once, before the
build, from D461. The backward search visits at most 4096 nodes; past that every partition counts
as written. Versions are a derived memory SSA, never stored (D7, D254).
**Alternatives:** *Fold the predecessors' versions* — needs every predecessor visited first, which
the build's walk in dominance order does not give at a loop head. *An iterative dataflow over
partitions* — the same answer at a loop head, more machinery, and a fixed point to bound.
**Why:** the dominator's end is the one place every path to the join passes, so the memory of a
partition nothing between writes is exactly what it was there; one rule covers diamonds, loop heads
and the single-predecessor case.

## D463. The alias rules are a walk down a partition's versions, over linear offsets
*2026-12-12 · `optimizer.md` § (g); `opt/memory.sysl` (`no_alias`, `place_of`, `lin_of`),
`graph.sysl` (`load`) · Decided (Claude, 2026-12-12, D463)*

**Question:** partitions are coarse; how are D265's rules 1–3 used within one?
**Decision:** a write of a known number of bytes at a known address (a non-volatile `store`, a
`copy` or `fill` of a constant length) records them on the version it makes. A load looks for a
site of its type and address at its partition's version; finding none, it steps to the version
before a write the rules say it does not touch, and looks again, at most 16 steps, never past a
join's version or any other write. A site found that dominates the load is its value, so
redundant load elimination and store-to-load forwarding work past disjoint stores. Otherwise the
load becomes the site at the oldest version it reached. The rules, with each address read as an
allocation and an anchor plus an offset:
1. both addresses are in known allocations, and they differ;
2. one is in an allocation that never escaped and the other is not in it (any pointer the function
   did not compute from the allocation cannot hold it, by D460);
3. one anchor (the same `addr`, the same global, or the same pointer value), and the distance
   between the offsets, taken modulo 2^(pointer width), lies in `[bytes of the first, 2^w − bytes
   of the second]` for every value it may take.
An offset is a **linear form**: terms, each a graph value converted to the pointer's width as it
is, sign-extended or zero-extended, with a coefficient, plus a constant, through `add`, `sub`,
`mul` and `shl` by constants, all modulo 2^w. A sign extension distributes over a form only when
every operation in it is in a mode where signed overflow is poison or a trap; `ptr.add` sign-extends
a narrower offset the same way. The distance's terms that do not cancel are bounded by their range
facts. Every step is recorded as a judgment for the checks (D466).
**Alternatives:** *Read the recurrence facts* — they are made by the loop phase after the build,
and the walk runs during it; within one iteration the linear form already sees `a[i]` and
`a[i + 1]` as 4 apart, and across iterations is dependence (§ (g)), which nothing consumes yet.
*Use the scoped truths (`holds`)* — they would bound a distance by a branch's comparison; a later
step can add them, since a judgment is re-derived wherever it is checked. *Walk through joins*
— needs the walk to fork; the gain is small next to its cost. *A SCEV-like expression language* —
refused by D264; the linear form is a query's local reading of ordinary graph values, kept nowhere.
**Why:** this is MemorySSA's clobber walk, but over a versioning that already separated partitions
and with rules that are exact consequences of the IR's provenance model rather than heuristics. The
same graph value on both sides is the same number at both accesses: a version's chain never passes
the head of a loop that writes its partition, so nothing the earlier address read is computed again
before the later access.

## D464. A load the loop does not change is written at the end of the node that enters the loop
*2026-12-12 · `optimizer.md` § Memory and effects; `opt/memory.sysl` (`hoist_target`,
`anticipated`, `dereferenceable`), `graph.sysl` · Decided (Claude, 2026-12-12, D464)*

**Question:** D254 says elaboration hoists a load whose version is defined outside its loop, under
D255's rule that a hoisted load must not fault where the program did not. How is it built?
**Decision:** at the build, a load no dominating site makes redundant is moved to `q`, the
immediate dominator of a loop's head with that head as its only successor, for the outermost of
its enclosing loops (from the innermost out) such that its partition has at the end of `q` the
version the load reads, its address is computed by then, and either (a) the program reaches the
load from `q` — a chain of single successors, with no operation before the load on it that may trap
or not return (`traps` or `control`) — or (b) its bytes lie inside a slot or a global defined here
that cannot be replaced (`internal` or `export`, not extern, weak or common), by the constant offset
or the ranges of its terms. The load becomes a node of the graph, placed at `q` exactly; its result
is that node; the skeleton operation is dropped. A load that may expose (a non-pointer load, D94)
gains a skeleton use at `q`, so it is written even where nothing reads it. A `.trap` load is never
moved. A load in a rotated loop's first block reaches `q` (the guard's arm), so it moves out of one
loop; only a load known to be there leaves a loop nest past the guard of an inner loop.
**Alternatives:** *Make every load a node and let placement choose* — placement takes the latest
point of least depth, and a load placed later than its version is wrong, so it would need a "no
later than" bound as well as the floor; only loop entries are worth the machinery today. *Hoist out
of a branch inside the loop by speculation* — that is (b) already, and anything else may fault.
**Why:** the version check makes "no store in the loop can touch it" exact for the load's partition,
and (a)/(b) are D255's two conditions made checkable. Moving an exposing load earlier only exposes
sooner, which can make a program defined, never undefined.

## D465. `noalias` (rule 5) waits for an IR change of its own; there are no alias classes (rule 4)
*2026-12-12 · `optimizer.md` § (g) · Decided (Claude, 2026-12-12, D465)*

**Question:** § (g) proposes stating the `noalias` promise exactly. Make the IR change now?
**Decision:** not in this step. Rule 5 is left out, and rule 4 too: `ir.md` § Memory describes
`!class`, but loads and stores carry no class in the IR as built (`OpLoad`, `OpStore`), and EMIT
invents none.
**Alternatives:** *Add `noalias` now.* A parameter's attribute is one `PAttr`, a convention
(`sext`, `byval`, `sret`); promises are a second axis, a set per parameter, which the signature,
the text form, the verifier and every back end's lowering would gain. The interpreter could check
the promise only by tagging every pointer value with the parameter it derives from and every byte
with the tag that wrote it in the activation — a provenance extension (in the manner of Stacked
Borrows) that is a design of its own. And cmit does not yet say `restrict`, so nothing would
produce the attribute.
**Why:** a half-made promise is the miscompile LLVM shipped for Rust for years; when it comes it
should come with its checker. Leaving it out only loses precision. The change is listed as open.

## D466. A wrong "does not alias" is made visible twice: re-derived in the audit, and sampled
*2026-12-12 · `optimizer.md` § Correctness; `opt/memory.sysl` (`memory_audit`, `meets`),
`graph.sysl` (`consistent`) · Decided (Claude, 2026-12-12, D466)*

**Question:** merging and forwarding are not unions, so the union audit and the samples do not see
them. What checks a wrong judgment or a wrong hoist?
**Decision:** every step a walk takes is recorded as a judgment (two addresses, their bytes, the
rule). The audit, in every checked compile, takes each judgment again by the rules, and checks
each moved load: its partition is at its version where it is written, it is placed there exactly,
its address is placed at or above that point, and the place reaches it or its bytes are known to
be there. The class-consistency samples now give each slot and each global a region of its own
(slot `s` at 2^40 + s·2^32, global `g` at 2^41 + g·2^32, plus the constant offset), evaluate every
address, and refuse any judgment by rule 1 or 3 whose two accesses share a byte on a sample where
neither address is poison. Rule 2's judgments involve a pointer from outside, which a sample
gives an arbitrary number; they are held by the audit alone.
**Alternatives:** *An interpreter mode that checks each judgment while the program runs* — the
strongest check, and the corpus at `-O1` already compares whole programs; the samples catch an
error in the offset arithmetic on values no corpus program happens to reach.
**Why:** the samples run the graph's own operations, so they check the linear forms and the
provenance reading against what the values are, not against a second copy of the same reasoning.

## D480. An atomic moves a power-of-two number of whole bytes; odd widths are refused, not rounded
*2026-12-12 · `ir.md` § Atomics and the memory model · Decided (Claude, 2026-12-12, D480)*

**Question:** "Its size is a power of two" — of what, for `i1`, `i12`, `i24` or `i100`, whose store
size is ⌈N/8⌉ bytes and whose top byte has bits above the width?
**Decision:** an atomic access moves an integer of 8·2ᵏ bits, any float, or a pointer; the
verifier refuses every other integer width (`an atomic access moves a power-of-two number of whole
bytes, and `i24` is not one`). Its alignment is at least the bytes it moves. A front end with a
`_BitInt(24)` atomic uses the integer of its container, as clang lays `_Atomic _BitInt(24)` out in
four bytes.
**Alternatives:** *Round up when the alignment allows* (`i24` at `align 4` as a 4-byte access) —
the fourth byte may belong to a neighbour, so a store or a read-modify-write would race with it, and
a carry out of bit 23 would land in it. *Store size with masking* (`i12` in two bytes, `ldaddh`
fixed by a loop) — a `cmpxchg` loop where the target has one instruction, for a width no front end
asks for.
**Why:** an atomic is an object of the size the hardware moves at once; every width that is one is
expressible, and the front end already knows the container. LLVM's rule is the same, and is right
for the same reason.

## D481. A failure ordering may be stronger than the success ordering
*2026-12-12 · `ir.md` § Atomics and the memory model · Decided (Claude, 2026-12-12, D481) · changes D17's rule*

**Question:** the spec said `cmpxchg`'s `O_fail` is "no stronger than `O_ok`". Keep the rule?
**Decision:** no. `O_fail` may be any ordering a load may have (`relaxed`, `acquire`, `seq_cst`);
it is still never `release` or `acq_rel` (`its failure ordering may not be `release`: a failed
exchange only loads`). A target takes the instruction for the two together: AArch64's `cas`
acquires when either ordering does and releases when the success ordering does.
**Alternatives:** *C17's rule* — a constraint on the source language that an IR need not repeat:
C++17 dropped it (P0418R2), and a C++ front end would have to strengthen `O_ok` itself.
**Why:** the rule bought nothing an implementation needs: every target makes the combination, and
refusing it only moves the strengthening into each front end.

## D482. Mixed-size atomics race only when unordered; one thread cannot race
*2026-12-12 · `ir.md` § Atomics and the memory model, `interpreter.md` § Threads · Decided (Claude, 2026-12-12, D482)*

**Question:** the spec called every mix of atomic sizes on overlapping bytes undefined. Should the
interpreter report one in a program of one thread?
**Decision:** a mix of sizes is undefined only as a data race is: when happens-before does not order
the two accesses. The interpreter runs one thread, so it never reports one, and detection waits for
its threads, with the vector clocks D50's checker shares.
**Alternatives:** *Always undefined, detected by recording each byte's atomic size* — rejects
memory reused at another size (a heap block freed and taken again, a union written through one
member and then another) where sequencing orders everything.
**Why:** RC11 does not model mixed sizes, which is the reason to forbid them racing; it says nothing
against accesses one thread sequences.

## D483. `cmpxchg` compares poison as a frozen value
*2026-12-12 · `ir.md` § Atomics and the memory model, `interpreter.md` · Decided (Claude, 2026-12-12, D483)*

**Question:** what does `cmpxchg` do when the expected value, or the memory it reads, is poison?
**Decision:** the comparison is of frozen values: either answer is allowed. The interpreter takes
two poison sides as equal and one as unequal; the generic `__atomic_compare_exchange` it hosts
compares byte by byte the same way. Neither is undefined behaviour.
**Alternatives:** *Undefined, as a decision on poison* — a loop of `cmpxchg` reads the old value and
compares it with the memory it came from, so an uninitialised object would make the loop undefined
where the `rmw` it replaces is defined; legalisation could no longer refine. *A poison flag* — the
loop's branch would decide on it.
**Why:** the instruction compares whatever bits are there, which is what a frozen value models.

## D484. Legalisation writes an atomic over its bits in one of four shapes, and loops what has no instruction
*2026-12-12 · `ir.md` § Atomics and the memory model, `aarch64.md` § Atomics · Decided (Claude, 2026-12-12, D484)*

**Question:** how does legalisation lower atomics whose type the target does not hold as it is, and
read-modify-writes it has no instruction for?
**Decision:** a float atomic is written over the integer of its bits (`bitcast` across), which keeps
`cmpxchg`'s bitwise comparison exact. The integer, or a pointer, takes the table's shape: a register
as it is; a byte or half at its own width, its operands cut from their registers and its old value
extended (the shape `ldaddb` and `casb` select); two limbs as the IR's `.pair` forms; or, wider than
the table's `atomic_bytes`, the generic `__atomic_*` functions (D486). An `rmw` the table's `rmw_ops`
lacks — `nand`, the float ones, any on a pair, any but `xchg` on a call — is a `loop` of weak
`cmpxchg` starting from a `relaxed` load, failing as the ordering's load half (`failure_of`). A
volatile atomic that would become a loop or a call is refused, as a volatile access needing two is.
The `.pair` forms are IR operations a front end may write too; legalisation keeps those whose halves
are limbs and refuses the rest.
**Alternatives:** *A separate atomic-expansion pass before legalisation* (LLVM's `AtomicExpand`) —
a second whole-function rewriter for what four helpers inside legalisation do, and it would need its
own copy of the limb arithmetic. *Calls to `__atomic_*_16`* — libSystem's are lock-free and would
interoperate, but a call for what LSE2 does in one instruction.
**Why:** one pass owns every type decision, and the shapes come from the table, so a second target
is a second table (a toy table with 32-bit limbs and no `rmw` instructions is tested).

## D485. AArch64's atomics: clang's mapping, with a leading barrier on a `seq_cst` pair load
*2026-12-12 · `aarch64.md` § Atomics · Decided (Claude, 2026-12-12, D485)*

**Question:** which instructions does each atomic and ordering select on the M1 baseline?
**Decision:** a `relaxed` load or store is `ldr`/`str`; `acquire` loads by `ldapr`, `seq_cst` by
`ldar`; a releasing store is `stlr`; an `rmw` is one LSE instruction with `a` for an acquiring and
`l` for a releasing ordering, `sub` the `ldadd` of the negation and `and` the `ldclr` of the
complement; `cmpxchg` is `cas` (acquiring if either ordering is) and then `cmp`/`cset`, a byte's or
half's expected value masked first. Sixteen bytes are LSE2's `ldp`/`stp`: `acquire` adds `dmb
ishld` after the load, `seq_cst` also `dmb ish` before it; a releasing store has `dmb ish` before,
`seq_cst` one after too; `cmpxchg.pair` is `casp` with its pairs fixed in `x0`–`x3`. A fence is `dmb
ishld` for `acquire`, `dmb ish` otherwise; `fence.signal` is nothing. Every word is checked against
`clang -c -arch arm64`.
**Alternatives:** *clang's `seq_cst` 16-byte load, `ldp; dmb ish`* — an earlier `seq_cst` store by
`stlr` orders only with a later `ldar`, so the `ldp` may pass it, which breaks store-buffering's
`seq_cst` guarantee; one barrier on a rare operation closes it. *`ldxp`/`stxp` loops* — not needed
with LSE2 and LSE. *Allocator support for even-odd pairs* — fixed registers already exist (D133).
**Why:** clang's mapping is the published RC11-to-Armv8 one, so code from both compilers on the
same object agrees; the one departure only adds ordering.

## D486. The generic `__atomic_*` calls: frame buffers, C's orders, an `i1` answer; no sized calls on Darwin
*2026-12-12 · `aarch64.md` § Atomics, `interpreter.md` § Calls out of the module · Decided (Claude, 2026-12-12, D486)*

**Question:** how does a wide atomic call libSystem, and which of the ABI's functions does it use?
**Decision:** `__atomic_load(size_t n, ptr obj, ptr ret, i32 order)`, `__atomic_store`,
`__atomic_exchange(n, obj, val, ret, order)` and `__atomic_compare_exchange(n, obj, expected,
desired, success, failure) -> i1`, declared when the module has none and refused when it declares
one otherwise. Their buffers are frame slots, the value in limbs; orders are C's numbers (0, 2, 3, 4,
5). A read-modify-write other than `xchg` is a loop over the compare-exchange. The interpreter hosts
the four, each one indivisible step, refusing an order outside 0–5 as a broken promise. The sized
functions (`__atomic_load_16`) are not used: every width up to sixteen bytes is inline on this
target, so none can arise.
**Alternatives:** *`bool` as `i8`* — legalisation would promote it to `i32` and the host signature
would no longer match; C's `bool` is 0 or 1, all an `i1` reads. *A private lock table* — refused by
D71.
**Why:** the same lock as clang's code, through the platform's own functions, with nothing EMIT
invents.

## D487. An atomic is pinned by its `sync`; the optimiser needs no rule of its own
*2026-12-12 · `ir.md` § Effects, `optimizer.md` · Decided (Claude, 2026-12-12, D487)*

**Question:** what must the e-graph and promotion do for atomics?
**Decision:** nothing new. Every atomic and fence has `sync`, so each is on the effect skeleton, is
no pure node, is no pinned load's twin, and makes a new version of memory: no load is merged with
an atomic, forwarded from an atomic store, or merged or forwarded across one or a fence. A reading
atomic also `exposes` as a load does, dropped where it reads pointers. An unused `relaxed` load is
kept: removing one needs its address proved valid, which nothing proves yet. Promotion keeps every
slot an atomic touches. Selection's atomics are `sync` at the MIR level too.
**Alternatives:** *A `kind` check in the graph* — a second encoding of what the descriptor already
says (`design.md § What EMIT takes from MLIR`).
**Why:** the effect system was built so that a new operation's descriptor is all a pass reads.

## D488. `casp` counts as a call for allocation, and generic-call buffers are aligned to a limb
*2026-12-12 · `aarch64.md` § Atomics · Decided (Claude, 2026-12-12, D488)*

**Question:** `casp` needs its pairs in even-odd registers, fixed at `x0`–`x3`; the allocator refuses
an operation that fixes a register a value living across it occupies (`x0 is fixed by an operation,
and a value that outlives it is held there`). And a generic call's buffer took the object's alignment,
which above 16 the frame pass refuses.
**Decision:** the target's `is_call` answers yes for `casp`, so nothing lives across one in a register
a call destroys, and its fixed registers are always free. The buffers of the generic calls are frame
slots aligned to a limb: the functions take any alignment.
**Alternatives:** *Evicting a live-through value from a fixed register* — the allocator's own work
(D140 lists what it does not do yet), not this item's. *`ldaxp`/`stlxp` loops* — no fixed registers,
but a loop where LSE has one instruction.
**Revisit when:** the allocator moves live-through values out of fixed registers; then `casp` is no
call, and a function using it may be a leaf again.

## D500. `_Atomic` is a qualifier on cmit's types, and part of a type's identity
*2026-12-12 · `cmit.md` § Atomics, `c17.md` § 3.2 · Decided (Claude, 2026-12-12, D500)*

**Question:** is `_Atomic T` a type constructor (clang's `AtomicType`) or a qualifier beside `const`?
**Decision:** a qualifier, `Quals.is_atomic`, which both the specifier `_Atomic(T)` and the qualifier
set. Lvalue conversion drops it with the others (`unqual`); compatibility, `_Generic`, sizes and
alignments read it; setting the outermost qualifiers aside (`compatible_unqual`, a parameter's
qualifiers) keeps it, so `int *` and `_Atomic int *` point to incompatible types and `void f(int)`
does not redeclare `void f(_Atomic int)`, as clang judges both.
**Alternatives:** *A `TAtomic(of)` type kind* — every predicate (`is_integer`, `is_scalar`, …) and
every `match` on a kind would need a case, and an atomic `int` would stop being an integer for `++`,
`+=` and the checks that ask; C itself calls `_Atomic` a qualifier (§6.7.3).
**Why:** the qualifier is what the standard says and what lets the checker's existing rules apply to
an atomic object unchanged; the few places where it differs from `const` are named functions
(`uncv`, `compatible_unqual`, `quals_within`'s comment).

## D501. Function types keep `_Atomic`; a call's value does not
*2026-12-12 · `cmit.md` § Atomics · Decided (Claude, 2026-12-12, D501)*

**Question:** §6.7.6.3p15 compares parameters "unqualified", and p5 makes a function return "the
unqualified version" of its type. Does that drop `_Atomic`?
**Decision:** not from the function's type: a parameter's or a result's `_Atomic` stays, so
declarations must agree on it, as clang requires (and the atomic layout is what crosses the
boundary). The value of a call is the non-atomic type, so `_Generic(g(), int: …)` picks `int`
where clang's picks `default`.
**Alternatives:** *clang's atomic call value* — an rvalue of atomic type would reach every operator
in the checker, which lvalue conversion otherwise guarantees never sees one, for a difference only
`_Generic` can observe. *Dropping it from the function type too (GCC)* — two declarations clang
refuses would be accepted, and a unit's ABI would no longer say how the object is laid out.
**Why:** compatibility is ABI and follows clang; the value of an expression that is not an lvalue
has no business being atomic, which is p5's point.

## D502. Which atomics are IR atomics: a power-of-two size, aligned, up to the target's widest
*2026-12-12 · `c17.md` § 3.2, `cmit.md` § Atomics · Decided (Claude, 2026-12-12, D502)*

**Question:** D480 refuses odd widths, and D57 calls the generic functions "above 16 bytes". Where
exactly does cmit stop writing IR atomics?
**Decision:** an object is moved by the IR's atomics when its size is a power of two of at most the
target's `atomic_max` bytes (16 on Darwin arm64) and its alignment is at least its size; every other
object — 17, 24 or 32 bytes, or a GCC builtin on an under-aligned struct — is reached by cmit's own
calls of the generic `__atomic_*` functions, declared exactly as legalisation declares them (D486).
A 32-byte struct is a call, not an `i256` atomic legalisation would turn into the same call. Bitty8's
`atomic_max` is 0: its every alignment is 1, nothing is padded, and every atomic is a call.
**Alternatives:** *IR atomics for every power of two* — `i256` for a 32-byte struct reaches the same
call through legalisation, through a type no other part of cmit holds. *Calls for under-aligned
objects through `__atomic_load_4`* — libSystem has the sized functions, but D486 keeps EMIT to the
generic four.
**Why:** one rule decides, on numbers the layout already has; the boundary is the hardware's, and
the alignment clause is the one D480's verifier states.

## D503. An atomic struct moves as one integer through a zeroed temporary
*2026-12-12 · `c17.md` § 3.2, `cmit.md` § Atomics · Decided (Claude, 2026-12-12, D503)*

**Question:** how does a struct, a union or a complex number of up to 16 bytes reach an IR atomic,
and what is in its padding?
**Decision:** as the integer of its padded size (`i32` for a 3-byte struct, `i128` for 16 bytes),
loaded from a temporary it was copied into. The temporary is zeroed first wherever the object is
smaller than the atomic (a store's value, a compare-exchange's expected and desired values, a local
initialization), so padding is always zero, and a compare-exchange compares the members' bytes plus
zeros (DR 431's object representation). Only the object's own bytes are copied back out.
**Alternatives:** *clang's temporaries*, whose padding is whatever the stack held — checked: a
four-thread loop of `__c11_atomic_compare_exchange_weak` on a padded 3-byte struct built by clang 21
never ends, because the expected value's padding never matches; the same program built by cmit
finishes with exact totals. *Comparing members* — no instruction does.
**Why:** a compare-exchange loop must terminate when the members match; zero padding is the only
choice that makes it so for every writer that also zeroes, and loads of padding cost nothing.

## D504. Memory orders: constants as named, `consume` as `acquire`, everything doubtful `seq_cst`
*2026-12-12 · `c17.md` § 3.2 · Decided (Claude, 2026-12-12, D504)*

**Question:** what does a builtin do with an order it may not take, one outside 0–5, one that is not
a constant, and a GCC compare-exchange's `weak` that is not a constant?
**Decision:** a constant order is the IR ordering of its name, `consume` `acquire`. One the operation
may not take draws clang's `-Watomic-memory-ordering` warning, in its words, and is `seq_cst`; one
that is not a constant is `seq_cst` silently. A fence takes any order without a warning, as clang's
does; `relaxed` makes no fence, and any value outside 0–5 is `seq_cst`. A failure order may be
stronger than the success order (D481). A `weak` that is not a constant makes a strong exchange.
**Alternatives:** *Refusing an invalid order* — clang and GCC compile it; a refusal would reject
working programs. *A run-time switch over a computed order* (what clang emits) — eight-way code for
every builtin in a loop, where `seq_cst` is always correct.
**Why:** every choice is a strengthening, which C permits; the warning keeps clang's information.

## D505. The lock-free questions fold where they can, and ask libSystem where they cannot
*2026-12-12 · `c17.md` § 3.2 · Decided (Claude, 2026-12-12, D505)*

**Question:** when do `__c11_atomic_is_lock_free`, `__atomic_is_lock_free` and
`__atomic_always_lock_free` fold, and what does `atomic_is_lock_free` call?
**Decision:** a constant size of 1, 2, 4, 8 or 16 bytes folds to 1 for all three — an integer
constant expression, so `_Static_assert` can use it. `always` folds every other size to 0, a size
that is not a constant included. `is` with any other size is libSystem's `__atomic_is_lock_free(n,
p)` at run time (the c11 form passes a null `p`). cmit's `atomic_is_lock_free(obj)` passes the
object's size and address.
**Alternatives:** *Folding `is` to 0 above 16 bytes* — libSystem knows the object's address, and
answers for it; *clang's header's `__c11_atomic_is_lock_free(sizeof *obj)`* — the address is lost.
**Why:** what the compiler knows it answers at once; what only the platform knows, the platform
answers, through the function a clang-built unit would call.

## D506. Pointer arithmetic on an atomic pointer is a loop over `ptr`; the rest of D58 holds
*2026-12-12 · `c17.md` § 3.2 · Decided (Claude, 2026-12-12, D506) · refines D58*

**Question:** `c17.md` § 3.2 lowered `p += n` on an atomic pointer as `rmw.add` of the byte count,
and listed "an integer right side on a float" among the loops. Keep both?
**Decision:** no to both. An atomic pointer's `++`, `--`, `+=`, `-=` and the builtins' `fetch_add` and
`fetch_sub` on a pointer are a weak-`cmpxchg` loop over `ptr`, the new value made by `ptr.add`. A
float's `+=` and `-=` are `rmw.fadd` and `fsub` whenever the operation is done in the float's own type
— an integer operand included, which converts to it first — and loop only when the common type is
wider (a `double` added to a `float`). An integer's `+ - & | ^` by an integer stay one `rmw`, except a
`_Bool` and, under `-fcheck`, a signed `+` or `-` whose computing type could overflow.
**Alternatives:** *clang's `atomicrmw add` on the pointer's bits* — the IR's `rmw.add` takes an
integer, so the new pointer would be made from an integer and keep no provenance (D91), and the
interpreter could no longer say which object it points into. *Extending `rmw.add` to pointers* — an IR
operation for one C idiom, with legalisation, selection and the interpreter to follow.
**Why:** provenance is the IR's model of pointers, and a loop keeps it at the cost of a `cas` where
LSE has `ldadd`; atomic pointer stepping is rare next to counters. The float rule is exact by C's
usual arithmetic conversions.
**Revisit when:** a program's hot loop steps an atomic pointer under contention.

## D507. An atomic struct, union or complex number at a function boundary waits for its ABI
*2026-12-12 · `cmit.md` § Atomics · Decided (Claude, 2026-12-12, D507)*

**Question:** how is an `_Atomic struct` passed or returned by value?
**Decision:** lowering refuses it by name (`an atomic struct, union or complex number as a parameter
or result`). An atomic scalar crosses as its type does.
**Alternatives:** *Passing the padded layout `byval`* — unverified against clang, whose AArch64
classification of an atomic aggregate this item did not probe; a guess would be an ABI break found
later.
**Why:** a refusal is honest and tested; no program in sight passes an atomic struct by value.
**Revisit when:** a program does, with clang's classification checked through `tests_struct_abi`.

## D508. An atomic object is initialized by an expression, never by braces
*2026-12-12 · `cmit.md` § Atomics · Decided (Claude, 2026-12-12, D508)*

**Question:** may an atomic struct take `= { 1, 2, 3 }`, and an atomic scalar `= { 1 }`?
**Decision:** no, as clang has it: an atomic type is neither an aggregate nor a scalar a brace may
surround (`illegal initializer type '_Atomic(struct S3)'`). An array of atomic structs takes one
expression per element, and braces left out never reach inside one. Initialization is a plain store,
not an atomic access (§7.17.2.2p2), padding zeroed.
**Alternatives:** *GCC's reading*, which initializes an atomic struct's members — a program clang
refuses would be accepted, and §6.2.5p21's "structure types" does not obviously cover an atomic one.
**Why:** clang is the platform's compiler and the stricter reading; a program written for it
compiles here unchanged.

## D509. `<stdatomic.h>`'s non-generic functions are `static inline` as well as macros
*2026-12-12 · `cmit.md` § Atomics, `c17.md` § 3.8 · Decided (Claude, 2026-12-12, D509)*

**Question:** `atomic_thread_fence`, `atomic_signal_fence` and the four `atomic_flag` functions are
functions (§7.17.4, §7.17.8): `(atomic_thread_fence)(mo)` must call one. libSystem has none.
**Decision:** cmit's header defines each as a `static inline` function over the builtins, then
defines the macro of the same name over the builtin directly.
**Alternatives:** *Declarations only, as clang's header has* — `(atomic_thread_fence)(mo)` fails to
link on Darwin. *Definitions in `emitrt`* — a runtime library for six one-line functions.
**Why:** each unit gets a working function at no cost when unused, and the macro keeps every direct
call inline with its constant order.

## D510. The preprocessor has `__has_include`, `__has_include_next` and `#include_next`
*2026-12-12 · `cmit.md` § The preprocessor · Decided (Claude, 2026-12-12, D510)*

**Question:** clang's `<stdatomic.h>` opens with `#if __STDC_HOSTED__ && __has_include_next(<stdatomic.h>)`,
which cmit could not read. Add the three?
**Decision:** yes, as clang and C23 have them: `__has_include(name)` answers whether `#include` would
find the file; the `_next` forms search the directories after the one the current file was found in
(each file remembers it), and in a file no search found they search them all. The operators are
answered before macro expansion, as `defined` is, and `#ifdef` sees them.
**Alternatives:** *Defining `__has_include_next` away* — the header would read differently from what
clang reads.
**Why:** D59's oracle needs clang's header unchanged, and both features are C23's and every system
header's.

## D511. An atomic `_Bool` converts every result, as C says, where clang does not
*2026-12-12 · `c17.md` § 3.2 · Decided (Claude, 2026-12-12, D511)*

**Question:** clang 21 applies `b += 1` on an `_Atomic _Bool` to its byte (giving 2) and later spins
in `b--`. Match it?
**Decision:** no. Every compound assignment, `++` and `--` of an atomic `_Bool` is the compare-exchange
loop, its new value converted to `_Bool` (§6.3.1.2); the tests take their values from clang's build of
the same program on a plain `_Bool`.
**Why:** the standard is unambiguous (§6.5.16.2p3 is `E1 = E1 op E2` done indivisibly), and a byte
holding 2 is not a value of `_Bool`.

## D520. The benchmark's median is `sysl.buf.median`: the lower of the middle two
*2026-12-12 · `bench/report.sysl`, `docs/bench.md` · Decided (Claude, 2026-12-12, D520)*

**Question:** sysl 0.20.0's library has `median`, which answers an element of the data and, for an even
count, the lower of the middle two. bench's own median answered the mean of the middle two, rounded
down. Delete the private copy and take the library's?
**Decision:** yes. The report's median is `sysl.buf.median(times.view())`; for the default five runs
(an odd count) nothing changes, and for an even `--runs` the shown value is the lower middle run.
**Alternatives:** *Keep the mean* — a private copy of general-purpose machinery the library now has.
*`median_by` with an averaging step* — the library's answers are elements of the slice, so an average
cannot come out of it without a second pass written here.
**Why:** a measured value that was actually observed is no worse a summary than an interpolated one;
the numbers are measurements, not contracts, and the middle runs of an even count differ by noise.

## D521. Operands after `--` are input files whatever they start with
*2026-12-12 · `driver/cli.sysl` · Decided (Claude, 2026-12-12, D521)*

**Question:** an operand after `--` such as `-x.o` is an object file, but the link step treated any
input starting with `-` as a linker flag (`-l<name>`, `-L<dir>`) and skipped the readability check.
**Decision:** such an operand is kept as an input file by writing it as `./-x.o` for the linker, and is
checked for readability like any other file.
**Why:** `--` exists to say "this is a file"; the linker must be handed it as one.

## D540. `dyn` is the `fpenv` effect, as `observe` is
*2026-12-12 · `ir.md` § Floating point · Decided (Claude, 2026-12-12, D540)*

**Question:** `ir.md` gave the `fpenv` effect to an `observe` operation only. A `dyn ignore` operation
reads the rounding mode in force, which a `fenv.set.round` or a call may change: may it be merged with a
twin, hoisted out of a loop or moved past a call?
**Decision:** no. An operation in `dyn` or `observe` has the `fpenv` effect (`fp_touches`); one in a
static mode that ignores the flags is pure. The optimiser keeps every operation with the effect in the
skeleton, where it was written, and selection does not move one.
**Alternatives:** *A read/write split* — `dyn ignore` a reader of the environment that two of may
share across nothing that writes it, as loads share a memory version. More precise, and what LLVM's
constrained intrinsics cannot say; but code that reaches `dyn` is code that asked for the environment
(C's `FENV_ACCESS ON`), where clang's strict mode gives up the same rewrites, and a second effect bit
for one class of operation is cost every pass pays. Revisit when a front end that leans on `dyn` for
speed arrives. *No effect, as before* — an operation that reads the mode could cross the write that
sets it, which is wrong.
**Why:** the environment is state, and an operation that reads it is ordered against what writes it.
One bit, already in the effect set, says it; `rne ignore` code keeps every rewrite it had, which the
benchmark shows unmoved.

## D541. The environment's four operations, in AArch64's encodings
*2026-12-12 · `ir.md` § The floating-point environment · Decided (Claude, 2026-12-12, D541)*

**Question:** how does IR read and write the rounding mode and the status flags — operations, or calls
of a host ABI (`fegetround` and its kin)?
**Decision:** four operations, each with the `fpenv` effect alone: `fenv.round` and `fenv.flags` give an
`i32`, `fenv.set.round %m` and `fenv.set.flags %f` take one. A rounding mode's code is `FPCR.RMode`'s
order — `rne` 0, `rup` 1, `rdn` 2, `rtz` 3; the flags are IEEE 754's order, which is `FPSR` from bit 0 —
invalid 1, divide-by-zero 2, overflow 4, underflow 8, inexact 16. A writing reads its operand's low two
(five) bits, so every operand is defined; a poison operand is undefined behaviour (a decision, item 3).
There is no code for `rna` or `dyn`: no environment holds the one, and the other is not a mode.
**Alternatives:** *Calls of the C library's functions* — the optimiser would see a call's every effect
for what is one register access, and the interpreter would need host functions that are a front end's
library, not the IR's. *A whole-environment value* (`fenv.get` of an opaque `fenv_t`) — what is in it is
a target's (`FPCR`'s flush-to-zero and trap enables, x86's `MXCSR` masks), and the IR would have to
define the parts it cannot see. *Codes of the IR's own order* — every target would then pay a table;
AArch64's order costs AArch64 nothing and x86 or RISC-V four entries.
**Why:** the environment the IR defines is two things, a mode and five flags; four operations name
exactly them, with an effect the optimiser already understands, and the first target moves the bits
with no table.

## D542. The interpreter's environment is machine state; the four hardware modes are the host's
*2026-12-12 · `interpreter.md` § Values · Decided (Claude, 2026-12-12, D542). Supersedes D303.*

**Question:** how does the interpreter run every rounding mode and raise the five flags?
**Decision:** the machine holds the rounding mode's code and the flags, starting from the default
environment; a `dyn` operation rounds in the mode held, an `observe` one ORs its flags into those held,
and the four environment operations read and write them. An operation in `rne`, `rup`, `rdn` or `rtz`
is computed by the host's own `f32` or `f64` arithmetic in a sysl `@strict_fp` body, the host's mode set
to the operation's through `sysl.fenv` and its flags read back and cleared, the host's mode put back.
The exact operations' flags are computed from the operands (a signalling NaN's invalid, `frem`'s, a
comparison's), and `itof` and `ftoi` round and raise on the bits, for an integer of any width.
**Alternatives:** *A software float for everything* — exact in every mode, but `sysl.softfloat` rounds
to nearest only and raises nothing, so it would be a private copy of the standard library's machinery
(the user's rule of 2026-12-11) for the four modes the host's unit already gives bit for bit. *The rne
result and an error-free transformation* (D303's alternative) — needs the same care at underflow the
host already takes.
**Why:** IEEE 754 fixes each mode's result and flags to the bit, so the host's unit is an oracle, and
`sysl.fenv` is the standard library's way to reach it. The interpreter runs on AArch64, so its
tininess is the machine's (D546).

## D543. A signalling comparison is a flag on `fcmp`
*2026-12-12 · `ir.md` § Floating point · Decided (Claude, 2026-12-12, D543)*

**Question:** IEEE 754 has a quiet and a signalling form of each ordered comparison, and C's `<` is the
signalling one where `isless` is quiet. Does the IR need both?
**Decision:** yes: `fcmp.P.signal` raises invalid for any NaN operand, where `fcmp.P` raises it only for
a signalling NaN. The predicate is the same fourteen, `signal` a field of `OpFCmp`; it changes no value,
only the flags an `observe` comparison raises. AArch64 selects it as `fcmpe`.
**Alternatives:** *Signalling by predicate* — `olt` signalling, `ult` quiet: `!(a < b)`, which a front
end writes as the unordered opposite `uge`, must signal too, so the kind is not the predicate's. *A
flag among the assumptions* — it is no assumption or permission, and would be printed among them.
**Why:** the two forms are distinct IEEE operations; the bit costs nothing where flags are ignored.

## D544. `rna` is computed in a wider format and rounded by hand
*2026-12-12 · `interpreter.md` § Values · Decided (Claude, 2026-12-12, D544)*

**Question:** `rna`, ties away from zero, is no hardware mode: how does the interpreter compute it?
**Decision:** an operation whose round-to-nearest result is exact is the same in every mode. Otherwise
the operation is computed in a wider format — `f64` for `f32`, sysl's software `f128` for `f64` — where
a product is exact, a sum's error is found by two-sum, and a quotient that lands on a boundary of the
narrower format is exact there (one that does not lands on the same side of every boundary as the true
quotient); the wider result, carrying two more bits with the error's side in the lowest, is rounded to
the narrower format by `round_bits`, which handles every mode, overflow and subnormals. A square root is
never halfway between two floats, so its `rna` is its `rne`. `round_bits` also rounds `itof` from an
integer of any width, in every mode. The tests hold `round_bits` to the host in the four modes the host
has, on random operands across the whole range.
**Alternatives:** *Refuse `rna`* — the IR names it (RISC-V's `RMM`, C23's `FE_TONEARESTFROMZERO`), and
the reference must run what the IR names. *Drop it from the IR* — the same, and a target that has it
in hardware (RISC-V) would have no way to say it.
**Why:** exact, short, and checked against the host on every mode the host has.

## D545. `ignore` leaves the flags unspecified, and `rne` assumes the default mode
*2026-12-12 · `ir.md` § Floating point · Decided (Claude, 2026-12-12, D545)*

**Question:** what does an `ignore` operation do to the flags, and what does an `rne` operation round to
while another mode is in force?
**Decision:** an `ignore` operation's effect on the flags is unspecified: the machine may raise them
(AArch64's instructions do), the interpreter raises nothing, and a program that reads flags an `ignore`
operation could have raised cannot count on either. An operation in `rne` may assume the mode in force
is round-to-nearest: run while another is, its result is rounded either to nearest or by the mode in
force. A static directed mode (`rtz`, `rup`, `rdn`, `rna`) rounds as it says whatever is in force, and
`dyn` by what is.
**Alternatives:** *`rne` rounds to nearest always* — every AArch64 arithmetic instruction rounds by
`FPCR`, so each `rne` operation would need the mode set around it, or every function a prologue setting
it: a cost on all code for what C calls undefined (§7.6.1p2, `FENV_ACCESS OFF` code run in another
mode). *`ignore` raises nothing* — the same cost, to clear what the machine raised.
**Why:** this is C's `FENV_ACCESS OFF` contract, which is what `rne ignore` is for; a target with static
rounding (RISC-V) honours `rne` exactly, and nothing the default code does changes.

## D546. Underflow is detected before rounding, as AArch64 detects it
*2026-12-12 · `ir.md` § Floating point · Decided (Claude, 2026-12-12, D546)*

**Question:** IEEE 754 lets an implementation detect tininess before or after rounding. Which does the
IR's underflow flag follow? (This item's brief said AArch64 detects it after rounding.)
**Decision:** before rounding: underflow is raised when the result is inexact and the exact value is
below the smallest normal, even where it rounds up to it. AArch64 does this while `FPCR.AH` is clear,
which Darwin leaves it — measured: `(1 + 2^-52) × (2^-1022 − 2^-1074)`, which rounds to `2^-1022`,
raises underflow and inexact in clang's code on this machine. x86 and RISC-V detect after rounding; a
target that differs differs only at that one boundary, and its back end says so when it arrives.
**Alternatives:** *After rounding* — what the brief expected, and x86's; the reference would then
disagree with the machine it is held to.
**Why:** the reference and the first machine must agree to the bit, flags included.

## D547. A static directed mode is the mode set around the operation, in legalisation
*2026-12-12 · `mir.md` § Legalisation · Decided (Claude, 2026-12-12, D547)*

**Question:** AArch64 has no instruction that names a rounding mode (but `frint*` and `fcvt*` for
rounding to an integer, which the IR has no operation for). How is `fadd.rtz` lowered?
**Decision:** where the target's table says no instruction names a mode (`static_rounding` false),
legalisation writes an operation that rounds in `rtz`, `rup` or `rdn` as `%old = fenv.round;
fenv.set.round <code>; <the operation in dyn>; fenv.set.round %old`. The exception mode and the
assumptions are kept; the flags are not touched, so an `observe` one raises what it would. `rna`, which
no environment holds, is refused by name. The legality checker refuses a static directed mode left in
legal code. An exact operation in any mode passes through.
**Alternatives:** *In selection* — the bracket is target-neutral IR, and every target without static
rounding (AArch64, x86-64's SSE) would write it again. *Merge adjacent brackets of one mode* — a
peephole for later; a static directed mode is rare in what front ends write.
**Why:** IR to IR with the IR's own operations, so the interpreter checks it (the legalised code runs
as the original does) and selection needs nothing new for it.

## D548. AArch64: `mrs`/`msr` of `FPCR` and `FPSR`, `fcmpe`, and nothing that rounds moves past them
*2026-12-12 · `aarch64.md` § Selection · Decided (Claude, 2026-12-12, D548)*

**Question:** how does AArch64 select the environment, and what keeps the machine's rounding where the
IR's is?
**Decision:** `fenv.round` is `mrs x, fpcr` and `ubfx x, x, #22, #2`; `fenv.set.round %m` is `ubfx` of
`%m`'s low two bits, `mrs`, `and` clearing the field, `orr … lsl #22`, `msr fpcr`; the flags the same
over `FPSR`'s bits 0 to 4. The other bits of both registers are left as they were. A signalling
comparison is `fcmpe`. `mrs` and `msr` have the `fpenv` effect in MIR. Selection defers a pure operation
to its one user only where nothing between them touches the environment, if it rounds: an `rne`
operation feeding the `dyn` operation of a static mode's bracket is computed before the bracket.
The MIR interpreter holds `FPCR` and `FPSR`, rounds by `FPCR.RMode` and raises into `FPSR`, with the
reference interpreter's rounding. Encodings are pinned from `clang -arch arm64 -c` and `otool -t`.
**Alternatives:** *`bfi` for the insertion* — one instruction fewer, a new MIR operation; `and` and
`orr` with a shifted operand exist. *Every float MIR operation with the `fpenv` effect* — nothing in MIR
moves an operation today, and selection is where order is decided.
**Why:** the cheapest correct sequences, and the environment's other controls (flush-to-zero, trap
enables a C library may set) survive cmit's writes.

## D549. An observed conversion to a narrow integer raises what the narrow conversion raises
*2026-12-12 · `mir.md` § Legalisation · Decided (Claude, 2026-12-12, D549)*

**Question:** `ftoi` raises invalid when the value is out of the result type's range and inexact when it
drops a fraction. Legalisation converts to the register's width first: `ftoi.s.sat i8, 300.5` is
`fcvtzs w` (in range, inexact) then a clamp — the wrong flags. What does it write under `observe`?
**Decision:** the flags are read before the register's conversion; after it, where the value is out of
the narrow range, the flags are written back as those from before with invalid added, and elsewhere
left as the conversion left them. A `poison` conversion's value is frozen for the test. A `trap` mode
traps there instead and needs nothing.
**Alternatives:** *Define `ftoi`'s flags by the register's conversion* — the IR's semantics would then
depend on the target's register widths.
**Why:** the IR's `ftoi` says what its own type does; legalisation keeps it.

## D550. cmit follows `FENV_ACCESS`; standard pragmas reach the parser as tokens
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D550). Supersedes D381's pragma half.*

**Question:** how does cmit honour `#pragma STDC FENV_ACCESS` and its scoping (§6.10.6p2, §7.6.1p2)?
**Decision:** the preprocessor turns a standard pragma (`#pragma STDC` or `_Pragma("STDC …")`) into one
token — an identifier no source can spell — that the parser reads where the pragma stands: at file
scope an external item, at the start of a compound statement a statement; anywhere else it is refused
with clang's words (`'#pragma STDC FENV_ACCESS' can only appear at file scope or at the start of a
compound statement`, and the same for the other two, where clang says `'#pragma fp_contract'` for
`FP_CONTRACT`). A malformed or unknown one is warned of with clang's words and dropped; its words are
not macro-expanded. Lowering follows the state: on, every floating operation is `dyn observe`, a
relational comparison signals, a conversion to an integer saturates (D556), constants fold only where
exact (D555), and an atomic floating step is the exchange loop's; off (and `DEFAULT`), `rne ignore` as
before. A compound statement's pragma holds to its end.
**Alternatives:** *Keep the pragmas dropped* (D381) — a program that sets the mode or reads the flags
would be outside what cmit translates, and C17's optional Annex F could not be claimed.
**Why:** the pragma is part of C17; the token is the smallest path from the preprocessor to the scope.

## D551. `FP_CONTRACT ON` is accepted and contracts nothing
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D551)*

**Question:** honour `FP_CONTRACT ON` by emitting `contract` and fusing a product into a sum?
**Decision:** no; the pragma is parsed and placed as the others, and in every state a product in a sum is
two operations, each rounded.
**Alternatives:** *Emit `contract`* — the IR's interpreter computes the unfused value whatever the
permission says, AArch64 would fuse, and the run tests hold the two equal (D191); a program's answer
would depend on the back end.
**Why:** §7.12.2 permits contraction and never requires it, so contracting nothing conforms in every
state, and the interpreter stays the reference.

## D552. `CX_LIMITED_RANGE ON` is accepted and changes nothing
*2026-12-12 · `cmit.md` § Complex · Decided (Claude, 2026-12-12, D552)*

**Question:** use the textbook complex formulas under `CX_LIMITED_RANGE ON`?
**Decision:** no; Annex G's algorithms (D442) in every state.
**Alternatives:** *The textbook formulas* — faster, and wrong exactly where the infinities and NaNs
Annex G recovers appear; the pragma permits them, it does not ask for them.
**Why:** one answer per program, the same as clang's `__muldc3`/`__divdc3` give.

## D553. `<fenv.h>` is inline over four builtins, with Darwin's values and layouts
*2026-12-12 · `c17.md` § 3.7 · Decided (Claude, 2026-12-12, D553)*

**Question:** `c17.md` said `<fenv.h>` would come "through the SDK": declare libSystem's `fe*`
functions, or lower them inline?
**Decision:** inline. cmit's header defines each of §7.6's eleven functions `static inline` over four
builtins, `__cmit_fenv_round`, `__cmit_fenv_set_round`, `__cmit_fenv_flags` and `__cmit_fenv_set_flags`,
which are the IR's environment operations. The macros are Darwin's values (an exception macro is its
`FPSR` bit, a rounding macro its `FPCR.RMode` field at bit 22); `fenv_t` is Darwin's `{ __fpsr, __fpcr }`
holding the flags and the mode, `fexcept_t` an `unsigned short`; `fesetround` of a mode it does not know
answers that mode (non-zero) and changes nothing, as libSystem's does. `FE_DFL_ENV` points at a default
`fenv_t` of the header's own. `FE_FLUSHTOZERO` is not defined and `FE_ALL_EXCEPT` is the five's OR
(§7.6p6): the IR keeps subnormals. `HUGE_VAL`, `INFINITY` and `NAN` become clang's value builtins, which
raise nothing where `FENV_ACCESS` is on, where the constant quotients they were (D384) raised
divide-by-zero and invalid.
**Alternatives:** *libSystem's functions* — a call per `fetestexcept`, and the interpreter would need
host functions for a library; libSystem's `_FE_DFL_ENV` has no copy in the interpreter.
**Why:** the environment is the machine's registers, which both cmit's and clang's code read; inline
code is shorter than a call and runs in the reference interpreter as everything else does. A `fenv_t`
crossing between cmit's and libSystem's functions carries the mode and the flags; `FPCR`'s other
controls are left alone by cmit's writes.

## D554. `FLT_ROUNDS` reads the mode in force
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D554)*

**Question:** `<float.h>`'s `FLT_ROUNDS` was the constant 1. What is it now the mode can change?
**Decision:** `(__builtin_flt_rounds())`, as clang's header has it: the mode's code read, `(code + 1) &
3`, which is C's numbering (0 toward zero, 1 nearest, 2 upward, 3 downward).
**Why:** §5.2.4.2.2p8 makes `FLT_ROUNDS` the mode in force.

## D555. Where `FENV_ACCESS` is on, a constant expression folds only where folding raises nothing
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D555)*

**Question:** F.8.4 says an arithmetic constant expression outside a static initializer is evaluated
as if while the program runs where the pragma is on. Does cmit stop folding?
**Decision:** the checker still folds every constant expression in its type's format, to nearest; a
static initializer takes the fold (F.8.5's translation time). Elsewhere, where the pragma is on,
lowering uses a fold only where computing it raised no flag: a floating constant, a value builtin, an
operation over such that is exact, a conversion that is exact, and an integer from floating values only
where those stand and a relational comparison has no NaN. Anything else is lowered as operations, which
round in the mode in force and raise their flags. Exactness is tested on the host with `sysl.fenv`'s
flags.
**Alternatives:** *Never fold under the pragma* — `1.0 + 2.0` would become an addition for nothing; an
exact result is the same in every mode and raises nothing, so folding it is "as if".
**Why:** F.8.4 and F.8.5 to the letter (clang agrees on every case the tests hold), with no folding
lost where the result could not differ.

## D556. Where `FENV_ACCESS` is on, a value out of an integer's range converts saturated
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D556)*

**Question:** C leaves converting a floating value an integer cannot hold undefined (cmit: poison,
D380); Annex F (F.4) says it raises invalid and gives an unspecified value. What does cmit give?
**Decision:** where the pragma is on, `ftoi.*.sat` with `observe`: the nearest end of the integer's range
(0 for a NaN) and invalid, for every integer width, `char` and `short` included; `-fcheck` still traps.
Off, poison as before. clang converts to `int` and truncates for a narrow type, raising nothing for
`(signed char)300.0` (44); cmit gives 127 and raises invalid, which Annex F asks for.
**Alternatives:** *Poison* — not an unspecified value: a later decision on it would be undefined.
**Why:** a defined value and the flag Annex F promises, at no cost on AArch64 (`fcvtzs` saturates).

## D557. `__STDC_IEC_559__` is defined on Darwin
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D557)*

**Question:** may cmit claim Annex F?
**Decision:** yes, on Darwin: `float` and `double` are binary32 and binary64, the operators and
conversions are IEEE's in every mode with their flags, `FENV_ACCESS` and `<fenv.h>` are whole, constant
expressions follow F.8, a relational comparison signals, a conversion out of range raises invalid, and
libSystem's maths functions are Annex F's. `long double` is `double`'s format, which F.2 allows. Clang
does not define the macro on Darwin. Bitty8's soft-float target does not define it.
**Alternatives:** *Leave it undefined, as clang does* — the user asked for every optional part of C17.
**Why:** each requirement of Annex F is met and tested; the claim is honest.

## D558. Where `FENV_ACCESS` is on, a relational operator is the signalling comparison
*2026-12-12 · `cmit.md` § Floating point · Decided (Claude, 2026-12-12, D558)*

**Question:** which comparison does each C operator lower to where the flags are observed?
**Decision:** `<`, `<=`, `>`, `>=` and their negations are `fcmp.P.signal` (F.3, IEEE 754's relational
predicates); `==`, `!=`, a truth test, `isless` and its kin are quiet; the classification macros
(`isnan`, `fpclassify`) ignore the flags, raising nothing even for a signalling NaN (IEEE 754 §5.7.2).
**Why:** what F.3 and IEEE 754 say, and what clang's strict mode does on every case the tests hold.

## D559. A standard pragma's diagnostics stand where clang's do
*2026-12-13 · `cmit.md` § Floating point · Decided (Claude, 2026-12-13, D559). Refines D550.*

**Question:** D550 took clang's words for a misplaced or malformed standard pragma; at which column
does each diagnostic stand?
**Decision:** clang's, measured with `clang -fsyntax-only` on this machine. A misplaced `#pragma STDC`
is refused at the pragma's name (`#pragma STDC FENV_ACCESS ON` at `FENV_ACCESS`), however the
directive is spaced; an unknown name is warned of at the name, a bad switch at the switch, a word after
the switch at that word, and a missing name or switch just past the last word. A `_Pragma` operator's
every diagnostic stands at the operator, as clang's first line does (clang adds a note into its scratch
buffer, which cmit has no counterpart of). The words stay D550's, `'#pragma STDC FP_CONTRACT'` among
them where clang says `'#pragma fp_contract'`.
**Alternatives:** *Every diagnostic at `STDC`* — what was built first: one place for all, but a reader
of a long directive is pointed at the wrong word, and the column differs from the tool beside it.
**Why:** a diagnostic points at what is wrong; clang already chose those places, and agreeing with it
costs a span per word.

## D560. EMIT has its own object format, linker and dumper, beside the system path
*2026-12-12 · `toolchain.md` · Decided (Claude, 2026-12-12, D560) · supersedes D37*

**Question:** the user's goal is "my own c17 compiler with no dependencies outside sysl from front to
back", and they asked for the system format "as we do now, but give the option to use our own object
format, and our own linker". D37 said no general linker. What replaces it?
**Decision:** EMIT writes either Mach-O (the default, linked by `clang`) or its own format, which its own
linker turns into a signed macOS/arm64 executable. The system path stays the default until EMIT's does
everything it does.
**Alternatives:** *Only a Mach-O-reading linker* — it would keep Mach-O as EMIT's own interchange format,
with its paired addends, 24-bit symbol indices and two-level namespace in every object. *Replace the
system path* — interop with clang's objects (the struct-ABI tests link both) would be lost until the
linker reads Mach-O.
**Why:** an own format is what lets every later target share one linker; keeping the system path keeps
interop and gives the differential tests their oracle.

## D561. The format lives in `obj/`; the linker and the dumper are members; no archiver yet
*2026-12-12 · `toolchain.md § The tools` · Decided (Claude, 2026-12-12, D561)*

**Question:** bitty8 has a member per tool. Is EMIT's format a new member, and does the job need an
archiver?
**Decision:** the format's writer, reader and verifier, and the relocation engine, are in `obj/` beside
the Mach-O writer; `ld/` (`emit-ld`) and `objdump/` (`emit-objdump`, `emit-nm`, `emit-size`) are new
members. No archiver: libSystem is a dylib and EMIT builds no library yet.
**Alternatives:** *A member `eobj/`* — it would read the same object model through a second import and
duplicate `obj`'s checks; bitty8 keeps its format in `obj/` too. *An archiver now* — nothing would use it.
**Why:** one object model, written by two writers, is D179's design; a tool with no user is untested.

## D562. A header and a directory of fixed-record tables, mmap-able and versioned
*2026-12-12 · `toolchain.md § The object format` · Decided (Claude, 2026-12-12, D562)*

**Question:** how is the file laid out?
**Decision:** a 64-byte header (PNG-style magic `\x89EMO\r\n\x1a\n`, a major version, a flags word, the
file's size), then a directory of tagged tables; every table an array of fixed-size records or a blob,
at an 8-aligned offset, little-endian. Tags with the high bit set are ancillary (skipped by a reader that
does not know them); others unknown are refused. Each table states its record size, so a later version
may lengthen records and an old reader reads the prefix it knows.
**Alternatives:** *bitty8's sequential layout* (each section followed by its bytes) — it must be parsed
front to back and cannot be used in place. *ELF's* fixed header and section table — every table is a
section with flags and links, which is general but makes the reader interpret a graph; Mach-O's load
commands are the same problem. *A varint-packed format* — smaller, but no in-place use.
**Why:** a reader that only bounds-checks offsets can use a mapped file directly; growth goes in
ancillary tables (debug information will be one) without breaking old readers, and the magic catches
text-mode damage as PNG's does.

## D563. Every relocation carries its addend; the field holds zeros
*2026-12-12 · `toolchain.md § Relocations` · Decided (Claude, 2026-12-12, D563)*

**Question:** where does an addend live?
**Decision:** in the relocation record, an `i64`, always (ELF's RELA); the patched bytes hold zeros.
**Alternatives:** *Mach-O's mix* — in the bytes for data, in a paired `ADDEND` record for branches and
pages, refused for GOT loads. *ELF REL* — in the bytes, which caps an addend at the field's width.
**Why:** one rule for every kind and target; the linker never decodes an instruction to find a number.

## D564. An object carries its target's link description
*2026-12-12 · `toolchain.md § The target block` · Decided (Claude, 2026-12-12, D564)*

**Question:** how does a target-neutral linker know what a relocation does and what code to write for
a stub or an island?
**Decision:** each object holds its target's description: the relocation kinds as a table (formula,
scale, width, check, bit fields), the pointer kind, and code templates for an import stub and a branch
island with their own relocations. The linker and the dumper contain no per-target code; every input of a
link must carry an identical description, and an output writer is chosen by the target's name.
**Alternatives:** *A table per target compiled into the linker* (lld, BFD) — each new target edits the
linker, and the linker must import every target. *Embed only a target id* — the same, with the table
looked up. *Embed relocation semantics as code* (a tiny bytecode) — more general than any target needs.
**Why:** about 300 bytes per object buys a linker and a dumper that work for targets they have never
seen, a test that can link objects of a made-up target, and relocation semantics versioned with the
object that uses them.

## D565. Six formulas, a scale, a checked width, and scattered fields
*2026-12-12 · `toolchain.md § The target block` · Decided (Claude, 2026-12-12, D565)*

**Question:** what does a relocation kind's description say?
**Decision:** a formula (`abs`, `pcrel`, `page`, `pageoff`, `got.page`, `got.pageoff`), the bytes it
patches, a scale (the value must be a multiple of 2^scale and is shifted by it), the width that is left
and whether it is checked signed, unsigned or wraps, a branch flag, and up to four bit fields. One routine
applies every kind; a value out of range is an error naming the range.
**Alternatives:** *BFD's `howto`* — the same idea, but with a special function per target beside it,
which is where the real work ended up. *A kind per instruction encoding with code* (lld) — exact, and
written again for every target.
**Why:** AArch64's six kinds fit with nothing left over, and so do the split immediates of 32-bit
targets; RISC-V's `hi20`/`lo12` will add a rounding formula, which is a new formula number, not new code.

## D566. Strong over weak over common; duplicates refused; locals private; every error reported
*2026-12-12 · `toolchain.md § The linker` · Decided (Claude, 2026-12-12, D566)*

**Question:** how are global names resolved?
**Decision:** a strong definition beats a weak one, which beats a common one; two strong definitions are
an error naming both objects; of two weak ones the first wins; commons of one name merge to the largest
size and alignment; a local is seen only in its object. Every error a step finds is reported before the
link stops, as bitty8's linker does.
**Alternatives:** *ELF's rule that a common symbol beats a weak definition* (some linkers) — a weak
definition is a definition, and a common one only a tentative one; ld64 agrees with EMIT here.
**Why:** it is what C programmers expect, and stating it once settles the cases where linkers differ.

## D567. Undefined names are resolved against the SDK's `.tbd` of libSystem
*2026-12-12 · `toolchain.md § The linker` · Decided (Claude, 2026-12-12, D567)*

**Question:** how does the linker know a name is libSystem's?
**Decision:** it reads the SDK's text stub `usr/lib/libSystem.B.tbd` (every document, the `exports` and
`reexports` entries for `arm64` and `arm64e` macOS), and binds what it finds there to libSystem by
two-level namespace; a name found nowhere is an error naming every object that refers to it. The SDK is
`--syslibroot`'s or `xcrun`'s; its version comes from `SDKSettings.json`.
**Alternatives:** *Bind every undefined name blindly* — a typo would link and fail at launch with
dyld's message. *Read the dyld shared cache* — the real libraries are not on disk on modern macOS.
**Why:** the error is reported where `ld` reports it, with the referrers named.

## D568. Chained fixups, non-lazy stubs, macOS 12.0
*2026-12-12 · `toolchain.md § Mach-O executable` · Decided (Claude, 2026-12-12, D568)*

**Question:** how are pointers and imports bound in the executable?
**Decision:** `LC_DYLD_CHAINED_FIXUPS` in `DYLD_CHAINED_PTR_64_OFFSET` with `DYLD_CHAINED_IMPORT`; every
import is reached through `__got` (a stub loads its entry and branches), with no lazy binding and no
`__stub_helper`; the minimum macOS is 12.0, the first that reads this pointer format. A bind's addend must
fit its 8 bits and a fixup must sit at a multiple of 4; anything else is refused.
**Alternatives:** *Classic rebase and bind opcodes* (`LC_DYLD_INFO_ONLY`) — older, larger, and what Apple
is leaving. *Lazy binding* — a writable stub helper and a second binding path, for a start-up saving the
modern dyld no longer needs.
**Why:** it is what Apple's own linker writes for macOS 12 and later, and the smaller of the two.

## D569. EMIT signs the executable itself
*2026-12-12 · `toolchain.md § The signature` · Decided (Claude, 2026-12-12, D569)*

**Question:** arm64 macOS runs no unsigned code; who signs?
**Decision:** `emit-ld` writes the linker signature: a SuperBlob with one CodeDirectory (version
`0x20400`, `adhoc | linker-signed`, SHA-256 of each 4 KiB page, the executable segment), hashed with
`sysl.crypto.sha256`. The UUID is a hash of the image, so equal links are equal files.
**Alternatives:** *Run `codesign -s -`* — a dependency outside sysl, the thing the goal removes.
**Why:** the signature is a few dozen lines; `codesign -v` checks it in the tests.

## D570. Branch islands per span of code; no dead stripping yet
*2026-12-12 · `toolchain.md § The linker` · Decided (Claude, 2026-12-12, D570)*

**Question:** what happens to a branch that cannot reach, and does the linker drop unused sections?
**Decision:** the code region is cut into spans of at most half the branch's reach at input boundaries,
with an island area after each span; a branch that cannot reach its target goes through its span's island
for that target, and the layout is repeated until no new island is needed. A single input whose code is
larger than half the reach is refused. No dead stripping: an EMIT object has one text section per unit,
so a section-level collector would find nothing to drop until there are sections per function.
**Alternatives:** *ld64's thunks placed in a second pass over atoms* — the same idea at a finer grain.
*Refuse a program larger than the reach* — 128 MiB is far, but a refusal is a cliff.
**Why:** islands cost nothing for a program that fits (one span, an empty area) and work for one that
does not.

## D571. Thread-locals are refused by name; a weak symbol defined nowhere is 0
*2026-12-12 · `toolchain.md § Thread-locals and weak references` · Decided (Claude, 2026-12-12, D571)*

**Question:** what does the linker do with what it does not lay out?
**Decision:** the format marks a thread-local symbol and the linker refuses one, naming it and its object
(an import libSystem lists as thread-local too). A weak undefined symbol that nothing defines is address
0: a GOT entry or a pointer may hold it, a pc-relative reference refuses it.
**Why:** a wrong program must not link; TLV descriptors wait for cmit's thread-locals to reach the back
end. **Superseded for thread-locals by D619** (the weak-symbol half stands).

## D572. `--obj=<macho|emit>` and `--ld=<system|emit>`
*2026-12-12 · `toolchain.md § cmit`, `driver/cli.sysl` · Decided (Claude, 2026-12-12, D572)*

**Question:** how does `cmit` choose the format and the linker?
**Decision:** `--obj=macho|emit` and `--ld=system|emit`; `--ld=emit` implies `--obj=emit`; `--obj=emit`
on a link with the system linker, and `--obj=macho` with `--ld=emit`, are refused, since neither linker
reads the other's objects. With `--ld=emit`, `-lc`, `-lm` and `-lSystem` are accepted (they are
libSystem), `-L` is accepted, and archives and other libraries are refused.
**Alternatives:** *clang's `-fuse-ld=`* — it names a program to run, where EMIT's linker is a library
call.
**Why:** two words, each naming one choice, and every combination that cannot work refused.

## D573. Visibility is in the model; hidden is `N_PEXT` in Mach-O
*2026-12-12 · `obj/object.sysl` · Decided (Claude, 2026-12-12, D573)*

**Question:** the format has a visibility per symbol; where does it come from?
**Decision:** the object model's `Symbol` has `vis` (default or hidden) and `tls`, both with defaults, so
every existing writer of a symbol is unchanged; the Mach-O writer writes a hidden global as private
extern (`N_PEXT`) and refuses a thread-local one; EMIT's executable exports only
`__mh_execute_header`, so hidden changes nothing there yet.
**Why:** a format field the model cannot hold could not round-trip.

## D574. `cstring` sections are not merged yet
*2026-12-12 · `toolchain.md § Not built yet` · Decided (Claude, 2026-12-12, D574)*

**Decision:** equal strings of two objects stay two copies.
**Why:** merging needs offsets of each string within a section mapped through relocation addends; the
saving is small next to the rest of this work. **Revisit when:** a benchmark's size matters.

## D575. An alignment above the 16 KiB segment page is reduced to the page, with a warning
*2026-12-13 · `toolchain.md § Mach-O executable` · Decided (Claude, 2026-12-13, D575)*

**Question:** a test of `_Alignas(65536)` data linked by EMIT's linker ran with the object at 16384
modulo 65536: the layout aligned the link-time address, but the loader slides a position-independent
executable by whole 16 KiB pages, which undoes any alignment above a page. What does the linker do?
**Decision:** a section or common symbol asking for more than 16 KiB is placed at 16 KiB, and the link
says so as a warning (`… asks for alignment 65536, and an executable the loader slides keeps only
16384; it is aligned to 16384`); `emit-ld` and `cmit --ld=emit` print it and the link succeeds.
**Alternatives:** *Refuse the link* — valid C would not link where the system's linker links it.
*Keep laying out the larger alignment* — the bug found: the claim is false at run time.
**Why:** Apple's linker does the same ("reducing alignment of section … because it exceeds segment
maximum alignment"), checked with clang on this machine; a warning keeps the program working and the
reduction visible.

## D600. The C library's floating functions the interpreter hosts include `fma`
*2026-12-13 · `interpreter.md` § Calls out of the module · Decided (Claude, 2026-12-13, D600)*

**Question:** cmit's `<math.h>` declares `fma` and `fmaf`, which a program reaching the environment
calls (C17 §7.12.13, Annex F.10.10.1) and which the interpreter did not host, so such a program ran
natively but not in the reference. Lower `fma` to the IR's `fma` in the front end, or host it?
**Decision:** host it, as `fmod`, `sqrt` and `fabs` are: `fma`/`fmaf` are the IR's `fma` in `dyn
observe`, rounding once in the mode in force and raising there, which is what libSystem's do.
**Alternatives:** *A builtin in the header* (`#define fma __builtin_fma`) — would make the call an
instruction natively too; worth doing for speed later, but it changes code generation, which this
item's benchmark holds still, and the host function is needed for a program that takes `fma`'s address.
**Why:** the reference interpreter must run what the machine runs (D191); one host entry per function
the corpus reaches is the existing pattern.

## D610. A thread-local's address is an operand, at an offset too, and never an initialiser
*2026-12-13 · `ir.md § Functions, globals and attributes` · Decided (Claude, 2026-12-13, D610)*

**Question:** `ir.md` let `@x` of a `thread_local` global appear "only as an operand of an operation,
never in a global's initialiser or a constant expression". Is `ptr.add(@x, k)` as an operand a constant
expression it forbids, and who checks the rule?
**Decision:** `@x` and `ptr.add(@x, k)` are both operands, meaning the running thread's copy (plus `k`);
the verifier refuses either in a global's initialiser or piece, naming both globals (`` `@p`: the
initialiser holds the address of the thread-local `@t`, which is no constant ``). The attribute is
written `thread_local` among a global's others, in any order, and printed after `constant`.
**Alternatives:** *Refuse `ptr.add(@x, k)` as an operand*: the optimiser folds `ptr.add @x, k` into
that form, so every folding rule would need a thread-local exception, and the back end adds `k` to the
thread's address either way. *An explicit `tls.addr @x` operation* (LLVM 17's `llvm.threadlocal.address`):
it exists in LLVM because a coroutine may resume on another thread, so the address must be recomputed
after a suspension; EMIT has no suspension, so the operation would carry nothing the constant does not.
**Why:** one rule, at one place (the initialiser), where the address really is not a constant; in code
the address is constant for the run of one function (D612).
**Revisit when:** a suspension point (coroutines, fibers that migrate) arrives: then the address must
be an operation whose result is not reused across one.

## D611. A thread-local is never `common`; a tentative one is a zero definition
*2026-12-13 · `ir.md § Functions, globals and attributes`, `c17.md § 3.3` · Decided (Claude, 2026-12-13, D611)*

**Question:** C17 allows `_Thread_local int x;` at file scope as a tentative definition. Is it common?
**Decision:** no. cmit makes every tentative definition an ordinary zero definition already, and the
verifier refuses a `thread_local` global with `common` linkage (`` `@t`: a thread-local global cannot
be `common` ``).
**Alternatives:** *Common thread-locals*: Mach-O has no thread-local common symbol, and clang (which
defaults to `-fno-common`) emits `_Thread_local int x;` as a definition in `__thread_bss` (checked with
`clang -c` and `nm -m`).
**Why:** what clang does, what the object formats can say, and two definitions of one thread-local in
two units are then the duplicate-symbol error they should be.

## D612. Inside the code a thread-local's address is a constant
*2026-12-13 · `ir.md § Functions, globals and attributes`, `opt/` · Decided (Claude, 2026-12-13, D612)*

**Question:** may the optimiser treat `@x` of a thread-local as it treats any global's address —
fold, compare, hoist, propagate it into a callee through inlining?
**Decision:** yes, everywhere in code. A function runs on one thread from entry to return, and a call
runs on its caller's thread, so every evaluation of `@x` that one activation (and everything it calls)
makes is the same address. The thread changes only across a thread boundary, which is no IR operation:
`pthread_create` takes a function's address and runs it elsewhere, and that function computes its own
`@x`. Memory analysis needs nothing either: a thread-local whose address does not escape is reachable
by no other thread at all, which is stronger than for an ordinary global.
**Alternatives:** *Treat it as unknown per evaluation*: forbids hoisting it out of a loop, the one
optimisation that matters for it (D616), and buys nothing in a model with no suspension.
**Why:** sound in EMIT's model, and it makes the address an ordinary value for every pass, which is the
point of not giving it its own operation (D610).
**Revisit when:** coroutines (D610's revisit).

## D613. The interpreter runs one thread, so a thread-local is one object
*2026-12-13 · `interpreter.md § Memory` · Decided (Claude, 2026-12-13, D613)*

**Question:** what does the reference interpreter do with a thread-local?
**Decision:** it lays it out and initialises it as any global: the interpreter runs one thread, and a
program's one thread sees one copy. Its address is the same from every function; an imported one has an
address and no bytes, and a constant one is read-only, as for any global.
**Alternatives:** *A copy per simulated thread*: the interpreter has no threads to give copies to.
**Why:** a single-threaded program that uses thread-locals must run identically in the interpreter and
on the machine (D191), and it does when the one thread's copy is the global.
**Revisit when:** the interpreter hosts `pthread_create` (each thread then needs its own copy, made
fresh from the initialiser).

## D614. `_Thread_local`'s refusals speak as clang does; the rest as cmit already did
*2026-12-13 · `c17.md` row 7 · Decided (Claude, 2026-12-13, D614)*

**Question:** what does cmit say of each misuse of `_Thread_local`?
**Decision:** clang's words where clang has them: `cannot combine with previous 'X' declaration
specifier` beside `typedef`, `auto` or `register` (at the later word); `'_Thread_local' is only allowed
on variable declarations` on a function and on a parameter; `'_Thread_local' variables must have
global storage` in a block without `static` or `extern`; `thread-local declaration of 'x' follows
non-thread-local declaration` and its converse; `invalid storage class specifier in function declarator`
in an old-style declaration list; `'_Thread_local' ignored on this declaration` on one with no
declarator. Where cmit already has its own words for every storage class they stand: a second
`_Thread_local` is an error (`'_Thread_local' after '_Thread_local': a declaration has at most one storage
class`, where clang only warns, but C17 §6.7.1p2 allows one storage class besides the `static` or `extern`
beside it); in a member declaration, `'_Thread_local' cannot appear in a member declaration`; and `&x` of
a thread-local in a static initializer is the existing `the initializer of an object with static storage
must be a constant` (clang: `initializer element is not a compile-time constant`), since a thread-local's
address is no address constant (§6.6p9).
**Why:** the brief's rule (clang's words where it has them) without making one storage class speak
differently from the others where cmit has its own.

## D615. A thread-local's access is one operation the allocator sees as no call
*2026-12-13 · `aarch64.md § Selection`, `a64/ops.sysl`, `backend/target.sysl` · Decided (Claude, 2026-12-13, D615)*

**Question:** Darwin reaches a thread-local by loading its descriptor's address into `x0` and calling
through the descriptor's first word, which answers the address in `x0` and keeps every register but `x0`,
`x16`, `x17` and `x30` (dyld's `tlv_get_addr`; LLVM's `CSR_Darwin_AArch64_TLS`). How does the back end
model it, and does the allocator exploit the narrow clobber set?
**Decision:** one MIR operation, `tlv @x + off`, whose result is any 64-bit register. It encodes as
`adrp x0`/`ldr x0` (the descriptor's slot, `TLVP_LOAD_*`), `ldr x16, [x0]`, `blr x16`, then the offset
added into the result; when the result is not `x0`, `x0` is pushed before (`str x0, [sp, #-16]!`) and
popped after, so the operation destroys no register the allocator hands out. To the allocator it is
therefore no call at all (`is_call` false): no value is spilled or moved to a callee-saved register around
it. A new `Target` hook, `calls_out`, tells the frame pass that it writes below `sp` and returns through
`x30`, so a function whose only call is a `tlv` keeps its frame record and gets no red zone. The flags are
clobbered (`FuClobbers`), its memory effects none. The call goes through `x16`, not clang's `x8`, so it
destroys only what the ABI lets it (spec fix: `aarch64.md` said `x8`).
**Alternatives:** *A call with a register mask and a fixed `x0` result* (LLVM): the allocator here splits
each bank into call-clobbered and callee-saved parts (D130) and cannot move a value out of a register an
operation fixes (D488), so a fixed `x0` would have to be a full call, destroying `x0`–`x17` and the
vector temporaries. *A full call*: correct but wasteful in exactly the loops thread-locals live in.
**Why:** the narrow clobber set is honoured without teaching the allocator per-operation masks; the cost
is three instructions when the result is not `x0`.
**Revisit when:** the allocator learns per-operation clobber masks or register hints: then the result can
be pinned to `x0` when free and the push dropped.

## D616. The address is computed once per function at -O1, at its entry
*2026-12-13 · `aarch64.md § Selection`, `a64/select.sysl` · Decided (Claude, 2026-12-13, D616)*

**Question:** where is a thread-local's address computed — at each use, or shared?
**Decision:** at `-O0` each use is its own `tlv`. Above `-O0`, selection emits one `tlv` per thread-local
the function names, in its entry after the arguments, and every use reads it (an offset added with
`add`/`sub`, or through a register when it does not encode). Sound because a function runs on one thread
(D612); a loop over a thread-local makes no call.
**Alternatives:** *At the nearest common dominator of the uses*: saves the call on paths that never touch
the variable, at the cost of dominator trees in selection; *an IR operation the optimiser hoists*:
rejected with D610.
**Why:** simplest placement that turns every repeated access into a register read; the call is a few
instructions on its fast path.
**Revisit when:** a function touches a thread-local only on a cold path often enough to matter.

## D617. The object model holds a thread-local as its image; a format makes the descriptors
*2026-12-13 · `toolchain.md § Thread-locals`, `obj/object.sysl`, `obj/macho.sysl` · Decided (Claude, 2026-12-13, D617)*

**Question:** clang's Mach-O object holds a descriptor per thread-local (`_x` in `__thread_vars`) and the
image under `_x$tlv$init`. Does EMIT's object model hold descriptors?
**Decision:** no. The model has two section kinds for thread-local images, `tdata` and `tzero`, and the
existing symbol flag `tls`: a thread-local symbol is defined at its image. The Mach-O writer makes the
descriptors when it writes (`__tlv_bootstrap`, a zero key, the image's address, two `UNSIGNED`
relocations), renames the image `x$tlv$init` (local) and gives `x` to the descriptor, so the code's
`TLVP_LOAD_*` name it — byte for byte what clang writes in the images, the descriptor relocations and the
symbols (checked with `otool -s`, `otool -rv`, `nm -m`). A third kind, `tlv`, exists only for a writer's
or linker's descriptors; the EMIT format refuses it. `__thread_vars` is 8-aligned where clang writes 1:
it holds pointers the loader writes. A constant thread-local goes to the image too, as clang does.
**Alternatives:** *Descriptors in the model* (Mach-O's shape everywhere): the descriptor is Darwin's
run-time ABI, not what a thread-local is; ELF's TLS would need a different shape.
**Why:** the model says what a thread-local is; each format says how its platform reaches one.

## D618. In EMIT's format a thread-local kind reads the descriptor's slot
*2026-12-13 · `toolchain.md § The target block`, `obj/target.sysl`, `obj/emit_format.sysl` · Decided (Claude, 2026-12-13, D618)*

**Question:** how does the EMIT format say a code reference reaches a thread-local?
**Decision:** section kinds 6 `tdata` and 7 `tzero`; a relocation kind's flag bit 1 marks it thread-local.
Such a kind uses a GOT formula (`got.page`, `got.pageoff`): the linker gives each thread-local a slot
holding its descriptor's address, which the formula's G is. AArch64's table gains `tlv.page21` (6) and
`tlv.pageoff12` (7). The rules, each refused by name: a thread-local kind names only thread-local symbols
and only such a kind names one; a thread-local symbol is defined in `tdata`/`tzero` and only it lies there;
a thread-local is never common; a thread-local kind uses a GOT formula and is no branch.
**Alternatives:** *New formulas `tlv.page`/`tlv.pageoff`*: the arithmetic is the GOT's exactly; *relaxing
the `ldr` to `add` in the linker, as Apple's does*: per-target instruction knowledge, which the linker
carries none of (D564).
**Why:** no new arithmetic, one flag, and the linker stays target-blind.

## D619. EMIT's linker lays out the descriptors and keeps the load form
*2026-12-13 · `toolchain.md § Thread-locals`, `ld/link.sysl`, `ld/macho_exe.sysl` · Decided (Claude, 2026-12-13, D619)*

**Question:** what does `emit-ld` do with thread-locals, which D571 refused?
**Decision:** every symbol of one name is thread-local or none is (`symbol 'x' is thread-local in a.o and
not in b.o`); a thread-local import from the dylib is still refused (libSystem exports none). Each
thread-local definition the link keeps gets a descriptor in `__DATA,__thread_vars`
(`S_THREAD_LOCAL_VARIABLES`): its first word a chained bind to libSystem's `__tlv_bootstrap`, its third the
image's offset from the start of the images; the images go to `__thread_data` (`S_THREAD_LOCAL_REGULAR`)
then `__thread_bss` (`S_THREAD_LOCAL_ZEROFILL`), before `__bss`, and the header says
`MH_HAS_TLV_DESCRIPTORS` — Apple's layout, checked with `otool -lv` and `dyld_info -fixups`. A
thread-local kind's slot is a GOT entry rebased to the descriptor; a pointer in an image is a rebase.
The executable's symbols are `x` at its descriptor and `x$tlv$init` at its image, as Apple's.
A thread-local kind against a weak thread-local defined nowhere is refused. D571's refusal is lifted.
**Alternatives:** *Relax `ldr` to `add` of the descriptor* (Apple's): saves a load, but the linker would
need to know the instruction (D618).
**Why:** programs with thread-locals link and run on several threads with EMIT's linker as with Apple's.

## D620. Thread-locals in an EMIT object `emit-objdump` shows
*2026-12-13 · `toolchain.md § The dumper` · Decided (Claude, 2026-12-13, D620)*

**Decision:** `nm` letters `d`/`b` for `tdata`/`tzero` (as GNU `nm` shows `.tdata`/`.tbss`); `size` counts
them as data and bss; a kind's line says `thread-local`.

## D621. A thread-local's alignment above 16 is the loader's to keep, as for clang
*2026-12-13 · `c17.md § 3.3` · Decided (Claude, 2026-12-13, D621)*

**Question:** `_Alignas(4096) _Thread_local char a;` — can EMIT promise the alignment?
**Decision:** cmit and both linkers lay the image out at the asked alignment within the template, as
clang and Apple's linker do; each thread's copy is allocated by dyld, which keeps 16 (a clang-built program
printed `&a % 4096 == 2048` in secondary threads, checked). EMIT neither refuses nor warns, as clang does
not; the run tests hold alignments up to 16.
**Alternatives:** *Refuse above 16*: valid C that clang accepts would not compile. *Warn*: no platform
tool warns, and EMIT cannot fix it.
**Why:** a platform limit EMIT cannot lift; matching clang keeps programs portable between the two.
**Revisit when:** EMIT allocates thread storage itself (its own loader or ELF).

## D640. `<threads.h>` is cmit's own: `static inline` over libSystem's pthreads, with pthreads' layouts
*2026-12-13 · `c17.md` § 2 (12) and § 4 (b8), `cmit.md` § Headers · Decided (Claude, 2026-12-13, D640)*

**Question:** libSystem has no `<threads.h>` and the SDK none, so clang on Darwin defines
`__STDC_NO_THREADS__`. cmit is to have every optional part of C17. How do §7.26's functions exist at
link time, and what are its types?
**Decision:** cmit's header, compiled into cmit like the others (D187), defines every type as its
pthread counterpart's layout — `thrd_t` a pointer (`pthread_t`), `mtx_t` a `long` and 56 bytes
(`pthread_mutex_t`), `cnd_t` a `long` and 40 (`pthread_cond_t`), `once_flag` a `long` and 8
(`pthread_once_t`, with `ONCE_FLAG_INIT` its `PTHREAD_ONCE_INIT`), `tss_t` an `unsigned long`
(`pthread_key_t`) — and every function as a `static inline` one over the matching pthread call, as
`<fenv.h>` is over the IR's environment operations (D553). The enumeration constants are numbered as
glibc, musl and yalibc number them (`mtx_plain` 0, `mtx_recursive` 1, `mtx_timed` 2; `thrd_success`
0 to `thrd_timedout` 4); `TSS_DTOR_ITERATIONS` is libSystem's `PTHREAD_DESTRUCTOR_ITERATIONS`, 4.
**Alternatives:** *(a) inline wrappers over types of cmit's own* — a clang unit, which can only speak
pthreads on Darwin, could not share a mutex or a thread with cmit's code. *(b) a runtime object cmit
links into every program* (a C file it compiles, or IR) — a second artifact for the driver, both
linkers and every test harness to carry, for functions of one or two lines each; it would also be a
second definition of `thrd_create` the day a libc supplies one. *(c) a `pthread.h` of cmit's own with
`threads.h` over it* — the SDK's renames and attributes are what D187 keeps out, and a program
asking for `<threads.h>` should not get POSIX's names. yalibc's `<threads.h>` is single-threaded and
built for Bitty8 with types of its own (`thrd_t` a byte); its ABI is not Darwin's and cannot be, but
its constants and the shape of its answers (`mtx_init` refusing an unknown type with `thrd_error`,
`mtx_timedlock` not reading the deadline of a mutex it can take) are kept the same.
**Why:** on Darwin the only thread ABI is pthreads', so being layout-identical to it is what lets C
code of any compiler share cmit's objects, and the test that a clang unit locks cmit's mutex, joins its
threads and reads its keys holds it so. Inline functions need nothing at link time beyond libSystem,
so both linkers (D572) and every existing build path work unchanged. As with `<fenv.h>` and
`<stdatomic.h>` (D509), `&thrd_create` in two units are two addresses; C's library-function address
rule (§7.1.4) is met within a unit. LLVM's world answers this with a libc's own `threads.h`
(glibc's types are unions over pthread's, the same choice); where the platform has none, clang has
no answer at all, which is the point to improve on.

## D641. The pthread functions are declared inside the bodies that call them
*2026-12-13 · `cmit.md` § Headers · Decided (Claude, 2026-12-13, D641) · **Superseded by D780
(2026-12-16)**: `<threads.h>` includes the SDK's `<pthread.h>`*

**Question:** the header's functions call `pthread_create`, `nanosleep`, `sched_yield` and the rest,
names ISO C does not reserve, so a strictly conforming program may use them. Where are they declared?
**Decision:** each as a block-scope `extern` declaration inside the body that calls it, every pointer
parameter `void *` (so one declaration fits every caller, and none needs a pthread type's name); the
parameters of the header's own functions are spelled in the implementation's namespace (`__mtx`).
None of POSIX's names is then visible at file scope: a program may name its own types, tags, members
and block-scope objects after them, or declare one compatibly. What is left is pinned by tests: a
file-scope declaration of one with another type, or an object of the name, is refused (they share a
linkage with the header's), and an object-like macro of the name defined *before* the header rewrites
its declaration.
**Alternatives:** *file-scope declarations* — every name visible and clashing with a program's own
use of it anywhere. *A link name in the implementation's namespace* (`__asm("_pthread_create")` on a
`__cmit_pthread_create`, or a reserved-prefix rule in lowering) — would close the last two gaps, at
the price of a front-end feature D187 chose not to need; libSystem exports no reserved aliases of its
own, so the symbol is `_pthread_create` either way and a program defining a function of that name
still interposes at link time, as it would under any C library on Darwin.
**Why:** it removes the visible pollution with no compiler change, and the remaining cases are ones
the program would meet against any libc that implements `<threads.h>` inline. **Revisit when:** cmit
grows link names for another reason; the header then moves to them.

## D642. Darwin's errors map to §7.26's answers as each function's paragraph allows
*2026-12-13 · `cmit.md` § Headers · Decided (Claude, 2026-12-13, D642)*

**Question:** pthread calls answer `errno` codes; §7.26 answers `thrd_success`, `thrd_busy`,
`thrd_error`, `thrd_nomem` or `thrd_timedout`, but each function only some of them. What maps to what?
**Decision:** per function, only to the answers its paragraph lists: `EBUSY` (16) is `thrd_busy` for
`mtx_trylock`; `ETIMEDOUT` (60) is `thrd_timedout` for `cnd_timedwait`; `ENOMEM` (12) and `EAGAIN`
(35) are `thrd_nomem` for `thrd_create` and `cnd_init` (and a failed `malloc` of the start record
is `thrd_nomem`); everything else, in every function, is `thrd_error`. `mtx_init` answers
`thrd_error` for any type but `mtx_plain` and `mtx_timed`, each with or without `mtx_recursive`,
touching nothing. `thrd_sleep` answers -1 when `nanosleep` fails with `EINTR` (read through libSystem's
`__error`) and -2 for any other failure (a nanosecond count outside [0, 10⁹), a negative second
count); `thrd_equal` answers `pthread_equal`'s 1 or 0.
**Alternatives:** *glibc's one table for all* (`EAGAIN` is `thrd_error` there) — `pthread_create`'s
`EAGAIN` is "the system lacked the resources", which is what `thrd_nomem` reports, as musl has it.
*Letting `thrd_busy` or `thrd_nomem` escape from a function not listed for them* — §7.26 says which
answers each function has; a caller's `switch` should not meet an answer the standard rules out.
**Why:** exact, per paragraph, and the run tests hold every answer. The failures libSystem will not
produce on demand are injected: a clang-built unit defines each function the header calls, the
static linker binds cmit's references to those before libSystem's, and each answers the code a test
sets or forwards through `dlsym(RTLD_NEXT, …)` (`tests_threads_native.sysl` § failures, injected).

## D643. `mtx_timedlock` is a `trylock` that naps until the deadline
*2026-12-13 · `cmit.md` § Headers · Decided (Claude, 2026-12-13, D643)*

**Question:** Darwin has no `pthread_mutex_timedlock`. How does `mtx_timedlock` wait?
**Decision:** it tries the lock; when the mutex is busy it reads `TIME_UTC` through `timespec_get`
and answers `thrd_timedout` once the deadline has passed, else sleeps the lesser of the time left and
a nap that starts at 1 µs and doubles to 1 ms, and tries again. A free mutex is locked whatever the
deadline, without reading it (as POSIX's `pthread_mutex_timedlock` does and yalibc's); a malformed
deadline (`tv_nsec` outside [0, 10⁹)) is `thrd_error` only when the call would have to wait.
**Alternatives:** *a timed mutex of a condition variable and a flag* — waits without polling, but
`mtx_t` would stop being `pthread_mutex_t` (D640), and a clang unit locking it with
`pthread_mutex_lock` would then be wrong. *Polling at a fixed interval* — either burns the processor
(short) or overshoots short deadlines (long). *Dispatch semaphores* — another layout again.
**Why:** it keeps the pthreads layout, which is worth more than a wake-up latency that is bounded by
1 ms; the lock is not fair to a timed waiter against plain lockers, which C does not ask it to be.

## D644. `thrd_create` runs through a trampoline; `int` results travel as the thread's `void *`
*2026-12-13 · `cmit.md` § Headers · Decided (Claude, 2026-12-13, D644)*

**Question:** a `thrd_start_t` is `int (*)(void *)`, a pthread start routine `void *(*)(void *)`.
**Decision:** `thrd_create` puts the function and its argument in a 16-byte record from `malloc`, and
starts the header's own `__cmit_thrd_run`, which copies and frees the record, calls the function, and
returns its `int` widened to `long` and converted to `void *`; `thrd_exit(res)` is
`pthread_exit((void *)(long)res)`, and `thrd_join` narrows the value back. Every `int`, `INT_MIN` and
`INT_MAX` among them, comes back unchanged, and a clang unit's `pthread_join` of cmit's thread reads
the result as `(long)value`.
**Alternatives:** *calling the `int` function through a `void *(*)(void *)` pointer* — undefined
behaviour, and on AArch64 the upper half of `x0` would be garbage. *A static table of start records*
— a limit on threads in flight for no gain.
**Why:** the one allocation is freed before the user's function runs, and the value round-trips
exactly.

## D645. `thrd_exit` in the first thread lets the others run on
*2026-12-13 · `cmit.md` § Headers · Decided (Claude, 2026-12-13, D645)*

**Question:** C17 is silent on `thrd_exit` called by the thread running `main`; C23 §7.28.5.5p3
says the program then ends normally after the last thread, as if by `exit(EXIT_SUCCESS)`.
**Decision:** `thrd_exit` is `pthread_exit` in every thread. In the first one it ends that thread
alone: its thread-specific destructors run, the other threads run to their ends, and the process
exits with status 0 — not `res` — when the last one does, flushing standard output, which is what
libSystem does and what C23 now writes down.
**Alternatives:** *`exit(res)` from the first thread* — kills the other threads, and contradicts C23.
**Why:** the pthreads behaviour is C23's rule, so there is nothing to add; a run test pins it.

## D646. In the reference interpreter, the first pthread call stops the run
*2026-12-13 · `interpreter.md` § Calls out of the module · Decided (Claude, 2026-12-13, D646)*

**Question:** the interpreter runs one thread (D191 holds the machine to it). What does a program
calling `thrd_create` do there?
**Decision:** the header's functions are ordinary C the interpreter runs; the first pthread function
one reaches is a declaration with no body that the interpreter does not host, so the run stops as for
any such function: `error: @pthread_create has no body and is not a host function this interpreter
provides; "<cmit>/threads.h":155:11 in @thrd_create`. A path that answers before reaching libSystem (`mtx_init` refusing a type) runs, and a
program that includes the header and calls nothing runs. A run that stops says nothing a native run is
held to, so such a program is tested natively only.
**Alternatives:** *running each new thread to completion inside `thrd_create`* — wrong for any
program whose threads wait on each other (a deadlock in the reference that the machine never has),
and "interpreter equals native" would then hold for the programs that do not matter. *Hosting the
single-threaded functions* (`mtx_*`, `tss_*`, `call_once`, `thrd_current`) — honest only up to the
first `thrd_create`, and a reference that runs half of a threaded program invites believing it.
**Why:** a refusal by name is exact and cannot be mistaken for a result. **Revisit when:** the
interpreter models threads (interleavings it chooses, for testing races), which is where it could
beat a machine run rather than imitate one.

## D647. `__STDC_NO_THREADS__` is not defined on any target
*2026-12-13 · `c17.md` § 2 (12) and § 4 (b8) · Decided (Claude, 2026-12-13, D647); supersedes `c17.md`'s
"`__STDC_NO_THREADS__` is permanent"*

**Question:** `c17.md` held `__STDC_NO_THREADS__` at 1 from C11 on, permanently, because libSystem
has no `<threads.h>`. With D640, which targets define it?
**Decision:** none. Darwin has cmit's header; Bitty8 has yalibc's (single-threaded, its
`thrd_create` answering `thrd_error`, which §7.26.5.1 allows), and freestanding units, whose
programs may include it too, are the same. The macro stays reserved: defining or undefining it is
refused from C11 on, as before.
**Alternatives:** *keep it on Bitty8* — yalibc ships the header and implements every function of it.
*Keep it under `-ffreestanding`* — §4p6 does not require `<threads.h>` there, but cmit supplies it, and
a macro saying it does not would be false.
**Why:** the macro states a fact about the implementation, and the fact changed.

## D670. The module phase's cleanup runs on every whole unit at every level; the function phase keeps every function
*2026-12-13 · `optimizer.md § (e)`, `opt/module.sysl`, `driver/cli.sysl` · Decided (Claude, 2026-12-13, D670)*

**Question:** cmit lowers every `static inline` function of `<fenv.h>`, `<threads.h>`, `<stdatomic.h>` and
the complex runtime into each unit that includes the header, used or not, so objects carry dead code.
Who removes it, and at which levels?
**Decision:** one mechanism for every front end: `module_phase(m, level)` in `opt`. It removes what
nothing reaches (D672) at **every** level, `-O0` included, and above `-O0` also makes unwritten internal
globals constants (D673) and removes again. It is run by whoever holds a whole translation unit — `cmit`
on each C file, right after lowering and before `--emit-ir`, `-S` or the object, the verifier reading
what it made unless `--no-verify` — not by `optimise` or the back end's object path, which keep every
function they are handed.
**Alternatives:** *cmit lowers lazily* (clang's way: a `static inline` is emitted on first use): every
front end would carry the same machinery, and dead code a later decision makes (a call in a branch the
front end folds) would still need a module pass. *Inside `optimise`/the object path*: the back end
cannot know a module is a whole unit — an IR text compiled by a test or a JIT names its entry points by
name, and `internal` is the IR's default linkage, so hundreds of such modules would compile to nothing.
*Only at `-O1` and above* (LLVM's GlobalDCE): `-O0` objects would keep the dead code clang never emits.
**Why:** the unit's owner is the one place that knows the roots; the work is a linear walk of the
reference graph, cheap enough for `-O0` (measured: the bench corpus's `-O0` compile times are within
noise of the run before it, while unused header code costs every later stage).

## D671. `used` is a first-class attribute of a function or global definition
*2026-12-13 · `ir.md § Functions, globals and attributes`, `ir/func.sysl`, `ir/module.sysl` · Decided (Claude, 2026-12-13, D671)*

**Question:** a front end must be able to pin a definition the module does not name — C's
`__attribute__((used))`, a table found by section, a symbol named only from assembly. How?
**Decision:** `used` on a `func` (written after its linkage) or a `global` (after `thread_local`): a root
of the module phase whatever its linkage. Refused on a `decl` and on an `extern` global, which are defined
elsewhere. Every pass that writes a function again keeps it (promote, rotate, the e-graph, legalisation,
flattening, selection). The object writers do not mark it yet: Mach-O's `N_NO_DEAD_STRIP` matters only to a
linker that dead-strips, and arrives with one.
**Alternatives:** *LLVM's `@llvm.used`*, a magic global array of addresses: a symbol's property stored as
data elsewhere, kept consistent by hand through every rename and removal, and readable only by knowing
the name. *No attribute until a front end needs one*: the pass would have no way to be told, and the first
front end to need it would change the phase's roots.
**Why:** a property of a definition belongs on the definition; it costs one flag and one word.

## D672. Removal walks the reference graph from the roots; declarations die when unnamed
*2026-12-13 · `optimizer.md § (e)`, `opt/module.sysl` · Decided (Claude, 2026-12-13, D672)*

**Question:** what does the module phase keep, and how is the rest removed?
**Decision:** the roots are every defined function and global that is not `internal` (`export`, `weak`,
`common`) and every `used` one. A worklist follows the reference graph to a fixpoint: a function reaches
each function it calls (`call`, `tail call`) and every function or global a constant of its body names
(an address taken, at any offset); a global reaches what its initialiser or pieces name. A
thread-local or atomic global is followed like any other. Everything not reached is removed —
declarations (`decl`, `extern` globals) too, whatever their linkage, since an unnamed import is nothing.
The kept functions and globals keep their order and are numbered again: each `call`'s callee is
renumbered in place, the module's address constants are rewritten, and an address of something removed
(which only removed code named) becomes `null`, so no constant names a symbol the module lacks; the
interning table is rebuilt.
**Alternatives:** *a single sweep of what has no reference* (misses a dead chain or a dead cycle, and a
global only dead code reads). *Tombstones instead of renumbering*: every later stage would skip them.
*Writing each function again for the renumbering* (D281): the callee id is the module's name for a
function, not the function's code; nothing about the function changes, so it is edited in place.
**Why:** reachability from roots is the only definition that removes cycles; layouts, which are no
symbols, are left (an unused layout costs a printed line and no byte of the object).

## D673. An internal global nothing writes is a constant: its loads fold and it moves to read-only memory
*2026-12-13 · `optimizer.md § (e)`, `opt/module.sysl` · Decided (Claude, 2026-12-13, D673)*

**Question:** when may a never-written internal global be treated as a constant, and what changes?
**Decision:** above `-O0`, a global that is `internal`, defined here, whose address escapes nowhere (D460:
not stored, passed, returned, carried, held by an initialiser, exposed, or used by an atomic) and through
which no `store`, `copy` destination or `fill` writes, is never written. Each load from it that is not
volatile, at an offset made of constants, becomes the constant its initialiser holds there (D674); the
global is marked `constant`, so the back end places it in `__TEXT,__const`. A volatile load is kept as
it is. A thread-local's loads fold too — each thread's copy starts as the initialiser and nothing writes
it — but it stays `thread_local` and is not marked `constant`. The order is: remove, fold, remove, so a
store in dead code does not keep a global and a global all of whose loads folded is removed.
**Alternatives:** *only mark it `constant`, leave folding to the e-graph*: the e-graph does not read
initialisers, and the fold is exact here and needs no session. *Fold atomic loads too*: an atomic is a
statement about concurrency; it stays an escape until a case for it is measured. *Also fold at `-O0`*:
`-O0` keeps every access the program makes.
**Why:** sound by construction (the escape analysis is the one the e-graph already trusts), and a static
lookup table read with a variable index — the case folding cannot help — still gains read-only memory.

## D674. What a load of a constant global reads
*2026-12-13 · `opt/module.sysl` (`read_constant`) · Decided (Claude, 2026-12-13, D674)*

**Question:** given a global's initialiser, a load type and a byte offset, which constant is read?
**Decision:** a piece (or a scalar global's constant) of exactly the load's type at exactly its offset is
itself — an address, a float or poison included. Otherwise the bytes are assembled little-endian from
the integer, float and `null` pieces, the byte strings and the zeros no piece names, into an integer
(its bits above the width ignored, D90) or a float; a pointer only from all-zero bytes, as `null`. Any
byte of an address or poison piece read at another type or in part, a vector type, or a load not wholly
inside the object, folds nothing.
**Alternatives:** *only the exact piece*: C's `table[i]` of a struct field, or a `char` read of an `int`,
would never fold. *Pointer from bytes*: provenance cannot be made from integers (`ir.md § Pointers`).
**Why:** it is exactly what the interpreter's memory reads, and refuses wherever provenance or poison
would make the answer a guess.

## D675. A folded function is written again; what no path reaches is left out
*2026-12-13 · `opt/module.sysl` (`folded_copy`) · Decided (Claude, 2026-12-13, D675)*

**Question:** folding a load removes an operation; does the module phase edit the function or write it
again?
**Decision:** written again (D281), only when it has a load to fold: each region's reachable blocks are
made first and their operations written in reverse postorder, with names, slots, locations, effects, file
and `used` kept. A plain block no path reaches is not written, as legalisation does.
**Why:** an IR pass never leaves orphan operations in a function's arenas; the copy is linear.

## D676. The tests' native runs go through the module phase as `cmit` does
*2026-12-13 · `cmit/tests_lower_support.sysl` · Decided (Claude, 2026-12-13, D676)*

**Question:** how is "removal does not change behaviour" (D191) tested beyond the phase's own tests?
**Decision:** every cmit program run (`ran_with`) runs the interpreter on the unit as lowered — the
reference — then the interpreter at `-O1` and the native build at `-O0` and `-O1` each after the module
phase, and all must agree. The driver's library writers (`write_object_at`) keep the module as given,
since its object tests read every symbol of a hand-written module.
**Why:** thousands of existing programs then hold the phase to the reference, with headers included.

## D690. Facts are data made with each value; a union's are both sides', its soundness the refined side's
*2026-12-13 · `optimizer.md` § Facts · Decided (Claude, 2026-12-13, D690)*

**Question:** how are known bits and the other facts computed, how wide, and what does a union of
two values know — and what if the two sides contradict each other?
**Decision:** every value's facts are computed once, as it is pushed, from its operands' facts:
known bits (`zero` and `one` masks), a range, and soundness. Bits and range each narrow the other
once (the range a pattern allows; the high bits an unsigned interval's ends share). Known bits stop
at 64 bits, as ranges do: nothing is known of an `i100`. A union's bits and range are what *either*
side says. Soundness is the refined side's alone. A contradiction (a bit known both ways, a range
whose low end passes its high one) is kept: it says the value is poison wherever it is reached.
**Alternatives:** *on-demand recursive queries with a depth cutoff* (LLVM's `computeKnownBits`,
`isKnownNonZero`, `ComputeNumSignBits`) — non-monotone, recomputed per query, and they disagree with
each other; an acyclic graph lets one pass compute them once. *A union knows what both sides agree
on* — sound but loses exactly what rules add: a folded or masked alternative is usually the more
precise one. *Wider known bits* — no rule fires past 64 bits (D343), so they would have no reader.
*Treat a contradiction as a bug and stop* — it is not one: a value proved always poison has every
fact.
**Why:** a fact holds of the value the program as written computes, wherever that value is not
poison. Where the refined side `a` of a union is not poison, the other side `b` is the same value
(refinement), so `b`'s facts hold of it too; where `a` is poison, nothing need hold. A rule proved
with a fact as "poison, or so" on its input, given an input that only refines the original (every
operation is monotone in refinement), is still a refinement. Soundness is a claim about poison
itself, which the refining side cannot make for the refined one. Each transfer function is held to
the interpreter by exhaustion: every pattern of known bits, or every interval, of each operand at
`i1`–`i4` (`i1`–`i3` for ranges), every value fitting it run, the answer checked to fit — and the
bitwise operations, addition, subtraction, extension, truncation and known-amount shifts are checked
to say all there is to say.

## D691. "Not null" and "alignment" are the address's range and known bits
*2026-12-13 · `optimizer.md` § Facts · Decided (Claude, 2026-12-13, D691); amends § Facts' list of
kinds*

**Question:** § Facts lists "not null", "alignment" and pointer bases as kinds of their own. How are
they kept?
**Decision:** a pointer's facts are its address's: its known bits at the pointer's width and its
range. "Not null" is an unsigned range starting above 0; alignment is the known low zeros. Sources: a
slot's address (its alignment, not null), a global's (not weak: its alignment and, for an offset into
it or one past its end, not null), a function's (not weak: not null), an `alloca`'s result. `ptr.add`
carries the bits of an addition, `ptr.addr` and `ptr.with_addr` the bits and range of the address.
Pointer bases are not built: the alias rules' places (D460) are what reads a base.
**Alternatives:** *three kinds* (`isKnownNonNull`, `getKnownAlignment`, known bits) — LLVM's, and
they drift apart; one fact says all three. *A weak global as not null* — a weak reference may be to
nothing, and a weak definition may be replaced by one of another alignment.
**Why:** one representation, one set of transfer functions, and the comparison rules decide a null
check by the range the same way they decide an integer comparison.

## D692. "Not poison" is soundness: from operands and from exactness
*2026-12-13 · `optimizer.md` § Facts · Decided (Claude, 2026-12-13, D692)*

**Question:** where is "not poison" cheap, and how is it computed?
**Decision:** a value is sound when it is a constant other than `poison`; the result of a `freeze`,
an `alloca`, or a `trap`-mode operation (a poison operand there is undefined behaviour, so a value it
gives is never poison); or a node whose operands are all sound and whose operation adds no poison of
its own — by its mode (`wrap`, `mod`, the bitwise and comparison operations, `select`, `min`/`max`,
counts, extensions, `trunc.wrap`, `ptr.add` without `inbounds`) or by its operands' ranges (a
`poison`-mode addition, subtraction or multiplication that cannot overflow, `neg` and `abs` that
leave out the least value, a shift by less than the width, a division by a divisor never 0 and,
signed, never MIN by −1, a `trunc.poison` of a value that fits). Parameters, loads and call results
are not sound.
**Alternatives:** *a "noundef" attribute on parameters* — the IR has no parameter attributes yet.
**Why:** each exactness test is a pure function of ranges, held to the interpreter by exhaustion.

## D693. Rules read facts in their side conditions, proved as "poison, or so"
*2026-12-13 · `optimizer.md` § Rules as data, proved · Decided (Claude, 2026-12-13, D693)*

**Question:** how does a rule state a fact, how is it proved, and how does the session decide it?
**Decision:** four conditions — `CZero(k, m)` (the bits of `m`, a term over constants at `k`'s width,
are known 0 in `k`), `CDisjoint(k, j)` (no bit possibly set in both), `CHolds(cc, a, b)` (the facts
decide `a cc b`), `CSound(k)` (never poison) — and a term `XWidth(slot)`, a slot's width as a
constant; a term made of literals and widths alone takes the width of where it stands. The
exhaustive tier skips an assignment where a fact fails and keeps one where its variable is poison;
the solver asserts `(or p_k fact)`. The session decides each by reading the bound values' facts,
never by working them out. A fifth, `CVaries(k)` — bound to no constant — says nothing of the value,
so the proofs ignore it (D699).
**Alternatives:** *facts as preconditions the prover assumes without poison* — would let a rule that
is wrong on a poison input through (`select c, 1, y ⇒ or c, y` without "never poison" is refused by
both tiers, and is LLVM's old bug). *Facts computed at match time* — a recursive query again.
**Why:** a fact holds where its value is not poison, so the proof must try poison under it; a fact
that is only read cannot disagree with the one the rule was proved with.

## D694. A `trap` that cannot trap where it stands is the pure `poison`-mode node; a `freeze` of a sound value is the value
*2026-12-13 · `optimizer.md` § Memory and effects, § Facts · Decided (Claude, 2026-12-13, D694)*

**Question:** D255 promised that "a fact that proves it cannot trap gives it a `poison`-mode
alternative". By which facts, and where?
**Decision:** at its own position, a `trap`-mode `add`, `sub`, `mul`, `neg`, `abs`, `div` or `rem`
becomes the node of its `poison`-mode twin, and the skeleton operation is dropped, when its operands'
ranges rule out the overflow, or the conditions known there do: `x + 1` (either order) and `x − 1`
where a condition says `x` is below (above) something, signed or unsigned as the mode asks, at two
bits or more (an `i1`'s 1 is −1); a divisor known not 0 and, signed, known not −1 or a dividend known
not MIN. A `freeze` of a sound value is that value.
**Alternatives:** *a union valid only in a scope* (D256) — the node is shared by every place that
makes it, so the union would leak; a pinned operation has one place, so it is replaced, not united.
**Why:** `op.trap` and `op.poison` agree wherever neither traps nor is poison (`tests_scoped` holds
the interpreter to that by exhaustion), and the program reaching the operation with the condition
known means the trap never happens there; a poison operand is undefined behaviour either way. The
pure node may be placed above the guard: there it may be poison, and nothing there reads it.

## D695. A value its facts pin to one number is that number; facts hold at every width to 64
*2026-12-13 · `optimizer.md` § Facts · Decided (Claude, 2026-12-13, D695)*

**Question:** an `and` of an address four past an alignment of 16 with 7 is 4, though no rule says
so. And may facts be read at a width no rule is proved at?
**Decision:** after its rules, a node whose range is one number becomes a union with that constant,
by the pseudo-rule `known`, which the audit checks against the facts and the samples hold. A pointer
never does: an address says nothing of what a pointer may reach. Facts are read at any width up to
64 — a skeleton's use of a comparison its operands decide reads the constant at `i13` too — while a
rule still fires only where proved.
**Alternatives:** *a rule `x ⇒ C if x is C`* — the term language has no way to name the constant a
fact gives. *Facts only at proved widths* — the transfer functions are width-generic code, held to
the interpreter by exhaustion at `i1`–`i4` and by the same code at 64, unlike a rule's two sides,
which are data that only a proof ties to the semantics.
**Why:** it is constant folding by facts, as folding by the interpreter is not a rule either.
*Superseded in part by D1101 (2026-12-17): facts are made only at the widths their proof is recorded
at; at `i13` a comparison's facts are read because 13 is one of them. The `known` pseudo-rule
stands.*

## D696. `assume %c`: a promise with no result, read by the session and dropped
*2026-12-13 · `ir.md` § Control flow · Decided (Claude, 2026-12-13, D696)*

**Question:** the IR's undefined behaviour names "an `assume` whose condition is false", but no
operation existed. What form does it take, and what reads it?
**Decision:** `assume %c`, `%c` an `i1`: no result, no effect, no terminator. 0 is undefined
behaviour item 7 and poison item 3 in the interpreter. The session records `%c = 1` from the next
operation on in everything the `assume` dominates and drops the operation, so the condition is not
computed for the promise; legalisation drops any that reach it (at `-O0`). Truths now carry the
operation they hold from, so one made inside a flow node — by an `assume`, or by an access (D697) —
is not read by an operation before it, which matters: a trap before a broken promise is observable,
and the promise must not remove it. cmit does not map `__builtin_assume` yet: clang evaluates no
side effect of its argument, which needs a side-effect test cmit does not have.
**Alternatives:** *a `!assume` on a branch, or `br.if %c, ^go, ^unreachable`* — the front end can
write that today, but the branch is code at run time until a skeleton pass removes dead arms.
*LLVM's `llvm.assume`, kept in the IR* — its operand stays alive and is computed, and every pass must
learn to ignore its uses ("assume bloat"); consumed by the one reader, it costs nothing. *An effect
to pin it* — no pass moves an operation with no result, and none may move this one earlier; deleting
it is always sound.
**Why:** a promise is information for the optimiser, and the cheapest form is one that is read once.

## D697. Scoped facts are read at uses, never made into scoped unions
*2026-12-13 · `optimizer.md` § Facts · Decided (Claude, 2026-12-13, D697); replaces D256's scoped
unions*

**Question:** D256 planned unions valid only in a scope, entered in a scoped table. What reads a
scoped truth instead?
**Decision:** a skeleton operation's `i1` operand that a truth known at its position decides — the
value itself, or a comparison `holds` decides of its operands — reads the constant, and the use of
the condition is not counted. An address a load or a store went through is not null after it (an
access through null is undefined behaviour), which `holds` reads for `cmp.ne p, null`. The pinned
readers of D694 are the other use. A question asked of a flow node after the build (the loop
phase's) is asked at the node's start.
**Alternatives:** *scoped unions* — a second table, a scope on every union, and elaboration that must
never place an alternative above its scope, for what a use-site substitution does with none of it.
**Why:** a use stands at one place, so what holds there holds of it, though the condition's node is
shared by every place.

## D698. A pointer is proved as an integer of its width, in comparison rules
*2026-12-13 · `optimizer.md` § What is proved · Decided (Claude, 2026-12-13, D698)*

**Question:** the rules that decide a comparison by facts should decide a null check, but the
tiers prove integers and D343 lets a rule fire only at proved widths.
**Decision:** a rule may say `ptrs`: a variable may then be a pointer, proved as an integer of the
pointer's width (64, a solver width). Only the comparison rules say it.
**Alternatives:** *every rule over pointers* — a rule that builds a literal of its variable's type
would build an integer where a pointer stands.
**Why:** `cmp` compares addresses alone (the interpreter's `compare` reads the bits), so a
comparison of pointers is a comparison of integers of that width.

## D699. The rules that read facts, and which way each goes
*2026-12-13 · `optimizer.md` § (b) · Decided (Claude, 2026-12-13, D699)*

**Question:** which rewrites read facts, and in which direction?
**Decision:** 52 rules: `and x, C ⇒ x` and `⇒ 0` by known zeros; `or`/`xor` with no common bit ⇒
`add.wrap` (not the reverse: an addition takes any 12-bit immediate on AArch64 where `orr` takes
only bitmask patterns, folds into an address, and re-associates toward constants); `ext.s ⇒ ext.u`,
`shr.s ⇒ shr.u`, `abs ⇒ x` for a value known not negative, and `div.s`/`rem.s` by a power of two then
as unsigned; `div.u`/`rem.u` by a shifted 1 and by a divisor the dividend is below; `min`/`max` the
facts decide, each in both operand orders because a match of a commutative operation commits to one
order before the conditions are read; a `mod` shift by an amount that varies and is below the width
⇒ `poison` (a constant amount is left in the one form the address and recurrence analyses read);
`ext (trunc x) ⇒ x` where the bits dropped are known 0 or copies of the sign; `select c, 1, y ⇒ or`
and `select c, y, 0 ⇒ and` for an `i1` never poison; and every comparison decided either way. The
solver proves 47 of them at 64 bits and five to 32: signed division and remainder by a power of two,
and the remainder (and the `poison` quotient) by a shifted 1, where z3 answers "unknown" at 64.
**Alternatives:** *`add ⇒ or` for no common bit* (LLVM's `or disjoint` canonical form) — loses the
immediate and address forms above. *`mod ⇒ poison` for every amount* — it changed `shl.mod x, 3`
everywhere and broke the scaled-index and recurrence forms.
**Why:** each is proved by both tiers and fires in `tests_fact_rules`, and silently one bit short.

## D700. The selector does not read alignment
*2026-12-13 · `optimizer.md` § Facts, `aarch64.md` · Decided (Claude, 2026-12-13, D700)*

**Question:** should AArch64 selection use known alignment, for pair loads or otherwise?
**Decision:** no. Alignment stays a fact, read by the known-bits rules (an alignment test on
`ptr.addr` folds) and by nothing in the selector; the `align` an access states is not raised.
**Alternatives:** *raise each access's stated alignment to the known one* — nothing downstream reads
it today. *Use it to form `ldp`/`stp`* — those take any alignment of their access size on AArch64
in normal memory, as plain loads do.
**Why:** an AArch64 load or store of normal memory takes any alignment at no cost inside a cache
line; the accesses that need alignment (exclusive and atomic ones) are already required to state it.
**Revisit when:** a target that faults on misalignment, or vectorisation, wants it.

## D701. A proof that finishes only on an idle machine is not recorded
*2026-12-13 · `optimizer.md` § What is proved; `opt/rules.sysl` `solved_to_32` · Decided (Claude, 2026-12-13, D701)*

**Question:** `div.u.poison x, (shl.mod 1, y) => shr.u.mod x, y` was recorded as proved at 64 bits
(D699). z3 settled it inside its 60-second limit while the machine was idle, then answered
"unknown" in two later workspace gates while other jobs were running, once on unchanged dev. Is the
64-bit record kept?
**Decision:** no. The rule joins the other division rules that are proved to 32 bits, and it fires at
1, 8, 16 and 32 bits. A recorded width has to be one the solver proves on whatever machine runs
the gate.
**Alternatives:** *raise the time limit* — that moves the line without removing it, and every gate
pays the wait. *Keep it at 64 and retry on "unknown"* — the tier would then depend on the machine's
load. *A hand proof or lemmas for z3* — worth doing, and also for the seven division rules already at
32, as one piece of work rather than a special case.
**Why:** a proof tier whose verdict depends on the machine's load gives no guarantee, and its
failures would be blamed on whatever branch happened to be gating. What is lost is a 64-bit
`x / (1 << y)` with `y` unknown, which is rare in C.
**Revisit when:** the division rules get lemmas or a bit-width-generic proof, which would bring all
eight to 64 bits together.

## D730. Scalar replacement cuts a slot into pieces: joined overlapping accesses, cut by copies and fills
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D730)*

**Question:** how does `promote` divide a slot into the ranges it makes values of, and what happens
where the ranges of its accesses partly overlap?
**Decision:** the ranges of a slot's loads and stores are joined wherever two overlap; each joined
range is a **piece**. A `copy` or `fill` cuts the slot at its two ends, and what it covers outside
every joined range is a piece of its own, cut there. A `copy` between two split slots carries each
side's ranges and cuts to the other until neither gains one, so the pieces agree across it. A piece
whose accesses overlap at different offsets or types is judged as one by the type rules (D731); if
they do not all convert exactly, **that piece alone** stays in memory, as a slot of its own, and the
rest of the slot still splits.
**Alternatives:** *LLVM's SROA* — slices, partitions over "splittable" intervals, and pre-splitting
of loads and stores that straddle partitions; it is one of LLVM's largest and most patched passes.
*Keep the whole slot whenever two ranges partly overlap* — the earlier spec text; one union member
read at another offset would keep every other field of the struct in memory.
**Why:** joining overlaps is one sort and sweep, and each piece is then decided on its own, so a
failure is local. The C shapes cmit emits never need one access split across pieces: fields, arrays
by constant index, unions, bit-field storage units (loaded and stored whole), struct assignment and
`memset`-style initialisers all fall on piece boundaries or inside one piece.
**Revisit when:** a front end emits accesses that straddle fields (a vectorised copy), which would
want pre-splitting.

## D731. A piece's type, and the conversions that keep an access exact
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D731)*

**Question:** what type do a piece's values have, and when may a load or store of another type read
or write it as a value?
**Decision:** the type is the widest store's, an integer among several as wide (else the first);
with no store, the type a copy brings from a piece a store typed; with neither, the widest load's,
chosen the same way. A load converts when it is the same type, an integer and a float of one width
(`bitcast`), or any integer read inside an integer at any offset (`shr.u` by eight times the offset,
then `trunc` or `ext.u`). A store converts when it writes the whole piece as the same type, an
integer or float of one width (`bitcast`), or a narrower integer of the same store size (`ext.u`,
since memory holds the bits above as zero, D90). A pointer is read only as a pointer (D94). Anything
else keeps the piece in memory.
**Alternatives:** *Integer widening* — LLVM merges partial stores into a wide integer with masks;
in EMIT a mask-merge needs a `freeze` of the old value to keep per-byte poison right, and the shapes
it serves are rare in locals. *Leave every disagreement in memory* — the earlier spec text, which
kept every union read through another member.
**Why:** each conversion is exactly what memory would have done, so promotion is a refinement of
the program and the interpreter's answers do not change (D191). An integer is preferred as the type
because every other type of its width converts to it and every narrower read is cut from it.
**Spec change:** § (a) said a different-type read stays in memory "unless both are integers and the
read is a truncation or an exact reinterpretation"; it now names the offset read, the float
reinterpretation and the store conversions.

## D732. A piece is a value, stays in memory, is dead or is poison
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D732)*

**Question:** what becomes of a piece that cannot be a value, one nothing reads, and one nothing
writes?
**Decision:** a piece nothing reads is **dead** and its writes go; one nothing writes is **poison**,
each read of it poison of the type read and a copy out of it writing nothing. A copy carries
written-ness forwards and read-ness backwards, so a copy of an unwritten piece leaves the piece it
lands in unwritten too. Every other piece is a value or stays in memory as a slot of its own, the
size of the piece. A slot whose every piece would stay in memory stays whole, as it was.
**Alternatives:** *Keep the whole original slot for any piece left in memory* — simpler addressing,
but the frame keeps every promoted byte and the alias analysis sees one partition where it could see
several (D460).
**Why:** dead stores into a struct and the copies of unwritten padding go for free; writing nothing
where poison would be written is a refinement; a piece's own slot shrinks the frame and gives the
alias analysis a partition of its own.

## D733. A `copy` touching a split slot is moved part by part, exactly
*2026-12-13 · `optimizer.md` § (a), `ir.md` § Poison and freeze · Decided (Claude, 2026-12-13, D733)*

**Question:** what does a `copy` into, out of or between split slots become, and when may its bytes
be moved as typed values?
**Decision:** the copy is cut wherever either side's pieces are cut. A part between two values is a
move, converted as a store would be; from memory into a value, a load at the value's type; from a
value into memory, a store; between memory and memory (a piece kept in memory, or a pointer into no
split slot), a `copy` of that part, of the same kind. Everything is read before anything is written.
Memory copied into a value is read there only when every read of the piece is that same type and
nothing copies the piece on; otherwise the piece stays in memory. Bytes no access gives a type stay
a `copy`. A copy from a slot to itself keeps the slot.
**Alternatives:** *Move every part as an integer of its size* — reads a pointer among the bytes as an
integer (an exposure, and a provenance lost, D94) and makes one poison byte poison the whole part.
*Never split a copy touching memory* — keeps every struct parameter copied to a local in memory.
**Why:** a part is moved only at a type some access of the program already reads it at, so nothing
new is exposed and no poison spreads; a pointer field moves as a `ptr` load or store, which exposes
nothing. A struct parameter copied to a local and a local returned through `sret` become loads and
stores of their fields.
**Spec change:** § (a) said a copy splits "only when no part holds a pointer read as an integer";
it now says how each part is moved, which never reads a pointer as an integer.

## D734. A `fill` of a whole piece with a constant byte is that piece's constant
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D734)*

**Question:** which fills become constants of the pieces they cover?
**Decision:** a fill of a constant byte over a whole piece: zero is every integer's, float's and
pointer's zero (`null`); another byte is an integer's whose bits fill its bytes, or a float's,
every byte that byte. A byte that is not a constant, a fill of part of a piece, a non-zero byte over
a pointer or an integer whose bits do not fill its bytes, and any vector piece stay in memory.
**Alternatives:** *Mask-merge a partial fill* — the poison problem of D731's widening.
**Why:** each constant is exactly the memory the fill leaves. An `i13` filled with `0xff` holds ones
in bits a `store` of it would write as zero, so its value cannot stand for the memory; a vector has
no constant form in the IR (D12).

## D735. What keeps a slot whole
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D735)*

**Question:** which uses of a slot keep it in memory as it was?
**Decision:** any use of its address, or of a `ptr.add` of it, but a `load`'s or `store`'s address,
a `copy`'s or `fill`'s pointer, or the base of a `ptr.add` by a constant; a volatile access; any
atomic; a variable offset, a variable copy or fill length; an offset outside the slot or an access
past its end; a copy from the slot to itself; and more than 1024 ranges and cuts in one slot while
copies carry them across.
**Alternatives:** *No limit* — two slots copied into each other at an offset of one would gain a range
a byte each round.
**Why:** each is a use whose bytes the pass cannot follow, or one the IR forbids splitting
(`load.volatile`, atomics); the limit bounds the carrying at the product of the ranges, and no C
local comes near it.

## D736. A piece kept in memory is aligned as its offset allows
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D736)*

**Question:** what alignment does a piece's own slot take, and what may an access through it state?
**Decision:** the slot's alignment is the original slot's, or the lowest set bit of the piece's
offset where that is smaller; each access through it states the smaller of its own alignment and
the piece slot's.
**Why:** an access the original program stated as aligned to `A` at offset `o` of a slot aligned to
`S` has `min(A, S)` dividing `o`; through a slot aligned to `min(S, lowbit(lo))`, at `o − lo`, the
smaller of `A` and that alignment still holds. Stating less than the original is always allowed.

## D737. An index that is not a constant keeps the slot
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D737)*

**Question:** should an array local indexed by a variable be split?
**Decision:** no; the whole slot stays in memory.
**Alternatives:** *A chain of `select`s over the elements* — more instructions than the load it
replaces once there are more than two. *A vector register indexed dynamically* — AArch64 has no
indexed lane read without going through memory.
**Why:** the memory access is the cheapest form on the targets EMIT has.
**Revisit when:** vectorisation (§ (f)) wants small arrays in vector registers.

## D738. A piece's name is its slot's, with its offset after a dot
*2026-12-13 · `optimizer.md` § (a) · Decided (Claude, 2026-12-13, D738)*

**Question:** what are the values and slots a split slot becomes called?
**Decision:** the piece at the slot's start keeps the slot's name; another is `name.<offset>` (`%s.4`,
`$s.8`), for its parameters and results and for its slot if it stays in memory.
**Why:** a reader finds the field by its offset, as LLVM's `.sroa.` names do without saying which;
the printer's numbering of a clash (`%s.1`) is for people only, as every name is.

## D750. A settled branch keeps one side, found by a session and dropped by the next round
*2026-12-13 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-13, D750);
corrects the spec's "during the build" claim*

**Question:** the spec said a branch whose condition has become a constant drops its dead arm
during the build, since the walk visits the condition first. It was not built. Where does it
happen, and for which forms?
**Decision:** after a session has extracted, every reached `if`, `br.if` and `switch` whose
condition it writes as an integer constant — through a constant, a rule, a fact at the branch's
position (D697), an `assume` (D696) or the loop phase — is **settled** to the side it takes. If any
was, the session is built again over the flow graph without the edges to the sides not taken
(`arms.sysl`), and that session writes a settled `if` as its live arm in line (one block spliced
where the `if` stood; several become blocks of the region around it, with a new block after them
that their `yield`s branch to), a settled `br.if` or `switch` as a `br`, and an `if` with no `else`
settled to 0 as nothing. A `switch` matches its selector against each case on every word, so wide
selectors work; no case is the default.
**Alternatives:** *drop the arm in the walk, as the spec said* — the walk does see the condition
first, but the dominator tree, loop forest, memory versions and the reach of each truth are all
computed over the whole flow graph before it; dropping mid-walk leaves each of them describing
paths that no longer exist (a join with one live predecessor would still be dominated by the
branch, so the live arm's facts and memory would not reach it), and a condition the loop phase
settles is found only after the walk. *A `simplify-cfg` skeleton pass after the session* — it
would drop the arm, but nothing the dead arm kept from the graph (a store blocking a load after
the join, a guard keeping a load in its loop) would be recovered until another session ran, which
is the round this decision runs anyway. *Write the dead arm as `unreachable`* — keeps the `if` and
its cost for nothing.
**Out of scope:** a `loop` whose continue test is 0 on the first trip (it needs peeling, a
transformation that copies a body, `unroll`'s class); a `select` on a constant, which the rules
already fold.
**Why:** a later round sees exactly the paths left, so every analysis is right without a special
case, and the cost is paid only by a function that has a settled branch.

## D751. At most four rounds, each only when the one before settled something new
*2026-12-13 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-13, D751)*

**Question:** settling a branch can make another constant (a branch on a settled `if`'s result,
D753). How many rounds?
**Decision:** `Budget.rounds`, 4 at both levels, counting the first session; a round runs only when
the session before settled a branch the rounds before had not. The settled sides are carried into
each round, so a later round never un-settles one, whatever its own budget reaches.
**Alternatives:** *to a fixed point* — unbounded on a long chain. *One extra round* — misses the
chained case, which an inlined helper returning a flag makes common.
**Why:** each round costs a whole session, and chains longer than three are rare; the budget is
counted like the session's own (D270).

## D752. The live arm of a settled `if` is part of the region around it
*2026-12-13 · `optimizer.md` § Extraction and elaboration · Decided (Claude, 2026-12-13, D752)*

**Question:** placement and pinned redundancy read "a region's values are not seen after it". The
live arm is written in line; is it still a region?
**Decision:** no: the session reads the flow node of the live arm as in the region around the
`if`, so a node may be placed in the arm for uses after it, and a load after the arm takes the
value of the same load inside it.
**Why:** that is where the arm's operations are written; holding it apart would place nodes
higher than needed and miss the redundancy.

## D753. A settled `if`'s results are its live arm's one `yield`'s operands
*2026-12-13 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-13, D753)*

**Question:** what do the results of a settled `if` become?
**Decision:** where a path reaches one `yield` of the live arm, the build reads the `if`'s results
as that `yield`'s operands, read where it stands, so a use of them folds through (a branch on one
is settled by the next round). Where several are reached, the results are parameters of the block
after the arm, and each `yield` passes its operands to it.
**Why:** one `yield` reached alone means everything after the `if` is reached through it, so the
operands are the results at every use; the block parameter is the join when there are several.

## D754. A branch on poison is left as it is
*2026-12-13 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-13, D754)*

**Question:** a branch whose condition is poison is undefined behaviour. Settle it?
**Decision:** no: neither side is settled and the branch is written as it was.
**Alternatives:** *write `unreachable`* (LLVM folds a branch on poison or undef to it) — right by
the semantics, but a front end that produces such a branch almost always has a bug, and keeping
the branch keeps the program's shape for the person reading the IR. *Pick a side* — as sound, and
as uninformative.
**Revisit when:** UB-driven pruning is wanted as a policy for every operation at once.

## D755. What a settled branch makes unreachable goes with it, and its truths with it
*2026-12-13 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-13, D755)*

**Question:** what happens to code only the dead side reached, and to facts scoped to it?
**Decision:** removed in the same step: in the next round no path reaches it, so it never enters
the graph and no block of it is written; an operation after a region nothing falls out of ends with
`unreachable`, as already. The dead side's truths are never made, and the readers of the flow graph
count only reached predecessors: a branch makes its condition known on a side whose one reached
predecessor is the branch (an edge cut away may leave a side with one predecessor that is not the
branch, which must not be read as "0 after an `if` with no `else`"); a join's memory walk does not
count what an unreached node writes; and the loop phase reads no exit through a settled `if`.
**Why:** each of those read the flow graph as if every edge in it were taken; with cut edges that
was no longer true, and the first would have made a condition known to be what it is not.

## D760. cmit reads the platform's own headers, and answers the dialect's questions with what it does
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D760); supersedes D187*

**Question:** D187 gave cmit hosted headers of its own and named reading the SDK as the long-term
route. A real program needs `assert.h`, `errno.h`, `unistd.h`, `pthread.h` and the rest, with the
assembler labels that name the symbol libSystem exports for each function. How does cmit read the
SDK, whose headers are written in clang's dialect?
**Decision:** a hosted Darwin unit reads the SDK's own headers, as clang does: cmit's `<cmit>`
directory keeps only what a compiler supplies (D776) and every other `#include <…>` is the SDK's
`usr/include` (D778). cmit reads the GNU and clang dialect the headers are written in (D761–D775,
D782–D789), and **every question a header asks of the compiler is answered with what cmit does, not
what clang does**: `__has_feature(attribute_availability)` is 0 because cmit checks no availability,
`__has_builtin(__builtin___sprintf_chk)` is 0 because cmit has no such builtin, so the headers take
the branches written for a compiler without them rather than hand cmit a promise it would drop.
**Alternatives:** *keep cmit's own hosted headers and grow them* (D187) — every header of the
platform written again, its labels and layouts copied by hand and checked by a link test, and a
program using anything not copied does not compile. *Define the dialect away* (`#define
__attribute__(x)`) — drops the labels, so a call names a symbol the library does not export for it.
*Claim to be clang* — the headers would then use clang's builtins and attributes unasked.
**Why:** the platform's headers are the truth about the platform's library; reading them is the only
way every declaration, layout and symbol is the library's own. Answering the queries truthfully is
what makes the SDK's own fallbacks do the work.

## D761. The Darwin macros: the platform, the architecture, and GNU C 4.2.1 — not clang
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D761)*

**Question:** which macros does a Darwin unit start with, and does cmit define `__clang__`?
**Decision:** `__APPLE__`, `__MACH__`, `__aarch64__`, `__arm64__`, `__arm64`, `__AARCH64EL__`,
`__LITTLE_ENDIAN__`, `__BYTE_ORDER__` with the three `__ORDER_*__`, `__LP64__`, `_LP64`,
`__USER_LABEL_PREFIX__` (`_`), `__GNUC__` 4, `__GNUC_MINOR__` 2, `__GNUC_PATCHLEVEL__` 1,
`__GNUC_STDC_INLINE__`, `__APPLE_CC__` (D784) and the deployment target (D762). `__clang__`,
`__llvm__`, `__BLOCKS__`, `__STRICT_ANSI__` and `__SIZEOF_INT128__` are not defined. Bitty8 has
none of these.
**Alternatives:** *define `__clang__`* — the SDK's headers would then reach for clang-only builtins
(`__builtin_os_log_format`, the `_chk` family, bounds-safety attributes) without asking. *A newer
`__GNUC__`* — the SDK tests only for 4.2.1's features, and a newer version promises GNU C features
cmit lacks. *`__STRICT_ANSI__`* — would hide every POSIX and Darwin name a header offers, which
clang with no `-std` shows.
**Why:** 4.2.1 is the version every compiler reading GNU C reports and the least `sys/cdefs.h`
accepts; not claiming clang keeps the headers on the paths cmit can honour. `__BLOCKS__` stays
undefined so block syntax is skipped.

## D762. The deployment target is macOS 11.0, the objects' `minos`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D762)*

**Decision:** `__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__` and
`__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__` are 110000.
**Alternatives:** *the SDK's own version* (what clang uses by default) — the availability macros
would then admit declarations a program built for an older system cannot link against, while the
objects say 11.0.
**Why:** the availability headers and the object's `LC_BUILD_VERSION` must name the same system;
11.0 is the first on arm64. A `-mmacosx-version-min` option can move both together later.

## D763. `#warning`, and `defined` made by a macro's expansion
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D763)*

**Decision:** `#warning words` is a warning carrying its words, as C23 and every compiler before it
have it. In a condition, a `defined` that a macro's body produces keeps its operand from expansion
and is answered, as GCC and clang answer it, though C17 §6.10.1p4 leaves it undefined.
**Why:** `sys/cdefs.h` uses both; the answer every compiler gives is the one the headers rely on.

## D764. The compiler's queries are answered truthfully, wherever they stand
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D764)*

**Decision:** `__has_feature` and `__has_extension` (the same answers) are 1 for C11's own features
(`c_atomic`, `c_alignas`, `c_alignof`, `c_static_assert`, `c_generic_selections`, `c_thread_local`)
and for `nullability` and `assume_nonnull`; 0 for availability, modules, pointer authentication,
bounds safety and every C++ and Objective-C feature. `__has_attribute` is 1 for an attribute cmit
honours or ignores (D766, D767), 0 for one it refuses or does not know. `__has_builtin` is 1 for a
builtin the checker and lowering have. `__has_c_attribute` is 0: cmit reads no `[[…]]`. Each is
defined for `#ifdef` and cannot be defined. **A query with a name in parentheses is answered
wherever it stands, not only in `#if`**, as clang's built-in macros are: the SDK's `XPC_ATTRIBUTE`
pastes the answer of `__has_attribute` into a macro's name. Written any other way, a query is an
identifier outside a condition and refused inside one.
**Alternatives:** *answer only in `#if`* (the first reading) — `<xpc/base.h>` and every header using
`XPC_ATTRIBUTE` then fail. *Answer 1 for what clang has* — the headers would use what cmit drops.
**Why:** a header can only choose well if the answer is true.

## D765. The plain builtins the SDK's inline functions call
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D765)*

**Decision:** `__builtin_expect` (its first argument; both evaluated), `__builtin_constant_p` (the
checker's answer; its argument never evaluated), `__builtin_bswap16`/`32`/`64` (the IR's `bswap`),
`__builtin_fabs`/`f`/`l` (the IR's `fabs`), and `__builtin_trap` and `__builtin_unreachable` (both a
trap), each with clang's prototype. `__builtin_nan("")` makes only the canonical quiet NaN.
**Alternatives:** *`__builtin_unreachable` as the IR's `unreachable`* — undefined behaviour the
optimiser may exploit; a trap is what cmit's checked mode would want, and nothing in the SDK reaches
it on a defined path.
**Why:** these are what `<libkern/_OSByteOrder.h>`, `<sys/_endian.h>`, `<math.h>` and
`<dispatch/once.h>` call; each is a function of its arguments that the IR already has.

## D766. GNU attributes: read wherever GNU C puts them, each checked once where it is written
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D766)*

**Decision:** `__attribute__((…))` is one token of its own carrying its attributes (each with its
arguments); it is read among the specifiers, after a declarator, after a struct or enum keyword and
after its `}`, on members, parameters, enumerators, labels and statements, and in a type name. Each
attribute is checked once, where written: honoured (D768, D773, `noreturn`), ignored with a recorded
reason (D767), refused naming what it asks for, or unknown (clang's warning `unknown attribute 'x'
ignored`). An honoured one where it cannot apply is warned of in clang's words and does nothing.
Attributes on an enumerator, a statement or a label apply to nothing cmit makes, and are checked as
such. `__x__` and `x` are one attribute.
**Alternatives:** *skip `__attribute__` in the preprocessor* — the refusals and honoured ones would
be lost silently.
**Why:** a refused attribute must be refused wherever it is written, and an honoured one must not
be dropped where a header puts it.

## D767. The attributes read and ignored, and why each changes nothing
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D767)*

**Decision:** ignored: **diagnostics cmit does not make** — `availability`, `deprecated`,
`unavailable` (a call of an unavailable function fails at the link), `nonnull`, `returns_nonnull`,
`format`, `format_arg`, `warn_unused_result`, `sentinel`, `nonstring`, `unused`, `fallthrough`,
`noescape`, `enum_extensibility`, `flag_enum`; **hints to an optimiser that leave the meaning as it
was** — `cold`, `hot`, `pure`, `const`, `malloc`, `alloc_size`, `alloc_align`, `returns_twice` (C17
§7.13.2.1p3 already makes a non-volatile object changed between `setjmp` and `longjmp`
indeterminate), `nothrow`, `noinline`, `always_inline`, `nodebug`, `artificial`, `leaf`,
`disable_tail_calls`, `not_tail_called`, `optnone`, `minsize`, `no_sanitize`,
`no_sanitize_address`, `no_stack_protector`, `visibility`, `weak_import`; **notes for Swift** —
`swift_name`, `swift_private`, `swift_attr`, `swift_async`, `swift_async_name`, `swift_error`.
Refused: `constructor`, `destructor`, `cleanup`, `section`, `alias`, `weak`, `weakref`, `used`,
`retain`, `vector_size`, `ext_vector_type`, `neon_vector_type`, `mode`, `transparent_union`,
`overloadable`, `may_alias`, `blocks`, `pass_object_size`, `diagnose_if`, `enable_if`.
**Alternatives:** *honour `pure`/`const`/`malloc` as facts for the optimiser* — EMIT's optimiser
derives what it needs from bodies it sees, and a wrong attribute in a header would become a
miscompile; *refuse what is ignored* — nothing in a program's meaning would gain.
**Why:** each ignored attribute is one whose absence no correct program can observe; each refused one
asks for a meaning cmit would otherwise silently change.

## D768. `aligned`, `packed` and `#pragma pack` lay records out as clang does
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D768)*

**Decision:** `aligned(n)` raises a record's, a member's or an object's alignment (no argument: 16
on Darwin, 1 on Bitty8); `packed` on a record or a member makes the member's alignment 1;
`#pragma pack(n)`, `push`, `pop`, `pack()` and `show` cap each later member's alignment at `n`,
the cap taken where the `struct` keyword stands; a bad pragma is clang's warning and changes nothing.
A member a packed record or a cap puts below its type's alignment is loaded and stored at the
alignment its record and offset promise. An `aligned` typedef is D785.
**Why:** the SDK lays records out with them (`#pragma pack(4)` in `<sys/event.h>`,
`<sys/dirent.h>` and the Mach messages, `packed` in `<sys/attr.h>`); a layout differing from clang's
would be an ABI break with libSystem.

## D769. GNU's alternate spellings, `__typeof__` and `__extension__`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D769)*

**Decision:** `__inline`, `__restrict`, `__signed`, `__const`, `__volatile` and `__alignof` (with or
without trailing underscores) are the keywords; `__thread` is `_Thread_local`. `__typeof__(type)` and
`__typeof__(expression)` name the type (an lvalue's qualifiers kept, the expression never
evaluated). `__extension__` is dropped: it only quiets a pedantic compiler, which cmit is not.

## D770. Assembler labels name the symbol; no other assembly but the compiler barrier
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D770)*

**Decision:** `__asm("_name")` after a declarator of a function or of an object with linkage makes
`name` (the target's `_` prefix taken off, since the object writer adds it) the symbol every
reference uses — the IR text carries it, `$` and all (`realpath$DARWIN_EXTSN`). Two labels for one
entity, a label without the prefix or with nothing after it, and a label on a typedef, a parameter
or an object with no linkage are refused. Inline and file-scope assembly are refused, except GCC's
compiler barrier `__asm__ __volatile__("" ::: "memory")`, which `<dispatch/once.h>` writes: it is a
signal fence (`fence.signal seq_cst`), which is exactly what it asks — no instruction, and no
memory access moved across it.
**Alternatives:** *ignore labels* — a call would name a symbol the library does not export for the
declaration (`realpath` would bind to the legacy one). *Read assembly* — cmit makes its own code.
**Why:** the label is how the SDK chooses which of the library's symbols a declaration means.

## D771. The nullability qualifiers change nothing
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D771)*

**Decision:** `_Nonnull`, `_Nullable`, `_Null_unspecified`, `_Nullable_result`, and clang's older
`__nonnull`, `__nullable` and `__null_unspecified` (which `<compression.h>` writes), are qualifiers
that change no type. `#pragma clang assume_nonnull begin`/`end` is dropped as every pragma cmit
does not keep.
**Why:** they are promises for a checker cmit does not run; no program's meaning depends on them.

## D772. `__builtin_va_list` is a typedef every unit starts with
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D772)*

**Decision:** `__builtin_va_list` is `char *`, Darwin's `va_list` (and Bitty8's); a unit may define
it again as the same type.

## D773. `gnu_inline` follows GCC's rules
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D773)*

**Decision:** an `inline` function with `gnu_inline` follows GNU89's rules: with `extern` it is an
inline definition only (no external definition is made); without, an external definition.
Without the attribute, C99's rules hold.

## D774. `__int128_t` and `__uint128_t` are storage, not numbers
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D774)*

**Decision:** both are typedefs every Darwin unit starts with, for a 16-byte record aligned to 16
(two `unsigned long long` halves, low first): an object of them can be declared, copied and passed,
and arithmetic is refused. `__SIZEOF_INT128__` is not defined.
**Alternatives:** *leave them undeclared* — `<mach/arm/_structs.h>` names the machine's 128-bit
registers with them, so `<signal.h>` and `<sys/ucontext.h>` would not compile.
**Revisit when:** cmit has 128-bit integers (EMIT's IR has `i128`; the C side does not yet).

## D775. `_Float16` is declared and incomplete
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D775)*

**Decision:** `_Float16` is a typedef for a record with no definition: `<math.h>`'s prototypes of
it are read, and any object or call of it is refused as of an incomplete type.
**Revisit when:** cmit has the half-precision type.

## D776. What stays in `<cmit>`, and how it sits over the SDK
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D776)*

**Question:** which headers does cmit keep, and which does it take from the SDK?
**Decision:** `<cmit>` is searched after every `-I` and before the SDK. It keeps **the freestanding
headers a compiler supplies**, as clang keeps its resource directory: `stddef.h`, `stdarg.h`,
`float.h`, `stdbool.h`, `stdalign.h`, `stdnoreturn.h`, `iso646.h`, `stdatomic.h`, and `limits.h`
and `stdint.h`, which in a hosted unit `#include_next` the SDK's first, as clang's do (`limits.h`
then puts C's own limits over it; the SDK's `stdint.h` brings `<sys/cdefs.h>`, which
`<removefile.h>` relies on). It keeps **the headers written over cmit's own builtins**: `math.h` over
the SDK's (D777); `complex.h`, `tgmath.h` and `fenv.h` whole — the SDK's would call libSystem where
cmit's lower to the IR's environment operations (D553) and complex lowering, which the optimiser
reasons about and the interpreter runs. And it keeps **what the platform lacks**: `threads.h`
(D780) and `uchar.h` (D779). `stdio.h`, `stdlib.h`, `string.h`, `time.h`, `errno.h` and every other
header are the SDK's.
**Alternatives:** *the SDK's `fenv.h` and `complex.h`, as clang uses them* — `fegetround` would be a
call the optimiser cannot see through, and the fenv tests (D553–D559) would lose the interpreter.
*cmit's own `stdint.h` in hosted units too* — two definitions of each type to keep in step, and the
headers relying on `stdint.h`'s includes break.
**Why:** the platform owns what the library implements; cmit owns what the compiler implements.
This aims above clang where cmit's own lowering is better than a library call (`fenv.h`), and
matches it where the platform's header is the truth.

## D777. `<math.h>` is the SDK's, with the classification macros as cmit's builtins over it
*2026-12-16 · `cmit.md` § Floating point · Decided (Claude, 2026-12-16, D777)*

**Decision:** cmit's `math.h` `#include_next`s the SDK's for every declaration, type and constant,
then redefines `fpclassify`, `isfinite`, `isinf`, `isnan`, `isnormal`, `signbit` and the six quiet
comparisons as cmit's builtins (an integer argument as a `double`, D384), and `math_errhandling` as
`MATH_ERREXCEPT`, which `__math_errhandling()` answers on arm64. With no platform header after it,
it defines `FP_*` and `MATH_*` with the SDK's values and declares no function.
**Why:** the SDK's macros call `__fpclassifyd` and its own inline functions; the builtins fold and
run in the interpreter, and examine their argument once in its own type.

## D778. The sysroot: `--sysroot`, then `SDKROOT`, then `xcrun`; a target names its C library
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D778)*

**Decision:** a target names its C library (`Libc`: its header directories under the sysroot and
its link arguments); Darwin's is libSystem, headers in `usr/include`, nothing extra to link. The
sysroot is `--sysroot <dir>`, else `$SDKROOT`, else what `xcrun --sdk macosx --show-sdk-path`
answers — clang's driver's order on macOS, and the same SDK the system's clang reads. One that is
empty, not a directory, or without the library's header directory is refused naming where it came
from (`the sysroot '/x' from SDKROOT is not a directory`); none at all is `no macOS SDK was found:
give --sysroot, set SDKROOT, or install the Command Line Tools (xcode-select --install)`. The system
linker is given `-isysroot` with it, and EMIT's linker reads its `.tbd` stubs from it.
**Alternatives:** *the Command Line Tools path, fixed* — wrong on a machine with only Xcode, and
differs from the SDK clang uses. *Never run `xcrun`* — then every user sets `SDKROOT`. *Run it on
every compile even when told* — a process spawn for nothing.
**Why:** compiling and linking against the same SDK clang would is what makes a unit built by both
agree; a named library leaves room for another C library (yalibc) as another `Libc` and sysroot.

## D779. `<uchar.h>` is cmit's own
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D779)*

**Decision:** the SDK has no `<uchar.h>` and libSystem exports none of its functions, so cmit's
defines `char16_t`/`char32_t` as the target's and the four functions `static inline` over
`<wchar.h>`'s `mbrtowc`/`wcrtomb` (Darwin's `wchar_t` holds a code point); a surrogate half waits in
the last two bytes of the `mbstate_t`, which Darwin's conversion states leave unused.

## D780. `<threads.h>` includes the SDK's `<pthread.h>`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D780); supersedes D641*

**Decision:** `threads.h` includes `<pthread.h>`, `<time.h>`, `<errno.h>`, `<stdlib.h>` and
`<sched.h>` and uses their declarations; its own types are the pthread types themselves.
**Alternatives:** *D641's declarations inside each body* — a unit that also includes the SDK's
`<pthread.h>` would see two declarations of each function, which with the SDK's attributes and
labels conflict.
**Why:** once the platform's header is read, sharing it is the only consistent declaration.

## D781. `__func__` is a symbol of each body
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D781)*

**Decision:** the checker declares `__func__` in each function body with no linkage; lowering gives
it the function's name as a string literal's array (§6.4.2.2). The SDK's `assert` reads it.

## D782. A C99 unit's headers may repeat a typedef as the same type
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D782)*

**Decision:** under `-std=c99` a typedef repeated as the same type is accepted in a header — cmit's
own and the SDK's both name `size_t` and `int64_t` — as clang lets a system header; the unit's own
file may not, and no header may repeat one as another type. From C11 a repetition is C (§6.7p3).

## D783. A header may hold an empty declaration
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D783)*

**Decision:** a `;` alone at file scope declares nothing and is accepted in a header — the SDK's
`__CCT_DECLARE_CONSTRAINED_PTR_TYPES(…);` expands to one in `<sys/socket.h>` — as clang accepts it
in a system header; in the unit's own file it stays an error (§6.9p1 has no such declaration).
**Why:** a header is the platform's, written for its compiler; the unit's own file is held to C.

## D784. `__APPLE_CC__` is defined, so `<TargetConditionals.h>` answers for macOS itself
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D784)*

**Decision:** `__APPLE_CC__` is 6000, as clang has it. With `__GNUC__`, it is what
`<TargetConditionals.h>` takes for a Mac OS X compiler, and the header then defines `TARGET_OS_MAC`,
`TARGET_OS_OSX`, `TARGET_CPU_ARM64`, `TARGET_RT_64_BIT` and the rest from its own table.
**Alternatives:** *predefine every `TARGET_*` macro and answer
`__has_extension(define_target_os_macros)`*, as clang's `-fdefine-target-os-macros` does — a copy of
the SDK's table in cmit, to keep in step with every SDK.
**Why:** the SDK's own table stays the one truth; without either, every header that includes
`<TargetConditionals.h>` (Mach, `os/`, XPC) stops in its `#error unknown compiler`.

## D785. An `aligned` typedef is read where it asks for the type's own alignment
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D785)*

**Decision:** `typedef u_int64_t au_asflgs_t __attribute__((aligned(8)))` (`<bsm/audit.h>`) and
`OSAtomic_int64_aligned64_t` ask for the alignment the type already has, and change nothing; one
asking for any other — more, or less, which GCC lets a typedef — is refused: `the 'aligned'
attribute on a typedef is supported only where it asks for the type's own alignment (8): a type's
alignment is its own`.
**Alternatives:** *a typedef carrying an alignment of its own* — every place that reads a type's
alignment would have to look through typedef names; no header the SDK's C programs use needs it.
**Revisit when:** a header asks for a different alignment.

## D786. GNU's `, ## __VA_ARGS__` drops the comma where the arguments are empty
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D786)*

**Decision:** in a variadic macro's body, `,` `##` `__VA_ARGS__` is the comma and the variable
arguments, nothing pasted, where they are not empty; and nothing at all where they are. Anywhere
else `##` is C's paste. A paste that makes no token is reported and leaves both tokens, as clang
leaves them (it had dropped the right one).
**Why:** `<os/base.h>`'s `OS_ENUM` and `OS_OPTIONS` are written with it, and through them most of
`os/` and `mach/`.

## D787. A header may use the GNU extensions clang lets a system header: a wide enumerator, a zero-length array
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D787)*

**Decision:** in a header, an enumerator whose value only `unsigned int` holds (`IPC_OTYPE_UNKNOWN
= ~0u`) is an `unsigned int`, and so is the enum's compatible type; an enum needing both a negative
value and such a one is refused (`an enum's values need both a negative 'int' and an 'unsigned int'
beyond 'int': no type holds them all`), and a value beyond `unsigned int` stays an error. An array
of length 0 (`struct netfs_status`'s last member) takes no room and is aligned as its element. The
unit's own file is held to C17 for both.
**Alternatives:** *accept them everywhere, as clang does without `-pedantic`* — a program's own
mistake (an enumerator out of range) would go unreported. *A 64-bit enum for any wider value* —
nothing in the SDK needs it.
**Why:** each is what the SDK's Mach and mount headers write; nothing of the unit's own changes.

## D788. `_Pragma`'s operand is expanded first
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D788)*

**Decision:** where `_Pragma (` is not followed by a string literal and `)`, the tokens up to the
matching `)` are macro-expanded and must make one string literal, which is then the operator's
operand; otherwise `_Pragma takes a parenthesized string literal`. The SDK's `API_DEPRECATED_BEGIN`
stringifies its `clang attribute push` with a macro.
**Why:** GCC and clang both expand it; C17 §6.10.9 reads the operand as written, which no header
using the pattern would compile under.

## D789. `#import` is `#include` once
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D789)*

**Decision:** `#import <h>` reads the file only where it has not been read before (by `#include`
or `#import`) and marks it as `#pragma once` marks it, so it is never read again. `<dns_util.h>`
uses it.
**Why:** clang's meaning in C, and the one Apple's headers are written to.

## D790. A piece one copy writes from memory nothing writes before its reads is forwarded
*2026-12-16 · `optimizer.md` § (a) · Decided (Claude, 2026-12-16, D790)*

**Question:** `v = make(3); use(v)` lowers to a copy from the `sret` temporary into `v` and a copy
from `v` into the `byval` argument; `v` is never written another way, yet stays in memory. When may
a piece be read from the memory it was copied from instead?
**Decision:** a piece that would otherwise stay in memory is **forwarded** (a fifth fate) when exactly
one write reaches it, that write is a `copy` covering it whole, its source is memory no split piece
holds or another forwarded piece, and every read of it (a load, a copy out, a part of a load across
pieces) comes after the copy in the copy's own block, or in the entry block of an `if` or `block`
nested there, with nothing between that may write the source's bytes. "May write" is: a store,
copy or fill not shown apart from the source (D793); any other operation that writes or
synchronises, a call included unless its effects say it writes nothing; a nested region holding
either. Accesses to split pieces never write the source, since a split slot's address goes nowhere.
Each read becomes the same read of the source, at the root copy's alignment; the copy in goes. A
chain `a → b → c` forwards to `a`.
**Alternatives:** *A dominance-and-memory-SSA walk across blocks* (LLVM's MemCpyOpt with MemorySSA) —
finds more, at a cost the pass does not otherwise pay, and the cases it adds (a read in a later
block, or in a loop) are where a write between is hardest to rule out. *Forward only whole slots* —
misses a struct of which one field is stored and the rest copied.
**Why:** the reads stay in one straight run of code from the copy, so "nothing writes between" is a
walk of the operations in order, with no join to reason about; the entry block of a nested `if` or
`block` runs only after everything before it, so it is the same run. Every rewritten read sees the
bytes the copy would have put there, so the rewrite is exact, poison and provenance included.

## D791. A range a store writes in part is cut into pieces, not mask-merged
*2026-12-16 · `optimizer.md` § (a) · Decided (Claude, 2026-12-16, D791)*

**Question:** a byte stored into an `i32` and the `i32` read back kept the slot (D731 left widening
out). Reconstruct, or refuse?
**Decision:** reconstruct, by **loosening**: a joined range that a store writes in part, or that a
copy or fill cuts inside, whose every load and store is a scalar of its own width (an integer, or a
float as wide as its store size), is cut at the ends of every access, and each run of bytes between
cuts is a piece. A store across pieces is split into integer parts (`bitcast` a float first, `ext.u`
to its store size, `shr.u` and `trunc` for each part); a load across pieces is the parts put back
together (`ext.u`, `shl`, `or`, then `trunc` or `bitcast`), and any part that is poison makes the load
poison. A loosened range carries its cuts across a copy between two split slots, to a fixpoint. A
pointer or vector access keeps the range as before.
**Alternatives:** *Mask-merge into the wide value* (LLVM's SROA "integer widening": `and` out the
bytes, `or` in the new ones) — needs a `freeze` of the old value, since a byte never written is
poison and would poison the merged whole, and that `freeze` picks a value where memory had none: a
later narrower read of the bytes that were written stays exact, but one of the unwritten bytes is
now a fixed value, which is a refinement but loses information the e-graph can use. *Refuse* — the
union idiom (`u.w = x; u.b[1] = y; return u.w`) and byte-patching are common in C.
**Why:** a piece per byte run keeps per-byte poison exactly as memory does, needs no `freeze`, and
reuses every conversion D731 already has; the assembly is only made where a load spans parts, and
constant parts fold. The integer load of a poison byte is poison by the IR's rule, so making the
whole load poison is exact, not a choice. **Supersedes** D731's widening alternative and D734's "a
fill of part of a piece stays in memory" for the scalar case.

## D792. Forwarding is part of scalar replacement, not a pass of its own
*2026-12-16 · `optimizer.md` § (a) · Decided (Claude, 2026-12-16, D792)*

**Question:** LLVM splits this work between SROA (pieces) and MemCpyOpt (copy forwarding and the
call-slot optimisation), each with its own walk and its own aliasing questions. Where does EMIT do it?
**Decision:** in the same pass: forwarding is one more fate a piece can have, decided after the
others, from the same accesses, pieces and copy segments. The call-slot optimisation (a callee
writing its `sret` straight into the copy's destination) is not done; the temporary and the `byval`
argument a call needs stay, and the local between them goes.
**Alternatives:** *A separate memcpy pass* — re-finds every copy and every access of the slots
scalar replacement already classified, and runs in an order that has to be tuned (LLVM runs
MemCpyOpt both before and after SROA for this reason).
**Why:** a piece's accesses are already listed, cut and typed when its fate is chosen; forwarding is
a question about exactly those accesses. One pass means one place where a slot's fate is decided,
and no ordering between two passes that each undo what the other needs. The call-slot rewrite needs
to know the callee neither reads the destination nor lets it escape before the return, which is the
interprocedural effect summary's to answer, not this pass's.

## D793. When two byte ranges are shown apart
*2026-12-16 · `optimizer.md` § (a) · Decided (Claude, 2026-12-16, D793)*

**Question:** forwarding asks whether a write may touch the source, and a copy out of a forwarded
piece whether it may overlap the source. What is shown?
**Decision:** each address is read as a base plus a constant (through `ptr.add` by constants). Two
ranges are the **same** when base and offset agree; **apart** when the bases agree and the ranges do
not meet, when the bases are two different slots, or when one is a slot and the other a parameter of
the function's entry block (a slot is fresh, so no pointer passed in can reach it). Anything else
**may** overlap. A copy out landing on the same bytes is dropped; apart, it is a `copy`; may
overlap, a `copy.overlap`, and then only when the copy out moves no more than one written part of
the piece, since a copy split into parts reads each part when it writes it.
**Alternatives:** *Ask the alias analysis* (D460) — it runs after this pass, on the promoted
function, and its answers for the shapes here (a slot, a parameter, constant offsets) are these.
**Why:** these three rules are exact and cheap, cover the C shapes (a local, a temporary, an
argument), and never claim apart wrongly; `copy.overlap` is always correct where they say nothing.

## D810. An enum with a fixed underlying type is read in a header, as C23 has it
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D810)*

**Decision:** in a header, `enum e : T { … }` (C23 §6.7.2.2) has `T`'s size, alignment and
conversions; `T` is the unqualified, non-atomic integer type named (an enum is refused, `an enum's
underlying type may not be an enum`, and so is any other type). Each enumerator has the enum's type,
which is compatible with `T` and promotes as `T` does, and must fit `T` (`the value of enumerator
'X' (N) does not fit the enum's underlying type 'T'`). `enum e : T;` alone declares it; elsewhere it
is `enum e`. A later declaration must name the same `T`, a definition of an enum first declared with a
`T` must name it too, and an enum defined without one may not gain one. In the unit's own file the
`:` is refused (`an enum with a fixed underlying type is C23, which cmit reads only in a header`).
**Alternatives:** *accept it everywhere* — cmit is a C17 compiler, and D787 holds the unit to C17.
*Clang's laxer rules* (`enum C : unsigned { C0 = -1 }` wraps, `enum H : int x;` is taken) — each is a
silent change of value or a declaration C23 forbids; refusing costs no SDK header anything.
**Why:** `malloc/malloc.h` and `net/if_var_status.h` write `enum : uint64_t`, and C23 says exactly
what it means.

## D811. A conversion to an enum whose underlying type is `bool` is a conversion to `bool`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D811)*

**Decision:** a value converted to `enum b : bool` becomes 0 or 1 by comparison with 0, as a
conversion to `bool` does (`(enum b)2` and `(enum b)0.5` are 1). Clang 21 keeps the low bit instead
(both are 0).
**Alternatives:** *clang's low bit* — makes `(enum b)2` false, which no reading of C23 §6.3.1.2 gives.
**Why:** C23 says the enum's conversions are its underlying type's; this is where EMIT differs from
clang on purpose.

## D812. A header's struct or union may be empty, of size 0, as GNU's is
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D812)*

**Decision:** in a header, `struct s {};` (and a union) has size 0 and alignment 1; its objects take no
room, so two may share an address. `{}` initializes one; an initializer that would brace-elide into one
is refused (`an initializer for 'struct e', which has no members, needs braces of its own: '{}'`),
as clang refuses it. `_Atomic` of one is refused (clang makes it size 1, which the plain type is not).
The subtraction of two pointers to one is refused (`'-' between pointers to 'struct e', whose size is
0: there is no count of elements between them`), as GCC's division by zero would be meaningless. In the
unit's own file a record with no member is still refused (`a struct needs at least one member`); the
parser no longer refuses it, so the checker can say where.
**Alternatives:** *size 1, as C++* — differs from GCC and clang in C and breaks `sys/user.h`'s layout.
*Accept pointer subtraction yielding 0* — a silent answer with no meaning.
**Why:** `sys/user.h` declares one; GCC's rule is the platform's.

## D813. An empty struct is not passed or returned on Darwin arm64
*2026-12-16 · `aarch64.md` § The calling convention · Decided (Claude, 2026-12-16, D813)*

**Decision:** an argument or result of size 0 takes no register and no stack slot, through `...` too,
and `va_arg` of one reads nothing, as clang's Darwin ABI ignores it.
**Why:** the platform's own compiler's answer, checked by cross-compiled callers and callees
(`driver/tests_gnu_abi.sysl`).

## D814. A transparent union parameter takes any member's type and is passed as its first member
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D814)*

**Decision:** `__attribute__((transparent_union))` on a union's definition (in any file: it is not a
grammar extension, and `__has_attribute` now answers 1) makes a parameter of the type take an
argument of the union's own type or one assignable to a member: the first such member, where a null
pointer constant or a `void *` goes to the first pointer member. Every argument and parameter of the
type is passed as its first member is, as clang passes it. Anywhere but a parameter it is a plain
union. On anything but a union's definition the attribute is ignored with a warning.
**Alternatives:** *pass it as a union* — GCC's and clang's ABIs pass the first member; a union of a
pointer passed in memory would break every `dispatch_*` call. *Clang's choice of member by
compatibility first* — no case in the SDK tells them apart, and assignment's rules are C's own.
**Why:** `dispatch/object.h`, `xpc/xpc.h`, `dns_sd.h` and `os/trace.h` declare their object types so.

## D815. A transparent union's members are checked as GCC checks them
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D815)*

**Decision:** a transparent union needs a member; each member must be an integer or a pointer (not
atomic, not a bit-field) of the first member's size. Each is refused with its own message.
**Why:** every member is passed as the first is; a member of another size or class could not be.

## D816. Clang's os_log builtins are built, byte for byte
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D816)*

**Decision:** `__builtin_os_log_format_buffer_size(fmt, …)` is an integer constant expression of
type `size_t` whose arguments are not evaluated; `__builtin_os_log_format(buf, fmt, …)` writes the
buffer to `buf` (any object pointer) and is `buf` as a `void *`. Both are in `__has_builtin`, in
any file. The layout is clang's: a summary byte (1 private, 2 non-scalar), the item count, and each
item's descriptor (kind << 4 | privacy), size and data; a mask, a `*` width, a `*` precision and a
string's count are items before the argument's; arguments are default-promoted. Where clang warns
and writes something, cmit refuses: a format not a plain string literal, a count of arguments the
format does not take, an argument of the wrong class for its conversion, a mask type outside 1-8
characters, `%n`, `%@`, `%1$d`, `%P` without a precision, an annotated `%%`, more than 255 items.
**Alternatives:** *`__has_builtin` false* — `os/log.h` has no fallback but `#error`, so the header
would stay unread. *Accept what clang warns of* — a buffer logd reads differently from what the
program meant.
**Why:** `os/log.h`, `os/signpost.h` and `os/trace.h` need them, and the buffer is read by libSystem,
so only clang's layout is right. The `os_log()` macros themselves also need GNU statement expressions
and the `section` attribute, which cmit does not read: the headers compile, and the builtins called
directly match clang's bytes.

## D817. Blocks are not read; the headers that need them stay unread
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D817)*

**Decision:** cmit does not define `__BLOCKS__` and does not read `^` declarators; one is refused as
`'^' declares a block, Apple's extension that cmit does not read (clang reads it with -fblocks)`.
`os/activity.h` and `AppleEXR.h` stay unread: clang `-fno-blocks` refuses both at the same places.
**Alternatives:** *implement blocks* — a closure ABI and a runtime (`_NSConcreteStackBlock`,
copy/dispose helpers) for two headers. *Skip a `^` declarator silently* — a header's later use of
the type would fail somewhere less clear.
**Why:** blocks are not C; every other header asks `__BLOCKS__` before using them.

## D830. A statement expression is read in any file, inside a function, and is never constant
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D830)*

**Question:** where GNU's `({ … })` may stand, what its value is, and whether it may be a constant.
**Decision:** `(` directly followed by `{` opens one, in any file. Outside a function it is refused as
clang refuses it, `statement expression not allowed at file scope`. Its value is the last block
item's when that is an expression statement, looking through labels (`({ l: 7; })` is 7), after
lvalue conversion: an array decays, a function becomes a pointer, qualifiers go, and a bit-field's
value has its declared type (`unsigned int` for an `unsigned :3`), not the promoted one. Anything else
last — a declaration, a null statement, `({})` — makes it `void`. It is never an lvalue and never an
integer constant expression: not in a `case` label, an array size at file scope, `_Static_assert` or
a static initializer. Nesting, use in a macro argument, VLAs inside and `sizeof`, which does not
evaluate it, are all as for any expression. No warning is given in the unit's own file.
**Alternatives:** *clang's folding* — clang folds `({ 1; })` in a `case` and a static initializer;
GCC refuses, and C has no rule that would make a block a constant, so cmit stays with GCC. *Header
only* — `os_log()` is expanded in the unit's own file, so a statement expression must be read
there. *A pedantic warning* — cmit is not a pedantic compiler (D769).
**Why:** `<os/log.h>` and `<os/signpost.h>` are built on them, and so are many projects' macros.

## D831. Nothing jumps into a statement expression; `break` and `continue` may not leave a loop's head
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D831)*

**Decision:** a statement expression joins the scopes a jump may not enter (`Checker.vm_scope`):
a `goto` to a label inside one from outside is `cannot jump from this goto statement to its label`,
a `case` inside one of an outer `switch` is `cannot jump from switch statement to this case label`,
clang's texts. `break`, `continue`, `goto` and `return` leave one, as from any block. In a loop's
controlling expression (`while`, `do … while`, a `for`'s condition and step) a `break` or
`continue` inside a statement expression is refused: `'break' in the condition or step of a loop:
clang binds it to this loop and GCC to the enclosing one`. In a `switch`'s controlling expression and
a `for`'s first clause both compilers bind it to the enclosing statement, and cmit does too.
**Alternatives:** *clang's binding* — a program meaning GCC's would loop for ever under it; *GCC's*
— the reverse. Refusing is the one answer that cannot run a program wrongly.
**Why:** a jump into one would skip what makes its value; the loop head is where the two compilers
disagree.

## D832. In a function with a `goto`, no label or jump inside a statement expression under `&&`, `||` or `?:`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D832)*

**Decision:** a function holding a `goto` is lowered to plain blocks (D191's flat form). There a
label or jump inside a statement expression that is an operand of `&&`, `||` or `?:` — a region of
its own in the IR — is refused as not yet lowered: `a label or a jump in a statement expression inside
'&&', '||' or '?:' in a function with a 'goto'`. Everywhere else they are lowered.
**Alternatives:** *lower those operands to plain blocks too* — the whole expression lowering would
need a second form for one corner no header uses.
**Why:** the IR's `if` region cannot be left by a branch to a plain block; no SDK macro needs it.

## D833. `__COUNTER__` counts its expansions in the unit
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D833)*

**Decision:** `__COUNTER__` is 0, then one more each time it is expanded, through the whole unit
and its headers, in `#if` too, as GCC and clang have it; `#ifdef __COUNTER__` is true.
**Why:** `<os/log.h>` pastes it into the label of each format string it makes.

## D834. A `section` attribute places an object of static storage duration
*2026-12-16 · `cmit.md` § Headers, `ir.md` § Functions, globals and attributes, `toolchain.md` § Sections · Decided (Claude, 2026-12-16, D834)*

**Decision:** `__attribute__((section("segment,section[,type]")))` on an object of static storage
duration (file scope, or `static`/`extern` in a block) puts it there. The argument is one string
literal (adjacent ones joined); blanks around each part are dropped, as clang reads it. Mach-O's
rules hold: a segment and a section of 1 to 16 bytes, a known type. EMIT writes two types, `regular`
and `cstring_literals`; any other known one is refused, as are section attributes (a fourth part).
Refused too: a section on a function (cmit's code is all in `__TEXT,__text`), on a local, a typedef,
a member or a parameter (clang's error), on a thread-local object, a strings section for what is not
an array of characters, a non-const object in `__TEXT` (never written to), two declarations naming two
sections, one section given two types in a unit (clang's "section type conflict"), the sections EMIT
fills itself (`__TEXT,__text`, `__DATA,__data`, …), `__PAGEZERO` and `__LINKEDIT`, and any target
but Darwin. The IR carries it as a global's `section "…"`, spelled `segment,section` or
`segment,section,cstring_literals`; the verifier refuses it on an `extern`, `thread_local` or
`common` global. The object model's `Section.name` holds it; a named section's bytes are written
whatever they are (zeros too), of kind `cstring` for strings, where each object's bytes must be one
string with its one NUL last, and `data` otherwise. The EMIT format writes the name in the section
record's name field, version unchanged. EMIT's linker makes one output section per
`segment,section`, after its own: strings and a `__TEXT` section read-only (so a pointer there is
refused), others writable; a segment that is none of EMIT's own follows `__DATA`, writable.
**Alternatives:** *refuse it* — `os_log()` cannot be written without it. *Any section type* — the
writers know two. *Functions too* — a second text section needs a code layout EMIT does not have.
**Why:** logd finds a message's format in `__oslogstring`; the attribute is how the SDK puts it there.

## D835. `internal_linkage` is `static` on the first declaration
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D835)*

**Decision:** on a file-scope object or function with no storage class, `internal_linkage` reads the
declaration as `static`. On a `static` one, or a static local, it changes nothing. After a declaration
with external linkage it is clang's error, `'internal_linkage' attribute does not appear on the first
declaration`. On an `extern` declaration, or a declaration in a block (`extern` or a function), it is
refused; on an automatic local it is clang's warning, ignored; on anything else clang's warning
`'internal_linkage' attribute only applies to variables, functions, and classes`. With an argument,
`'internal_linkage' attribute takes no arguments`. A later declaration without it is read as C reads
one after a `static` one, so a plain object redeclaration is refused where clang lets the attribute
carry over.
**Why:** `<os/log.h>`'s format strings are declared with it; C's `static` already has every rule.

## D836. An assembler label on a static local is read and changes nothing
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D836)*

**Decision:** `__asm("LOS_LOG0")` on a block-scope `static` object is accepted, whatever its
spelling, and the object keeps cmit's own name for it (`main._os_fmt_str`). On an automatic local it
is still refused (D770).
**Alternatives:** *name the symbol so* — a static local's symbol is local to the object and no other
object refers to it; the name changes nothing a program can see.
**Why:** `os_log()` gives each format string such a label.

## D837. `stack_protector_ignore` and `uninitialized` are ignored
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D837)*

**Decision:** both are read and change nothing, and `__has_attribute` answers 1 for them.
**Why:** cmit makes no stack protector and does not fill automatic variables, which is all they turn
off; `os_log()`'s buffer is declared with both.

## D838. EMIT's linker defines `__dso_handle` as the executable's header
*2026-12-16 · `toolchain.md` § The linker · Decided (Claude, 2026-12-16, D838)*

**Decision:** a reference to `__dso_handle` that no input defines is the address of the
executable's Mach-O header, as Apple's linker defines it; an input's own definition wins.
**Why:** `os_log()` passes `&__dso_handle` so the log names the image a message came from.

## D839. `__label__` is refused
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D839)*

**Decision:** a local label declaration, `__label__ x;`, is refused: `local labels ('__label__') are
not supported: a label's scope is its function`.
**Alternatives:** *implement them* — a second label scope inside the function for a feature no SDK
header uses.
**Why:** labels in a statement expression work as any label in the function; only a macro used twice
in one function needs `__label__`.

## D840. `__builtin_constant_p` of a string literal is 1
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D840)*

**Decision:** besides an integer or floating constant, a string literal (of any prefix) makes
`__builtin_constant_p` 1, as GCC and clang answer; a pointer object holding one does not. D765's
answer is widened by this, and `swift_newtype` joins the ignored notes for Swift.
**Why:** every `os_log()` asserts `_Static_assert(__builtin_constant_p(format), …)`.

## D850. Forms are listed from the op type by reflection; a field is a parameter or an `@operand`
*2026-12-16 · `backends.md` § Instructions · refines D151*

**Decision:** the shared back end lists a target's forms from its op enum alone (`forms[F]()`, in
`backend/forms.sysl`), with sysl's `T::Variants`, `c::Fields`, `T::Make` and field annotations. A
variant's field is either a **parameter** — a `bool`, a simple enum, or a data enum whose own fields are
parameters or operands — or an **operand**, marked `@immediate` (an integer the instruction holds) or
`@operand` (anything else: a symbol, a slot, a physical register a pseudo names; a `new` integer type
such as `SlotId` and a plain alias such as `PReg` look alike to reflection, so the mark, not the type,
says which is an immediate). Parameters multiply the forms; operands
do not, and hold a placeholder in the listed form (`Placeholder`, else a data enum's first variant, else
the zero value). A form's name is its variant's followed by its parameters' (`MAlu(AlAdd, SzX, SkLsl)`).
A field that is neither finite nor an operand is named by `form_defects` ("parameter 'n' of BadOp.BWide
is uint, which is neither finite nor an @operand"), and so is a field marked both, or an `@immediate`
that is not an integer; `verify_target` reports them.
**Alternatives:** *A hand-kept `all_forms()` list*: falls out of date silently, which is the mistake
D151 exists to avoid. *A table of opcode numbers* (LLVM): loses the exhaustive `match`. *A generator*:
a second tool for what reflection already does when the compiler is built.
**Why:** the op type is the one statement of the forms; reflection makes the list a function of it, and
the annotation makes the parameter/operand split checkable rather than a convention.
**Revisit when:** a target needs a form set reflection cannot reach (a parameter whose values are
computed, not declared).

## D851. An immediate of a description names an `@immediate` field of the op, both ways
*2026-12-16 · `backends.md` § Operands and constraints*

**Decision:** each immediate operand of a form's description has the name of an `@immediate` field of
the op's variant (a field inside a parameter is named by its path, `mode.off`), and each such field is
an immediate of the description; `verify_target` refuses either half ("immediate 'k' is no @immediate
of the op", "@immediate 'imm' has no immediate in the description"). Register operands
are the instruction's values and labels its successors, so neither is a field.
**Alternatives:** *Positional immediates* (LLVM's `MachineOperand` list): an index typed nowhere, the
classic `getOperand(2).getImm()` bug. *No link*: the description and the op could disagree on what an
instance carries.
**Why:** the link is what lets shared code read an instance's immediates by name, and it is checked
from both sides when the compiler is tested.

## D852. An immediate is a range and a power-of-two scale; a shifted field is a scaled one
*2026-12-16 · `backends.md` § Operands and constraints, § Encoding*

**Decision:** an immediate or a label states `lo`, `hi` and `scale`: its values are the multiples of
`scale` in `lo..hi`. Its field holds the value divided by the scale, in two's complement sign-extended
to the field's width when `lo` is negative, so signedness is a fact of the range, not a flag. There is
no separate shift attribute: `movz`'s `lsl #16·hw` is a range `0..48` of scale 16, a 12-bit immediate
shifted by 12 a scale of 4096. A scale must be a power of two and each end a multiple of it;
`verify_target` checks that, and that the field is wide enough for the range (`range_bits`). The generic
encoder (`encode_form`) refuses a value outside the range or off the scale by message.
**Alternatives:** *`imm`/`simm`/`uimm` kinds with a separate shift* (TableGen's operand classes):
three spellings of one idea, and a shift that is a scale in disguise. *Arbitrary scales*: no ISA has a
non-power-of-two scale, and allowing one hides typos.
**Why:** one shape covers every A64 immediate the selector makes, and the checks fall out of
arithmetic on it.
**Revisit when:** a predicate immediate (A64's bitmask, D155's named predicate) is described; it is a
kind of its own, not a range.

## D853. `verify_target` answers every defect, one line each, in a fixed order
*2026-12-16 · `backends.md` § Checks on the description itself · refines D154*

**Decision:** `verify_target(t)` returns every defect as a line naming its subject (`target 'x'`,
`form 'TLd': …`, `class 'low' …`, `bank 'gpr' …`, `forms 'A' and 'B' both match 0x…`), in the order:
the op type, the forms described (each once, none unknown), the banks, the classes, each form's
operands, constraints, syntax and encoding, then every overlapping pair. A form with any defect is left
out of the overlap check, whose witness is a word both forms match. A target's test asserts the list is
empty; a test of a check asserts the exact list.
**Alternatives:** *The first defect only*: a new target finds its gaps one run at a time. *A structured
error type*: the messages are the interface a person reads, and exact text is what the tests assert.
**Why:** a description is written in bulk, so every gap at once is what its author needs; skipping a
broken form's overlaps keeps one mistake from becoming many lines.

## D854. The toy target: four registers, five forms, every check refused on purpose
*2026-12-16 · `backends.md` § Migrating the A64 member, step 1*

**Decision:** `backend`'s tests hold a toy target (`tests_desc_support.sysl`): registers 0–3 in one
bank (3 reserved, 2 callee-saved), classes `gpr` (0–3) and `low` (0–1), and an op type of four variants
and five forms — `mov` of two registers, `add` with an 8-bit immediate and a tie, `ld` with a
scaled signed offset and a `low` base, and `j.eq`/`j.ne`, one variant whose condition is a parameter,
with a label. It is sound; each test changes one fact and asserts the exact defect list, and the
generic encoder is checked at every range boundary, one past each, and off its scale.
**Alternatives:** *Prove the checks on A64 directly*: A64 has no description until step 3, and a real
target cannot be broken in every way on purpose.
**Why:** a check that has never refused anything is not known to work; the toy makes each one fire.

## D855. A condition is a parameter, so each condition is its own form; three operand kinds for now
*2026-12-16 · `backends.md` § Operands and constraints · follows D151*

**Decision:** a condition code is a finite parameter, as D151 already lists it, not an operand kind:
`b.eq` and `b.ne` are two forms, each with its own encoding constant, syntax and (later) semantics. The
description's operand kinds are a register of a class, an immediate, and a label. Symbols, frame objects
and the fixed-register lists of `ret`/`call` get kinds when step 3 describes the forms that carry them.
**Alternatives:** *A condition operand* (LLVM's `CondCode` operand): the semantics of a form then
branches on an operand, and the checks see one form where the machine has sixteen.
**Why:** sixteen small forms are cheap to list, and each can be checked on its own.

## D856. A64's operands stay in their variants, marked `@operand`
*2026-12-16 · `backends.md` § Migrating the A64 member, step 2 · refines D151, D163*

**Decision:** migration step 2 marks each immediate, symbol, slot, callee name, stack size and named
physical register of `MOp` (and of `AMode`, `FrameRef` and `Callee`, which stay parameters) as
`@immediate` or `@operand`, instead of moving them out to a separate operand list: `MMovz(sz: Sz,
@immediate imm: u16, @immediate shift: u8)`. `forms[MOp]()` lists all 967 forms; no use site changes.
Two spellings depend on an operand today — `MBfx`'s word (`bfx_word` of `lsb` and `width`) and
`MSaveRegs`/`MLoadRegs`'s `str`/`stp` (whether `b` is `NOREG`) — and step 3 makes each an alias or
splits it into two forms, since a form's syntax may not depend on an operand.
**Alternatives:** *`MMovz(sz)` with the immediates in a list beside the op* (the spec's first wording):
every one of A64's ~1100 uses of `MOp` rewritten, the immediates read back by position and type-checked
nowhere. *A second, finite "form" enum mirroring `MOp`*: the same variants stated twice.
**Why:** named, typed operand fields are Cranelift's `MInst` design, which reads far better than LLVM's
positional operands; the annotation adds the enumerability neither has. A form is still exactly the
variant with its parameters fixed.

## D857. The description's register file: banks with the platform's sets, classes as register lists
*2026-12-16 · `backends.md` § Register file*

**Decision:** for now a description holds its banks — each with the allocatable, reserved and
callee-saved registers, which are the platform's facts (D129) carried beside the ISA's — and its
classes, each a bank and a list of register numbers, the number being what an encoding field holds.
`verify_target` checks every class value is described once, names a bank, is non-empty, lists each
register once and has an allocatable one; each bank's sets list registers once, allocatable and reserved
are apart, callee-saved ⊆ allocatable, and every allocatable register is in a class of its bank.
Register units and sub-registers (D162) come with the first class pair that aliases in a way numbers do
not show.
**Alternatives:** *Units first*: nothing reads them yet, and A64's `w`/`x` views share numbers.
**Why:** these are the facts the allocator already assumes, now checked.

## D858. Which of D154's checks exist now, and which arrive with later steps
*2026-12-16 · `backends.md` § Checks on the description itself*

**Decision:** step 1 builds the checks the description's present fields decide: forms, register file,
operands, constraints, syntax holes, encoding completeness and widths, overlap, and out-of-range
refusal in the generic encoder. Legal coverage and rule output arrive with the rule check (step 5),
encode/decode and print/parse round trips with the decoder and parser (step 6), semantics with step 4,
roles and dead forms with step 8, the CC with step 7.
**Why:** a check over a field nothing fills cannot fail, and a check that cannot fail proves nothing.

## D859. An overlap is refused outright until aliases and decode priority exist
*2026-12-16 · `backends.md` § Checks on the description itself*

**Decision:** any two sound forms whose fixed bits agree are refused, with a word both match. Declared
aliases and subset-priority pairs (D154's exceptions) arrive with the decoder in step 6, together with
the data that names them.
**Why:** an exception with nothing to declare it is an unchecked hole.

## D870. `-O1` inlines in the module phase, from optimised copies, callees first
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D870)*

**Decision:** `module_phase` runs `inline_calls` above `-O0`, after the constant globals and before
the last removal. The call graph's strongly connected components (Tarjan's, over direct calls, a
`tail call` included) are walked callees first. A function first receives the bodies chosen for its
own calls; then, when a function outside its component calls it and it may be inlined at all, the
`-O1` function pipeline runs over a copy of it, and that copy is what its callers receive and what its
cost is read from. The function itself is left as it was for the back end's pipeline, which runs once
over every function, so a caller that received a body is promoted and optimised again with it (D266's
last point), and a program no call of which is inlined compiles exactly as before. The copies' passes
run under the module phase's own manager, verified and audited as any session is; a refused audit
stops the phase and the driver reports it.
**Alternatives:** *optimise every function in the module phase and hand the back end optimised
functions* — the back end runs its pipeline anyway, so each function would be optimised twice, and
`optimise`'s contract (D670) would change for every front end. *LLVM's CGSCC interleaving* — a pass
manager running function passes inside the call-graph walk, with the invalidation rules D267 exists to
avoid. *Inline the unoptimised body and let the caller's pipeline clean it* — the size judged would be
an estimate again, which is what D266 rejects.
**Why:** the inlined body is the optimised one and its size is measured, not estimated; only the
functions some outside caller calls pay for a copy, and nothing else moves.

## D871. `inline.always` and `inline.never` in the IR
*2026-12-16 · `ir.md` § Functions, globals and attributes · Decided (Claude, 2026-12-16, D871)*

**Decision:** both are function attributes written after `used`. A `decl` is refused either (`a
\`decl\` has no body to inline, so it is not \`inline.always\``), and one function is refused both.
`inline.always` passes the cost test and nothing else: a recursive edge, a variadic callee, a callee
with a `tail call` and a `tail call` site are still never inlined (D875), and `-O0` inlines nothing.
**Alternatives:** *an error when `inline.always` cannot be honoured* (GCC's) — a header's
`always_inline` helper that recurses would break a build for a hint; clang too drops it silently.
**Why:** the front end's request is a request about cost, not about meaning.

## D872. A body's cost is its extraction cost on the target
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D872)*

**Decision:** the cost of the optimised copy is the sum over its reachable operations of what
extraction charges for them (`Costs`): one each (a `break`, a `continue` and an `if` are a branch);
nothing for `ret` (the call's cost counts it), `yield`, `block`, `loop`, `assume`; and, where the target folds an address into its loads and stores
(`Costs.indexed`), nothing for an `addr` or `ptr.add` all of whose uses are a load's or a store's
address.
**Alternatives:** *LLVM's `InlineCost`* — an estimate of the body after simplification by a second,
smaller simplifier, with bonuses and a threshold of 225 tuned against benchmarks; it drifts from what
the optimiser does. *Bytes of machine code* — exact, but needs the back end per candidate.
**Why:** one cost model for selection and inlining, read off a body the optimiser has already
simplified; the same number that decides how an operation is selected decides whether it is worth a
call.

## D873. A call's cost: the call, a move per value, a word's load and store per struct word
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D873)*

**Decision:** `Costs` gains `call` (2: the branch and the return), `move` (1) and `reg_struct`
(16 bytes). A call costs `call`, a `move` for each scalar argument and result, and for a struct by
value (`byval` or `sret`) of at most `reg_struct` bytes a load and a store for each 8-byte word —
what passing it in registers takes — or one `move` of its address when larger, plus for a larger
`byval` the copy as words. A callee is inlined when its body costs no more than its call. The target
supplies the numbers with its `Costs`; the driver passes AArch64's `address_costs`.
**Alternatives:** *a fixed threshold* (LLVM's 225, GCC's `max-inline-insns-auto`) — a number with
no unit that no other part of the compiler shares; it inlines bodies twenty times the size of the call
on a benchmark's say-so. *Call cost from the ABI lowering itself* — exact, but the IR's inliner would
need the back end's frame code.
**Why:** at `-O1` inlining must never grow code, and with this rule it cannot by the model's own
count: the body replaces a sequence at least as large. Growth for speed is `-O2`'s trials.

## D874. How a body is spliced
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D874)*

**Decision:** the call's arguments are the body's parameters. A `byval` parameter is a fresh slot of
the caller's, holding a `copy` of the argument's struct; an `sret` parameter is the call's
destination. The callee's slots are appended to the caller's. A body of one reachable block ending in
its one `ret` is written in the caller's block where the call was, the `ret`'s values standing for the
call's results. Any other body is the region of a `block` labelled with the callee's name, each `ret`
a `break` out of it; its results are the call's. Blocks the callee's entry does not reach are not
copied. A body with an `alloca` is bracketed by `stack.save` and `stack.restore`, so inlining into a
loop does not grow the stack each time round. A body that never returns (no reachable `ret`) leaves
the rest of the caller's block `unreachable`.
**Alternatives:** *always a `block`* — correct, but the e-graph does not see through a region's
results, so `add 10, 1` then `add %r, 2` across one stayed unfolded; a single-block body is the common
case. *Plain blocks and branches* (LLVM's) — loses the structured form every later pass relies on.
**Why:** the structured IR has a form for "a body that returns from several places" already; the
straight splice gives the optimiser the whole expression where nothing needs a region.

## D875. What is never inlined
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D875)*

**Decision:** an edge inside a component (direct or mutual recursion; its first entry may still be
inlined into a caller outside it); a callee that is `inline.never`, a `decl`, or variadic; a callee
holding a `tail call`; a `tail call` site.
**Alternatives:** *inline a variadic callee* — `va_start` reads the callee's own frame, which the
caller's has no layout for. *Turn the callee's tail call into a call* — the guarantee a `tail call`
makes (constant stack) would be broken by the caller it is inlined into. *Inline one level of
recursion* — `-O2`'s trials may.
**Why:** each is a case where the body cannot keep its meaning in the caller's frame, or where
inlining could not end.

## D876. An exported or address-taken function is inlined and kept
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D876)*

**Decision:** the inliner takes no account of whether a callee can be reached otherwise; the
module phase's removal, run after it, deletes an internal function no reference reaches any more
(a `static inline` helper every call of which was inlined) and keeps the rest.
**Why:** one mechanism decides what stays (D672); the inliner deciding it too could only disagree.

## D877. Inlined scopes in the IR
*2026-12-16 · `ir.md` § Source locations · Decided (Claude, 2026-12-16, D877)*

**Decision:** a function declares its inlined scopes in its body, after the slots: `inlined 2 = @c
#"b.h":7:12 in 1`. A location's scope is a field of the interned location, printed `#7:17 in 1`.
Scopes are numbered from 1 in order and a scope's call is in an earlier one or none; the parser and
verifier refuse the rest. Inlining a body pushes a scope for the call, then the callee's own scopes
renumbered after it, and remaps each location of the body into its scope. Every pass that rebuilds a
function carries the scopes with its locations (`Func.inherit`). The interpreter reports a trap in the
innermost inlined function, so its message is the same before and after (D191).
**Alternatives:** *the header* (the spec's first word) — unreadable at twenty scopes, and the scopes
are body content. *A separate table per location* (LLVM's `DILocation` `inlinedAt` chain of metadata
nodes) — the same chain, as a node per location; here it is one number per location and one line per
call site.
**Why:** DWARF's inlined subroutines and a profiler's attribution need the chain; the text shows it
and a test can check it.

## D878. cmit: `always_inline` and `noinline`
*2026-12-16 · `cmit.md` § Headers · Decided (Claude, 2026-12-16, D878)*

**Decision:** both are honoured: on any declaration of a function they hold for its definition,
which lowers with `inline.always` or `inline.never`. Given both, as clang accepts without a word,
`noinline` wins. Elsewhere each is clang's warning, `'always_inline' attribute only applies to
functions and statements` (and `'noinline' …`). C's `inline` and `static inline` ask the inliner
nothing: they are rules about definitions (§6.7.4), and the cost decides as for any function.
**Alternatives:** *`inline` as a hint* (LLVM's `inlinehint`, a higher threshold) — at `-O1` the
cost rule already inlines what is no bigger than its call, which is what a `static inline` helper
usually is; a hint would let `-O1` grow code.
**Why:** headers use both to say what they mean; ignoring them (D767's old answer) threw that away.

## D879. What inlining leaves as it was
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D879)*

**Decision:** no further restriction for: a call inside a loop (inlined there, each call its own
scope); a thread-local's address (an operation of the body, taken in whatever thread runs it); the
floating-point environment (each operation carries its own `FpEnv`, D540s, so a strict body stays
strict in a default caller and the other way round); `noreturn` (D874's `unreachable`). The
interpreter and the native code agree before and after (D191), checked by every `ran` test at `-O1`.
**Why:** each is a property of operations, which are copied whole.

## D880. Strongly connected components are EMIT's own
*2026-12-16 · `optimizer.md` § (e) · Decided (Claude, 2026-12-16, D880)*

**Decision:** an iterative Tarjan over the call edges, in `opt/inline.sysl`, members of a component
sorted by index, components in reverse topological order (callees first).
**Alternatives:** *the standard library* — it has no graph algorithms (`sysl/library/sysl/` has no
SCC, topological sort or graph type), so there was nothing to use; a candidate for it.
**Why:** iterative, so a deep call chain cannot exhaust the stack.

## D890. Syntax is a template with typed holes, formats, placed pairs and optional parts
*2026-12-16 · `backends.md` § Assembly syntax · refines D156*

**Decision:** a form's syntax is one template string (`backend/syntax.sysl`): literal text; `{x}`, operand
`x` written by its kind; `{x:f}`, an immediate in a shared format (`hex`, or `+`, a signed term `+ 8` /
`- 8`); `{v@r}`, the values of `v` each with the physical register of `r` it is placed in (`x0: %a`);
and `{?…}`, an optional part written only where a hole inside it is *present* — an immediate other than
0, a list that is not empty, anything else always. The first word is the mnemonic. A target's own
rendering of a kind (a predicate's immediate: A64's 8-bit float) is its printer's, keyed by the
predicate's name, not a format.
**Alternatives:** *A combinator set* (`seq(lit("ldr "), op("d"), opt(…))`): type-checked, but a 967-form
table of nested calls does not read against a manual or a printed listing, and every combinator is a
function the parser must invert anyway. *TableGen's AsmString* (`$op`, `{a|b}` variants): its
alternatives select a *dialect*, not a value, so "omit `, lsl #0`" and "`[x0]` when the offset is 0" live
in hand-written `printOperand` C++ per operand class, and the parser has its own matcher tables; the
two are kept in step by hand.
**Why:** presence makes the value-dependent omissions that every ISA's preferred syntax has (`lsl 0`, a
zero offset, an empty result list) data, so the one template is enough for the printer and, from step 6,
the parser (an optional part absent ⇔ its holes take their absent value), with no per-operand C++. The
holes are checked against the operands both ways, so a template cannot name what the form lacks or drop
what it has.
**Revisit when:** a syntax needs a choice among more than "written or not" that no alias expresses.

## D891. A form's syntax is its MIR text; results are written before ` = ` by the text form
*2026-12-16 · `backends.md` § Assembly syntax · follows D38*

**Decision:** the template A64 describes is the form's MIR text after the results: `add.x {n}, {m}`. The
text form writes every result first (`%r:gpr64 = `), as D38 has it, so a template need not name a
result; one that does names it once. The system assembler's spelling (`add x0, x1, x2`, `#imm`,
`@PAGE`) is a dialect over the same holes, added with the parser in step 6.
**Alternatives:** *Results as holes in every template* (`{d} = add.x …`): the mnemonic is then not the
first word, and a call's result list needs a template-level escape for ` = ` on an empty list. *Describe
the system assembler's syntax now*: nothing reads it until step 6, and the MIR text is what every test
asserts today.
**Why:** results left of `=` are one rule of the text form, not a fact of each instruction; keeping
them out of 967 templates removes 967 chances to get them wrong.
**Revisit when:** step 6 adds the assembly dialect; it names results as holes where the assembler does.

## D892. An alias is a template with equality conditions on the form's numbers; the first that holds wins
*2026-12-16 · `backends.md` § Assembly syntax · refines D156*

**Decision:** `d.alias([holds("lsb", 0), holds("width", 8)], "sxtb.x {n}")`: an alias belongs to one form,
is tried in order, and is written where every condition holds; it may leave out the operands its
conditions fix. A condition tests a number the instance holds — an immediate, a predicate's immediate,
a physical register or an attribute — for equality. Every alias the printer has today is preferred; a
non-preferred alias (one the parser accepts and the printer never writes) arrives with the parser.
**Alternatives:** *Arbitrary predicates* (LLVM's `MCOperandPredicate` C++): unreadable as data and not
invertible. *Aliases as separate forms*: they are not forms — they decode to the same instruction.
**Why:** the ARM ARM states its preferred disassembly as exactly such equalities (`SBFM` with `immr` 0 and
`imms` 7 is `SXTB`); equality is enough for every A64 alias EMIT writes, and the parser inverts it by
filling the fixed operands.
**Revisit when:** an alias needs an inequality or a relation between two operands (`LSL` as `UBFM`).

## D893. Operand kinds for every A64 operand: any-class and list values, predicates, physical registers, symbols, slots, attributes
*2026-12-16 · `backends.md` § Operands and constraints · closes D855's deferral*

**Decision:** beside a register of a class, an immediate range and a label, a description names: a
register of **any class** (a copy's, an argument's), whose relation to the rest is the target's own; a
**register list**, every remaining value read (the last value read) or every result (the only value
written); an immediate a **named predicate** admits (`logical`, `arith`, `fp8d`, …); a **physical
register** or a **list** of them, written in a class's view unless a value is placed in it; a **symbol**;
a **frame object**; and an **attribute**, a number the passes read that the text does not show (a call's
bytes of stack arguments). Each non-value kind but a label names an `@operand` field of the op, by path,
and each `@operand` field is described, as D851 has it for `@immediate`s. None of the new kinds has an
encoding yet; a pattern binding one is refused.
**Alternatives:** *A single "other" kind*: the printer, the allocator and the future parser each need to
know what the operand is. *Leave the stack bytes printed*: changes every MIR listing for a fact the
frame pass alone reads.
**Why:** these are exactly what A64's 80 variants carry, so each is described, checked and printed by
shared code.
**Revisit when:** the parser arrives: an attribute cannot round-trip through text, and the round-trip
check names each one as such.

## D894. A value placed in a physical register is a constraint, `Placed(value, reg)`
*2026-12-16 · `backends.md` § Operands and constraints*

**Decision:** `Placed("a", "regs")` says the values of `a` sit in the registers the op's `regs` field
names (a return's, a call's arguments and results, an argument's register). A list goes with a list and
one value with one register. The printer writes a placed register in its value's class view (`w1` for a
`gpr32`), and `{a@regs}` writes the pairs.
**Alternatives:** *`Fixed(name, reg)` per instance*: the register is an operand of the instance, not a
fact of the form.
**Why:** it is the allocator's `fixed_defs`/`fixed_uses` (`target.sysl`) as data; step 8 can derive those
hooks from it.

## D895. Effects on machine state beside the operands: sets, reads, clobbers, by name
*2026-12-16 · `backends.md` § Operands and constraints*

**Decision:** a form lists what it does to named state (`nzcv`): `sets`, `reads` (`fccmp` both), or
`clobbers` — leaves it unspecified, as a call or `chkstk` does. Each is stated once and names a state.
**Alternatives:** *Implicit-def register lists* (LLVM's `Defs = [NZCV]`): no "unspecified", which is what a
call's clobber is, and flags are not an allocatable register on most targets.
**Why:** the three are what A64's `FlagUse` says, and the semantics of step 4 read them.

## D896. A form may leave its operands' classes to the target's own check
*2026-12-16 · `backends.md` § What is derived*

**Decision:** `d.own()` marks a form whose operand classes the target checks in its own code — an atomic
or a store, whose value's class depends on the access beside an address, and `sbfx.x`, which may read a
`gpr32` when the field lies in the low 32 bits. Its operand summary is "own" whatever its operands say.
**Alternatives:** *Class sets per operand*: `sbfx`'s narrow view depends on `lsb + width`, a relation
between immediates no set states. *Derive "own" from mixed classes*: `str.x` (value and address both
`gpr64`) is own today because its variant's check is; deriving would change its diagnostics.
**Why:** MLIR's `hasVerifier` is the same idea — a form says that its target code adds checks — and it
keeps the derived rule equal to the one the level checks.

## D897. The mnemonic, the operand count and the typing rule are derived from the description
*2026-12-16 · `backends.md` § What is derived · migration step 3*

**Decision:** an instance's mnemonic is the first word of its chosen template (an alias's where one
holds); its operand count the values it reads, -1 with a list; its rule's result side none, one class,
or own (more than one result, a list, any class); its operand side none, one class, or own (`own()`, a
list, any class, or mixed classes); its flags clobbers, else reads, else sets, else none. `mword`,
`op_operands` and `op_rule` are these. Before the hand-written ones were deleted, all three were asserted
equal to them for every form at three operand fillings and for every alias case (2985 instances); the
one difference, a load from a frame object (`AmFrame`), whose hand-written rule asked `CrOne(gpr64)` of
operands it has none of, reads `CrNone` now, which no check can tell apart.
**Why:** each fact was stated twice by hand; now once, and checked.

## D898. A form with no pattern is not encoded yet
*2026-12-16 · `backends.md` § Checks on the description itself · refines D858*

**Decision:** a description's pattern may be empty: the form is a pseudo expanded before encoding, or one
whose encoding arrives with step 6. The encoding checks and the overlap check skip it; a binding with no
pattern is refused ("binds fields, but has no pattern").
**Why:** A64's patterns live in `encode.sysl` until step 6 moves them; until then the description holds
everything else, checked.

## D899. `sxtb`/`uxth`/`sxtw` and the lone `str`/`ldr` of a register save are aliases, not forms
*2026-12-16 · `backends.md` § Migrating the A64 member · resolves D856's two spellings*

**Decision:** `MBfx` keeps one form per sign and width, with aliases for a field from bit 0 of 8, 16 or (at
64 bits) 32 bits; `MSaveRegs`/`MLoadRegs` keep one form per write-back, with the lone register's
`str`/`ldr` an alias where `b` is `NOREG`.
**Alternatives:** *Split each into two variants*: every user of `MSaveRegs` (the frame pass, its tests)
decides which to build, for a difference that is only spelling; and `sxtb` *is* `sbfm` in the
architecture.
**Why:** the alias mechanism exists for exactly this, and the ARM ARM draws them as aliases too.

## D900. The description is built once per thread at run time, never as a folded module value
*2026-12-16 · `backends.md` § The target description, § Open · decides the Open item*

**Decision:** A64 keeps its 967 descriptions in a `@thread_local` table filled on first use and indexed by
`form_index` (D901), not in a module `val`. Measured (sysl 0.20.0): a module `val` whose initializer
builds heap data is evaluated by the compiler *and* computed again at startup — the binary is the same
size whatever the table holds — and the compile-time evaluation costs about 1.6 ms per entry of a few
strings (50 000 entries: a 79 s build against 1.2 s with the same table built in `main`). The A64 table
built at run time costs under 5 ms per thread (a test that builds it and derives 2985 mnemonics runs in
5 ms), while the same table as a module `val` took the cold build of `a64`'s description tests from 19 s
to 37 s. `backends.md`'s "fold at sysl compile time" is struck: heap data cannot fold, and only the cost
would remain.
**Alternatives:** *A module `val`*: 18 s more of every cold build, for nothing. *Call `describe` on every
`mword`*: an allocation per question, on the level check's hot path. *A plain module `var`*: shared
between test threads.
**Why:** the build stays as fast as before the description, and each fact is one array index after the
first use.
**Revisit when:** sysl lays a heap table down as data, or stops evaluating an initializer it will not use
(reported to the Sysl session).

## D901. A form's index and an instance's operands are read by reflection
*2026-12-16 · `backends.md` § Instructions · follows D850*

**Decision:** `form_index(op)` is `forms[F]()`'s position of `op`'s form, the inverse of `form_at`;
`operand_value(op, "mode.off")` reads an operand field by path as an integer, a register list, an arena
index with its arena's name (`Slot`, `Func`, `Global`), or a name. Both are reflection over the op type,
so no target writes an accessor.
**Why:** the description names operands by path (D851); the printer and the aliases read them the same
way.

## D902. The MIR printer writes each instruction from its form's template
*2026-12-16 · `backends.md` § What is derived · migration step 3*

**Decision:** `print.sysl`'s per-op match is gone: an instruction is its results, ` = `, and its chosen
template rendered with its values, targets and operand fields. Before the match was deleted the two
printers were asserted equal for the same 2985 instances. An instance with fewer values than its form
reads, or more where it has no list, is one the verifier refuses, and is written with its values listed
after the mnemonic, so a broken instruction still prints.
**Why:** the template is the one statement of each form's text.

## D903. The checks step 3 turns on
*2026-12-16 · `backends.md` § Checks on the description itself · refines D858*

**Decision:** with the syntax, constraints and operand kinds filled, `verify_target` now also refuses: a
template not starting with a mnemonic, an optional part with no hole, a format on a non-immediate or one
no printer has, a pair whose value is not placed in its register, a printed attribute; an alias with no
condition, one testing what is not an operand or not a number, and an alias template's own defects; a
non-value kind written; a predicate with no name; a list not last among values read, or not alone among
values written; an `@operand` field with no operand or an operand with no field; a bad placing; an effect
with no state or stated twice; a binding with no pattern, and a bound kind with no encoding. The rest of
D858's list waits as it says.

## D904. A64's register file in its description
*2026-12-16 · `backends.md` § Register file · follows D857*

**Decision:** A64's description holds two banks, the general registers and the floating-point ones,
with `target.sysl`'s allocatable, reserved and callee-saved sets, and four classes: `gpr32` and `gpr64`
over `x0`–`x30`, `fpr32` and `fpr64` over `v0`–`v31`. The floating-point registers keep EMIT's numbering
from 64, so step 6 must map a class's register number to its field (`v3` is 67 here and 3 in the
encoding); D857's "the number is what the field holds" becomes a per-class offset then.
**Why:** `verify_target(a64_description())` checks every operand class and every fixed register against
it now.

## D910. A region's result is the value every reached exit gives it
*2026-12-16 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-16, D910)*

**Question:** an `if`, `block` or `loop` result was a leaf of the graph, so `block 'f {break 'f 10}`
followed by `+ 32` stayed unfolded — the gap D874 named for inlined bodies with several `ret`s. Where
does a result that is known on every exit become that value?
**Decision:** in the session's build. Each `yield` and `break` a path reaches records, for each result
of the operation it leaves, the graph value it passes (its operand as the build reads it, so a
condition known where the exit stands passes its constant, D697). Where every reached exit passed one
graph value, and the nodes written after the operation may use it (it dominates them and is not inside
a region they are outside of), the result *is* that value: a use of it folds through, a branch on it is
settled by the next round, and its facts are the value's. The walk is in reverse postorder and every
edge to an operation's continuation is a forward edge, so each exit is built before any use of the
result. "One value" is the same graph value: two computations of one expression are one node by
hash-consing, so exits computing `a + b` separately agree.
**Composes with dead arms:** an exit a settled branch leaves unreached is not on the next round's
flow graph, so it records nothing; a `block` that two `ret`s became, one of them behind a branch the
first round settles, has one value in the second.
**Alternatives:** *LLVM's way* — phi simplification (`SimplifyInstruction` on a phi with one incoming
value) inside InstCombine and SimplifyCFG's folding, iterated by the pass pipeline until they stop
finding work; the result only folds on the next pass over the function. *A skeleton pass* before the
session that rewrites such results — it could not see agreement the graph's rewrites produce (two
different expressions that rules make equal), nor a condition known by a fact. *Union the result's
leaf with the value* — unions are directed refinements, and a leaf whose every use could take the
value gains nothing from being kept as an alternative.
**Why:** the build is the one place that already knows every exit's value as a graph value; doing it
there costs a word per result and needs no iteration.

## D911. A poison exit takes the other exits' value
*2026-12-16 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-16, D911)*

**Decision:** an exit passing a poison constant does not take part: the result is what the other
exits agree on, and poison where every exit passed poison. Poison beside two different values decides
nothing.
**Alternatives:** *count poison as a value of its own* — sound, and throws away the refinement every
poison allows. **Matches LLVM** (`PHINode::hasConstantValue` skips `undef` and poison), and matching is
right: poison may be refined to any value, so choosing the other exits' is a refinement.

## D912. A `block` a path runs straight through is written in line
*2026-12-16 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-16, D912)*

**Question:** after D910 an inlined body whose settled branch leaves one exit still printed as
`block 'twice { break 'twice 10 }` around nothing. When does a `block` stop being one?
**Decision:** a reached `block` whose region a path enters at exactly one block of its own, and
leaves by at most one exit — its `yield` or a `break` to it — reached through regions that are
themselves written in line and of one block each (a settled `if`'s live arm, D750; another such
`block`), is written in line: its one block is written where the `block` stands, its exit writes
nothing, and what follows goes on in the same block. Like a settled `if`'s live arm, its region is
part of the region around it for placement and pinned redundancy (D752), so a twin inside stands for
one after it. A region that is in line may hold another; the set is found to a fixed point before the
build. cmit wraps every loop body in a `block 'body` (for `continue`); most are one block and are now
written in line, which lets the loop phase see the body's recurrences as the loop's own.
**Alternatives:** *every `block` with one exit*, its blocks becoming blocks of the region around and
its exit a branch to a new block after it (what D750 does for a live arm of several blocks) — the
structured form is lost for nothing a later pass can use (D874's reason). *A `simplify-cfg` skeleton
pass* — it would run before the session, so it could not see the exits a session's rounds leave
unreached; the shape this decision removes is the shape those rounds make.
**Why:** a `block` with one block and one way out is only a label; removing it loses no structure and
puts its operations in the region of what follows.

## D913. A result its exits give is not written
*2026-12-16 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-16, D913)*

**Decision:** once the graph is built, each result D910 gives a value (whether or not anything used
it) is dropped from the unsettled operation as written: the operation has one result fewer, each exit
passes nothing for it, and the uses those exits listed are withdrawn so nothing is placed for them. A
loop whose every exit passed one outer value loses that result too. A result that is unused but differs
between exits is kept.
**Alternatives:** *keep the result and let it go unused* (LLVM leaves a dead phi to a later DCE) — the
exits would still read their operands, keeping values alive and placed in the arms for nothing.
**Open:** dropping results nothing reads whatever the exits pass — dead-result elimination for every
structured operation — is a separate change, with its own test churn. The live arm of a settled `if`
written as several blocks (D753) still gives the block after it a parameter for such a result, which
nothing reads.
**Why:** a result that is a value is not a join, and writing it as one costs a move per exit.

## D914. An `if` or `block` that does nothing is not written
*2026-12-16 · `optimizer.md` § What the e-graph does not do · Decided (Claude, 2026-12-16, D914)*

**Decision:** a reached, unsettled `if` or `block` none of whose results is written (D913), each of
whose regions is one reached block holding nothing written (pure operations, operations a session
drops, and operations of this kind, a `block` written in line among them) but an exit that goes on
inside or after it, is not written, and neither is anything inside it; the uses of its condition and
of the conditions of the `if`s inside it are withdrawn, so none is computed for it. A `loop` is never
dropped: whether it ends is something it does. A region of several blocks is kept.
**Alternatives:** *SimplifyCFG's empty-diamond folding* (LLVM) — a separate pass after the value
is known, which must find the empty blocks again; here the session that dropped the results knows.
*Turn a two-armed `if` of pure values into `select`* — `simplify-cfg`'s row; a different question
(cost), left to it.
**Why:** an `if` whose arms both yield the value it already has is the common shape after D910, and
writing it would leave a branch on nothing in the native code.

## D930. A form's semantics is a straight-line program of IR operations over bit-vectors
*2026-12-16 · `backends.md` § The semantic vocabulary · refines D152*

**Question:** what shape does a form's `sem` take, so that one statement of an instruction serves the
interpreter now and the selection check (step 5), the simulator and an SMT encoding later?
**Decision:** a `Sem` is a list of **steps** in SSA order (`backend/sem.sysl`). Each value step names
its operation, the earlier steps it reads and its width in bits, 1 to 128; an effect step has width 0.
The operations are the IR's own (`Arith`, `DivKind`, `Bitwise`, `ShiftKind`, `Count`, `Cc`, `FBin`,
`FPred` are reused, not copied), plus `const`, `r` (an operand), `state`, `unspec`, `select`,
`zext`/`sext`/`trunc`, `extract`/`concat`, `load`/`store` (atomic or not), `frame` and `sym` addresses,
one `float` step for every floating-point operation, `raised`, and the effects `set`, `set_state`,
`require`, `branch`, `branch_if`, `trap` and `model`. A builder (`s.add(a, b)`) returns a handle with the
step's index and width, so a description reads as expressions and the width rules are applied as it is
written. A step is printed one a line: `%4:32 = add %0, %1`.
**Alternatives:** expression trees (LLVM's DAG patterns, GCC's RTL): a shared subterm is repeated or
needs a `let`, and evaluating one recurses. An effect list over a typed expression language, as this
page first sketched (`flag`, `let x = e`): two grammars where one suffices. Sail or ASL: see D939.
SMT-LIB terms: right for the solver, wrong for the interpreter, and derivable from steps.
**Why:** a step list is evaluated by one loop with no recursion and no allocation (`eval_sem`), its
sharing is explicit, every width is on the step so the checks never infer one, and the same list is
what an SMT encoder walks term by term (D153). Reusing the IR's enums makes "the instruction does what
the IR operation does" literally the same name.

## D931. The machine model keeps what the convention and the frame own: fourteen forms say why
*2026-12-16 · `backends.md` § Semantics · refines D152*

**Question:** which forms have no semantics of their own, and how is that stated?
**Decision:** a form whose meaning is the shared machine model's is described by one step,
`model(reason)`: A64's `arg`, `ret`, `call`, `sub.sp`, `add.sp`, the register saves and restores, `set
fp`, the stack probe, `sp` from `fp`, `alloca`, the `sp` save and restore, and `tlv`. The interpreter runs
those through the match over `MOp` that remains for them (`body` in `run.sysl`); every other form runs by
its semantics. `model` must be the only step and must give a reason. Everything else has semantics,
including the system registers (`mrs`/`msr` read and write the `fpcr`/`fpsr` state) and `dmb` (an empty
semantics: one thread has nothing to order), which the page had expected to be `opaque`.
**Alternatives:** semantics for calls and the frame in the vocabulary (`call`, `ret`, `sp`): they read
the convention, the frame layout and the probe floor, which are the model's, so the vocabulary would
grow a second machine model. An `opaque` form left to nothing: then the interpreter could not run it.
**Why:** what a call or a frame instruction does is defined by the convention and the frame pass, which
the model already applies (D124, D128); naming it the model's, with the reason, keeps the check honest
about what it covers.

## D932. Machine state is named, with a width; a class says its value's width
*2026-12-16 · `backends.md` § The semantic vocabulary · spec change*

**Question:** the page had `flag(name)`, one bit each. What about A64's `nzcv`, `FPCR` and `FPSR`?
**Decision:** a target declares its **states** in its description (`TargetDesc.states`, a name and a
width): A64 has `nzcv` (4 bits), `fpcr` and `fpsr` (64). `state(name, w)` reads one and
`set_state(name, v)` writes it, whole. A register class states its value's width (`ClassDesc.bits`:
A64's `gpr32` and `fpr32` 32, `gpr64` and `fpr64` 64), which `r` and `set` must use. A single flag is a
1-bit state, so `flag(name)` is gone from the vocabulary.
**Alternatives:** 1-bit flags only, with `nzcv` as four of them: A64's `fccmp` and `ccmp` move an
immediate's four bits into the flags at once, and `FPCR` is a field-structured register; four steps
where one says it. Per-bit names over a register (`fpcr.rmode`): `extract` already reads a field.
**Why:** the effects (D903) already name state by string; the semantics names the same strings, so the
check that the two agree is a comparison of names (D937).

## D933. Semantics is written once per form and bound to each instruction
*2026-12-16 · `backends.md` § Semantics*

**Question:** a form's semantics names its operands; an instruction has values, numbers and indices.
Who connects them, and when?
**Decision:** `bind_sem(sem, desc, op, states)` rewrites a description's steps for one instance: a read
of a value operand becomes `arg k`, its place among the values the form reads; a read of an immediate,
predicate or attribute becomes a constant of the read's width; a `set` becomes `put k`, its place among
the values written; a label becomes `go k`, its successor; a state its index; a symbol `global #n` or
`func #n`; a slot `slot #n`. The interpreter binds each instruction the first time it runs and keeps the
result, by function and instruction.
**Alternatives:** semantics as a function of the instance (`semantics(op)` evaluated each step): the
names would be resolved again on every step, and the description's text form would not exist for the
checks. A closure per form: opaque to the checks and to an SMT encoder.
**Why:** the description stays data, checked once (D937); an instance costs one rewrite.

## D934. The machine a semantics acts on is the target's `SemHost`
*2026-12-16 · `backends.md` § Semantics · refines D128*

**Question:** what does `eval_sem` need from the machine, and what stays target code?
**Decision:** a trait of ten methods: an instance's values and results, a state by index, a load and a
store (each answering why it faults, in the target's own words), a frame object's and a symbol's
address, one floating-point operation, and what a failed `require` of a kind means. A64's `SemCtx` in
`run.sysl` implements it over the memory, globals and frame areas the match's machine uses, with `fp.sysl`
for the arithmetic.
**Alternatives:** the evaluator owning memory and the frame: it would repeat D128's model, which the
match still uses for the fourteen model forms (D931).
**Why:** one machine model, shared by both steps; the evaluator is the target-independent half.

## D935. The interpreter's step is derived; the match ran beside it until a per-form test retired it
*2026-12-16 · `backends.md` § Migrating the A64 member, step 4 · follows D128*

**Decision:** every non-model instruction can run by its bound semantics (`sem_step`). Every D128 run
now runs twice — by the match over `MOp` (`by_match`) and by the semantics — and `run_with` requires the
same end, the same `FPCR` and `FPSR` and every byte of memory the same; all 575 a64 tests pass that way.
The match is retired only after a per-form property test has run each of the 967 forms' legal instances
through both on boundary values of every width and float kind, every flag setting and every rounding
mode: the suite's programs reach only some forms at some values, and once the match is gone nothing is
left to compare with. Both steps are kept out of `body`, whose frame each call of the program nests on
the host's stack: the deepest-recursion test runs 6144 levels, and one more spill slot in `body`
overflowed it. The property test (ten slices of the forms, each instance on pairs of 33 boundary values,
16 flag settings and five `FPCR` settings) agreed on every form once it had found one bug in the match
(a floating-point `ldr` with a `W` size field kept 32 bits); the match, its compare harness and the
helpers only it used (about 480 lines) were then deleted, and what stays of the test names the twenty
forms the model runs. The a64 suite took 80.6 s summed (38.6 s wall) with the match alone, 175.5 s (62 s)
with both, and 77.7 s (44 s) with the derived step alone: binding is cached per instruction, so the
evaluator costs about what the match did.
**Alternatives:** retiring the match on the suite's equivalence alone, as step 4 first said: a form no
test program selects would have been retired unchecked.
**Why:** the equivalence on the existing suite is the migration's gate (step 4); the property test
reaches the forms and edges no program in the suite reaches.

## D936. The evaluator is total; a description selects the architecture's value where the IR's is undefined
*2026-12-16 · `backends.md` § The semantic vocabulary · refines D152*

**Question:** the vocabulary is the IR's operations, but a machine has no poison: what do a division by
zero, a signed `MIN / −1`, a shift by the width or more, and `unspec` evaluate to?
**Decision:** in the vocabulary a division by zero answers 0 and `MIN / −1` the wrapped quotient (its
remainder 0); a shift's amount is taken modulo the width (the IR's `mod` shifts); `unspec` is any value,
and the interpreter picks 0. A description that means a value at those edges says so: A64's `sdiv`
selects 0 for a zero divisor and `MIN` for `MIN / −1` itself, so it reads right whatever the
vocabulary's defaults are.
**Alternatives:** poison in machine semantics: a machine has none, and the selection check needs the
machine side total to compare as refinement. Trapping in the evaluator: then the interpreter would trap
where the hardware does not.
**Why:** every step answers a value, so `eval_sem` has no failure but a memory fault; the checks treat
`unspec` as any value (D153), so picking 0 in the interpreter decides nothing they rely on.

## D937. The checks on semantics, and when a description owes them
*2026-12-16 · `backends.md` § Checks on the description itself · refines D858, D903*

**Decision:** `verify_target` refuses, each with its message: a step reading a step not before it or one
with no value; an effect with a width or a value outside 1 to 128 bits; operands of two widths, or a
result not their width; a condition not 1 bit; a widening that does not widen or a narrowing that does
not narrow; an `extract` past its value; a `concat` not the sum; an address or offset not 64 bits; memory
not in whole bytes; `bswap` not in whole bytes; a `frame` or `sym` naming what is not a frame object or a
symbol; a float step with the wrong number of operands, of two widths, rounding without a mode or naming
one where nothing rounds, a mode not 2 bits, or answering the wrong width; `raised` of a non-float step;
a read of what is not an operand, of a list, label, symbol or frame object, of a value the form only
writes, or at a width its class does not have; a write of what the form does not write, or at the wrong
width; an undeclared state or one at the wrong width; a branch to what is not a label; a bound step in a
description; a value never written or written twice; a label never branched to; state read or written
that the effects do not say, and effects the semantics does not do; a `model` beside other steps or with
no reason. A form's semantics is checked only when the form has no other defect, so one mistake is one
line. Once any form of a target has semantics, a form without any is a defect (`has no semantics`): a
target owes semantics everywhere or nowhere, so a target can be brought up without it.
**Alternatives:** checking semantics beside the other defects: a misnamed operand would be reported
twice. Requiring semantics of every target from the start: the toy and a new target's first steps would
carry filler.
**Why:** the description is checked when the compiler is tested (D154); these are what makes a bound
step safe to evaluate without checks of its own.

## D938. Floating point: the IR's operations, the target's arithmetic, the mode and the flags as state
*2026-12-16 · `backends.md` § The semantic vocabulary · keeps D540–D559*

**Question:** how does semantics state rounding, NaNs and the status flags, without losing what D540–D559
built?
**Decision:** a `float` step names the IR's operation (`fadd` … `fmaxnum`, `fsqrt`, `fma`, `fcvt`,
`itof`, `ftoi.sat`, `fcmp.<pred>` quiet or signalling, D543) and hands its operands to the host, which
computes it with the target's NaN rules (`fp.sysl`, D1, D2). A step that rounds names its mode as an
operand — A64 reads `FPCR` bits 22–23 (`extract(state fpcr, 22, 2)`) — and the checks require it exactly
where the operation rounds. The flags a step raises are read by `raised(step)` and A64 ORs them into
`fpsr` (`set_state`), which the form's effects declare (it reads `FPCR` and reads and sets `FPSR`, D548).
`fcmp` sets `nzcv` from four predicates (`olt`, `oeq`, `uge`, `uno` are N, Z, C, V). `fneg` and `fabs` are
bit operations, as the hardware's are, and raise nothing. The evaluator keeps a step's flags apart from
its value, so a value read later is only its bits.
**Alternatives:** a rounding mode fixed per form (LLVM's constrained intrinsics carry it on the call):
A64's dynamic mode is machine state, as D542 made it. Flags implicit in every float step: the effects
would not say them and the check of D937 could not compare.
**Why:** the D540–D559 interpreter results are what the equivalence held to (D935); the mode and the
flags are explicit data, so the selection check sees the environment as the IR's `fpenv` effect does.

## D939. Why the vocabulary is far smaller than Sail or ASL
*2026-12-16 · `backends.md` § The semantic vocabulary*

**Decision:** about forty step kinds, with no loops, no functions, no types beyond a width, no
exceptions but a fault from memory and `require`, and no decode or encode — the description's encoding
does that. Sail and ASL describe a whole architecture, its privilege levels and its decoder; a code
generator needs what one selected instruction does to its operands, its state and memory.
**Alternatives:** importing ARM's ASL for A64: every target would need such a source, and its loops and
exceptions make it a program to run, not terms to compare with the IR's.
**Why:** a vocabulary that is the IR's own plus a dozen primitives makes the selection check a
comparison of like with like, and keeps a target's description short (A64's 967 forms are 430 lines).

## D940. The interpreter's addresses wrap as the machine's do
*2026-12-16 · `backends.md` § Semantics · fixes D128's model*

**Decision:** a register base plus an offset or a shifted index wraps modulo 2⁶⁴, and the memory check
cannot overflow: `[x, #-1]` with `x` 0 is the address `0xffffffffffffffff`, refused as outside memory.
**Why:** the match added in `u64` and trapped (a debug-build overflow) where the machine wraps, which
the semantics' `add` does not; a step that faults where the other wraps is a disagreement D935 refuses.

## D941. `require` states a condition the machine checks, and the host says what failing it means
*2026-12-16 · `backends.md` § The semantic vocabulary*

**Decision:** `require(c, kind)` holds where `c` is 1; where it is 0 the host answers what that means
for `kind`, or nothing. A64's frame forms through `sp` require it 16-byte aligned (`sp_align`), which
the host checks only in final code, as the match did.
**Alternatives:** a trap: the machine faults, it does not run a `brk`. The check in the host's frame
code: then it would not be in the description.
**Why:** an alignment fault is the architecture's, so it belongs to the form; whether the run models
it is the machine's.

## D950. Recurrences one constant apart share a parameter
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D950)*

**Question:** once cmit's loop bodies were written in line (D912), `bytes.c`'s `fill` kept two
pointers one byte apart (`continue 'while %6, %8` with `%p.1` always `%6 - 1`), and `-O1` code grew.
The choice (D404) took a new parameter for one recurrence and left every other recurrence of the same
step computing itself, or going round beside it. When are two recurrences one induction variable?
**Decision:** two values with recurrences in one loop are one **family** where they have one type,
one step (the same graph value, or two equal constants) and starts that differ by a constant. When a
trial of the choice takes a value as a parameter, every other member of its family the trial reads —
a node, or a parameter the loop already has — is read as the new parameter plus the constant. In the
trial's cost a shared member is free where the constant is 0 or every read of it is an address that
folds the constant (D951), and one node (the add) otherwise; what it was made of is no longer needed,
and a parameter the loop had, shared, stops going round. Made, each is a union by its own rule
(`share`) of the member with `ptr.add`/`add.wrap` of the parameter and the constant, which extraction
is told to pick; the audit finds the constant again from the two recurrences, and the samples step
both parameters and compare. A read past the exit takes the same value — the parameter plus the
constant — so a shared parameter read after its loop needs no exit value of its own.
**Steps that differ** make no family: two pointers stepped by 12 and 16 stay what they were. **An
offset that does not fold** costs its add, so the choice takes a sharing only where the trial as a
whole is cheaper; either member may be the taken one, so of `p + 12i` and `p + 12i + 16380` the one
whose offset to the other folds is taken. **Several members** each get their own constant against
the one parameter (three stores four apart: one parameter, offsets -4 and -8).
**Alternatives:** *LLVM's loop strength reduction* builds a table of uses (`LSRUse`), enumerates
"formulae" for each — base registers, a scaled register, an immediate — by a battery of generators,
prunes the cross product by heuristics (`NarrowSearchSpace*`, a cap on the problem size) and asks
`TargetTransformInfo` to compare register-count tuples; sharing is found as a side effect of formulae
landing on the same registers, and the expander then writes code no cost model saw. *SCEV-keyed
grouping before choosing* (one IV per `{a,+,b}` with equal `b`, always) — it would share where the
offset costs an add in every iteration and nothing is saved.
**Why:** here sharing is a property of the facts the loop phase already has (two recurrences and an
exact constant between them), priced by the same count the choice uses for everything else and by
the target's own address forms; no second expression language, no formula enumeration, and what is
written is exactly what was priced.

## D951. A constant offset is free only where the target's address form takes it
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D951)*

**Decision:** `Costs` names the displacement a load or store folds: any offset from `disp_min` to
`disp_max`, or a non-negative multiple of the size accessed up to `disp_units` of them. AArch64's are
the defaults, -256 to 255 (`ldur`/`stur`) and 4095 units (`ldr`/`str`), and `address_costs()` takes
them. The choice reads them for a shared member's constant and for every address `base + constant`
it prices; one of several sizes takes only the unscaled range. A target with no base-plus-offset
form (`indexed` false) folds nothing.
**Alternatives:** *treat every constant offset as free* (what D404 did) — a pointer stored through at
+257 then looks free, and the choice keeps a second parameter where the address alone would do.
*Ask the back end's selector* — the optimiser would depend on the back end; the ranges are three
numbers of the target's description.
**Why:** sharing (D950) trades a parameter for an offset; the trade is only right where the offset
costs nothing, and only the target's forms say where that is.

## D952. A parameter keeps going round while anything reads it — past the exit, or as a loop's start
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D952)*

**Question:** `sort.c`'s scans `while (v[i] < x) i++;` gained a pointer beside `i` once their bodies
were in line, and `insertion`'s outer loop a pointer beside `i`: the choice priced `i` as gone, then
D406 kept it, because `i` was read after the loop (the region result D910 sees through) or as the
start of the inner loop (`j = i - 1`), and the choice's walk looked at neither. Is that the model's
choice or a bug in it?
**Decision:** a bug, fixed in the walk. Uses outside the loop are walked through what changes in it,
pricing nothing, and a parameter of the loop they reach keeps its step in the price. And a parameter
with a recurrence of any loop the walk reaches needs what it is given inside the loop being priced:
its step for the loop's own, and also its start for one of a loop inside.
**Why:** the price must be of what will be written; D406 writes a parameter anything reads, so the
choice must count every reader D406 counts.

## D953. A test may move to a parameter the loop already has
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D953)*

**Decision:** a trial may move an exit's test to a parameter of the loop with a recurrence — not only
to one the trial adds — where the exit's trip count gives it a value (D403's conditions); the test
then reads that parameter, which keeps going round — or, where the parameter is shared (D950, D955),
reads it as the taken value plus a constant, which the trial's cost counts. These are tried first,
so of two readings that cost the same, the one that adds nothing is taken.
**Why:** `fill`'s pointer is a parameter already; with the count's test moved to it the count is gone
and nothing is added. Only a new parameter could take a test before, so the choice had to add a
second pointer to drop the count.

## D954. Two starts are compared as sums
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D954)*

**Decision:** the constant between two members is found by writing each start as a sorted list of
values plus a constant, through `ptr.add`, `add` and `sub` of a constant, and comparing the lists. The
start of the taken value is split only through operations that are never poison (`add.wrap`, a plain
`ptr.add`), so the parameter plus the constant is the shared value wherever that value is not poison;
the shared one's start may be split through any mode, since only where it is a value does it have to
agree. An extension, a product or anything else is one value of the list.
**Limit:** `ext.s (j + 1)` and `ext.s j` are two values, so `&v[j + 1]` beside `&v[j]` in
`insertion`'s inner loop is not shared. Splitting an extension needs the no-wrap argument on every
arrival, not just at the start (an `add.poison.s` that does not wrap at the start may wrap later), and
is left for a fact that says so.
**Alternatives:** *a canonical linear form with coefficients* (SCEV's `SCEVAddExpr` with scaled
operands) — more matches, and the same soundness question for every narrow operand; the sum covers
`p + 1` against `p`, offsets added to one product, and constant starts.
**Why:** the cases the corpus shows are sums; a comparison that is exact and cheap is worth more than
a general one whose every rule needs its own proof.

## D955. Sharing is whole: a taken value takes its whole family
*2026-12-16 · `optimizer.md` § (c) Loops · Decided (Claude, 2026-12-16, D955)*

**Decision:** a trial that takes a value shares every member of its family it does not take; it does
not try each member shared and not shared. A value already shared is not a candidate. A parameter a
test was moved to may be shared like any member: the test then reads it as the taken value plus a
constant, and the trial's cost counts that add — no rule refuses the trial, the price does.
**Alternatives:** *per-member choice* — a member whose offset does not fold might be cheaper left
computing itself; that is a second search dimension of 2^members trials, for a case (a non-folding
offset beside a free scaled index) where the greedy search already declines the whole sharing when
it is dearer.
**Why:** keeps the search linear in the candidates; the trial's price is still exact for what is made.

## D956. `--emit-ir` optimises at the target's costs
*2026-12-16 · `cmit.md` · Decided (Claude, 2026-12-16, D956)*

**Question:** `cmit --emit-ir -O1` ran the optimiser with unit costs, while `-S`, `-c` and a link run
it with AArch64's `address_costs()` (D872). The IR it showed was not the IR compiled: a scan whose
counter is its result showed a pointer the compiled code does not have.
**Decision:** `--emit-ir` optimises with the target's costs, and with the checks `--no-verify` turns
off, as the back end does.
**Why:** `--emit-ir` exists to show what the optimiser did to the program being compiled.

## D970. A promise enters the IR only with its undefined-behaviour item and its interpreter check
*2026-12-16 · `foundation.md` § 3 (C2, C3, C23); `ir.md` § Memory, § Functions, globals and attributes · Decided (Claude, 2026-12-16, D970)*

**Question:** `ir.md` specifies parameter promises (`noalias`, `nonnull`, `align`, `deref`,
`readonly`, `nocapture`), alias classes (`!class`) and function attributes (`noreturn`, `allocates`)
that the IR as built does not have. `!class` has no item in the undefined-behaviour list at all.
Should the spec keep describing them as part of the IR?
**Decision:** no. A promise, meaning anything whose breach is undefined behaviour and which an
optimiser may assume, is part of the IR only when three things exist together: its exact statement
as an item of the UB list, its check in the reference interpreter, and the parser, printer and
verifier support. Until then `ir.md` lists it under a heading of reserved promises, with its intended
spelling and the decision that will bring it in. This applies now to the six parameter promises, to
`!class` and to `noreturn` and `allocates`. `cold` and `denormals` are not promises, so they are
reserved only because they are unbuilt. The edit to `ir.md` and `interpreter.md` is a follow-up
(`foundation.md`, item 5).
**Alternatives:** *Keep the spec ahead of the code*, as a plan. Then a front end written from the
spec is refused. Worse, `!class`, read under the closed UB list (D14), promises nothing, so alias
rule 4 (D265) built from the page as written would be unsound. *Build the syntax now and the
semantics later*: that is the half-made promise D465 refused, the shape of LLVM's `noalias` history.
**Why:** EMIT's claim over LLVM is that every assumption an optimiser makes is stated and checked.
A promise with no UB item and no check is exactly the kind of assumption LLVM has, and the spec
should not hold one, even as a plan.

## D971. Every rewrite that is not a rule of the table leaves a judgment that is re-checked and sampled
*2026-12-16 · `foundation.md` § 3 (C5, C6); `optimizer.md` § Correctness · Decided (Claude, 2026-12-16, D971) · built by D1150–D1157*

**Question:** rules are proved (D261), and memory judgments are recorded and sampled (D466). But the
loop phase's unions (`RULE_REC`, `RULE_EXIT`), the unions with the one number the facts allow
(`RULE_KNOWN`), the scoped-fact rewrites at uses (D694, D697) and the settled branches (D750) are
checked only by re-derivation with their own code, or not at all. Class consistency skips
`RULE_EXIT`. How are these held?
**Decision:** each records a judgment when it is made: the values, the fact or truth it relied on,
and the place where it holds. The audit in every checked compile re-checks each judgment against
the facts as recorded. Class consistency evaluates each judgment on its samples: a use-site constant
against its condition's value where the dominating truth holds, and an exit union on the arrivals
the sample's trip count reaches. A rewrite with no judgment is a defect, as an unproved rule is.
**Alternatives:** *Rely on the end-to-end differential runs.* They catch only what the corpus
reaches, and they report a wrong program, not the rewrite that made it. *Prove the loop phase
formally*, by induction queries to z3. That is right eventually, but it is a larger item, and it
needs the judgments to exist first.
**Why:** loop strength reduction and range-based check removal are where LLVM's miscompiles cluster
(LSR, IndVars, CVP). EMIT's equivalents are its least-checked code. One standard, "every rewrite is
either a proved rule or a checked judgment", has no exceptions to argue about.

## D972. Fact transfer functions get a solver tier, so facts and rules are held to one standard
*2026-12-16 · `foundation.md` § 3 (C4); `optimizer.md` § Facts · refines D695 · Decided (Claude, 2026-12-16, D972)*

**Question:** a rule fires only at widths it is proved for (D343). The fact transfer functions
(known bits, ranges, soundness) are held to the interpreter exhaustively at `i1`–`i4` (D695) and then
used at every width up to 64. Is that asymmetry acceptable?
**Decision:** no. Each transfer function gets a solver query: for all operands that satisfy their
facts, the result of the operation satisfies the fact the function computes. The query is written
from the same semantics as `smt.sysl`'s and checked at 8, 16, 32 and 64 bits, with a mutation pass
that weakens each function and requires a refusal. Until those queries exist, D695 stands as it is:
this decision changes no gating now, and names the standard the facts must reach.
**Alternatives:** *Gate facts by proved width as rules are gated*, today. That turns off every fact
above `i4`, which is most of what `-O1` does. *Keep the exhaustive tier alone*: width-generic code
can be right at four bits and wrong at 64 (a shift amount, a sign bit, a carry out of bit 63).
LLVM's `computeKnownBits` and `ConstantRange` have had exactly such bugs.
**Why:** a fact read by a proved rule is an assumption of that proof. A proof that rests on an
unproved assumption is only as good as the assumption.
*Carried out by D1100–D1105 (2026-12-17): the queries exist, and facts are now gated by proved width
(D1101), so the "until then" above no longer holds.*

## D973. The stage pipeline is shared code; a target's legal table lives in its own member
*2026-12-16 · `foundation.md` § 3 (C8, C14); `design.md` § Targets · applies D129 · Decided (Claude, 2026-12-16, D973)*

**Question:** `a64/pipeline.sysl` holds the stage sequence (input, optimise, legalise, flatten,
select, allocate, final), each stage's checkers and the optimiser call. `legal/table.sysl` holds
`aarch64_table()`. D129 says the pass manager is written once, generic over `T: Target`, and that a
shared member names no target. Where should they live?
**Decision:** the stage sequence, the `Stage` enum and the wiring of each stage's checkers move to
`backend/`, generic over `T: Target`. The target supplies its legal table, its selector, its
verifiers and its `Costs` through the trait. `aarch64_table()` moves to `a64/`. The tamper hook
(D196) and the messages are unchanged.
**Alternatives:** *Leave the pipeline per target*: a second target copies about 180 lines, and the
two copies drift. That drift is the order-of-checkers problem D195 exists to prevent.
**Why:** this is D129 as written. The pipeline was built inside the first target before a second
existed, and the move costs least now.

## D974. "No high-level IR above the IR" applies inside EMIT; a front end may keep its own
*2026-12-17 · `design.md` § Design in brief, § What EMIT takes from MLIR; `foundation.md` O2 · Decided (Claude, 2026-12-17, D974)*

**Question:** the design says there is no high-level IR above the IR, and it leaves out MLIR's
`linalg`, `tensor` and `affine`. A Fortran-class front end (nex, or a Fortran compiler) needs
whole-array operations, fusion, temporary elimination and named kernels such as `matmul`. Does the
rule forbid that layer?
**Decision:** no. The rule is about EMIT: EMIT holds one IR with a closed operation set, and it has no
dialect above it. A front end may keep its own high-level IR, as Flang keeps HLFIR and FIR, Rust MIR
and Swift SIL, and lowers it to EMIT's loops. Array fusion, temporary elimination and the choice of a
library kernel are the front end's, because they depend on its language's rules. Such a layer should
define its meaning by its lowering into EMIT IR, so that its rewrites can be checked by lowering both
sides and comparing them in the interpreter. What EMIT owes such a front end is below the array
level: aliasing facts (O2), dependence analysis over its structured loops, vectorisation, and
parallel runtime support. O2's model must express Fortran's rule as well as C's `restrict`: a dummy
argument that is modified may not be reached through any other name during the call.
**Alternatives:** *Array operations in EMIT's IR*, as `linalg` in MLIR: they would need their own
interpreter semantics, poison rules and proofs, for a gain only array languages use, and each such
language's rules about copies and aliasing differ. *Leave the rule's wording as it was*: it reads as
forbidding a front end's own IR, which no back end can or should forbid.
**Why:** this is how every serious front end on LLVM already works (Flang's optimisation happens in
HLFIR), and it keeps EMIT's closed, interpretable, provable core. EMIT's structured loops make the
dependence analysis that `affine` provides an analysis rather than a dialect.

## D990. Both descriptions first; the 48K runs first, Bitty8 after the allocator items
*2026-12-16 · `retro-targets.md` § 9 · revisits D8*

**Question:** the user made Bitty8 and the 48K the next targets. In what order are they built?
**Decision:** both descriptions climb rungs 1–3 first, in parallel, since those rungs need neither an
allocator change nor running. Then the 48K runs (rungs 4–7), then Bitty8 after the allocator items
(D992–D996) that only it needs.
**Alternatives:** *Bitty8 alone first* (D8): its rung 4 waits on five shared changes, so the format
would be tested against one unusual machine for a long time with nothing running. *The 48K alone
first*: the format would be checked against a second A64-like machine only, and an A64-shaped
assumption could survive until Bitty8.
**Why:** two descriptions at once is the real test that the format fits more than A64. The 48K's
allocator and frame need almost nothing new, so it runs C soonest, and it has no C compiler of its
own, so EMIT is useful to it at once.

## D991. Machine state has one-bit units; effects and dependences are per unit
*2026-12-16 · `retro-targets.md` § 2.1 · refines D895, D932*

**Question:** a state is read and written whole (D932), and an effect names a whole state (D895).
Bitty8's loads write N and Z but keep C, so a carry chain crosses them. Its `ADC`/`SBC` read Z (sticky
Z). The 48K's loads set N and Z. How is that stated?
**Decision:** a state is declared with named one-bit units (`f`: `c z v n i h`; `nzcv`: `n z c v`).
Effects and semantics name a state or some of its units, and every dependence is computed per unit. A
whole-state effect means every unit, so A64's descriptions do not change.
**Alternatives:** *Each flag its own state*: D932 rejected this for A64's four-bit moves and
`PUSH F`-style whole reads. *Whole state only*: it cannot say that a load keeps C, so every Bitty8 carry
chain is refused.
**Why:** this is D162's register units applied to flags. It is exact, cheap, and the same idea in both
places.

## D992. Flag state crosses instructions as SSA values of one-register state classes
*2026-12-16 · `retro-targets.md` § 2.1 · supersedes the flags rule of D118 and `mir.md` § SSA in MIR; changes `optimizer.md` § Selection is extraction*

**Question:** a flags reader must follow its setter in the block with no flags write between (D118).
That forbids Bitty8's `ADD D / ST / LD / ADC D` chain and its sticky-Z compares. Should flags stay
outside allocation?
**Decision:** no. Each instruction defines and uses its state units as implicit operands derived from
its effects. A unit's value is a virtual register of a state class with exactly one register, and the
allocator treats it like any class of size one. A clobber is a def of a dead value. A value that must
survive a writer of its unit is rematerialised from its setter's recipe (D276) or saved through the
roles `save_state`/`restore_state` where the description fills them (Bitty8's `PUSH F`/`POP F`). It is
never spilled otherwise. The verifier checks liveness in place of adjacency. Fusing a setter with its
reader becomes extraction's choice, not a rule. `mir.md` and `optimizer.md` change when the item that
builds this lands.
**Alternatives:** *Adjacency* (D118, GCC's `cc0`, SelectionDAG's glue): it cannot express a carry
across a load. GCC removed `cc0` in GCC 12 for that reason. *Flags as a physical register, repaired
afterwards* (LLVM's `X86FlagsCopyLowering`): a correctness pass after the fact. *Fuse every setter
with its reader in lowering* (Cranelift since it dropped flag types): right for A64 and x86, impossible
for multi-word chains on an 8-bit machine.
**Why:** a class of one register is the general case of which adjacency is a special case, and the
allocator, the checker and rematerialisation already exist for it.

## D993. Register units and sub-registers arrive with Bitty8
*2026-12-16 · `retro-targets.md` § 2.4 · applies D162, D857*

**Question:** D857 deferred units until a class pair aliases in a way register numbers do not show.
Bitty8's D is A:B. Is that the trigger, and what of Bitty8's `long` in X:D or the 48K's `long long` in
r1:r2?
**Decision:** yes, it is the trigger. Bitty8's units are A, B, X and Y. D is {A, B}, with `hi` (A) and
`lo` (B) sub-registers. The classes are `r8` {A, B}, `acc16` {D}, `ptr` {X, Y} and `r16` {D, X, Y}.
Allocation counts pressure in units, as `mir.md` specifies. Convention pairs are not classes: a wide
integer is limbs (D97), and the convention places a list of values in a list of registers
(`Placed`, D894).
**Alternatives:** *Pair super-registers and pseudo instructions* (LLVM AVR's `DREGS` and
`AVRExpandPseudoInsts`): it hides meaning from the checks. *Treat D as a separate register*: wrong,
since writing A changes D.
**Why:** D162 already chose units. Bitty8 is where they are first needed, and A64 keeps one unit per
register.

## D994. An operand may accept a set of locations; the fold table is derived
*2026-12-16 · `retro-targets.md` § 2.3*

**Question:** Bitty8 has three 16-bit registers and one 16-bit accumulator, but nearly every ALU form
takes `[SP+o]`. How does the allocator use the frame as the register file it is?
**Decision:** a use operand may accept a set of locations (a register of a class, a frame slot, an
immediate), stated as a family of forms with one semantics that differ in that operand's location.
Selection emits the family. The spiller counts no reload at a use that accepts a slot. After
allocation the concrete form follows the value's location. The fold table is derived: forms equal up
to an operand's location.
**Alternatives:** *Folding after allocation by hand-written tables* (LLVM's `X86InstrFoldTables`): the
allocator prices every spill as unfoldable. *Zero page as imaginary registers* (LLVM-MOS): good code
through a 6502-specific trick. *Keep everything in registers and copy* (b8cc pushes temporaries): two
copies per operation on Bitty8.
**Why:** the location choice belongs to the allocator, priced by the forms that can read each
location, and the forms already say which can.
**Built (2026-12-17, D1450–D1459):** families in `backend/family.sysl`; selection emits the family's
register form, not the family (corrected by D1456), and Bitty8's families are its 8-bit ones.

## D995. Allocation is one cost problem with two solvers; an exact one for small files
*2026-12-16 · `retro-targets.md` § 4 · refines D31*

**Question:** does the decoupled SSA allocator suit a file of four registers with an accumulator, and
is it the only allocator (D31)?
**Decision:** allocation is stated once as a cost problem: a location for every value at every point,
minimising frequency-weighted copies, spills, reloads and rematerialisations under the description's
constraints. The decoupled SSA allocator stays the default solver. An exact solver, dynamic
programming over a tree decomposition of the CFG (Krause, CC 2013; SDCC's allocator for Z80 and STM8),
is built for files of at most eight allocatable units, first as a yardstick against the heuristic on
Bitty8 and on small A64 functions. It is adopted where it wins within the compile-time contract. Both
write one allocation table and pass one checker.
**Alternatives:** *PBQP* (Scholz and Eckstein): handles irregular files, but is heuristic once its
reductions stop. *Graph colouring with pair extensions* (AVR, SDCC's older allocator): beaten by both.
*The heuristic alone*: no measure of how far it is from optimal on the machine where it matters most.
**Why:** with four registers the exact problem is small, structured programs have small treewidth
(Thorup), and a yardstick is how D259 already treats extraction.

## D996. The frame without a link register, a frame pointer or a reserved scratch; saves as roles
*2026-12-16 · `retro-targets.md` § 4 · refines D164–D166*

**Question:** the frame pass needs a link register, a frame pointer and a scratch register the
allocator never hands out. Bitty8 has no link register and only four registers. Its frame reach is
255 bytes, unsigned. The 48K saves registers with `MOVEM` and builds frames with `LINK`.
**Decision:** `link_register` and `frame_pointer` are optional. There is no reserved scratch: before
allocation the frame pass bounds the frame (every slot, plus one per value that could spill), and if
the bound exceeds the shortest reach the description gives, far slot accesses become address
computations on virtual registers that the allocator sees. Slots are ordered by frequency-weighted use
and the bytes a short form saves, within reach tiers derived from the immediate ranges. Saves and
restores are roles, `save_set`, `restore_set` and optionally `restore_set_and_return`, each with its
largest list: `MOVEM` (with `pc`) and `LINK`/`UNLK` on the 48K, `PUSH Y`/`POP Y` on Bitty8, `stp`/`ldp`
on A64. An interrupt handler is a convention, not code. A64 keeps its scratch `x16`.
**Alternatives:** *A reserved scratch everywhere*: a quarter of Bitty8's file. *Generate twice*
(b8cc): measures the frame by compiling the function twice. *Keep the `frame` hook per target*: the
generic frame would cover only A64.
**Why:** every fact used here is already in the description, so the generic frame covers all three
machines.
**Built (2026-12-17, R7, D1350–D1363):** the roles' shapes are D1350–D1352, the tiers D1354, the order
D1355, the bound D1359, and the three machines' frames D1357, D1358 and D1360. One change from the text
above: the bound counts 2b − 1 bytes per value (its slot at worst alignment), not one.

## D997. The legal table has an availability row per operation family
*2026-12-16 · `retro-targets.md` § 2.6 · refines D100; D101 becomes A64's row · built by D1200–D1216*

**Question:** `LegalTable` lists register widths, assumes every operation exists at each, names
routines only for division, and follows D101's "`i8` only at memory". Bitty8 has no multiply, shifts
one bit at a time, has no 16-bit logic, and holds `i8` values in registers.
**Decision:** for each family (`mul`, `div`/`rem`, a shift by a variable, a shift by a constant,
`clz`/`ctz`/`popcnt`, each float operation) the table states the widths an instruction covers, then a
routine with its name and its convention (a named CC), then an expansion. Register widths may include
8, and `i8` and `i16` are legal values where a register holds them. A64's table becomes the row D101
describes. A width that needs two byte forms (Bitty8's 16-bit `and`) is legal; selection composes it.
**Alternatives:** *Per-target `legalize_custom` for each missing operation* (LLVM's custom lowering in
MSP430 and AVR): the same choices re-implemented per target.
**Why:** which operations a machine lacks, and which routine replaces each, is data that every
small target states the same way.

## D998. The runtime per target: Bitty8's own, the 48K's from EMIT's portable C builtins
*2026-12-16 · `retro-targets.md` § 3 · adds a CC action to D157*

**Question:** where do multiply, divide and soft float come from on each machine?
**Decision:** Bitty8 links `libb8rt` as built. Its helper conventions are named CCs: `b8rt16` (left in
D, right in X, result in D, clobbers A, B, X, F), the C convention, and a result written over the left
operand's stack slot, which is a new CC action, `in_place(k)`. The 48K gets EMIT's portable builtins:
C with compiler-rt's names and the C convention, compiled by cmit, soft float first, checked against
the IR interpreter's exact IEEE arithmetic (D366). The C library is yalibc on both. The 48K needs a
yalibc port, which belongs to another repository.
**Alternatives:** *`classify_override` for the in-place helpers*: D157 says a use means a primitive is
missing, and every stack-runtime target (6502, Z80) needs this one. *Vendor Berkeley SoftFloat*: a
third-party dependency where an in-house oracle already exists. *Rewrite Bitty8's helpers*: they are
tuned and tested (`rtcheck/`).
**Why:** a runtime that exists and is checked is reused through conventions stated as data. One that
does not exist is written once, portably, for every target that lacks it.
**Note (2026-12-17):** the portable builtins exist as the `builtins` member and are checked against the
interpreter; their shape and checker are D1411. The softening that calls them is D1400–D1405.

## D999. Derived selection on these machines: multi-output inversion and a catalogue search
*2026-12-16 · `retro-targets.md` § 5 · refines D262*

**Question:** what do D262's levels give Bitty8 and the 48K, and what must their authors still write?
**Decision:** level 0 extends to forms with several writes (registers and state units), each a pure
expression. A form covers a tuple of e-classes, and an unread result is free. Level 1 is a bounded
search against a finite catalogue (each legal key, each comparison predicate at each legal width, and
a branch on each). The search enumerates compositions of two or three forms by data dependence (setter
and reader, load and use, the byte forms of a pair's sub-registers, a chain through a state unit) and
keeps those equal to an entry, judged exhaustively at 8 bits and at the boundary tier above. It then
proves the survivors with the solver tier, and checks the table in. Level 2 is unchanged. Authors
still write `materialize` where the default is poor, the roles, the conventions, idiom rules for
anything longer than three forms, and `asm_only` marks.
**Alternatives:** *Substitute and simplify with the mid-end's rules* (D262's wording): `N ≠ V` of a
difference does not simplify to `slt` without rules written for it, so derivation would depend on a
growing set of ad hoc rules. *Hand-written fused rules per target*: what the design exists to avoid.
**Why:** the catalogue is finite, evaluation needs no simplifier, and the proof tiers already exist.
This finds Bitty8's reversed unsigned compare, its byte-pair logic and its sticky-Z equality, and the
48K's compare-free test after a load and `DBNZ`.

## D1000. A form may have several guarded encodings; the shortest that holds is written
*2026-12-16 · `retro-targets.md` § 2.9 · refines D155*

**Question:** each of the 48K's 16-bit forms is a 32-bit instruction under an operand condition. Are
they forms of their own, linked by `relaxes_to`?
**Decision:** no. A form may carry several encodings, each with a guard over its operands (equality
of two registers, a narrower range, a register subset). The encoder writes the shortest whose guard
holds, and the decoder maps each back to the form. Size is a function of the operands, which
extraction prices, and the allocator takes compressibility hints derived from the guards.
`relaxes_to` stays for choices that depend on layout (branch reach).
**Alternatives:** *Separate forms* (LLVM RISC-V's `C` instructions with compression after
allocation): two statements of one meaning, and hints added years later by hand.
**Why:** the 48K's manual itself says each 16-bit form behaves exactly as its expansion. One form with
two encodings says that literally.

## D1001. Code models as data; short absolute addressing as an address space
*2026-12-16 · `retro-targets.md` § 2.8*

**Question:** the 48K reaches a global in one instruction within ±64 KB of the PC, or in two through
`ADDPC`. A 6502-style zero page has a one-byte absolute form. How is the choice stated?
**Decision:** the 48K has code models: `small` (the default; one PC-relative instruction, and a link
error naming any symbol out of reach) and `medium` (the `ADDPC` pair). A zero page is an address space
whose section's relocation kind writes one unsigned byte, so selection picks the short form from the
IR's type. Bitty8 needs neither.
**Alternatives:** *Linker relaxation* (RISC-V): it needs relocations over two fields, which is D161's
revisit trigger. *Always the long form*: wasteful on a machine whose speed is its size.
**Why:** matching LLVM's code models is right: only the program's author knows the program's size.
The address-space treatment needs no new concept.

## D1002. Switch lowering is shared; a jump table is a role described as data
*2026-12-16 · `retro-targets.md` § 2.10*

**Question:** `switch` is a skeleton operation selected by target code. The 48K has `CASE` with an
inline relative table; Bitty8 has `JMP X`.
**Decision:** shared code chooses a compare chain, a binary search or a table by cost. The table is a
role: its entry width, what an entry is relative to, whether the table is inline, and whether the
form checks the bound.
**Alternatives:** *Per-target switch lowering* (LLVM's `TargetLowering` hooks): the same algorithm
in every target.
**Why:** the choice among the three is target-independent; only the table's shape is the target's.

## D1003. Bitty8 uses b8cc's ABI exactly; the 48K's sketch is completed and proposed
*2026-12-16 · `retro-targets.md` § 7*

**Question:** which calling conventions?
**Decision:** Bitty8: b8cc's `docs/abi.md`, with `-mint32` and `-mdouble=32` as `abi` features, so
objects of either compiler link with each other and with the yalibc and `libb8rt` b8cc builds. The
48K: `spec.md`'s sketch, completed: types of 4 bytes or more aligned to 4; r1–r4, an 8-byte scalar in
the next two registers if both remain, a struct up to 8 bytes in up to two registers or on the stack,
never split; variadic arguments always on the stack; results in r1 or r1:r2, larger through a hidden
pointer in r1; r9–r13 callee-saved, r13 the frame pointer when needed; `char` unsigned. This is EMIT's
proposal to the isa79 project. EMIT does not edit isa79's spec.
**Alternatives:** *A new Bitty8 convention passing arguments in registers*: faster, but it would cut
EMIT off from the machine's existing library. *8-byte alignment on the 48K*: the machine has no
8-byte access to gain from it.
**Why:** on Bitty8 interoperation is worth more than a faster convention. On the 48K, EMIT is the
first compiler, so the convention it fixes becomes the machine's.
**Note (2026-12-17):** both conventions now lower calls (D1406–D1409), and Bitty8's two `abi` choices
are features, selected as groups (D1410). The four Bitty8 combinations are checked end to end.

## D1004. EMIT's own object format for both machines; foreign formats as imports and as an oracle
*2026-12-16 · `retro-targets.md` § 6 · applies D560–D565*

**Question:** does EMIT write `.b8o` and `.k48o`, or its own format and a converter?
**Decision:** EMIT's own format. Both machines' relocations fit D565's six formulas with no new one
(the table is on the page). `emit-ld` gains flat-image output (base, entry, memory map, `.map`, `.sym`)
and archives. `obj/` gains readers of `.b8o`/`.b8a`/`.k48o`/`.k48a`, so the projects' libraries link
unchanged, and writers of the same formats, used as an oracle: `emit-ld` and the project's linker must
make a byte-identical image.
**Alternatives:** *Only the projects' formats*: two toolchains per target, against D560. *Only EMIT's*:
every runtime and library rebuilt before the first program runs.
**Why:** one toolchain for every target, which is the user's direction, without giving up what
already works.

## D1005. The oracles for each rung: the projects' assemblers and emulators, in runner members
*2026-12-16 · `retro-targets.md` § 6 · applies D163*

**Question:** what checks each rung, and how does EMIT depend on repositories outside its org?
**Decision:** rung 2: the project's assembler library, fed by the derived printer in the project's
dialect, compared byte for byte, with the results recorded. Rung 3: the derived MIR interpreter
against the IR interpreter. Rungs 6 and 7: the project's emulator, the simulator derived from the
description and the IR interpreter must agree. The emulators enter through a runner member per target
(`b8run/`, `k48run/`), so no other member depends on them. Each platform's system calls are a small
table beside its convention.
**Alternatives:** *Recorded results only*: they cannot run new programs. *Shelling out to the tools*:
slower, and a dependency on built binaries.
**Why:** both emulators are sysl libraries with a `step`, and they define the machines.

## D1006. Nothing below the IR assumes a 64-bit pointer
*2026-12-16 · `retro-targets.md` § 2.7*

**Question:** the IR takes its pointer width from the layout. Do the legaliser, the back end and the
object writers?
**Decision:** they must. The first Bitty8 item audits `legal/`, `backend/` and `obj/`, with a test at
`ptr` = 16 for every place that sizes a pointer. `ptr` is legal as `i16` on Bitty8, and address
arithmetic wraps at 16 bits (D940).
**Why:** D8 chose Bitty8 partly to expose exactly these assumptions. The audit makes that deliberate.

## D1007. Four corrections to `backends.md` § Small and odd targets
*2026-12-16 · `retro-targets.md` § 8 · spec change*

**Decision:** the table's claims "arithmetic only at 8 bits", "`fixed(A)`", "the allocator already
honours both" and "the flat image of D37" are wrong (16-bit operations on D; either data register
accumulates; one register per value and no units; D37 is superseded by D560). The first Bitty8 item
corrects the page.
**Why:** the table was written before Bitty8's ISA was read closely.

## D1008. Instructions with no IR operation are described in full and marked `asm_only`
*2026-12-16 · `retro-targets.md` § 2.11*

**Question:** `DAA`, `EI`, `DI`, `HLT`, `TRAP` (Bitty8); `SYSCALL`, `WAIT` and the system forms (48K).
**Decision:** each has its semantics (or the machine model's) and is marked `asm_only`, the dead-form
check's exemption, until the IR has target intrinsics. Then they become level-0 rules over those.
**Why:** the encoder, the printer and the simulator need them now; selection needs them only when the
IR can name them.

## D1009. What D163's steps 5–8 must include so these targets are cheap
*2026-12-16 · `retro-targets.md` § 9 · refines D163*

**Decision:** step 5 (proving the rules) is written over multi-output forms and state units. Step 6
builds guarded encodings (D1000) and dialects. Step 7 has named callee conventions, `in_place(k)` and
`Placed` lists for limbs. Step 8 builds register units and sub-registers, an optional link register and
frame pointer, the frame roles, the jump-table role and the state roles. The shared pipeline
(`foundation.md` item 7) takes a target's legal table in D997's shape. Extraction and costs (items 11
and 12) price an encoding's size by its operands and run the catalogue search of D999.
**Why:** each of these is cheap while the step is being built and costly to retrofit after A64 is
the only user of the shape.

## D1010. The IR fuzzer is a workspace member, `fuzz`, with a command, `emit-fuzz`
*2026-12-16 · `interpreter.md` § The fuzzer · closes `foundation.md` C7*

**Question:** where does D272 item 6's fuzzer live?
**Decision:** in its own member, `fuzz/` (module `sh.sysl.emit.fuzz`), which depends on `ir`,
`interp`, `opt`, `a64`, `obj` and `ld`, and builds the program `emit-fuzz`.
**Alternatives:** *Inside `opt/`'s tests.* The oracle runs every stage down to a linked executable,
and `opt` must not depend on the back end. *Inside `driver/`.* That ties the fuzzer to cmit's C
front end, which it does not use.
**Why:** a campaign is a program run through marshal, not a test. The suite keeps only the fixed
seeds (D1024), so the fuzzer must be runnable without the suite.

## D1011. Generated programs are a model of forms, printed to text and parsed by the IR's own parser
*2026-12-16 · `interpreter.md` § The fuzzer*

**Question:** should the generator build IR through the builder, or keep a model of its own?
**Decision:** it keeps a model of its own (`prog.sysl`). A function holds regions, a region holds
blocks, and a block holds operations. A plain operation is a *form*: its text with holes for operands
(`{0}`, `{*}`), types (`{T0}`), targets (`{B0}`) and a signature (`{S1}`). The printer writes IR
text, and the IR's parser and verifier judge it.
**Alternatives:** *The IR's builder and arenas.* Reducing would then need an editing API: removing an
operation, retyping a value, turning a branch into a jump. The IR does not have that API, and the
passes have no other use for it.
**Why:** each reduction step becomes one edit of the model, whatever the operation is. A new
operation costs a form string. The parser and verifier check the printer on every program.

## D1012. Programs are free of undefined behaviour by construction, and an invalid one is a generator bug
*2026-12-16 · `interpreter.md` § The fuzzer*

**Question:** should the generator filter programs or construct them?
**Decision:** it constructs them.
- Every value carries a *may be poison* mark. Anything that decides something, and every operand of
  a `trap` mode, is frozen first. That covers a branch, a `switch`, an `if`, an address, a length, an
  `assume`, a call's argument and a returned value.
- An integer made from an address (`ptr.addr`, `ptr.expose`) never enters scope, so no run observes
  where an object lies.
- A pointer always points into a live object (a global, a slot, an `alloca`, a pointer parameter) at
  an offset that keeps the access inside it.
- A clean object takes only clean stores, and nothing copies from a dirty object into a clean one.
- A loop counts from 0 to a bound below 8.
- An `assume` holds by construction.
- A `trap` or `unreachable` sits only in an arm whose condition never holds.

The oracle judges a program **invalid** when it does not parse or verify, or when its reference run
is undefined or returns poison. The tests require no invalid program over 300 seeds of both
configurations and 30 of each family.
**Alternatives:** *Generate freely and drop what the reference finds undefined* (Csmith's checks moved
to run time). Most programs would be discarded, and what survived would lean toward the trivially
defined.
**Why:** every run then tests the compiler. A rule broken shows up as a test failure, not as a
falsely accused pass.

## D1013. `Config.limits` keeps out what the AArch64 back end refuses today
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** by default the generator writes no `popcnt`, no integer wider than 64 bits in a
signature, no `tail call`, no `alloca` aligned above 16 and no `rna` rounding. `--unlimited` writes
them all. A program the back end refuses is counted as **refused**, with the refusal's text.
**Why:** a trial without limits had half its programs refused. A refusal is a limit, not a wrong
answer, and those programs never reach the stages after the refusing one. The limits are named
in one place, so each goes when the back end grows the feature.

## D1014. A checked or poison-giving operation's operands are narrowed most of the time
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** in 85% of cases, an `add`, `sub`, `mul`, `neg`, `abs` or `trunc` in a `trap` or
`poison` mode has its operands masked so that it cannot overflow. A division's divisor is ORed with 1
in 90% of cases, and its dividend masked in 70%. Ten per cent of globals and slots start as poison.
**Why:** unmasked, about one program in five froze poison somewhere. A frozen choice makes the
program uncomparable (D1018), so those runs taught nothing. With the masks the rate is about 5%. The
15% left unmasked still makes traps and poison often enough to test the paths that handle them.

## D1015. A float is observed through its bits, every NaN made one
*2026-12-16 · `interpreter.md` § The fuzzer · `ir.md` § Floating point, D1*

**Decision:** the float family makes `f32` and `f64` values in several ways: arithmetic, `fma`, the
signs, `fsqrt`, the minimum and maximum operations, `frem`, `itof`, `fext`, `ftrunc` and `bitcast`.
Some operations take a static rounding mode (`rtz`, `rup`, `rdn`; `rna` only when unlimited). A
float reaches the checksum in one of three ways:
- through `fcmp`;
- through `ftoi.*.sat`;
- as its bits, with `select (fcmp.uno x, x), <the quiet NaN>, (bitcast x)`.

`observe` and `dyn` are not generated.
**Why:** a NaN's sign and payload are unspecified (D1), so only "is a NaN" is observable. The status
flags and the dynamic mode belong to the environment, which the checksum does not read.

## D1016. Atomics are single-threaded and never `.weak`
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** the atomic family makes every atomic access, read-modify-write, compare-and-exchange
and fence, each with a valid ordering, at power-of-two widths of 1 to 8 bytes aligned to their size.
A `cmpxchg` is never `.weak`, and it goes only to a clean object.
**Why:** a weak exchange may fail spuriously on a machine but never does in the interpreter, so its
outcome is a choice the run does not count. Comparing poison is a frozen choice too (D483).

## D1017. A program's observable outcome is `@fuzz`'s checksum, or a trap
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** every program has an entry `func @fuzz() -> i64`. It ends by mixing up to eight
integers still in scope and every global's bytes into an FNV-style checksum, and returns it. Wide
values go in 64 bits at a time, and dirty globals are frozen first. The outcome is `ret 0x…` or
`trap (kind)`. For a native run, a wrapping `@main` prints the result as sixteen hexadecimal digits
through `putchar`. A native trap is `SIGTRAP` and says no kind, so it is held to "some trap".
**Alternatives:** *A trace of every value through a host function.* That is more precise, but the
MIR interpreter cannot call the host, and each call would pin values that a pass is free to move.
**Why:** the checksum reads values and memory, so a wrong value anywhere in scope or in a global is
seen, and every run, from the interpreter down to native code, can give it.

## D1018. The runs compared, and why a program whose reference chose is not compared
*2026-12-16 · `interpreter.md` § The fuzzer · D272 items 3 and 6*

**Decision:** the reference is the interpreter's run of the input with `freeze` choosing zero. At
`-O0` and `-O1` the oracle runs the interpreter on every IR stage the pipeline shows (input,
promoted, rotated, rewritten, legalised, flattened). Each stage runs with zero and under two
`--freeze=random` seeds. Then the MIR interpreter runs the selected, allocated and final MIR, and the
program runs natively. When the reference froze poison (`Outcome.choices` > 0, D1019), its outcome
is one sample of a set, and the program is counted as **choice** and not compared.
**Why:** equality is only owed by a deterministic run (`interpreter.md` § What a comparison checks).
The random seeds still matter: when a pass introduces a dependence on a `freeze` the source did not
have, the transformed program's runs vary while the reference's do not. Set inclusion needs the
enumeration the interpreter does not have yet; it would recover the 5%.

## D1019. An interpreter run counts the choices it made
*2026-12-16 · `interpreter.md` § What a comparison checks · spec change*

**Decision:** `Outcome.choices` counts the `freeze` operations that ran on poison. A run with none is
deterministic.
**Why:** without the count, a comparison cannot tell a deterministic run from one sample of a set.
**Note (2026-12-17):** superseded by D1439 (the count is of every choice point) and, for the fuzzer's
setting aside, by D1438 (a reference that chose is compared as a set).

## D1020. Six verdicts
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:**
- **agree**: every run gave the reference outcome.
- **disagree**: a run gave another outcome. The verdict names the first such run and what it saw.
- **refused**: a stage refused the program, a checker or a feature not built.
- **choice**: D1018.
- **inconclusive**: the reference ran out of steps. A later run that runs out of steps is skipped.
- **invalid**: D1012.
**Why:** a refusal is not a miscompile, and a generator bug is not a compiler bug. Counting them apart
keeps a campaign's numbers honest.

## D1021. The reducer shrinks the model while the oracle's key holds
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** `reduce(p, keep, budget)` makes the following edits, each kept only when `keep` holds:
- drops a helper, each call of it becoming constants;
- drops an operation, each use becoming a constant;
- turns a `br.if` or `switch` into a `br` to one target, pruning what is no longer reached;
- turns an operand into a constant;
- narrows a width everywhere, recasting conversions the new widths no longer allow;
- drops globals and slots;
- joins a block that one `br` alone reaches to the block that `br` ends.

The edits repeat until a whole pass keeps nothing or the budget is spent. The predicate holds the
**key** fixed: the verdict, the run that disagreed, and for a refusal its text with every number
written `#`, since value and block numbers move as the program shrinks. `emit-fuzz reduce` judges each
candidate in a child process. A panic then becomes the key `crash: <its message>` and can be reduced
like any other.
**Why:** a candidate that is undefined, or no longer verifies, is judged **invalid** and so changes
the key. A reduction therefore stays valid and free of undefined behaviour without a check of its
own. The child process is what lets a crash be reduced at all: a sysl panic ends the process.

## D1022. A pointer with uses is never replaced by a constant
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** the reducer drops an operation giving a pointer only when nothing uses the pointer.
**Why:** the IR has no pointer constant but `null`, and an access through `null` is undefined, so the
candidate would only be judged invalid. Skipping it saves the run.

## D1023. A campaign runs its seeds in a child that is restarted after a crash
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** `emit-fuzz campaign --seed S --count N [--native] [--unlimited]` starts `emit-fuzz
judge-seeds` for the seeds left. The child prints one line per seed and flushes it. When the child
dies, the seed after its last line is recorded as a crash with the panic's line, and a new child
starts after that seed. The report counts each key and gives, for each finding, its first eight
seeds and its first full line. A campaign is a marshal job of kind `fuzz`, with the seeds in its
description.
**Why:** one panic must not end a campaign of a hundred thousand programs.

## D1024. The suite keeps fixed seeds and every reduced case
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** `fuzz/tests_regress.sysl` holds the following, all of which must agree or make a
choice:
- seeds 0–499 through every level and the MIR;
- seeds 0–39 natively as well;
- each seed that found a bug, by itself;
- each reduced program, as its own named test.

Campaigns past those seeds run outside the suite.
**Why:** the suite stays a few seconds long, and every bug the fuzzer found stays found.

## D1025. A tied result takes its operand's register only from its own part of the file
*2026-12-16 · `mir.md` § SSA in MIR, and register allocation · bug fix (found by the fuzzer)*

**Decision:** when a result is tied to an operand that dies there, the result reuses the operand's
register only when that register is in the part of the file the result is allocated from (D130).
Otherwise the result gets a register of its own part, and the operand is copied into it first, as
for an operand that does not die.
**Why:** a constant built by `movz` and tied `movk`s that lived across a call inherited a register the
call destroys from the first `movk`, which did not live across. Where the call fixed that register
for an argument, allocation refused ("x1 is fixed by an operation, and a value that outlives it is
held there"). Otherwise the call overwrote the constant: a silent miscompile at `-O0` (seed 257).
**The spiller counts the copy too.** A tied operand that outlives its operation (`cmpxchg`'s expected
value, read again by the comparison after it) is copied into the result's register while every operand
still holds its own, so that point wants one register of the result's part more than the operands. The
spiller (D31) now evicts for it before the operands that die there leave W; the target names its tied
operands to the spiller through `tied_use`. Without it a function whose pressure filled the file at a
`casalb` refused at `-O0` ("no register of its part of the file is free", seed 30299 of the 100,000-seed
campaign).

## D1026. A `loop`'s or `continue`'s carried operand reads the constant its use was settled to
*2026-12-16 · `optimizer.md` § The graph, D697 · bug fix (found by the fuzzer)*

**Decision:** an operand settled to a constant where its operation stands (D697) is written as that
constant wherever the operation is written. That now includes the operands a `loop` and a `continue`
carry into the loop's entry parameters.
**Why:** placement counted the constant's use, but the `loop` wrote the comparison, so the
comparison was never placed. That was a panic at `-O1` ("graph value 2 is not available where it is
used", seed 242).

## D1027. The MIR interpreter runs compiler-rt's 128-bit divisions
*2026-12-16 · `aarch64.md` § Calls out · D95*

**Decision:** `__divti3`, `__udivti3`, `__modti3` and `__umodti3` are host routines of the MIR
interpreter, computed as compiler-rt computes them. A zero divisor, and the signed MIN / −1, stop the
run, because compiler-rt leaves both undefined and the legaliser never calls it with either (D95).
**Why:** before this, every program with an `i128` division stopped at "calls @__divti3, which has no
body", and the selected, allocated and final MIR of those programs went unchecked.

## D1028. The oracle has a hand for tests, as the pipeline has `tamper`
*2026-12-16 · `interpreter.md` § The fuzzer*

**Decision:** `Oracle.plant`, when set, sees each run's name and outcome before the comparison and
may change the outcome. The tests use it to show that a disagreement planted in each of the 32 runs
is found, and that the judgment names that run.
**Why:** a run that is never compared looks exactly like a run that always agrees. Planting proves the
comparison reads every run, without inventing a miscompile for each stage.

## D1029. A loop may carry counters of its counter's family
*2026-12-16 · `interpreter.md` § The fuzzer · D950*

**Decision:** a generated `loop` carries up to two more counters besides its own. Each has the
counter's type, starts at 0 or a constant below 64, and steps at the loop's `continue` by 1, 2, 4
or 8. An escape's `continue` passes any value instead.
**Why:** induction variables one constant apart, or scaled, are what D950's sharing merges at `-O1`.
Without them the oracle would never test that pass. An escape breaking the recurrence tests the
case where sharing must not happen.

## D1030. The selection check runs the template in the interpreter and the code in the form semantics; `opt/`'s prover is not reused
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1030); refines D153*

**Question:** D153 says a rule's code must refine its template, and the brief asks that the mid-end
prover's notion of refinement be reused. Can `opt/rules.sysl`'s `prove` itself check a selection rule,
and if not, what gives each side its meaning?
**Decision:** the template's meaning is the reference interpreter's (`interp/run_func`, the IR's
specification); the code's is its forms' semantics, run by `eval_sem` on a machine of the check's own
(`backend/verify_rules.sysl`). Refinement is D261's, the prover's notion, stated over the two runs:
undefined behaviour in the IR allows anything; a trap must be the same trap (the target maps its trap
numbers to the IR's kinds); a poison result allows any value; anything else must be the same value. The
check is generic: a target hands it data (`RuleCode`: blocks of forms over numbered values), not its MIR.
**Alternatives:** *reuse `prove`*: its two sides are IR terms over pure integer operations, evaluated by
one evaluator; a rule's code is a sequence of machine forms with state, branches, memory, floats and
traps, which no term of `prove` can hold. Teaching it forms would mean a second evaluator for the
description inside `opt/`. *Compare against the MIR interpreter (D128)*: that interpreter now runs by the
same semantics (D935), so it would be the same check with the machine model's conventions in the way.
**Why:** both meanings are the ones already trusted — the IR's interpreter is the spec, and the form
semantics are what step 4 proved equal to the hand-written interpreter. Nothing new is trusted but the
comparison, which is twenty lines and tested on a toy target refutation by refutation.

## D1031. The rules ride in the description, and `verify_target` checks them once the description is sound
*2026-12-16 · `backends.md` § Checks on the description · Decided (Claude, 2026-12-16, D1031)*

**Question:** where does a target hand its rules to the check, and when is it run?
**Decision:** `TargetDesc` has `rules: Option[RuleSet[F]]`: every key of the rule table, the cases
(each template selected, with the keys of the rules that ran and the code they made, or their
refusal), the rules left to the machine model with reasons, the state each starts with, the trap
numbers' kinds, the widths kept extended, and the float arithmetic. `verify_target` runs
`check_rules` after every other check, and only when those found nothing: a refutation over a form with
broken semantics would be noise. A64's `a64_checked()` is its description with the set.
**Alternatives:** *a separate entry point*: a target could forget it; D853's point is one check.
*Running it on every compile*: the full A64 check takes about 80 seconds.
**Why:** the rules are part of what a target is, and the check is one more check on the description.

## D1032. Two tiers in every test: exhaustive when every integer input is at most 8 bits, else boundary values
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1032)*

**Decision:** a template whose integer parameters are all at most 8 bits wide is run on every
combination of every value of each, plus poison. Any other runs the cross product of, per parameter:
step 4's 33 boundary values (D935) cut to the width, the width's own edges (0–3, max, max−1, min−1, min,
min+1), four seeded random values, and poison; a float parameter its format's 23 edges (zeros, ones,
infinities, quiet and signalling NaNs, subnormals, extremes) and poison. Each assignment is run three
times, with the bits above narrow inputs, every state the template does not fix, and every `unspec`
all zero, all one, and alternating.
**Alternatives:** *exhaustive at 16 bits*: 2³² pairs per binary template. *Random only*: misses the
edges where rules break.
**Why:** D153's two cheap tiers, and every rule key is a width class, so an `i1` or `i8` key is proved
outright and a wide one is held to every edge its immediates and conditions distinguish.

## D1033. A state is any value where a template starts, unless the target fixes it
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1033)*

**Decision:** each state of the description is either *any* (run at each of the three patterns) or
*fixed*. A64 fixes `FPCR` and `FPSR` at 0 — the IR's default environment (to nearest, no traps, no flush
to zero, no flag raised) — and leaves `NZCV` any. Code that reads a flag it did not set is refuted.
**Alternatives:** *every state any*: `fenv.flags` reads `FPSR`, and the IR's default environment says no
flag is raised at entry; the check refuted a sound rule this way before the fix.
**Why:** the entry state is a precondition the IR states; the flags are not part of it, so a rule may
not rely on them.

## D1034. Rules whose meaning is the convention's are listed with a reason; refused templates are counted apart
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1034)*

**Decision:** a rule whose code is the machine model's (A64: `call`, `va`, `alloca`, `stack.save/restore`)
is named in the rule set with a reason and not run; a name that is no key of the table, or a reason
left empty, is refused. A template selection refuses (`popcnt` outside SIMD, `frem`, a tail call) makes
no code, so there is nothing to refine; it is counted apart, and its exact refusal is a test. Every key
of the table must be reached by a template or listed.
**Why:** the machine model is the one place D931 lets the description stop; saying so per rule, with a
reason, keeps the exception visible and the list from growing silently.

## D1035. A poison input's register holds 0; a choice the IR leaves open is tried at that value too
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1035)*

**Decision:** a poison parameter is given to the code as 0, the interpreter's `freeze` choice (D936).
Where the IR lets a poison operand go either way and the interpreter takes one way (`cmpxchg` comparing
poison, D483), the case also passes if the code refines the template run with each poison input
replaced by the value its register holds. That allows nothing the poison run does not: a defined value
refines poison.
**Alternatives:** *enumerate every choice in the interpreter*: `interpreter.md`'s choice enumeration,
not built; when it is, this fallback becomes the general rule. *Never give poison*: misses every rule
that mishandles a frozen value.
**Why:** the check refuted all four `cmpxchg` templates before this: the IR said "unequal" for poison
and the machine compared the register's 0.

## D1036. Outputs are compared in their width's low bits, in the whole register where the target keeps the width extended
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1036)*

**Decision:** an integer output is compared in its low bits (D96), except at a width the rule set lists
as *clean* (A64: `i1`, D122), compared in every bit of its register; such an input is given clean. A
float is compared bit for bit, or as any NaN where both are NaN and the machine's is quiet (D366). A
pointer result is not compared (the template has no address the code must reproduce). An output may be
a value or one unit of a state, named as the description declares it (`nzcv.c`, D1057).
**Why:** the comparison must hold the code to exactly what the rest of the backend relies on: D96 for
narrow integers, D122 for A64's booleans, which branches read whole.

## D1037. The check is written over multi-output forms and state units, so flags as SSA values change nothing
*2026-12-16 · `retro-targets.md` § 9 · Decided (Claude, 2026-12-16, D1037); discharges D1009 for step 5*

**Decision:** an instruction of `RuleCode` writes any number of values and any states; a block's exit
lists outputs that are values or state units. When flags become SSA values of one-register state
classes (D992), a flag output becomes a value and nothing in the check changes. The toy target of
`backend/tests_verify_rules.sysl` has a form writing two values and one setting a two-unit state.
**Why:** D1009 asked for it; the shape cost nothing extra while being written.

## D1038. The solver tier for selection is open: it needs an SMT encoding of the vocabulary and of the IR's memory and traps
*2026-12-16 · `backends.md` § Checking selection and peepholes · Open item recorded (Claude, 2026-12-16, D1038)*

**Question:** can `opt/smt.sysl` (D347) prove selection rules at 64 bits?
**Decision:** not yet; recorded as what it would take. `opt/smt.sysl` encodes rule *terms* — pure
integer operations, a value and a poison bit each. A selection case needs (1) every step of the
semantic vocabulary as SMT-LIB bit-vector terms (mechanical: each `SoArith`, `SoCmp`, extract, concat,
select is one operator; `SoFloat` through the floating-point theory), (2) branches by path conditions
over the code's acyclic blocks, (3) memory as an array, and (4) the IR side as terms: the IR ops of
templates, including traps and loads, which `smt.sysl` does not encode. (4) is most of the work and is
shared with any future IR-level translation validation.
**Why:** the two cheap tiers already hold every rule; the 64-bit gap is the space between the boundary
values, as it was for the rule table before D347.

## D1039. The selector multiplies and divides as written; strength reduction and known-divisor checks are the optimiser's
*2026-12-16 · `foundation.md` C11 · Decided (Claude, 2026-12-16, D1039)*

**Question:** A64's selector turned `mul` by 1 into its operand and by a power of two into a shift, and
dropped the zero and overflow checks of a `trap` division by a constant it could see. Both are mid-end
rewrites: `mul.wrap x, C ⇒ shl.mod x, ctz C` and `mul x, 1 ⇒ x` are proved rules of `opt/`, and D694
makes a `trap` that cannot trap its `poison` twin.
**Decision:** removed from the selector. `mul` is always `mul`; a `trap` division always checks for zero,
and a signed one for MIN / −1. At `-O1` the code is the same as before (tests:
`arith_mul_by_a_power_of_two_is_a_shift_at_o1`, `div_by_a_constant_skips_what_cannot_fail_at_o1`). At
`-O0` a multiplication by a constant is a `movz` and a `mul` where it was one shift, and a division by
a constant keeps checks that cannot fire (a `cbz` on a constant; for a signed one, the `cmn`/`negs`
pair).
**Alternatives:** *keep them*: a target author writing optimisations is the TTI/DAG-combiner shape
1.12 counts against EMIT, and they were unproved. *Move them into a shared selection helper*: still a
second optimiser.
**Why:** `-O0` promises no optimisation; the cost is a few instructions there, and the rules the
selection check must hold get smaller.

## D1040. A64's templates: one per key and side condition the rule distinguishes, in legal IR
*2026-12-16 · `backends.md` § Checking selection and peepholes · Decided (Claude, 2026-12-16, D1040)*

**Decision:** `a64/rule_check.sysl` lists the templates by name. Each is legal, flat IR (selection is
checked alone, legalisation is not run): every arithmetic mode at 32 and 64 bits, each with constants
on both sides at the edges of every immediate form (12-bit, shifted 12-bit, logical, negative, width
edges); every compare and every compare folded into `select` and `br.if`; every float operation and
predicate at both widths, the environment set and read back; every load and store width at offsets,
scaled and unscaled indices; `copy` and `fill` up to 64 bytes; every atomic and fence ordering; and
the control forms. Memory is a frame object (a pointer parameter would need an address the check
cannot give). A template naming a key it did not reach would fail "reached by no template".
**Why:** D153's step 1 — a template per side-condition class — made concrete; the names make a
refutation's message point straight at the side condition.

## D1050. A pattern is 1 to 8 whole bytes; encodings of different lengths overlap on the bits read first
*2026-12-16 · `backends.md` § Encoding · refines D171*

**Question:** every pattern was 32 bits (A64's). The 48K's 16-bit forms are 16. Bitty8's run from one
byte to three. What length may a pattern have, and when do two of different lengths collide?
**Decision:** a pattern is any whole number of bytes from 1 to 8 (`bits_error`: "pattern '…' has N
bits, not a whole number of bytes from 1 to 8"), encoded into a `u64` and written little-endian
(`Encoded.le_bytes`). Two encodings of different forms overlap when they have the same length and some
word matches both ("both match"), or when they have different lengths and the shorter one's pattern
matches the low bits of the longer one ("both begin"). The low bits are what a little-endian decoder
reads first. The 32-bit helpers stay as wrappers.
**Alternatives:** *a sequence of units per encoding*, as this page first said for x86: right for x86's
prefixes, and no target here needs it. A 48K or Bitty8 instruction is one pattern. *A fixed 32 bits
with a length field*: this only moves the problem.
**Why:** this is the smallest change that describes both new machines and keeps A64's patterns as
they are. Units can be added later as a sequence of these patterns.

## D1051. Guards are four kinds; the encoder writes the shortest encoding that holds, the first among equals
*2026-12-16 · `backends.md` § Encoding · decides the guard shape D1000 left open*

**Question:** D1000 gives a form several encodings, each guarded. What can a guard say, and which
encoding is written when several hold?
**Decision:** a guard is one of four kinds:
- `same(a, b)`: two operands are equal;
- `equals(x, v)`: an operand has one value;
- `differs(x, v)`: an operand does not have one value;
- `within(x, lo, hi, scale)`: an operand lies in a narrower range.

An encoding holds of an instance when all its guards hold. `encode_form` writes the shortest
encoding that holds, and the first in the description among those of one length. `encode_with(k)`
writes encoding k or refuses ("encoding k of 'F' does not hold of these operands"). An assembler's
`.W` uses it. The description lists a form's long encoding first and its short ones in the target's
own preference order. The 48K's order is `isa79`'s `compress`, which is why every row of the k48
table agrees with `k48as`.

`verify_target` checks the guards:
- a guard names an operand of its form;
- a guard does not compare an operand with itself, or a register with an immediate;
- a range guard is on a number, appears once per operand, and lies inside the operand's own range;
- a fixed value is one the operand can hold;
- a form whose every encoding is guarded is refused, because an instance none of them hold of would
  have no encoding.

**Alternatives:**
- *Arbitrary predicates over the operands*: the decoder and the allocator's hints could not read
  them as data.
- *Class subsets as a fifth kind*: no 48K form needs one yet, since `differs` covers "not r0".
- *The longest encoding first*: a compressing assembler writes the shortest, and the table has to
  match it.

**Why:** four kinds cover every 16-bit form of the 48K and are simple enough to invert. The decoder
fills in an operand that a guard fixes, and a later allocator reads `same` as a hint to make the two
operands equal.

## D1052. A field holds a part of an operand: bits from `lo` of `(v − bias) / scale`, complemented or not
*2026-12-16 · `backends.md` § Encoding · spec change: replaces the transform list `reg`, `imm`, `scaled(k)`, `pcrel(k)`, `split(hi, lo)`, `neg`*

**Question:** the 48K splits immediates across fields (a 16-bit form's `j:iiii`), scales them (a
halfword offset), stores some complemented (DBNZ's short form keeps `~(off / 2)`) and stores some
offset by one (a bit field's `width − 1`). The page listed one transform for each of these. Which shape
should the description use?
**Decision:** one shape, `bind_part(letter, name, lo, scale, invert, bias)`. The field holds the
bits from `lo` up of `(v − bias) / scale`, complemented when `invert` is set. A plain `bind` is the
part from bit 0 with scale 1. The parts of one operand must:
- hold its bits from 0 up, each bit once ("the fields of 'x' do not hold its bits from 0 up, each once");
- share one scale, complement and bias ("… offset, divide or complement it differently");
- use a power-of-two scale;
- take no bits past 63.

The field width the parts give is checked against the operand's range, or against the guard's range
where an encoding narrows it. `read_operands` inverts every step when decoding.
**Alternatives:** *the transform list*: six special cases where one shape does, and `split` alone
could not say "split and complemented". *A function per field*: not data, so the decoder could not
invert it.
**Why:** each transform the page listed is a setting of these four numbers. ADR's `immhi:immlo` is
two parts, a page offset is a scale, and `neg` is a complement. The one shape gives an encoder and a
decoder that both follow from the data.

## D1053. The decoder is a linear reference now; the decision tree comes later with it as its oracle
*2026-12-16 · `backends.md` § Encoding · decides step 6's decoder shape (D1009)*

**Question:** this page plans a decision tree like `FixedLenDecoderEmitter`. Is it built now?
**Decision:** `decode_form(t, bits, width)` scans every form's encodings of that length for the
first whose fixed bits match, then reads the operands back. It is the reference decoder. The tree
will be derived from the same masks once a simulator or disassembler needs speed, and it will be
tested against the reference on every row of every target's table.

Overlap is checked only between different forms. A form's own encodings may share words, because the
48K's `ADD rd, rd, rt` and `ADD rd, rs, r0` short forms are one form. A register field whose class
excludes the other encoding's fixed value in those bits does not overlap. The 48K's `nz` class has no
r0, so a field over it never collides with a pattern that fixes 0 there.

**Alternatives:** *build the tree now*: it would be built without a user, and the 2313-row table
already runs the linear decoder in 0.3 s.
**Why:** the brief said to build the decoder only if it was cheap. The linear one was cheap. It
gives the tree something to be checked against, and class-aware overlap is what lets the 48K's
r0-means-pc forms share opcodes with their register twins.

## D1054. A target states its address width
*2026-12-16 · `backends.md` § The target description · refines D1006*

**Question:** `frame`, `sym` and a load's address were 64 bits in the semantics checks. The 48K's
addresses are 32 bits and Bitty8's are 16.
**Decision:** `TargetDesc.addr_bits`, 1 to 64, default 64 ("an address has N bits; a target's has 1
to 64"). `verify_sem` checks that every address a semantics forms or reads has that width: a load's
or store's address, `frame`, `sym`, `pc`, `next` and `jump`.
**Alternatives:** *take it from the data layout*: the layout is cmit's (D129), and the description
does not hold one yet. When the layout arrives, it reads this field.
**Why:** D1006 says nothing below the IR may assume 64-bit pointers. This field is where the semantics
checks learn the width.

## D1055. A bank may name a zero register, and it must be reserved
*2026-12-16 · `backends.md` § Register file*

**Decision:** `BankDesc.zero` (`with_zero(r)`) names a register that reads as 0 and ignores writes:
the 48K's r0, which A64's `xzr` will also use when its bank moves to the description. The check
refuses a zero register that is not reserved ("bank 'gpr': zero register 0 is not reserved").
**Alternatives:** *a class property*: zero-ness belongs to the register, whatever class names it.
**Why:** the allocator must never hand out the zero register, and saying so in the bank lets the
verifier prove it.

## D1056. `pc`, `next` and `jump` are in the vocabulary; an instruction with no address faults on them
*2026-12-16 · `backends.md` § The semantic vocabulary · spec change: `pc` was listed but not built*

**Question:** the 48K reads its own address (ADDPC, pc-based loads), links the next one (JAL, JALR)
and jumps to a computed address (JALR). MIR before layout has no addresses.
**Decision:** three steps:
- `pc(w)` is the instruction's own address;
- `next(w)` is the address after it, which depends on the encoding's length, so a 16-bit `JAL` links
  `addr + 2`;
- `jump(addr)` ends the instruction at an address, as `SeJump(addr)`.

The host answers `sem_pc` and `sem_next` with `Option[u64]`. `None` makes the step fault with "the
instruction has no address". A64's MIR runner answers `None` and refuses `SeJump` by name.
**Alternatives:** *pc as a state*: it is not machine state the semantics may set. *Leave pc-relative
forms to the model*: ADDPC and the pc-based loads would lose their semantics.
**Why:** this is exactly what the interpreter can know at each level. After layout, the simulator
answers with addresses.

## D1057. A state's units are listed from bit 0; effects and semantics agree unit by unit
*2026-12-16 · `backends.md` § The semantic vocabulary · implements D991; spec change to its examples' order*

**Decision:** `state_desc(name, bits, units)`, where unit i is bit i, so the 48K's `nzcv` is
`[c, v, z, n]` and A64's is `[v, c, z, n]`. Semantics and effects name `nzcv` whole or `nzcv.z`. A read
of a unit is one bit, and a write of a unit changes only that bit. `verify_sem` compares effects
with semantics atom by atom, where a whole-state name covers every unit. Its messages name the state as
written ("semantics reads state 'fl', which its effects do not say"). A state's declaration is
checked: it has a name with no `.`, 1 to 128 bits, units only if it has as many as bits, and no unit
named twice or left unnamed. An effect naming an undeclared state or unit is refused.
**Alternatives:** *list the units as D991's examples did (`n z c v`)*: that reads well but leaves
the bit positions to a second table.
**Why:** listing from bit 0 makes the order the layout, so a whole-state read and a unit read agree
with no extra data.

## D1058. A target may add its own immediate formats; `HEX` is shared
*2026-12-16 · `backends.md` § Assembly syntax · refines D890*

**Decision:**
- `HEX` joins `hex` as a shared format: `0x` and uppercase digits, as `k48as` writes LUI and COP.
- `TargetDesc.formats` names the formats the target's own printer adds, such as the 48K's `regs`, a
  MOVEM list in braces.
- The syntax and alias checks accept a shared format or one of the target's own. Any other format is
  still refused.

**Alternatives:**
- *Put every target's formats in the shared list*: shared code would name a target's notation.
- *Make MOVEM's mask a list operand*: the encoding holds a mask, and the printer only spells it.

**Why:** the format is a promise the target's printer keeps. Declaring it lets the check stay exact
without the shared member knowing the notation.

## D1059. The 48K's forms: base-pc twins, `nz` and `frame` classes, immediates as `@immediate` fields
*2026-12-16 · `retro-targets.md` § 9, R1*

**Question:** in the offset and indexed forms, base r0 means pc. The auto-modify forms, DBNZ and CAS
refuse r0, and LINK and UNLK also refuse r15. How are these stated?
**Decision:** each form whose base may be pc has a twin form for pc (`KLoadPc`, `KStorePc`,
`KLoadXPc`, `KJalrPc`, `KMovemPc`, `KSwapPc`, `KCasPc`). The twin's encoding fixes the base field to 0,
and its semantics reads `pc`. Three classes over one bank:
- `gpr` holds r0–r15;
- `nz` holds r1–r15, for a base or count that may not be r0;
- `frame` holds r1–r14, for LINK and UNLK.

Each immediate an instruction carries is an `@immediate` field of its op, so a form is an opcode and
its finite parameters (`KAluR(OAdd)`, `KMovem(true, true)`). The 48K has 159 forms with 226 encodings: 159 of 32 bits and 67 of 16.
**Alternatives:** *one form with a class whose r0 the semantics reads as pc*: that is a special case
in the shared evaluator, which the landing review refuses. *A flag operand*: this restates the twin
with a guard.
**Why:** a twin is two short descriptions, and each has a plain meaning. The overlap check keeps
them apart by class (D1053).

## D1060. The 48K's legality between operands is not stated yet; its cases skip the instances it refuses
*2026-12-16 · `retro-targets.md` § 9, R1*

**Question:** a bit field must satisfy `pos + width ≤ 32`, and a MOVEM load with writeback may not list
its base. Neither is a property of one operand's range.
**Decision:** for now, the description states only per-operand ranges. The k48 member's
`k48_legal` says which instances the 48K refuses, and the case generator leaves them out of the table.
The encoder would write either relation's bad instances, and the 48K would raise *illegal
instruction* on them. Selection never produces them because no rule emits them yet. A relational
constraint kind arrives with the first rule that can emit one (R5), and `k48_legal` becomes that kind.
**Alternatives:** *a predicate operand now*: it has no user before selection, and its shape would be
a guess.
**Why:** both relations are recorded and tested (`k48_legality_the_operands_ranges_do_not_say`). The
gap is named, and it closes where it first matters.

## D1061. Which 48K forms the semantics states and which are the machine model's
*2026-12-16 · `retro-targets.md` § 9, R1*

**Decision:** every ALU, immediate, shift, bit-field, multiply and divide, load and store, SWAP, CAS,
Bcc, DBNZ, JAL and JALR form is stated in full:
- the flags are set unit by unit, from `isa.md`'s table;
- a divide by zero is `need(…, "divide by zero")`;
- an alignment check is `need(…, "misaligned")`, made before any write;
- an auto-modify load writes the base before rd, so a load into its own base keeps the loaded value;
- SWAP and CAS are atomic, and CAS always writes, putting the old word back when the compare fails.

The model's are:
- LINK and UNLK, which move r15, the frame pass's register;
- MOVEM, whose transfers are as many as its mask has bits;
- CASE, which loads only for a selector in range, and the vocabulary has no conditional load;
- SYSCALL, BREAK, ERET, WAIT, MFSR, MTSR, XSR and the TLB forms, which touch the privileged state;
- COP.

**Alternatives:** *state MOVEM by unrolling its mask*: one form's semantics would have 16 optional
transfers. *A conditional load step for CASE*: added when the switch role needs CASE's meaning (R9,
D1002).
**Why:** every form the selector will emit before R9 has full semantics. What remains needs either a
loop or the frame's ownership of r15, which the model already has.

## D1062. Rung 2 is a checked-in table written by `k48as`'s own library, and its rows are the tests
*2026-12-16 · `retro-targets.md` § 9, R1 · the shape D1005 asked for*

**Decision:** `k48_cases` makes the cases. For each encoding of each form it builds two base instances
its guards hold of: one with every operand a step in from its ends, and one with every operand at its
lowest. From each base it moves every operand in turn through its boundaries:
- for a register, the class's lowest and highest;
- for a number, both ends of the range this encoding takes, a step in from each, 0, and one step
  either side of 0.

An instance the encoder writes in 16 bits is also tried with `.W`. `tools/k48-oracle`, which is not a
workspace member because its path dependencies reach `~/dev/isa79`, does three things:
- assembles each case with `isa79`'s `assemble`;
- checks that `isa79`'s `format(decode(…))` writes the bytes back as the same text;
- writes `k48/…/tests_table_data.sysl`.

The tests hold the description to every row:
- the table is exactly the cases;
- each case prints as its text and encodes to its bytes;
- each decodes back to its form, encoding and operands;
- every encoding of every form has a row.

**Alternatives:** *run k48as from the tests*: the workspace would then depend on a repository outside
the org. *Hand-written vectors*: they cover what someone thought of.
**Why:** the table is the assembler's own answer, it is reviewable in a diff, and regenerating it is
one command. A description change that moves a byte fails a row.

## D1063. The 48K's templates are `k48as`'s text
*2026-12-16 · `retro-targets.md` § 9, R1 · refines D892 for a target with no MIR text yet*

**Decision:** the 48K's syntax templates are the assembler's spelling: `ADD r1, r2, r3`,
`LW r1, [r2 + 8]`, `BNE .-8`. A branch target is a byte distance from the instruction. `.W` is not in
any template. The case printer adds it, as the assembler's request for the first encoding (D1051).
**Alternatives:** *MIR text first, the assembler's as a dialect*: no 48K MIR exists to print, and
the dialect machinery arrives with the parser.
**Why:** rung 2 is about the assembler's text. When the 48K gets a MIR level (R9), its MIR text can be
this, or a dialect of it.

## D1070. A register's parts are listed on its bank; units are the leaves, and access is per unit
*2026-12-16 · `retro-targets.md` § 9, R2 · implements D993, D162 · shared*

**Question:** how does a description say that Bitty8's D is A:B, and what does shared code derive?
**Decision:** a bank carries `parts`: for a register made of others, its named sub-registers, each a
register of the same bank at bits `lo` up of `bits` bits (`with_parts`, `sub_reg`). A register with no
parts is its own unit; one with parts has the units of its parts, nested, ascending and each once
(`reg_units`). From these come `regs_alias`, `sub_of` and, for an instance, `instance_access`: the
units its register operands read and write and the state units its effects name, a clobber counted as
a write. `depends` is a read-after-write, write-after-read or write-after-write on any unit. The
checks refuse every malformed list (`backends.md` § Register file) and an allocatable register that
holds a reserved unit.
**Alternatives:** *a unit list per register* (LLVM's `RegUnits` as written by TableGen): the
description repeats what the parts already say and can contradict them. *Sub-register indices as a
separate table* (LLVM's `SubRegIndex`): a second namespace for what is a name on a part. *D as a
register of its own*: wrong, writing A changes D.
**Why:** the parts are the one fact; units, aliasing and dependence are derived from them and cannot
disagree. A target whose registers have no parts (A64, the 48K) sees exactly what it saw before.

## D1071. A register field may hold the register less a bias
*2026-12-16 · R2 · extends D1052 to registers · shared*

**Question:** Bitty8's register numbers are A 0, B 1, D 2, X 3, Y 4, and its opcodes hold D, X, Y as
0–2 and X, Y as 0–1. How is that encoded without per-class numberings?
**Decision:** a `bind_part` on a register operand takes the same bias as an immediate's: the field
holds `(r − bias) / scale`. The field-width check now asks, for each register of the class, whether
`r − bias` is non-negative, on the scale and fits, and names the highest that fails. The decoder adds
the bias back and does not sign-extend a register. `class_excludes` reads a biased single field, so an
opcode whose field would name a register outside the class belongs to another form.
**Alternatives:** *a register number per class* (each class numbering its registers from 0): a
register would have several numbers, and aliasing by number would break. *Renumber Bitty8 so the
fields are raw*: two fields disagree (`p` holds D at 0; `q` holds X at 0).
**Why:** one mechanism for every field, the one AVR's `LDI r16–r31` and `MOVW` pairs also need.

## D1072. An operand of a class of one register is implied
*2026-12-16 · R2 · shared*

**Question:** `ADD D, #nn`, `MOV SP, X`, `EXT X` name a register no field holds. Must each be a
fixed operand of a wider class, or not an operand at all?
**Decision:** an operand whose class has exactly one register needs no field and no hole, and the
decoder supplies the register (`implied_reg`). Its template may still print it. Bitty8 has classes
`a`, `b`, `acc16`, `x` and `y` for this.
**Alternatives:** *`fixed(r)` on a wider class*: the same meaning, with a constraint to check where the
class already says it. *Leave such registers out of the operands*: then dependences on them are lost,
which D1070 exists to keep.
**Why:** it is the honest operand: a value lives in that register and nowhere else.

## D1073. Bitty8's stack pointer is state, not a register
*2026-12-16 · R2*

**Decision:** SP is the 16-bit state `sp` with no units. PUSH, POP, CALL, RET, RETI, the `[SP+o]`
modes, `LD SP, #nn`, `ADD SP, #nn` and the two `MOV`s between SP and X read or write it.
**Alternatives:** *a register in a class of its own*: no instruction names SP among its general
operands, the allocator must never take it, and its writes are effects of instructions that do not
mention it.
**Why:** it is machine state like the flags. The frame item (R7, R11) reaches it through roles.

## D1074. Bitty8's registers are one bank, numbered A, B, D, X, Y
*2026-12-16 · R2*

**Decision:** one bank `regs` of registers 0–4: A, B, D (made of A at bits 8–15 and B at 0–7), X, Y.
All five are allocatable and none is reserved; Y is callee-saved (b8cc's ABI, D1003). Classes: `r8`
{A, B}, `a`, `b`, `acc16` {D}, `x`, `y`, `ptr` {X, Y} and `r16` {D, X, Y}. Convention pairs such as
X:D are not classes (D993).
**Alternatives:** *two banks, 8- and 16-bit*: D's parts would cross banks, and nothing is gained.
**Why:** the numbering keeps every field a biased slice of one list (D1071).

## D1075. Bitty8's forms: one per operation and mode, register variants as fields or as forms
*2026-12-16 · R2*

**Decision:** 162 forms. An 8-bit operation in a mode is one form whose register is an `r8` operand
with its one-bit field; the register-to-register forms (`ADD A, B`, `ADD B, A`) are one form per
destination, the other register implied (D1072). A 16-bit load or store is one form per mode over
`r16`. Absolute addresses and `JMP`/`CALL` targets are immediates until R8 brings fixups.
**Alternatives:** *the register in the op enum* for every form: four times the forms, and the
allocator could not choose A or B.
**Why:** the allocator chooses what the hardware lets it choose; what the hardware fixes is fixed.

## D1076. Bitty8's pattern is the instruction read little-endian; a label counts from the instruction
*2026-12-16 · R2 · applies D1050*

**Decision:** a form's pattern is its bytes as one little-endian number, so the opcode is the last
eight characters and an operand byte or word stands before it. A branch's label is its byte distance
from the branch, −126 to 129, held as `t − 2`; the printer writes it from the next instruction, as
`b8as` does (`JNZ -3`).
**Alternatives:** *a big-endian pattern*: the operand word would be byte-swapped in the pattern.
*Labels from the next instruction*: every target would count its own way; D1063 counts from the
instruction.
**Why:** one convention for labels across targets; the printer owns the dialect.

## D1077. Bitty8's printer formats: `hex2`, `hex4`, `sign`
*2026-12-16 · R2 · applies D1058*

**Decision:** the target adds three formats: a byte and a word in upper-case hexadecimal of two and
four digits (`#0x2A`, `[0x0200]`), and a number with its sign always written (`[X+0]`, `[Y-3]`). An
offset from SP is unsigned and plain (`[SP+200]`).
**Why:** they are `b8as`'s spelling, and D1058 put target formats in the target.

## D1078. Rung 2 for Bitty8: a table from `b8as`, and a run of every case from `b8emu`
*2026-12-16 · R2 · applies D1062, D1005*

**Decision:** `b8_cases` makes 916 cases as D1062 does (one encoding per form, so no width). The
non-member `tools/b8-oracle` assembles each with `b8as`'s library, checks `bitty8`'s `format(decode(…))`
gives the same text, and writes the table. It also runs each case but `HLT` and `TRAP` one step in
`b8emu`'s machine from three start states (`b8_start`) over a patterned memory, and writes the
registers, PC, flags and every byte written: 2742 rows. The tests require the description's
semantics, evaluated on a small host that composes D from its parts, to leave the same state.
**Alternatives:** *the table alone*: rung 2 checks bytes and text, not meaning; `verify_sem` checks
semantics against effects, not against the machine.
**Why:** the emulator is a second, independent oracle for the semantics, and it is cheap now.

## D1079. Bitty8's `HLT` and `TRAP` are the model's; `EI` and `DI` set `f.i` alone
*2026-12-16 · R2 · applies D1061*

**Decision:** `HLT` and `TRAP` are `model`: they stop or enter the monitor, which the semantic
vocabulary does not hold. `TRAP` clobbers `f` and `sp`. `EI` and `DI` set `f.i`; the one-instruction
interrupt shadow after `EI` is timing, the machine model's.
**Why:** what the vocabulary cannot state is handed to the model by name, as on the 48K.

## D1080. The pointer-width audit: one bug fixed, the rest recorded
*2026-12-16 · R2 · applies D1006*

**Decision:** `legal/` takes the pointer width from the module everywhere it sizes one (`p_address`,
the generic atomic calls); both now have a test at 16 bits. The audit found a bug: a constant split
into limbs took one 64-bit word per limb, so any limb narrower than 64 bits read past the words; it
now takes the limb's bits (`limb_bits`). `backend/` checks addresses at `addr_bits`. Left to their
items: the frame layout's 16-byte record and 8 bytes per saved register (`frame.sysl`, R7); `ld/`'s
executable path, which is Mach-O's and 64-bit by its format (the small machines link through R8's
flat image, D1132, D1136); `obj/` limits a pointer to 8 bytes, which holds.
**Why:** D1006 asked for each place to be deliberate.

## D1081. `backends.md` § Small and odd targets corrected
*2026-12-16 · R2 · carries out D1007*

**Decision:** the four corrections of D1007, and a fifth: Bitty8's pointers X and Y are 16-bit
registers, not pairs; D alone is a pair.
**Why:** the page described a machine with no 16-bit registers.

## D1090. Placement visits the picked values in the order they are written from
*2026-12-17 · `optimizer.md` § what is built (placement, D345) · fixes a panic D950 exposed*

**Question:** placement worked out each node's earliest point in index order (twice), and its latest
point in reverse index order, which assumes an operand is always older than its user. The loop phase
breaks that: a value it reads as a parameter plus a constant (D950) is a node made after every value
the function had. When an older node read it — the comparison a `loop` carries as a parameter, in
seed 2952 — the younger node was visited before its user had pushed its place down to it, so it was
never placed. Writing the comparison panicked: "graph value 47 is not available where it is used".
**Decision:** placement walks the picked graph once (depth first, operands of each picked node by its
picks) for an order where every value comes after what it is written from. The earliest points follow
that order and the latest points follow it reversed. The "twice" pass is gone.
**Alternatives:** *Renumber the loop phase's nodes* so every operand is older: a union cannot reorder
what is already in the graph, and every table indexed by value would move. *Repeat the passes until
nothing changes*: a fixed point found by repetition, quadratic in the depth of young-into-old chains,
for an order that one walk gives. *Refuse a pick younger than its users in the loop phase*: it would
give up the sharing exactly where a carried value reads the family.
**Why:** placement's correctness rests on visiting users before operands. That is a property of the
picked graph, not of when a node was made, and every later phase that makes nodes (the loop phase,
pinned twins, future rewrites by judgment) can rely on it without care for numbering.

## D1100. The fact transfer functions are written once, over words, and z3 proves that code
*2026-12-17 · `optimizer.md` § Facts; `foundation.md` C4 · carries out D972; supersedes D695's "they hold at every width up to 64" · Decided (Claude, 2026-12-17, D1100)*

**Question:** D972 asks for a solver query per transfer function. Written beside the functions, a
query is a second copy of each one, and a proof of the copy says nothing of the code that runs. How
are the queries kept to the code?
**Decision:** the transfer functions (`opt/transfer.sysl`) are generic over a trait `Word`: the
bit-vector operations a function needs (`and`, `add`, `udiv`, `ult`, `pick`, `zext`, `trunc`, …),
each with SMT-LIB's meaning — wrapping arithmetic, a division by 0 giving all ones, a remainder by
0 the dividend, a shift by the width or more giving 0. Two words implement it: `Cw`, a `u128` and a
width, which is what the compiler runs (`facts.sysl` wraps each function over `Cw` in the shapes the
rest of `opt/` reads); and `Sw` (`smt.sysl`), a term with shared `define-fun`s, which is what z3
reads. One query per transfer function, part (bits, range, soundness), operand widths and result
width says: for all operands whose facts hold where they are not poison, with each of their facts
free, the part made by the code holds of the value the operation's encoding gives. The two words are
held to each other on every operation at the edges of five widths (`tests_fact_solver.sysl`
`the_two_kinds_of_word_agree`, 11,000 checks), and the encodings the queries read are held to the
interpreter (`the_encodings_agree_with_the_interpreter`).
**Alternatives:** *A query written by hand per function*, as D972 sketched: two copies that drift,
and the one proved is not the one run. *Prove only at `i1`–`i4` by exhaustion* (D695): width-generic
code can be wrong at 64 bits only (a carry out of the top bit, a shift amount at the width).
*Generate the transfer functions from the semantics* (as abstract-interpretation synthesis does):
precise for one operation at a time, but the narrowing between bits and ranges, and the poison
modes, are design choices a generator does not make. LLVM's `KnownBits` and `ConstantRange` are
hand-written and tested by enumeration at 4 bits; their bugs have lived at 64.
**Why:** the solver proves the code the compiler runs, so a change to a transfer function changes
its proof, and nothing can be proved that is not run. Writing the code over words that wrap found one
bug: a subtraction's range computed `uhi − ulo` in `u64`, which stopped the compiler on an overflow
where the range was empty (a union of contradicting facts gives one); over words it wraps, and the
result is then thrown away (`opt/tests_transfer.sysl`
`transfer_a_subtraction_from_an_empty_range_does_not_stop`).

## D1101. Facts are used only at the widths their proof is recorded at, as rules are
*2026-12-17 · `optimizer.md` § Facts · D343, D347, D1100 · Decided (Claude, 2026-12-17, D1101)*

**Question:** with the proofs written, how does the compiler use them?
**Decision:** as a rule is (D343). `FACT_WIDTHS` lists the widths the solver tier proves at: 1–8,
13, 16, 32, 64, and 65 and 128, where facts are not kept and a node's soundness is all there is.
`fact_solver(key, part)` records, for each operation (by `op_name`) and the two lemmas the facts are
combined by (`narrow`, a value's bits and range narrowing each other, and `union`), the widest width
of the list each part is proved at, every narrower one with it. Making a node's facts asks
`fact_proved_by` for each part at the widths of its operands and result; a part not proved there is
not made — no known bits, the full range, not known sound. A constant's facts, a slot's, an
`alloca`'s and a global's address facts, and a leaf's soundness are axioms, not transfer functions,
and are kept at every width. A pointer operation is proved as the integer operation on addresses
(D698): `ptr.add` an addition, poison anywhere by a free choice where `inbounds`.
**Alternatives:** *Keep D695's "every width to 64"*: a fact read by a proved rule is an assumption of
its proof. *Prove at every width to 64*: 64 widths times 190 parts, most of it re-proving what the
odd widths and the powers of two already reach. *Gate only bits and ranges*: soundness is the fact a
`trap`-to-`poison` rewrite stands on, and wider nodes have it (65 and 128 are proved).
**Why:** facts and rules are held to one standard, which is D972's aim. A node at 12 bits or 100 bits
says nothing now; that is the price, and a width becomes usable by adding it to the list and proving
it, not by trusting code.

## D1102. A part is recorded at the widest width z3 proves within a minute a check
*2026-12-17 · `opt/facts.sysl` `fact_solver` · D1101 · Decided (Claude, 2026-12-17, D1102)*

**Question:** some proofs do not finish. A product's range, written with corners multiplied at twice
the width, is a multiplier of 128 bits at 64; z3 gives no answer for it within a minute from 13 bits
up. What is recorded?
**Decision:** each part is proved at the widths of `FACT_WIDTHS` from the narrowest, with z3's own
limit of 60 s a check; the record is the last width with every check `unsat`. Fifteen parts stop
short of 128: `mul` in each mode (bits at 8 or 13, range at 8, soundness at 13 or 16), `div.u.poison`'s
range at 13, `rem.u.poison`'s bits and range at 16, and `popcnt`'s range at 32. No check anywhere was
`sat`. The proofs are re-run in the gate (`driver/tests_fact_solver.sysl`, eight tests side by side,
about 800 s of z3 in all, the slowest groups the subtractions' ranges at about 3 s a check).
**Alternatives:** *Record 64 and let the gate time out*: an unproved width in use is what D1101
refuses. *Leave the product's facts unproved at every width*: they are proved at 8, and a
multiplication by a constant still knows its low zeros where a rule turns it into a shift (the
union's facts are what either side says). *Rewrite the product's transfer functions so z3 can prove
them at 64*: possible (a range from the operands' magnitudes, the low zeros as a sum of counts proved
as a lemma at the count's width), and left as its own piece of work.
The gate gives each check five minutes (`FACT_CHECK_LIMIT`, set in the query itself), five times the
minute the record was measured at: the first workspace gate, run beside other jobs, lost two
subtraction ranges at 64 bits to the 60 s limit, which the same checks meet when z3 runs alone.
**Why:** the record states what is known, and the gate proves it again on every run, so the record
cannot drift above what z3 proves; the headroom keeps the machine's load from failing a proof that
holds.

## D1103. A range is checked one bound at a time
*2026-12-17 · `opt/smt.sysl` `fails` · D1100 · Decided (Claude, 2026-12-17, D1103)*

**Question:** a range query denying "the value is within `[ulo, uhi]` and `[slo, shi]`" asks z3 for
a disjunction of four refutations. At 64 bits a subtraction's range got no answer in 60 s.
**Decision:** a range query assumes the value is not poison and the range is known, then checks each
of the four bounds in its own scope: four `check-sat`s, every one `unsat` for a proof. A query's
answers are counted by `fact_checks`. The subtraction's range at 64 bits is proved in about 70 s for
the four.
**Alternatives:** *A tactic of z3's* (`check-sat-using`): tied to one solver's version. *A longer
limit*: it buys the same proof at a cost every gate pays, where splitting is free.
**Why:** the bounds are independent facts, and a SAT solver searching for one counterexample learns
clauses that the other three bounds do not need.

## D1104. The encodings gain the counts, the permutations, and `neg` and `trunc`'s poison modes
*2026-12-17 · `opt/smt.sysl` `encoded` · D347, D1100 · Decided (Claude, 2026-12-17, D1104)*

**Question:** fact queries need every operation that has facts. `clz`, `bswap`, `bitrev`, `rotl`,
`rotr`, `neg.poison.*` and `trunc.poison.*` had no SMT encoding.
**Decision:** each is encoded in `smt.sysl`'s `encoded`, used by the rule tier too: `clz` as a chain
from the top bit, `bswap` (a multiple of 8 bits) and `bitrev` as concatenations, `rotl` and `rotr` by
the amount modulo the width, `neg`'s poison as the overflow of `0 − x`, and `trunc`'s as the
extension of the result differing from the operand. Each is held to the interpreter exhaustively at
1 to 4 bits, and `bswap` at 8 and 16 bits.
**Alternatives:** *Leave those operations' facts unproved*: every count's range is read by rules.
**Why:** one encoding for each operation, shared by both proof tiers and held to the interpreter.

## D1105. A wrong transfer function planted in the gate must be refused
*2026-12-17 · `driver/tests_fact_solver.sysl` · D1100 · Decided (Claude, 2026-12-17, D1105)*

**Question:** a proof that cannot fail proves nothing. How is the tier shown to refuse?
**Decision:** eighteen transfer functions broken on purpose stand in for the real ones — `and`'s
bits by `or`'s rule, an addition without carries, ranges one short, a product's signed range from
two corners, a sound division by a divisor that may be 0, `ptr.add.inbounds` sound, and more — and
each must be refused (`sat`) at 8 or 16 bits and at 32 or 64, or at the widest width its part is
recorded at below 32. The real function in the same place must be `unsat`.
**Alternatives:** *Mutate the source and re-run z3 each time*: the planted functions are the same
mutation, kept as a test that runs every time.
**Why:** each is a class of bug LLVM's facts have had; the tier is shown to catch every one.

## D1130. The small machines' formats are one reader and one writer, driven by a format value
*2026-12-17 · `retro-targets.md` § 9, R8 · `toolchain.md` § Small machines' formats*

**Decision:** `.b8o`/`.b8a` and `.k48o`/`.k48a` are one layout at two field widths: a header, sections,
symbols, relocations and a string table. `obj/small.sysl` reads and writes both through a
`SmallFormat` value. The value holds the magic, the field width, the section-index width, whether a
section has an alignment byte and its limit, whether a weak import exists, the kind that is never
placed (Bitty8's `debug`), the relocation codes with their kinds and biases (D1133), and the target the
objects are for. What the reader takes in follows the projects' own readers:
- a section of the unplaced kind is left out, and the section indices after it close up;
- an undefined local symbol is refused by both formats;
- each section's relocations are kept with their section.

The writer writes relocations grouped by section, in section order. A file that lists them in another
order reads, and writes back in section order.
**Alternatives:** *a reader and writer per format*: two copies of one layout, which would drift apart.
*Keep the file's relocation order*: the model holds a relocation with its section, as every other
format EMIT reads does. Keeping a file-wide order would add a field no linker reads.
**Why:** a third small machine is one more value, not one more module. The order rule is what both
projects' assemblers write; the byte-identical tests hold the writer to it.

## D1131. An absolute symbol is a definition of its own: `DfAbs(value)`
*2026-12-17 · `retro-targets.md` § 9, R8*

**Decision:** `Def` gains `DfAbs(value)`, a symbol that is a number and lies in no section. Both small
machines' formats have it (section `0xFE`/`0xFFFE`), and so does a memory map's `symbol NAME = VALUE`.
EMIT's own format stores it as definition kind 3, with a value and no size. A thread-local symbol is
never absolute. The Mach-O writer and the Mach-O linker refuse it by name: macOS executables have no
use for it, and writing `N_ABS` symbols nobody tested would be a promise. The dumper shows `a`/`A`/`W`.
**Alternatives:** *an absolute symbol as a section symbol in a pseudo-section*: every walk over
sections would need to skip it. *Keep absolutes in the small formats' readers only*: the flat linker
would then need a second model.
**Why:** an absolute is a kind of definition, like common. Making it a case of `Def` makes every
`match` over definitions face it, so none can forget it.

## D1132. A relocation's value wraps at the target's address width
*2026-12-17 · `retro-targets.md` § 9, R8 · refines D565*

**Decision:** `apply_how` takes the target's pointer width. Before a formula's range check, the value
`S + A − P` (or `S + A`) is wrapped to that many bits: read signed, except for an unsigned check. A
section's end address wraps the same way, so `__S_end` of a placement ending at the top of the space
is 0. On AArch64 the width is 64 bits, and nothing changes.
**Alternatives:** *check the unwrapped value*: a branch across the top of memory would be refused,
though the machine's program counter wraps and the branch works.
**Why:** both machines' PCs wrap: `bitty8/emu` adds with `+%=`, and the 48K's `k48ld` relocates with
`+%`/`-%`. The value a relocation stands for is the machine's arithmetic. `b8ld` now writes a REL8
across the top of memory too (bitty8 8345dde), and the oracle case `wrap` matches byte for byte.

## D1133. A small format's relocation carries a bias
*2026-12-17 · `retro-targets.md` § 9, R8 · keeps D565's six formulas*

**Decision:** `SmallReloc(code, kind, bias)` maps a file's relocation code to a target kind, and the
bias is added to the addend on reading and taken off on writing. Bitty8's REL8 is `S + A − (P + 1)`:
it becomes the plain PC-relative formula `S + A − P` with the addend lowered by 1. All of § 6's
relocations then fit D565's formulas unchanged: ABS16, LO8 and HI8 are absolute fields; ABS32, HI21
and LO11 are absolute fields; PCHI21 and PCLO11 are page-relative pairs; PCREL17 and B21 are signed
PC-relative fields, and B21 is scaled by 2.
**Alternatives:** *a seventh formula, "PC-relative from the next byte"*: it would serve one
relocation of one machine. *Change the 8-bit field's `at` to the next byte*: that patches the wrong
byte.
**Why:** a constant offset from P is what an addend is for. The format keeps its meaning, and the
model keeps its six formulas.

## D1134. A memory map is the projects' shared text, parsed into a model
*2026-12-17 · `retro-targets.md` § 9, R8 · `toolchain.md` § Flat images*

**Decision:** `ld/memmap.sysl` reads the map language both projects' linkers read: `region NAME START
SIZE [phys PADDR]`, `place SECTION REGION [load REGION]`, `place SECTION at ADDRESS`, `symbol NAME =
VALUE`, with `;` comments. It is read into a `MemMap` value that is checked as it is read:
- a region is not empty, ends inside the address space, overlaps no other, and its `phys` range
  stays under physical memory;
- a section is placed once, in a region declared above;
- a symbol is defined once and fits an address.

The address space and the physical top are parameters, not constants.
**Alternatives:** *a map language of EMIT's own*: maps written for `b8ld` and `k48ld` would not carry
over. *An API instead of text*: a map is something users write.
**Why:** a user of either machine already writes this. One parser for both, given the machine's two
sizes, is the same choice as D1130. EMIT refuses an empty region for Bitty8 as well; `b8ld` accepts
one.

## D1135. What differs between the small machines' linkers is a `FlatRules` value
*2026-12-17 · `retro-targets.md` § 9, R8*

**Decision:** `FlatRules` states what a machine's linker does that another's does not:
- whether each placement gets `__S_start`/`__S_end`;
- the symbols defined from a placement (start, end, size or load address of a section), and which
  the symbol file lists;
- the names given the heap's start;
- whether the archive sweep repeats until nothing is added;
- what the image spans by default;
- what the symbol file leaves out;
- the top of physical memory;
- the default map.

`bitty8_rules()` and `k48_rules()` are the two values. `flat_rules_for(target name)` finds them.
**Alternatives:** *a linker per machine*: two copies of resolution, placement and relocation.
*Options on the command line*: a user would have to know each machine's convention to get its image.
**Why:** the oracle tests show that these settings are the whole difference. Everything else is one
algorithm.

## D1136. The flat link: objects first, archives swept, placements as `k48ld` lays them, the image a span
*2026-12-17 · `retro-targets.md` § 9, R8*

**Decision:** `link_flat` takes objects and archives, a target, rules, a map and options.
1. Every object loads first, in order, wherever it sits among the archives.
2. An archive gives up members for symbols still wanted. Within one archive the sweep repeats until
   nothing is added. Across archives, the sweep repeats only with `rescan` (the 48K).
3. Undefined imports, duplicate globals, a global the linker or the map also defines, a common symbol
   and a wrong target are refused, each with every place it occurs.
4. Each section goes to its own placement, or else to its kind's. A placement starts at its region's
   cursor, aligned to its largest input alignment; each input is aligned to its own alignment. Zero
   sections take run addresses and store nothing.
5. The image spans the stored bytes (`SpStored`), the stored bytes from a given physical base
   (`SpFrom`), or the rules' default (all 64 KB for Bitty8). The entry's section goes first in its
   placement, and the entry must be the image's first byte.

**Alternatives:** *`b8ld`'s former placement*: it stored a non-zero section that follows a zero one in
the same placement at an address the zero section's size below where it runs. *Always rescan*:
Bitty8's archives would then pull members `b8ld` does not.
**Why:** the byte-identical tests hold EMIT to both linkers on every case. EMIT stores each byte where
its section runs, as the Bitty8 spec's placement rule says; `b8ld` was fixed to the same in bitty8
8345dde, and the oracle case `bss-first` matches byte for byte.

## D1137. The map file is `k48ld`'s, at the target's address width
*2026-12-17 · `retro-targets.md` § 9, R8*

**Decision:** `flat_map_text` writes `k48ld`'s map layout for both machines:
- the image's base and size, and the entry;
- each region's use;
- each output section with its region, load region and stored address, then its inputs;
- each member pulled, with the symbol it was pulled for and who wanted it.

Every number is `0x` hex as wide as an address: 8 digits on the 48K, 4 on Bitty8. For the 48K the text
is `k48ld`'s byte for byte, which the oracle tests check.
**Alternatives:** *`b8ld`'s map for Bitty8*: it says less (no load regions, no pulls), and a second
writer would be a second format to keep.
**Why:** one map format answers the same questions for both machines. The Bitty8 difference is a
listing format, not an output a program or loader reads.

## D1138. `emit-ld` links a flat image when its first input is a small machine's
*2026-12-17 · `retro-targets.md` § 9, R8 · `toolchain.md` § The linker*

**Decision:** the first operand's magic chooses the mode. A `.b8o`/`.b8a`/`.k48o`/`.k48a` file means a
flat link: `-T map`, `--base ADDR` or `--stored`, `-e SYMBOL` (none by default), and `-o` (`a.bin` by
default). It writes the image, plus `.map` and `.sym` files named as `k48ld` names them (`.bin`
replaced, or appended). The two modes' options are refused across modes, and so are inputs of another
machine or format.
**Alternatives:** *a separate `emit-ld-flat` command*: a second tool for one decision the input
already makes. *A `--target` option*: the objects already say their target.
**Why:** the objects carry the answer, as with D1130's magic.

## D1139. A small archive's index lists every defined global, absolute ones included
*2026-12-17 · `retro-targets.md` § 9, R8*

**Decision:** `small_archive_of(format, members)` builds an archive's index from its members. Each
member is read, and each strong global it defines, section-relative or absolute, is listed, in member
order and then symbol order. A weak import is never listed. Two members with one name are refused.
`read_small_archive` checks that the index names real members and that the string table holds every
name.
**Alternatives:** *index only section-relative globals*: an absolute global could then never pull its
member, though both projects' archivers list it.
**Why:** this is the index both projects' archivers write, so EMIT's archives are their bytes (the
oracle tests' round trips).

## D1150. A judgment is one record: kind, premise, values, place
*2026-12-17 · `optimizer.md` § Correctness · builds D971 · Decided (Claude, 2026-12-17, D1150)*

**Question:** D971 asks every rewrite that is no rule of the table to record what it relied on. What
does the record hold, and how does a scoped query say which truth answered it?
**Decision:** one `Claim` (`opt/judge.sysl`) for every kind: the kind (recurrence, share, exit,
known, untrap, unfreeze, constant, settled), the premise kind (truth, facts, access, fold, scope,
recurrence, exit, class, use) with the index of the entry it names, the union it made, the old and
new values, the loop or block and position where it holds, the operation, and one number. The scoped
queries that answered only yes or no now say which premise answered: `premise_at` and `known_cmp`
return a `Premise`, `condition_at` returns the value with its premise, `truth_entry` and
`accessed_entry` return the index of the entry that held. The session prints its judgments as text
(`claims()`), one line each, for the tests.
**Alternatives:** *A record type per kind*: eight tables, eight audit loops and eight text forms for
what is the same shape. *Recording the fact itself* (a copy of the range or known bits): the facts
of a value do not change after it is made, so its index is the fact; a copy would only drift.
**Why:** the audit can only check a premise it can name. A boolean query that says "it holds" gives
the audit nothing to take back to the table it came from.

## D1151. The loop unions are audited by the recurrence recorded and the steps elaboration writes
*2026-12-17 · `optimizer.md` § (c) Loops · replaces the re-derivation of D405's audit · Decided (Claude, 2026-12-17, D1151)*

**Question:** the audit of `RULE_REC` and `RULE_EXIT` unions re-ran the loop phase's own code
(`loop_union_error`) to see if it got the same answer. Code that re-derives with the same functions
cannot find their bugs. What does the audit check instead?
**Decision:** each union is taken against its judgment and what the session will write. A recurrence
union: the parameter's entry (start, step, loop) is the recurrence the judgment names, the parameter
stands at the loop's head, and the step the samples apply (`steps`) and the value carried round
(`carried`) are the recurrence's. A share: the value is the shared parameter plus the recorded
constant, both in the same loop with the same step, and the starts differ by it when both are
constants. An exit: the moved entry is the judgment's, the test is the newest refinement of the
comparison made, the parameter is a recurrence of the exit's loop with a nonzero constant step, the
comparison is `eq`/`ne` of the parameter against start plus trip count times step (by node or, once
folded, by number), the width holds every arrival up to the most the exit allows without wrapping,
and the parameter is never poison where the test stands (D1152). `loop_union_error` is gone.
**Alternatives:** *Keep re-deriving*, as before: it checks that the code is deterministic, nothing more.
*A z3 induction query per loop*: right eventually (D971), but it needs these records to state.
**Why:** an audit is worth what it checks independently of the code under audit. These checks read
only the records and the graph.

## D1152. An exit test moves only to a value never poison where the test stands
*2026-12-17 · `optimizer.md` § (c) Loops · fixes a miscompile found by D971's checks · Decided (Claude, 2026-12-17, D1152)*

**Question:** moving an exit test (D405, the counterpart of LLVM's LFTR) replaces `cmp %i, %n` with
`cmp %v, %last` on another parameter `%v`. If `%v` may be poison where `%i` is not — `%v = add.wrap
%i, %n` with `%n` poison, or a pointer start that nothing has accessed — the new test branches on
poison where the program as written did not: undefined behaviour introduced. The sampled audit of
exit unions found it: MATRIX's fill loop moved its test onto `%i + %n`. LLVM's LFTR has had this
very bug (it now inserts a `freeze`).
**Decision:** a test moves to `%v` only when `%v` is never poison at the exit: its value is sound,
or it steps by a wrapping add (or a non-inbounds `ptr.add`) from a sound start, or a load or store
through it (or a value it poisons) has happened before the test. A parameter the phase adds steps by
a wrapping add, so it needs only a sound start. The audit checks the same condition from the records
(`never_poison_at_exit`). The exit samples take arrivals 0 to 3, compare the two tests only on an
arrival the sample's trip count reaches, and only where the truths and accesses in force at the
exit's branch hold on the sample. **Output change at -O1:** MATRIX's fill loop keeps `%i` and its
`cmp.sge %i2, i32 16`.
**Alternatives:** *Insert a `freeze`* as LLVM does: it costs an operation in the loop and hides
the question instead of answering it, and a freeze makes the value unknown to every fact after it.
*Move only to values with no poison flags at all*: refuses the common pointer walk, which an access
in the body already makes safe.
**Why:** a moved test must be a refinement, and a branch on poison is not one.

## D1153. A settled branch records its side and what read its condition
*2026-12-17 · `optimizer.md` § Correctness · builds D971 for D750 · Decided (Claude, 2026-12-17, D1153)*

**Question:** a branch is settled when its condition is a constant in its class, or when a use-site
judgment reads it as one (D750). Which is the premise, and what is checked?
**Decision:** the branch records the side, the condition's class value and the constant read, with
premise `class` (the class's value is the constant) or `use` (the operand is in `settled_args`, and a
`constant` judgment stands for it). The audit checks the branch's found side is the recorded one and
that the constant selects that side (`if`/`br.if`: nonzero takes side 0; `switch`: the case that
matches, else the default). The samples check the side the condition takes where the truths in force
hold.
**Alternatives:** *Leave settled branches to the audit of the use they read*: a branch settled by
its class has no use judgment, and the side chosen is a second decision a wrong `switch` index can
get wrong alone.
**Why:** settling a branch deletes code; it is the rewrite with the largest effect per decision.

## D1154. A checked compile keeps the sessions of its earlier rounds and audits them
*2026-12-17 · `optimizer.md` § Correctness · fixes a gap D971's checks found · Decided (Claude, 2026-12-17, D1154)*

**Question:** `session_in` runs rounds: a round that settles branches rebuilds the function and
starts a new session, and the old one was dropped. Every judgment and every union of an earlier
round was never audited. What is kept?
**Decision:** when the compile is checked (`pm.audit`), each earlier round's session is kept in the
last one's `before`, and `audit` and `consistent` check each in turn, prefixing a finding with
`round N:`. An unchecked compile keeps none.
**Alternatives:** *Audit each round as it ends*: the pass manager audits once per function, and a
round's findings would need their own path out. *Keep only the judgments*: the audit of a judgment
reads the graph it was made in.
**Why:** a check that sees only the last round sees least of what settled branches did.

## D1155. A rewrite of a judged kind with no judgment is refused, and judgments are audited before rules
*2026-12-17 · `optimizer.md` § Correctness · builds D971 · Decided (Claude, 2026-12-17, D1155)*

**Question:** how is a rewrite that forgot to record found, and in which order does the audit look?
**Decision:** the audit lists every place a judged rewrite shows in the result: each union by a
judged rule, each `freeze` dropped while its value is its operand's, each trapping operation whose
result is no longer a plain value, each operand in `settled_args`, each newly settled branch. Each
must have a judgment of its kind there; otherwise "… with no judgment" names it. The judgments are
audited after the graph's shape and before the rules: a wrong judgment makes the rules that rest on
its value disagree too, and the judgment is the cause to name.
**Alternatives:** *Count judgments against rewrites*: a missing one and an extra one cancel.
**Why:** the standard is "proved rule or checked judgment" with no third case (D971).

## D1156. Class consistency samples each judgment where its premise holds
*2026-12-17 · `optimizer.md` § Correctness · builds D971 · Decided (Claude, 2026-12-17, D1156)*

**Question:** on which samples does a scoped rewrite have to agree with what it replaced?
**Decision:** a judgment holds at a place, so a sample tests it only where every truth in force there
holds on the sample and every pointer accessed before it is known, not poison and not null. A
use-site constant must equal its condition's value; a dropped `freeze` must not be of poison; an
operation made poison must not trap on non-poison operands; a settled branch's condition must take
the side settled; an exit union is compared on the arrivals the sample's trip count reaches
(D1152). Class consistency no longer skips `RULE_EXIT`: the exit judgments are sampled in its place.
**Alternatives:** *Sample every judgment on every sample*: a scoped rewrite is wrong outside its
scope by design, and every sample outside it would be a false refutation.
**Why:** the sample is the test of the premise as much as of the rewrite: a rewrite right where its
premise holds and a premise that holds where it is used are the two halves of being right.

## D1157. The audit's arithmetic on a judgment is modulo the value's width
*2026-12-17 · `optimizer.md` § Correctness · from D971's checked campaign · Decided (Claude, 2026-12-17, D1157)*

**Question:** the checked `-O1` campaign (seeds 0–19,999) refused three programs, none a miscompile.
Seeds 4556 and 16183 shared an `i7` and an `i5` parameter as another plus a constant the loop phase
works out as a 64-bit difference (-65 for an `i7` 63), and the audit compared the two as 64-bit
numbers. Seed 2692 left a loop after no trips, so the test moved to a pointer compares it with its own
start, `@g0`, a constant the audit could not turn into a number. Which side moves?
**Decision:** the audit does. A share's constant and a start difference are compared modulo 2 to the
width of the value, as the operation computes them; an exit with no distance (no trips, or a step that
wraps to 0) only needs the test's far side to be the start itself, whatever it is. A recurrence whose
loop is not in the function is refused by its message rather than by an index out of range.
**Alternatives:** *Make the loop phase record `k` reduced to the width*: the phase's `k` is also used
for costs and offsets, where a 64-bit number is what is meant; the audit is the one reading it as an
operand.
**Why:** a judgment states what an operation computes, and the operations are modular. A check that
is stricter than the semantics refuses correct programs, and a refusal in a checked compile stops it.
**Note (2026-12-17, D1438):** the campaign's 1,004 "choice" seeds were set aside by the oracle, not
compared; from D1438 they are compared as sets (counts in `foundation.md` item 10).

## D1170. A target hands the stage pipeline its stages through `Stages: Target`
*2026-12-17 · `foundation.md` § 3 (C8), § 5 item 7; applies D129, D973 · Decided (Claude, 2026-12-17, D1170)*

**Question:** D973 moves the stage sequence (input, optimise, legalise, flatten, select, allocate,
frame) and each stage's checkers into `backend/`, generic over `T: Target`. The sequence needs five
things only the target knows: its legal table, the selector from flat IR to its level, the verifier of
that level, the cost of an address the optimiser is told of, and the rules final code owes beyond the
shared checkers (the frame's offsets and saves, for A64). A64 also refuses an integer wider than 64
bits at a `cc c` boundary before legalisation. How does the target hand these over?
**Decision:** a second trait, `Stages: Target`, in `backend/pipeline.sysl`: `legal_table`,
`address_costs`, `select_all`, `verify_func`, `final_check`, and `boundary_check` with a default that
accepts everything. The pipeline is `pipeline_compile[T: Stages]` and `pipeline_final[T: Stages]`,
and `Checks[T: Stages]` carries the hook, whose module type is `MModule[T::L]`. A64's `compile_with`,
`final_with`, `checked`, `unchecked`, `stage_errors` and `Checks` remain as one-line instances over
`A64T`, so no caller outside `a64/` changes except in where it imports `Stage` and its variants from.
**Alternatives:** *Add the members to `Target`*: every impl, test targets included, would gain six
members it never uses, and `Target` is the trait the description work (C16) is shrinking, not
growing. *A struct of closures handed to the pipeline*: it dispatches through a table, which D129
rules out for a pass that can be specialised, and a target would build one per call. *A runtime
`Backend` object*: that is the seam for the driver (D186); the passes inside it are monomorphised.
**Why:** a supertrait keeps `Target` as the register file and ABI facts the allocator and the frame
pass read, and puts the stage hooks beside the pipeline that calls them. A pass over `T: Stages` is
specialised per target, as the allocator is. A second target implements six members and calls the
same code; the test of it is `backend/tests_pipeline.sysl`, which drives the pipeline over a target
with its own level, legal table and selector, none of them AArch64's.

## D1171. The module containers are generic over the level; A64 keeps its names as aliases
*2026-12-17 · `foundation.md` § 3 (C8); applies D129 · Decided (Claude, 2026-12-17, D1171)*

**Question:** the pipeline passes a module's functions from stage to stage: `MirModule` (selected),
`AllocModule` (with registers), `FinalModule` (with frames). They were A64 structs holding `&MFunc`.
**Decision:** they are `MModule[L: Level]`, `AllocatedModule[L: Level]` and `FramedModule[L: Level]`
in `backend/`, and A64 declares `type MirModule = MModule[A64]`, `type AllocModule =
AllocatedModule[A64]`, `type FinalModule = FramedModule[A64]`. The allocation of a module's
functions (`allocate_funcs`) and the framing of them (`frame_funcs`, with the callee-saved registers a
function holds, from `keeps_across_calls`, over every bank of the target) are generic too; A64's
`allocate_module`, `finalize_module` and `callee_keeps` are one-line instances.
**Alternatives:** *Keep the structs in `a64/` and convert at the boundary*: a copy of every function
list per stage. *Rename every use in `a64/`*: churn across the member's printer, interpreter and tests that changes
nothing.
**Why:** an alias is another name for the same type, and a constructor called through it builds the
same struct (probed), so A64's tests, printer and interpreter read as before. `keeps_across_calls`
asks the target's banks instead of naming `BANK_G` and `BANK_F`; the two agree for A64.

## D1172. `aarch64_table()` is A64's; `legal/` keeps the type, and a test holds the layering
*2026-12-17 · `foundation.md` § 3 (C14), § 5 item 7; applies D129, D973 · Decided (Claude, 2026-12-17, D1172)*

**Question:** `legal/table.sysl` held AArch64's table, and about thirty `legal/` tests used it.
`legal` cannot depend on `a64`, which depends on it. What do those tests run on, and what stops a
shared member naming a target again?
**Decision:** `aarch64_table()` is in `a64/table.sysl`, with the tests of its values
(`a64/tests_table.sysl`). `legal/`'s tests run on `wide64_table()` in `legal/tests_support.sysl`: the
same data, named `wide64`, shaped like a 64-bit machine's table and belonging to none. The layering
is a test, `driver/tests_layering.sysl`: no manifest of `ir`, `interp`, `opt`, `legal`, `backend` or
`obj` declares `a64`, `k48` or `b8` as a dependency, and no source file of them names a module
`sh.sysl.emit.<target>`. The scan is textual and skips comment lines, and its own checks run on
strings both ways (a hit, and the near misses `a64x` and a comment). Comments in shared members that
say "on AArch64" as an example are reworded in `legal/`; the ones in `opt/`, `ir/` and `interp/` are
other jobs' files and are left. `backend.sysl`'s `Aarch64` is a variant of the architecture a
`Backend` reports (D129 (4)): data a driver reads, not an import, and the test does not forbid it.
**Alternatives:** *Move the `legal/` tests into `a64/`*: they test the legalisation pass, which is
`legal`'s, and A64's table is only one instance of it. *Make the table a test-only dependency from
`legal` on `a64`*: a cycle. *Scan comments too*: the examples they give are true documentation, and a
rule that rewrites them all is a rule about prose.
**Why:** a shared member's tests must stand on the shared member alone, as the toy target's do. A
fixture that is not a target's table cannot pass because of a target's quirk.

## D1180. Implicit state operands are derived from a form's effects, never stored
*2026-12-17 · `retro-targets.md` § 2.1, R4 · `mir.md` § SSA in MIR · implements D992*

**Question:** D992 makes each instruction define and use its state units as implicit operands. Are
they held in the operand pool, as LLVM's implicit-def and implicit-use operands are, or derived?
**Decision:** derived, on demand, from the form's effects (`state_ops_of`, `backend/state.sysl`; a
target answers them through `Target.state_ops`). A unit an `EfReads` names is a use; one an `EfSets`
names is a definition; one only an `EfClobbers` names is the definition of a dead value. A whole state
stands for each of its units, and a name the target does not declare adds nothing. A use reads the
value of the nearest operation before it that **sets** the unit, on every path, so a use's value is as
definite as an explicit operand's: only a set makes a new value, and a clobber makes none. Nothing is
printed and nothing is added to the operand pool, so A64's MIR and its text do not change. A64 derives
each form's operands once per thread (`op_state`).
**Alternatives:** *Stored operands*: every pass that copies, prints or rewrites an instruction must
carry them, and they drift from the description. LLVM's dead flags on `EFLAGS` defs go stale, and
its machine verifier finds out afterwards. *Derived from the semantics*: the semantics has no word
for "unspecified", and `verify_sem` already holds effects and semantics equal unit by unit (D1057).
**Why:** there is one source of truth, and a change to a description changes every pass's view of
it. The one thing a stored operand could say that a derived one cannot is "read the older value across
a newer set". With one register per unit, no machine can do that.

## D1181. A state declared `entry` is defined when a function starts
*2026-12-17 · `backends.md` § The semantic vocabulary · `retro-targets.md` R4*

**Question:** A64 reads `fpcr` and `fpsr`, and Bitty8 reads `sp`, with nothing before setting them.
The flags, by contrast, are undefined when a function starts. How does the rule tell them apart?
**Decision:** `StateDesc.entry` (`entry_state(name, bits, units)`) declares a state whose every unit
the function's entry defines. Any other state is undefined until an operation sets it. A64's `fpcr`
and `fpsr` and Bitty8's `sp` are entry states, while `nzcv` and Bitty8's `f` are not.
**Alternatives:** *Per unit*: Bitty8's `f.i`, the interrupt enable, persists across functions, but
only `PUSH F` (the save role, which needs no setter) and `RETI` read it. The flag moves to units
when a form reads `f.i` alone. *Entry states outside the rule*: then a clobber of `sp` or `fpcr`
would go unchecked.
**Why:** a function receives such a state as it receives a parameter. Its value is defined but
unknown, and the rule treats it so.

## D1182. The verifier checks liveness of state values, at two strengths
*2026-12-17 · `mir.md` § SSA in MIR, § The verifier, for MIR · supersedes the flags rule of D118*

**Decision:** `stateFaults[T](f, allocated)` refuses a use of a unit that does not find a value:
- nothing sets the unit before the use on some path: "reads f.c, which nothing before it sets";
- a value comes into the block, and a clobber in a predecessor, or in a block before one, stands
  after its setter: "reads f.c, live into ^b, but the `mul` in ^p clobbers it";
- once allocated, a clobber stands between the setter and the use in one block: "reads f.c, but the
  `mul` before it clobbers it"; or a call does: "reads nzcv across the call `bl`, which destroys it".

Before allocation, that last case is accepted when the setter is in the use's block, because the
allocator repairs it (D1184). A value that comes from a predecessor and is clobbered in the use's
block cannot be repaired, so both stages refuse it. The units of one state that fail alike are one
fault, named by the state where they are all of it ("reads nzcv"). A save role's read copies the
state as it is, so it needs no setter. A predecessor no path reaches does not count. At a join the
worst reach wins: nothing over a clobber over a set, and of two clobbers, the earlier operation. That
is a join of a finite lattice, so the iteration ends. A64's `verify_mir` runs the rule once the
skeleton's checks pass. The allocated stage's checker (`backend/check.sysl`) runs it after
allocation and after the frame pass.
**Alternatives:** *Keep adjacency for A64*: two rules, one of which is a special case of the
other. *Refuse a clobber between setter and use before allocation too*: then nothing but the
allocator's own code could ever need a repair, and a later scheduler or code motion would have to
run selection again.
**Why:** adjacency is the case in which every state value lives for one instruction. Liveness is the
general rule, and it admits Bitty8's carry chains and sticky-Z compares.

## D1183. The state roles save a state into a register value and restore it from one
*2026-12-17 · `backends.md` § Roles and the closed set of hooks · `retro-targets.md` § 2.1*

**Decision:** `TargetDesc.state_roles` holds `StateRole(state, save, restore)`. The save has one
result and no operand and reads every unit of the state. The restore has one operand and no result
and sets every unit. There is one role for each whole, declared state. `verify_target` refuses each
defect:
- "state 'f' has more than one role";
- "the role of state 'q' names a state the target does not declare";
- "… names a unit; a role keeps a whole state";
- "the save of state 'f', form 'X', has 1 result and 2 operands; a save has one result and no
  operand", and the restore's counterpart;
- "… does not read every unit of it" and "… does not set every unit of it".

The shared passes ask through `Target.save_state(s)`, which answers the operation and the type of its
result, and `Target.restore_state(s)`. Both default to `None`. A64 fills neither: its compares are
always recomputable. The toy target of `backend/tests_state.sysl` fills both.
**Alternatives:** *A role through a spill slot*, as spill and reload are: A64 would still need two
instructions each way. Through a value, the allocator spills the saved copy like any other value, so
a state value itself is never spilled. *A bracketing pair with no value*, which is exactly Bitty8's
`PUSH F` / `POP F`: the stack pointer moves between the two, and every stack-relative operand between
them (a reload, say) would have to know. Bitty8 fills the roles with pseudo pairs through a register
when its selection lands. If that is too costly, a stack form of the role is decided then.
**Why:** a value is what the allocator already knows how to keep.

## D1184. The allocator keeps a state value across a clobber in its block: recompute, else save, else refuse
*2026-12-17 · `mir.md` § SSA in MIR · `retro-targets.md` R4 · implements D992 with D276*

**Decision:** `repairState`, which runs before anything else in `allocate`, takes the first use in
block order whose setter is in its block with a clobber between. It recomputes the setter just
before the use when the setter has no effects, reads no state, and each unit it writes either already
holds its value or is read by nothing after. Otherwise it brackets the first clobber with the
state's save and restore, when the target fills the roles and no unit of the state the clobber sets
is read after it. Otherwise it refuses the function, giving both reasons: "@t: ^entry: `selc` reads
f.c across the `mul` that clobbers it; the `adc` that sets it reads state, and the target cannot
save state 'f'". Each step mends one use and breaks none, so the walk ends. A restore is itself
recomputable from the saved value, so a second clobber costs one instruction. Recomputing comes
before saving because it is one instruction against two and a register. The copy's register results
are new, dead values. The setter is an instruction, not D276's IR recipe: the instruction is the
recipe at this level.
**Open, recorded:** (1) A value live across a block boundary with a clobber on the way is refused,
not repaired. The trigger to repair it is a selection that makes one. (2) Code the allocator inserts
must not write a unit a value lives in, and the allocated stage's checker holds it to that. A64's and
the toy's copies, spills and reloads write no state, but Bitty8's `LD` sets N, Z and V. The trigger is
Bitty8's selection: reloads then count as clobbers, which this pass must see after spill placement.
**Alternatives:** *Repair after the fact*, as LLVM's `X86FlagsCopyLowering` copies `EFLAGS` through
`SETcc` and tests again: a second pass to undo the first's mistake. *Spill the flags*: slow on every
machine, and D992 forbids it. *Fuse every setter with its reader*, as Cranelift does: Bitty8's chains
cannot be expressed.
**Why:** each answer is the cheapest that is correct, and a refusal names the fact that would have
to change.

## D1185. A64's flags are state values; `FlagUse` is retired and the output does not change
*2026-12-17 · `mir.md` § The MIR data model · `a64/describe.sysl`, `a64/level.sysl`, `a64/target.sysl`*

**Decision:** A64's typing rule (`ARule`) no longer carries the flags. `A64T.states()` is
`a64_states()`, and `A64T.state_ops` is the description's derivation. The verifier's messages are the
shared ones, so "reads the flags, but nothing before it in ^entry sets them" becomes "reads nzcv,
which nothing before it sets". A predecessor's flags now reach a block. The old rule refused that, and
selection never makes it, since it puts every reader beside its setter. A compare that a call parts
from its reader is recomputed after the call (`a64/tests_level.sysl`). The fifteen benchmark programs
and cmit's eight C test files, at `-O0` and `-O1`, compile to the same object bytes as before the
change.
**Alternatives:** *Keep `FlagUse` beside the state operands*: two statements of one fact.
**Why:** A64 is the first user of the general rule, and its unchanged bytes are the evidence that the
general rule costs it nothing.

## D1200. A row is instructions, routines, an expansion and steps; a width takes the narrowest way
*2026-12-17 · `mir.md` § Legalisation; `retro-targets.md` § 2.6 · `legal/…/table.sysl` · builds D997*

**Question:** what exactly is a row, and which of its ways does a width take?
**Decision:** a `Row` holds a family, the widths an instruction covers, its routines by ascending width
(each a name per operation of the family, in the family's order, and a convention's name), whether an
expansion covers what neither does, and, for a shift by a constant, its steps. `choose(f, n)` takes
the narrowest instruction or routine at least `n` bits wide (a float family only its own format), an
instruction where an instruction and a routine are equally wide; failing both, the expansion when the
row has one; else nothing. A family with no row is done by nothing, so a target states every family
it can do.
**Alternatives:** *A cost per way, chosen by the cheapest* (LLVM's `TargetLowering` mixes
`setOperationAction` with cost hooks): the costs are not known before selection, and a narrower way
is never dearer on any machine in view. *An instruction only at exactly the width*: a byte's `mul`
on a 32-bit machine is the word's `mul`, which the row says once.
**Why:** one ordered rule with no target code reproduces every choice A64, Bitty8 and the 48K need,
and `ways_text` prints what it chose for each width so a table's tests read as its documentation.

## D1201. Legalisation is two steps; the second runs only where a register-width operation is uncovered
*2026-12-17 · `mir.md` § Legalisation · `legal/…/legalise.sysl`, `rows.sysl`*

**Question:** an operation at a register's width with no instruction (Bitty8's `mul.wrap i16`) is
legal by type, so the type-driven pass copies it. Where is it rewritten?
**Decision:** a second step over the first's output, with holds that keep every type as it is
(`asis`), keyed by the same pattern engine (`row_patterns`): mul, div/rem, shifts and counts. It runs
only on a function `needs_rows` finds an uncovered operation in, so a target whose rows cover every
register width (A64) never runs it and its output is unchanged. The first step reads the rows where
an expansion would otherwise call or loop: a division's routine, a product's or a shift's routine
above the limb.
**Alternatives:** *Re-run the whole pass on its own output*: the first step's memory shapes (`i8` only
at a load feeding `ext`) are not values it accepts again. *Fold the register-width cases into the
first step's patterns*: every pattern would carry a second key for "legal but uncovered", doubling
the table.
**Why:** each step has one job, and the second is visibly a no-op for a machine with every
instruction.

## D1202. A routine names its convention; the IR call is a plain call of the routine's signature
*2026-12-17 · `mir.md` § Legalisation · `legal/…/table.sysl` (`convention_of`)*

**Question:** Bitty8's helpers take operands in D and X, or on the stack with the result written over
the left one. How does legalisation say so in IR?
**Decision:** it does not. The call is an ordinary `call` of the routine's IR signature (operands as
limbs, results as limbs); the table records the convention by the routine's name, and
`convention_of(name)` answers it for the call lowering, which builds the convention from the
description (R6, D998).
**Alternatives:** *A calling-convention operand on `call`* (LLVM's `cc` on call sites): an IR
property only one stage reads, and one more way for a caller and a declaration to disagree.
**Why:** the IR stays target-free; the convention is a fact of the routine, stated where the routine
is named. LLVM reaches the same split through `setLibcallCallingConv`.

## D1203. A table is checked before it is read, and a bad one refuses the module
*2026-12-17 · `mir.md` § Legalisation · `legal/…/table_check.sysl`*

**Decision:** `table_errors(t)` names every breach, one a line: two rows for a family; an integer
instruction off the registers or a float one at a format not held; routines out of order, an integer
one neither a register's width nor whole limbs, a float one at no float format, the wrong count of
names, a convention the target does not define (`c` always is one); a float row that expands, or that
names a routine for a comparison or a conversion; steps on another family, a step at a width no
instruction covers, a step of 0, a width with steps but none of 1; a register width of an integer
family that nothing covers, an expansion counting only for `clz`, `ctz` and `popcnt`, the families
expanded in a register. `legalise` answers `the table: <breaches>` before anything else.
**Alternatives:** *Check while legalising*: the breach would surface only for a module that happened
to need the bad row.
**Why:** a table is data, and data a pass trusts is checked once, whole, with messages that name the
row.

## D1204. A raise stays at its width; selection owes its test-and-trap form
*2026-12-17 · `mir.md` § Legalisation · `legal/…/rows.sysl` (`is_raise`), `check.sysl`*

**Question:** the first step re-raises a narrow overflow trap by the same operation on chosen
constants (`mul.trap.s i8 -128, %k`), so the trap's kind, name and place survive. On a machine with
no `i8` multiply the second step would rewrite it again.
**Decision:** an operation in a `trap` mode whose results are unused is a raise. It stays as it is,
and `legal_errors` lets it pass. Selection covers it as a test and a trap, not a multiply.
**Alternatives:** *Rewrite the raise into `br.if` and `trap`*: loses the operation's name in the
trap, which the interpreter and the tests compare.
**Why:** a raise computes nothing; its only content is which trap, and the operation already says it.

## D1205. An overflowing product is the full product at twice the width, or refused
*2026-12-17 · `mir.md` § Legalisation · `legal/…/rows.sysl` (`full_product`)*

**Decision:** at a register width the row does not cover, a `trap` or `flag` product is the full
product at 2n bits, by the instruction or routine `choose(mul, 2n)` gives, judged against its own
extension from n bits; with neither there it is refused (`a product of 16 bits that overflows is judged
at 32 bits, and narrow has no instruction or routine for mul on i32`). A `poison` product is computed
as `wrap`, a refinement. What the second step writes is not legalised again, so every shift it needs
(the extension a product is judged against, a sign limb for a routine's operand) is the row's shift by
a constant, by its steps on Bitty8.
**Alternatives:** *Expand the overflow check by limbs at n bits*: correct, but a second schoolbook
multiply for every checked product on a machine that has a routine one width up.
**Why:** the full product is the definition of overflow, and every machine in view has a way at twice
its register.

## D1206. A shift by a constant takes its steps largest first, and every width with steps has 1
*2026-12-17 · `mir.md` § Legalisation · `legal/…/rows.sysl` (`shift_const`)*

**Decision:** a step is an amount one instruction shifts by at a width (Bitty8: 1 at 8 bits; 8 and 1
at 16, the byte move counted as a step). A constant shift at a width with steps is the greedy
decomposition, largest step first (11 at 16 bits is 8, 1, 1, 1); a width with no steps shifts by any
amount. The table check requires a step of 1 wherever there are steps, so every amount decomposes.
An amount at or past the width is the operation's own (poison, or taken modulo the width).
**Alternatives:** *A cost search over step sequences*: with a 1 and a byte move greedy is optimal for
every amount, and a machine with odder steps can list them.
**Why:** the steps are the instructions, so the decomposition is what selection then covers one form
at a time.

## D1207. Counts expand without multiplication, through whichever count is an instruction
*2026-12-17 · `mir.md` § Legalisation · `legal/…/rows.sysl` (`count_expand`)*

**Decision:** `popcnt` is the sum of bit fields by shifts, masks and adds, with no multiply (Bitty8
has none). `clz` is `popcnt(~smear(x))`. `ctz` is `popcnt(~x & (x − 1))`, or `n − clz(~x & (x − 1))`
where `clz` has an instruction and `popcnt` does not (the 48K). Each inner count is itself chosen by
its row, so a count reaches an instruction where one exists.
**Alternatives:** *The de Bruijn multiply for `ctz`*: needs a multiply and a table in memory.
*A loop*: data-dependent time and a branch for a small count.
**Why:** straight-line code that every machine can run, and that shrinks to one instruction where the
machine has the right count.

## D1208. Bitty8's table, and a fourth helper convention
*2026-12-17 · `retro-targets.md` § 2.6 · `b8/table.sysl` · corrects D998*

**Decision:** registers 8 and 16 (limb 16), accesses 8 and 16, `i1` a condition, atomic width 2.
`mul`, `div`/`rem` and shifts by a variable are `libb8rt`'s helpers at 16 (`b8rt16`), 32 (`c`) and
64 bits (`b8rt64`), expanded above. A shift by a constant is an instruction at 8 and 16 with steps 1,
and 8 and 1. `clz`, `ctz`, `popcnt` are expanded. `fadd`, `fsub`, `fmul`, `fdiv` name `__addsf3`… by
`b8rtf` and `__adddf3`… by `b8rt64`. **Spec correction to D998:** D998 named three conventions.
`libb8rt`'s `float` helpers push *a* first, the reverse of the C order, so they are a fourth,
`b8rtf`.
**Why:** the rows are the runtime as it ships (`docs/runtime.md` of bitty8), so the table is checked
against what links.

## D1209. The 48K's table
*2026-12-17 · `retro-targets.md` § 3 · `k48/table.sysl`*

**Decision:** one register width, 32 (limb 32), accesses 8, 16 and 32, atomic width 4. `MUL`,
`SLL`/`SRL`/`SRA` by a register and by an immediate, `CLZ` and `DIV`/`DIVU`/`REM`/`REMU` are
instructions at 32 bits; division at 64 bits is compiler-rt's `__divdi3` and kin by `c` (D998); the
rest is expanded, `ctz` through `CLZ` and `popcnt` by fields. The float rows name compiler-rt's
soft-float routines by `c`.
**Why:** the 48K's ISA (`isa79` `docs/isa.md`) as data; nothing in it needs code.

## D1210. A64's table is D101 as a row; a register's width is a legal value
*2026-12-17 · `mir.md` § Legalisation · `a64/table.sysl` · revises D101*

**Decision:** AArch64's rows are every integer family an instruction at 32 and 64 bits and expanded
above, division compiler-rt's `__divti3` and kin at 128 bits, every float operation an instruction at
`f32` and `f64` but `frem`, which is `fmodf` and `fmod`. D101's "`i8` only at memory" becomes a fact
of this table: the registers are 32 and 64, so `i8` is held only where a load or a store moves it. A
table whose registers include 8 (Bitty8) holds `i8` values as they are. The 171 outputs of the
benchmark programs and cmit's C tests at `-O0`, `-O1` and `-O2` (`-c`, `-S`, `--emit-ir`) are byte
for byte as before.
**Why:** one rule for three machines, and A64's unchanged bytes are the evidence that the rows cost it
nothing.

## D1211. The differential check lives in `legal`, for any table and its routines
*2026-12-17 · `interpreter.md` § What a comparison checks · `legal/…/diffcheck.sysl`*

**Decision:** the harness every legalisation test uses (`diff_on`, `sweep_on`, `lines_on`,
`legalised_on`, `edges`) takes a `Bench`: the table, the routines' bodies as IR text, and the pointer
width. The legalised module's declarations of those routines are replaced by the bodies before it
runs, so a target's own runtime is checked by the interpreter. `routine_ir` writes such a body for an
operation over limbs, with a shift's count at or past the width giving 0 or the sign as `libb8rt` and
compiler-rt do. `interp` becomes a dependency of `legal`, and `b8` and `k48` test their tables
through it.
**Alternatives:** *A copy of the harness in each target member*: three to keep in step.
*Interpreter host functions for every routine*: the interpreter would know each target's runtime.
**Why:** a target's table is only as good as the check its expansions and calls get, and that check
is the one A64's already had.

## D1212. Expansion works at any limb width
*2026-12-17 · `mir.md` § Legalisation · `legal/…/expand.sysl`*

**Question:** two expansions assumed 64-bit limbs: a shift over limbs found the limb index as the
amount shifted right by 6, and an amount taken modulo a width that is not a power of two folded in
2⁶⁴ mod n. Both are wrong for 16- and 32-bit limbs.
**Decision:** the index is the amount shifted by log₂ of the limb, and the fold uses 2ˡ mod n. Where
n is at least 2^(l/2), so the fold's product could overflow a limb, the amount is reduced by the
division loop over the limbs instead. Bitty8's and the 48K's sweeps at 24, 48, 100 and 128 bits and
`legal`'s byte-limb table check it.
**Why:** a bug, fixed with the tests that would have caught it.

## D1213. Float rows name routines only where the contract is the operation's own
*2026-12-17 · `mir.md` § Legalisation · `legal/…/float.sysl` (`p_float_call`)*

**Decision:** a float operation whose row has no instruction at its format is a call of the row's
routine of that format, on the operands frozen (`frem` is `fmod`, D305). A comparison's and a
conversion's contract differ from the IR operation (`__cmpsf2` answers −1/0/1/2; a conversion's
rounding and range are its own), so their rows may name none. A float row never expands. Bitty8 and
the 48K hold no float in a register, so a float value is still refused before any row is read;
holding a float in integer registers (softening) is R6's.
**Why:** a routine named for an operation must compute that operation; where it computes something
else, the glue is a separate decision.

## D1214. A shift's amount below its width is held in one limb
*2026-12-17 · `mir.md` § Legalisation · `legal/…/expand.sysl` (`amount_fits`)*

**Decision:** a shift or rotate over limbs, and a shift routine's count, take the amount below the
width as one limb. A width whose amounts do not fit one limb is refused (`an amount of i300 below its
width does not fit the i8 limb it is held in`); with 16-bit limbs that is past 65,536 bits.
**Why:** every limb-shift step indexes by the amount, and a routine takes one count register.

## D1215. An instruction in a row is whatever selection covers in one form
*2026-12-17 · `mir.md` § Legalisation · `a64/table.sysl`*

**Decision:** a row's instruction widths say selection covers the operation at that width in one
form, which may be several machine instructions: A64's `ctz` is `rbit` and `clz`, its `popcnt` `cnt`
through a vector register. Legalisation does not rewrite what a form covers.
**Why:** the row says what legalisation must leave for selection; how selection covers it is the
description's business.

## D1216. The interpreter's first address suits a small address space
*2026-12-17 · `interpreter.md` § Memory · `interp/…/memory.sysl` · revises D90*

**Question:** D90 allocates nothing below `0x10000`, which is past the end of a 16-bit address space,
so no 16-bit module could run: even an empty `@main` was inconclusive.
**Decision:** the floor is `0x10000` for spaces of 2²⁰ bytes and more, and a sixteenth of a smaller
one: `0x1000` at 16 bits.
**Why:** `null` and small integers still reach nothing, and Bitty8's legalised code can be checked
against the interpreter at its own pointer width.

## D1220. The `Target` trait is derived from the description: two required members, the rest defaults
*2026-12-17 · `backends.md` § Roles and the closed set of hooks · `backend/target.sysl` · migration step 8 · closes `foundation.md` C15, C16*

**Question:** D158 says roles are data and a target writes at most nine hooks, but `Target` had 33
members (the level type and 32 methods), 27 of them required: every register set, copy, spill, reload
and jump hand-written, and A64's description read its register file back from them (C15, C16).
**Decision:** a target writes two methods: `description()`, its `TargetDesc`, and `frame`, the hook of
D158. The other 32 methods (the 31 there were, and `units_of`) are defaults that read the description:
the register sets from its banks, names from its banks and classes (D1222), fixed and tied registers
from its constraints, `op_word` and the state operands from its forms, and the roles and frame facts
from `TargetDesc.roles` and `TargetDesc.frame` (D1223, D1227). The trait now has 35 members, three of
them required (`L`, `description`, `frame`). No target overrides a default: A64, both test targets of
the pipeline and the allocator's test targets are each a description and a `frame`. The other eight
hooks of D158 are not trait members, because no shared pass calls them yet: `materialize` is still
inside A64's selector, and the rest have nothing to call them. Each joins the trait when its pass does.
**Alternatives:** *free functions over `TargetDesc` in place of the members*: every shared pass is
written over `T: Target` and would have to carry the description to every call; the members keep the
call sites and the specialisation per target. *Hand-written members cross-checked against the
description*: the facts stated twice, which is LLVM's split between `.td` and `TargetRegisterInfo`.
*No defaults, everything derived outside the trait*: the same as the first.
**Why:** a target's facts live in one value that `verify_target` checks, and a member answers from it,
so the trait and the checks cannot disagree. A64's old members are kept in a test as the oracle: every
one of its 967 forms, and the filled instances of the variable ones, answers as before
(`a64/tests_target_derived.sysl`), and every bench and cmit test object is byte-identical.
**Revisit when:** a pass is slow because a member rebuilds the description: A64 caches its own per
thread (D900); the test targets build theirs each call.

## D1221. A bank states what a call destroys, or it is every allocatable register a callee does not keep
*2026-12-17 · `backends.md` § Register file · `backend/desc.sysl` (`BankDesc.clobbered`)*

**Question:** the call-clobbered set was a trait member. As data, is it stated or derived?
**Decision:** `BankDesc.clobbered` is optional. Absent, a call destroys every allocatable register
the bank's callee does not keep. Stated (`with_clobbered`), it is exactly that list, reserved
registers included: A64 states `x0`–`x17`, as `x16` and `x17` are the linker's, reserved, and still
destroyed. `verify_target` refuses a stated register listed twice, one also callee-saved, one in no
class of the bank, and an allocatable register in neither set.
**Alternatives:** *always derived*: wrong for A64, where a reserved register is destroyed. *Always
stated*: redundant for the usual bank.
**Why:** D157's check ("callee-saved and clobbered partition the allocatable set") is the stated
form's checks, and the common bank says nothing.

## D1222. A register's name is its class's, then its bank's, then any bank's, then `r<n>`
*2026-12-17 · `backends.md` § Register file · `backend/roles.sysl` (`reg_name_of`)*

**Question:** where do the names messages write registers with come from, once `reg_name` is
derived?
**Decision:** a bank names its registers (`with_names`, a list of `reg_named(r, name)`) and a class
may name its view of them (`ClassDesc.names`, one per register: A64's `w3` beside `x3`, its `s3`
beside `d3`). A register is written by its class's name; failing that, by its class's bank's; failing
that, by any bank's; failing that, as `r<n>`. `verify_target` refuses a register named twice in a
bank, an empty name, a class naming a different number of registers than it holds, and one name for
two registers of a bank, whichever of the bank's or its classes' names give it.
**Alternatives:** *names in the syntax templates*: they name operands, not registers. *A printer hook*:
a hook for data.
**Why:** messages agree with the printer. The text for a register no bank holds changed from A64's
`w40` to `r40` (`a64/tests_alloc_check.sysl`), which is right: it is no register of A64. The
32-bit view of 31 and 32 is now written `sp` and `xzr` in messages, as A64's class names stop at `w30`.
Machine code does not change.

## D1223. Roles are a struct of the description, and a slot role's frame object is filled by reflection
*2026-12-17 · `backends.md` § Roles and the closed set of hooks · `backend/roles.sysl`, `backend/verify_roles.sysl`*

**Question:** what shape do D158's roles take as data, and how does a spill name its slot?
**Decision:** `TargetDesc.roles` is a `Roles[F, C]`:
- `copies`: each a destination and source class and a form; a `None` class means every class, and the
  form must then write or read a register of any class. The first role covering both classes answers;
- `spills` and `reloads`: each a class (`None`, every class) and a form with exactly one frame-object
  operand; a class's own role wins over the one for every class. The allocator's slot is put into that
  operand by reflection (`with_operand`, which rebuilds the variant, reaching into a parameter's
  variant by a dotted path);
- `jump`: one label, no value, no state read;
- `calls`, each with the attribute holding its stack-argument bytes, if any; `calls_out`; `moves_sp`;
- `save_set`, `restore_set` and `restore_set_and_return` (D996): a form, the operands holding the
  registers (physical registers, register values, a list or a mask) and the most it moves;
- `jump_table` (D1002): the form, its index register, its bound immediate (if any), the entry size
  (1, 2, 4 or 8), what an entry is relative to (`TbAbsolute`, `TbTable`, `TbJump`) and whether the
  table follows the jump inline.
`verify_target` checks each filled role's shape, with the messages listed in `backends.md`.
A64 fills copies, spills and reloads of each class, the jump, its calls (with `casp`, D488), `calls_out`
(the thread-local access), `moves_sp`, and `stp`/`ldp` pairs as its sets; Bitty8 and the 48K fill the
roles their forms have (`retro-targets.md` § 9). No target has a jump table in use yet; A64 has no
indirect-branch form, so it fills none.
**Alternatives:** *a role as a function from classes to a form* (the old members): code the checks
cannot see. *A slot as an immediate offset*: the frame pass gives slots their offsets after
allocation, so the role must carry the frame object.
**Why:** the shared passes and the checks read the same data, and a role's defect is found when the
target is tested, not when a pass first asks.

## D1224. A target that allocates owes every role the allocator asks for; one that does not, none
*2026-12-17 · `backends.md` § Checks on the description itself · `TargetDesc.allocates`*

**Question:** Bitty8 and the 48K have no spill or reload form taking a frame object (their stack
forms take an offset from SP or a base register), and do not run the shared allocator yet. Must
their descriptions fill every role?
**Decision:** `TargetDesc.allocates` says the shared allocator runs on the target. When it does,
`verify_target` refuses a class pair of one bank and width with no copy, a class with an allocatable
register and no spill or no reload, and no jump. When it does not, a filled role is still checked,
and a missing one is not refused. A64 and the test targets allocate; Bitty8 and the 48K do not, and
their spill and reload roles arrive with the generalised frame (R7).
**Alternatives:** *required always*: the retro targets would need placeholder roles that no pass
reads. *Never required*: a target that allocates would find a missing role at its first spill.
**Why:** the check matches what the target is used for.

## D1225. Forms are described in the op type's order, and a description is found by its place
*2026-12-17 · `backends.md` § Checks on the description itself · `backend/verify.sysl`*

**Question:** a derived member answers from a form's description, which a lookup by name would find
slowly and could find twice.
**Decision:** `verify_target` refuses a description whose forms are not in the op type's order
(`form 'X' is described out of order: the description lists the forms in the op type's order`), and
`desc_of` reads the form's description at its place. `describe_forms` lists them in that order. A
fixed-register list from the constraints ends at the last fixed register, as a short list leaves the
rest free: A64's `casp` answers `0 1 2 3`, where its old member listed `0 1 2 3 NOREG`
(`a64/tests_atomic.sysl`).
**Why:** a member's lookup is one index, and the check makes it safe.

## D1226. A state's save role names its class
*2026-12-17 · `backends.md` § Roles · `backend/verify.sysl`*

**Decision:** the save of a state (D1183) must write a register of one class; a save writing a
register of any class is refused (`… writes a register of any class; a save names its class`).
**Why:** `save_state` answers the class of the value the allocator gives the save, which a form of
any class cannot say.

## D1227. The frame's facts are data, and a target may have no frame pointer or link register
*2026-12-17 · `backends.md` § Roles and the closed set of hooks · `backend/roles.sysl` (`FrameDesc`)*

**Question:** what the frame pass reads of the platform (D164) was seven members. As data, how is
"none" said (D996)?
**Decision:** `TargetDesc.frame` is a `FrameDesc`: the stack's alignment, the red zone, whether every
frame carries a record, and the frame pointer, link register and scratch register, each optional.
The members answer `NOREG` for one that is absent. `verify_target` refuses an alignment that is not a
power of two, a record without both a frame pointer and a link register, any of the three in no class
or two of them the same register, and a scratch register that is not reserved. A frame pointer may be
allocatable: the 48K's r13 is one only when a function needs it. A64 states 16, 128, a record, `x29`,
`x30` and `x16`; the 48K 4, `r13` and `r14`; Bitty8 none of them, with a byte-aligned stack.
**Why:** D996's targets without a link register or frame pointer are said in data, and the checks
catch a frame register that the allocator could hand out.

## D1250. The back session runs after legalisation at `-O1` and `-O2`; the session before it stays at `-O1`
*2026-12-17 · `optimizer.md` § Two placements of one engine · `backend/…/pipeline.sysl`, `opt/…/manager.sysl` (`optimise_legal`) · revises D253*

**Question:** D253 places a back session on legal IR at `-O1` and `-O2` and the session before
legalisation at `-O2` only. What was built first is the other way round: the one session runs before
legalisation at `-O1`, and nothing simplifies what legalisation makes (limbs, carries, routine
shuffles). Where does the back session go, at which levels, and does the earlier one move to `-O2`?
**Decision:** the back session is the optimiser's pass `back`, run per function right after the
legalised IR is checked and before flattening, at `-O1` and `-O2`, with the same rule table, budgets
and cost data as the session before it. Its output is a stage of its own, "the rewritten legal IR"
(`StLegalRewritten`), checked by the IR verifier and the legality checker exactly as the legalised IR
is. The session before legalisation stays at `-O1` (this revises D253's "`-O2` only"). `-O0` runs
neither, as D253 says. The back session extracts IR, which selection then covers; putting the
target's selection rules into the same graph (D253, D258) is not done by this step.
**Alternatives:** *the earlier session moved to `-O2`* — it is where promotion's output, loops and
full-width arithmetic are simplified, and `-O1`'s code would lose all of that; the back session alone
sees limbs, not the values they were. *The back session only at `-O2`* — wide arithmetic at `-O1`
would keep every zero limb and constant carry. *The back session at `-O0` too* — `-O0`'s contract is
no optimisation and a compile time within 5% of today's.
**Why:** each session sees what the other cannot: before, whole values and loops; after, the limbs,
constant shifts and carries legalisation writes out. The rules are the same data, so the second
placement costs a pass, not a second implementation.

## D1251. Legality is kept at extraction, and a width only memory moves keeps the shape it was given
*2026-12-17 · `optimizer.md` § Two placements of one engine · `opt/…/legality.sysl`, `opt/…/graph.sysl` · `legal/…/check.sysl` (`type_held`, `op_legal`)*

**Question:** the rules know nothing of a target, so a rewrite on legal IR can make what the target
cannot do: a shift where only a multiplication is covered, an `i8` constant on a machine whose
registers are 32 bits, a narrow load stored straight back. Filter the rules, or filter what is
picked?
**Decision:** the rules run as anywhere; extraction asks two questions of the target's table, handed
to the session as a `Legality` (the optimiser names no target and imports no legaliser): whether a
type is held (`type_held`) and whether an operation over given operand types, a shift by a given
constant amount, is one the target does (`op_legal`, the same answers `legal_errors` gives). A node
the table refuses costs more than any legal choice, and a node over it at least the cost cap, so
neither is picked while a legal alternative exists. A width the target only moves (an `i8` or `i16`
on A64) is never folded to a constant, never known to be a constant, never forwarded from a store,
never shared between two readers, and takes no rewrite at all: its value stays the load read by an
`ext`, or the `trunc.wrap` read by a store or a `fill`, that legalisation made, one per reader. The
checker after the stage backs all of this up.
**Alternatives:** *a guard on each rule* — every rule would need to know of tables, and a rule's
right-hand side may be legal in one target and not another; the table would be read in hundreds of
places instead of one. *Rewrites refused at union time* — a refused node is still a fine operand for
another rewrite, and dropping it loses the chain. *A narrow value judged at its readers* — extraction
picks per class, not per use, so a class holding both a load and a truncation could only be legal at
one of its readers; keeping narrow classes single-shaped is what makes extraction's choice local.
**Why:** a target's legality is one table, read in one place, and the rules stay target-free data, as
D253 wants. The narrow-width rules came from the A64 builds: in `list.c` and `bytes.c` a copy through
an `i16` field folded `trunc.wrap(ext(load))` into the load and stored the narrow load itself, which
the checker refused; in `swap.c` two struct initialisations shared one `trunc.wrap i8, i32 0`, and the
selector, which folds a truncated constant into a `fill` only where the fill is its one reader,
materialised the byte and multiplied it out at run time.

## D1252. The loop phase does not run on legal IR
*2026-12-17 · `optimizer.md` § Two placements of one engine · `opt/…/recur.sysl` (`no_loop_phase`)*

**Decision:** the back session skips the loop phase (recurrences, exits, strength reduction); its
per-loop choices are left empty.
**Alternatives:** running it on limbs.
**Why:** the phase's choices were made before legalisation on the full-width values; on limbs its
recurrences are the pieces of ones already chosen, and what it would add (a new induction variable)
is a skeleton change the legaliser has already shaped.
**Revisit when:** a target legalises a loop counter, so a recurrence exists only in limbs.

## D1253. The back session is audited and checked for consistency as the session before it is
*2026-12-17 · `optimizer.md` § Two placements of one engine, § Judgments · `backend/…/back.sysl` (`back_session_checked`)*

**Decision:** every judgment the back session records is taken against its premise by the audit
(D1150–D1157), and its unions are sampled for class consistency, in the tests through
`back_session_checked`, and the IR fuzzer's oracle compares the rewritten legal IR as a stage of its
own at `-O1`.
**Why:** a session on new IR is new rewrites; the checks that make the first session trustworthy
are what make the second one so.
**Note (2026-12-17, D1438):** the rewritten legal IR's stage is now compared as a set of outcomes,
included in the reference set, so the programs whose reference made a choice are checked here too.

## D1254. A two-result operation stays in the skeleton, so a constant carry is not folded
*2026-12-17 · `optimizer.md` § Two placements of one engine · a recorded limit*

**Question:** a wide addition legalises to `add.flag.u` per limb, and where a limb is known zero its
sum and carry are constants (`add.flag.u i16 0, i16 0` carries 0). Should the back session fold it?
**Decision:** not here. An operation with two results is not a graph node (the graph has one result
per node), so the carry chain through zero limbs stays; constants fold around it, and the compare
chains and products over the limbs simplify.
**Alternatives:** *a pair node with projections* — the shape MLIR and Cranelift use for multi-result
ops; it touches extraction, elaboration and every rule's matcher, and is its own piece of work.
**Revisit when:** a measured program pays for a constant carry chain.

## D1270. A calling convention is data: pools, three ordered rule lists, and the first rule that succeeds
*2026-12-17 · `backends.md` § Calling conventions · `backend/…/cc.sysl`, `cc_classify.sysl`*

**Question:** what shape the CC description takes (D157, D163 step 7, D1009).
**Decision:** a `CallConv` names register **pools** (a class and its registers in order) and three
lists of **rules** — named arguments, variadic arguments, results. A rule is a condition (kind:
integer or pointer, float, vector, struct; float formats; C byte size; homogeneous-aggregate members;
argument place) and an action: `on_regs(pool)` (a register a limb), `on_members(pool)` (a register a
member of a homogeneous aggregate), `on_stack(round, min_align, max_align)`, `by_copy` (the address of
a copy), `through_hidden(reg, back)` and `in_place(k)` for results. The classifier takes, for each
value, the **first matching rule whose action succeeds**; a register rule that finds too few registers
fails and the next rule is tried. One classifier (`classify_sig`, `classify_values`) serves every
target; A64's, Bitty8's four and the 48K's conventions are data in `abi.sysl` of each member.
**Alternatives:** *LLVM's CC TableGen* — registers only, the aggregate rules re-implemented in each
front end, the mistake D157 names; *a classifier per target with shared helpers* — what A64 had, which
grows a copy per target; *one rule per type with no fallthrough* — needs every combination written.
**Why:** ordered first-success rules state AAPCS64, Darwin's variadics, b8cc's all-stack C and the
Bitty8 helpers' register and in-place shapes in a dozen lines each, with no target code; the order is
the priority the ABI documents already state in prose.

## D1271. A register rule may close its pool, and fitting never splits
*2026-12-17 · `backends.md` § Calling conventions · `cc.sysl` (`CaRegs.close`)*

**Decision:** `on_regs(pool, close = true)` — when the rule matches and finds too few registers, the
pool is exhausted for the rest of the call, so no later argument back-fills the registers left. A
value takes all its registers or none; there is no split across registers and stack. A64's composites
and the 48K's 8-byte values close their pools (AAPCS64 C.11, AAPCS32's NCRN rule); the 48K's struct
over 8 bytes matches no register rule and closes nothing.
**Alternatives:** *a `split` action* (registers then stack, AAPCS32's composite rule) — no target EMIT
has needs it, and D1003 forbids it for the 48K; *always closing* — wrong for A64's scalars, which
back-fill after an HFA went to the stack.
**Why:** it is the one stateful choice the ABIs EMIT meets make, and a flag on the action states it.

## D1272. The classifier's input is values, and a value wider than a register is a `Placed` list of limbs
*2026-12-17 · `backends.md` § Calling conventions, D894, D1009 · `cc_classify.sysl` (`classify_values`, `PsLimbs`)*

**Decision:** the classifier places IR values, not legalised limbs. An integer or float wider than its
pool's class takes consecutive registers, low limb first, answered as `PsLimbs(regs)`; on the stack it
is one slot of its bytes. A rule bounds the sizes it takes (`up_to(8)` on A64's integers), so A64
now refuses an `i128` argument ("passes `i128`, which convention `c` places nowhere") where the old
classifier silently put it in one register — legalisation refuses such a value before selection
(D124), so no object changes; a test pins the difference.
**Alternatives:** *classify after legalisation, limb by limb* — loses the value's identity, and with it
"two registers or the stack" (the 48K, D1003) and in-place results over a wide argument (Bitty8's
`b8rt64`).
**Why:** D1009 asks for `Placed` lists; the value is what the ABI documents talk about.

## D1273. Results are classified first, and a result through memory is a hidden first argument
*2026-12-17 · `backends.md` § Calling conventions · `cc_classify.sysl`*

**Decision:** results are placed before arguments. `through_hidden(reg, back)` passes the address in
`reg` (A64's x8, taking no argument register) or, with `NOREG`, as an extra **first argument** placed
by the argument rules (b8cc's and the 48K's); `back` is the register the callee answers the address in
(D on Bitty8, r1 on the 48K), reported as `Boundary.back`. An `sret` parameter is the same thing
spelled in the signature: `PsSretPtr(r)` when in a register, `PsSretStack(off)` on the stack; a scalar
result through memory is `RmHidden`. Only a sole result may go through memory.
**Alternatives:** *a target hook for the hidden pointer* — the three targets differ only in where it
goes, which is data.
**Why:** placing results first lets the hidden pointer take the first argument place, as C ABIs that
pass it in the argument list require.

## D1274. `in_place(k)` writes results over argument k: its registers, or its stack slot widened
*2026-12-17 · `backends.md` § Calling conventions, D998, D1208 · `cc_classify.sysl` (`RmInPlace`, `widen_in_place`)*

**Decision:** a result rule `in_place(k)` answers the results over argument `k`: in its registers if
it came in registers (refused when they hold fewer bytes than the results), and otherwise over its
stack slot, which is widened to the results' bytes when they are wider (`__floatsidf` converts a word
in an eight-byte slot). The stack area grows to match. All results of a convention go over one
argument; a convention mixing `in_place` and memory is refused by the verifier.
**Alternatives:** *a target hook* — Bitty8's 64-bit helpers are the only user and the shape is
regular; *a separate result area* — not what `libb8rt` does.
**Why:** D1009 asks for it as an action, and it states `b8rt64` exactly.

## D1275. A stack argument's slot: its bytes rounded, aligned between bounds; the area rounded once
*2026-12-17 · `backends.md` § Calling conventions · `cc_classify.sysl` (`lay_out`)*

**Decision:** `on_stack(round, min, max)` gives a slot of the value's bytes rounded up to `round`,
aligned to the value's own alignment clamped to `[min, max]`. Variadic arguments start at
`va_align` past the named ones; the whole area is rounded to `stack_align`. `reversed` lays the
arguments last first (Bitty8's helpers push their left operand first), and is refused beside variadic
rules. Darwin's packing (an `i8` in one byte) is `on_stack(1, 1)`; b8cc's words are `on_stack(2, 1, 1)`;
the 48K's are `on_stack(4, 4, 4)`.
**Why:** three numbers state every stack rule EMIT's targets have.

## D1276. The verifier checks each convention statically, then totality on probes
*2026-12-17 · `backends.md` § Checks on the description itself · `cc_verify.sysl`*

**Decision:** `verify_target` checks each convention: names (one `c`, no duplicates, none empty),
alignments powers of two, pools (named once, registers in their class, none twice), each rule's
condition and action (a format list only on floats, real formats, a non-empty size and place range,
aggregates only on structs, members only on aggregates and in a register wide enough for the widest
float the list places, no stack or copy action on results, no hidden or `in_place` on arguments,
address registers holding an address, an `in_place` argument within `max_args`), at most one argument
results are written over, and memory and in-place not mixed. When these pass, **totality** runs: for a
fixed set of probe values (integers of 1–128 bits, a pointer, every float format, a vector, thirteen
structs), at each place up to two past every pool register, each value a rule *matches* must be
*placed* — named, variadic, and as a result. "Every type classifies" in the `backends.md:311` row is
read as this: a convention may decline a type (A64 declines `f16`), but no rule may promise and fail.
**Alternatives:** *every type must classify* — false of every real ABI (A64 has no `f16` or vector
argument yet); *checking only the static facts* — misses a register rule with no stack fallback.
**Why:** a matched-and-failed value is exactly the bug a hand-written classifier had and data can
show statically.

## D1277. A convention may state its own saved and destroyed registers per bank
*2026-12-17 · `backends.md` § Calling conventions · `cc.sysl` (`CcBank`)*

**Decision:** `CallConv.banks` lists, per bank, the registers the convention keeps and destroys,
overriding the bank's own `callee_saved`/`clobbered`; the verifier checks they partition the bank's
allocatable registers, kept ones allocatable, destroyed ones in a class. No target states one yet —
every current convention keeps what the bank says (Bitty8's helpers destroy A, B, X and F and keep Y,
which is the bank's set). The allocator reads the bank until a convention differs.
**Why:** `backends.md:311` asks for the partition per convention, and a runtime helper convention that
keeps more than C does (a future `preserve_most`) needs it.

## D1278. Refusal messages are derived from the rules
*2026-12-17 · `cc_classify.sysl` (`placed_text`, `unplaced_why`)*

**Decision:** a value no rule matches is refused naming what the list does place ("passes `f16`, and
only integers, pointers, `f32` and `f64` are placed"); one a rule matches but cannot place is refused
"which convention `c` places nowhere"; a struct holding a member type the list places nothing of is
refused naming the member. The count limits read "takes at most N" and "returns at most N" — A64's
"returns 9 values, and eight registers carry results" became "returns 9 values, and convention `c`
returns at most 8" (`max_results`).
**Why:** the old messages were A64's prose; the rules know what they place, so every target's refusals
come free and stay true when a rule changes.

## D1279. `promote` and `shadow` are not built; a split is a count of limbs or members
*2026-12-17 · `backends.md` § Calling conventions*

**Decision:** of the spec's actions, `reg`/`regs` became `on_regs` (limbs counted from the value's
size), `split(parts)` became `on_members` with the `hfa_of(n)` condition, `indirect` became `by_copy`,
`stack` gained rounding and bounds. `promote(w)` is not built: an extension is the signature's
`sext`/`zext` attribute (D103), and the slot's C width comes from it. `shadow(pool)` (Win64 homing,
SysV's paired counters) waits for a target that has it. `eightbytes` waits for SysV x86-64.
`classify_override` is not built: no convention needed it.
**Revisit when:** an x86-64 or Win64 target is described.

## D1280. The 48K's C convention, completed
*2026-12-17 · `retro-targets.md`, D1003 · `k48/…/abi.sysl`*

**Decision:** D1003's sketch, completed where it was silent: a stack slot is the value's bytes
rounded to 4, aligned to 4 (the machine has no 8-byte access); an 8-byte scalar or a struct of up to 8
bytes that finds one register left goes on the stack and closes r1–r4 (D1271), while a larger struct,
which never wanted registers, closes nothing; variadic arguments start word-aligned past the named
ones; a result over 8 bytes goes through an address passed as the first argument, in r1, which the
callee answers in r1. This is EMIT's proposal; `isa79`'s `spec.md` is not edited.
**Why:** AAPCS32's shape on a machine with four argument registers, minus the split D1003 forbids.

## D1281. Bitty8's conventions as data
*2026-12-17 · `retro-targets.md`, D998, D1202, D1208 · `b8/…/abi.sysl`*

**Decision:** `c` is b8cc's: every argument on the stack, first at the lowest address, a slot of its
bytes rounded to 2, unaligned; results of a word in D, two in D then X, a wider one and every struct
through a hidden first argument answered in D. `b8rt16`: D and X in, D (and X) out, at most two of
each. `b8rt64`: last first on the stack, the result over the left operand. `b8rtf`: last first, the
result in D or D then X. Each is checked against `bitty8/docs/abi.md` and `runtime.md` (the
documents b8cc's output follows) in `b8/tests_abi.sysl`.

## D1282. The A64 equality proof, and what replaced `abi.sysl`'s classifier
*2026-12-17 · `backends.md` § Migrating the A64 member, step 7*

**Decision:** before the old classifier was deleted, every classification the a64, driver and cmit
suites made ran through both and was compared (187,228 calls, 712 distinct signatures with their
variadic lists, no difference), and a generated set of 2588 signatures (45 values at
10 places after 4 fillers, 30 variadic heads × 16 passed lists, 38 result shapes, 27 structs through
`sret` after 10 places) gave identical `Boundary` text. The one intended difference is D1272's `i128`,
met once in the suites (a selection test of an unlegalised `i128` result, whose message moved from the
conversion to the signature). Every bench and cmit test object at `-O0` and `-O1` stayed byte-identical.
The old classifier and the comparison were then deleted (`a64/abi.sysl` went from 348 hand-written
lines to the convention's 70 and three wrappers).

## D1283. `PsSretPtr` carries its register
*2026-12-17 · `cc.sysl` (`Pass`)*

**Decision:** the shared `Pass` names the register an `sret` address travels in (`PsSretPtr(r)`),
where A64's said x8 implicitly; A64's lowering reads it. `PsLimbs` and `PsSretStack` are refused by
A64's lowering with a message (no A64 convention produces them).

## D1284. A legal table's conventions resolve against the description
*2026-12-17 · `legal/…/table_check.sysl` (`convention_errors`)*

**Decision:** `convention_errors(table, described)` refuses `c` or any convention the table lists that
the target does not describe ("bitty8: convention `b8rtf` is not described by the target"); each
target's tests check its table against its description's names. It lives in `legal`, which does not
depend on `backend`, and takes the names.
**Alternatives:** *making `table_errors` read the description* — a dependency `legal` should not have.

## D1290. Selection by extraction: the target hands the back session machine rules as data, and the hand selector is the fallback
*2026-12-17 · `optimizer.md` § Selection is extraction · `opt/…/select.sysl`, `opt/…/legality.sysl` (`table`, `picks`), `backend/…/pipeline.sysl` (`machine_rules`)*

**Question:** D258 puts selection inside the back session. How much of it, now, and through what
interface, without the optimiser naming a target?
**Decision:** a target answers `machine_rules()`, a `MachTable` of `MachRule`s (a pattern of IR
integer operations over register and immediate operands, a check on each immediate, the form's cost),
and the pipeline hands it to the back session inside the `Legality` it already passes (D1251). After
the graph is built, each node a rule matches gets a machine node beside it, and extraction prices both
(D1293). A picked machine node is elaborated as its pattern's IR plus a pick, which selection turns into
the form (D1294); every node not picked as a machine node is selected by D120's hand rules, which stay
total. At `-O0` nothing changes: there is no session.
**Alternatives:** *Machine nodes emitted as MIR straight from the session* — the session's output
would stop being IR, so the checker after the stage, the interpreters and the IR fuzzer's oracle
would lose the stage; and every hand rule (calls, addresses, flags) would have to move at once.
*Rules as target code (a matcher per target)* — the selection D262 replaces.
**Why:** the extraction becomes the place where selection's cost and the optimiser's agree, which is
D258's point, while the IR stays the contract every checker reads. The fallback boundary is a rule's
existence: no rule, the hand selector.

## D1291. Machine nodes sit beside nodes, not in their classes, and are added after the analyses
*2026-12-17 · `optimizer.md` § Selection is extraction · `opt/…/select.sysl` (`select_machine`, `K_MACH`)*

**Decision:** a machine node is a graph value of kind `K_MACH` pointing at the node it stands for
(`mroot`), its rule (`mrule`) and its operands; it is linked from its node (`mhead`/`mnext`), never
unioned into the class. The pass runs after `build_graph`, so facts, ranges, the loop phase and the
memory walks never see one. A node gets at most eight. Only integer nodes the table holds get them,
and a rule whose pattern names an operation the table refuses gets none.
**Alternatives:** *a union of the machine node into the class* — every analysis and the audit's
class walk would have to tell machine nodes apart, and a union means "equal", which a refinement
(D1292) is not.
**Why:** a machine node is a cost choice for one node, not a new value; keeping it out of the classes
keeps every proof about classes as it was.

## D1292. A pattern operation stands for every node it refines: `wrap` for the `poison` modes, `mod` for `poison` shifts, `trunc.wrap` for any truncation
*2026-12-17 · `optimizer.md` § Selection is extraction · `opt/…/select.sysl` (`mach_like`)*

**Decision:** a machine's `add` wraps, so its pattern says `add.wrap`, and it matches `add.wrap` and
every `add.poison.*`; likewise `sub`, `mul` and `neg`. A `mod` shift matches a `poison` one, and a
`trunc.wrap` every truncation. Nothing else is loosened: a `trap` or `flag` mode, a division's mode,
an extension's sign must be equal.
**Alternatives:** *exact operations only* — cmit's signed arithmetic is `poison.s`, so no derived rule
would ever match C code.
**Why:** where the node is poison any value refines it; where it is not, the two are equal. A test
runs every pair at every input, poison among them, at widths 1 to 6 (68,880 cases) and truncations
from every width to every narrower one up to 7.

## D1293. In the back session an IR node costs the hand selector's 3 and a machine node twice its form's cost, each weighed by how often its place runs
*2026-12-17 · `optimizer.md` § Extraction and elaboration · `opt/…/select.sysl` (`ir_own`, `mach_own`, `mach_freq`)*

**Decision:** with a machine table, an IR node costs 3 and a machine node 2 × its form's cost plus 2
for each register operand that is a constant (which the selector must make), each times
8^(loop depth, at most 4) of the node's first place. A node needed by an earlier round is free as
before. Without a table the costs are D259's unit ones, so the session before legalisation is
untouched.
**Alternatives:** *the same unit for both* — a machine node and the IR node it stands for would tie,
and a hand rule that folds more (an address, a flag) would lose to a derived one for nothing.
*Frequency in every session* — changes the mid-end's choices for no measured gain, outside this item.
**Why:** 3 against 2 makes a one-instruction machine form win over the hand selector's single
instruction (they are the same instruction where both exist), a fused form (one `madd` for a `mul`
and an `add`) win over two, and leaves the hand selector the operations it folds into something else
— a constant out of an immediate's range, which the hand rules may put in a `sub` or a `movk` pair.
**Revisit when:** the hand rules are themselves machine rules and every cost is the description's.

## D1294. A picked machine node is elaborated as its pattern's IR, and the pick travels to selection by value maps
*2026-12-17 · `optimizer.md` § Selection is extraction · `opt/…/select.sysl` (`mach_emit`, `Pick`), `legal/…/flatten.sysl` (`flatten_mapped`), `backend/…/pipeline.sysl` (`carried`), `a64/…/select.sysl` (`select_picked`)*

**Decision:** elaboration writes the pattern fresh over the machine node's operands (so a `madd`'s
product is a `mul` of its own, read once) and records `Pick(root, rule, operands)`. The pass manager
keeps the picks by function; flattening answers what each value became and the pipeline maps the
picks across, dropping one whose values are gone. The selector emits a pick's form when it selects
the root, the immediates read from the operand constants; the pattern's inner operations stay pending,
read by nothing, and are never selected. A pick whose immediates the form's fields cannot hold falls
back to the hand rules.
**Alternatives:** *a pick as an attribute on the IR operation* — the IR would carry target data;
*selection re-matching the patterns itself* — a second matcher that could disagree with extraction's.
**Why:** the IR after the session is still exact IR, so the checker, the interpreters and the fuzzer
see the stage as before; the pick is only advice that selection can always ignore.

## D1295. The audit and class consistency hold each machine node to its node
*2026-12-17 · `optimizer.md` § Judgments · `opt/…/select.sysl` (`mach_audit`, `mach_sample`, `mach_refines`)*

**Decision:** the audit checks each machine node's operands are older, its node is older and of its
type, and its rule, matched at its node again, binds exactly its operands. Class consistency runs each
machine node's pattern on its operands' samples and holds the result to its node's sample (equal where
the node is not poison).
**Why:** the machine nodes are new rewrites in all but name, and D1253's nets are what make rewrites
trustworthy; a planted operand, a planted rule and a reordered node each have a test.

## D1296. Level-0 rules are derived from each form's semantics by shared code that names no target
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/derive.sysl` (`derive_rules`)*

**Decision:** a form gets a rule when it writes exactly one register of a class the target holds
integers in (`int_classes`), reads no register it writes, reads only such registers, ranged immediates
and described predicates, has no effect, no fixed or placed operand, and its semantics has one effect,
that write, of a value built from integer operations no wider than 64 bits, rooted at an operation
over at most three operands, not computed on immediates alone. The value is read as IR: `sub 0, x` as
`neg`, `xor x, -1` as `not`, an `extract` as a shift and a `trunc`, a select guarding a division with a
constant as the division (the IR leaves those inputs undefined, and the check holds it to that). An
immediate that, fixed at 0, simplifies the pattern (a shifted operand at amount 0) makes a second rule.
A rule whose pattern and immediates an earlier form's has is not made twice. Every other form is
listed with the reason.
**Alternatives:** *hand rules for what derivation covers* — the TableGen/ISLE cost D262 removes;
*deriving from forms over any class* — a float `fneg` is an integer `xor` of its bits, and would be
picked for an integer `xor` in a register bank no integer lives in.
**Why:** AArch64 gets 98 rules from 88 of its 967 forms with no line of A64 code, and a toy target
in the tests gets its rules the same way.

## D1297. An immediate is a range or a target-described predicate, and an integer operand field is writable
*2026-12-17 · `backends.md` § The target description · `backend/…/desc.sysl` (`ImmPred`, `preds`), `backend/…/forms.sysl` (`operand_from`)*

**Decision:** a derived rule tests a constant against the operand's `ImmRange` (read as signed where
the range reaches below 0) or against a predicate the description lists in `preds` (a name, a test,
and sample values for the check); a form naming a predicate the target does not describe is not
derived. `with_operand` now writes an `OvInt` into an integer field that holds it, so a rule's
instance is made by the same code the roles use.
**Why:** A64's `arith` and `logical` immediates are predicates, and they are most of its immediates.

## D1298. Each form states its cost, 1 by default; the address forms the optimiser counts as free are read from the loads' semantics
*2026-12-17 · `backends.md` § Scheduling and cost; `optimizer.md` § (d) · `backend/…/desc.sysl` (`cost`), `backend/…/derive.sysl` (`address_costs_of`), `a64/…/pipeline.sysl`*

**Decision:** `Desc.cost` (default 1) is what extraction weighs a form by. `Costs.indexed` and
`Costs.scaled`, which A64 stated by hand as `Costs(true, true)`, are read from the description: a load
whose address semantics is a base plus a register or an immediate makes `indexed`, a base plus a
register shifted makes `scaled`. The displacement range and the call figures stay `Costs`' own, for
item 12, as does extraction choosing an address form itself.
**Why:** the booleans mirrored the hand selector's folding by hand (audit C10); now they mirror the
description, which the semantic check already holds to the encoder and the interpreter.

## D1299. Derived rules are checked by the hand rules' check in the test gate, and the derived list is pinned
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/derive.sysl` (`derived_cases`, `check_derived`)*

**Decision:** each derived rule becomes one case per combination of its immediates' samples: a
template of its pattern over parameters for its registers, and code that is the form's one instance
over them. `check_derived` runs them through `check_rules` (D153, D1031) with the target's entry
states, traps, clean widths and float arithmetic. The A64 suite asserts no error over its 486,264
assignments, and the exact list of its 98 rules, so a description change that changes a rule is seen.
The check does not run in the compiler.
**Alternatives:** *checking at the compiler's first use* — about a second at every `cmit` start for a
result fixed by the description; *trusting derivation* — D262 forbids it.
**Why:** the description is fixed when EMIT is built, so a check in the gate is a check of every
compile; a test also shows the check refuting a wrong pattern.

## D1320. Level 0 reads a form as a piece: every register write a pure expression, state writes allowed, a two-address register an input
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/derive.sysl` (`Piece`, `piece_of`, `derive_form`)*

**Decision:** derivation reads each form as a **piece**: registers and immediates in, each register it
writes a pure expression of them, any state it writes (flags) left aside, at most one conditional
branch to its one label as its last step. A form that writes several registers gives one rule for
each write (`"<form> <operand>"`); a form that writes flags gives its register's rule like any other
(D1296's refusal of `adds` is withdrawn); a read-and-write register (`usedef`, Bitty8's accumulator) is
one more input. A value that reads a state is not level 0: it needs the setter, which is level 1.
**Alternatives:** *refusing every form with an effect* (D1296 as built) — leaves Bitty8 and the 48K,
where every ALU form sets flags, with almost nothing; *treating a flag write as a second output* — no
IR node is a flag, so no pattern could name it.
**Why:** a flag write that no reader consumes changes nothing a rule claims; the selection check runs
the form with its effects and holds the register to the pattern, so leaving the state aside is checked,
not assumed. Unlike LLVM's TableGen patterns, which need an `implicit-def` annotation per pattern, the
description says it once.

## D1321. A derived rule is steps of forms over sources, answering a write, a joined pair or a branch's way
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/derive.sysl` (`DSrc`, `DStep`, `DOut`, `rule_code`), `verify_rules.sysl` (`RoConst`, `RuleSplit`, `RuleJoin`)*

**Decision:** one model serves level 0 and level 1: a rule is a list of steps, each a form instance
whose reads name an operand of the rule, a part of one (`%0.8:8`), a write of an earlier step, or a
constant; it answers one write, two writes joined as a pair, or a branch's way (taken or not). The
selection check gained what it needs to run such code: a constant exit (`RoConst`, the branch's two
ways as 1 and 0), a value split from an input where the code starts, and two values joined where it
ends.
**Alternatives:** *a separate representation for compositions* — two checks, two emitters, two
printers; *macro-instructions in the description* — the author writes what the search finds.
**Why:** a level-0 rule is a one-step level-1 rule, so one check and one emitter cover both.

## D1322. The writes of one instance are a tuple: a node of it needed makes its siblings free
*2026-12-17 · `optimizer.md` § Extraction · `opt/…/select.sysl` (`MachRule.group`, `tuple_needed`), `graph.sysl` (`Session.msib`)*

**Decision:** the rules a multi-output form gives share a group id. The back session links the machine
nodes of one group over the same operands in a ring; extraction prices a machine node as already paid
where a sibling in its ring is needed, so `divmod`'s second result, or `addsub`'s, costs nothing once
the first is chosen. An unread result is free because nothing asks for it.
**Alternatives:** *tuple e-classes* (one class for the whole result tuple, as in some e-graph
instruction selectors) — every IR node would need a projection; *ignoring the second result* — prices
a two-result instruction as two.
**Why:** the ring is a side table on nodes the graph already has; extraction stays one bottom-up pass.

## D1323. A rule joins the matcher only where a node can be its root: no branch, no `i1` operand, at most three operands
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/derive.sysl` (`matchable`), `opt/…/select.sysl` (`MachRule.matched`)*

**Decision:** every derived rule is checked, but only those the back session can match enter its table:
a branch rule is not (the graph holds no control flow), nor a rule with an `i1` operand (an `i1` is a
condition in a flags register, not a value in a register), nor one of more than three operands. The
table keeps every rule's index so a pick names the rule by its place in the derivation.
**Alternatives:** *dropping unmatchable rules from the derivation* — they would go unchecked, and the
coverage test could not see them.
**Why:** a branch rule is selected where branches are (the hand rules, or R7's selection on the small
targets) and still owes its proof.

## D1324. Of two forms computing the same pattern, the one that writes no state is kept
*2026-12-17 · `backend/…/derive.sysl` (`derive_with`)*

**Decision:** derivation reads forms that write no state first; a later form with the same pattern
and immediates is refused as computing what the first does. A64's `add` is kept over `adds`.
**Alternatives:** *keeping both and letting cost decide* — equal cost, so the choice would be the order
of the description.
**Why:** a form that writes no flag leaves a live flag alone, which the scheduler and the flags-as-SSA
machinery (D1180) both prefer.

## D1325. A write of `ext.u(cmp)` also covers the `i1`, and a target with no rule set checks at width 1
*2026-12-17 · `backend/…/derive.sysl` (`output_rules`, `check_cases`)*

**Decision:** where a write is the zero extension of a comparison (the 48K's `SLT`, A64's `cset`), a
second rule covers the `i1` itself: the register holds 0 or 1, which is how a target without a flag
value holds a condition. A target whose description has no rule set yet checks with `i1` as the one
clean width.
**Why:** the IR's comparisons are `i1`; without this the 48K's `SLT` covers `ext.u(cmp)`, which the IR
rarely has, and not the comparison, which it has everywhere.

## D1326. Patterns are put in one canonical shape before they are compared or matched
*2026-12-17 · `backend/…/derive.sysl` (`canonical`, `tidy`)*

**Decision:** a derived pattern is tidied: operations on literals alone fold; a wrapping truncation is
pushed through the operations whose low bits depend on low bits only and cancels against an extension;
an extension to its own width goes; `x + 0`, `x | 0`, `x ^ 0`, `x & ~0` and shifts by 0 go; `0 − x` is
`neg`, `x ^ ~0` is `not`; and a `.mod` shift's or a rotation's amount masked by `width − 1` loses the
mask (the 48K's `sll` reads `and(y, 31)`).
**Alternatives:** *D262's general simplifier* — a rewrite engine to maintain; *matching modulo the
e-graph's rules* — the graph does not hold the forms' shapes.
**Why:** each step is an identity at the widths it applies to, checked by the rule check anyway; a
dozen of them cover every description EMIT has.

## D1327. An IR node's hand price is three times its cheapest single-node rule's cost
*2026-12-17 · `opt/…/select.sysl` (`ir_own`, `Session.mhand`)*

**Decision:** D1293 priced an IR node left to the hand rules at 3; it is now 3 × the cost of the
cheapest matched rule whose pattern is that node alone, or 3 where there is none. A machine node stays
2 × its rule's cost.
**Why:** a node a level-1 rule covers in two instructions takes two from the hand rules too (A64's
`cmp` + `cset`, `sdiv` + `msub`); priced at 3 against 4 the derived rule could never win, and the
measurement would say level 1 does nothing when it does what the hand rule does.

## D1328. The level-1 catalogue is finite and read from the legal table
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/compose.sysl` (`catalogue`, `coverage_keys`)*

**Decision:** at each register width the legal table holds: `add`, `sub`, `and`, `or`, `xor`, `not`,
`neg`; `mul`, the four divisions, the variable shifts, `clz`, `ctz`, `popcnt` where their rows have an
instruction at that width; each constant shift by each step its row lists, or by an immediate where it
lists none; the ten comparisons, as `i1` values and as branches; `select`; and the extensions to and
truncations from each wider register width. Coverage adds a load and a store at each memory width.
**Alternatives:** *every IR operation at every width* — most are legalised away before selection;
*multi-operation entries* (D999's `DBNZ`, sticky-Z equality) — need a pattern language for loops and
memory the catalogue does not have.
**Why:** the legal table already says what reaches selection; the catalogue is exactly that.

## D1329. A composition's immediates are fixed at 0, 1 or −1 or are the entry's own; a zero register may be read; slow forms are steps only of slow entries
*2026-12-17 · `backend/…/compose.sysl` (`FIXED`, `usable_of`, `oper_options`, `divides`)*

**Decision:** in a composition, an immediate a form reads is one of 0, 1 and −1 (as its check takes
them) or an immediate operand of the entry, whose check it then becomes; a register read may be a
register its bank reads as zero (the 48K's `r0`); a form that multiplies or divides is a step only of
an entry that multiplies or divides.
**Alternatives:** *every immediate sample* — the search grows by the samples' product and finds
nothing more; *costing forms by latency* — no description states latency yet, and `x / x` then `* y`
would still be found where costs tie.
**Why:** 0, 1 and −1 make every idiom the three targets use (`xori −1`, `sltiu 1`, `and #0` keeping
the carry); the slow-form rule removed `ext.u := movz 1; umull`, `cmp.ne := sub; udiv`.

## D1330. The search: one step, then two, then three as a chain through a state; pairs of byte forms; a table checked in as text
*2026-12-17 · `optimizer.md` § Rules derived from instruction semantics · `backend/…/compose.sysl` (`search_level1`, `search_entry`, `search_pair`, `level1_rules`, `level1_file`), `tools/derive-search`, `*/level1.sysl`*

**Decision:** for each entry level 0 does not cover, the search tries one step (a form with its
operands permuted), then two joined by data dependence (a register or a state the first writes and
the second reads), then three as a chain whose middle step sets a state the last reads; an entry over
a register pair searches three steps only as a branch, and a pair entry may also be two byte forms
writing the halves. A candidate is screened on 24 inputs under four state patterns, then judged by the
selection check; the cheapest of the fewest steps is kept. The result is a table of text lines checked
into each target (`level1.sysl`), written by `tools/derive-search`, read back by `level1_rules`, and
held to a fresh search by a test.
**Alternatives:** *searching at compiler start* — tens of seconds a run; *a binary table* — unreviewable;
*register chains of three* — over A64's 967 forms the search ran past five minutes.
**Why:** the table is reviewable data, as D999 asked; the staleness test catches a description change
the table no longer matches.

## D1331. Every legal key of a small target is covered or authored with a reason
*2026-12-17 · `b8/tests_level1.sysl`, `k48/tests_level1.sysl` (`coverage_errors`)*

**Decision:** each target's tests list the keys no derived rule covers with the reason for each; the
test fails on an uncovered key not listed, a listed key a rule covers, a listed name that is no key,
and a listed key with no reason.
**Why:** the list is the target's hand-rule debt, visible and kept honest in both directions.

## D1332. Level-1 rules are proved by z3 over every input and starting state
*2026-12-17 · `backend/…/derive_smt.sysl` (`derived_query`), `opt/…/smt.sysl` (`pattern_smt`, `op_smt`), `driver/tests_derive_smt.sysl`*

**Decision:** each level-1 rule at each sample of its immediates becomes an SMT-LIB query: the forms'
bound semantics as bit-vector definitions over free registers and free states, the pattern with its
poison, and an assertion that the pattern is not poison and the code answers otherwise (a branch, the
other way). `unsat` is the proof. The driver tests run every table through z3, and show a wrong rule
and a wrong polarity refused.
**Why:** the check is exhaustive at 8 bits and samples boundaries above; the 48K's 32-bit rules need
the proof, and D347's solver tier is already in the gate. A64's four remainders (`sdiv`/`udiv` then
`msub`) are the exception: z3 answers `unknown` after minutes on the nonlinear 32- and 64-bit query, so
they are held by the boundary check alone and named in the test.

## D1333. A64 selects a multi-step pick by emitting its steps in order
*2026-12-17 · `a64/…/select.sysl` (`select_picked`), `a64/…/pipeline.sysl` (`a64_derived`)*

**Decision:** a picked level-1 rule emits each step's instance in turn, its reads the operands'
registers or the earlier steps' results; every instance is made before any is emitted, so a refusal
emits nothing. A rule that reads a part, a zero register or answers a pair is left to the hand rules
on A64, which has none.
**Why:** the selector already emits one instance per pick; a loop over steps is the whole change.

## D1350. A save or restore role says how it moves the stack pointer: at an offset, pre- or post-indexed, push or pop
*2026-12-17 · `backends.md` § The frame · `backend/…/roles.sysl` (`SetMove`, `SetRole`)*

**Question:** D996 made saves and restores roles, but a role was only a form and a register list. A64
stores its lowest pair pre-indexed and the rest at offsets; Bitty8 pushes; the 48K's `MOVEM` writes its
base back. The frame code cannot be written without knowing which.
**Decision:** `SetRole` carries a `SetMove`: `SmAt` (at `offset`, the stack pointer unmoved), `SmPre`
and `SmPost` (the offset operand moves the stack pointer before or after), `SmPush` and `SmPop` (the
form moves it by the bytes it moves). It also names the operands that are the stack pointer (`sp`) and,
for a returning restore, the list position the link register's restore becomes `pc` (`ret`). A target
whose save set pushes is *push-style*: the saves are pushed, highest group first, before the locals
are made; one whose save set is at offsets is *pair-style*: the save area is made, then stored into.
**Alternatives:** *a hook per target for the save sequence* (LLVM's `spillCalleeSavedRegisters`) —
the shape is data, and three machines need three shapes of one sequence; *infer the move from
semantics* — an instruction's write-back is in its semantics, but the frame code needs the shape
before an instance exists.
**Why:** five words cover every save instruction of the three machines, and the verifier checks each
against the form's operands.

## D1351. Frame roles: a form, the immediate it moves by, and which register operands are the stack or frame pointer
*2026-12-17 · `backends.md` § The frame · `backend/…/roles.sysl` (`FrameRole`, `sp_moves`, `link`, `unlink`, `set_fp`, `sp_from_fp`, `probe`, `addr_add`)*

**Decision:** every other instruction of a prologue or epilogue is a `FrameRole`: a form, the name of the
immediate it takes (`imm`), whether it subtracts it (`subtracting`, A64's `sub sp`), whether it wraps at
the address width (`wrapping`, Bitty8's `ADD SP, #nn` with a 16-bit immediate), and the operands that are
the stack pointer, the frame pointer or the address being built. `sp_moves` lists the stack-pointer
moves; `link`/`unlink` make and undo a frame in one instruction (the 48K's `LINK`/`UNLK`); `set_fp` and
`sp_from_fp` set the frame pointer and restore the stack pointer from it; `probe` touches a large frame;
`addr_add` adds an immediate to an address register. A missing role is a refusal naming it, never a
silent omission (D158).
**Why:** these are all `x = y + imm` on fixed registers; the role says which register and which field,
and the frame pass computes the immediate.

## D1352. A frame object is reached through a twin form, rewritten to the target's stack-relative form within reach
*2026-12-17 · `backends.md` § The frame · `backend/…/roles.sysl` (`AccessRole`), `b8/…/ops.sysl`, `k48/…/ops.sysl`*

**Question:** before the frame is laid out, a slot access has no offset. A64 has `AmFrame` in its
hand-written `MOp`. Bitty8 and the 48K have only `[SP+o]` and `[r15 + off]`, whose offsets are fixed
numbers.
**Decision:** a target names, for each stack-relative load, store and address form, a **twin**: the
same form with a frame-object operand (`@operand s: SlotId`) and an offset. `access_role(twin, final,
offset)` says the twin becomes `final` with the slot's distance from the stack pointer in `offset`;
`.through(via, base)` names the form used through an address register when the distance is beyond
`final`'s reach. The twins have no encoding (the verifier allows that for a form with a frame object
only). A twin's semantics is stated through `s.frame(BaSlot("s"), off)`, so D937's all-or-none holds.
Its effects must be within the final form's, and the final form may also read state (Bitty8's `SP`) or set
a state the twin leaves unspecified (the 48K's `ADDI` sets flags). The twins come at the end of each
`BOp` and `KOp`, so no other form's index moves.
**Alternatives:** *an address mode on every memory form* (A64's `AmFrame`) — needs a hand-written op
type and doubles every memory form's description; *a frame-index pseudo-operand rewritten by a hook*
(LLVM's `eliminateFrameIndex`) — hides the semantics, which the twins state.
**Why:** a twin is checked by the same semantic check as every form, and the pass that rewrites it
needs only the role.

## D1353. `frames` says the shared pass writes the target's frame, and the verifier then asks for every role it needs
*2026-12-17 · `backends.md` § The frame · `backend/…/desc.sysl` (`frames`), `backend/…/verify_roles.sysl`*

**Decision:** `TargetDesc.frames` is set by a target the shared frame pass frames (all three). Then
`verify_target` asks for a return form, at least one stack-pointer move, a save and a restore set when
a bank keeps registers across a call or the frame keeps a record or a link register, the frame-pointer
set when the frame keeps a record, the stack pointer when a role names it, and a spill and a reload for
every class with an allocatable register, each a frame access where the target has any (so a target
spills before it allocates, and the bound sees every spill). The default `Target.frame` is now `resolve_frame` (D164's
exception closes: the roles exist).
**Why:** the description is complete or refused at build time, not at the first function that needs a
missing role.

## D1354. Reach tiers come from the final form's encodings
*2026-12-17 · `retro-targets.md` § 4; `backends.md` § The frame · `backend/…/frame_code.sysl` (`access_tiers`, `reach_of`, `shortest_reach`, `tier_gain`)*

**Decision:** an access role's tiers are the final form's encodings, shortest first, each narrowed by the
`GdIn` guards on the offset field; an encoding whose guard names another register is kept only when the
register is the stack pointer (the 48K's two-byte `LW` reaches 252 from r15 and 124 from any other base).
A final form with no encoding has one tier, its operand's range. The reach is the farthest tier, the
shortest reach the least over every access role, and the gain of a slot accessed by the role is the bytes
the shortest tier saves over the longest.
**Why:** D996's tiers "derived from the immediate ranges" are exactly the encodings, which the encoder
and the table tests already hold to the assembler.

## D1355. Slots are ordered by accessed first, then frequency-weighted gain per byte, then alignment and size
*2026-12-17 · `backends.md` § The frame · `backend/…/frame.sysl` (`SlotFact`, `slot_order`)*

**Decision:** refining D165: each slot's gain is the sum over its accesses of the access role's gain
times the weight of its block's loop depth (`depth_weight`, the allocator's frequency estimate; a block
outside the CFG weighs 1). Slots with direct accesses come first, by
gain per byte, largest first; then D165's alignment and size order. A64's single tier gives every slot a
gain of 0, so its layout is D165's exactly.
**Alternatives:** *size only* (LLVM's stack layout, with a "large array" heuristic) — puts a hot `int`
behind a cold buffer; *a knapsack* — the ratio is optimal for the one tier boundary each machine has.
**Why:** on Bitty8 and the 48K the near tier is a fraction of the frame, so which slot sits in it is
code size.

## D1356. The stack pointer moves in one step, else two; a wrapping move takes its two's complement
*2026-12-17 · `backends.md` § The frame · `backend/…/frame_code.sysl` (`sp_steps_of`, `move_sp`)*

**Decision:** a move by `d` is one instance of the first `sp_moves` role that takes `d` (or `-d` when
subtracting); else two, the first the largest value with its low bits clear that the immediate takes
(A64's shifted 12-bit immediate), or, for a plain range, its farthest value; else refused (`@f: the
stack pointer cannot move N bytes in two steps of any of the description's stack pointer moves`). A
wrapping role reads `d` modulo 2^addr_bits, so Bitty8's 300-byte frame is `ADD SP, #0xFED4`.
**Why:** A64's two `sub sp` (D166) and every retro frame are one or two steps; a frame needing three is
past every reach the three machines have.

## D1357. The prologue and epilogue are written from the roles, in one order for every target
*2026-12-17 · `backends.md` § The frame · `backend/…/frame_code.sysl` (`frame_code`), `backend/…/frame.sysl` (`insert_frame_code`)*

**Decision:** the prologue is: the saves (pair-style: the lowest group pre-indexed or after one move,
then the rest at offsets; push-style: the saved groups, then the record, pushed highest first), the frame
pointer set when the frame keeps a record, the probe above `probe_above`, then the locals by `link` (a
function that moves the stack pointer, on a target with no record) or by `sp_moves`. The epilogue mirrors
it, and goes before each return form. A caller on a target with a link register but no record saves the
link register with its saves (the 48K's `MOVEM -[r15], {r9-r11, r14}`); when the last restore holds it
and the description has `restore_set_and_return`, the restore loads `pc` in its place and the return is
dropped. A `link` whose immediate cannot take the locals links with none and moves the stack pointer
after. Every immediate the frame code writes is checked against its operand (`@f: the frame's form 'F'
cannot take N in its operand 'n'`).
**Why:** one sequence with role-shaped holes is what A64's, Bitty8's and the 48K's frames share; the
differences are which roles exist.

## D1358. A64's frame hook keeps only the address rewrite and the frame limit
*2026-12-17 · `aarch64.md` § The frame · `a64/…/frame.sysl` (`lower_frame`), `a64/…/describe.sysl` (`a64_roles`)*

**Decision:** A64's prologue and epilogue (`stp`/`ldp` pairs, `add x29`, the probe, `sub sp`/`add sp`)
are the shared pass's, from roles. `lower_frame` keeps: giving `AmFrame` and `MFrameAddr` their `sp`
distances, through `x16` where an offset does not encode (D166), `MAlloca`'s outgoing area, and the
refusal of a frame of 2^24 bytes or more before the code is written. These stay because A64's forms are
hand-written `MOp`s with no encodings in the description, so its tiers and its `x16` route cannot be read
from it; they move when A64's forms are described (item 12). A64's output is byte-identical over the
comparison corpus.
**Why:** the half that is data moved; the half that needs an encoder the description lacks stayed,
with the reason in the file.

## D1359. The bound: before allocation, a frame that might outgrow the shortest reach makes far accesses address computations
*2026-12-17 · `retro-targets.md` § 4 · `backend/…/frame.sysl` (`bound_frame`), `backend/…/alloc.sysl`*

**Decision:** for a target with no frame scratch register (D996), before allocation the pass bounds the
frame: the outgoing area, then the slots in D1355's order, then 2b − 1 bytes per value with an
allocatable bank (its spill slot at worst alignment). A slot whose last byte may lie beyond the
shortest reach has each twin access rewritten to `frame_addr` into a new virtual register followed by
`via` through it, which the allocator then sees. The pass checks every far access first, so a refusal
leaves the function unchanged: `@f: slot $s may end N bytes from the stack pointer, beyond the R bytes
'W' reaches, and the description has no way to reach it through an address`.
**Alternatives:** *a reserved scratch* (A64's `x16`) — a quarter of Bitty8's file; *compile twice*
(b8cc).
**Why:** the bound is safe and cheap; a function whose frame is near enough never pays.

## D1360. Bitty8's and the 48K's frames
*2026-12-17 · `retro-targets.md` § 4 · `b8/…/describe.sysl` (`b8_roles`), `k48/…/describe.sysl` (`k48_roles`)*

**Decision:** Bitty8: `PUSH`/`POP` of one register as push-style save and restore sets, `ADD SP, #nn`
wrapping as the one stack-pointer move, `RET` as the return, no link register or frame pointer (a
function that moves the stack pointer is refused), twins for `ST`/`LD` of a byte and a word and for
`LEA`, reaching 255 through `[SP+o]` and further through `[X±o]` over an address `LEA` and the
pointer addition `BAddPImm` build. The 48K: `MOVEM`
through r15 as save and restore sets of up to 15 and 16 registers, the last restore loading `pc`;
`JALR r0, [r14]` as the return; `ADDI r15, r15, imm` as the move; `LINK r13`/`UNLK r13`; twins for every
load and store width and for `ADDI d, r15, imm`.
**Why:** each is its machine's own idiom, and every one is a role of D1350–D1352.

## D1361. Every register class spills; a class within the operand's class spills by its form
*2026-12-17 · `backends.md` § The frame · `backend/…/verify_roles.sysl`*

**Decision:** Bitty8 spills `r8`, `a` and `b` by the byte twin and every 16-bit class by the word twin;
the 48K spills `gpr`, `nz` and `frame` by `SW`. A spill role whose form's register operand is a class
containing the role's class (same bank, every register in it) is accepted. `allocates` stays false on
both until their selection and allocation exist (R9, R11).
**Why:** a narrower class is a subset of the operand's, so the form holds every register of it.

## D1362. A spill slot is aligned to its size, up to the stack's alignment
*2026-12-17 · `backend/…/alloc.sysl`*

**Decision:** a spill slot of b bytes has alignment min(b, stack_align), not b.
**Why:** Bitty8's stack is byte-aligned, and a 16-bit slot would otherwise ask for realignment.

## D1363. A far address is built from the reach of the address addition, in one or two steps
*2026-12-17 · `backend/…/frame.sysl` (`resolve_frame`)*

**Decision:** an address beyond `frame_addr`'s reach is `frame_addr` of the farthest distance it takes
plus `addr_add` of the rest, the candidates being each low-bits-cleared value and the reach itself;
past two steps it is refused (`@f: slot $s is N bytes from the stack pointer, beyond what 'W' and the
address addition reach in two steps`).
**Why:** D166's two-step reach, read from the roles.

## D1380. The destructive passes are checked by translation validation, on the audit's switch
*2026-12-17 · `optimizer.md` § Correctness item 9 · `opt/…/validate.sysl`, `opt/…/manager.sysl` (`rewrite`), `driver/…/cli.sysl` (`--validate`)*

**Question:** the e-graph's rewrites are proved or recorded and re-checked; the passes outside it
(`promote` with `split`, `rotate`, `inline`, the module phase's folding and removal) rewrite IR with
nothing checking that the result means what the input did. How are they checked, and when?
**Decision:** every rewrite the pass manager or the module phase writes over a function goes through
`validated_write`: with a `Validation` that is on, the function is run through the interpreter
before and after on sampled arguments (D1381) and a result that does not refine the reference
(D1382) is refused as an internal error naming the pass, the function, the sample, the arguments
and both outcomes. It runs only where `verify` is on, so `--no-verify` turns it off with every other
check. The library's checked entries — `optimise`, `optimise_with`/`optimise_for`/`optimise_legal`
by default, `module_phase` by default, `Checks.validate` and `CodegenOptions.validate` (both `true`
by default) — validate, which is what every test, the bench's in-process compiles and the fuzzer's
oracle build; the command line passes `validate = false` unless `--validate` is given, so a normal
compile runs nothing. The egraph and back sessions are validated too, end to end, beside their audit.
**Alternatives:** an environment variable (invisible in the gate's command, so a gate could run
without it); a compile-time switch (sysl has no test-build symbol); validation in every checked
compile (`verify`'s default) — measured on the 15 bench programs, `cmit -O1` takes 9.6 s with it
and 2.0 s without (`-O2`: 9.5 s and 1.8 s), about five times as long. LLVM has no equivalent in its pipeline: Alive2 validates offline.
**Why:** the validator belongs where its failures are seen — the test suite and the fuzzer — and a
user can still ask for it on one compile. Riding `verify` keeps one meaning for "unchecked".

## D1381. What a function is run on: boundary values, seeded random values, objects, aliases, a global
*2026-12-17 · `opt/…/validate.sysl` (`sample_args`)*

**Decision:** eight samples a function. Sample `k` gives parameter `j` turn `(j + k) % 8`: an
integer 0, 1, all ones, the least and greatest signed value, poison, then two random values; a float
+0, 1, −0, +∞, the quiet NaN, poison, then two random bit patterns. A pointer's turn is `k % 8`
alone: a fresh object of 64 random defined bytes (turns 0, 4, 6, 7), every later pointer aliasing
the first one's object (1), `null` (2), the first global a store may write (3; an object when there
is none), poison (5). Random values come from `sysl.rand`'s generator seeded by `(0x5eed, k)`, so a
refusal names a sample that reproduces it. A parameter of any other type (a vector, `f16`) leaves
the function unchecked.
**Alternatives:** random values only (misses the boundaries where most miscompiles live, as
class consistency's samples already show); every combination of boundaries (exponential in the
parameters); pointer-holding objects (a pointer read from an argument has no provenance and its use
is undefined, which proves nothing).
**Why:** the same boundaries class consistency samples, rotated so a sample mixes them, plus the
memory shapes a pass over slots and calls can get wrong: distinct objects, aliasing ones, a global.
**Note (2026-12-17, D1540):** a pointer's turn 3 is the first global whose address escapes (and is not
constant, not `extern`): a global whose address escapes nowhere is no argument any caller can give.

## D1382. What is compared: the trace, the ending, results and memory, as refinement
*2026-12-17 · `interpreter.md` § What a comparison checks · `opt/…/validate.sysl` (`compare_runs`, `probe`)*

**Decision:** each run takes at most 20,000 steps. A reference run that is inconclusive, could not
be made, or made a choice (a `freeze` of poison) proves nothing and is not repeated after. A
rewritten run that is inconclusive proves nothing. A reference that reaches undefined behaviour
allows anything after the bytes it wrote. Otherwise the bytes written must be equal and the ending
the same: an exit's status, a trap's kind (not its place), or results each refining the
reference's (poison allows anything), and on a return every byte of every global and argument object
refines (a poison byte allows anything; a defined byte is held to its value and provenance). A
pointer into an allocation made before the call is held to its allocation and address; one into an
allocation the run made, to its offset there, since which slots exist decides where the next one
lands. Each reference is run a second time with every allocation it makes moved 4,104 bytes
(`Options.pad`); a sample whose outcome moves with it read an address as a number, which no program
is owed, and proves nothing. A rewritten run that cannot be made where the reference ran is refused.
**Alternatives:** exposure as the test for address dependence — `ptr.addr` does not expose, so a
slot's address read as a number slipped past it in the first version; comparing every run-time
address exactly (a promotion that removes one slot moves every other, a false refusal on every such
function); enumerating choices (item 10 of the follow-ups; until then a choice is not compared, as
the fuzzer does, D1019).
**Why:** `interpreter.md`'s refinement, applied to a function rather than a program: memory the
caller can see is part of the outcome, and an address is a choice the interpreter makes.
**Note (2026-12-17, D1437):** "made a choice proves nothing" is superseded: each sample is a set of
runs and is compared by inclusion, this comparison judging each pair; only an incomplete set is left
out.

## D1383. Which passes, and `prune` checked by its text
*2026-12-17 · `opt/…/manager.sysl`, `opt/…/inline.sysl`, `opt/…/module.sysl` (`constant_globals_checked`, `pruned`)*

**Decision:** validated are `promote` (whose rewrite carries `split`'s decisions), `rotate`, `egraph`
and `back` through `Manager.rewrite`; `inline` per caller, its callees' own bodies still in the
module; `constant-globals` per folded function, and every function once more when a global is made
constant (a store to it is then undefined). `prune` removes and renumbers, so global addresses move
and running proves less than reading: each kept function must print exactly as it did before.
`legalise` and `flatten` are back-end stages with their own checkers and are not in this item.
**Alternatives:** running pruned functions (false refusals where an address is read); validating at
the stage hook in the pipeline (sees a whole module, cannot name the pass of a module-phase step).
**Why:** each pass that writes a function goes through one place, so none can be added unvalidated.

## D1384. The interpreter runs a function on objects, aliases and globals and reports its memory
*2026-12-17 · `interp/…/machine.sysl` (`run_func_with`, `RunArg`, `FuncRun`, `MemImage`), `interp/…/memory.sysl` (`pad`)*

**Decision:** `run_func_with` takes `RunArg`s — a value, a fresh object of given bytes and
alignment, an offset into an earlier argument's object, an offset into a global — makes the objects
after the globals (so a global's address is what `run_func` gives it), and answers the outcome, the
count of allocations made before the call, and the final bytes, poison flags and provenance
fragments of every global that is not `extern` and every object. `Options.pad` leaves extra bytes
before each allocation the run makes after its call. `run_func` is `run_func_with` of values.
**Alternatives:** a caller-built `Memory` (exposes the interpreter's internals to `opt/`).
**Why:** the validator needs memory inputs and memory outputs, and nothing else of the machine.

## D1385. A test's hands on validation: the pass's output, and `split`'s decisions
*2026-12-17 · `opt/…/validate.sysl` (`Validation.tamper`, `Validation.split`)*

**Decision:** `Validation.tamper` is called with the pass's name and the function it wrote, after the
reference is probed and before the check; what it answers is checked and kept. `Validation.split`
is handed `split`'s decisions before `promote` acts on them. Each pass has a planted wrong variant
refused by its exact message (`opt/tests_validate_passes.sysl`).
**Why:** the pipeline's `Checks.tamper` pattern (D196): a check is shown wired by planting the fault
it exists for, and no wrong variant stays in the code.

## D1386. How many functions were checked is counted, per thread
*2026-12-17 · `opt/…/validate.sysl` (`validated_count`)*

**Decision:** a thread-local count of functions compared; the tests read it to show that a normal
compile checks nothing and `--validate` checks something.
**Why:** "off" must be proved, and a refusal that never fires cannot show it.

## D1387. `promote(m)` and `rotate(m)` validate, and stop on a refusal
*2026-12-17 · `opt/…/promote.sysl`, `opt/…/rotate.sysl`*

**Decision:** the module-wide helpers the tests use run with validation on and panic with the
refusal, so every existing promotion and rotation test is validated too.
**Why:** those suites are the largest body of hand-written inputs to the two passes.

## D1400. Softening is a legalisation step of its own, before the type step, from IR to IR
*2026-12-17 · `mir.md` § Legalisation · `legal/…/soft.sysl`, `legalise.sysl` (`soften`)*

**Question:** on a target with no float register (Bitty8, the 48K), where does a float become integers
and its operations calls?
**Decision:** a separate step, `soften`, run by `legalise` before the type step whenever the table's
`soft.formats` is non-empty. It rewrites every function so that each value of a softened format is the
integer of its width (`f32` → `i32`, `f64` → `i64`), every constant its bits, float poison integer
poison, and each operation on the format: `fadd`/`fsub`/`fmul`/`fdiv`/`frem` a call of its row's routine
(D1213) on frozen operands, `fneg`/`fabs` an `xor`/`and` of the sign bit, `fcmp` a test of comparison
routines' answers (D1402), a conversion a call (D1403), a `bitcast` nothing or an integer cast; loads,
stores, `select`, block arguments, calls, returns, `va.arg` and indirect signatures carry the integer.
The type step then legalises those integers like any other (`i64` is four limbs on Bitty8), and the
rows step sees only integers. A refusal in either step puts the module back as given.
**Alternatives:** LLVM's SoftenFloat type action, interleaved with integer expansion in one
type-legaliser (a float is "softened" to an illegal integer, which is then expanded in the same walk);
softening in call lowering or instruction selection; a float type kept to selection with soft-float
instructions.
**Why:** one concern per step. Softening only needs to know which formats are software and which
routines exist; everything about how wide integers are held stays in the type step, which already has
its differential check. Interleaving the two is the source of a long tail of LLVM bugs (each expansion
and each softening hook must handle the other's half-legal values). An IR→IR step is checked by the
same interpreter oracle as the rest of legalisation (`soft_routines_ir`), and a table with nothing
softened skips it entirely, so A64 is untouched.

## D1401. A table states its software floating point as data: formats, comparison routines by their answers, conversions by their types
*2026-12-17 · `legal/…/soft.sysl` (`SoftFloat`), `table_check.sysl` · `b8/…/table.sysl`, `k48/…/table.sysl`*

**Decision:** `LegalTable.soft: SoftFloat` holds the softened formats, a list of comparison routines
(format, name, convention, answer width, and the answer for each of less, equal, greater, unordered),
and a list of conversion routines (from and to, each a float format or a signed or unsigned integer
width, name, convention). `libgcc_convs` generates libgcc's names (`__extendsfdf2`, `__fixunsdfsi`,
`__floatdisf`…) for given formats and integer widths. `table_errors` refuses a softened format other
than 32 or 64 bits, one also held in a register, one listed twice, a comparison of an unsoftened format
or answering in no width, a conversion with no softened side, a float side that is no format, an integer
side of no width, and a convention the target does not define. `float_names` lists softened formats
(`f32 and f64 in software`). `convention_of` answers for these routines too. Bitty8: `__cmpsf2`/`__cmpdf2`
(−1, 0, 1, 2 in 16 bits, `b8rtf`); conversions to `double` or a 64-bit integer by `b8rt64`, the rest by
`b8rtf`. The 48K: compiler-rt's `__le?f2`, `__ge?f2`, `__unord?f2` (32-bit answers), all by `c`.
**Alternatives:** float rows for compare and convert with routine names (rejected in D1213: their
contracts are not the operation's own); hard-coding compiler-rt's contract.
**Why:** the comparison contract is exactly what differs between runtimes (compiler-rt's `__lesf2`
answers 1 for unordered, `__gesf2` −1, b8rt's `__cmpsf2` 2). Stating it as data lets one search find the
tests (D1402) for any runtime, and lets the checker reject a table that cannot work.

## D1402. A float comparison is planned by search over tests of the routines' answers
*2026-12-17 · `legal/…/soft.sysl` (`cmp_plan`)*

**Decision:** for predicate p, softening looks for one integer test `cmp.cc answer, k` of one routine
that holds on exactly p's outcomes, k drawn from the routine's answers and their neighbours; failing
that, two such tests joined by `and` (tried first) or `or`, the first routine preferred. Each routine
is called once even when tested twice. No plan is a refusal (`compares f32 by 'uno', and no test of
soft32's comparison routines' answers says it`). Bitty8's plans are b8cc's (`ole` is `slt 1`, `oge`
`ult 2`); the 48K's use `__unordsf2` only for `ord`/`uno`.
**Alternatives:** a fixed table of predicate → routine (LLVM's `getCmpLibcall` with its hand-written
`OEQ_F32`… and second-call `UO_F32` for `ueq`/`one`).
**Why:** the fixed table bakes one runtime's contract into the compiler and has had wrong entries
(the `une`/`ueq` libcall pairs were fixed more than once). A search over stated contracts is correct by
construction for every runtime, and its output is printed and tested per target.

## D1403. A soft conversion calls the narrowest routine that holds the integer; `ftoi` is softened in `poison` mode only
*2026-12-17 · `legal/…/soft.sysl` (`conv_for`, `s_conv`)*

**Decision:** `fext`/`ftrunc` call the routine for exactly their two formats. `ftoi` to an n-bit
integer calls the narrowest routine of its signedness at least n bits wide (an unsigned one may take a
strictly wider signed one), its answer cut with `trunc.wrap`; `itof` from n bits extends by the
integer's signedness to the narrowest routine's width. `ftoi` in `sat` or `trap` mode is refused: a
libgcc routine answers an out-of-range value as it likes, which refines only `poison`.
**Alternatives:** expanding `sat`/`trap` into range tests around the call (by soft comparisons against
the bounds); a routine per integer width.
**Why:** the poison mode is what C needs, and its out-of-range result is poison, so any routine answer
refines it. The checked modes are a follow-up that needs no new design (compare with D1402, then call).

## D1404. Software keeps no floating-point environment
*2026-12-17 · `legal/…/soft.sysl` (`soft_env`)*

**Decision:** an operation on a softened format that observes the environment is refused
(`observes the floating-point environment, and soft32 computes f32 in software, which keeps none`); one
that rounds (`fadd`…`fdiv`, `ftrunc`, `itof`) with a static mode other than `rne` or `dyn` is refused
(`rounds 'rtz', and …, which rounds to nearest, ties to even`); `dyn` is taken as nearest; an exact
operation's mode (`fcmp`, `fext`, `ftoi`, `frem`) and `signal` are dropped. A float `rmw` on a softened
format is refused.
**Alternatives:** a software environment (libgcc's `__fe*` in soft-fp, a global mode word passed to
every routine).
**Why:** neither Bitty8's runtime nor compiler-rt's soft-float keeps flags or modes; refusing says so
rather than computing a different answer. The default environment is the only one C programs without
`<fenv.h>` see.

## D1405. A softened float in the differential check travels as the integer of its bits
*2026-12-17 · `legal/…/diffcheck.sysl` (`soft_routines_ir`, `float_edges`)*

**Decision:** the bench writes every routine softening calls in IR from the table itself: limbs joined
into the integer, `bitcast` to the float, the interpreter's own float operation, and split back;
comparison routines answer by their data. Arguments and results of softened formats pass as integers,
and a result is read back as a float, so NaN payloads are compared as D366 says. `float_edges` holds ±0,
the extreme subnormals, the smallest normal, ±1, 1.5, 2.5, the largest finite either side, ±∞, quiet,
signalling and negative NaNs, and poison.
**Why:** it checks the softening, not the routines (those are checked by the builtins' own checker,
D1411), and it does so on each real table (Bitty8's four limbs, the 48K's pairs).

## D1406. A call through a named convention is lowered once, over the description, from its value signature
*2026-12-17 · `backends.md` § Calls through a named convention · `backend/…/call_lower.sysl`*

**Question:** how does a call on Bitty8 or the 48K become machine code, given conventions that differ per
callee (`b8rt16`, `b8rt64`, `b8rtf`, `c`)?
**Decision:** `lower_call(t, m, f, site)` reads the callee's convention by name (`find_convention`) and the
boundary of its **value signature** (`classify_sig`: `(f32, f32) -> f32` for `__addsf3`, not the limbs
legalisation made of it), then places each argument's limbs as the boundary says. Written once in
`backend`, for every target whose own selection does not lower calls; A64's `calls.sysl` is unchanged.
The value signature comes from the call site: for a routine, from the table's family and the format;
for a C function, its signature before legalisation (R9 carries it through).
**Alternatives:** classify the legalised (limb) signature, as LLVM's `CallingConv` tables see split
`i32` pieces with `isSplit` flags; a per-target `LowerCall` as LLVM writes per target.
**Why:** a convention places *values* (a `long long` goes through a hidden address on Bitty8, two
registers on the 48K): limbs have lost that fact, which is why LLVM needs split flags and per-target
patch-ups. One lowering over data means a new convention is a table entry, not code.

## D1407. Registers a call passes and answers are fixed operands of the call, not copies
*2026-12-17 · `backend/…/call_lower.sysl` (`CallCode.uses`, `defs`, `clobbers`)*

**Decision:** an argument in a register is a fixed use of the call instruction (`in D=%a X=%b`), a result
a fixed def (`out %r=D`), and the registers the convention destroys its clobbers; no copy to or from a
physical register is written. The allocator satisfies the constraints (D129), inserting a move only
where a value must be elsewhere too.
**Alternatives:** LLVM's `CopyToReg`/`CopyFromReg` glued around the call, later coalesced.
**Why:** the copies are pure noise the coalescer must remove, and their gluing is a source of
scheduling bugs; on Bitty8, where D is the only accumulator, a constraint is also the truthful
statement of what the hardware needs.

## D1408. Stack arguments are stored into an outgoing area at the stack pointer by the frame-access role
*2026-12-17 · `backend/…/call_lower.sysl` (`store_at`)*

**Decision:** the frame reserves the largest call's outgoing bytes at the stack pointer (`Frame.out`),
and each stack argument's limbs are stored there by the final form of the frame-access role that
stores that many bytes (by its semantics' width), at the boundary's offset: `ST [SP+4], %a` on Bitty8,
`SW %e, [r15]` on the 48K. A result over an argument (`in_place`, `b8rt64`) is loaded back from the
argument's slot after the call. An offset the form does not reach is refused by name (`argument 128 is
256 bytes from the stack pointer, beyond what 'BStWStk' reaches`); a `byval` copy is refused.
**Alternatives:** pushes (`PUSH` on Bitty8, as b8cc writes), adjusting SP around each call.
**Why:** an area fixed for the whole function keeps every frame offset constant, which the frame
layout (D1355) and the allocator's spill slots assume; it is also what `c`'s "caller removes the
arguments" means with no per-call adjustment. Pushes are a later size optimisation, not a convention.

## D1409. A result through a hidden address lives in a slot of the caller's frame
*2026-12-17 · `backend/…/call_lower.sysl`*

**Decision:** for `RmHidden`, the lowering asks for a frame slot `$ret` of the result's bytes (aligned
to a limb, up to the stack's alignment, D1362), passes its address (made by the frame-address role:
`LEA %ret.addr, [SP+4]`, `ADDI %ret.addr, r15, 0`) where the boundary says (on the stack, or in r1),
and loads the result's limbs from the slot after the call. The callee's answer of the address (`back`)
is not read. An IR `sret` destination is an ordinary pointer argument.
**Why:** the value is the caller's to hold; a slot is the one place that is both addressable and
already in the frame's accounting.

## D1410. Features are groups of alternatives, selected once, read by the description functions as parameters
*2026-12-17 · `backends.md` § Features and subtargets · `backend/…/features.sysl`, `b8/…/abi.sysl`, `b8/…/table.sysl`*

**Question:** how are Bitty8's `-mint32` and `-mdouble=32` (D1003) expressed, without a copy of the
description per combination?
**Decision:** a target lists `FeatureDesc`s (name, group, `abi`, default); `select_features` picks one of
each group, the asked one or the default, and refuses an unknown name (`bitty8 has no feature 'fpu'`),
two of one group (`bitty8: 'int32' and 'int16' are both 'int', and one is in force at a time`) and a
group with neither. Bitty8's groups are `int` (`int16`, `int32`) and `double` (`double64`, `double32`),
all `abi`. `bitty8_abi(features)` gives a `B8Abi` that `bitty8_table(abi)` reads: under `double32` the
table softens `f32` alone and names no `df` routine (b8cc links none); `int32` changes no row and no
rule, since the conventions place values by their size. `B8Abi.guards()` names the symbols b8cc's
objects reference (`__b8_abi_int32`, `__b8_abi_double32`) so that a mixed link fails. The four
combinations are checked end to end: C compiled by cmit under each, classified and legalised
(`driver/tests_b8_features.sysl`).
**Alternatives:** D159's per-target `enum Feature` bitset with implications; a description copy per
ABI (b8cc's multilib); C-level `-m` flags only in cmit.
**Why:** an ABI choice is "exactly one of", which a bitset with implications cannot state and must
check separately; groups make the refusal fall out. D159's bitset remains right for additive ISA
extensions and composes with groups (an extension is a group of one with no default and a "none"
alternative). Parameters, not copies, keep one description to verify.

## D1411. The portable builtins are C in a workspace member, one generic implementation per operation family, checked by the interpreter
*2026-12-17 · `retro-targets.md` § 3 · refines D998 · `builtins/c/softfloat.c`, `builtins/c/intdiv.c`, `builtins/…/tests_check.sysl`*

**Question:** what shape do EMIT's portable builtins (D998) take, and what makes them trustworthy?
**Decision:** a workspace member, `builtins`, holds C sources (`c/softfloat.c`, `c/intdiv.c`) that the
member embeds (`source(name)`), so a driver links them without a path. The routines carry compiler-rt's
names and signatures and the C convention: `__addsf3`…`__divdf3`, `__lesf2`…`__unorddf2`,
`__extendsfdf2`, `__truncdfsf2`, `__fix{,uns}{sf,df}{si,di}`, `__float{,un}{si,di}{sf,df}`, and
`__{,u}{div,mod}di3`. The soft float is one implementation over a format record (width, fraction bits,
bias), with each value as its bits in a `u64`, instantiated by thin entry points for binary32 and
binary64. It uses integers only, with no float operation and no division at all (a quotient is a
shift-and-subtract loop), so it compiles for a machine with neither. It rounds to nearest, ties
to even, keeps no environment and gives the format's canonical quiet NaN. A float-to-integer
conversion out of range saturates and NaN gives 0, which is one defined answer inside compiler-rt's
undefined case (the IR's `ftoi.poison`, which the softening emits, D1403). `si` means `int`, so the
width follows `__SIZEOF_INT__` (Bitty8's `int16`/`int32`, D1410). The checker compiles each file with
cmit, runs every routine in the IR interpreter, and compares against the interpreter's own exact
operation (D366): the format's edges in every pair, plus seeded random values from an LCG whose
exponents cover the whole range, including subnormals. Arithmetic: 1000 cases per routine. Comparisons:
700 per routine, checked against `fcmp` by each family's contract for unordered (1 for `le`, `eq`, `lt`,
`ne`, `cmp`; −1 for `ge`, `gt`). Conversions: 344 or 313 per routine, with the oracle's poison cases
counted and skipped. Division: 2704 pairs per routine, with a zero divisor and `MIN / −1` (poison in the
oracle) skipped. Every check answered 0 wrong. Bitty8 keeps `libb8rt` (D998).
**Alternatives:** *A copy of each routine per format*: twice the code to check, and the bugs that come
from the copies differing. *Berkeley SoftFloat*: D998 refused it. *Routines written in sysl*: they
would need sysl for every target, while cmit already compiles C for each EMIT target, and C is what a
C runtime's users can read. *Checking against the host's FPU*: it would check one target's hardware,
and not the IR semantics that the softening promises.
**Why:** the oracle is the semantics the softening is defined by, so agreement over edges and random
values is the property that matters. A generic core makes the two formats one piece of code to get
right.

## D1430. A run is a tree of choice points, replayed from a script and walked depth first
*2026-12-17 · `interpreter.md` § What a comparison checks · `interp/…/choice.sysl`, `machine.sysl` (`choose`, `run_scripted`) · Decided (Claude, 2026-12-17, D1430)*

**Question:** foundation item 10 asks the interpreter to enumerate a run's choices and compare by set
inclusion. How does one run become a set?
**Decision:** every nondeterministic step is a *choice point* with a number of alternatives; the
machine takes alternative `script[k]` at its `k`-th point and 0 past the script's end, and records each
point's count. `enumerate` replays the function from scratch for each path, depth first: after a run it
finds the deepest point with an alternative left, and the next script is the path up to it with that
point advanced. Alternative 0 is what every run took before, so a caller that does not enumerate sees
no change, bit for bit.
**Alternatives:** *Fork the machine at each point* (snapshot frames, memory and the float environment)
— saves re-running the prefix, but the machine's state is buffers shared by reference, so a snapshot
is a deep copy of memory per point, and a missed field is a silent wrong answer. *Breadth first* — the
same runs in a worse order: a budget would stop with no complete subtree. *Random sampling of paths*
(what `--freeze=random` was) — proves nothing.
**Why:** the interpreter is deterministic given its choices, so replay is exact by construction and
needs no new state; the prefix re-run costs at most the run's length per path, small against the
sets' sizes, and the same mechanism serves every kind of choice.

## D1431. A `freeze` of `i1`–`i8` is enumerated; a wider one, a float's or a pointer's is sampled
*2026-12-17 · `interpreter.md` § What a comparison checks · `machine.sysl` (`freeze`) · Decided (Claude, 2026-12-17, D1431)*

**Decision:** a `freeze` of a poison integer of at most 8 bits has 2^w alternatives: the first is zero,
or the seeded value under `--freeze=random`, and each next one more, modulo 2^w. Anything wider, a
float and a pointer is *sampled*: one alternative (zero or the seeded value, as before), and the run's
set is then incomplete, naming the freeze.
**Alternatives:** *Enumerate `i16`* — 65,536 runs a point; one point is past any useful budget.
*Boundary values for wide freezes (0, 1, −1, the extremes)* — still a sample, so the set stays
incomplete and the cost buys nothing a refutation can use. *Symbolic values* (a frozen value as an SMT
variable, outcomes solved for) — the sound treatment, and a different interpreter; not built.
**Why:** the brief's bound, and the honest one: a set is either every outcome or says why not, and a
comparison against an incomplete set is never a pass (D1436).

## D1432. An arithmetic NaN is held pending and decided where its bits are read; its choices are the canonical NaN and its operands' payloads
*2026-12-17 · `ir.md` § Floating point (D1 narrowed), `interpreter.md` · `machine.sysl` (`pend`, `settled`, `decide`, `keeps_nans`), `choice.sysl` · Decided (Claude, 2026-12-17, D1432)*

**Question:** D1 made a NaN result's sign and payload unspecified: "some quiet NaN". Enumerating every
quiet NaN is 2^52 alternatives, and a choice at every NaN an operation makes multiplies the runs of a
program that never looks at one.
**Decision:** two parts. *The set:* an arithmetic NaN result is the canonical quiet NaN or a NaN
operand's payload, quietened and converted to the result's format (fraction moved to the top of a wider
field, cut from the top of a narrower one), with either sign — IEEE 754 § 6.2.3's propagation, with
the default NaN's sign left open. `ir.md`'s D1 text is narrowed to this set (a spec change). *The
timing:* the machine holds a NaN result *pending* (`IVal.nan`): its words are the first alternative's,
and the operations whose answer does not depend on a NaN's bits — float arithmetic, comparisons,
conversions to integers, `select`, `freeze`, block, region and call arguments to a function with a body
and no variadic area, a return to a caller — keep it pending. Every other operation (`bitcast`, a
store, an atomic, a host call, the entry's return, …) decides it first: a choice point over its
sources. A NaN made from a pending NaN lists it as a source, so choosing that source decides the
operand first and the two agree; `fneg` and `fabs` of a pending NaN read the same one through a sign
operation. A NaN an atomic read-modify-write stores is decided there. At most 4,096 NaNs are held and a
chain of sources is at most 64 long; past either, a NaN is decided where it is made, so deciding never
recurses deeper and memory stays bounded.
**Alternatives:** *Any quiet NaN* (D1 as written) — not enumerable, so every NaN that reaches an
outcome would leave its set incomplete, and no target needs more: x86 and AArch64 propagate an
operand's payload or give a default NaN (x86's negative), RISC-V and AArch64 with `DN` give the positive
canonical one, and a soft-float runtime picks one of these. *WebAssembly's rule* (canonical when every
NaN operand is canonical, else any arithmetic NaN) — still not enumerable. *Decide each NaN where it is
made* — exact too, but multiplies every program's runs by the NaNs it makes, though most are only
compared or converted. *Forget correlation and copy a pending operand's sources* — cheaper, and wrong:
it invents outcomes in which a NaN and the NaN made from it disagree, so a refutation could be false.
**Why:** the set is what every real target produces and keeps `fadd`, `fmul` and `fma` commutative,
which is all D1 needed; deciding at the read makes a NaN cost runs only when its bits are seen, and the
correlation makes the set exactly the program's outcomes — neither more (false refutations) nor fewer
(missed miscompiles).

## D1433. A `cmpxchg` comparing a poison side is a choice point
*2026-12-17 · `ir.md` § Atomics and the memory model · `machine.sysl` (`compares`) · Decided (Claude, 2026-12-17, D1433)*

**Decision:** a `cmpxchg` (or each half of a `cmpxchg.pair`) whose comparison has a poison side has two
alternatives, equal and unequal; the first is the interpreter's old fixed answer (two poison sides
equal, one unequal).
**Why:** the spec already says the poison side is a frozen value, "so the comparison may go either
way"; the fixed answer was an unrecorded choice, and an unrecorded choice makes a set look complete
when it is not.

## D1434. `ptr.from_exposed` is not a choice point
*2026-12-17 · `interpreter.md` § What a comparison checks (a spec change) · applies D91*

**Question:** `interpreter.md` listed "every candidate allocation" of `ptr.from_exposed` among the
choices to enumerate.
**Decision:** it has none to enumerate: the interpreter leaves gaps between allocations, so an address
names at most one live exposed allocation (D91), and where two could touch the IR's rule is angelic —
the provenance that makes the program defined — not a free choice. The page now says so.
**Why:** a choice point with one alternative is noise in every path and every count. If the layout ever
lets two footprints touch, the angelic rule belongs at the first access, not at the cast.

## D1435. A set has a budget of runs, and says why it is incomplete
*2026-12-17 · `interpreter.md` § What a comparison checks · `choice.sysl` (`enumerate`, `Behaviours`) · Decided (Claude, 2026-12-17, D1435)*

**Decision:** `enumerate` makes at most `budget` runs (`CHOICE_BUDGET`, 256: one `i8` freeze, or eight
`i1`s). The set is *complete* when the walk ended by itself; otherwise `unknown` gives the first
reason met: a sampled choice point, `the choice budget of N runs was exceeded`, a run that met more
than 65,536 choice points (what one run records), a run that is inconclusive, or one that could not be
made.
**Alternatives:** *A time budget* — not reproducible. *Stopping at the first sampled point* — the runs
made still refute what lies outside them when the other side is complete, and they still prove
"in the set" for a target's runs, which the fuzzer reports.
**Why:** a budget makes the cost of a comparison bounded and the same on every machine, and the
reason keeps "we did not look" apart from "we looked and it holds".

## D1436. Inclusion: an outcome outside a complete set is a refutation; anything undecided is unknown
*2026-12-17 · `interpreter.md` § What a comparison checks · `choice.sysl` (`included`, `outcome_refines`) · Decided (Claude, 2026-12-17, D1436)*

**Decision:** `included(before, after, refines)` holds each run after to the runs before by the
caller's judgment of a pair (refines, differs, or unknown). A run after that no run before allows is
a *refutation* only when the set before is complete and no pair was unknown; it names the path that
gave it. Otherwise the answer is *unknown*, and so is an inclusion that holds over an incomplete set
after. Only a complete after set, every run allowed, is *proved*. `outcome_refines` is the generic pair
judgment (`interpreter.md`'s refinement on the outcome alone); validation and the fuzzer pass their
own.
**Alternatives:** *Treat an incomplete set as complete* — the source of every false "pass" in sampled
differential testing. *Equality of sets* — refuses every rewrite that removes an outcome, which is
what merging freezes and folding NaNs are for.
**Why:** refinement is inclusion; the three answers keep the claim exactly as strong as the evidence.

## D1437. Translation validation compares sets: a sample that chose is compared, not set aside
*2026-12-17 · `optimizer.md` § Correctness · `opt/…/validate.sysl` (`probe`, `checked`, `pair_refines`, `run_set`) · supersedes D1382's "a choice proves nothing" · Decided (Claude, 2026-12-17, D1437)*

**Decision:** each sample is run as a set before the pass and after it, with D1382's comparison as the
pair judgment (unknown where it proved nothing). A sample is kept when its reference set is complete
and the set moved by `VALIDATION_PAD` is included in it both ways; a pass is refused when the
inclusion is refuted. A refusal between two single runs reads as it did; one between sets names the run
after, by its path, that no run before gives.
**Why:** the samples item 14 set aside were exactly the ones where a pass that mishandles `freeze` or a
NaN would show; with the sets they are checked, at the cost of the sets' runs on those samples only.

## D1438. The fuzzer's oracle holds every run to the reference set; a choice program is proved or left undecided
*2026-12-17 · `interpreter.md` § The fuzzer · `fuzz/…/oracle.sysl` (`judge`, `line_refines`, `in_set`), `reduce.sysl` (`judgment_key`) · supersedes D1019's setting aside · Decided (Claude, 2026-12-17, D1438)*

**Decision:** the reference is the input's set of outcomes. Each IR stage is enumerated and its set
compared by inclusion; each seeded random run, each MIR run and each native run is one outcome, which
must be in the set. A line outside a complete reference set is a disagreement, as before. A program
whose reference made no choice agrees when nothing disagrees, as before (a stage's own sampled choice is
compared by its sample). One whose reference made a choice is `proved` when every set is complete and
included and every single run is in the reference set; otherwise it is `choice`, keyed in a campaign by
what left it undecided: `choice (sampled)`, `choice (budget)`, `choice (other)`.
**Why:** the 1,004 seeds per 20,000 that D1019 set aside are compared now, and the verdict never claims
more than the comparison showed.

## D1439. `Outcome.choices` counts every choice point a run met
*2026-12-17 · `interpreter.md` § What a comparison checks · supersedes D1019's count · Decided (Claude, 2026-12-17, D1439)*

**Decision:** the count is the run's choice points of every kind — `freeze` of poison (sampled ones
too), a NaN decided, a poison comparison — not the `freeze` operations alone.
**Why:** "a run with none is deterministic" is the property callers use the count for, and a decided NaN
or a poison comparison breaks it just as a freeze does.

## D1450. A family is stated as a form, the register operand it varies, and its members
*2026-12-17 · `retro-targets.md` § 2.3 · refines D994 · `backend/family.sysl`*

**Question:** how does a description state a location-polymorphic operand (D994)?
**Decision:** as `family(form, operand, members)` in `TargetDesc.families`. The form is the one that
reads the operand from a register, and it stands for the family. The operand must be a register of a
class that the form only reads. A written or read-and-written operand is refused, and so is an
operand that is fixed, tied or placed, because its register is the point of it. Each member is
another form that computes the same with the value somewhere else. Everything else is derived and
checked: each member's location (D1451), its shape (D1452), its meaning (D1453) and the fold table
(D1454). A family stated twice, a family with no members, a member that is the form itself or is
listed twice, and a form with no semantics or whose semantics never reads the operand are each refused
with their own message.
**Alternatives:** *an operand kind "register or slot or immediate"* on one form: one form would then
have several encodings and several costs, and every pass would have to ask which one is meant. *A
location attribute on each member*: it says again what the semantics already say, and it can be wrong.
*Families found by searching all pairs of forms*: that costs quadratic time on every description, and it
finds coincidences (`OR r, #0` is not a member of a copy).
**Why:** the description author knows which forms belong together, and the semantics knows where each
one reads from. Stating only the grouping and deriving the rest gives one place to be wrong, and a
check catches that.

## D1451. A member's location is the one term that stands for every read of the operand
*2026-12-17 · `retro-targets.md` § 2.3 · `backend/family.sysl`*

**Question:** how is a member's location found without a hand-written attribute?
**Decision:** structurally. The form's semantics, with every read of the operand replaced by a marker,
must equal the member's semantics with one of its terms replaced by the same marker, effect for effect.
Each step is written out with its operands' texts and its width. The term is the location. A read of an
immediate is an immediate. A load from `frame(slot s, read o)`, with `o` an immediate, is a frame object
`s` at offset `o`. Any other load is memory. A term that reads another register, a term that is no
location (`imm & 0xff`), a frame object at a register offset, a frame area other than a slot (`sp + o`,
which no allocation puts a value in), and a term that reads one of the form's other operands are each
refused, with the term in the message.
**Alternatives:** *an SMT proof of equivalence for each member*: this is stronger, but it cannot say
which term is the location, which the fold needs. The run check (D1453) covers meaning. *Matching by
operand names*: names are free in a description; `n` in one form is `imm` in another.
**Why:** term identity is exact, costs one pass over the steps, and finds the location and the address
registers the member owns (the ones its term alone reads) in the same pass.

## D1452. A member has its form's shape except where the location is
*2026-12-17 · `backend/family.sysl`*

**Question:** what may differ between a family's form and a member apart from the location?
**Decision:** nothing that the allocator reads. The member must have the same register operands as the
form, minus the varied one, with the same names, order, directions and kinds. Each class must contain
the form's class, because the allocator places the value before the member is chosen. A register that
only the location term reads (an address, such as `[X+o]`'s `x`) belongs to the member. The constraints
must be the same, apart from those naming the varied operand. The effects must be the same, except
that a memory member may add reads (`[SP+o]` reads `sp`).
**Alternatives:** *any shape, with the allocator re-checking at the fold*: then every pass that rewrites
a form into a member would carry the check.
**Why:** a fold replaces one instruction with another in place, after its other operands have their
registers. Only a member of the same shape can stand there unchanged.

## D1453. Each member is run against its form, and verify_target carries the refusals
*2026-12-17 · `backend/family.sysl`, `backend/verify.sysl`*

**Question:** term identity checks the structure. What checks the meaning, especially the way a value
reaches a frame object?
**Decision:** `family_check` runs each member and its form on the same inputs and compares the end, the
results, the states, the frame bytes and the stores elsewhere. The inputs are each of the form's other
operands at its boundary values; the states at all zeros, all ones and alternate bits; and the value at
the immediate's samples (`imm_samples`, D1297) or at its class's boundary values. A frame member first
has the value put in slot 0 by the description's spill role, on both sides. A spill that changes the
value (or a missing spill role) is a disagreement, reported with the inputs and both outcomes. A memory
member's load answers the value. `verify_target` appends the refusals once the rest of the
description is sound, because a member's run needs sound semantics.
**Alternatives:** *trusting term identity alone*: that misses the spill's half of the fold.
**Why:** the fold is a spill followed by a member's read, so that pair is what must equal the form's
read of a register. Bitty8's 124 members take 15864 runs, the 48K's 10 take 1176, and A64's 8 take 840.

## D1454. The fold table is derived from the families: a member reading a frame object through a twin
*2026-12-17 · `backend/family.sysl`, `backend/alloc.sysl`*

**Question:** which (form, operand) pairs may the allocator turn into a read from a spill slot, and
into what?
**Decision:** `fold_table(t)` has a row for each family member whose location is a frame object, provided
the member is a frame-access twin (it has a `frame_access` role, D1352). That makes the frame pass able
to give it its final form. A row is the form, the place of the varied value among the values it reads,
the member, and the member's slot and offset operands. `fold_into(row, op, slot)` makes the member
instance: the fields the two share are copied from `op`, the slot is set, and the offset is 0. After
`planSpills`, `applySpills` rewrites a folded operation into that instance, with one operand fewer, and
makes no reload. Only uses fold. A def fold (x86's read-modify-write `add [m], r`) waits for a
description that has one. No hand-written table exists anywhere.
**Alternatives:** *LLVM's `X86InstrFoldTables`, tens of thousands of hand-written rows*. *Folding after
allocation in a peephole pass*: the allocator would already have priced the spill as a reload (D994's
point).
**Why:** the table follows from facts the description already states, and the frame pass already
resolves twins, so a fold needs no new machinery past the rewrite.

## D1455. A spill is priced by the reads that still need a register
*2026-12-17 · `backend/spill.sysl`, `backend/live.sysl`*

**Question:** how does the spiller (Braun–Hack MIN, D31) use the fold table?
**Decision:** a read through an operand that the fold table lists needs no register when it is the
operation's only read of that value (`needsReg`). At such an operation, the first value not in W
that is read there is folded: it is marked spilled, no temporary register is taken, and no reload is
made. Eviction ranks a value by its next read that needs a register (`nextRegUse`, with
`regDistances` computed across blocks as `distances` is), and breaks ties by its next read of any kind.
So a value whose remaining uses all fold is the cheapest to spill. A value read twice by one operation
is reloaded. The register distances are computed only when some operation of the function may fold.
A target with no fold rows, like A64 and the 48K, is spilled exactly as before: A64's objects for the
bench programs and cmit's C tests are byte for byte the same at `-O0`, `-O1` and `-O2`.
**Alternatives:** *a separate cost per use in the assignment phase*: the spill decisions are made in
MIN's walk, so the price must be there. *Folding every foldable read, even of a value in W*: that
replaces a register read with a memory read for nothing.
**Why:** this is D994's point. The allocator chooses the location knowing which uses can read it.

## D1456. D994 corrected: selection emits the family's form, and Bitty8's families are 8-bit
*2026-12-17 · `retro-targets.md` § 2.3 · corrects D994*

**Question:** D994 said selection "emits the family on virtual registers" and gave `ADD D, [SP+o]`,
`ADD D, [X+o]`, `ADD D, #nn` as a Bitty8 family. Are both right?
**Decision:** neither, as written. Selection emits the family's form, the register one, which stands
for the family. Extraction already sees each immediate and memory member as its own level-0 rule
(D1296), priced by its cost, so a constant or a memory source is already selected as one. Only the
slot member waits for the allocator, because only the allocator knows where a value lives. Bitty8 has
no 16-bit form whose source is a register (D's operations take `#nn`, `[SP+o]` and `[X+o]` only), so it
has no 16-bit family. Its families are the 8-bit operations `op r, s` and `SUB r, s`.
**Alternatives:** *a family pseudo-instruction in MIR*: every pass before allocation would need to know
it.
**Why:** the register form is already a real instruction with the family's semantics, so naming it is
enough.

## D1457. Bitty8: eighteen families, a frame twin for each 8-bit source
*2026-12-17 · `b8/describe.sysl`, `b8/ops.sysl`, `b8/semantics.sysl`*

**Question:** which of Bitty8's forms are families, and how is a source in a frame object named?
**Decision:** for each of the eight 8-bit operations (`LD`, `ADD`, `ADC`, `SBC`, `AND`, `OR`, `XOR`,
`CMP`) and each accumulator, `op r, s` is a family on `s`. Its members are `op r, #n` (an immediate),
the frame twin (a frame object), and `[SP+o]`, `[X+o]`, `[Y+o]`, absolute and `[[X]]` (memory). `SUB r, s`
has the same members except the immediate, which Bitty8 lacks. The frame twins are the new `BAluF(op,
s, o)` and `BSubF(s, o)`, with frame-access roles to `[SP+o]` within reach and to `[X+o]` past it. A
load's twin is the reload role's own `BLdF`. `BAluF(OLd)` would be the same instruction, so it has no
role and nothing makes it. Fold table: 18 rows of the description's 180 register reads. Of the 57
derived selection rules, 35 use a family form; of their 104 steps, 51 read a source that a spill folds
into with no reload.
**Alternatives:** *one twin per memory form*: only the frame object is a spill's location.
**Why:** on Bitty8 the frame is the register file (§ 2.2), and these are the forms that read it.

## D1458. The 48K: ten families of immediates, and no fold
*2026-12-17 · `k48/describe.sysl`*

**Question:** does the 48K have location-polymorphic operands?
**Decision:** yes, of immediates only: `ADD`, `SLT`, `SLTU`, `AND`, `OR` and `XOR` take their second
source `t` as an immediate in `ADDI`…`XORI`, and `SLL`, `SRL`, `SRA` and `ROL` take theirs as a shift
amount in `SLLI`…`ROLI`. `ROR` has no immediate form. The 48K is a load-store machine, so no member
reads memory and its fold table is empty.
**Alternatives:** *no families on the 48K*: then the check would not hold the immediate forms to the
register ones.
**Why:** the family check (D1453) is a description check worth having even where nothing folds.

## D1459. AArch64: eight families of shift amounts, and no fold
*2026-12-17 · `a64/describe.sysl`*

**Question:** which of A64's forms are families?
**Decision:** a shift by a register (`lslv`, `lsrv`, `asrv`, `rorv`, at each width) with its amount as
an immediate (`lsl`…`ror`). An operation with a shifted second register (`add x0, x1, x2, lsl #3`) is
not a family with its immediate form, because the register's term is shifted and the immediate is not.
Term identity (D1451) refuses it, as it should. No data-processing form reads memory, so the fold
table is empty and allocation is unchanged.
**Alternatives:** *a family on the shifted register, with amount 0*: a family varies a whole operand
and not one value of another operand.
**Why:** this states what A64 has, and it checks it.

## D1470. A fused location is an arena entry naming a sorted, deduplicated, flat, unbounded set of places
*2026-12-17 · `ir.md` § Source locations · `ir/…/func.sysl` (`Loc.first`, `Loc.members`, `Func.fused`, `fuse`, `fuse_all`, `places`, `place_before`) · Decided (Claude, 2026-12-17, D1470)*

**Question:** how a fused location (D22, the user's decision) is stored.
**Decision:** a `Loc` entry of the function's arena with a range (`first`, `members`) into a per-function
pool `Func.fused` of `LocId`s. Members are places — single, not `nowhere`, not fused — at least two,
each place once, sorted by (file, line, column, scope). Fusing flattens and is unbounded; a fusion
whose set equals one operand's returns that operand, so repeated merging into one class does not grow
the arena.
**Alternatives:** MLIR's `FusedLoc` (an interned attribute with optional metadata, nestable); a bounded
set that drops members past N; a separate `LocId` space for sets; a fused location as a tree of pairs.
**Why:** an arena entry keeps every `LocId` reader unchanged (one 32-bit field per operation), a flat
sorted set makes equality and the survival check a merge of sorted lists, and nesting carries no
information a debugger uses. A bound would make the survival check unsound — the dropped member would be
lost by design. Over the bench at `-O2` the pool stays small (the e-graph's classes rarely merge more
than a few operations), so no bound is needed to keep it so.

## D1471. MIR carries the IR function's locations, fused pool and inlined scopes whole
*2026-12-17 · `mir.md` § Selection · `a64/…/select.sysl` (`select_counted`), `a64/…/print.sysl` (`at`) · Decided (Claude, 2026-12-17, D1471)*

**Decision:** selection copies the locations, the fused pool and the scopes, so a MIR location is the
IR's `LocId` and prints in the same form (`#{2:5, 7:3 in 1}`); the scope was dropped before.
**Alternatives:** flatten each fused location to its first place at selection (MIR stays simple, the
debugger sees one line).
**Why:** the object writer, which will read MIR, needs the whole set for line tables and profiles; and
the survival check after selection, allocation and the frame pass needs the scopes to compare places.

## D1472. Printing sorts a fused location's members by the file's name
*2026-12-17 · `ir.md` § Source locations · `ir/…/print.sysl` (`loc_text`, `place_text`) · Decided (Claude, 2026-12-17, D1472)*

**Decision:** in memory members sort by file index; the printer sorts by file name, then line, column
and scope, the function's own file printing unnamed. The parser takes members in any order and refuses
`#{}` and a set inside a set.
**Alternatives:** print in pool order (index order).
**Why:** a module read back may number its files differently; text sorted by name round-trips exactly.

## D1473. The verifier checks every fused location of a function
*2026-12-17 · `ir.md` § Source locations · `ir/…/check.sysl` (`fused_locations`) · Decided (Claude, 2026-12-17, D1473)*

**Decision:** each fused entry, used or not: two members or more, in the pool, none `nowhere`, none
missing or fused, each sorting after the one before. Scope checks read every member; an error at a
fused location names its first place.
**Why:** a malformed set would let the survival check pass a lost place, or print text that does not
parse back; the checks are cheap and the messages name the exact member.

## D1474. A pass tells deletion from loss by declaring it, in a per-pass ledger
*2026-12-17 · `ir.md` § Source locations · `ir/…/func.sysl` (`Func.dropped`, `drop_loc`), `ir/…/survival.sysl` (`drop_block_locs`, `drop_inst_locs`) · Decided (Claude, 2026-12-17, D1474)*

**Question:** D22's check "every location before a pass appears after it, alone or fused, unless the
operation was deleted as dead" — how is "deleted" known?
**Decision:** the pass says so where it deletes: `drop_loc(l)` adds `l`'s places to the function's
`dropped` list, which starts empty for each pass's output (it is not inherited by a function written
again). A place gone and not declared is lost.
**Alternatives:** infer deadness by re-running liveness on the before-function (an operation whose
results were unused, or a block unreachable) — it cannot see a constant fold or an operand rewrite,
which delete live code; a tombstone operation left in the body — every pass would have to skip it;
accepting any loss in a pass marked "may delete" — it hides exactly the bugs the check is for.
**Why:** only the pass knows why the code went; declaring it at that point costs one call, and a
declaration that is wrong is visible in review, where an inference that is wrong is not.

## D1475. The survival check runs after every rewrite on validation's switch
*2026-12-17 · `ir.md` § Source locations · `ir/…/survival.sysl`, `opt/…/validate.sysl` (`validated_write`), `backend/…/pipeline.sysl` (`pipeline_compile`, `pipeline_final`) · Decided (Claude, 2026-12-17, D1475)*

**Decision:** the places an operation in a listed block, or an inlined scope's call, holds before the
pass are compared with those after; a place neither held nor declared deleted refuses the pass:
``@f: pass `p` lost the source location #12:7: no operation holds it after the pass, and the pass
deleted none there`` (all of them, in order, when several). It runs where D1380's validation runs —
every pass-manager and module-phase rewrite — and in the backend after legalisation, flattening,
selection, allocation and the frame pass, when the checkers verify and validate. Selection makes no
MIR function for a declaration, so its check pairs each defined function with its own MIR.
**Alternatives:** a separate switch; an always-on check.
**Why:** one switch means the suites, the bench's compiles and the fuzzer run it with no new plumbing,
and a plain compile pays nothing (the A64 bytes and compile time of a plain `cmit` are unchanged).

## D1476. An e-graph class's location fuses every operation that became one of its nodes
*2026-12-17 · `ir.md` § Source locations · `opt/…/graph.sysl` (`merge_loc`, `written_locs`, `skeleton_loc`, `drop_unwritten`), `opt/…/select.sysl` (`mach_loc`, `mach_emit`) · Decided (Claude, 2026-12-17, D1476)*

**Decision:** a hash-cons hit, a redundant pinned operation or load, an unfrozen value fuse the new
operation's location into the node's; at elaboration each class's location (its nodes' and its unions'
fused) goes to the operation written for its extracted node. A class whose value nothing writes is
declared deleted; a skeleton operation reading a leaf carries the leaf's places. A machine node (a
derived rule's form) holds the fused location of every node its pattern matched, so a `madd` holds the
`add`'s place and the `mul`'s.
**Alternatives:** the first location wins (before); the extracted node's own location only.
**Why:** the extracted node is often not the one the source wrote (a `mul` chosen as `shl`); the
class is what the source wrote, so its places are the honest ones.

## D1477. Inlined-at is the inlined scope's call place, not a chain in every location
*2026-12-17 · `ir.md` § Source locations · `opt/…/inline.sysl` · Decided (Claude, 2026-12-17, D1477)*

**Decision:** keep D877's scopes: an inlined body's places name a scope, whose `#` is the call's place;
the survival check counts a scope's call as held. A callee's fused location is fused again in the new
scope.
**Alternatives:** MLIR's `CallSiteLoc(callee, caller)` per location.
**Why:** one entry per inlined call instead of one per location, and nested inlining is a chain of
scopes already.

## D1478. Legalisation and the structured passes keep each place or declare it deleted
*2026-12-17 · `ir.md` § Source locations · `legal/…/legalise.sysl` (`region`), `opt/…/promote.sysl`, `opt/…/rotate.sysl` (`exit_loc`), `opt/…/module.sysl` · Decided (Claude, 2026-12-17, D1478)*

**Decision:** every operation of an expansion carries the expanded operation's location (it already
did); an unreached block and an operation rewritten to no operation are declared deleted. Promotion
declares the replaced accesses and the code after a block's end; rotation's guard `yield` and latch
`break`, which leave in place of the top test's `break`, fuse its place with their own; the module
phase's fold declares folded operations and unreached blocks.
**Why:** each of these was a loss the check found on the suites or the bench; each is a deletion or a
move the pass knows it makes.

## D1479. Selection fuses what an instruction covers; trap blocks are shared by source position
*2026-12-17 · `mir.md` § Selection, `ir.md` § Source locations · `a64/…/select.sysl` (`fold`, `trap_block`, `trap_place`, `select_or_drop`), `a64/…/calls.sysl` · Decided (Claude, 2026-12-17, D1479)*

**Decision:** an instruction holds its IR operation's location fused with each folded operation's (an
address, an offset, a shift amount, a narrowing `trunc`); a derived form's interior operations arrive
already fused into its operations' locations by the back session (D1476). A trap block is keyed by
the file, line and column of the first place of the check's own IR location (no scope), as the single location was before, and its `brk` holds every sharing check's
location fused. An operation selected as no instruction, a block never reached, and an operation
that waited for its user and was never read (a `va.end`'s address) are declared deleted. A memory operand folded by allocation into its family's memory form (D1450's `foldOp`) keeps
the instruction's location.
**Alternatives:** key trap blocks by the whole (fused) location — more trap blocks, different bytes.
**Why:** the A64 code is byte-for-byte what it was, and the `brk` still names every check that reaches
it.

## D1480. A promoted access that writes nothing is declared deleted
*2026-12-17 · `ir.md` § Source locations · `opt/…/promote.sysl` (`inst`, `write`) · Decided (Claude, 2026-12-17, D1480)*

**Decision:** promotion rewrites a load or store of a promoted slot to a value; when an operation's
rewrite adds no operation, its location is declared deleted.
**Why:** the value it became has no operation to hold a place; the alternative, fusing into the next
user, puts a load's line on an unrelated operation.

## D1490. One function assembler for every description-encoded target
*2026-12-17 · `backend/asm.sysl`*

**Question:** what turns a final MIR function — selected, allocated and framed — into bytes and
relocations on Bitty8, the 48K and every later description-encoded target?
**Decision:** one shared assembler, `assemble_func[T](f, regs, link)`, reading only the description and
the format's link description (`obj.TargetDesc`). It lays the blocks out in the body's order, each
block's start a label, and writes each instruction by the codec (`encode_with`). A function's code keeps
the **greatest common divisor of the target's encoding lengths** as its alignment (Bitty8 1, the 48K 2,
A64 4), so every instruction stays on its grid. `module_code` places a module's functions one after
another at that alignment and hands `obj`'s `assemble` a `Code`, which adds the module's data sections
and the symbol table. A64 keeps its hand-written encoder (`a64/`), whose output does not change.
**Alternatives:** *an assembler per target*: Bitty8 and the 48K would each own a copy of layout,
relaxation and relocation code that the description already determines. *Text out, the project's
assembler in*: it would make EMIT depend on `b8as`/`k48as` at run time and lose the derived checks.
**Why:** everything an assembler needs is already in the description (encodings, guards, ranges), so
the code is target-neutral. This is LLVM's `MCAssembler` without the per-target `MCAsmBackend` and
`MCCodeEmitter`, which the description replaces.

## D1491. Layout grows each instruction from its shortest way and never shrinks it
*2026-12-17 · `backend/asm.sysl`*

**Question:** how is the layout's fixed point found when an instruction's length depends on where its
target is?
**Decision:** each instruction has **ways**: its form's encodings, then the description's relaxations
of it (D1492), ordered by length, encodings first among equals. Every instruction starts at its first
way. A pass computes every address from the current ways, then moves each instruction whose way does
not hold to the next way after it that does. It never moves back. The passes repeat until none moves.
**Termination:** a pass that does not finish moves at least one instruction one way on, and no
instruction has more ways than its form's encodings and relaxations, so there are at most Σ(ways − 1)
+ 1 passes. The toy test `asm_growth_is_monotone_where_a_shorter_way_would_hold_again` has a form whose
short encoding holds only when the branch itself is long (`within(t, 4, 6)` one byte before its target).
Under "each pass takes the shortest way that holds now", that case flips for ever. Here it settles in
two passes. An instruction with no way left is refused, and its shortest way gives the reason
(`'AxNear' at 0: label 't' of 'AxNear': 128 is not within -128 to 127`), with ", and no relaxation of it
reaches" where it had one.
**Alternatives:** *start long and shrink*: not optimal, and it oscillates under the same guards.
*Szymanski's optimal assignment*: optimal only for monotone span functions, and NP-hard once alignment
or guards like D1000's enter. *Recompute from shortest each pass*: does not terminate (the test above).
**Why:** monotone growth is what `k48as` does (`isa79/docs/asm-syntax.md` § Choosing the encoding), so
the images agree. It needs no per-target code, and its termination is a counting argument, not a hope.

## D1492. A relaxation is target data: steps going to the target or past the branch
*2026-12-17 · `backend/asm_desc.sysl`, `backend/asm_check.sysl`*

**Question:** how does a description say what a branch becomes where no encoding of it reaches — above
all a conditional branch with no long form?
**Decision:** `TargetDesc.relaxes` lists `relaxation(form, label, steps)`. Each step is a form, the
operand holding the address, and where it goes: `RxTarget` (the branch's target) or `RxPast` (the
instruction after the relaxation). A conditional branch with no long form becomes **its inverse over a
long jump**: Bitty8's `JZ t` is `JNZ past; JMP t`. The description names the inverse, and the
assembler holds no rule about conditions. Each step is written with its shortest encoding whose guards
do not read the address (`step_encoding`), so a relaxation's length is fixed. The checks refuse:
- a label that is no label;
- another value or label on the branch;
- no steps;
- a step with no address operand, with other value operands, or with no encoding;
- a step whose every encoding reads the address;
- no step to the target.
`relax_proof` runs the branch and the steps from every state of the target's state units and requires
the same destination ("to the target" or "past") and the same results, states and stores. A wrong
inverse (`bz` over the jump in place of `bnz`) is refused with the states that tell it apart.
**Alternatives:** *`relaxes_to` per form* (the earlier spec): one link names a longer form, but it
cannot say "inverse over a jump", which needs two forms and a second destination. *A hook*: it could
not be proved.
**Why:** the sequence is data the proof can check, and the same shape serves every inverted-branch
machine (6502, Z80, Thumb-1).

## D1493. Symbol twins: a symbol and an addend where a final form has an address
*2026-12-17 · `backend/asm_desc.sysl`, `b8/ops.sysl`, `k48/ops.sysl`*

**Question:** Bitty8's and the 48K's forms carry only numbers, so how does final MIR say `CALL puts` or
`LD A, #lo(table+3)`?
**Decision:** like the frame twins (D1352), a **symbol twin** is a syntax-only form with `@operand sym`
(a name, a `GlobalId` or a `FuncId`) and `@immediate add`. A `SymRole` in `Roles.symbols` names its
final form, the operand that holds the address, and the part of it: `.pc_relative()` for a distance,
and `.part(shift, bits)` for the bits from `shift` up (`bits` of them, 0 for all). The assembler writes
the twin as its final form with that operand as zeros, and adds a relocation (D1494). The checks refuse:
- a second role for one twin;
- a twin that is its own final form, or that has an encoding;
- a final form with no encoding;
- a symbol that is no symbol, an addend that is no immediate;
- an operand that holds no address;
- a label that is not PC-relative, or that is a part;
- a part past the address width;
- other operands that differ from the final form's.
`sym_proof` runs the twin at several symbol addresses and addends against the final form with the
operand set to the part the role names, and requires the same end, results, states and stores. In the
proof a jump to the next instruction counts as going on (D1499). Bitty8 has twelve twin shapes (33
forms) and the 48K seven (13 forms).
**Alternatives:** *a symbol operand on every form*: every form would have two shapes, and the frame
twins already show the pattern. *Symbols resolved before encoding*: impossible for an external
symbol.
**Why:** the twin states in semantics what the instruction does with the symbol, and the proof holds
the role to it. A role that names the wrong byte is refused at `verify_target`, not found at link time.

## D1494. A relocation kind is derived from the bits, not listed
*2026-12-17 · `backend/asm_reloc.sysl`*

**Question:** how does the assembler know which relocation kind of a format writes an operand?
**Decision:** by matching bit maps. An encoding sends each bit of the address (through the role's part,
the field's scale and bias, and the pattern's letters) to an instruction bit. A kind of the format's
link description (D565) sends each value bit (through its scale and fields) to a bit of the bytes it
patches. The kind that writes the operand is the first whose map equals the encoding's at some byte,
with the same formula (absolute or PC-relative). A whole address must keep the kind's scale; a part
takes it as 0. The **addend** absorbs the field's bias and, for a PC-relative kind, how far into the
instruction the patched bytes start: Bitty8's `JR` gets REL8 at byte 1 with addend −1 (D1133). An
encoding no kind fits is **local**: a reference through it is refused (`'AxBrS' refers to 'far', and no
encoding of 'AxBr' has a relocation of bitty8-none that writes 't'`). `reloc_table(link, t)` lists every
role and every relaxation's address with the kind it gets, and each target's test asserts the list.
**Alternatives:** *a hand-written `reloc(format, kind)` table* (D161): it can disagree with the
encoding, and nothing would check it.
**Why:** both sides are already data, so the table follows from them. A disagreement cannot exist,
because there is no second statement to disagree with.

## D1495. A relaxation's absolute jump is relocated against its own function
*2026-12-17 · `backend/asm.sysl`*

**Question:** Bitty8's long jump (`JMP nn`) is absolute, so a relaxed branch to a label inside the
function needs an address the assembler does not know. What does it refer to?
**Decision:** the function's own symbol, plus the label's offset as the addend (`3 abs16 main 133`).
No local symbols are made.
**Alternatives:** *a local symbol per label* (as `b8as` writes `main.skip`): more symbols, and the same
image.
**Why:** the function's symbol always exists, and the linker gives the same bytes (checked against
`b8ld`).

## D1496. Bitty8: `JR` relaxes to `JMP`, and each `Jcc` to its inverse over `JMP`
*2026-12-17 · `b8/describe.sysl`*

**Question:** what does Bitty8 do past −126…129 bytes?
**Decision:** `JR t` becomes `JMP t`. `Jcc t` becomes `Jcc' +3; JMP t`, where `b8_inverse` pairs Z/NZ,
C/NC, N/NN, V/NV, LT/GE and GT/LE. All thirteen relaxations are proved (D1492). The 48K's `Bcc`
reaches ±1 MB through its 32-bit encoding (D1000), so it needs no relaxation.
**Alternatives:** none worth having. Bitty8 has no long relative branch.
**Why:** it is what `b8cc` writes by hand.

## D1497. A branch falls through only to the next block
*2026-12-17 · `backend/asm.sysl`*

**Question:** a conditional branch in MIR has two successors and its form one label. Where does the
second go?
**Decision:** a branch whose successors are one more than its form's labels falls through to the last
successor, which must be the next block in the layout. Otherwise it is refused (`'AxBz' falls through
to block 2, which does not follow block 0`). Any other count is refused too.
**Alternatives:** *insert a jump*: that is block placement's job, before the assembler.
**Why:** the assembler writes what it is given, and a missing jump is a bug upstream.

## D1498. A host-made address has its step's width
*2026-12-17 · `backend/sem.sysl`*

**Question:** `eval_sem` held every step's value to its width except frame addresses and symbols. Is
that right?
**Decision:** no, and it is fixed. `SoFrame`, `SoSlotAt` and `SoSymAt` are masked like every other
step, so a 16-bit `sym + add` past 0xFFFF wraps (`sem_an_address_the_host_makes_has_the_steps_width`).
The symbol proof found the bug: `ST [counter−1], A` stored at 0x1040F.
**Alternatives:** *masking in each host*: every host would have to remember to do it.
**Why:** a step's value has its width. That is the vocabulary's own rule (D932).

## D1499. In a proof, a jump to the next instruction is going on
*2026-12-17 · `backend/asm_check.sysl`*

**Question:** a twin of a conditional branch to a symbol must say "jump to `sym` or to the next
instruction" (`select(z, sym, next)`), while its final form says "branch to `t`, or go on". Are those
the same?
**Decision:** yes. The proof reads a jump to the instruction's next address as going on, on both sides.
**Alternatives:** *a conditional jump step in the vocabulary*: a step that exists only to spell this.
**Why:** the two mean the same thing, and the proof compares meanings.

## D1500. The 48K: `%pclo` measures from its own instruction
*2026-12-17 · `k48/describe.sysl`, `k48/semantics.sysl`*

**Question:** `LA rd, sym` is `ADDPC` then `ADDI`, both measuring from the `ADDPC`
(`isa79/docs/object-format.md`), but a twin's semantics can see only its own pc. What does `ADDI d, s,
%pclo(sym+a)` mean?
**Decision:** it adds the low 11 bits of `sym + a − pc`, where pc is its own address. A selector making
`LA` gives the `ADDI` an addend 4 more than the `ADDPC`'s, exactly as `k48as` writes PCLO11's addend. The
proof holds the role to that meaning. The test links `ADDPC table+0; ADDI table+4` to `k48as`'s `LA r2,
table` image byte for byte.
**Alternatives:** *a paired twin of two instructions*: a form is one instruction.
**Why:** it is the object format's own convention, stated as semantics.

## D1501. A twin's addend has the format's addend range
*2026-12-17 · `b8/describe.sysl`, `k48/describe.sysl`*

**Question:** what range does `add` take?
**Decision:** what the format's relocation can hold: −32768…32767 for `.b8o` (a 16-bit wide field) and
the signed 32 bits of `.k48o`.
**Alternatives:** *any i64*: an addend the writer then refuses.
**Why:** an addend the object cannot carry is refused when the twin is made, not when it is written.

## D1510. A description-driven target selects through a shared selector, with no hand code of its own
*2026-12-17 · `backend/select_desc.sysl`, `b8/level.sysl`*

**Question:** `retro-targets.md` § 1 says the retro targets are built as description data, not written
by hand as A64's member was. A64's fallback selector is hand code. How is a description-driven target's
fallback expressed?
**Decision:** a shared selector in `backend/` covers what derivation cannot. That is control flow, block
arguments, `select`, constants, globals and symbol addresses, frame addresses, loads and stores, calls
and returns, the incoming parameters, and the widths at each boundary. It reads only the target's data:
- the rules (derived, level 1, authored);
- the memory and constant forms read from the semantics (D1515);
- the selection roles (D1512);
- the legal table and the conventions.

The keys derivation leaves open go in a per-target list of authored rules (D1511). Bitty8 has **no
selector code of its own**: its `impl Stages` is five one-line members. Hand-written per-target
selector code stays the last resort, and none was needed.
**Alternatives:**
- *A hand selector per target, as A64's*: it repeats control flow and calls in every target, and it is
  code the rule check cannot see.
- *Everything as rules, control flow included*: a block argument, a call's lowering and a branch's
  successors are not patterns over values, and writing them as patterns only moves the hand code into
  a rule language.
- *A generic DAG matcher*: the derived rules already match trees, and the shared selector's
  single-use folding covers the DAG cases Bitty8 meets.

**Why:** a new target written as data should cost only data. Everything Bitty8 computes is either a
checked rule or a role whose shape is checked (D1512), so the selector's own code is the only
unchecked part, and it is shared. LLVM's SelectionDAG fallback is per-target C++ (`*ISelDAGToDAG.cpp`
and `*ISelLowering.cpp`), which is exactly what this avoids. A64 is not moved onto the shared selector
here, and its output is unchanged (69 objects compared with `diff -r`).

## D1511. Authored rules: level-1 lines, marked authored, checked like derived ones
*2026-12-17 · `backend/compose.sysl`, `b8/authored.sysl`*

**Question:** how are the keys that D1331 left authored written, and how are they checked?
**Decision:** in the same line format as the level-1 table (`entry := Form srcs ; … => out`), read by
`authored_rules`, which marks each rule `authored` and names it `authored <entry>`. Every authored rule
goes through the rule check (`check_cases`): exhaustive at 8 bits, at the boundaries above. Each is also
proved by z3, as the level-1 rules are (D1332). Bitty8 authors 19 rules:
- four signed 8-bit compares (bias by `0x80`, then the unsigned compare);
- `ext.s` to 16 bits (`SHL`, then `SBC A, A` copies the sign);
- `and`, `or`, `xor` on 16 bits, one half at a time;
- `shr.s.mod` of 16 bits by 8;
- ten 16-bit compares as values.

The other 6 of the 25 keys D1331 left open are the shared selector's: two `select`s, two loads and two
stores.
**Alternatives:**
- *A separate authored-rule language*: a second format for the same thing.
- *Searching harder for these keys*: the search space for multi-step 16-bit sequences on an 8-bit
  machine is large, and a person writes them in minutes.

**Why:** one format and one check mean an authored rule cannot be trusted less than a derived one.

## D1512. Selection roles: argument, return, call, address, parts, join
*2026-12-17 · `backend/roles.sysl`, `backend/select_roles.sysl`, `b8/describe.sysl`*

**Question:** the shared selector writes things no instruction says: a value arriving in a physical
register, a return of values in registers, a call with its register uses and results, a symbol's
address, a half of a register pair and a pair joined from halves. How does it name the forms?
**Decision:** six roles on `Roles`:

| role | form |
|---|---|
| `arg` | one result placed in a physical-register operand |
| `ret` | a list of values placed in a list of registers; one of `returns` |
| `call` | arguments and results placed in register lists, with a symbol operand; one of `calls` |
| `address` | one result, no operand, a symbol operand |
| `parts` | one result and one operand; the result is an extract of the operand, from a distinct bit |
| `join` | one result and two operands; the result is the first above the second |

`check_select_roles`, run by `verify_target`, refuses each wrong shape by name. Bitty8's are pseudo forms
with semantics (`ARG`, `RET`, `CALL`, `LD p, #sym+off`, `HI`/`LO`, `PAIR`). A part or join role form is
left out of derivation: the selector writes it, and a rule that used it would be one more way to say a
register copy.
**Alternatives:** *passing the forms to the selector as arguments*: then the description would not say
them and the check could not see them.
**Why:** a role is data the description carries and the target check holds, as for copies and spills
(D158).

## D1513. A description-driven target's level is read from its description
*2026-12-17 · `backend/select_level.sysl`, `b8/level.sysl`*

**Question:** what does `impl Level` contain for a target written as data?
**Decision:** nothing of its own. Each fact is read from the description:
- effects: a call or model form is all effects, a load reads, a store writes, a terminator is control;
- targets: labels, plus the fall-through of a conditional branch;
- the class of each operand and result;
- immediates, checked against their operands' ranges;
- the registers a placed operand names;
- arguments at the head of the entry.

The verifier's messages are `desc_check`'s. `B8L` is 20 lines of forwarding.
**Alternatives:** *a hand level per target*: A64's is 300 lines, and every line of it repeats a fact the
description already states.
**Why:** this is the same argument as D1510, one layer down.

## D1514. A value's class is the narrowest that holds its width; a shared register is enough
*2026-12-17 · `backend/select_level.sysl`*

**Question:** which class does the selector give a value, and when does the verifier accept a value of
one class in an operand of another?
**Decision:** a value of `w` bits gets the narrowest class at least `w` wide, and among those the one
with the most registers (Bitty8: `r8`, `r16`). The verifier accepts an operand whose class has the same
width as the form's and shares a register with it. The narrower register set is the allocator's
constraint to meet, not an error.
**Alternatives:** *exact class equality*: every `ADD A, B` would need a copy into `a` and one into `b`
before allocation, and those copies are the allocator's to place.
**Why:** classes before allocation say what a value is. Which register it lands in is the allocator's
decision (`docs/mir.md`).

## D1515. Memory and constant forms are found in the semantics
*2026-12-17 · `backend/select_mem.sysl`*

**Question:** how does the shared selector find the forms that load, store and make constants?
**Decision:** by reading each form's semantics. A memory form is one load or one store of a width, with
an address that is one of: a register, a register plus an immediate, an absolute address, a frame
object plus an offset, or the incoming area plus an offset. A constant form writes one register from an
immediate or a literal and reads nothing. The cheapest that fits is chosen. Bitty8 has 21 memory forms
and 3 constant forms.
**Alternatives:** *roles for each*: Bitty8 alone would need twenty-one entries, each restating what its
semantics already says.
**Why:** the semantics are the description's truth (D930), and a fact derived from them cannot disagree
with them.

## D1516. A description-driven target reads no picks
*2026-12-17 · `b8/level.sysl`*

**Question:** `select_all` receives the back session's picks (D1180). Does the shared selector use them?
**Decision:** no. It chooses by the cheapest matching rule, and `machine_rules` stays `None` for Bitty8.
**Alternatives:** *reading picks*: the picks name A64's rules by index, so a target would need the back
session to run on its own rule set first.
**Why:** this keeps the item bounded. Extraction over the target's own rules can be added when the e-graph
knows them.

## D1517. One MIR printer for every description-driven target
*2026-12-17 · `backend/select_print.sysl`, `b8/describe.sysl`*

**Question:** how is a description-driven target's MIR printed?
**Decision:** `desc_func_text` prints from the forms' templates, with values by their IR names, classes
by the description's names, and a conditional branch's fall-through as `, else ^b`. A part form's
template names its half (`HI`, `LO`), so the printed text says which byte is taken.
**Alternatives:** *a printer per target*: hand code again (D1510).
**Why:** a template is the description's text for the form.

## D1518. Rung 3 runs the selected MIR as rule code; frame memory sits below the address width
*2026-12-17 · `backend/select_run.sysl`, `backend/verify_rules.sysl`*

**Question:** how is selected MIR run against the IR interpreter, and where does the check put frame
objects on a 16-bit target?
**Decision:** `mir_rule_code` turns a selected function into the rule check's code:
- arguments and incoming loads become the code's inputs;
- the return role becomes its exit;
- a not-taken successor becomes a jump.

`check_selected` then runs every function through `run_code` at every input (exhaustively at 8 bits, at
the boundaries above) and compares with the IR interpreter. The check's frame memory used to start at
`0x10000`, above every 16-bit value. That address does not survive a 16-bit register, so a 16-bit
target faulted at 0. It now starts at `rule_mem_base(addr_bits)`: `0x10000` above 16 bits (A64 is
unchanged), and the top half of the address space at 16 bits or fewer (`0x8000`).
**Alternatives:**
- *Running MIR in the interpreter itself*: it would need a second machine model beside the forms'
  semantics, which are already the machine.
- *One memory base for all targets, below 16 bits*: on a 64-bit target a small input could then name
  frame memory.

**Why:** rung 3 needs no new interpreter, and the check now runs at the width the target addresses.

## D1519. An `i1` is extended by the shared selector
*2026-12-17 · `backend/select_desc.sysl`*

**Question:** `ext.u`/`ext.s` of an `i1` has no derived rule (no form reads one bit). Who selects it?
**Decision:** the shared selector. An `i1` is held as 0 or 1 (D1325), so zero-extension widens the
register, and sign-extension widens it and then negates it with the target's negation rule.
**Alternatives:** *an authored rule per width*: the same two steps written once per target.
**Why:** it follows from the representation of an `i1`, which every target shares.

## D1520. A conditional edge carrying values goes through a block of its own
*2026-12-17 · `backend/select_desc.sysl`*

**Question:** a branch form's taken target carries no arguments on Bitty8. How does `br.if %c, ^a(%x),
^b` select?
**Decision:** an edge that carries values is sent to a new block holding only a jump with those values.
The branch targets that block.
**Alternatives:** *copies before the branch*: they would run on both paths and need the allocator to
undo them.
**Why:** this is the usual critical-edge split, and the jump role says the jump.

## D1521. A call's argument is widened to what carries it, its result narrowed by the part role
*2026-12-17 · `backend/select_desc.sysl`*

**Question:** what width does a call argument travel at, and how is a narrower result taken back?
**Decision:** a register argument is widened to the limb. A stack argument is widened to its slot's
bytes, up to a limb, so an `i8` is stored with an 8-bit store. A result arrives in a limb and is cut back
with the part role from bit 0, or a truncating rule where none fits. A declaration is left out of the
selected functions, as A64's selection does.
**Alternatives:** *always widening to the limb*: the stack slot's store would then need a 16-bit form,
where the convention placed one byte.
**Why:** the convention's placement says the width, so the selector reads it from the convention.

## D1522. The shared selector keeps every place as A64's selection does
*2026-12-17 · `backend/select_desc.sysl`*

**Question:** the survival check (D1475) runs after selection. How does the shared selector keep each
operation's source place?
**Decision:** the same way as A64's (D1479). Each instruction gets the location of the IR operation it
was selected for. An operand selected on demand gets its own location, and the location in use is put
back afterwards. An operation folded into another's instruction fuses its place into that instruction's
location:
- a compare folded into its branch;
- an address or constant offset folded into a memory form;
- an operand a rule's pattern covers.

These are declared deleted:
- an operation that selected no instruction holding its place (a `freeze`, a pointer cast, an `assume`,
  a `select` with a poison side);
- every operation of a block the walk never reached.

**Alternatives:** *the place of the operation at the head of each block*: the debugger would then stop
at the wrong line, and the check would refuse it.
**Why:** a description-driven target owes the debugger the same places as a hand-written one, and
sharing the rule means one implementation for every such target.

## D1523. A pure operation waits for its one use, so a rule's pattern can cover it
*2026-12-17 · `backend/select_desc.sysl`*

**Question:** the walk selected each operation in block order. An operand's operation was therefore
already selected by the time its user's rule looked at it, and a pattern covering more than one operation
could never match. That includes Bitty8's derived sign spread `select(trunc(shr(x, 7)), -1, 0)`, which
is one `EXT`. When should an operand's operation be selected?
**Decision:** a pure operation is set aside when its one use is an operand in its own block. Pure here
means arithmetic, negation, bitwise, `not`, a shift, a truncation or an extension. Its user's rule folds
it where a pattern covers it, and fuses its place there (D1522). Otherwise the user selects it on demand,
at the point of use. A `select` is matched against the rules before it is made a diamond.
**Alternatives:**
- *Selecting bottom-up over the whole block*, as a DAG selector does: it reorders more and gains nothing
  here.
- *Leaving patterns to one operation each*: derivation already finds wider patterns, and dropping them
  wastes that work.

**Why:** this is the same discipline as A64's pending operations (D1479). A pattern derivation finds is
only worth its proof if the selector can use it.

## D1540. The global a pointer parameter is sampled with is one whose address escapes
*2026-12-17 · `opt/…/validate.sysl` (`writable_global`, `sample_args`) · supersedes D1381's choice of global*

**Question:** `cmit -O1 --validate cmit/tests/c/state.c` (and `-O2`) was refused: "the pass
'constant-globals' changed what @machine_reset does: on sample 3, (ptr @state_names), it gave ret before
and UB 1 … copy.overlap: its destination: @state_names is constant after". `@state_names` is internal,
only loaded from, and its address escapes nowhere, so `constant-globals` makes it constant (D673);
sample 3 handed `@machine_reset`'s pointer parameter that same global, and the struct copy through the
parameter became a write to a constant. Is the pass wrong, or the sample?
**Decision:** the sample. A global whose address escapes nowhere reaches no parameter: no caller in
the module passes it and none outside can name it, so a run that hands it to a parameter is a context
no program can create, and a pass reasoning over the whole module (`constant-globals`; alias analysis
treating a parameter as unable to reach such a global) is entitled to ignore it. Sample 3 now gives a
pointer parameter the first global that is defined here, not constant, and whose address escapes
(`escaped_globals`: exported, its address stored, passed, returned, or held by another global's
value); with none, a fresh object as before. The A64 output of every compile is unchanged — only
`--validate`'s inputs moved — and the eight `--validate` compiles of `cmit/tests/c` at `-O1` and `-O2`
now pass (`driver/…/tests_validate.sysl`).
**Alternatives:** have `constant-globals` keep a global the validator might pass (a pessimisation
bought for the checker's sake, and wrong in principle: the pass is right); compute the sample from
the module after the pass (the reference and the rewritten run must share their arguments); refuse
only writes the reference did not also make (the reference's write was legal when the global was
writable, so the outcomes genuinely differ — the input is what is impossible); have cmit mark a
`static const` object constant itself (worth doing for its own sake, but it would only hide this
case: a non-`const` static that is never written is made constant by the same pass).
**Why:** translation validation owes the pass exactly the contexts the program can produce; an
input outside them refuses correct optimisations, and every whole-module fact a later pass uses
(escape, constness, alias) would meet the same false refusal.

## D1550. The conformance suite is a workspace member of its own, `conform/`
*2026-12-17 · `conform/`, `backends.md` § The conformance suite · builds D129 (6), D163 rung 7*

**Question:** where does the shared suite live: in `driver/` beside the native tests, in `bench/`
beside the other C corpus, or in a member of its own?
**Decision:** a member of its own, `conform` (module `sh.sysl.emit.conform`): the corpus under
`conform/corpus/`, embedded with `embed_dir` so the test needs no path at run time, and the runner.
Its core imports no target; A64's machine and paths sit in one file of it, and a retro target's
runner member (`b8run/`, `k48run/`) depends on `conform` and builds its own `Machine`.
`sysl test conform` runs the whole corpus on A64's two paths at -O0, -O1 and -O2.
**Alternatives:** *`driver/`* — the driver is A64's path to an object; a target that never links
through it (Bitty8) would have to depend on A64 to reach its own suite. *`bench/`* — the benchmark
measures, the suite checks, and the benchmark is not run by `sysl test`. *A suite per target* —
exactly what D129 (6) rejected: the same program checked differently on each.
**Why:** the suite is the one thing every target shares and none owns; a member of its own is the
dependency shape D129 asks for (targets depend on it, it depends on no retro target).

## D1551. A corpus program writes through `putchar` and ends with a status, and nothing else
*2026-12-17 · `conform/corpus/conform.h`, `corpus.sysl`*

**Question:** what may a program of the corpus call to report what it computed, given that Bitty8
and the 48K will run it with a tiny C library?
**Decision:** `putchar` and the exit status (`main`'s result, or `exit`), nothing more. A C program
includes only the compiler's freestanding headers and the corpus's own `conform.h`, whose `static`
helpers write text, decimal and hexadecimal through `putchar` without depending on the width of
`int` (they run where it is 16 bits). Every value a program computes is written, as hexadecimal bits
where a single wrong bit must show (floats, hashes). A program never writes `printf`, never reads
input, and keeps its status to 0–255. A program whose expected ending is a trap writes nothing first:
a hosted C library buffers standard output, and the signal that stops the program loses the buffer,
so its output would differ by path for a reason that is not the back end's.
**Alternatives:** *`printf`* — the smallest libc has none, and its formatting is libc code, not the
back end's. *A status alone* — one byte says too little about which value was wrong. *A memory dump
read by the runner* — needs a different hook per path (the interpreter's memory, a process's, an
emulator's).
**Why:** the interface every path already has, and the one whose cost a 64 KiB machine can pay.

## D1552. The corpus's file conventions: `<name>.expect`, the `// needs:` line, and five features
*2026-12-17 · `conform/sh/sysl/emit/conform/corpus.sysl`*

**Question:** how is a program's expected outcome recorded, and how does it say what it needs?
**Decision:** beside `<name>.c` or `<name>.ir` sits `<name>.expect`: its first line is `exit <0–255>`
(no leading zero) or `trap`, and every byte after that line is the exact standard output. A program's
first line may be `// needs: <feature> …`, each one of `i64`, `float`, `double`, `varargs` and `wide`
(an IR integer wider than 64 bits), named once. Every entry the reader cannot run is a **problem**,
which fails the suite: a program with no expectation, an expectation with no program, two programs
of one name, an unknown file, an unknown or repeated feature, an empty `needs` line, a malformed first
line. The expectations of the C programs were recorded from clang's builds at -O0 under UBSan (every
check fatal) and at -O2, which had to agree; those of the IR programs from a C twin written with
clang's `_BitInt(N)` and `__builtin_*_overflow`, or worked by hand where the program says so. EMIT's
own output never wrote an expectation.
**Alternatives:** *Two files (`.out`, `.status`)* — twice the files for one fact. *Expectations
inline in comments* — a C comment cannot hold arbitrary bytes. *Unknown features ignored* — a typo
would silently run a program on a machine that lacks what it needs.
**Why:** one file, one fact, readable in a diff; and an oracle independent of the thing it checks.

## D1553. A machine is data plus a list of paths behind one trait
*2026-12-17 · `conform/sh/sysl/emit/conform/runner.sysl`*

**Question:** how does a target plug its paths — its derived MIR simulator, its emulator — into the
runner without editing the runner?
**Decision:** a `Machine` is a name, its features, its pointer width, cmit's `Target` for its C, the
compiler's headers, its optimiser costs, a `Buf[&RunPath]`, and its known failures. `RunPath` has
two methods: `name()` and `run(m, level, budget) -> Ran`, where `m` is the program as the machine's
front end left it at the level (the module phase done, the function passes not) and is the run's own.
The interpreter's path (`InterpPath(costs)`) is shared by every machine; A64 adds `A64Native`; R11's
`b8run/` adds Bitty8's simulator and `b8emu` as two more `RunPath`s and builds a `Machine` with its own
C target (16-bit `int`), pointer width and costs. The runner gives each path a fresh module.
**Alternatives:** *A closure per path* — works, but a path with state (an emulator's image, an SDK)
reads better as a struct. *The runner choosing paths by target name* — every new target edits the
runner. *Paths taking the source* — each would repeat the front end.
**Why:** the one dynamic seam D129 (3) allows, placed where targets differ, and nowhere else.

## D1554. The interpreter path runs the module the optimiser leaves, at the machine's costs
*2026-12-17 · `conform/sh/sysl/emit/conform/paths.sysl`*

**Question:** at -O1 and -O2, what does the interpreter path run: the unoptimised module, or the
optimised one?
**Decision:** the optimised one, exactly as `cmit --emit-ir -O<n>` shows it: the module phase, then
the function passes at the machine's costs, the verifier after each, validation off (as a normal
compile). So the interpreter path checks the front end and the optimiser, and the native path adds
the back end, and a disagreement between the paths at one level points at the back end.
**Alternatives:** *Always the -O0 module* — the optimiser would go unchecked by the suite.
*Validation on* — every function run before and after every pass; it belongs to `--validate` and the
fuzzer, and it would make the suite slow without checking the programs further.
**Why:** each path should add exactly one stage over the last.

## D1555. A64's native path: an EMIT object, EMIT's linker, and the program run on this Mac
*2026-12-17 · `conform/sh/sysl/emit/conform/paths.sysl`*

**Question:** which build does the native path make: cmit's default (Mach-O, the system's linker) or
EMIT's own object and linker?
**Decision:** EMIT's own: `A64Darwin().object(…, OfEmit)` with the checkers on, linked in-process by
`link_files` with libSystem, run by `capture` with the budget's time limit. One native path.
**Alternatives:** *The system's linker* — a `clang` process per program, and a toolchain the retro
targets will not share. *Both* — doubles the native runs to check the object writers, which the
driver's tests already hold to each other (D572).
**Why:** the whole of EMIT's toolchain, no outside tool but libSystem, and the same shape the retro
targets' runners will have (EMIT object, `emit-ld`, run).

## D1556. Endings, and the budget each run gets
*2026-12-17 · `conform/sh/sysl/emit/conform/runner.sysl`, `paths.sysl`*

**Question:** how are the ways a run can end compared across paths, and how long may a run take?
**Decision:** a run ends in `Exit(code)`, `Trapped`, `Crashed`, `Exhausted` or `Broken`, each but the
exit carrying the path's own words. An expected `trap` is met by any `Trapped` (the interpreter's
trap, or SIGTRAP/SIGILL natively); undefined behaviour the interpreter catches and any other signal
are `Crashed`; the interpreter's step or depth limit and the native time limit are `Exhausted`; a
program that does not read, verify, compile or link is `Broken`, and its output is not compared. A
`main` with no result is `Broken` on the interpreter, since natively its status is whatever the
register held; a status is taken modulo 256 on every path. The budget is fifty million interpreter
steps and twenty seconds natively per run; a test passes a smaller one to provoke the limit.
**Alternatives:** *Compare endings as text* — a trap reads differently on every path. *No budget* — a
miscompiled loop hangs the suite.
**Why:** the comparison is of what the program did, in the terms every path can state.

## D1557. A target's known gaps are listed, still run, and must still fail
*2026-12-17 · `conform/sh/sysl/emit/conform/runner.sysl`, `paths.sysl`*

**Question:** what does the suite do with a program a target cannot run yet — A64 refusing `popcnt`
(no SIMD in selection) and wide integers in a signature?
**Decision:** the machine lists it as a `Known(program, path, why)`. The run is made; a failure is
reported on a line of its own (`known failure (why): …`) and counted apart; a run that conforms is a
failure of the suite ("remove the entry"); an entry naming no program or no path is a failure too.
**Alternatives:** *Leave the program out* — the gap disappears from view. *`ignore` the whole level's
test* — hides every other program with it. *Skip by a feature* — features describe programs, not a
target's unfinished work.
**Why:** LLVM's XFAIL with the two checks it lacks: a stale entry and an entry that names nothing
are both caught.

## D1570. The frame pass gives its own register operands their values
*2026-12-17 · `backend/sh/sysl/emit/backend/frame.sysl`, `check.sysl`*

**Question:** a final form may name the stack pointer as a register operand (the 48K's `[r15+o]`), and a
save or restore of the frame may be a value form (Bitty8's `PUSH p` reads `p`, `POP p` writes it). The
frame pass ran after allocation and refused both: it had no value to read for those registers.
**Decision:** the frame pass reads a register's value on entry through the description's arg role — an
instance placed in that register, made at the top of the entry block — and keeps one value per register
as it writes: the prologue's moves of the stack pointer make new values, and every frame access after
them reads the newest. Each epilogue starts from the prologue's values. The stack pointer may hold a
value at a point where the allocator's checker sees two live (the entry's and the moved one); that one
register is exempt from the one-value-per-register check, since only the frame pass writes it. A
description with no arg role, or a save role naming no register, is refused, naming the form.
**Alternatives:** *Leave the stack pointer an implicit operand* — the 48K's forms name it, and its
semantics read it. *Reserve a value for it in the allocator* — the allocator does not know the frame.
**Why:** SSA all the way to the final form, so the final checker and the semantics see what the machine does.

## D1571. A register file made of others is allocated a block at a time, by units
*2026-12-17 · `backend/sh/sysl/emit/backend/alloc_local.sysl`, `alloc.sysl`*

**Question:** Bitty8's D is A and B, an 8-bit value lives in A or B, a pointer in X or Y, and an
operand may want A alone. The decoupled allocator (D31) counts registers per part, which on such a file
can say "fits" where no assignment exists.
**Decision:** a target with any bank that has parts is allocated by the local allocator. A value another
block reads lives across the boundary in its frame slot, stored once after its definition; a block
parameter is a slot, written by its predecessors' edges (an edge leaving a branch with two targets gets a
block of its own). Within a block each group of operations is solved exactly: its operands, results and
every value held across it get registers by a branch-and-bound search over their allowed registers (the
operand's class, a fixed register, the value's class), in which no two values live at one point share a
unit, a value live across a call is in no register the call destroys, and a tied result shares its
operand's register. The search prices moves, reloads, stores, a result placed where its next reader does
not want it, and a held value moved by a copy; registers a callee must save are tried last. A regular
file (A64) keeps the decoupled allocator unchanged.
**Alternatives:** *Extend the coloring with a unit-aware pressure count* — still no guarantee an
assignment exists on an irregular file. *An exact global solver (PBQP, ILP)* — the right next step, and
the search here is its block-local core.
**Why:** correct by construction on any file the description states; the cost is values crossing blocks
in memory, which the exact solver of R12 removes.

## D1572. State binds operations into one group where an allocator's move would break it
*2026-12-17 · `backend/sh/sysl/emit/backend/alloc_local.sysl`*

**Question:** a reload on Bitty8 sets N, Z and V. Where may the allocator put its moves?
**Decision:** an operation reading a state unit that a reload, spill or copy role writes is grouped with
the operation that wrote it, and nothing is placed between them. The read counts only where it is
essential, read off the reader's semantics: `SBC` reads Z only to make its own Z (a sticky borrow chain),
so it binds only where its Z is read later. A read of such a unit that no earlier operation of the block
wrote is refused by name.
**Alternatives:** *Save and restore the flags around every move* — Bitty8 has no cheap way. *Forbid
flag-setting reloads* — the machine has no other.
**Why:** the semantics already says what each form reads; the allocator asks it rather than a list.

## D1573. A file with parts owes no copy between classes; completeness asks spills, reloads and a jump
*2026-12-17 · `backend/sh/sysl/emit/backend/verify_roles.sysl` (spec change to D1224)*

**Question:** D1224 required a copy role between every two classes of one bank and width. Bitty8 copies
only A↔B and D↔pointer; there is no X↔Y, and no copy of a class to itself.
**Decision:** on a target with a bank that has parts, the local allocator moves a value its copies cannot
move through the value's own slot, so `verify_target` asks no class-pair copy there. A regular file still
owes every pair. A copy is found by register (the copy role whose forms' classes hold both registers).
**Alternatives:** *Add copy roles Bitty8 does not have* — through D, clobbering it. *Keep the rule and
leave Bitty8 unallocated* — the rule was the decoupled allocator's, not the machine's.
**Why:** the rule followed from the allocator; with another allocator it follows from that one.

## D1574. The local allocator deletes same-class copies before it allocates
*2026-12-17 · `backend/sh/sysl/emit/backend/alloc_local.sysl`*

**Question:** the selector writes a copy as one fixed-register form (`LD A, B`), which would pin both
values to A and B and force swaps around a join.
**Decision:** every copy between two values of one class is deleted first, its source read where its
result was; the allocator makes each move it needs, by register. (The decoupled allocator deletes the same
copies after it allocates, where both sides ended in one register.)
**Why:** the `HI A` / `LO B` of a join then lands where the join wants it; an 8-bit add returns in six
instructions instead of eleven.

## D1575. An argument, a join and a part write no bytes
*2026-12-17 · `backend/sh/sysl/emit/backend/asm.sysl`*

**Question:** the selector's arg role (`ARG Y`), join (`PAIR D, A, B`) and parts (`HI A, D`) are pseudo
forms. The assembler refused every form with no encoding.
**Decision:** the assembler writes nothing for an arg-role instance, a join whose operands are its
result's register's parts highest first, and a part whose result is a part of its operand's register. A
join or part whose registers are not so is refused, naming the registers: no instruction moves its value.
**Alternatives:** *Delete them after allocation* — their results would have no definition. *Give them
empty encodings* — the decoder and the table tests read encodings as instructions.
**Why:** the same as A64's `MArg`, stated once for every described target.

## D1576. A twin may name its symbol by number and carry placement operands
*2026-12-17 · `backend/sh/sysl/emit/backend/asm_desc.sysl`, `asm_check.sysl`, `b8/…/describe.sysl` (spec change to D1493)*

**Question:** the selector's call (`BCallV`) and symbol address (`BLdWSym`) name their symbol by the
module's number for it; the text assembler's twins (`BCallS`, `BLdWImmS`) by name. The brief asked to
unify `BLdWSym` with `BLdWImmS`.
**Decision:** both are symbol twins of the same final form (`CALL nn`, `LD p, #nn`), written by the same
relocation; the twin's symbol operand may be a number or a name. A twin need not have an addend (it adds
0), and its other operands are the final form's but for placement — a register list, the values it
places, an attribute — which no bits write. A twin whose semantics only models what it does (the call,
whose results its callee makes) is proved by its final form's semantics alone. One form was not deleted:
MIR names symbols by number and assembly text by name, and each twin is the one its source can write.
**Alternatives:** *Give the selector string names* — MIR would carry text its checkers cannot verify.
*Rewrite each call in a finish pass* — two definitions of the same instruction.
**Why:** one relocation path, one final form, two spellings of the operand.

## D1577. Bitty8's frame hook finishes the pseudo forms only the laid-out frame can
*2026-12-17 · `b8/sh/sysl/emit/b8/finish.sysl`*

**Question:** `RET D: %x` and `LD r, [ARGS+o]` need the frame's size.
**Decision:** after the shared frame pass, Bitty8's `frame` hook makes a return of values `RET`, and a read
of an incoming argument `[SP+n]`, `n` the frame's size plus the return address plus `o`; past 255 bytes
it is refused by name.
**Why:** the shared pass lays the frame out once; the target says what its own pseudo forms become.

## D1578. `cmit --target bitty8`: an object per C file, a flat image linked against a sysroot
*2026-12-17 · `driver/…/cli.sysl`, `b8/…/object.sysl`, `cmit/…/sysroot.sysl`, `backend/…/backend.sysl`*

**Question:** how does a user build a Bitty8 program with cmit?
**Decision:** `cmit --target bitty8 --sysroot <dir> file.c… -o prog.bin`. The target's name is its
architecture alone, since it runs on the bare machine (`Os.Bare`). C is Bitty8's ABI (`bitty8()`); the
headers are cmit's own, then the sysroot's `include`. `-c` writes a `.b8o`, `-S` the final MIR with
registers. A link is EMIT's flat linker: the sysroot's `crt0.b8o`, the objects, then `libc.b8a`,
`libb8host.b8a`, `libb8rt.b8a`, by Bitty8's default map, the image spanning memory from 0 with its map and
symbol files beside it. The sysroot is found only by `--sysroot` (no SDK lookup); one without `include` is
refused. The module phase weighs code by the target's own costs.
**Why:** the same command line as the host target, the sysroot b8cc builds, and EMIT's own linker.

## D1579. The runtime and C library are Bitty8's own, built out of tree
*2026-12-17*

**Question:** what runtime and C library does a Bitty8 program link?
**Decision:** the sysroot `b8cc --make-sysroot` builds from the `bitty8` checkout (its `rt` is assembly,
which cmit does not compile; its libc is yalibc configured for 16-bit `int`, unsigned `char`, 64-bit
`double`, which `bitty8()` matches). EMIT's linker reads its `.b8o` and `.b8a` files as they are. A
runner finds the sysroot at `$B8_SYSROOT`, else builds it once into the user's cache.
**Alternatives:** *Compile yalibc with cmit* — preferred later; the runtime's assembly would need EMIT's
text assembler first.
**Why:** the program is held to the same libraries b8cc's programs use, so a difference is the compiler's.

## D1580. `b8run/` waits for sysl to build two packages named `obj`
*2026-12-17*

**Question:** the runner member must reach `b8emu` (`~/dev/bitty8/emu`), and bitty8's workspace has its
own member named `obj`, as EMIT's does. sysl refuses one build holding both: `'obj' names two
directories, …/emit-retro-r11/obj and …/bitty8/obj — a package's modules are named by it, so one
build holds one package called 'obj'`. Neither a declared `obj { workspace = true }` nor a mount of
bitty8's under another name resolves it.
**Decision:** the runner stays out of the workspace until sysl resolves the collision. It is not
written around (vendoring the emulator, renaming EMIT's member, or driving `b8emu` as a process), because
the collision is sysl's to fix (Rule 9). Bitty8's rungs 4 and 5 stand here; 6 and 7 wait on it.
**Alternatives:** *Run the image through the `b8emu` binary* — conformance would parse an emulator's
text, not call its library, and bitty8's own CLI would become EMIT's interface. *Rename EMIT's `obj`* —
a workspace-wide rename to avoid another package's choice of name.
**Why:** a language gap stops the work and is reported.

## D1620. C23 is the default edition, flipped last; `-std` reaches the driver through `sysl.args`
*2026-12-17 · `c23.md` § 1 · amends D52*

**Question:** which edition does cmit compile by default once C23 exists? When does the default
change? And how does a user choose an edition, given that the driver has no `-std` today?
**Decision:** `CStd.C23` (`-std=c23`, `c2x`, `iso9899:2024`) becomes the default, and C99, C11 and C17
stay. The default flips in the last C23 part, once every row of `c23.md § 2` is green. Until then the
C23 parts test with an explicit edition. `-std=<value>` is parsed with `sysl.args`, and a bad value
is refused with the list `STD_VALUES` gives. `gnu23` is refused like every GNU dialect.
**Alternatives:** *Flip first* — every default-mode test in the suites would change meaning part-way
through the work: a K&R definition would become an error, `()` would become `(void)`, and `bool`
would become a keyword. *Keep C17 the default* — the flagship compiler would then default to an
edition that has been superseded.
**Why:** the current standard is the default a C compiler owes. Flipping after the work makes the
flip one reviewed change.

## D1621. `CStd` is ordered, and every edition rule asks `at_least`
*2026-12-17 · `c23.md` § 1, § 3.1*

**Question:** the edition is read at seven sites as `std == CStd.C99` or `std != CStd.C99`. What
should those sites become with four editions?
**Decision:** `CStd` is ordered `C99 < C11 < C17 < C23` and has `at_least(s)`. Every site asks
`at_least(C11)` or `at_least(C23)`, and the first C23 part rewrites them all.
**Alternatives:** *Add `== C23` tests beside the old ones* — `!= C99` would then silently include
C23 where a rule is C11-only by accident. *One feature flag per rule* — a flag table nobody can
check against the standard's editions.
**Why:** a rule of C belongs to an edition and to every later one. The order says that directly.

## D1622. C23's new keywords are keywords only under C23; `_BitInt` is reserved in every edition
*2026-12-17 · `c23.md` § 1, § 3.1 · contrasts with D52*

**Question:** C11's keywords are keywords in every edition. Should C23's be too?
**Decision:** no. `bool`, `true`, `false`, `alignas`, `alignof`, `static_assert`, `thread_local`,
`nullptr`, `constexpr`, `typeof` and `typeof_unqual` are keywords only under C23. `_BitInt` is a
keyword in every edition, because it is a reserved name, and before C23 its use is refused with a
message naming C23. Under C23 the old `_Bool`-style spellings stay keywords that mean the same thing,
and `true` and `false` are 1 and 0 in `#if`. cmit's `stdbool.h`, `stdalign.h` and `threads.h` define
their macros only before C23.
**Alternatives:** *Keywords everywhere, as clang reads `_Static_assert`* — `int typeof;` and
`bool` defined by a program's own typedef are valid C17, and cmit would refuse them.
**Why:** C11's keywords were reserved names in C99, so making them keywords everywhere broke nothing.
C23's are ordinary identifiers to a C17 program, so making them keywords there would refuse valid
programs.

## D1623. Identifier-list definitions and `()` change only under C23
*2026-12-17 · `c23.md` § 3.1*

**Question:** C23 removes function definitions with identifier lists and makes `()` mean `(void)`.
Does cmit apply that in every edition?
**Decision:** only under C23. There, an identifier list is refused with "a function definition with
an identifier list is not supported in C23", and a call passing arguments to a `()` function gets
clang's "too many arguments to function call, expected 0, have N". C17 and earlier keep today's
warnings.
**Alternatives:** *Refuse K&R everywhere* — it is valid C17, and `tests_c99kr` pins its meaning.
**Why:** an edition is a promise about meaning, and the C17 promise includes K&R.

## D1624. Trigraphs are not replaced under C23
*2026-12-17 · `c23.md` § 2.1 row 8*

**Question:** N3220 has no trigraphs. Does cmit keep replacing them under C23?
**Decision:** no. Under C23, `??=` is three characters. Earlier editions replace trigraphs as today,
with their warnings.
**Alternatives:** *Keep replacing them with a warning* — a C23 program's `"??!"` would then change.
**Why:** a C23 string `"what??!"` means what it says.

## D1625. `_BitInt(N)` is an `IntKind` of its own, and is `iN` in the IR
*2026-12-17 · `c23.md` § 3.2*

**Question:** how does cmit represent bit-precise integers?
**Decision:** `IntKind.BitInt(width, signed)`. The type is not promoted, and its rank orders by width,
below a standard type of the same width (§6.3.1.1). `_Generic` keeps it distinct from `int` at 32
bits. In the IR it is `iN` exactly, with the same operation modes cmit uses for `int`. N ≤ 64 needs
nothing new from legalisation, and 65–128 uses the existing limbs and division routines (D95–D99).
**Alternatives:** *Round up to the next standard type in the front end* — it loses the type's
arithmetic at N (wrap at 37 bits) and makes EMIT's any-width integers pointless. *A struct of
limbs* — it hides arithmetic from the optimiser.
**Why:** `_BitInt` is the C feature that EMIT's `iN` was designed to carry. LLVM has `iN` too, but its
legaliser crashes or refuses past 128 bits on most targets. EMIT's carries any width.

## D1626. `_BitInt`'s Darwin layout and argument passing are clang's, as measured
*2026-12-17 · `c23.md` § 0, § 3.2*

**Question:** what are the size, alignment and passing of `_BitInt(N)` on Darwin arm64?
**Decision:** clang's, as measured on this machine:
- size and alignment are the smallest of 1, 2, 4, 8 and 16 bytes that holds N;
- N ≤ 64 passes in one GPR;
- 65–128 passes in the next two GPRs, with no even-register rule, or wholly on the stack;
- results come back in `x0`, or in `x0`/`x1`.
**Alternatives:** *AAPCS64's published `_BitInt` rules for other systems* — they would not
interoperate with the platform's compiler.
**Why:** a type a header can name must pass between cmit and clang objects. Matching the platform's
compiler is the ABI.

## D1627. `BITINT_MAXWIDTH` is a target field: 128 on Darwin arm64, `ULLONG_WIDTH` on Bitty8
*2026-12-17 · `c23.md` § 3.2*

**Question:** how wide may a `_BitInt` be?
**Decision:** each target sets the limit. It is 128 on Darwin arm64, which is Apple clang's
`__BITINT_MAXWIDTH__`, and `ULLONG_WIDTH` on Bitty8, the standard's minimum. The front end, the IR
(up to 8388607 bits) and the interpreter carry no limit of their own. A target whose ABI defines
wider integers raises its field and adds its convention's row.
**Alternatives:** *8388607 everywhere* — a `_BitInt(256)` would have no Darwin ABI, so it could not
cross into clang code, and a header naming it would be a trap. *A fixed 128 in the front end* — it
would bake one platform's limit into every target.
**Why:** the limit is an ABI fact, so it belongs to the target. The machinery stays unbounded, so
raising it is one number.

## D1628. Excess bits are written extended and never trusted on read
*2026-12-17 · `c23.md` § 3.2 · refines D98 for `_BitInt`*

**Question:** AAPCS64 leaves the bits above N unspecified. What does cmit write, and what does it
assume?
**Decision:** it assumes nothing. A parameter, a result and a loaded value are extended from N
before any use that reads past N, and EMIT's `iN` legalisation already does this (D96). It writes
the bits defined: stores and arguments are sign- or zero-extended to the container. `_BitInt`
parameters carry no `sext`/`zext` mark in the IR signature.
**Alternatives:** *Trust the bits* — clang callers leave them arbitrary, as `pass37` shows.
*Write garbage as clang does* — it saves nothing, and it makes a mixed-compiler bug harder to see in
a debugger.
**Why:** be liberal on read, because the ABI demands it, and conservative on write, because it
costs nothing in EMIT.

## D1629. One integer folder, over `sysl.math.bigint`, wrapped to the type's width
*2026-12-17 · `c23.md` § 3.2*

**Question:** integer constants are `i64` and `u64` in the checker. How are `_BitInt(128)` constants
folded?
**Decision:** a constant's value becomes a width-tagged `sysl.math.bigint` value, wrapped to the
type's width after each operation. `fold` is rewritten once over it for every integer type. Array
sizes, case labels, enumerators and bit-field widths still require a value that fits `u64`.
**Alternatives:** *An i64 folder plus a wide one* — two folders would disagree at the boundary.
*A private fixed-width big integer* — the standard library already has one (the user's rule of
2026-12-11).
**Why:** one folder means one place to be right, and the library's small-value path keeps the common
case cheap.

## D1630. `0b`, digit separators and `wb`/`uwb` are C23 only
*2026-12-17 · `c23.md` § 3.2, § 2.4*

**Question:** are binary constants and digit separators accepted under C17, as clang accepts `0b`
with a warning?
**Decision:** no. Under C17, `0b101` keeps today's refusal, and `1'000` keeps lexing as C17 lexes it.
Under C23:
- `wb` gives `_BitInt(N)` with the least N ≥ 2 that holds the value;
- `uwb` gives `unsigned _BitInt(N)` with the least N ≥ 1;
- a literal wider than `BITINT_MAXWIDTH` is refused.
**Alternatives:** *GNU's `0b` in every edition* — cmit refuses GNU dialects in a unit's own file
(D52), and a separator would change the lexing of valid C17 (`'` starts a character constant).
**Why:** the editions mean what they say, the same rule as D1622.

## D1631. `nullptr_t` is a scalar type of its own with a pointer's ABI
*2026-12-17 · `c23.md` § 3.5*

**Question:** how are `nullptr` and `nullptr_t` represented and passed?
**Decision:** they are a new `TypeKind`, `TNullptr`, that is neither a pointer nor an arithmetic
type. Its one value is null, and it is a null pointer constant. It converts implicitly to every
pointer type and to `bool`, and only a null pointer constant or itself converts to it. It is 8 bytes,
aligned 8, and passed and returned as a pointer: `ptr` null in the IR, a GPR on Darwin (measured).
**Alternatives:** *A typedef of `void *`* — `_Generic` could not tell them apart, and §6.3.2.4's
conversion rules would be lost.
**Why:** this is the standard's type, with the platform's representation.

## D1632. `constexpr` reuses the folder and keeps the value on the symbol
*2026-12-17 · `c23.md` § 3.3*

**Question:** how are `constexpr` objects evaluated, and when does one become storage?
**Decision:** the existing folders (integer, float and complex) fold the initializer, and aggregates
member by member. Each value must be exactly representable in its target type: `0.1` into `float` is
refused. The symbol keeps the folded tree, and a name, member or constant-index element of it is a
constant expression. Only an address-taken `constexpr` object is materialised, as an internal
constant global or a local of its storage duration.
**Alternatives:** *An interpreter over the AST* — it would be a second evaluator beside the folder,
and the two would disagree.
**Why:** C23's `constexpr` is deliberately only as strong as constant folding. Reusing the folder
gives exactly that.

## D1633. `typeof` reuses `__typeof__`'s node with an `unqual` flag
*2026-12-17 · `c23.md` § 3.4 · extends D769*

**Question:** how do `typeof` and `typeof_unqual` enter cmit?
**Decision:** they reuse D769's `TypeofType` and `TypeofExpr`, with `unqual: bool`. `typeof_unqual`
drops every qualifier, `_Atomic` included. The operand is evaluated if and only if its type is
variably modified. A bit-field is refused. The keywords are C23 only, and `__typeof__` stays in
every edition.
**Alternatives:** *A new node* — it would duplicate the parsing and the checks.
**Why:** it is one feature with one more flag.

## D1634. `auto` infers only for one plain declarator with an expression initializer
*2026-12-17 · `c23.md` § 3.4*

**Question:** what does `auto` mean under C23?
**Decision:** with no type specifier, one declarator that is a plain identifier and an expression
initializer, the type is the initializer's after lvalue conversion and decay, unqualified. The
declaration's own qualifiers apply on top. Every other shape is refused with clang's wording: a
braced initializer, two declarators, a derived declarator, or an initializer naming the object.
With a type specifier, `auto` is the storage class in every edition.
**Alternatives:** *GNU `__auto_type`'s looser rules* — they are not the standard's.
**Why:** this is §6.7.10 as written, and nothing more.

## D1635. `[[ ]]` is recognised by the parser, not the lexer; C23 only, headers excepted
*2026-12-17 · `c23.md` § 3.6*

**Question:** how is attribute syntax read, and in which editions?
**Decision:** the parser recognises two `[` tokens in a row wherever §6.7.13.2 allows an
attribute-specifier. There is no `[[` token, so `a[[0]]` still parses. Under C17 the syntax is
refused with "attribute syntax '[[ ]]' is a C23 feature", except in a system header, where it is read
in every edition, as D787 and D810 read C23 in headers.
**Alternatives:** *A lexer token* — it breaks nested subscripts.
**Why:** the grammar positions decide, so the parser decides.

## D1636. The standard attributes' effects; `unsequenced` and `reproducible` are not passed to EMIT
*2026-12-17 · `c23.md` § 3.6 · revises D767 for `deprecated` and `warn_unused_result`*

**Question:** what does cmit do with each standard attribute?
**Decision:**
- `deprecated` warns at each use, and `nodiscard` warns of a discarded result. Both are honoured in
  both spellings, so the GNU forms move from Ignored to Honoured.
- `maybe_unused` is accepted and changes nothing, since cmit makes no unused warnings.
- `fallthrough` must directly precede a `case` or `default` label, or it is an error.
- `noreturn` is `_Noreturn`.
- `unsequenced` and `reproducible` belong to the function type and take part in compatibility. They
  are **not** turned into effect facts for EMIT's optimiser.
- Unknown names warn, and `gnu::`/`clang::` go through `attr_use`.
**Alternatives:** *Lower `unsequenced` to an IR "no side effects" fact, as LLVM lowers
`__attribute__((const))` to `readnone`* — a wrong promise becomes a silent miscompile that the
checker cannot see.
**Why:** EMIT infers effects from code it can check. A promise it cannot verify is not a foundation
for transformation.

## D1637. `__has_c_attribute` answers N3220's Table M.1, not clang's values
*2026-12-17 · `c23.md` § 3.6 · revises `dialect.sysl`'s answer of 0*

**Question:** what does `__has_c_attribute` answer?
**Decision:** 202311L for `deprecated`, `fallthrough`, `maybe_unused`, `nodiscard`, `noreturn`,
`_Noreturn`, `unsequenced` and `reproducible`. A `gnu::` name answers 1 where `attr_use` honours or
ignores it, and 0 otherwise.
**Alternatives:** *Clang's values (`nodiscard` 202003, `fallthrough` 201910, `maybe_unused`
202106, 0 for the last two)* — a header testing `>= 202311L` would think cmit lacked what it has.
**Why:** the standard's table is the contract a header is written to, and D764's rule is to answer
with what cmit does.

## D1638. `#embed` is one token carrying bytes, and a byte array's embed is a data blob
*2026-12-17 · `c23.md` § 3.7*

**Question:** how are `#embed`'s bytes carried from the preprocessor to the object file?
**Decision:** the preprocessor emits one `Embed` token holding the bytes, with the `prefix` and
`suffix` tokens around it. The parser reads it as a comma-separated list of `int` constants wherever
such a list is read. An array of character type whose initializer is only the embed is written
straight into the global's data. `-E` prints decimal integers, as clang does. The resource is found
as `#include` finds a header, and `limit`, `prefix`, `suffix` and `if_empty` are honoured. An unknown
parameter makes `#embed` an error and `__has_embed` answer 0. Both are C23 only.
**Alternatives:** *One token per byte* — a megabyte resource would become two million tokens and a
million AST nodes. *A data blob always* — `#embed` may appear in argument lists, where it must be
values.
**Why:** this is the feature's purpose, done at the cost it should have.

## D1639. `__VA_OPT__` in every edition; `#elifdef`/`#elifndef` C23 only
*2026-12-17 · `c23.md` § 3.8*

**Question:** which of the new preprocessor features depend on the edition?
**Decision:** `__VA_OPT__` is read in every edition, since it is a reserved identifier no C17
program can rely on. It gets clang's three refusals, and GNU's `, ## __VA_ARGS__` stays (D786).
`#elifdef` and `#elifndef` are C23 only.
**Alternatives:** *Every addition in every edition* — a skipped C17 group would stop skipping at
`#elifdef X`, and valid C17 would change meaning.
**Why:** what cannot change a valid program goes everywhere, and what can stays with its edition.

## D1640. `u8` characters and strings are `unsigned char` under C23; `mbrtoc8`/`c8rtomb` inline
*2026-12-17 · `c23.md` § 3.11 · extends D779*

**Question:** what types do `u8'c'` and `u8"s"` have, and where do `char8_t`'s functions come from?
**Decision:** under C23 both have type `unsigned char` (measured against clang), and C17 keeps
`char` strings and has no `u8'c'`. `char8_t` is `unsigned char` in `<uchar.h>`, and
`__CHAR8_TYPE__` is predefined. `mbrtoc8` and `c8rtomb` are `static inline` over `mbrtowc` and
`wcrtomb`, keeping pending units in the `mbstate_t`'s tail as `mbrtoc16` already does.
**Alternatives:** *Functions in a cmit runtime library* — the driver links no such library, and D779
already chose inline.
**Why:** this is the standard's type, delivered the way the existing `<uchar.h>` delivers.

## D1641. `unreachable()` traps
*2026-12-17 · `c23.md` § 3.12*

**Question:** what does `unreachable()` lower to?
**Decision:** `<stddef.h>` defines it as `__builtin_unreachable()`, which traps today. The interpreter
reports it at its location.
**Alternatives:** *An IR `unreachable` the optimiser may delete code after* — that is LLVM's
choice, which turns a wrong `unreachable()` into arbitrary behaviour. It stays open for a later
EMIT decision that names the optimisation needing it.
**Why:** a trap is a valid refinement of undefined behaviour, and it is the one a person can debug.

## D1642. Fixed and wide enums leave the header-only rule under C23
*2026-12-17 · `c23.md` § 3.9 · extends D787, D810*

**Question:** D810 and D787 read a fixed underlying type and wide enumerators only in headers. What
happens under C23?
**Decision:** both are read in a unit's own file under C23. An enum without a fixed type takes
§6.7.3.3's rules for values beyond `int`. Under C17 the header-only rule stays.
**Alternatives:** *Header-only forever* — it would refuse C23.
**Why:** they are C23 language now, and the header rule was there only for C17.

## D1643. `{}` initializes every object type, VLAs by a run-time fill
*2026-12-17 · `c23.md` § 3.9*

**Question:** what may `= {}` initialize?
**Decision:** under C23, every complete object type and every VLA. The value is zero, null or +0.0,
recursively, with zero padding. A VLA is lowered as a fill of its run-time size. Under C17 only the
empty struct keeps it (D812).
**Alternatives:** none worth weighing; this is §6.7.11.
**Why:** it is the standard.

## D1644. Labels before declarations and at the end of a block, C23 only
*2026-12-17 · `c23.md` § 3.9*

**Question:** may a label precede a declaration or end a compound statement?
**Decision:** yes under C23 (§6.8.2). It is lowered as a label before a null statement, and jumping
past a VLA's declaration stays refused. C17 keeps its errors.
**Alternatives:** none.
**Why:** it is the standard, and it costs only a grammar change.

## D1645. Unnamed parameters in definitions, C23 only
*2026-12-17 · `c23.md` § 3.9*

**Question:** may a definition's parameter have no name?
**Decision:** yes under C23. The parameter occupies its slot and is never read. C17 keeps "parameter
N of the function 'f' has no name".
**Alternatives:** none.
**Why:** it is the standard.

## D1646. Compound literals take `static`, `register`, `thread_local` and `constexpr`
*2026-12-17 · `c23.md` § 3.10*

**Question:** what do storage classes in a compound literal mean in cmit?
**Decision:**
- `static` makes an internal global with a constant initializer.
- `thread_local` needs `static`, and makes a `thread_local` global (D66).
- `register` forbids taking the address.
- `constexpr` folds the literal as § 3.3 does.

`auto` and `typedef` are refused.
**Alternatives:** none.
**Why:** it is §6.5.3.6.

## D1647. `f(...)` and one-argument `va_start`
*2026-12-17 · `c23.md` § 3.9*

**Question:** how does a variadic function with no named parameter work on Darwin?
**Decision:** `...` may be the only parameter under C23. `va_start(ap, ...)` becomes
`__builtin_va_start(ap, 0)`, and any second argument is ignored. On Darwin every variadic argument is
on the stack, so `va_start` always points at the first stack argument.
**Alternatives:** none.
**Why:** it is §6.7.7.4 and §7.16.1.4, and Darwin's convention makes it free.

## D1648. A compatible redefinition of a tag in one scope names the same type
*2026-12-17 · `c23.md` § 3.9*

**Question:** may a struct, union or enum be defined twice?
**Decision:** under C23, yes, in the same scope, when §6.2.7's member-by-member rule finds the two
compatible. The second definition names the first type. An incompatible one keeps "redefinition of
'struct s'". Under C17 every redefinition stays an error.
**Alternatives:** none.
**Why:** it is the standard's improved tag compatibility, and clang -std=c23 agrees.

## D1649. C23 identifiers are UAX #31 and NFC, and `$` stays out of them
*2026-12-17 · `c23.md` § 2.1 rows 10–11, § 7*

**Question:** which characters may C23 identifiers hold?
**Decision:** XID_Start then XID_Continue, in Normalization Form C (§6.4.2.1). The NFC check uses
`sysl.unicode.normalize(Form.Nfc, …)`. `$` is implementation-defined there, and cmit keeps refusing
it. Earlier editions keep their Annex D tables. The XID property is a **sysl library gap**, so this
part waits on sysl.
**Alternatives:** *A table generated into cmit* — that would be the private copy the standard-library
rule forbids. *Accept `$`* — clang does, but no platform header needs it.
**Why:** this is the standard's rule, built from the library once the library has it.

## D1650. No `__STDC_IEC_60559_*` macro is defined; `FENV_ROUND` is refused
*2026-12-17 · `c23.md` § 3.15 · extends D63*

**Question:** does cmit claim C23's IEC 60559 conformance macros?
**Decision:** no. `__STDC_IEC_60559_BFP__`, `_COMPLEX__`, `_DFP__` and `_TYPES__` stay undefined, as
`__STDC_IEC_559__` is (D63). `#pragma STDC FENV_ROUND` is refused with "'#pragma STDC FENV_ROUND' is
not supported", until EMIT's float operations can carry a static rounding mode.
**Alternatives:** *Define `_BFP__`* — it claims all of Annex F, which D63 declined.
**Why:** a macro is a promise, and cmit makes none it does not keep.

## D1651. Decimal floating point is refused
*2026-12-17 · `c23.md` § 3.15*

**Question:** does cmit implement `_Decimal32`, `_Decimal64` and `_Decimal128`?
**Decision:** no. Each type, the `df`/`dd`/`dl` suffixes and `FENV_DEC_ROUND` draw "decimal floating
types are not supported: cmit does not define __STDC_IEC_60559_DFP__", and the macro stays undefined.
The feature is conditional, so this is conforming.
**Alternatives:** *Implement BID in software* — it needs a new IR type, legalisation, interpreter and
folding support, and a TS 18661-2 math library, with no platform ABI (Apple defines none), no
libSystem support and no clang to interoperate with.
**Why:** there is no use on the platform, and the cost is the size of a backend. It is reopened when a
target or a user needs it.

## D1652. The Annex H interchange types are refused; `_Float16` stays as D775 has it
*2026-12-17 · `c23.md` § 3.15*

**Question:** does cmit provide `_FloatN` and `_FloatNx`?
**Decision:** no. Each draws "'_FloatN' is an ISO/IEC 60559 interchange type, which cmit does not
provide (Annex H)", and `__STDC_IEC_60559_TYPES__` stays undefined. `_Float16` stays declared and
incomplete (D775).
**Alternatives:** *`_Float32` as a distinct `float`* — Annex H asks for the whole library family with
it.
**Why:** it is optional, and partial support would be a false claim.

## D1653. Who supplies each header, and version macros only where the header is whole
*2026-12-17 · `c23.md` § 3.16 · extends D776*

**Question:** what does cmit supply on Darwin for C23's library, and when does it define
`__STDC_VERSION_X_H__`?
**Decision:**
- cmit's own headers: `stdbit.h` and `stdckdint.h`.
- cmit's existing headers gain their C23 content.
- New `#include_next` wrappers for `string.h`, `stdlib.h`, `time.h` and `wchar.h` add, as `static
  inline` or builtins, what libSystem lacks: `memset_explicit`, `memalignment`, `free_sized`,
  `free_aligned_sized`, `strfrom*`, `timespec_getres` and the generics.
- A header defines its version macro only when all of its C23 content is present, so `stdio.h` and
  `inttypes.h` get none.
**Alternatives:** *Define every version macro* — it lies to feature tests. *A cmit runtime archive* —
it is a new link step for a dozen small functions.
**Why:** a feature test must be answered truthfully (D764), and inline wrappers are D779's proven
pattern.

## D1654. `<stdbit.h>` is cmit's, one type-generic builtin per family over `clz`/`ctz`/`popcnt`
*2026-12-17 · `c23.md` § 3.14*

**Question:** how are the 14 `stdc_*` families built?
**Decision:** one checker builtin per family, `__builtin_stdc_<family>`, is generic over the unsigned
types §7.18 allows. It lowers at the operand's width to EMIT's `clz`, `ctz` and `popcnt`, which are
total at zero, so no zero test is needed where the table has none. The typed functions are `static
inline` over it, and the generic names are macros. Constants fold. `bit_ceil` gives 0 where the
result does not fit, which is cmit's choice where §7.18.16 gives none. The endian macros are 1234,
4321 and the little one.
**Alternatives:** *Header code with shifts and masks* — the optimiser would have to recognise idioms
that the IR has as operations.
**Why:** the IR already has the operations, so the header names them.

## D1655. `<stdckdint.h>` is cmit's, over new `__builtin_ckd_*` with the standard's constraints
*2026-12-17 · `c23.md` § 3.13*

**Question:** may `ckd_add` and its kin be `__builtin_add_overflow`?
**Decision:** no. They are new builtins sharing its lowering (`overflow`, the least common width and
`add.flag`, `sub.flag` and `mul.flag`). They refuse what §7.20.1p3 forbids: plain `char`, `bool`, a
bit-precise or enumerated operand or result, and a non-modifiable result. `__builtin_add_overflow`
keeps clang's looser rules.
**Alternatives:** *Clang's header, which maps straight to the GNU builtins* — it accepts `_BitInt`
and `enum` operands, which the standard forbids.
**Why:** the standard's constraints, at no cost in code.

## D1656. The qualifier-preserving library functions are `_Generic` macros over the SDK's
*2026-12-17 · `c23.md` § 3.16*

**Question:** how does cmit give `strchr` and its kin C23's `const`-preserving results?
**Decision:** under C23, cmit's wrappers define each one as a `_Generic` on the first argument over
the SDK's function, giving a `const`-qualified result for a `const` argument. The parenthesised name
still reaches the function.
**Alternatives:** *Leave the SDK's prototypes* — `strchr` on a `const char *` would still return
`char *`, which is not C23.
**Why:** it is the standard's behaviour, built from the existing functions.

## D1657. libSystem's gaps are recorded, not patched
*2026-12-17 · `c23.md` § 3.16*

**Question:** libSystem's `printf` lacks `%b` and `%wN`, its `strtol` lacks `0b`, and its `<math.h>`
lacks some C23 functions. Does cmit fill these in?
**Decision:** no. They are listed in `cmit.md` as known non-conformance of the hosted implementation
on Darwin. The language and the freestanding headers are claimed in full.
**Alternatives:** *Wrap `printf` and `strtol`* — it would be a second formatting engine inside the
compiler, and would still differ from what libSystem prints.
**Why:** the C library belongs to the platform (D776). Recording the gap is honest, and patching it
would be a fork.

## D1658. Darwin passes a 65–128-bit integer in the next two GPRs; `aarch64.md`'s D124 is corrected
*2026-12-17 · `aarch64.md` § The calling convention, `c23.md` § 3.2 · corrects D124*

**Question:** D124 says a `cc c` integer wider than 64 bits takes "an even register pair on Darwin".
Is that right?
**Decision:** no. Measured on this machine, `__int128` and `_BitInt(100)` after an `int` arrive in
`x1`/`x2`, and one that no longer fits in registers goes wholly to the stack. The A64 part that
places these integers follows the measurement and corrects `aarch64.md`'s sentence. It measures the
stack slot's alignment before it builds.
**Alternatives:** *AAPCS64's even-pair rule* — it is what other systems do, but Darwin does not,
and clang's objects would disagree.
**Why:** the spec was wrong (the user's rule of 2026-12-07), and the platform's compiler is the
oracle.

## D1659. How conformance is shown; the corpus gains a `c23` need
*2026-12-17 · `c23.md` § 4 · amends D1552*

**Question:** what shows that cmit is a conforming C23 compiler, and under which licences?
**Decision:**
- cmit's own per-clause tests are the primary evidence: every inventory row, with exact
  diagnostics.
- The `conform/` corpus gains C23 programs, with a sixth `// needs:` feature, `c23`, which the runner
  passes as `-std=c23`. Expectations are recorded from clang -std=c23 under UBSan and at -O2.
- clang's `test/C/C23/` (Apache-2.0 WITH LLVM-exception) is read and rewritten, not vendored.
- c-testsuite (mixed licences) and csmith (BSD-2-Clause) run out of tree after the default flips.
- The LLVM test-suite and yarpgen are not adopted.
- GCC's torture tests (GPL) are not adopted, and are an open question for the user.
**Alternatives:** *Vendor clang's tests* — it would mix licences in an ISC tree and assert clang's
wording, not cmit's. *A commercial suite* — none is available.
**Why:** evidence is written per clause, in EMIT's tree, under EMIT's licence, with oracles
independent of cmit.

## D1660. C23's keyword spellings are read as their C11 spellings
*2026-12-17 · `c23.md` § 3.1 · refines D1622*

**Question:** C23 makes `bool`, `alignas`, `alignof`, `static_assert` and `thread_local` keywords
and keeps `_Bool`, `_Alignas`, `_Alignof`, `_Static_assert` and `_Thread_local` as alternate
spellings of them (§6.4.1p2). Where does the parser learn that the two are one keyword?
**Decision:** at the token, as GNU's alternate spellings already are (D769). Under C23 `convert`
makes each new spelling a keyword token whose text is the C11 spelling (`c23_keyword`), so the parser
and the checker have one keyword to know. `true` and `false` keep their own text. A diagnostic names
the C11 spelling (`'_Thread_local' is only allowed on variable declarations` for a `thread_local`
parameter).
**Alternatives:** *Teach every parser site both spellings* — some forty sites, each a chance to miss
one. *Make the C23 spelling canonical* — every diagnostic of every edition would change for a
C17 program that wrote `_Bool`.
**Why:** the standard says the spellings are one keyword, and one place in the front end says so too.
The cost, a C11 spelling in a message about a C23 spelling, is a wording matter that a spelling
carried on the token can settle later without touching the parser.

## D1661. `()` under C23 is refused with cmit's prototype wording, not clang's
*2026-12-17 · `c23.md` § 3.1 · amends D1623's wording*

**Question:** D1623 gave a call with arguments to a `()` function under C23 clang's text, "too many
arguments to function call, expected 0, have N". cmit already has a text for a call that does not
match a prototype.
**Decision:** under C23 `()` makes exactly the type `(void)` makes, so the call gets exactly what a
`(void)` function's call gets: "the function 'f' takes 0 arguments, not N". The test holds the two
equal.
**Alternatives:** *clang's text for `()` alone* — a second message for the same type, which would
need the parser to remember how an empty list was spelled.
**Why:** one type, one diagnostic.

## D1662. C23's keyword list grows with the part that gives each keyword its meaning
*2026-12-17 · `c23.md` § 3.1 · refines D1622*

**Question:** D1622 lists `nullptr`, `constexpr`, `typeof` and `typeof_unqual` among C23's keywords.
Part 1 gives them no meaning. Are they keywords under C23 from part 1 on?
**Decision:** no. `c23_keywords` holds the seven part 1 implements (`bool`, `true`, `false`,
`alignas`, `alignof`, `static_assert`, `thread_local`), and each later part adds its keyword with its
meaning. Until then each is an identifier in every edition.
**Alternatives:** *All of them now* — `int typeof;` would be refused under C23 with "expected a name
to declare", a message that says nothing about why.
**Why:** a keyword without a meaning only makes worse errors. By the time the default flips (D1620)
the list is whole.

## D1663. `_BitInt` is refused in every edition until it is built, and read as `int` after
*2026-12-17 · `c23.md` § 3.1 · refines D1622*

**Question:** `_BitInt` is a keyword in every edition (D1622), refused before C23 with a message
naming C23. Under C23, before the part that builds it, what does it do?
**Decision:** under C23 it is refused with "'_BitInt' is not supported"; before C23 with "'_BitInt'
is a C23 type; compile with -std=c23". Either way the parser takes `_BitInt` and its parenthesised
width and reads the specifier as `int`, so the rest of the declaration parses.
**Alternatives:** *Let it fall through as an unknown keyword* — "expected a type, found '_BitInt'"
under C23, which blames the program for valid C.
**Why:** a refusal names what is missing. The `_BitInt` part replaces the C23 branch.

## D1664. `true` and `false` are an expression of their own, `BoolLit`
*2026-12-17 · `c23.md` § 3.1*

**Question:** how does the tree hold C23's `true` and `false`?
**Decision:** a new `ExprKind.BoolLit(value)`, which the checker types as a `bool` constant 1 or 0
(§6.4.4.6p3) and the printer prints as written. In `#if` the two are 1 and 0 under C23 and
identifiers, so 0, before it (§6.10.2p13).
**Alternatives:** *A cast `(_Bool)1` built by the parser* — the printer would print a cast the
program never wrote, and a diagnostic would quote it.
**Why:** the tree says what the program said. The cost is one arm in each of five matches.

## D1665. A false `static_assert` without a message says only that it failed
*2026-12-17 · `c23.md` § 3.1*

**Question:** what does a false one-argument `static_assert` say?
**Decision:** "static assertion failed", with no colon. With a message it stays "static assertion
failed: <message>", an empty message keeping its colon.
**Alternatives:** *Quote the expression, as clang's "due to requirement" does* — cmit's printer
re-spells expressions, so the quote would not be the program's text.
**Why:** the message is the program's; without one there is nothing to add.

## D1680. Before C23 the new literals are refused by name where C17's reading is already an error
*2026-12-18 · `c23.md` § 2.4, § 3.2, § 3.11 · refines D1630 and D1640*

**Question:** D1630 keeps `0b101` refused and `1'000` lexed as C17 lexes it, and D1640 gives C17 no
`u8'c'`. Is each refused with C17's own message, or with one naming C23?
**Decision:** with one naming C23, in part 1's shape (D1663: "'_BitInt' is a C23 type; compile with
-std=c23"), but only where the C17 reading of the source is itself an error, so no valid C17 program
changes:
- a spelling that is a good C23 binary constant: "a binary constant is C23; compile with -std=c23";
  a `0b` spelling C23 refuses too (`0b2`, 65 ones) keeps C17's "invalid suffix";
- a number written against a character constant (`1'0'0`, the pieces dropped after the first
  number) or against an unterminated one (`1'000;`): "a digit separator is C23; compile with
  -std=c23", once;
- the name `u8` written against a character constant, where `u8` is no macro: "a 'u8' character
  constant is C23; compile with -std=c23", the constant then read as C17's `int`;
- a `u8` string literal is valid C17 and stays an array of `char`, silently.
"Written against" is the source spans touching, so `1 '0'` and `u8 'a'` keep C17's parse errors and
`#define u8 (unsigned char)` keeps `u8'a'` valid C17.
**Alternatives:** *clang's extension with a warning* — D1630 already refused it: cmit has no GNU
dialect in a unit's own file. *C17's messages alone* — "missing terminating ' character" for `1'000`
blames a quote the programmer never meant as one.
**Why:** an error that names the edition says how to fix it, and only programs that were already
wrong see a different message.

## D1681. A digit separator belongs to the pp-number; the constant checks where it stands
*2026-12-18 · `c23.md` § 2.4 · extends D1630*

**Question:** where are separators recognised and checked, and does the tree keep them?
**Decision:** under C23 the lexer continues a pp-number over `'` followed by a digit or an identifier
character (§6.4.8), so `0x'1` and `1'u` are one pp-number each, as the standard's grammar has them. The
constant (`separator_problem`) then refuses a separator that does not stand between two digits of one
sequence, with clang's "digit separator cannot appear at start/end of digit sequence"; the digits are
hexadecimal after `0x` up to a `p`, binary after `0b`, and decimal elsewhere, so `0x1p1'f` is refused
(the `f` is a suffix) and `0'7` is octal 7. The spelling is kept as written in the token and the tree,
so the printer prints `1'000`; the readers of a value (`parse_int`, `float_constant`) read it with the
separators taken out.
**Alternatives:** *Strip the separators in `convert`* — one place, but the printer and every message
would show a spelling the program never had (the D1664 rule: the tree says what the program said).
*Refuse a misplaced separator in the lexer* — the standard makes `0x'1` a pp-number, so `#` must
spell it whole.
**Why:** the standard's split between pp-number and constant, kept; and the value readers are two.

## D1682. A binary constant is never floating, and its errors are octal's and hex's
*2026-12-18 · `c23.md` § 2.4*

**Question:** what are `0b`, `0b2`, `0b1.0` and `0b1e1`?
**Decision:** `0b` (no digit) is "'0b' has no digits after its '0b'", as `0x` is; a decimal digit
past 1 is "invalid digit '2' in the binary constant '0b2'", as octal's 8 is; and `is_float_spelling`
answers no for a `0b` spelling, so `.` and `e` are an integer's bad suffix ("invalid suffix '.0' …").
**Alternatives:** *Let `0b1e1` be a bad floating constant* — C has no binary floating constant, and
"'0b1e1' is not a valid floating constant" points at a form that does not exist.
**Why:** each message names what the program wrote and what it should be.

## D1683. A `u8` character constant is one UTF-8 code unit, unsigned in `#if` too
*2026-12-18 · `c23.md` § 3.11 · extends D1640*

**Question:** what is `u8'c'`'s value, which spellings are refused, and is it signed in `#if`?
**Decision:** its value is its one byte, 0 to 255, of type `unsigned char`. A character that is
several UTF-8 units (`u8'é'`, `u8'é'`) is refused with clang's "character too large for
enclosing character literal type", two characters with clang's "Unicode character literals may not
contain multiple characters", and an escape past a byte as a plain constant's escape is. In `#if` it
is unsigned (§6.10.2p4: an unsigned type acts as `uintmax_t`), so `-u8'a' < 0` is false, as
`char16_t`'s `u'a'` already is.
**Alternatives:** *Signed in `#if`, as `int` after promotion* — `#if` does not promote; the standard
reads the type, and `unsigned char` is unsigned.
**Why:** the standard's type, and clang's messages where the condition is the same.

## D1684. A C23 `u8` string is a `StrEnc` of its own, `Utf8`
*2026-12-18 · `c23.md` § 3.11 · extends D1640*

**Question:** C23 gives `u8"…"` `unsigned char` elements and C17 `char`, with the same bytes. How does
the tree carry the difference?
**Decision:** a fifth `StrEnc`, `Utf8`, which `convert` gives a joined `u8` literal under C23 only.
It is stored as `Narrow` is (unit 1), its element is `unsigned char`, any character array takes it
as it takes a plain string, and the printer writes it back with its `u8`. Under C17 a `u8` literal
stays `Narrow`, so nothing before C23 changes.
**Alternatives:** *A flag beside `Narrow`* — every site that tells encodings apart would need to ask
two things; an enum case makes a `match` that forgets it fail to compile.
**Why:** an encoding is what decides the element type, so the type difference lives there.

## D1700. A constant's value is the integer itself, a `BigInt`, from the spelling to the folder
*2026-12-18 · `c23.md` § 3.2 · implements D1629*

**Question:** D1629 moves the folder onto `sysl.math.bigint`. What does a constant's value look like
on its way there, and what do the places that need 64 bits get?
**Decision:** `IntConst.value`, `IntLit`'s value, `EInfo.value` and `Typed.value` are a `BigInt`
holding the integer itself, in its type's range: `ULLONG_MAX` is 2⁶⁴ − 1, not the pattern -1. The
parser's token keeps the low 64 bits, so the parser reads the spelling again for `IntLit`
(`int_constant_value`). `Target.wrap_value` converts at any width, and `fold` is one function over it
for every integer type. An array's size, an enumerator, a bit-field's width and an alignment go
through `constant`/`typed_constant`, which refuse a value outside `long long`'s range (an unsigned
type: `unsigned long long`'s) with "<what> (<value>) does not fit in 64 bits". A `case` label and a
`_BitInt` width read the whole value (`big_constant`), so a `switch` on `unsigned _BitInt(100)` takes
a label past 64 bits. The lowering reads a value's 64-bit pattern (`low64`), as before.
**Alternatives:** *Keep `i64` and add a wide value beside it* — two representations, two folders at
the boundary, which D1629 rejects. *Carry the `BigInt` in the token* — every token would pay for a
field only integer constants use.
**Why:** the integer itself makes every comparison and every division correct without asking
whether a negative pattern is an unsigned value, which is where the old folder's special cases lived.

## D1701. `_Atomic` on a bit-precise type is refused
*2026-12-18 · `c23.md` § 3.2*

**Question:** C23 allows `_Atomic _BitInt(N)`. Does cmit?
**Decision:** no: "_Atomic cannot be applied to integer type '_BitInt(32)'", clang's text, for the
qualifier and the specifier at every width.
**Alternatives:** *Accept it, padded as D56 pads other atomics* — Apple clang refuses every width, so
there is no platform layout or lock-free answer to match, and an object shared with clang code could
not be declared on both sides.
**Why:** an atomic's layout is an ABI fact (D56), and the platform has none for this type yet.

## D1702. Floating constants convert to a bit-precise type saturated; the other way rounds once
*2026-12-18 · `c23.md` § 3.2*

**Question:** how does the folder convert between a floating value and a `_BitInt` of up to 128 bits?
**Decision:** a floating value converts toward zero, saturated at the type's range, a NaN to 0, as
cmit's conversions to the standard types saturate (`int_of_float`). A bit-precise value converts to
`float` or `double` rounded once, to nearest and ties to even: past 64 bits the top 64 bits are kept
with every lower set bit folded into the last of them (a sticky bit), converted, and scaled back by
`scalbln`. Both formats hold fewer than 63 bits, so the sticky bit decides exactly what the whole
value would.
**Alternatives:** *`to_real` and then `f32`* — rounding twice misrounds a `float` near a tie. *Wrap
an out-of-range floating value as the integer conversions wrap* — the behaviour is undefined, and
saturation is what the generated code for the standard types already does.
**Why:** one rounding is the hardware's rule, so the folded value is the one the program would compute.

## D1703. The most negative value divided by -1 is no constant at any width
*2026-12-18 · `c23.md` § 3.2 · behaviour change*

**Question:** the old folder refused `LLONG_MIN / -1`, because the host would trap, but folded
`INT_MIN / -1` to `INT_MIN`. What does the one folder do?
**Decision:** for every signed type, `/` and `%` of its most negative value by -1 are not constants
(§6.5.5p6: the quotient is not representable), so `_Static_assert((-2147483647 - 1) / -1)` is refused.
**Alternatives:** *Wrap as `+` and `*` wrap* — the old `int` behaviour; but a rule that depended on
the host's word size is not one worth keeping.
**Why:** one rule at every width, and it is clang's: neither is an integer constant expression there.

## D1704. `signed` and `unsigned` stand on either side of `_BitInt`; widths below the least say so
*2026-12-18 · `c23.md` § 3.2*

**Question:** which words may stand beside `_BitInt`, and what does a bad width say?
**Decision:** `signed` or `unsigned`, once, before or after it; a type word before it makes "'long
_BitInt' is not a type", cmit's wording for a bad combination, and one after it "'long' after another
type specifier", as after a struct. A second `_BitInt` is "'_BitInt' after another type specifier".
The widths take clang's three texts; a negative width says "must have a bit size of at least 2" (or 1)
where clang reads it as huge and says "greater than 128". A non-constant width says "the width of a
'_BitInt' must be an integer constant expression".
**Alternatives:** *clang's "'long _BitInt' is invalid"* — cmit already says "is not a type" for every
other bad combination.
**Why:** the message names the rule the program broke: a negative width is too small, not too large.

## D1705. The `*_WIDTH` macros: the predefined ones always, `<limits.h>`'s and `__BITINT_MAXWIDTH__` under C23
*2026-12-18 · `c23.md` § 2.7 row 53*

**Question:** which width macros does cmit define, and in which editions?
**Decision:** `__BOOL_WIDTH__`, `__SHRT_WIDTH__`, `__INT_WIDTH__`, `__LONG_WIDTH__` and
`__LLONG_WIDTH__` are predefined in every edition, as clang predefines them (reserved names).
`__BITINT_MAXWIDTH__` is predefined under C23 only, where `_BitInt` is a type. `<limits.h>` defines
`BOOL_WIDTH` through `ULLONG_WIDTH` and `BITINT_MAXWIDTH` under C23 only, undefining any the SDK set.
**Alternatives:** *`__BITINT_MAXWIDTH__` in every edition, as clang* — it would advertise a type cmit
refuses before C23. *The `<limits.h>` names in every edition* — C17 leaves them to the program.
**Why:** a macro says what the edition has.

## D1706. A bit-precise constant in `#if` is `intmax_t` or `uintmax_t`
*2026-12-18 · `c23.md` § 3.2*

**Question:** what is `1wb` in `#if`?
**Decision:** as every integer constant there (§6.10.2p4), `intmax_t` for `wb` and `uintmax_t` for
`uwb`; one past 64 bits is "too large for any integer type", as clang says. Before C23 it is refused
by name (D1680).
**Alternatives:** *Refuse it in `#if`* — clang takes it, and the standard does not except it.
**Why:** `#if` has one signed and one unsigned type, and a `_BitInt` is neither wider than both.

## D1707. A `_BitInt` value that reaches the lowering is refused where its IR type is made
*2026-12-18 · `c23.md` § 3.2, § 5 part 3*

**Question:** the checker takes `_BitInt` programs before the code generation for them exists. Where
does the lowering stop?
**Decision:** at `value_type`, the one place a C type becomes an IR type: "cmit cannot lower a
'_BitInt' value yet", once for each place. A program whose `_BitInt` stays inside constants (a
folded expression, a `sizeof`) lowers.
**Alternatives:** *Refuse in the checker under a flag* — the checker's answers are the part's
deliverable and are tested on their own.
**Why:** one refusal site cannot miss a path, and its removal is the code generation part's first line.

## D1720. The runner sets the edition on cmit's `Target`, and the `c23` need is the sixth feature
*2026-12-18 · `conform/`, `c23.md` § 4, § 5 part 4 · amends D1552 and D1659*

**Question:** how does the conformance runner make a program read as C23, when the driver has no `-std`
yet, and what does a machine say about it?
**Decision:** the runner calls cmit's API, and `Target` carries the edition (`std: CStd`). `target_of`
copies the machine's target and sets `std = CStd.C23` for a program whose `// needs:` line names `c23`;
every other program is read as the machine's edition. `FEATURES` gains `c23` as its sixth word, so the
reader refuses a misspelt need with the list of six, and a machine without it skips the program. A64
declares it. The first rung is `c23_keywords.c`, `c23_void_parens.c` and `c23_literals.c`, whose
expectations were recorded from Apple clang 21.0.0 at `-std=c23`, -O0 under UBSan (every check fatal)
and -O2, which agreed.
**Alternatives:** *Build a `-std=c23` argument and parse it* — the runner would parse a command line it
made itself, and would wait on a driver option that is not released. *A field of `Machine`* — the edition
is a fact of a program, not of a machine. *Compile every program as C23* — the suite would stop
showing that the C17 default still works.
**Why:** one field on a value the runner already passes is the whole interface, and the driver's `-std`
will set the same field.
