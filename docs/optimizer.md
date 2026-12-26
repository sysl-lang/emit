# EMIT — the optimiser

This page is the design of EMIT's optimiser: what it is built from, how its rewrite rules are
written and proved, how a target's instructions become selection rules without anyone writing them,
what gets built in which order, and how it is kept correct. **Status:** most of it is built, and each
section says which part by a **Built** or **Not built** marker (promotion, the e-graph core, facts,
loops, selection by extraction, `-O1` inlining and the module phase, memory partitions and alias
rules 1 to 3, proved rules, the back session on legal IR); what is not built is the packing of straight-line code (f),
profile hooks (h), `-O2`'s inlining trials, alias rules 4 and 5, and selection rules inside the back
session's graph. Where a
section has no marker, read it as design. Every choice is logged in [`decisions.md`](decisions.md) and cited as `D<n>`; the IR it works on is
[`ir.md`](ir.md), the machine level is [`mir.md`](mir.md), and the target description it reads is
[`backends.md`](backends.md).

The aim is the user's: a code generator that could, in principle, produce better code than LLVM
because of how it is designed, and that makes a good back end cheap to write. "In principle" is
taken seriously here: § Where EMIT can beat LLVM states each claimed advantage as something a test
can refute, and lists what EMIT will not match soon.

## The measured starting point

`bench.md` records the baseline (2026-12-11, twelve C kernels, Apple M5 Pro): EMIT's code runs at
1.40× clang `-O0` and **3.84× clang `-O2`** (geometric mean); its code size is 1.00× `-O0` and
1.42× `-O2`; the worst kernels are matmul (10.9× slower than `-O2`), bits (9.9×), bytes (9.3×) and
sieve (8.9×). EMIT compiles a kernel in 1.7–3.5 ms where clang takes 19–30 ms.

matmul's inner loop is 25 instructions an iteration. Its causes, in order of cost, drive the order
of work below:

1. **No register promotion.** Every C local lives in a stack slot and is loaded and stored at each
   use.
2. **Nothing is reused or hoisted.** Global addresses, stride constants and row offsets are rebuilt
   every iteration: there is no common-subexpression elimination, no loop-invariant code motion, no
   strength reduction.
3. **Weak selection.** `sxtw` + `lsl` + load where one scaled-index load would do; `mul` + `add`
   for `madd`; `sdiv` + `msub` for `% 100` where a reciprocal multiply is three times faster.

After those come inlining, then vectorisation.

## What went wrong elsewhere

Each design choice below answers one of these. They are stated once here.

- **LLVM's pass pipeline has a phase-ordering problem it answers by repetition.** `-O2` runs
  InstCombine about eight times, because each destructive rewrite may enable or destroy another's
  pattern. The order is tuned by hand against benchmarks, and a new pass has no right place.
- **InstCombine is tens of thousands of lines of hand-written, unverified C++ peepholes.** Alive
  found dozens of wrong ones when it first ran; Alive2 still finds more. The rules were written
  against semantics (`undef`, then `poison`, with `nsw`/`nuw` flags) that changed under them for a
  decade, and a rewrite that moves or merges an instruction must remember to drop its flags.
- **LLVM has the same simplifier three times**: InstCombine on IR, the DAG combiner on
  SelectionDAG (because legalisation exposes new patterns), and SCEV's own expression folder. They
  disagree at the edges.
- **LLVM's cost models guess at each other.** The inliner's `InlineCost` simulates the optimiser
  it runs before; the vectoriser and loop strength reduction ask `TargetTransformInfo` what the
  selector will later do, and are told something approximate. A transformation judged profitable
  by one model is undone or pessimised by the next phase.
- **LLVM's selector sees one block at a time** (SelectionDAG), and matches patterns syntactically,
  so a target idiom is found only when the mid-end happened to canonicalise to the spelling the
  pattern was written in. Every commuted and re-associated variant is a pattern someone must write.
- **GCC split the same way** (GIMPLE, then RTL), though two of its ideas are right and are kept
  here: `match.pd` writes simplifications as declarative rules, and RTL's `combine` finds fused
  instructions by substituting definitions into uses and asking the machine description whether
  the result is an instruction — selection derived from semantics, a tree at a time.
- **Full equality saturation** (egg) removes phase ordering but does not terminate under
  associativity and commutativity without limits, costs seconds on function-sized inputs, and
  leaves an NP-hard extraction. It has no production compiler behind it.
- **Sea of nodes** (HotSpot C2, V8 TurboFan) floats everything, effects included, on one graph.
  V8 left it for a CFG-based IR (Turboshaft) after ten years: the effect chain made most
  operations pinned anyway, the graph was slow to traverse and hard to reason about, and
  scheduling gave back what optimisation won.
- **Cranelift's acyclic e-graph** (the "ægraph") is the production proof that the middle works: a
  CFG skeleton of effectful operations, pure operations in a hash-consed graph with union nodes,
  rules applied once as each node is created, and a scoped elaboration that is GVN and LICM at
  once. Its limits are what it left out: no facts from dominating branches, nothing across loop
  back edges, no memory beyond a small last-store analysis, selection as a separate phase with its
  own rules and costs, and rules that are not proved.

## The architecture

**Decided (Claude, 2026-12-11, D250):** the optimiser is an **acyclic e-graph over the pure
operations, hung on the IR's own effect skeleton**, in Cranelift's ægraph form and not egg's
saturating one, extended in the five places Cranelift stopped: memory, scoped facts, loops,
refinement, and selection. A function is optimised in a **session**:

```
skeleton passes   promote · sccp · simplify-cfg · rotate loops        (conventional, short list)
build             one walk of the skeleton in dominance order:
                    effectful operations stay in place, pure ones are hash-consed;
                    every rule that matches a new node adds an alternative
loop phase        recurrences as facts; strength-reduced alternatives
extract           pick one alternative per needed value, by the target's cost
elaborate         place each picked node once, as shallow in the loop nest as is safe
```

The IR already has the split this needs: an operation with the empty effect set is pure, and
effectful operations keep their order in the block's effect skeleton (`ir.md § Effects`). The
skeleton is the function's regions and blocks with every operation that has an effect; the e-graph
holds everything else. Skeleton operations take e-classes as operands. Block parameters, function
parameters and the results of skeleton operations are the e-graph's leaves.

### Why this and not the alternatives

| alternative | why not |
|---|---|
| A pass pipeline (LLVM, GCC) | Phase ordering, repetition, three simplifiers. It remains the fallback for any class of optimisation the e-graph handles badly (§ Risks), because the skeleton passes are ordinary passes. |
| Full equality saturation | Unbounded; seconds a function; extraction NP-hard. EMIT's compile-time contract (§ Opt levels) rules it out for the default path. Its one real advantage, rules firing in both directions to a fixed point, is recovered where it matters by writing the rule set so that each rule moves toward a normal form or a target form, and by keeping every alternative. |
| Sea of nodes | V8's ten years. Effects end up pinned, so the IR's explicit skeleton is the honest form of the same thing. |
| RVSDG as the optimiser's form | Loop-carried values become region arguments, which is what block parameters of a `loop` already are; state edges are what the memory versions below are. It needs irreducible control flow restructured first, and D7 already keeps the IR's skeleton. The session takes RVSDG's two useful ideas (explicit state, structure) as derived views. |

### The nodes, and why union nodes make refinement sound

A node is an IR operation whose operands are value IDs of the session. Creating a node looks it up
in a hash table first, so two identical pure computations are one node: that is global value
numbering, with no pass.

**Decided (Claude, 2026-12-17, D1610):** a commutative operation's key holds its first two operands
in one **canonical order**, which is a function of the terms they stand for and never of when the
session made them. Each graph value gets a rank when it is made, from its operands' ranks, so the
order costs three comparisons and nothing recurses:

1. a constant goes second (D346), where a target's immediate forms want it, and of two constants the
   one that is an address goes first, since no immediate form takes it (**D1614**);
2. otherwise the shallower operand goes first: a leaf or a constant has height 0, a node one more
   than its highest operand;
3. otherwise by an ord: a leaf's value number in the function (where the program defines it), a
   constant's contents, a node's 64-bit fingerprint mixed from its operation, its type's contents and
   its operands' ords in their canonical order. A union ranks as the value it refines, or as the
   constant that refines it.

Two values of one rank stand for one term (or collide in 64 bits), so either order writes the same
thing; only then does the graph value number decide, which keeps one key for both orders. The written
operation keeps the key's order, so `add %b, %a` is written `add %a, %b`, and the same term made by
two sessions, or in two orders by one, is written alike. A pinned `trap`-mode operation's key takes
the same order, so a commutative twin with its operands the other way round is redundant too.

**Decided (Claude, 2026-12-22, D1612):** a load moved out of its loop ranks as the leaf it was, by the
value number of its result: its operation and address do not say which memory it reads, and a load
then has one rank whether or not it moves.

**Decided (Claude, 2026-12-22, D1613):** the fingerprints are EMIT's own fold (`canon.sysl`'s
`fingerprint`), over variants' names and fields' values, never the standard library's `Hash`: they
decide what is written, so the sysl release EMIT is built with must not change them.

When a rule rewrites node `A` to `B`, the session makes a **union node** `U = union(A, B)` and
records `U` as the value for `A`'s key. Later users of that computation refer to `U` and may be
given either. Nothing is deleted, so no rewrite can destroy another's pattern: that is the whole
answer to phase ordering for pure code.

**Decided (Claude, 2026-12-11, D251):** unions are **directed views**, and there is no union-find
that merges classes. A value ID names exactly the alternatives beneath it. This is what makes the
e-graph sound for an IR with poison, where most useful rewrites are *refinements* and not
equivalences. Consider:

```
%s = add.poison.s %a, %b        // i32; poison on signed overflow
%w = ext.s i64, %s
        ⇒
%aw = ext.s i64, %a
%bw = ext.s i64, %b
%w' = add.poison.s %aw, %bw     // never overflows i64: defined where %w was poison
```

`%w'` refines `%w`: it agrees wherever `%w` is defined and is *more* defined elsewhere. A user of
`%w` may be given `%w'`. A user that asked for `%w'` in its own right, somewhere else in the
program, must never be given `%w`. In an egg-style e-graph both would sit in one class and
extraction could pick either for either user — a miscompile. With directed unions, `union(%w, %w')`
is the value for `%w`'s key only; `%w'`'s key still names `%w'` alone. Every rule therefore needs
only to be a refinement, which is the weaker thing to prove and the thing an optimiser is actually
allowed to do. The price is a missed merge when two users reach the same computation through
different views; it is sound, and elaboration's scoped map recovers most of it.

**Decided (Claude, 2026-12-11, D252):** the e-graph is a data structure of the session and is
never stored in the IR. Graph regions (`design.md`, D5) stay reserved and unbuilt: an e-graph in
the IR text would need its unions' directions, its scopes and its facts given a stable meaning,
and nothing consumes one. A session can dump its graph for debugging; the dump has no reader.

### Two placements of one engine

Legalisation stays an IR-to-IR pass (`mir.md § Legalisation`, D26). It changes the skeleton — a
wide division becomes a `loop` — and its output is checked by the interpreter, which is worth
keeping. So the engine runs in two places.

**Decided (Claude, 2026-12-11, D253):**

- The **back session** runs at `-O1` and `-O2`, per function, on legal IR. It holds the
  target-independent rules *and* the target's selection rules in one graph, and extracts **MIR**.
  Optimising and selecting are one cost decision here.
- The **mid session** runs at `-O2` only, in the module phase, on IR before legalisation. It holds
  the target-independent rules and extracts **IR**. It exists for what must see whole programs and
  full-width values: inlining, interprocedural summaries, and arithmetic on wide integers before
  they are split into limbs.

Both use the same rule table and the same cost data. LLVM's DAG combiner exists because
legalisation exposes patterns InstCombine can no longer reach; here the rules that ran before
legalisation run again after it because they are the same data, not a second implementation. The
mid session's extraction does commit to one form before the back session reconsiders, and that is
a phase boundary. It is the one this design keeps, and it is narrow: the back session re-derives
alternatives from whatever form it is given.

**Built (Decided (Claude, 2026-12-17, D1250–D1254)):** both sessions run, and the levels differ
from the list above.

- The session before legalisation runs at `-O1` and `-O2` (D1250 revises D253's "`-O2` only"): it is
  the optimiser's pass `egraph`, after `promote` and `rotate`.
- The back session is the pass `back`, run per function after the legalised IR is checked and before
  flattening, at `-O1` and `-O2`, with the same rule table, budgets and cost data. Its output is the
  stage "the rewritten legal IR", which the IR verifier and the legality checker take exactly as they
  take the legalised IR. `-O0` runs neither session. It extracts **IR**, which selection then covers;
  the target's selection rules are not yet in its graph.
- **Legality is kept at extraction** (D1251). The target's table reaches the session as a `Legality`,
  two questions the optimiser asks without naming a target: is a type held, and is an operation over
  these operand types (a shift by this constant amount) one the target does. A refused node costs
  more than any legal choice, and a node over it at least the cost cap. A width the target only moves keeps the one
  shape legalisation gave it: no constant of it, no forwarding of its store, no sharing of it between
  readers, no rewrite of it at all. A truncation to such a width is written at the store that reads it and never
  before a loop, where it would take a register of its own (D2729).
- **A thread-local's address is a node** (Decided (Claude, 2026-12-22, D2285–D2290)). `@x` of a
  thread-local is a constant of the IR, but on Darwin computing it is a call. A target says how many
  forms it takes (`thread_local_cost`, 0 where it is a constant like any other global's), and for one
  that says so the session gives each address its function names a **reach node**, and an address at an
  offset the sum of that node and the offset. The graph keeps the constant, so rules, facts and alias
  judgments read what they always read; extraction resolves the constant to the node, and placement
  treats it as any node: once, at the latest point that dominates its uses in the fewest loops. It is
  written `ptr.add @x, i64 0`, so the stage stays plain IR. One node serves the whole activation,
  across calls too, because a function runs on one thread from entry to return; only a function
  resumed on another thread would break that, and the IR has no suspension. In a function no session
  takes (D282), each address is computed once at the entry.
- The loop phase does not run on legal IR (D1252). The audit and the class-consistency samples cover
  the back session (D1253), and the IR fuzzer's oracle runs the rewritten legal IR as a stage of its
  own.
- What it does to wide integers: a limb known zero drops out of products, compare chains and
  shifts; a shift by a constant amount settles to its one case; constant limbs fold. What it does not:
  an `add.flag.u` has two results and stays in the skeleton, so a carry through a zero limb is not
  folded (D1254); and Bitty8's legaliser writes a wide shift by a constant as a routine call with the
  constant as its count, which a session cannot see into.

### Memory and effects

The skeleton keeps stores, calls, atomics, volatile accesses and `exposes` operations in order.
What moves is loads.

**Decided (Claude, 2026-12-11, D254):** memory is given **versions**, a derived memory SSA built
by the session and never stored, as D7 said explicit state would be. Memory is divided into
**partitions** (§ Alias analysis): each non-escaping slot or global is its own, each alias class
its own, and one partition holds everything else. Every skeleton operation that may write a
partition defines a new version of it; a block with several predecessors takes a version
parameter. A `load` becomes a node with one more operand, the version of the partition it reads:

```
load i32, %p, align 4   @ version m3
```

Now loads behave as pure nodes do. Two loads of one address at one version are one node (redundant
load elimination). A load whose version was defined by `store %v, %p` of the same type and address
has `%v` as an alternative (store-to-load forwarding, one rule). A load in a loop that no store in
the loop can touch has a version defined outside it, and elaboration hoists it. The partition
count is capped per function; past the cap, partitions merge into "everything else", which only
loses precision.

**Decided (Claude, 2026-12-12, D460–D464):** as built. A partition is a slot or an *internal*
global whose address never escapes (D460: escape is any use but an access's address, a `copy` or
`fill` pointer, a `ptr.add` base, `ptr.addr` or a comparison, and for a global also any such use in
another function of the module or in an initialiser); there are no alias classes in the IR yet
(D465). A `store`, `copy` or `fill` writes its destination's partition; anything else that writes,
synchronises or exposes writes "everything else" **and every global's partition**, since a callee or
another thread may name an internal global without its address escaping — the earlier reading,
"everything else plus what escaped", missed that (D461). A join takes its dominator's version of
each partition no path between writes (D462). Within a partition a load walks down the versions past
writes the alias rules say it does not touch (D463). A load in a loop is moved to the node that
enters the loop when its partition has its version there and the program reaches it from there or
its bytes are known to lie in an allocation (D464) at an address known not to be poison
(**Decided (Claude, 2026-12-23, D2357)**). A `load.indet` stands for a plain load of the same
bytes after it and never the reverse; the value of a store stands for either
(**Decided (Claude, 2026-12-23, D2355)**).

**Decided (Claude, 2026-12-11, D255):** operations that are not freely movable are **pinned
nodes** — in the graph so they can be matched and merged, placed only where a rule below allows.

- **A load** is placed only where the original program would have executed some load of that
  address at that version (it is *anticipated*), or where its address is proved dereferenceable (a
  slot, a global, a `deref` parameter) and never poison (D2308): a range says where an address lies
  only where it is one. A hoisted load must not fault where the program did not.
- **A `trap`-mode operation** stays at its skeleton position. A second identical one dominated by
  the first cannot trap, so it takes the first's value. A fact that proves it cannot trap (below)
  gives it a `poison`-mode alternative, which is pure and keeps the proved fact in its name. A
  trap is never removed, introduced or moved across a `sync` or a call. A store may move past one where the
  run then stops, since memory is no part of how a trapping run ends (D14, D2449).
- **`freeze`** may be merged, and is placed once, at a point dominating every use, never deeper in
  a loop nest than it was (`ir.md § Poison and freeze`). It is never rematerialised.
- **A non-pointer load keeps `exposes`** until promotion or the alias analysis proves its bytes
  hold no pointer fragment (D94); until then it keeps its place among `exposes` operations.

### Facts

Each value carries **facts**, computed as its node is created: known bits, signed and unsigned
range, "not poison", "not null", alignment, and for pointers a base allocation with an offset
range. Rules read facts in their side conditions. Because the graph is acyclic, one pass computes
them; a loop's parameters start from their recurrence (§ Loops) or from "unknown".

**Decided (Claude, 2026-12-11, D256):** facts are also **scoped**. The build walks the skeleton
in dominance order with a scoped table, so entering the true arm of `if %c` records `%c = 1`, and
with `%c = cmp.ult %i, %n` the range of `%i` narrows in that arm. An `assume` records its
condition the same way for everything it dominates. A rewrite that used a scoped fact makes a
union valid only in that scope: the union is entered in the scoped table, so it is unseen outside,
and it is tagged with the scope's block so elaboration never places the alternative above it. This
is how a bounds check dominated by a loop's own exit test disappears, and how a `trap`-mode
addition becomes a `poison`-mode one, without a separate range-propagation pass.

**Decided (Claude, 2026-12-12, D401):** three kinds of fact are built, each general — by value,
made with the value or by the build's walk, asked for by flow node — and each with one reader so
far, the loop phase: a **range** (signed and unsigned bounds of an integer of 64 bits or fewer:
constants, extensions, unions), **scoped truths** (the condition of every `if` and `br.if`, known
in what each side alone reaches; `holds` answers a comparison from a truth in any of its four
forms, from folding, or from the two ranges), and **recurrences** (§ (c)). A scoped truth keeps
the bound as a value of the graph — `%i < %n`, not an interval — because that is what a loop's
limit is; this replaces "the range of `%i` narrows in that arm" as written above. Known bits,
"not poison", "not null", alignment, pointer bases, `assume`, and unions valid only in a scope
are not built: no rule reads a fact yet, and the loop phase's unions hold through their whole
loop. *(Built since, below, except pointer bases, which the alias rules' places stand for (D460),
and unions valid only in a scope, which are not needed.)*

**Built (D690–D700), in `opt/`'s `facts.sysl`, with the rules that read the facts in `rules.sysl`:**

- **The facts are data on each value, made once as the value is made** from its operands' facts,
  never a recursive query with a depth cutoff (LLVM's `computeKnownBits` and `isKnownNonZero`, which
  recompute on demand, disagree with each other and change between passes). Each value has **known
  bits** (the bits known 0 and known 1, for integers of 64 bits or fewer and for a pointer's
  address), a **range** (now also of pointers, and narrowed by more operations: arithmetic in every
  mode, `min`/`max`, `select`, unsigned division and remainder, `shr.u`, the counts, `trunc`), each
  narrowing the other once, and **soundness** — never poison (D690, D692). Known bits and ranges hold
  wherever the value is not poison; a union's are what either side says, since where the side it
  refines is not poison the two are one value, and a contradiction means only that the value is
  poison wherever it is reached; its soundness is the refined side's alone (D690).
- **"Not null" and "alignment" are views of the address**, not kinds of their own: an address whose
  unsigned range starts above 0, and its known low zeros. A slot's address, a global's (not weak),
  an `alloca`'s result and an offset inside a global are not null and as aligned as they say; a
  `ptr.add` carries the bits of an addition (D691). What reads alignment is the known-bits rules on
  `ptr.addr` — `(uintptr_t)p & 7` folds — and not the selector: an AArch64 load takes any alignment
  (D700).
- **Rules read facts in their side conditions, and only read them** (D693): a variable's bits known 0
  under a mask, two variables with no bit in common, a comparison the facts decide, a variable never
  poison. Both tiers that prove such rules take a fact as "poison, or so", so the rule is tried on a poison input too.
  Sixty rules read facts (D699, D2727); with 172 others, the table has 232.
- **A value its facts pin to one number is that number** (D695), and a comparison its operands'
  facts decide is its constant.
- **Facts are proved, and used only where proved, as rules are** (D972, D1100–D1105). The transfer
  functions are written once in `transfer.sysl`, generic over a `Word` with SMT-LIB's meaning: the
  compiler runs them over numbers, and z3 proves the same code over terms (`smt.sysl`). Each part —
  bits, range, soundness — of each operation, and the two lemmas facts are combined by (narrowing,
  unions), is proved "for all operands whose facts hold, the result's does" at each width of
  `FACT_WIDTHS` (1–8, 13, 16, 32, 64; soundness also at 65 and 128). `fact_solver` records the widest
  width each part is proved at; a node at a width not on the list, or above its record, gets no fact
  of that part. Every part is proved at every width but a product's (bits to 8 or 13, range to 8,
  soundness to 13 or 16), `div.u.poison`'s range (13), `rem.u.poison`'s bits and range (16) and
  `popcnt`'s range (32), where z3 gave no answer within a minute above when the record was measured;
  none was refuted. The proofs, limited by z3's resource count (§ What is proved, D2395), run in the gate (`driver/tests_fact_solver.sysl`), with eighteen planted wrong transfer functions
  that must be refused. Constants' facts, slot, `alloca` and global addresses, and a leaf's soundness
  are axioms. *(Until D1100, facts were held to the interpreter at `i1`–`i4` and used at every width
  to 64 — D695.)*
- **Scoped facts are read where something stands, never made into unions** (D694, D697): a `trap`-mode
  operation that its operands' facts or a dominating condition prove cannot trap becomes the pure
  `poison`-mode node; a `freeze` of a value never poison is the value; a use of the skeleton reads an
  `i1` condition known where it stands as its constant, which is how a bounds check dominated by its
  own test and a null check after an access disappear. A truth holds from the operation after the
  one that made it: from a node's start for a branch, after the `assume` or the access for those.
- **`assume %c`** (`ir.md § Control flow`, D696) is read by the session and dropped.

### What the e-graph does not do

**Decided (Claude, 2026-12-11, D257):** changes to control flow are **skeleton passes**:
conventional passes, a short fixed list, run in a fixed order before the build.

| pass | does | at |
|---|---|---|
| `promote` | slots to SSA values (§ Promotion); again while it splits a slot, and after a session that freed one (D2649, D2650) | `-O1` |
| `sccp` | sparse conditional constant propagation: the one optimistic analysis, which an acyclic graph cannot do across a back edge | `-O1` |
| `simplify-cfg` | removes unreachable blocks, merges straight-line blocks, turns a two-armed `if` of pure values into `select` when the arms are cheap | `-O1` |
| `rotate` | rewrites a loop tested at the top into a guarded loop tested at the bottom, so the loop has a preheader that runs only when the body does | `-O1` |
| `carry` | keeps a location a loop reads and writes at one address in a register round the loop (§ (c) Loops, D2445) | `-O1` |
| `share` | makes slots that are never live together one slot, on legal IR (§ Slot sharing, D2556) | `-O1` |
| `dse` | deletes a store whose version is overwritten before any read; a `copy` overwrites only with bytes known to be written, since one of bytes nobody wrote may leave poison where it lands (`ir.md § Memory`) | `-O1` |
| `vectorise` | does several trips of a loop over arrays at a time (§ (f), D2563) | `-O2` |
| `unswitch`, `unroll` | loop transformations that copy a body | `-O2`, later |

**Decided (Claude, 2026-12-13, D750–D755):** a branch whose condition a session writes as a
constant — an `if`, a `br.if`, a `switch`, settled by a constant, a rule, a fact where it stands, an
`assume` or the loop phase — keeps only the side it takes. The session that found it is followed by
another over the flow graph without the edges to the sides not taken, so the dead side never enters
its graph and its dominators, loops, memory and truths are those of the paths left; it writes a
settled `if` as its live arm in line, its results the arm's one `yield`'s operands (or a block
parameter where several are reached), and a settled `br.if` or `switch` as a `br`. A branch on
poison is left. At most `Budget.rounds` (4) sessions run, each only when the one before settled
something new. This was first written as happening during the build, because the walk visits a
condition before its arms; it is a round instead because every analysis the walk reads is computed
over the whole graph before the walk starts, and a condition the loop phase settles is known only
after it (D750). So the claim about phase ordering is exact and
limited: **rewrites of pure values have no order; skeleton passes do, and there are few of them.**
A skeleton pass that needs facts from a session (unrolling by a proved trip count) runs between
two sessions at `-O2`, under a budget.

**Decided (Claude, 2026-12-16, D910–D914):** the build sees through a region's results. Each reached
`yield` and `break` records what it passes; a result every reached exit gives one graph value is that
value wherever what follows may use it, an exit passing poison taking no part (D910, D911). Such a
result is not written, and its exits pass nothing for it (D913). An `if` or `block` left with no
results, each of whose regions is one block doing nothing but leave, is not written at all, nor its
condition (D914); a `loop` always is. A `block` a path enters at one block and leaves by at most one
exit, through regions that are themselves in line, is written in line and is part of the region
around it (D912). With the dead-arm rounds, an inlined body with several `ret`s whose arguments settle
its branches folds to its value in the caller: `return clamp(300, 0, 255) + sign(-7) * 10;` is
`ret i32 245`. LLVM gets there by iterating phi simplification and SimplifyCFG across passes; here
one session's rounds do it.

### Extraction and elaboration

Extraction picks one alternative for every value the skeleton needs. Elaboration places each
picked node into the skeleton.

**Decided (Claude, 2026-12-11, D259):**

- **Cost is the target's**, in every session: a node's cost is the cost and size of the machine
  form that covers it (D160; cost 1 a form and exact encoded size until a target measures more).
  The mid session, which extracts IR, uses the same table through the cheapest cover of each
  operation's key. There is one cost model.
- **Cost is weighted by frequency**: a node's cost is multiplied by the estimated execution count
  of where it will be placed (§ Profile hooks).
- **Extraction is greedy over the DAG, not the tree.** A first bottom-up pass takes the cheapest
  alternative per value by tree cost; further passes re-cost with already-chosen nodes free, until
  nothing changes or three rounds pass. Tree cost alone (Cranelift) charges a shared subexpression
  to every user and so avoids sharing; optimal DAG extraction is NP-hard. **Spec change (2026-12-23,
  D2367):** a session with machine rules does not re-cost with the chosen nodes free, which cannot say
  what a node costs whose last reader has just folded it. After the first pass it counts the readers of
  every value and changes one choice at a time by what the whole code then costs (§ Selection is
  extraction).
- **An integer-programming extractor exists as a yardstick only.** It runs offline on the
  benchmark corpus, and the gap between its cost and the greedy one's is a number in `bench.md`.
  A gap over a few percent is a defect in the greedy extractor.
- **Register pressure enters as a charge**, not a model: a value live across a call or around a
  loop it is not used in pays a fixed amount. The allocator still decides spills.
- **Elaboration places a node where its frequency is lowest** among the points where its operands
  are available and its pinning allows: out of a loop when that is a preheader (LICM), down into a
  cold arm when that is its only user (sinking). Hoisting a value out of a loop makes a long live
  range, so each elaborated pure value keeps its **recipe** — its node and operands — and the
  register allocator may recompute it instead of spilling it. **Decided (Claude, 2026-12-11,
  D276):** MIR values carry an optional rematerialisation recipe; this is a proposed change to
  `mir.md § SSA in MIR, and register allocation`.

Dead code elimination is not a pass: a node nobody extracts is never placed.

## Selection is extraction

**Decided (Claude, 2026-12-11, D258):** in the back session a target's selection rules are rules
of the same graph. Their right-hand sides are **machine nodes**: a target instruction form with
e-class operands. Extraction prices machine nodes with the target's costs and ordinary IR nodes at
infinity, so the result is covered by machine nodes, and elaboration emits MIR on virtual
registers — the same contract selection has today, checked by the same MIR interpreter (D128).
This supersedes D29, which deferred extraction-based selection until an e-graph existed.

What this buys, on the measured causes:

- **A pattern is matched against every spelling the graph holds.** `madd`'s pattern is
  `add(c, mul(a, b))`. If the program wrote `c + a*b`, `a*b + c`, or `(a << 1)*b' + c` after some
  rewrite, each is an alternative of the same value, and the pattern is tried on all of them. A
  syntactic matcher needs a pattern per spelling.
- **Multi-use values stop being walls.** Today a pure operation folds into its user only when it
  has one use in the same block. In the graph, an address computation used by four loads can be
  folded into all four addressing modes *and* dropped as a separate instruction, or kept once in a
  register, and extraction compares the two.
- **Mid-end choices are made with target costs.** `x * 9` and `(x << 3) + x` are both in the
  graph; AArch64 takes the second as one `add` with a shifted operand, a target with a fast
  multiplier and no shifted add takes the first. LLVM canonicalises to one in InstCombine and each
  back end undoes it if it knows how. **Decided (Claude, 2026-12-23, D2431, D2432), as built:** a
  product by 2ᵏ−1, 2ᵏ+1, 1−2ᵏ or −2ᵏ is offered as a shift and an addition, a subtraction or a
  negation by rules marked **priced**: their right side is no simpler than their left, only another way
  to compute it, so they are offered on legal IR where a target has machine rules, and nowhere else. The mid
  session counts one a node (D2371), would never take them, and would spend its budget on them.
  **Rotations are priced too (Decided (Claude, 2026-12-26, D2784–D2787)):** `x << 13 | x >> 19`, with
  `or`, `xor` or `add`, is offered as `rotr x, 19`, and so are the forms by a variable, `x << n | x >> (32 - n)`
  and the masked `x << (n & 31) | x >> (-n & 31)`, in either direction, with `or` alone. A `rotl` is offered
  as `rotr`, which a logical instruction takes as its rotated operand; two rotations by constants as one; and
  a shift without a mask that keeps its amount. These rules are marked **any mode**: an operation
  written `wrap` or `mod` on the left matches in every mode, which is sound because each mode gives that
  number or poison and the left side passes poison on.

**One selector at every level** (the row of `design.md` D6) is kept as one rule table and one
matcher over a **value view**. At `-O0` the view is the IR itself: each value has exactly one
node, there is no graph and no hashing, and the matcher behaves as D120's selector does. At `-O1`
and above the view is the e-graph and each value has several. D120's keyed rule functions remain
in the table as the **fallback entry** of each (operation, type class) key, which is what makes
coverage total (D154): extraction always has a finite-cost answer.

Calls, returns, block parameters, `switch`, `copy` and `fill` are skeleton operations and are
selected by the target's code as today. The flags are SSA values of one-register classes (D992,
`mir.md` § SSA in MIR): a flag-setting instruction and its reader (`subs` with `b.lt`, `cmp` with
`csel`) may be selected as one fused rule, placing them side by side, and that is extraction's choice
by cost, not a rule. A rule may equally leave a flag value live across other instructions, as Bitty8's
carry across a load. The allocator recomputes the setter, or saves the state through the target's
roles, where a clobber parts them (D1184). **Spec change (2026-12-17, D1182):** this said the pair "are
selected as one fused rule, so the flags never appear as a value that must survive across other
instructions".

A selection rule may build nodes of a width the target does not hold, but only as the interior of
a pattern some machine form covers: `umulh`'s pattern is the high half of a 128-bit product, and
the rule that rewrites a division by a constant asks the rule table whether that pattern is
covered before creating it.

**Built (2026-12-17, D1290–D1299), level 0 and the machinery.** A target answers `machine_rules()`
with the rules derived from its description (§ Rules derived from instruction semantics), and the
pipeline hands them to the back session in its `Legality` (`opt/…/select.sysl`). After the graph and
its analyses, each integer node a rule matches gets a **machine node** beside it, not in its class
(D1291); a pattern operation matches every node it refines, `add.wrap` an `add.poison.s` (D1292).
Extraction prices a machine node at what its form costs and one form more for each constant it needs in a
register, and an IR node at what the cheapest rule covering it alone does (below). A picked machine node is written as
its pattern's IR and recorded as a **pick**; flattening carries the picks to selection, which emits the
form at the pick's root (D1294). The audit and class consistency hold each machine node to its node
(D1295). **Spec change (2026-12-17, D1290):** this section priced IR nodes "at infinity", so the result
was covered by machine nodes alone, and had elaboration emit MIR. The built design keeps the hand
selector as the fallback for every operation without a rule, priced at what it emits, and keeps the
session's output IR with picks beside it, so the checker after the stage, the interpreters and the
fuzzer still see the stage; MIR is still made only by selection. The hand rules that remain are
calls, memory and addresses, the flags and their readers, constants, conversions and floats; folding
those into extraction is R5's (multi-output inversion, level 1) and item 12's (addresses).

**Every way a rule binds is a choice. Decided (Claude, 2026-12-23, D2365):** a rule gets a machine node
for each way it binds at a node: each order of a commutative operation, at the root and inside the
pattern, and each alternative of an operand's class. `add x, y` where both are shifts has two `add` with a
shifted operand, and which shift is folded is the cost's to say. The number is bounded: at most 4 ways a
rule and 16 machine nodes a node, the rules in table order; and two operands that are both plain registers
the pattern reads once are not offered the other way round, since that is the same instruction (except in
a rule of a tuple, whose other results read the same registers by position). The canonical operand order
(D1610–D1614) is chosen for equality and says nothing of selection.

**One price, cost first and size to settle. Decided (Claude, 2026-12-23, D2366):** a form's price is the
cost its description states and its bytes: its shortest encoding's, or `word_bytes` on a target whose
instructions are all one length. A choice weighs `64 × cost × frequency + size` at `-O1` and above, the
frequency 8 to the loop depth. Code that runs once is worth 64 bytes a unit of cost, so size never buys
time there; it decides between code that costs the same.

**A shared value is paid for once. Decided (Claude, 2026-12-23, D2367):** the cover
(`opt/…/cover.sysl`) starts from the tree picks and holds, for every value, how many readings the picks
make of it. For a value with a choice it takes the present choice's readings away, puts another's in, and
compares what the whole code costs. A value read by nobody goes, with what it alone read, and one read
elsewhere stays, so folding it saves nothing. In `add (sext total), (sext r)` with `sext r` needed anyway,
folding `sext total` drops an instruction and folding `sext r` drops none. The values are gone over at most
three times, readers before what they read, and a tie keeps the plainer form.

**Addresses are priced as they are written. Decided (Claude, 2026-12-23, D2368, D2369):** a `ptr.add` is
matched as the 64-bit `add` it is, and is written as a `ptr.add`. Where every reader of an address is a
load or a store that has the form, the address is **folded**: written afresh at each, where selection
takes it into the access, and computed nowhere, if that costs less than computing it once. An access over a symbol pays for
the symbol's address each time, so that folds into one access and not into two.

## Rules as data, proved

**Decided (Claude, 2026-12-11, D260):** every rewrite is a **rule**: a sysl data value holding a
left pattern, a right pattern and a side condition, all over IR operations and their descriptors.
There is no hand-written peephole code in the optimiser, and **no rule enters the table
unproved**. On this page rules are written in the IR's text with pattern variables:

```
mul.wrap %x, iN C            ⇒  shl.mod %x, iN log2(C)          if is_pow2(C)
sub.wrap %x, %x              ⇒  iN 0
ext.s iM, (add.poison.s %a, %b)
                             ⇒  add.poison.s (ext.s iM, %a), (ext.s iM, %b)
add.trap.s %a, %b            ⇒  add.poison.s %a, %b             if no_overflow.s(%a, %b)
load T, %p @ (store %v, %p)  ⇒  %v                              if type_of(%v) = T
```

The second rule is a refinement and not an equivalence: `sub.wrap %x, %x` is poison when `%x` is,
and `0` never is. A prover that demanded equivalence would refuse it or demand a "not poison" side
condition; directed unions (D251) let it stand as written. Whether a rule holds, and under which
side condition, is the checker's finding and not the author's opinion.

### What is proved

**Decided (Claude, 2026-12-11, D261):** a rule is correct when its right side **refines** its
left, for every input including poison, under `ir.md`'s semantics as the interpreter executes
them:

- where the left side is undefined behaviour, the right may be anything;
- otherwise the right side traps exactly when the left does (a trap is observable, `ir.md §
  Undefined behaviour`);
- where the left side's result is not poison, the right's is the same value; where it is poison,
  the right's may be anything;
- a `flag` mode's two results are both compared; side conditions are assumed, and are themselves
  required to be decidable from facts.

Three proof tiers, the same three as selection rules have (D153), and a rule states which it has:

| tier | how | proves the rule for |
|---|---|---|
| exhaustive | every input, poison included, at every width from `i1` to `i8` (`i4` for rules of three or more variables), run through the interpreter's own operation semantics | those widths |
| solver | both sides as bit-vector terms with a poison bit each, refinement checked by z3 on SMT-LIB written from the rule (**Decided (Claude, 2026-12-12, D347)**; this row said `sysl prove` through Why3, which would put a third statement of the semantics between the rule and the solver), at 1, 8, 16, 32 and 64 bits | those widths, up to the widest the rule records |
| generic | the two sides brought to one normal form over the integers, by an argument that names no width, for the rules that are ring or bitwise identities (**Decided (Claude, 2026-12-22, D2270)**) | every width |

**A rule fires only at a width it is proved for** (D343): the generic tier proves it, or every type a
match touches is within the exhaustive tier, or every one is a solver width the rule records. So the
proof and the use cannot drift apart. All three tiers run in every `sysl test`; the solver's needs
`z3` on `PATH`.

**A query is limited by what z3 does, not by how long it takes** (**Decided (Claude, 2026-12-23,
D2395):**). Each `check-sat` is given an allowance of z3's resource count (`:rlimit`), which is the
same on every run of the same script, so a loaded machine cannot turn a proof into `unknown`. The
limits and the largest passing check, measured with **z3 4.15.5** (D2396):

| queries | most a passing check uses | limit a check |
|---|---|---|
| rules, derived rules, encodings (`SOLVER_HEADER`) | 32,330,446 | 400,000,000 |
| facts and their lemmas (`FACT_CHECK_LIMIT`) | 157,898,717 | 1,600,000,000 |

An `unknown` answer names its query and check, the resources used and the limit (D2398). One run of
z3 also has an hour, which only a hung process reaches, and a run stopped there says it is no verdict
(D2397).

**A new version of z3 counts differently.** After one, run the driver's solver tests. Where they
pass, the limits still hold: take the measurements again and update the table, to know the margin
left. Where a check answers `unknown` at its limit, measure that check with no limit (`(set-option
:rlimit 0)` in its query) and raise the limit to at least ten times the largest, or, if the check no
longer finishes, lower the width recorded for the rule or the fact as D701 does. The counts are read
with `(get-info :rlimit)` before and after a `check-sat`; the harness does that for every check
(`driver/tests_solver.sysl`), and a test reads the largest from `solve`'s answer.

**The generic tier** (`opt/generic.sysl`, D2270–D2273) proves 107 of the table's 232 rules, so they
fire at `i13`, `i100` and `i128` as at `i32`. Its normal form is a polynomial with integer
coefficients whose unknowns are the rule's variables and the `and`s of them:

- **An integer identity holds modulo every 2ᴺ**, which settles `add`, `sub`, `mul` and `neg`. A
  coefficient is kept exactly, and one that does not fit 128 bits is refused: if it wrapped,
  `x * 2³² * 2³²` would be 0, which it is at every width the solver lists and is not at 100.
- **A bit function is the same function at each position**, so its word is a sum over positions of
  2ʲ times an integer polynomial in the bits: `x | y` is `x + y - (x & y)`, `x ^ y` is
  `x + y - 2(x & y)`, and `not x` is `-1 - x`. Bitwise identities, and mixed ones such as
  `~x + 1 = -x` and `(x & y) + (x | y) = x + y`, are then the same comparison. An operand of `and`,
  `or` or `xor` must be a bit function, which the form decides by trying each assignment of bits: a
  sum with carries is refused, and so is a literal other than 0 and -1.
- **A shift is a multiplication only where its amount cannot reach the width**: by 0, or by `ctz P`
  under the condition that `P`, a constant or a sum over one such as `C + 1`, is a power of two (D2432).
  The condition must be on the very term the amount counts. `x + x => x << 1` is refused, being wrong at `i1`.
- **`cmp` of two equal forms, and a `select` that is settled or whose arms are equal**, need no width.
- **Poison is proved beside the value.** The form is what a side is where it is not poison. The right
  side may hold no `poison`-mode arithmetic, and a variable that can make it poison must always make
  the left side poison too. The two sides' types must agree by what the left side alone says.

The other rules keep their listed widths (D2272): division and remainder, which are no ring
operations; rotations, whose amount is taken modulo the width (D2784); `ext` and `trunc` chains, whose
types are of several widths; and the rules that read facts, which are kept at the listed widths alone.

*Measured:* the fifteen bench programs compile to the same object bytes at `-O1` and `-O2` as before.
`((x + 1) + 2) * 8` on A64 at `-O2` goes from 18 instructions to 13 as an `unsigned _BitInt(100)` and
from 16 to 11 as an `unsigned _BitInt(128)`. At `_BitInt(13)`, `x * 8` signed goes from 10 to 8, and
`x ^ (y - y)` compared with itself loses its subtraction, `xor`, comparison and branch in the IR. But
C keeps such a value in 16 bits, and the `trunc (ext x)` that leaves between two operations hides
`(x + 1) + 2` and `~~x` from these rules: those chains are what `i13` needs next.

**Negation has one spelling (Decided (Claude, 2026-12-23, D2430)).** A program writes `0 - x` as often as
`-x`, and `sub.m 0, x` is rewritten to `neg.m x` in every session, so that every later rule and machine
pattern is stated once. A negated negation, a negated difference, a product by −1, and a negation added
or subtracted are each one operation. The result keeps `poison.s` only where both operations of the left
side had it; a `poison.u` or `poison.su` negation is not poison only for 0, so nothing is stated for those
two beyond the spelling. The loop phase and the memory analysis read `neg` as they read `sub`.

### Vectors

**Decided (Claude, 2026-12-25, D2637):** a rule proved of one integer applies to every lane of a vector
(`opt/lanes.sysl`). An operation that works lane by lane is defined as the scalar one on each lane (D2503), no
such rule holds an operation that reads another lane, and one vector refines another where each lane does. So the
proof for a lane is the proof for the vector, and the table is not written twice: a rule's literal is a vector
of that literal, a side condition on constants holds of every lane, and a rule fires where it is proved at the
lane's width. Rules whose condition is a fact are not offered, since facts are kept of integers and not of
vectors, and nor are those a target must price (`mul` against shifts and additions), since the prices are those
of the scalar forms.

- **Constants (D2638, D2639).** An operation over constant vectors is a constant, lane by lane, unless a lane's
  operation has no value, as a division by 0. A constant may have some lanes poison: a poison lane matches any
  literal or condition, unless the rule's left side holds a `select`, which need not read the operand that
  is poison, so that the left side may be a value there.
- **Rules only vectors take (D2640).** C's comparison of vectors gives lanes of all ones and all zeros,
  `ext.s` of the `i1`s. 32 rules bring tests, inversions, joins and choices by such a mask back to the `i1`s,
  `(m & a) | (~m & b)` and `((a ^ b) & m) ^ b` to a `select`, and a signed division or remainder by a power of
  two to shifts. They are proved by the exhaustive tier and by z3 like the table's.
- **Lanes followed (D2642).** A lane is traced through `vec.insert`, `vec.splat`, `vec.shuffle` and constants:
  `vec.extract` of a known lane is the value put there, an insert over an insert at the same lane drops the
  first, a vector whose every lane is in place in another is that one, a shuffle of shuffles is one shuffle, an
  extract from an operation whose lanes are known is the scalar operation, and an operation over splats is a
  splat of it. A `bitcast` of a `bitcast` is one. No identity of arithmetic is used, so this holds of floats bit
  for bit, a NaN's payload and a zero's sign included. The audit and the class check run over these unions as
  over the rules'.
- **Floats.** No float rule is lifted, because the table has none: `x + 0.0` is not `x` for `-0.0`, nor
  `x * 0.0` zero for a NaN, in a lane as in a scalar.
- **Weight (D2641).** A division of integer lanes counts as three operations a lane, since no target divides
  them together, and so gives way to the shifts.

### Why EMIT's modes make this cleaner than LLVM's history

- **One deferred-error value.** LLVM proved rules against `undef` (each use may see a different
  value), then `poison`, then both; whole classes of InstCombine rules were wrong under one and
  right under the other. EMIT has poison only (D13), and the interpreter that defines it is the
  checker's oracle.
- **The mode is in the operation's name**, so it is in the hash key. `add.wrap` and
  `add.poison.s` of the same operands are different nodes; they cannot be merged by accident, and
  no rule has to remember to "drop flags" when it moves or merges an operation, which is the
  commonest way an LLVM pass miscompiles `nsw`.
- **Rewrites do not lose what a mode says.** Turning `add.poison.s` into `add.wrap` is always a
  legal refinement and always throws away "this did not overflow". A destructive rewriter must
  choose; the graph keeps both, and a later rule that needs the fact (widening an induction
  variable, eliminating an `ext.s`) still finds it.
- **`trap` is a mode, not an intrinsic.** A checked addition is one node with one effect, a proof
  that it cannot trap turns it into a pure node by a rule, and that rule is proved like any other.
  LLVM's `sadd.with.overflow` plus branch plus `llvm.trap` is three things that each pass must
  recognise together.
- **Branching on poison is undefined behaviour, stated** (`ir.md`, item 3), and `select` on a
  poison condition is poison. LLVM's GVN and loop unswitching assumed different answers for years.

## Rules derived from instruction semantics

The target description gives every instruction form its semantics, in a vocabulary built from the
IR's own operations (`backends.md § The semantic vocabulary`, D152). So an instruction's selection
pattern does not need to be written: for many forms it *is* the semantics.

**Decided (Claude, 2026-12-11, D262):** selection rules are derived in four levels. Every derived
rule is checked exactly as a hand-written one is (D153, D261): the derivation is never trusted.

| level | what | how | when |
|---|---|---|---|
| 0, **inversion** | a form whose semantics is one register write of a pure expression over its operands | the expression, read as a pattern, is the rule's left side; the form is its right | with selection by extraction |
| 1, **composition** | fused pairs and short sequences: a flag setter with a flag reader, a load or store with an address computation, a move-wide sequence | substitute one form's semantics into another's, simplify with the mid-end's own rules, keep the cheapest sequence for each distinct pattern | with selection by extraction |
| 2, **parameterised idioms** | division and remainder by a constant through a high multiply, multiplication by a constant through shifts and adds, constant materialisation | target-independent rules whose side condition is the theorem's hypothesis (for division, the Granlund–Montgomery bound on the magic number); the pattern they produce is found by level 0 | after the loop phase |
| 3, **synthesis** | rules nobody thought of: for a costly pattern seen in the corpus, search for a cheaper machine sequence; for the mid-end, enumerate small terms and find the equal ones | offline tools in the manner of Souper, Minotaur, Ruler, Isaria and Hydride. Candidates are found by evaluating at `i4`, which the interpreter does exhaustively and fast, then proved in the tiers above. Their output is a checked-in rule table that CI regenerates and compares | after the scalar milestones |

Level 0 on AArch64 covers, with no rule written: `madd` and `msub`; `add`/`sub`/`and`/`orr`/`eor`
with a shifted or extended second operand; `umulh` and `smulh` (their semantics is the high half
of a double-width product, which the IR writes directly because integers have any width);
`ubfx`/`sbfx`/`bfi`; `csel`, `csinc`, `cset`; `clz`, `rbit`, `rev`; and every load and store
addressing mode, including the scaled, sign-extended index that matmul's inner loop lacks. Level 0
and the graph together are what GCC's `combine` does one tree at a time, done over every
alternative at once.

**Built (2026-12-17, D1296–D1299), level 0.** `backend/…/derive.sysl` reads a target's description
and nothing else: a form writing one integer register (of the description's `int_classes`) from a pure
expression over integer registers, ranged immediates and described predicates (`preds`, D1297) is a
rule; every other form is listed with the reason. A toy target in `tests_derive.sysl` gets its rules
with no A64 code. On AArch64 it derives 100 rules from 88 of the 985 forms: `add`/`sub`/`and`/`orr`/`eor`
over registers with each shift the instruction has of the second operand (a rotated one is the logical
operations' alone, D2434), and their immediates; `neg`, plain and shifted (D2433), `mvn`, `mul`,
`madd`, `msub`, `smull`/`umull`, `sdiv`/`udiv`, the shifts and rotates by register and by immediate,
`clz`, `rbit`, `rev`. Each passes D153's check before it is used, in the gate (D1299). **Spec change
(2026-12-17):** the paragraph above promised level 0 the extended operands, `umulh`/`smulh`,
`ubfx`/`sbfx`/`bfi`, `csel`/`csinc`/`cset` and the addressing modes. None of these is level 0 as built:
A64 describes no extended-operand form; `umulh`'s semantics computes at 128 bits, a width the legal
graph never holds; `ubfx`'s computes on its immediates (`64 − width`), which no node is; `csel` and
`cset` read the flags (level 1's fused setter and reader); and a load writes from memory. The
paragraph's list is level 0 and level 1 together, and the share is 88 forms of 985, against the 90 %
promised below for a new target's *instructions*: most of A64's 985 forms are loads, stores, atomics,
floats and conditionals that level 0 does not reach. Counted by instruction, over the 15 bench
programs and the 8 cmit test programs at `-O1` (2026-12-17), derived rules emitted 958 of the 3,843
instructions selection made, 25 % (from 8 % in `printed/list.c` to 71 % in `smallarr.c`); the hand
rules made the rest: calls and their arguments, loads and stores, compares with their branches and
`csel`s, constants and conversions. The 90 % is level 0 and level 1 together, and level 1 (fused flag
setters and readers, address forms) is where most of the rest is. **Since (2026-12-25, D2601):** A64
describes `add` and `sub` with an extended operand (`MAluX`), and level 0 derives them; with them it gives 112
rules from 96 of 1,399 forms. Level 2's division by a constant is built too, in legalisation, where the
target's row says a high half exists (`mir.md § Division by a constant`, D2604).

This is how the design serves "easy back ends that work well". A back-end author writes each
instruction's operands, encoding and semantics, which the description requires anyway for the
encoder, the interpreter and the checks. From that alone they get: the fallback rule set's
coverage check (D154), every level 0 and level 1 rule, the target-independent rules priced by
their own instruction costs, and a report naming every form no rule reaches (`dead forms`,
`backends.md`). What they still write by hand is what is not a pure expression: calls and the
frame, and the fallback rule for any key whose natural instruction is not derivable. A
**prerequisite** is that the A64 member finishes moving to the description (`backends.md §
Migrating the A64 member`); until a form has a `sem`, it has no derived rule.

## The inventory, and the order of work

Each item names its prerequisite, the measured cause it answers, and a target. The targets are
geometric-mean run time against clang `-O2` on `bench.md`'s kernels, today 3.84×. They are
estimates until each lands, and `bench.md` replaces them with measurements.

**Decided (Claude, 2026-12-11, D274):** the order is (a) to (h) below, and each item lands with
its number measured.

| | item | prerequisite | answers | target after it |
|---|---|---|---|---|
| a | `promote`, with dominators, the loop forest and the pass manager | none | cause 1; every kernel | ≤ 2.5× |
| b | the e-graph core: sessions extracting IR, hash-consing, folding, the algebraic rules and their prover, facts, memory versions | a | cause 2 (reuse); bits, bytes | ≤ 2.0× |
| c | loops: `rotate`, placement by frequency, recurrences, strength reduction | b | cause 2 (hoisting); matmul, sieve | ≤ 1.7× |
| d | selection by extraction, derived rules of levels 0 to 2 | b, the A64 description | cause 3; matmul, bits; code size | **≤ 1.5×**, size ≤ 1.1× |
| e | the module phase: inlining, summaries | b | call-heavy kernels | ≤ 1.3× |
| f | SLP rules, then loop vectorisation | c, d, g | bytes, sieve, matmul | ≤ 1.1× |
| g | dependence analysis on top of recurrences and alias analysis | c | prerequisite of f | — |
| h | profile hooks | a | — | — |

After (d), the kernels clang vectorises will still be two to four times slower; the others should
be within 1.2×. matmul's inner loop should be seven instructions or fewer (one scaled-index load,
one load through a bumped pointer, the bump, `madd`, the counter, the compare-and-branch) against
today's 25.

### (a) Promotion

**Decided (Claude, 2026-12-11, D263):** promotion is **EMIT's pass**, and cmit keeps lowering
every local to a slot.

The alternative is for the front end to build SSA directly (Braun et al.'s algorithm, as Go's
compiler and Cranelift's front-end builder do). It does not remove the pass: aggregates exist only
in memory (D9), so a struct local needs scalar replacement however its front end was written;
inlining exposes new promotable slots (`byval` and `sret` arguments, a local whose address was
passed to the inlined callee); and every front end would re-implement the same algorithm. Slots
are also what `-O0` wants for debugging. So `promote` is one pass, run at `-O1` and again after
inlining:

- It splits a slot into the byte ranges its accesses use, when every use of the slot's address is
  a `load`, a `store`, a `copy` or `fill` pointer with a constant length, or a `ptr.add` by a
  constant feeding one (scalar replacement). The ranges of the loads and stores are joined where
  they overlap, each joined range a **piece**; a `copy` or `fill` cuts the slot at its ends, and a
  `copy` between two split slots makes their pieces agree across it. A piece whose accesses do not
  all convert exactly stays in memory as a slot of its own, and the rest of the slot still splits
  (**Decided (Claude, 2026-12-13, D730)**). Atomic accesses, a variable offset or
  length, an access outside the slot and a copy from the slot to itself keep the whole slot
  (**Decided (Claude, 2026-12-13, D735)**); so does an index that is not a constant (**Decided
  (Claude, 2026-12-13, D737)**). A range with a volatile load or store is a piece that stays in memory,
  with every access to it, and is never loosened, forwarded or dropped; the rest of the slot splits
  (**Decided (Claude, 2026-12-25, D2651)**).
- A `copy` touching a split slot is cut where either side's pieces are cut, and each part becomes a
  move of a value, a load of memory at the piece's type, a store of a value, or a `copy` of that
  part. A part is moved at its piece's type, which never reads a pointer as an integer; bytes no
  access gives a type stay a `copy` (`ir.md § Poison and freeze`); and memory copied into a value
  is read there only when every later read of the piece is that same read and nothing copies it on,
  since one typed read would otherwise stand for bytes whose poison and provenance are kept apart
  (**Decided (Claude, 2026-12-13, D733)**). A `fill` of a whole piece with a constant byte is that
  piece's constant: zero is every integer's, float's and pointer's; another byte an integer's
  whose bits fill its bytes, or a float's (**Decided (Claude, 2026-12-13, D734)**). A fill of part
  of an integer loosens it (below), so the part filled becomes a whole piece of its own.
- A piece nothing reads goes with its writes; a piece nothing writes is poison at every read, and a
  copy of it writes nothing (**Decided (Claude, 2026-12-13, D732)**). A piece kept in memory is
  aligned as its offset allows (**Decided (Claude, 2026-12-13, D736)**) and named by its offset
  (**Decided (Claude, 2026-12-13, D738)**).
- Each piece's type is its widest store's, an integer among several as wide (**Decided (Claude,
  2026-12-13, D731)**), and its values are SSA values, with block parameters
  placed on dominance frontiers; for structured regions those are the `loop` parameters and `if`
  results. Parameters are pruned by liveness. A structured operation also gets a result for a slot
  whose value after it was stored or joined inside it, even where one path alone leaves it and
  nothing joins: a value made inside a region is visible outside only as a result
  (**Decided (Claude, 2026-12-11, D284)**).
- A range that is read before any store yields `poison T`, which is what the IR says fresh memory
  holds. LLVM's `mem2reg` yields `undef` here, the value EMIT does not have.
- **A `load.indet` promoted is the value stored, as it is** (**Decided (Claude, 2026-12-23, D2354)**),
  since poison stored is read as poison. What nothing wrote is what differs: a piece starts as zero and
  not `poison T` where a `load.indet` may read it, itself or after a `copy` of the piece to memory or to
  a piece of which the same is so. A vector, which has no zero, starts as a `freeze` of poison. A read
  that stays in memory, or is forwarded to the memory copied from, stays a `load.indet`; and memory
  copied into a value that a `load.indet` reads is itself read by one. A `slot.end` writes such a piece
  what it started as, since the slot's bytes are then nobody's again, and no read is forwarded past the
  end of the slot it would read (**Decided (Claude, 2026-12-25, D2652)**).
- A range read at a different type than it was written stays in memory, unless the read is exact:
  an integer read anywhere inside an integer (`shr.u`, then `trunc` or `ext.u`), or an integer and
  a float of one width (`bitcast`); a store converts by the same two, or as a narrower integer of the
  same store size zero-extended, as memory holds it (D731). A range ever holding a pointer that is
  read as an integer is not promoted: that load exposes (D94).
- A joined range that a store writes in part, or that a copy or fill cuts inside, is **loosened**
  when every load and store in it is a scalar of its own width (an integer, or a float filling its
  store size): it is cut at the ends of every access, so each run of bytes between cuts is a piece
  of its own. A store over several pieces is split into an integer part for each (`bitcast` first for
  a float); a load over several is put back together (`ext.u`, `shl`, `or`, then `trunc` or
  `bitcast`), and a part nothing wrote makes it poison, as an integer load of a poison byte is. A
  copy between two split slots carries the cuts across, so a loosened range loosens its partner. A
  pointer or a vector among the accesses keeps the range in memory, since their bytes cannot be
  integers (D94) (**Decided (Claude, 2026-12-16, D791)**).
- A piece that would stay in memory is **forwarded** when one `copy` writes it, whole, from memory
  no split piece holds (or from a forwarded piece, so chains collapse), and every read of it comes
  after that copy in the same block, or in the entry block of an `if` or `block` nested there,
  with nothing between that may write the bytes copied from: each read becomes a read of the source
  and the copy in goes. A copy out of it becomes a copy from the source: none at all when it lands on
  the same bytes, a plain `copy` when the two are shown apart (the same base at offsets that do not
  meet, two slots, or a slot and a parameter; **Decided (Claude, 2026-12-16, D793)**), else
  `copy.overlap` (**Decided (Claude, 2026-12-16, D790)**). So a struct returned into a local that is passed on is
  copied once, from the temporary into the argument, and the local is gone (**Decided (Claude,
  2026-12-16, D792)**).

**Decided (Claude, 2026-12-25, D2649): promotion repeats over what it made.** A slot whose address was kept in
another slot is free once that one is a value, so the pass runs again as long as it split or promoted a
slot, up to `layers` times (8). **Decided (Claude, 2026-12-25, D2650): and after a session.** A session folds the
branch, the comparison or the call argument that held an address. After one, a function that `promote` was
run on is promoted again, and only if a load or store moved is there another session, up to `promotions`
rounds: 2 at `-O1`, 4 at `-O2`. Rotation, carrying and unrolling do not run again, and the back session starts
no round.

Effect: this removes most of matmul's 25 instructions' loads and stores and is the largest single
step; `-O0`-to-`-O1` gains from register promotion alone are commonly two to three times on loop
kernels.

**The analyses' graph. Decided (Claude, 2026-12-11, D280):** dominators, frontiers and the loop
forest are computed on one flow graph whose nodes are *segments* of blocks — a run of operations
ended by a structured operation or a terminator — so plain blocks and regions are one graph and
each analysis is written once. **Decided (Claude, 2026-12-11, D282):** the loop forest is natural
loops; an edge into a cycle with two entries is listed and makes no loop.

**What is built. Decided (Claude, 2026-12-11, D283):** the first landing promotes a slot whose
address is only loaded from and stored to, non-volatile, whole, at one type that fits it; every
other use of the address, any operation the pass has no case for included, keeps the slot in
memory. Splitting a slot into byte ranges, `copy`/`fill` of a range and the reinterpretations above
are built on it (D730–D738, `opt/split.sysl`): at `-O1`, a C struct local, a struct parameter copied
to a local, a struct returned through `sret`, a union read through another member and an array
indexed by constants leave no slot. Loosening and forwarding (D790–D793) are in the same pass, so an
integer with a byte stored into it, and a struct local only copied in and out, leave none either.
**Decided (Claude, 2026-12-11, D285):** the rewritten function holds only what a path reaches, and a
function with nothing to promote is not rewritten.

**Measured (2026-12-11, the twelve kernels of `bench.md`, timed by hand: CPU time, median of five):**
geometric mean against clang `-O2` 3.76× at `-O0` and **1.79×** at `-O1`, inside the 2.5× target;
against clang `-O0`, 0.67×. Compile time at `-O1` is 1.01× `-O0`'s. matmul runs in 208 ms against
649 ms; its inner loop keeps no local in memory and is 24 MIR operations an iteration (three of
them jumps to the next block), two of them loads, against about 32 at `-O0`: what remains is the
address arithmetic recomputed each iteration, which is (b) and (c)'s.

### (b) The e-graph core

Everything in § The architecture, with the mid-end rule set: constant folding (by calling the
interpreter's operation semantics, so there is one definition of what `div.s.poison` of constants
is; an operation in a `poison` mode over constants that do not fit folds in the mode that gives a value,
`wrap` or `mod`, D2725); identities, annihilators and inverses; re-association toward constants; comparison and
`select` simplification; `ext`/`trunc` chains; known-bits and range rules; store-to-load
forwarding. Extraction is to IR at this step, through the existing legaliser and selector, so the
core is measured before selection changes. Global addresses and stride constants stop being
rebuilt (cause 2, first half).

**Built (D340–D349), in `opt/`'s `graph.sysl`, `rules.sysl` and `smt.sysl`, as the pass `egraph`
after `promote` at `-O1`, ending the checked stage `StRewritten`:**

- the session over pure, one-result operations: hash-consing with one key for both orders of a
  commutative operation (D346, its operands in the canonical order of D1610), constants folded
  through the interpreter's `eval_int` at every width
  (D340), directed unions made by one constructor, and the counted limits;
- pinned operations (D348): a load, a `trap`-mode operation or a `freeze` that a dominating twin
  makes redundant takes its value; memory has one partition with a version per straight path, and a
  load of what was just stored is the stored value;
- extraction at unit cost, ties to the refinement (D344);
- placement at the latest point of least loop depth between a node's operands and its users
  (D345): common subexpressions are written once above their users, values sink into the one path
  that uses them, and loop-invariant values leave loops. This page said hoisting waits for `rotate`;
  it does not need to, because a pure node cannot trap, and the cost without a guarded preheader is
  one operation per entry to the loop. The picked values are visited in the order they are written
  from, users before operands (D1090), since what the loop phase picks for a value may be younger
  than the value's users;
- rules as one term language (D342), 172 of them (232 with the rules that read facts, D699), each proved by the exhaustive tier in every
  `sysl test` and by the solver tier at the widths it records (D343, D347), and 107 by the generic
  tier at every width (D2270);
- the union audit in every checked compile and class consistency in the tests (D349); a test that
  every rule fires, and one that the table reversed writes the same number of operations.

**Not built, each sound to leave out (D341):** facts, scoped facts and the known-bits and range
rules that read them (built since, D690–D700, § Facts); partitions of memory and version parameters at joins (built since, D460–D466,
§ (g)); signed division by a
power of two (built since for a dividend known not negative, D699); dropping the dead arm of a branch on a constant (a skeleton change); a target's cost
table and frequency beyond loop depth; the fuzzer; a generic-tier proof for odd widths (built since, D2270). A global's
address and a wide immediate are constants of the IR, not operations, so the selector still
rebuilds them at each use inside a loop: that half of cause 2 is selection's, in (d).

**Measured** (`bench.md`'s method, twelve kernels, M5 Pro, three runs on a machine doing other
work): run time against clang -O2 is 3.65–3.69× at `-O0` and 1.73–1.78× at `-O1`, against 1.79×
with promotion alone, so the gain over the whole set is about the spread between runs. It is real
where the cause was this step's: matmul runs in 188–198 ms against 224 ms, its inner loop 16 MIR
operations an iteration against 24, with the row offset and `&a[i]` written before the middle
loop and `j * 4` before the inner one. Code size at `-O1` is 1.01× clang -O2's. Compiling at `-O1`
takes 1.11–1.14× the time of `-O0`, against a contract of 2×. What the inner loop still does each
iteration is `ext.s` of `k`, `k * 384` and two address additions — recurrences, which are (c)'s —
and `adr @b` with the constant 384, which are selection's.

### (c) Loops

The loop forest is free where the function is structured: a `loop` region is a loop, its header
parameters are its carried values, and nesting is region nesting. Plain blocks get their natural
loops from dominators; an irreducible cycle is not a loop to the optimiser and is left alone.

**Decided (Claude, 2026-12-11, D264):** there is **no separate scalar-evolution language**. A
recurrence is a *fact on a value*: "in loop L this value is `{a, +, b}`", with `a` and `b`
themselves values of the graph that are invariant in L. Recurrences are found for loop parameters
whose back-edge argument is the parameter plus an invariant, and are propagated through `add`,
`sub`, `mul` by an invariant, `shl` by a constant, `ext`, `trunc` and `ptr.add` by the ordinary
fact machinery; their arithmetic creates ordinary nodes, simplified by the ordinary rules. LLVM's
SCEV is a second expression language with its own folder, its own cache and its own invalidation
bugs; its expander then emits code that no cost model has seen.

**Decided (Claude, 2026-12-12, D400):** `rotate` is a skeleton pass between `promote` and
`egraph`. A `loop` region whose entry starts with a pure test and a bare `break` is written as
the test on the first values (the **guard**), then the loop with the test at each `continue`.
After it, what is hoisted runs only when the body does, and every way round the loop is dominated
by "the test did not leave", which is where a counter's range and an exit's trip count are read
from. It does not by itself save a branch per trip: the flattened latch is still a conditional
branch past a jump, and making that one branch is block layout, in the back end.

**Decided (Claude, 2026-12-12, D402):** a recurrence is stated in **wrapping arithmetic**: on the
n-th arrival at the loop's head the value is `a + n·b` modulo its width wherever it is not poison.
This page said only "`{a, +, b}`"; the wording matters because an added parameter must *refine*
the value it stands for, and a parameter stepped in the original's own `poison` mode would be
poison where the original was merely unused. Two flags say what does not wrap:

- **No-wrap comes from the modes.** A recurrence stepped by `add.poison.s` or by a `trap` mode does
  not wrap by its own definition; one stepped by `add.wrap` needs a range fact, and gets one where
  every way round is dominated by a test that bounds the counter — directly, or through the guard
  and the latch of a rotated loop. This is the information a C `int` index carries and that makes
  `ext.s` of an index disappear: `ext.s` carries a recurrence on only where it does not wrap as
  signed, `ext.u` only where it does not as unsigned.
- **Trip counts** come from the exit comparison and the recurrence (D403): for a counter stepping
  by 1 or -1 toward an invariant limit, the arrival on which the test leaves is a value —
  `limit - start` — with a constant bound from the two ranges. A test with no such count (another
  step, a loose comparison with a value) is left where it is.
- **Strength reduction adds alternatives, it does not replace** — and **(D404) it adds them only
  for what the choice takes.** This page had the phase add a parameter and a union for *every*
  recurrence used in the loop and let extraction price them all. Built, the recurrence fact is the
  alternative: it costs nothing to hold, and a parameter, its step and its union are made only for
  a candidate the per-loop choice takes. The reason is the next bullet: extraction prices one value
  at a time and a parameter is a leaf, so it cannot see what a parameter costs or what it frees.
- **Choosing the set of induction variables** is a per-loop search over the candidates (which
  parameters to keep, whether the exit test moves to a new one), costed by counting the nodes
  extraction would write in the loop, an address its loads and stores take costing what they cost more
  through it (`Costs`, D2370: a base plus a constant within the target's displacement range, D951, plus
  a register, or plus a register scaled by the size read), and nothing on AArch64. It is greedy: the cheapest strictly cheaper
  reading — one candidate, with or without an exit's test moved to it — until none is cheaper, to
  at most four parameters. For `load i32, (ptr.add %base, (shl %i, 2))` the graph then holds the
  scaled-index form, and on a target without it the pointer-bump form. LLVM's loop strength
  reduction asks `TargetTransformInfo` to guess those.
- **The original counter dies only when every use moves (D406).** A head parameter with a
  recurrence is kept going round only while something other than its own step reads it; one that
  nothing reads is not written, with what it started as and what stepped it. A moved test is
  `cmp.eq` of the new parameter with its value on the last arrival, computed once before the loop.
  **Decided (Claude, 2026-12-16, D952):** the choice prices exactly those readers — a read past
  the exit and the start of a loop inside count, as D406 counts them. **(D953)** A test may move to
  a parameter the loop already has, not only to one the choice adds.
- **Recurrences one constant apart are one induction variable (D950).** Values of one type and one
  step whose starts differ by a constant (D954 compares the starts as sums) are a family; a trial
  that takes one as a parameter reads every other member as it plus the constant, free where an
  address folds the constant (D951: the target's displacement ranges in `Costs`) and one add
  otherwise, and a parameter the loop had in the family stops going round. Sharing is whole (D955);
  which member is taken is the search's choice, so the one whose offsets fold wins. LLVM's LSR finds
  the same sharing by enumerating formulae per use and pruning them by heuristics; here it is a fact
  the phase already holds, priced by the one count.
- **Hoisting** is elaboration's placement rule and needs nothing else, once `rotate` has given
  each loop a preheader that runs only when the body does.

**What holds a loop union (D405).** A rule's union is proved by the rule's tiers; a recurrence union
joins a node to a new leaf and cannot be. Its soundness is the induction over arrivals above, and
it is checked twice, both times through the judgment the phase records when it makes the union
(§ Correctness item 8). The audit, in every checked compile, holds the judgment to the records and
to what elaboration writes, without the phase's own code (D1151): the parameter starts as and steps
by the recurrence named, and the step the samples apply and the value carried round are that
recurrence's. A share is the shared parameter plus the constant recorded. An exit union's test is
`eq`/`ne` of its parameter against start plus trip count times step, in a width no arrival up to the
exit's most wraps. The tests' class-consistency samples step every loop parameter through the
interpreter and compare an added parameter with the node it stands for on that arrival, and an exit's
two tests on the arrivals the sample's trip count reaches (D1156).

**Decided (Claude, 2026-12-17, D1152):** an exit test moves only to a value that is never poison where
the test stands: a sound value, one stepped by a wrapping add from a sound start, or one a load or
store has gone through before the test. Otherwise the new test would branch on poison where the
written one did not, the bug LLVM's LFTR had and fixed with a `freeze`.

On `ir.md`'s own example, the loop phase finds `%i = {0, +, 1}` and so `%q = {%p, +, 8}`. With no
address form for nothing it adds a parameter carrying it, and the scaled index is not written:

```
%r = loop 'l (%i = i64 0, %acc = i64 0, %0 = %p) -> i64 {
    %done = cmp.uge %i, %n
    if %done { break 'l %acc }
    %x = load i64, %0, align 8
    %acc2 = add.trap.s %acc, %x
    %i2 = add.wrap %i, i64 1
    %1 = ptr.add %0, i64 8
    continue 'l %i2, %acc2, %1
}
```

On AArch64 the scaled-index load costs the same as the plain one and saves the bump, so the choice
keeps `%i` and adds nothing. On a target with no indexed addressing it adds `%0`, and where the
trip count is bounded — a C `int` counter — it then moves the exit test to `%0` and `%i` is gone;
here the counter is 64 bits against an unknown limit, a pointer stepped by 8 could come round to
the same address before 2^64 trips, and the test stays.

**Built (D400–D406, D950–D955), in `opt/`'s `rotate.sysl` and `recur.sysl`:** `rotate`; ranges,
scoped truths and recurrences as facts; trip counts; the choice, with the target's address forms;
families of recurrences sharing one parameter; dropped parameters; the audit and the samples.

**Not built, each sound to leave out:** the facts § Facts lists beyond these three (built since,
D690–D700), and scoped unions (D401; not needed, D697); a recurrence whose step is computed in the loop, an unsigned count down, and
anything of higher degree (D402); trip counts for steps other than ±1 and for loose tests against
a value, and exits of plain-block loops (D403); rotation of plain-block cycles and of tests with
effects (D400), though the order of the blocks still ends such a loop in its test (D2616).

**Calls that differ only from trip to trip. Decided and built (Claude, 2026-12-24, D2543), in `opt/`'s
`unroll.sysl`.** The skeleton pass `unroll` runs between `carry` and `egraph`. A counted loop inside another, whose body does
nothing but compute and call functions that only compute, has its first trips written out before it, where a trial
session shows that every one of those calls is then shared or leaves the outer loop. It unrolls for no other reason.

**A function's calls of itself. Decided and written (Claude, 2026-12-25, D2583–D2588), in `opt/`'s
`self_calls.sysl`.** The skeleton pass `selfcalls` runs between `promote` and `rotate`, at `-O1` and `-O2`. A call a
function makes of itself, whose answer it then returns, is another trip of a loop round the body. So is one whose
answer is first joined to other integers by operations of one kind, which may be done in any order: sums and differences,
products, one bitwise operation, or one `min` or `max`.

```
func @f(%n: i32) -> i32 {              func @f(%n: i32) -> i32 {
    %c = cmp.slt %n, i32 2                 %v, %total = loop 'self (%n.1 = %n, %acc = i32 0) -> (i32, i32) {
    if %c {                                    %c = cmp.slt %n.1, i32 2
        ret %n                                 if %c {
    }                                              break 'self %n.1, %acc
    %a = sub.poison.s %n, i32 1                }
    %x = call @f(%a)              =>           %a = sub.poison.s %n.1, i32 1
    %b = sub.poison.s %n, i32 2                %x = call @f(%a)
    %y = call @f(%b)                           %b = sub.poison.s %n.1, i32 2
    %z = add.poison.s %x, %y                   %acc.1 = add.wrap %acc, %x
    ret %z                                     continue 'self %b, %acc.1
}                                          }
                                           %z = add.wrap %total, %v
                                           ret %z
                                       }
```

Nothing with an effect may stand between the call and the `ret` (D2584). The numbers are gathered in the mode that wraps,
since they are added in another order (D2585), and a sum of floats is never one. Each activation had slots of its own,
which began as bytes nobody wrote, so every slot is ended before each `continue` (`slot.end`, D2586). A function whose slots' addresses get
out, that has an `alloca`, that is `weak` or variadic, or that is `inline.never` and calls what may return twice keeps
its calls (D2586, D2587).

**Copying a loop's body for speed. Decided and written (Claude, 2026-12-25, D2592–D2596), in `opt/`'s
`spread.sysl`.** The skeleton pass `spread` runs at `-O2` only, last before `egraph`. An innermost loop of a few known trips is
written whole, 128 operations at most. One that ends in a test of a counter against a limit goes four or two trips at a
time, 64 operations at most, while more than that many are left, and the loop as it was follows for the rest. The second
is judged by a trial session: a trip must cost an eighth less. The first session judges the function as it stands, and where no
loop is worth another form, or a trial's forms are all taken, what that session wrote is what `egraph` would write,
which therefore takes it instead of running its own (**Decided (Claude, 2026-12-25, D2680)**).

**Locations carried round a loop. Decided and built (Claude, 2026-12-23, D2445–D2453), in `opt/`'s
`carry.sysl`.** The skeleton pass `carry` runs between `rotate` and `egraph`. For `*out += a[i]` through a
`restrict` pointer it leaves

```
%0 = load i32, %out, align 4
loop 'l (%i = i32 0, %1 = %0) {
    …
    %y = add.poison.s %1, %x
    …
    if %c {
        store %y, %out, align 4
        break 'l
    }
    continue 'l %j, %y
}
```

It gives the location a stack slot, points the loop's accesses at the slot, and lets `promote` make the slot a
parameter. What it decides is about memory alone:

- **Which locations** (D2446): an address the loop does not change, of one type, where every other access of
  the loop is apart by rules 1, 2, 3 or 5 below or both only read. Volatile and atomic accesses, fences, calls and
  exposes block all but a slot whose address never escapes. A `slot.end` (D2554) is a write of its slot to a
  location the loop stores, whose store after the loop would come too late (D2560). To one it only reads by plain
  loads it is nothing: after it they give poison, and any value will do for that. A `load.indet` gives some value
  there, never the poison the slot may have held, so the end is a write to a location read by one, if its address may
  be the function's own into that slot. A pointer that came from memory or a call is dead after the end, and is carried
  past it (**Decided (Claude, 2026-12-25, D2657)**).
- **The store after** (D2447) is made on each way out, only where the loop stored. If only some paths there did,
  an `i1` beside the value says which, and the store is under an `if`. So a loop that stores nothing writes
  nothing: the memory may be read-only or another thread's. A location this thread stored just before the loop needs no flag.
- **The load before** (D2448) is made only where the loop may read first, and only where the bytes are known to be there
  and the loop's own: an unescaped slot, an access that dominates the loop with nothing between that frees or orders, or
  one every path from the loop's top reaches. A global is no such proof, since another thread may be writing it.
  It is one `load.indet` where any load it stands for is (**Decided (Claude, 2026-12-24, D2361)**).
- **Traps** (D2449) do not keep a location in memory, as memory is no part of how a trapping run ends.
- **Registers** (D2450, D2488): the most worth first, into what the description's banks have left after what
  the loop reads and carries already, and 4 spare. The banks are counted as the allocator splits them: only
  the registers a call keeps, where the loop calls; only those it destroys, where the function calls elsewhere.
- **The outermost loop first** (D2451). Against LLVM and GCC: D2452. What is left out: D2453.

**Measured (`carry`):** instructions retired at `-O1` on M5 Pro, best of three, the base `970e039` and this step. The fifteen bench
programs compile to the same object, byte for byte: nothing in them qualifies. Compiling them retires
0.3 % more. Nine kernels written for the rule, in millions of instructions and bytes of code:

| kernel | before | after | | bytes before | after |
|:--|--:|--:|--:|--:|--:|
| `sum` through `restrict` | 668 | 504 | −25 % | 268 | 268 |
| `fields`: a count, a total, a least and a greatest in a struct | 1487 | 1159 | −22 % | 368 | 408 |
| `nested`: a total round two loops, a row's round one | 1168 | 845 | −28 % | 356 | 356 |
| `globals`: two `static` counters, one under a condition | 1610 | 1118 | −31 % | 316 | 316 |
| `sometimes`: two stores under a condition, one with a flag | 1323 | 1282 | −3 % | 424 | 428 |
| `many`: 32 fields of a struct | 749 | 602 | −20 % | 964 | 1008 |
| `short`: one or two trips | 391 | 382 | −2 % | 288 | 288 |
| `neg_hist`: a table indexed by the data | 1077 | 1077 | same object | 260 | 260 |
| `neg_alias`: a pointer that may meet the array; a call in the loop | 790 | 790 | same object | 404 | 404 |

The bytes `fields` and `many` gain are the stores after the loop. `many` carries what fits the registers and leaves
the rest in memory.

**Measured** (`bench.md`'s method, twelve kernels, M5 Pro, a machine doing other work): three runs of
the merge base `629c381` and three of this step, alternated in one job so both saw the same load.
Run time against clang -O2 at `-O1` is 1.71–1.73× against 1.75–1.78× before, a gain about the size
of the spread between runs. Per kernel, the median of the three runs of `emit -O1 / clang -O2`:

| kernel | before | after | | kernel | before | after |
|:-------|-------:|------:|-|:-------|-------:|------:|
| bits    | 2.09 | 2.16 | | matmul  | 2.11 | 1.74 |
| bytes   | 2.31 | 2.18 | | queens  | 3.55 | 3.57 |
| collatz | 1.51 | 1.44 | | sieve   | 2.04 | 1.96 |
| crc32   | 1.34 | 1.36 | | sort    | 1.14 | 1.18 |
| fib     | 1.94 | 1.84 | | strhash | 1.12 | 1.11 |
| interp  | 1.99 | 2.08 | | trees   | 1.17 | 1.18 |

matmul is the one clear gain: 122.6 ms to 110.2 ms (medians). bits is slower by about 3% in every
run (128–133 ms before, 132–133 ms after); its loops have no recurrence to use and gain only the
guard and the copied test. The rest move by less than the spread. Code size at `-O1` rises from
1.01× to 1.08× clang -O2's: the guard and the copy of each test are new code. Compiling at `-O1`
takes 1.27–1.37× the time of `-O0`, against 1.11–1.20× before and a contract of 2×.

Inner loops, in MIR operations executed per iteration, branches counted (`cmit -O1 -S`):

- **matmul**, `s += a[i][k] * b[k][j]`: 15 before, 11 after. `sxtw k`, `k * 384`, `adr @b`, the
  `movz 0x180` and the address addition are gone: `&b[k][j]` is a pointer stepped by 384, `a[i][k]`
  keeps the scaled index the target forms for nothing, and the exit is `cmp k, 95` at the bottom
  of a 64-bit counter.
- **bytes**, `copy` and `compare`: 10 to 9 and 14 to 13, each losing its `sxtw` to a 64-bit
  counter tested against `n - 1` computed once. `move_up` (12) and `fill` (9) are unchanged:
  `move_up`'s two `sxtw`s would take two new parameters, and neither alone is strictly cheaper.
- **sieve**, `composite[j] = 1` with `j += i`: 11 before and after. The step is a value, so there is
  no trip count (D403) and the test cannot move; a new 64-bit parameter would trade the `sxtw` for
  an `add` and is not cheaper. The per-iteration `adr @composite` and the `and` of a constant are
  selection's.

### Slot sharing

**Decided and built (Claude, 2026-12-24, D2555, D2556), in `opt/share.sysl`:** the pass `share` runs on legal
IR, before the back session, at `-O1` and above. Two slots that are never live at one point become one slot,
as large and as aligned as either needs, and each `slot.end` goes, but for those the last item asks for.

- **Live** at a point is a slot that some path to it touched with no `slot.end` since, and that some path from
  it touches before one. For a slot whose address was given away only the first is asked, since a callee or a
  loaded pointer may touch it unseen. To touch is to access the slot, compare its address or
  give it away, through any value that may point into it, followed through `ptr.add`, `select`, `freeze`,
  `ptr.with_addr`, parameters and results; computing or handing on a pointer touches nothing. Two slots touched by one
  operation are live together.
- So a slot never given away needs no `slot.end` to share, and one that is needs its end.
- **Never shared:** a slot whose address becomes a number, which a program may compare; a slot of no bytes;
  and any slot of an `inline.never` function, which may hold a call that returns twice (D2470).
- A slot whose address was given away shares only with others that were, so what the function alone can reach
  is still known to be that.
- The largest slot is placed first, and each takes the first place where it is live with nobody. Slots of one
  place all start at its first byte, so no address becomes a sum.
- **A life begins in bytes nobody wrote** (**Decided (Claude, 2026-12-25, D2655)**). What another life left may be
  poison that was stored, which a `load.indet` reads as poison and the back session would forward to it. So a
  `slot.end` of the place stands before each operation that begins a life — it touches a slot no path to it has
  touched since an end — where some path left something there. Nobody else in the place is live at that point, so
  it ends nothing wanted. A slot in use on one path to such an operation, while on another its place holds what
  another life left, has a place of its own and keeps its own ends.

Flattening deletes the ends, after the last pass that carries a stored value to a load. From there a load reads
what the machine's bytes hold, and no stage has a rule for what those once were.

It runs last because the sessions before it tell slots apart by name: a store to one says nothing of another.
After it the back session sees one slot where there was one place, and orders its accesses as any slot's. The
inliner ends each slot a body brought, `byval` copies among them, where the call was (D2555), so two calls
inlined one after the other use one frame between them. A piece that `promote` makes a value has no end;
one left in memory keeps its slot's.

### (d) Selection by extraction

§ Selection is extraction and § Rules derived, on the back session. The `% 100` in the baseline
becomes a multiply-high and a multiply-subtract by level 2; `mul` + `add` becomes `madd` and the
indexed loads become one instruction each by level 0.

### (e) Inlining and the module phase

LLVM's inliner walks call-graph SCCs bottom-up and decides each site by a threshold on an
*estimate* of the callee's size after simplification — `InlineCost`, a second, cruder copy of the
optimiser — interleaved with function passes through a CGSCC pass manager whose invalidation
rules few people can state. Decisions are local and order-dependent, and there is no budget for
the program as a whole. GCC's inliner is better shaped: summaries, a priority queue of sites by
benefit, and a growth budget for the unit.

**Decided (Claude, 2026-12-11, D266):**

- The module phase walks the call graph's SCCs callees-first. A function's mid session runs
  before its callers', so what is inlined is the callee's **optimised** body, and its size is
  known, not estimated.
- A callee whose extracted cost is no more than the call sequence it replaces is always inlined,
  as is `inline.always`; `inline.never`, a body with a `br.label` (D2459) and a recursive SCC's own edges
  never are. That is all of
  `-O1`'s inlining.
- At `-O2`, every other site is judged by **trial**: inline into a copy of the caller, run the mid
  session, and compare the extractor's cost before and after. The benefit is the cost saved,
  weighted by the site's frequency; the price is the size added. Sites go into one priority queue
  by benefit per byte and are taken until a growth budget for the module is spent. The decision
  uses the optimiser itself and the one cost model, so there is no estimator to drift.
- Trials are bounded: only callees under a size limit, only sites that are hot or pass an argument
  with a fact (a constant, a known range, a non-escaping pointer), and a cap on trials per caller.
  A session is milliseconds, which is what makes trials affordable where LLVM could not consider
  them.
- `promote` and the mid session run again on a caller that received a body.

**Decided (Claude, 2026-12-11, D267):** the pass manager has **two units and no invalidation
protocol**. The module phase schedules SCCs, independent ones in parallel; the function phase
schedules functions (isolated regions, `design.md`). An analysis — dominators, the loop forest,
memory versions — is a function from a `Func` to a value, cached with the function's modification
count and recomputed when the count has moved. The count is the manager's, one a function, and
moves when a pass hands back a rewritten function, since passes write a new function and do not
edit one in place (**Decided (Claude, 2026-12-11, D281)**). No pass declares what it preserves, so none can
declare it wrongly, which is the standing bug of both LLVM pass managers. Interprocedural
knowledge is **summaries as data**, computed callees-first and stored on the function: its
inferred effect set (which the IR already has an attribute for), inferred parameter promises
(`readonly`, `nocapture`, `nonnull`, `noalias` where provable), which partitions it reads and
writes, and facts about its result. Summaries, not bodies, are what a later link-time mode needs
to exchange (D24's binary form), so that mode needs no redesign.

Also in the module phase: removing unreferenced internal functions and globals, and treating an
internal global that is never written as a constant.

**Decided (Claude, 2026-12-13, D670–D676):** this cleanup is `module_phase` (`opt/module.sysl`), run
by whoever holds a whole translation unit — `cmit`, on each C file after lowering — at **every**
level, `-O0` included; `optimise` and the back end's object path keep every function they are
handed, since a module compiled by a test or a JIT names its entry points by name and `internal` is
the IR's default (D670). The roots are every definition that is not `internal`, and every one marked
`used` (`ir.md`, D671); the reference graph — calls, addresses in function bodies, initialisers — is
followed to a fixpoint, and whatever is not reached is removed, unnamed declarations included, the
rest renumbered (D672). Above `-O0`, an internal global defined here whose address escapes nowhere
and that nothing writes has each non-volatile load at a constant offset replaced by what its
initialiser holds there, and is marked `constant` unless it is thread-local (D673, D674); the
functions so changed are written again (D675), then removal runs once more. One mechanism serves
every front end, where clang must emit `static inline` functions lazily and LLVM's GlobalDCE runs
only in the optimising pipeline.

**Decided (Claude, 2026-12-24, D2519, D2521):** a function an `init` or `fini` names is a root. An alias is a
declaration, so no pass knows its body or its storage: `module_phase` keeps its target while it is
reached, takes the target's address for escaped (another name may write it), and above `-O0` first writes the
target for each alias of which neither is `weak` (`opt/aliases.sysl`). A `weak` alias, and an alias of a `weak`
definition, stay as they are, so no body the link may replace is relied on through either name.

**Decided (Claude, 2026-12-16, D870–D880):** `-O1`'s inlining is `inline_calls` (`opt/inline.sysl`),
run by `module_phase` above `-O0` after the constant globals and before the last removal. The
components come from Tarjan's algorithm over direct calls, a `tail call` included, and are walked
callees first. A function receives the bodies chosen for its calls; then, if a function outside its
component calls it, its `-O1` pipeline runs over a **copy**, which is what its callers receive and
what its cost is read from. The function itself is left to the back end's pipeline, which runs once
over every function as before, so a caller that received a body is promoted and optimised again with
the body in it, and code no call inlines compiles exactly as it did (D870). The cost of a body is its
extraction cost on the target's `Costs`, an operation one and an address its loads and stores take
for free none (D872); the cost of a call is `Costs.call` plus a move for each argument and result and,
for a struct by value, a load and a store a word, or a pointer's move past `reg_struct` bytes (D873).
A body of one block ending in its `ret` is spliced straight in; any other is a `block` whose `ret`s
are `break`s (D874). Never inlined: a callee that is `weak` (D2182), `inline.never`, variadic, or holds a `tail call`;
a `tail call` site; an edge inside a component (D875). An exported or address-taken callee is inlined
and kept; removal decides what goes (D876). Each body's locations name a new inlined scope (D877,
`ir.md` § Source locations).

**Decided (Claude, 2026-12-25, D2589–D2591):** at `-O2` a trial that makes the caller longer may stand too: where a run of the
caller, an operation in a loop counting eight times for each loop round it, costs less by at least as much as the
code is longer, and by an eighth of what the bodies it was given do; by at most 120 a caller; and while the module has not grown by 30 in the hundred of what it costs,
and 120. A callee called in a loop is a candidate whatever its arguments are. This stands in place of D266's queue: the
callers are walked callees first and spend the module's share as they come.

**Decided (Claude, 2026-12-24, D2465–D2469):** the price above is the call's own, so a call it refuses is **tried**
at `-O1` as well, with no growth allowed. Where an argument tells the optimiser something (a number, a null, a struct by
value, the caller's own memory) and the body costs at most four times its call, the caller is optimised with the
calls and with the bodies. The bodies stay when it costs no more with them, less the callees that go with their
last call (D2465, D2467). There a call counts as its call's cost and a copy by its words (D2466). All candidates are tried
together, then the cheaper half, three trials at most. Then, over what is left, a function **one call names** is
absorbed by its caller, up to 2,000 operations together (D2468); this comes last so that a small function reaches
its callers before the large one it calls makes it large. Neither may leave more than 256 bytes of a body's own memory in the
caller's frame, or any in a caller that recurses (D2469). A function that calls `setjmp` is `inline.never` (D2470).

**Decided (Claude, 2026-12-24, D2541, D2542):** of D267's summaries, the **effect set** is built (`opt/summary.sysl`).
`summarise` runs before inlining and again after it, and declares on each function the effects its body and
its callees have; a call has its callee's. A `weak` definition and a declaration keep what they declare. What a
visible body does is believed over what the function declares; the declaration takes out only what the body
cannot settle, which is whether a trap is reached, whether a loop or a recursion ends, and what a function elsewhere
does (**Decided (Claude, 2026-12-25, D2627)**). A call whose results are not used is deleted before each session where its
effects are at most `reads`, with the pure operations that only served it (`opt/unused.sysl`, **Decided (Claude,
2026-12-25, D2629)**). A call
that only computes (it may read, trap or not return, and does nothing else) is then a node of the session's graph: an equal
call before it gives its result, and it leaves a loop that is certain to reach it. Parameter promises and the
partitions a function touches are not built. The trial of D2465 and the absorption of D2468 leave such a call a call where it
leaves a loop its body would have stayed in (D2546).

**Decided (Claude, 2026-12-24, D2545):** an `if` whose sides only work out a few cheap integers is a `select` for each of
its results (`opt/choice.sysl`), on a target that has one.

### (f) Vectorisation

Not before the scalar milestones. LLVM's loop vectoriser and SLP vectoriser are separate passes
with separate cost models that ask the target what vector code will cost and are often wrong;
VPlan is a decade-long rewrite of the first.

**Decided (Claude, 2026-12-11, D268):**

- **SLP was to be rules.** Packing is an equality — `op` of two vectors built from scalars equals the
  vector built from the scalar `op`s — and the graph could hold both forms, as Diospyros and Isaria do.
  **Decided (Claude, 2026-12-25, D2713):** it is a pass over a block instead (below), which keeps what that was for: no cost of its own guessing.
- **Loop vectorisation is a skeleton pass judged by trial**, as inlining is: build the widened
  body, extract both, and compare cost times trip count. **Decided (Claude, 2026-12-25, D2596):** it runs
  after `unroll` and before `spread`, so it is given the loop the program wrote, and `spread` copies the scalar loops
  it left.
- **The IR is ready and must stay so**: fixed vectors with `<n x i1>` masks (D16), reductions with
  an explicit `reassoc` permission, scalable vectors with an active length reserved (D11),
  recurrences and trip counts from (c), and dependence from (g). One addition is foreseen and not
  yet decided in detail: a front end's promise that a loop's iterations are independent, as an
  attribute of the `loop` operation.

**Built (2026-12-25, D2563–D2575): loop vectorisation (`opt/vectorise.sysl`).** The pass `vectorise` runs at `-O2` only,
between `unroll` and the mid session, on a target whose table prices vector operations.

*What it takes:* an innermost loop of one block that leaves by one test of a counter, whose loads and stores go up an element a
trip and stand before that test, and whose other values are elementwise operations, integer reductions, or
values the loop does not change. A front end's own shapes (a `block` for a body, an `if` that picks a maximum) are gone by then: the
pass reads the function as a session leaves it (D2565).

*What it writes:*

    block 'all {
        block 'one {
            if (fewer than s trips) { break 'one }        -- before anything else is worked out (D2701)
            if (two arrays may meet) { break 'one }       -- one comparison each (D2702)
            loop of vectors, n trips at a time
            s trips at a time, for what is left over      -- one trip of them where n is 2s
            the last s trips, some of them again          -- where that changes nothing (D2703)
            break 'all                                    -- or, where no trip is left
        }
        the loop as it was, from where the vectors stopped
    }

`n` lanes fill two registers of the widest lane, or four under a reduction; `s` is half a register of the narrowest lane, and four lanes at least where a
register holds them (D2704). Each test is written only where the IR does not settle it. Where the trips are a known number none is
(D2567), and what the wide trips leave is one trip more (D2706). Where the program's weights say how often the loop goes round,
they choose among the steps (D2705). The counter of
the loop of vectors keeps the mode of its steps where the loop tests the next value, so the session after it can step the addresses (D2575).

*What short loops pay (instructions a call, `a[i] = b[i] + c[i]` over `int`s with no promise; clang's in its own `-O2`):*

| trips | 1 | 2 | 3 | 4 | 7 | 8 | 9 | 15 | 16 | 17 | 31 | 64 | 1000 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `-O1` | 12 | 19 | 26 | 33 | 54 | 61 | 68 | 110 | 117 | 124 | 222 | 453 | 7006 |
| `-O2` before D2701 | 32 | 40 | 48 | 56 | 80 | 38 | 46 | 94 | 50 | 58 | 118 | 122 | 1526 |
| `-O2` | 14 | 21 | 28 | 25 | 32 | 32 | 39 | 46 | 46 | 51 | 70 | 118 | 1522 |
| clang | 17 | 23 | 29 | 32 | 54 | 38 | 48 | 66 | 33 | 46 | 85 | 69 | 789 |

*What must hold:*

- **order:** two accesses change places only by a constant distance, by lying in different allocations, by a `noalias` promise that covers the
  store that moves, or by a test before the loop (D2573, D2702);
- **trips done again:** no load of the loop reads what an earlier store of it wrote, or the loop only folds with an operation that a
  value folded in twice does not change (D2703);
- **poison:** a mode on an elementwise operation is kept, lane for lane; one on a link of a reduction is dropped (D2568, D2574);
- **unwritten bytes:** `load.indet` stays `load.indet` (D2574);
- **the float environment:** an operation that reads the rounding mode or raises flags that are looked at keeps its loop scalar (D2570), and so does a
  sum of floats without `reassoc` on every link, or whose links round in two modes (D2571). An operation in a mode it states is done in lanes of that mode, and what a
  sum's idle lanes start with depends on it (D2762);
- **no effect but plain memory:** a volatile or atomic access, a call, a `freeze` and a `trap` mode each keep the loop as it was.

*What it is worth* is counted with the prices legalisation gives (D2564). A loop already in vectors and the one for what it
left over can be told from any other (`in_vectors`, D2569).

**Not built, each sound to leave out:** a body with an `if` that stores, a stride but one element up, a loop with a second way out, minimums and
maximums of floats, `clz` and the like, and division.

**Built (2026-12-25, D2713–D2719): groups of one operation in one block (`opt/slp.sysl`).** The pass `slp` runs at `-O2` only, last of the mid
passes, on a target whose table prices vector operations:

    %x0 = load f32, %p            %y0 = load f32, %q            %x = load <2 x f32>, %p
    %x1 = load f32, %p + 4        %y1 = load f32, %q + 4   =>   %y = load <2 x f32>, %q
    store (fadd %x0, %y0), %r                                   %z = fadd %x, %y
    store (fadd %x1, %y1), %r + 4                               store %z, %r

*Where it starts* **(D2714):** from runs of stores of one type at neighbouring addresses, cut into powers of two, the widest first. Runs that are
not worth it one by one are tried together, since they may share what they store.

*How it grows* **(D2715):** from what is stored to what that is computed from. The lanes of a node are one operation done by a vector, loads
of neighbours, a constant, one value in every lane (`vec.splat`), or scalars put in one at a time. A group met again is the same node, so it is a graph
and not a tree. A commutative operation's operands are put the way round that fits; a lane that lacks the operation gets its identity;
and where only low bits are wanted, the lanes are only as wide as those.

*What it is worth* **(D2716)** is one count of the whole block as it would be written, in half instructions, from its effects back through what they
need. A mixed graph needs no rule of its own: a lane put in is counted, a lane a scalar still reads is taken out and counted, and a scalar nobody
reads any more is not. The vector prices are legalisation's (`vec_price`, D2564), a constant's is selection's, and which two scalar operations are one instruction
is read from the target's derived rules. Every node is also tried put together from scalars, so where the vectors stop is chosen by the same count.

*What must hold* **(D2717):**

- **order:** each node and each scalar left waits for what it reads and for the earlier accesses that may touch its bytes; where that has no
  order the group is not made. Two accesses are apart as in (f)'s loops: by constants, by allocation, or by a `noalias` promise that covers the store that moves;
- **no effect but plain memory is passed:** a volatile or atomic access, a call, a fence and a `trap` mode each divide the block;
- **poison:** a mode every lane has is kept, others become `wrap`; no lane's poison reaches another;
- **unwritten bytes:** the load is `load.indet` where any lane's was;
- **alignment:** the vector access has the first lane's;
- **the float environment:** an operation that reads or raises what is looked at stays scalar;
- **places:** a vector operation's source location is fused from its lanes'.

*What would wait* **(D2719):** a vector is not loaded from bytes narrower stores have just written, in the block or by the convention
for a struct in registers. Such a load cannot be answered from the stores still waiting to reach the cache.

*Why not in the e-graph* **(D2713).** A rule matches one value and a pack is a list of them, so seeds, lists and their
permutations would be nodes of a second kind. Loads and stores are on the skeleton, and whether four may be one is a question about the block's order, which no
equality states. And extraction prices a tree: what two readers share counts twice, which is exactly where a pack pays. The count here is of the whole
block and shares everything once. What the rules give in return, trying other forms of the same scalars, the session before has done.

**Not built, each sound to leave out:** a reduction into one value (there is no instruction for it in the IR's vectors yet, and two shuffles and two additions
are no fewer than three additions of four lanes); pointers as lanes; lanes of an addition beside a subtraction; loads in reverse or with gaps, which have no legal
shuffle; copies of mixed types; tests at run time that two pointers are apart. A C function whose pointers are not `restrict`, and which stores a lane before
it loads the next, stays scalar: the IR has no classes of types that never alias.

### (g) Alias analysis and dependence

LLVM's alias analysis is a stack of heuristics over an IR whose provenance was never specified;
its type-based metadata is silently dropped by passes and has miscompiled through unions; and
`noalias` was enabled, disabled and re-enabled for Rust over several years as miscompiles were
found. EMIT's IR already states what an analysis may rely on.

**Decided (Claude, 2026-12-11, D265):** two accesses do not alias when any of these holds, and
otherwise may:

1. **Different allocations.** Each pointer's base-allocation fact names one, and they differ. An
   access through a pointer can only touch the allocation its provenance names (`ir.md`, UB item
   1), so this needs no heuristic.
2. **Not reachable.** One pointer is to an allocation that has not **escaped** — its address was
   never stored, returned, passed to a callee without `nocapture`, or exposed — and the other is
   not derived from it. `ir.md` gives the exact reach of an unknown pointer: the exposed
   allocations and those it was derived from.
3. **Same base, disjoint offset ranges.**
4. **Different alias classes** (`!class`), which the front end stated. EMIT invents none, and a
   class is a field of the operation, checked by the verifier like any other, so a pass cannot
   drop it.
5. **`noalias`.** One pointer is derived from a `noalias` parameter and the other is not
   (`ir.md § The noalias promise`, D2330).

A call's reads and writes are its callee's summary. These five are also what partitions memory
for D254. **Rule 5 is not symmetric in time.** The other four say two accesses never meet. This one says
that where they do, a read after the other side's write is poison and a write after it is undefined, while
a write after the other side's *read* is defined. So a load may move back past such a write, and two such
writes may be exchanged, but a load may not move forward past such a write. Everything the session does with
memory moves loads back; dependence analysis, when it comes, must keep the read-then-write pair.

Dependence between loop iterations is alias analysis applied to recurrences: two accesses
`{a, +, s}` and `{b, +, s}` of one base are independent across iterations when the distance
`b − a` is a known constant that is zero, or at least the vector's span. Anything harder is "may
depend". No polyhedral model is planned.

**Built (D460–D466), in `opt/`'s `memory.sysl` and the session in `graph.sysl`:** partitions with
their escape analysis, module-wide for globals, and the per-function cap; what each operation
writes; versions at joins and loop heads; rules 1–3 as a walk down a partition's versions, over
linear offsets and range facts; redundant loads and store-to-load forwarding past disjoint writes;
loads moved to a loop's entry; the audit of every judgment and every moved load, and the samples
that hold rules 1 and 3 to evaluated addresses.

**Built (D2336, D2337), in `origin.sysl` and `memory.sysl`:** which `noalias` parameter each pointer is
derived from, the least fixed point over the operations that keep provenance and the values blocks and
regions pass: one parameter, none, *far* (from memory, a call or an address, so from none but one that got
out) or *any* (from one on some paths only). It is used twice. A parameter that is never let out (stored,
exposed, given to a call) and never mixed with another pointer is **confined**, and what it reaches is a
partition of its own, which no call, no other thread and no other pointer writes, so its loads go past
calls, joins and loops as an unescaped slot's do. A load does not leave a loop past an operation that may
not return, as before: the promise says who writes the bytes, not that they are there. For the others, and
past the budget's count of partitions, rule 5 is a step of the walk, where one address's origin is a
parameter and the other's is another, none, or far with the parameter never let out. The audit finds every
origin again from its operation and every value passed, and refuses a partition for a parameter that gets
out. The samples are not held to rule 5: two parameters may be sampled at one address, which the promise
answers with poison, not by keeping them apart.

**Measured (rule 5):** at `-O1` the fifteen bench programs and every corpus program that says no
`restrict` compile to the same object, byte for byte, as before. `conform/corpus/restrict.c` goes from 458
instructions to 455. Four kernels written for the rule (a scaled copy, a sum through a pointer, axpy, and a sum
of three rows reached through a pointer to pointers) go from 264 to 261, and one run of each build on a machine
doing other work takes 77 and 73 ms, 119 and 112, 76 and 70, and 146 and 76. The loads that leave the loop are the
two fields of the scale, axpy's factor and the three row pointers. The sum is the same code in both builds,
still loading and storing its total each time round, since no pass moved a store out of a loop when this was
measured (`carry` does now, § (c)); so its 7 ms is the measurement's error, and only the last kernel's gain is more than that.

**Not built, each sound to leave out:** rule 4, as the IR carries no classes; `nocapture`, so any address passed to a
call escapes; partitions for `alloca`s; the recurrence facts and the scoped truths in rule 3, since
the walk runs during the build and the loop phase after it (D463); a walk through a join, and one
longer than 16 steps; moving a load out of a loop whose partition the loop writes at offsets apart
from the load's (the stores after the load are not yet values when the load is built); moving a
load out of a branch other than by D464 (b); per-callee summaries of partitions, so every call that writes (D2541) writes
every global's partition; dependence across iterations.

**Measured** (`bench.md`'s method, twelve kernels, M5 Pro, a machine doing other work): three runs of
the merge base `4714d57` and three of this step, alternated in one job. Run time against clang -O2
at `-O1` is 1.71–1.73× before and 1.72–1.74× after; code size stays 1.08× clang -O2's, and
compiling at `-O1` takes 1.28–1.34× the time of `-O0` before and 1.29–1.32× after. Per kernel, the
median of the three runs of `emit -O1 / clang -O2`:

| kernel | before | after | | kernel | before | after |
|:-------|-------:|------:|-|:-------|-------:|------:|
| bits    | 2.03 | 2.15 | | matmul  | 1.73 | 1.84 |
| bytes   | 2.23 | 2.13 | | queens  | 3.41 | 3.52 |
| collatz | 1.46 | 1.49 | | sieve   | 2.11 | 2.14 |
| crc32   | 1.34 | 1.34 | | sort    | 1.14 | 1.14 |
| fib     | 1.89 | 1.89 | | strhash | 1.11 | 1.11 |
| interp  | 2.16 | 2.00 | | trees   | 1.17 | 1.18 |

Every difference is noise: `cmit -O1 -S` writes byte-for-byte the same MIR for matmul, sieve, bytes
and interp before and after, and the inner loops are what (c) left them — matmul 11 MIR operations
an iteration, sieve 11, bytes' `copy` 9, `compare` 13, `move_up` 12 and `fill` 9. The corpus gives
this step nothing to do: its inner loops index arrays by a counter, so every load reads a new
address each iteration; there is no invariant load in an inner loop and no load that a store
or a call between it and its twin hid. What this step changes is the code no kernel here has —
locals left in memory across calls, loads of the same field past stores to others, a loop bound or
a base pointer read from memory inside the loop — and the tests show each.

### (h) Profile hooks

**Decided (Claude, 2026-12-11, D269):** every consumer of "how often" — extraction, placement,
inlining, block layout, spill weights — reads one interface: an estimated execution count per
block. Without a profile it is computed from structure (ten times per loop level, `cold`
functions and arms leading to `trap` or `unreachable` rare). With one, it is the profile. So
profile-guided optimisation changes numbers and no pass. The IR's part is a `weights`
annotation on `br.if`, `switch` and `if`, which is built (`ir.md § Weights`, D2622) and written by cmit for
`__builtin_expect`, and an entry count on a function, which is not. Instrumentation is counters as ordinary IR
inserted by a pass. The count and the counters are built when the first profile is. Block layout is the first to read
weights (`mir.md § The order of the blocks`); the passes here do not yet.

### Weights

**Decided (Claude, 2026-12-25, D2624).** No pass drops a branch's weights silently. What each does with them:

| what happens to the branch | its weights | where |
|---|---|---|
| copied or written again as it is | kept | the module phase, a peeled trip and a self call made a loop, `promote`, `rotate`, a session's elaboration, `carry`, `reach`, `share`, flattening, legalisation, selection |
| copied into another function | kept | `inline` |
| an `if` gains an `else` | kept: it had two ways already | `promote` |
| an `if` becomes a `br.if` | kept: its arms are the ways | flattening |
| a loop's top test becomes a guard and a test before each `continue` | each has the test's own, whose first way leaves in all of them | `rotate` |
| its condition is turned round | exchanged with its ways | the shared selector, block placement |
| a `switch` becomes a chain of tests | each test has its case's weight against the sum of the later cases' and the default's; none where that is 0 against 0 | legalisation of a selector past a register, A64's selection |
| decided, or its `if` becomes a `select` or does nothing | removed with it | a session |
| new, made by a pass | none: nothing is known of it | `carry`'s flags, the guards and tests of `vectorise` and `spread`, the loops made for atomics |

A sum past 32 bits is halved, with the weight beside it, until it fits; a way that is ever taken keeps at least 1.

## Correctness

The repository's rule is that every feature and every edge case has a test, proved able to fail
by a mutation pass. For the optimiser that means each rule, each fact transfer function, each
skeleton pass, each pinning rule and each budget has its own tests. On top of that:

**Decided (Claude, 2026-12-11, D272):**

1. **Every stage's output is verified in every compile**, as today (D194, D195): the IR verifier
   after each skeleton pass, after inlining and after a mid session; the MIR verifier after a back
   session. Each stage has a `Stage` for the tamper hook (D196), and a test plants a fault there
   to show its checker is wired.
2. **Rule proofs run in CI.** The exhaustive tier is part of `sysl test`; a rule without a proof
   record fails the table's own check, and the report prints the count of rules per tier. A
   mutation pass breaks each rule (a wrong constant, a dropped side condition, a swapped mode)
   and requires the prover to refuse it.
3. **Differential testing at every level.** The benchmark corpus and cmit's test corpus are run
   through the IR interpreter unoptimised, through it again after each of `-O1` and `-O2`'s
   IR-producing stages, through the MIR interpreter after the back session, and natively, and all
   must agree as refinement (`interpreter.md § What a comparison checks`), with
   `--freeze=random` so that a dependence on a `freeze`'s choice shows.
4. **Class-consistency checking** is the session's own translation validation. In a test build,
   the session evaluates every alternative of every union on sampled inputs through the
   interpreter and requires each to refine the node it was unioned with, in the union's scope and
   under its facts. This catches a wrong rule, a wrong fact and an engine that built the wrong
   node, at the union where it happened and not at the program's output.
5. **A union audit, cheap enough for every compile**: each union records the rule that made it,
   and with `verify` on, the session re-checks that rule's pattern and side condition against the
   nodes actually unioned.
6. **A fuzzer**: a generator of valid IR (every operation, mode and width, nested regions, memory
   through slots and globals, no undefined behaviour by construction) with the interpreter as the
   oracle and a reducer. It runs each program at every level and compares. The same generator at
   small widths feeds level 3 synthesis. **Built (Claude, 2026-12-16, D1010–D1028)**: the member
   `fuzz/` and the command `emit-fuzz` (`interpreter.md § The fuzzer`). Each program runs at `-O0`,
   `-O1` and `-O2` (D2745) through the interpreter at every stage, under `--freeze=random` too, then the MIR
   interpreter and natively. Its first campaigns found and fixed D1025 and D1026.
7. **Facts are tested as claims**: for each fact transfer function, exhaustively at small widths,
   every concrete value the operation can produce from operands satisfying their facts satisfies
   the result's fact.
8. **Every rewrite that is not a rule of the table leaves a judgment** (D971). **Decided (Claude,
   2026-12-17, D1150–D1156):** the loop phase's recurrence, share and exit unions, the unions with
   the one number the facts allow, a `trap` made `poison` and a `freeze` dropped where facts allow
   it, an operand read as a constant where a truth, fact or access says so, and a settled branch
   each record a `Claim` (`opt/judge.sysl`): kind, premise (with the index of the truth, fact or
   access entry that answered), values, union and place. The audit checks each against its premise
   where it stands, and refuses a rewrite of those kinds that has none (D1155); the judgments are
   audited before the rules, so a wrong one is named and not the rules above it. Class consistency
   samples each where the truths and accesses in force hold (D1156). A checked compile keeps the
   sessions of earlier rounds and audits them too, each finding prefixed `round N:` (D1154).
9. **The passes outside the e-graph are checked by translation validation** (D1380–D1387).
   **Decided (Claude, 2026-12-17, D1380):** every function a pass rewrites — `promote` with `split`'s
   decisions, `rotate`, `carry`, `inline` on the caller with its callees in the module, `constant-globals`,
   and the `egraph` and `back` sessions end to end — is run through the interpreter before and after
   on eight sampled arguments (boundary integers and floats, poison, seeded random values, fresh
   objects, an aliasing pointer, `null`, a writable global; D1381). The trace, the ending, the
   results and every byte of every global and argument object must refine the reference (D1382);
   a sample that froze poison, ran out of steps, or depends on where an allocation lands proves
   nothing. A disagreeing pass is refused as an internal error naming the pass, the function, the
   sample, the arguments and both outcomes. `prune` is checked by each kept function's text (D1383).
   It runs in the library's checked entries — so in every test, the bench's compiles and the
   fuzzer's oracle — and only when `verify` is; `cmit` runs it on `--validate` alone, and a normal
   compile checks nothing (a test counts it).

Rule order must not matter. A test shuffles the rule table and requires the same extracted cost
whenever no budget was hit, on the whole corpus.

## Where EMIT can beat LLVM, and where it cannot yet

Each claim has a test that can refute it. They go into `bench.md` as they become measurable.

| claim | why the design gives it | the test that refutes it |
|---|---|---|
| **No target idiom is missed for want of a spelling** | patterns come from instruction semantics and are matched over every alternative in the graph | For each derivable A64 form, generate every spelling of its pattern up to a depth; EMIT must select the form for all of them. Run the same programs through clang `-O2` and count its misses. EMIT misses none, or the claim is false. |
| **Pure rewrites have no phase order** | nothing is destroyed; unions keep every form | Shuffled rule tables give the same cost (above). |
| **Optimisation and selection agree on cost** | one cost table, read by extraction, loop strength reduction and inlining | On the scalar kernels, EMIT's inner loops have no more instructions than clang `-O2`'s. Where one has more, the cause is filed as a missing rule or a cost error, never as "the mid-end chose otherwise". |
| **Overflow facts are never lost by a rewrite** | the mode is in the name; the original node stays beside its rewrite | A suite of programs whose best code needs a mode's fact after other rewrites have fired (an `ext.s` of a re-associated index, a hoisted checked add); the fact is used in every one. |
| **No rule is unproved** | the table refuses one | The count of unproved mid-end rules is zero in every release. LLVM has no such count. |
| **Aggressive transformations are safe to turn on** | every stage is checked in every compile, and unions are validated in tests | Miscompiles found by users, per release, against those found by EMIT's own checkers first. |
| **Optimised compiles stay fast** | one walk, bounded rewriting, no repeated passes | The compile-time contract below, measured on every landing. |
| **A second back end is good on arrival** | derived rules | For the second target, the share of selected instructions that came from derived rules is at least 90%, with no hand-written rule beyond fallbacks, calls and the frame. |

What EMIT will not match soon, stated plainly:

- **Auto-vectorisation.** LLVM's vectorisers encode fifteen years of cases: interleaving,
  epilogue loops, runtime alias checks, if-conversion of loop bodies, per-CPU costs. On kernels where they fire,
  EMIT stays behind until (f), and for some time after.
- **Tuned heuristics at scale.** Inlining, unrolling and layout decisions tuned over millions of
  lines of real code. Trial inlining is better founded but unproven on large programs.
- **Breadth of idioms.** InstCombine's rules number in the thousands. Proving each rule and
  synthesising candidates narrows the gap steadily, not at once.
- **Library knowledge**: recognising a loop as `memcpy` or `memset`, simplifying `printf` to
  `puts`, `strlen` of a constant.
- **Profiles, link-time optimisation, post-link layout** (ThinLTO, BOLT, sample profiles).
- **Per-CPU scheduling models**, floating-point optimisation under fast-math, exceptions and
  debug information kept accurate through optimisation.
- **Optimal extraction** is NP-hard; EMIT's is greedy and measured against the optimum, not equal
  to it.

**Built (2026-12-17, D1320–D1333), multi-output level 0 and level 1.** Level 0 reads every form as a
*piece* (D1320): each register it writes is a rule, flag writes are left aside (the check runs them), a
two-address register is an input, and a form whose value reads a flag is left for level 1. The writes of
one instance share a group and are a tuple in the back session: once one is needed the others cost
nothing (D1322). A rule is a list of steps over sources answering a write, a pair or a branch's way
(D1321), so level 0 is the one-step case. Level 1 is a bounded search (`backend/…/compose.sysl`,
D1328–D1330) over a finite **catalogue** read from the legal table: at each register width the
arithmetic and bit operations, the rows' operations where they have an instruction, the constant shifts
by each step a row lists, the ten comparisons as values and as branches, `select`, and the extensions
and truncations between widths. For each entry level 0 misses, it tries one step, then two joined by a
register or a state, then three chained through a state; immediates are 0, 1, −1 or the entry's own;
a register that reads as zero may be read; a multiply or divide is a step only of an entry that is one
(D1329); a step that reads constants alone is none, since it makes one (D2601); a register pair may be two byte forms writing its halves. Candidates are screened on 24 inputs
under four state patterns and then judged by D153's check; the cheapest of the fewest steps wins. No
simplifier is needed (**spec change**, D262's "simplify with the mid-end's rules"): a candidate is
judged by evaluation, and `N ≠ V` after a subtract is `slt` because it evaluates so. The tables are
text checked into each target (`b8/level1.sysl`, `k48/level1.sysl`, `a64/level1.sysl`), written by
`tools/derive-search` and held to a fresh search by each member's `tests_level1.sysl`; z3 proves every
line at every immediate sample (D1332, `driver/tests_derive_smt.sysl`). The search takes about 60 s
on Bitty8, 30 s on the 48K and 30 s on A64. Bitty8 gets 32 rules — the byte comparisons as values
through the carry (`sub; and #0; adc a, a` is `ult`), the comparisons as branches, and over its `D`
pair `sub`, `not`, the shifts by 8, `ext.u`, `trunc` and every 16-bit comparison as a branch through
`SBC`'s sticky Z (D999's multi-word equality, found, not written); the 48K 20 (`not` as `xori −1`, `neg`
as `sub r0, x`, `eq` as `sltiu 1`, the swapped `slt`s, the branches); A64 26 (`cmp` + `cset`, `sdiv` +
`msub`, `rbit` + `clz`). **Spec change:** D999's `DBNZ` and `LW`/`BEQ` claims need entries of several
operations or memory, which a catalogue of one key each does not hold; they wait for R7's selection.
And unit inputs (D999's `ADC` example) are not level 0: a value that reads a flag needs its setter.

## Opt levels and the compile-time contract

**Decided (Claude, 2026-12-11, D270):**

| level | pipeline | run-time aim | compile-time contract, against EMIT's own `-O0` |
|---|---|---|---|
| `-O0` | today's: legalise, flatten, select through the direct view, allocate, frame, encode | as today | unchanged; a landing that slows it by more than 5% is refused |
| `-O1` | skeleton passes, always-profitable inlining, legalise, one back session | most of the gain: causes 1 to 3 | at most **2×** |
| `-O2` | the module phase with mid sessions and trial inlining, then `-O1`'s function pipeline with larger budgets and the loop-copying passes | everything on this page | at most **5×** |

On the baseline's 1.7–3.5 ms that is under 7 ms at `-O1` and under 18 ms at `-O2`, against
clang's 19–30 ms on the same kernels. EMIT at `-O2` should compile in less time than clang takes
at `-O0`.

**Budgets are counted, never timed**, so output is deterministic (a `design.md` commitment). A
session has a cap on nodes relative to the function's operations, on alternatives per value, on
the depth of rewriting from one created node, and on memory partitions; the module phase has a
cap on trials and on growth. Starting values: 4 alternatives and depth 3 at `-O1`, 8 and 5 at
`-O2`; nodes at most 4× and 16× the function's operations; 8 layers of promotion, and 2 and 4 rounds of
it after sessions (D2649, D2650). They live in one table and are tuned
by measurement. Reaching a cap stops rewriting and nothing else: the build continues and the
result is correct. Each compile can report which caps it reached, and a cap reached on the
benchmark corpus is investigated.

A preference for size over speed is not a level. It changes the weights extraction gives to a
form's cost and its size, and the growth budget; the graph and the rules are the same.

**Decided (Claude, 2026-12-11, D271):** the interface.

- `CodegenOptions` (D195) gains `opt: OptLevel` (`O0`, `O1`, `O2`; the default is `O0`, as
  clang's is), `prefer: Speed | Size`, and `profile: Option[…]`. It already travels through the `Backend` seam (D186), whose three methods
  do not change.
- The optimiser is one workspace member, `opt/` (module `org.emitcode.opt`), independent of any
  target. It takes a module and a view of the target description: the rule table, the cost
  table and the legal table. A client with no target (an IR-to-IR tool, a test) passes a generic
  view with unit costs.
- A target gives the optimiser **data only**: forms with semantics and costs. The closed list of
  hooks (`backends.md`, D158) does not grow.
- The driver's `-O0`, `-O1`, `-O2` and `-Os` map onto those fields. `--emit=ir` at a level prints
  the IR after the last IR-producing stage, which is also the seam the differential tests use.
- **Decided (Claude, 2026-12-11, D286):** what exists so far is `opt` alone, with cmit's `-O0`,
  `-O1` and `-O2` (the last given counts) and `--emit-ir` at a level. `-O2` runs `-O1`'s passes,
  `spread` besides (D2592), and inlines for speed (D2590); `prefer`, `profile` and `-Os` are added with the first thing that reads
  them, and `-Os` is refused until then. Each optimiser pass ends a pipeline stage of its own
  (`StPromoted`), checked like every other stage. cmit's run tests compile and run every program
  at `-O1` as well, in the interpreter and natively.

## IR changes this design proposes

1. **`assume %c` as an operation** (**Decided (Claude, 2026-12-11, D273)**). `ir.md` names it in
   the undefined-behaviour list (item 7) and gives it no row. It takes an `i1`, has no result, is
   undefined behaviour when `%c` is false or poison, and sits in the skeleton so that it scopes
   its fact by dominance; elaboration drops it. A front end uses it for what its language
   promises and the IR cannot otherwise say.
2. **The exact `noalias` promise** (D265), replacing the one-line statement. **Done (Claude, 2026-12-23,
   D2330).**
3. **`weights` on `br.if`, `switch` and `if`** (D269). **Done (Claude, 2026-12-25, D2622).** A function's entry count comes with
   PGO.
4. **A rematerialisation recipe on MIR values** (D276), in `mir.md`.
5. **Foreseen, undecided:** an independence promise on `loop`, with (f).

Graph regions are *not* added (D252).

## Risks, and what slots in without redesign

**Decided (Claude, 2026-12-11, D275):** each risk has a fallback that reuses the same skeleton,
analyses and rule table, so none of them is a redesign.

| risk | sign | fallback |
|---|---|---|
| The acyclic graph is too weak for loops: it cannot rewrite across a back edge | strength reduction and induction-variable choice done as alternatives lose to clang on loop kernels | The loop phase is already a per-loop search outside the graph. In the worst case it becomes a conventional LSR pass and a conventional LICM over the skeleton, using the same recurrence facts and costs. |
| Partial redundancies stay (the graph does GVN and hoisting, not PRE) | a load or expression recomputed on one path of a diamond in hot code | A GVN-PRE skeleton pass over values and memory versions. |
| Greedy extraction is far from optimal | the yardstick gap in `bench.md` exceeds a few percent | Tree covering by dynamic programming with cuts at shared values (D28's design) for selection, keeping the graph for the mid-end. |
| Compile time: sessions cost more than the contract allows | a landing misses 2× or 5× | Lower the caps. With one alternative per value the engine is a single-pass GVN with destructive peepholes — still correct, still proved rules, with phase ordering back for that function. |
| Trial inlining is too slow on large modules | module-phase time dominates | Decide from summaries instead: the callee's known optimised size and its recorded sensitivity to each argument, using the same cost numbers. |
| Derived rules are too few: forms whose semantics is not a pure expression, or patterns the simplifier cannot normalise | the dead-forms report, or the 90% share is missed on a second target | Hand-written rules sit in the same table and are proved the same way; derivation is additive. |
| The description's migration lags | A64 forms without `sem` | (d) proceeds form by form; a form without semantics keeps its D120 rule. |
| Hoisting and sharing raise register pressure and cause spills | spill counts rise at `-O1` against `-O0` on some kernel | Rematerialisation recipes (D276), then a higher pressure charge in extraction. |
| Refinement direction: a union seen from the wrong side | a class-consistency failure | The check that finds it is the mitigation; the engine has one constructor for unions, and its direction is tested by mutation. |
| sysl itself: the engine stresses hashing, arenas and compile-time folding of large tables | a compiler gap or bug | Stop and report it (`~/dev/CLAUDE.md` Rule 9); no workaround. |
