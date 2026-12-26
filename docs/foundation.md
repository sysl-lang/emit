# EMIT — a foundation audit

*2026-12-16. Written as a hostile review, against the tree at `e1c570e`.*

The user's priority for EMIT is a principled foundation over run-time speed: a design that fixes
LLVM's design problems, takes in what research has learned since, and so gives fewer miscompiles at
high optimisation and back ends that perform well without their authors writing optimisations. The
user would also like to say, truthfully, that EMIT has the best design of any compiler back end.
This page is the evidence for that claim and against it.

It has three parts and a ranked list of follow-up work:

1. **LLVM's known design problems**, each with EMIT's answer and a verdict.
2. **Newer results in computer science**, each with EMIT's position.
3. **Corners cut**: places where the code takes a shortcut the design does not sanction.

A verdict is one of:

- **solved, with evidence**: built, and a named test shows it;
- **decided, not built**: the design is in `decisions.md`, the code is not there yet;
- **weak**: built or decided, but with a hole, which the verdict names;
- **undecided**: nothing in the design answers it;
- **same as LLVM**: with a word on whether that is right.

"Built" means a file under the workspace and a test that would fail without it. A decision with no
code is not counted as an answer.

## The short answer

EMIT is ahead of LLVM, GCC and Cranelift **by design** in one area, and that area is the one that
decides miscompiles: **what the IR means, and how a rewrite is checked against that meaning.** It
has one deferred-error value, poison, and no `undef`. Poison is tracked per byte in memory. Every
integer operation states its overflow mode in its name. The provenance model is stated, and it is
executed. The undefined-behaviour list is closed. An interpreter runs the semantics. Every mid-end
rewrite rule is proved as a refinement, both exhaustively and by z3, and fires only at the widths
it was proved for. A directed e-graph keeps rewrites sound under poison. Seven checkers run in every
compile by default. No production back end has all of these, and most have none.

EMIT is **not** ahead, and on some points is behind, in the area that decides how cheap a good back
end is to write: **the target side.** Instruction selection is about 50 hand-written rule functions
over 90 keys. None of them is proved. They see one tree at a time, and they repeat optimisations the
mid-end already makes. The A64 member is about 7,600 lines of hand-written code against 3,700 shared.
Selection by extraction, rules derived from instruction semantics, and costs read from the
description are all decided and all unbuilt. Until a second target exists, "a back end is cheap and
good on arrival" is a design claim with no measurement behind it. Cranelift's ISLE, with VeriISLE
and Crocus proving its lowering rules, is ahead of EMIT here today.

Three smaller gaps are real:

- **Debug information:** no DWARF, and no fused locations, though the user decided them.
- **Concurrency semantics:** the interpreter runs threads and detects data races, UB item 4 (item 9,
  done), but only over interleavings: the outcomes orderings below `seq_cst` add are not explored.
- **The spec overstates the code:** `nonnull`, `deref`, `readonly`, `nocapture` and
  `!class` are in `ir.md`, but none of them exists in the IR.

So the claim "EMIT has the best design of any compiler back end" is **not yet true as a whole**. It
is defensible, today, for the IR's semantics and the mid-end's correctness discipline. It becomes
defensible for the whole only when three things land: the selection rules proved (follow-up 1),
selection done by extraction from described semantics (follow-ups 7 and 11), and a second target
written with no hand-written optimisation.

---

## 1. LLVM's known design problems

| # | LLVM's problem | EMIT's answer | decisions | where built (file · test) | verdict |
|---|---|---|---|---|---|
| 1.1 | `undef` vs `poison`, and `freeze`: a decade of semantic churn, rules right under one and wrong under the other | poison only, no `undef`; `freeze` merges but never duplicates; poison per byte in memory; uninitialised memory is poison; `copy` kept whole so padding stays defined | D13, D14, D483 | `interp/machine.sysl`, `interp/memory.sysl` · `tests_freeze.sysl` `every_use_of_one_freeze_sees_the_same_choice`, `each_execution_of_a_freeze_chooses_anew`; `opt/tests_pinned.sysl` `pinned_a_freeze_dominated_by_its_twin_takes_its_value` | **solved, with evidence**. The weak point (a pass depending on `freeze` choosing zero) is closed for `i1`–`i8`, whose every choice is enumerated and compared by set inclusion (D1430–D1437); wider freezes are sampled with `--freeze=random` in every fuzzer run |
| 1.2 | pointer provenance unspecified; `inttoptr(ptrtoint p)` round trips and pointer comparisons miscompile | PNVI-ae: `ptr.addr` drops provenance without exposing it; `ptr.expose` and `ptr.from_exposed` are effects; `ptr.with_addr` exists; comparisons look at addresses only; an integer load of a pointer's bytes exposes (D94), which answers LLVM's open "byte type" problem | D91, D94 | `interp/memory.sysl` · `interp/tests_ptr.sysl` (27 tests: `ptr_addr_does_not_expose`, `from_exposed_chooses_among_exposed_allocations_by_address`, `a_dead_allocation_is_no_longer_exposed`); `opt/graph.sysl:1052` keeps an exposing load; cmit lowers `(T*)i` to `ptr.from_exposed` | **solved, with evidence**. Ahead of LLVM and GCC, which have no executable model, and of Cranelift, which has no provenance semantics at all |
| 1.3 | type-based alias analysis: metadata that passes drop, and that miscompiles through unions | `!class` on accesses, stated by the front end, never invented by EMIT, a field the verifier checks | D47, D265, D465 | not built: `OpLoad` and `OpStore` carry no class; cmit emits none | **weak**: the spec (`ir.md:532`) gives `!class` no undefined-behaviour item, so under the closed UB list a class promises nothing and could never be used soundly. A spec bug; see D970 and §3 |
| 1.4 | the memory model and atomics | C11/RC11 orderings; `seq_cst` as repaired by C++20; odd widths refused (D480); wide atomics through the shared `__atomic_*` ABI; every atomic pinned by `sync` alone (D487) | D17, D480–D488 | `legal/atomic.sysl`, `a64/atomic.sysl` · `ir/tests_atomic.sysl`, `legal/tests_atomic.sysl`, `a64/tests_atomic.sysl` | **partly solved**: the semantics are stated, lowered and executed. The interpreter runs threads under seeded or enumerated schedules and reports every race (UB item 4) between accesses a run makes (D2250–D2259, `interp/tests_races.sysl`, `interp/tests_threads.sysl`). `relaxed` outcomes are not explored, and the A64 mapping is not checked against `herd7` (D50) |
| 1.5 | the semantics of `noalias` and `restrict`: Rust's `noalias` turned off and on for years | a promise of a function's body about each byte's last write: across it a write is undefined and a read is poison, reads leave no trace, and inlining drops it (`ir.md` § The noalias promise) | D265, D465, D2330–D2339 | built: the attribute, a tag per activation and a last write per byte in `interp/…/alias.sysl`, rule 5 in `opt/…/memory.sysl` with its audit, and `restrict` parameters in cmit | **decided and built** for parameters. `restrict` on a block's, a file's or a member's pointer says nothing yet (D2339) |
| 1.6 | `alloca` lifetimes: `lifetime.start`/`end` underspecified, and stack colouring miscompiles | `alloca` lives until a `stack.restore` of a mark, exactly (D68, D240, D241); fixed slots live for the whole activation | D68, D240–D242, D323 | `interp/machine.sysl` · `interp/tests_stack.sysl`; `a64/tests_dynamic.sysl` | **solved, with evidence** for `alloca`. **Undecided** for slots: a block-scoped C local has no lifetime shorter than its function, so slot colouring can never be done (`mir.md:384`). Sound, but it shuts a door. Open item O3 |
| 1.7 | an implicit or global context (`LLVMContext`, `cl::opt`) | no global state; a module is a value; the target is chosen through one `Backend` seam in an explicit list | D129, D186 | the only module-level `var` in the core members is `a64/describe.sysl:296`, a per-thread cache (D900) | **solved, with evidence**. "Functions compile in parallel" is still only a promise: the pipeline is sequential |
| 1.8 | typed pointers, then the long migration to opaque ones | one `ptr` type with an address space; aggregates live only in memory, as layouts | D9, D102 | `ir/types.sysl`, `ir/layout.sysl` · `ir/tests_layout.sysl` | **solved, with evidence** |
| 1.9 | implicit UB in integer operations (`nsw`/`nuw` flags that passes forget to drop) | every operation names its mode (`wrap`, `poison.s`, `trap.u`, `flag`, …); a missing mode is a verifier error; the mode is part of the hash key | D87, ir.md § Integer arithmetic | `ir/ops.sysl` · `ir/tests_ops.sysl` `ops_every_overflow_mode_has_its_name`; `opt/tests_rules.sysl` `rules_a_swapped_mode_or_signedness_is_refused` | **solved, with evidence**. Ahead of every other back end |
| 1.10 | pass order and repeated simplifiers (InstCombine run about eight times at `-O2`) | an acyclic e-graph with directed unions, so pure rewrites have no order; four skeleton passes (`promote`, `rotate`, `carry`, `egraph`) in a fixed order; at most four dead-arm rounds | D250, D251, D257, D750, D751, D2445 | `opt/manager.sysl` `passes_of` (the whole pipeline is four passes) · `opt/tests_checks.sysl` `checks_the_order_of_the_rules_does_not_change_the_cost` | **solved, with evidence**, for pure code. The claim's limit is stated honestly in `optimizer.md:307`. A phase boundary remains that the design says it removes; see 1.12 |
| 1.11 | InstCombine's unproved rules | 179 rules as data; each proved as a refinement, exhaustively at `i1`–`i8` and by z3 at 1, 8, 16, 32 and 64 bits, 107 of them at every width by normal forms; a rule fires only at proved widths | D260, D261, D343, D347, D693, D701, D2270 | `opt/rules.sysl`, `opt/smt.sysl` · `opt/tests_rules.sysl` `every_rule_of_the_table_is_proved`, `rules_a_dropped_condition_is_refused`; `driver/tests_solver.sysl` `solver_every_recorded_proof_is_proved` (171 rules at 64 bits, 8 at 32) | **solved, with evidence**, for the rule table. The fact transfer functions are now held to the same standard: proved by z3 on the code that runs and used only at proved widths (D1100–D1105, `driver/tests_fact_solver.sysl`; a product's facts stop at 8–16 bits, where z3 gives no answer above). **Weak** for everything else that rewrites: the loop phase's unions, the known-number unions, the scoped-fact rewrites at uses and the settled branches are not proved, but each now records a judgment that the checked compile audits against its premise and class consistency samples where the premise holds (D1150–D1156, `opt/judge.sysl` · `opt/tests_judge.sysl`); a rewrite of those kinds with no judgment is refused. See §3 C5 and C6 (C4 is closed). Selection's rules are now held to the same standard on two tiers, not yet by z3 (D1030–D1038, `a64/tests_rule_check.sysl` `rule_check_every_rule_refines`) |
| 1.12 | SelectionDAG, FastISel and GlobalISel, and the DAG combiner as a second optimiser | one selector at every level; one rule table for legalisation and selection; the e-graph runs again after legalisation as a "back session" | D120, D253, D258 | one selector: `a64/select.sysl`, `a64/rules.sysl` · `a64/tests_arith.sysl`, `tests_pipeline.sysl` | **weak**. There is one selector, and a back session now simplifies what legalisation expands (D1250), but the selection rules are not in its graph. The selector folds inside one tree. Its strength reduction and known-divisor shortcuts are gone (D1039), and every fold it makes is now checked against the forms' semantics (D1030) |
| 1.13 | TableGen, and target hooks: how much optimisation a target must hand-write | a target description in sysl (D150–D163); a closed list of nine hooks (D158); everything derivable is derived | D150–D163, D850–D904 | `backend/desc.sysl`, `backend/verify.sysl`, `a64/describe.sysl` · `backend/tests_desc.sysl`, `a64/tests_describe.sysl` (967 forms; mnemonics, operand rules and the printer derived) | **weak**. The `Target` trait (`backend/target.sysl`) is now derived from the description (D1220): of its 35 members only `L`, `description()` and the `frame` hook are required, and the register file, the roles and the frame's facts are data `verify_target` checks (D1221–D1227; `backend/tests_roles.sysl`, `a64/tests_target_derived.sysl`). It had 33, 28 of them required. The calling convention is data (step 7, D1270–D1284): A64's is 20 rules in `a64/abi.sysl` read by one shared classifier (`backend/cc_classify.sysl`) that `verify_target` checks for totality (`backend/tests_cc.sysl`, `tests_cc_verify.sysl`), and Bitty8's and the 48K's conventions are data too. Encodings (step 6) are not done. Hand-written today: selection (≈1,560 lines), the MIR interpreter step (`run.sysl`, 931), the encoder (931), A64's frame hook (175 lines, down from 278: since R7 the prologue and epilogue of
every target are written by the shared frame pass from roles, D1350–D1363, and the hook keeps only the
address rewrite through `x16`, D1358; `backend/tests_frame_pass.sysl`, `b8/tests_frame.sysl`,
`k48/tests_frame.sysl`), and the selector's folding heuristics. Today a target is hand-written: about 7,600 lines for A64 against 3,700 shared |
| 1.14 | cost models that guess at each other (`InlineCost`, the vectoriser, LSR asking TTI) | one cost model; the inliner reads the extraction cost of the callee's *optimised* body; LSR is an extraction choice | D259, D266, D872, D873 | `opt/inline.sysl` · `opt/tests_inline.sysl` `inline_the_call_cost_is_the_targets` | **weak**. The inliner has no estimator, which is a real improvement. But the "target's cost" is `Costs` (`opt/recur.sysl:47`): two booleans and three integers, set by A64 in `a64/pipeline.sysl:20` to mirror what `select.sysl` happens to fold. That is TTI in miniature. Extraction is unit cost (D344), not the DAG-greedy, frequency-weighted extraction of D259. **Closed in the back session (2026-12-23, D2366–D2370):** prices are the description's, weighted by frequency, and a shared value is counted once. The mid session still counts one a node (D2371) |
| 1.15 | metadata dropped by passes; debug info through optimisation | every operation has a location or `nowhere` (D21); inlined scopes (D877); fused locations for merges (user, D22); variable locations as a side table (D23) | D21–D23, D45, D877 | locations and inlined scopes: `ir/verify.sysl` · `ir/tests_inlining.sysl`, `opt/tests_inline.sysl` | **weak**. Fused locations are not built: when hash-consing merges two operations, the first one's location wins (`opt/graph.sysl:545`). The verifier checks that a location is *present*, not that it *survived*, so `design.md:25` overstates. There is no DWARF and no variable binding. LLVM is far ahead in practice; EMIT's design is better on paper |
| 1.16 | verifier coverage | IR verifier, legality checker, MIR verifier, allocation checker, final register checker, frame checker, union audit and memory audit, all on by default (D195), each wired and shown to fire by a planted fault (D196); `verify_target` on the description (D853) | D194–D196, D272, D349, D466, D853 | `ir/verify.sysl`, `legal/check.sysl`, `a64/level.sysl`, `backend/check.sysl`, `a64/final.sysl`, `opt/graph.sysl:1641` · `ir/tests_verify.sysl`, `a64/tests_pipeline.sysl` `pipe_the_legality_checker_refuses_the_legalised_ir`, `a64/tests_alloc_check.sysl`, `opt/tests_checks.sysl` | **solved, with evidence**. Ahead of LLVM, whose verifier is off in release builds and has no allocation checker. On a par with Cranelift's regalloc2 checker, and broader |
| 1.17 | miscompile detection: Alive2-style refinement checking, translation validation | rules proved (1.11); class consistency (sampled translation validation of every union); memory judgments sampled; the allocation checker validates allocation; differential runs of every cmit test at `-O0` and `-O1`, in the interpreter and natively (D191, D286) | D261, D272, D349, D405, D466, D1380–D1387 | `opt/graph.sysl:1730` `consistent` · `opt/tests_checks.sysl` `checks_the_consistency_check_refuses_a_wrong_rule`, `..._a_union_seen_from_the_wrong_side` · `opt/validate.sysl` `validated_write` · `opt/tests_validate_passes.sysl` | **weak**. The parts that exist are good. The destructive passes (`promote` with `split`, `rotate`, `carry`, `inline`, `constant-globals`, and the e-graph sessions end to end) are validated on sampled arguments in every checked compile, `prune` by text (item 14, D1380–D1387). The IR fuzzer and reducer (`fuzz/`, D1010–D1029) generate UB-free programs over every operation family and run each at `-O0` and `-O1` through the interpreter, the MIR interpreter and natively, with `--freeze=random`; since D1430–D1439 the interpreter enumerates every `freeze` of `i1`–`i8`, `cmpxchg` against poison and every NaN result, and both the fuzzer and validation compare by set inclusion; a set holding a sampled choice (a wider freeze) or exceeding the budget is undecided, never agreed (701 and 130 of 20,000 seeds). The selection check (D153) is on (D1030–D1040). Class consistency skips every float operation; it samples exit unions through their judgments on the arrivals each sample's trip count reaches (D1156) |

### What the table says

EMIT has **solved** the problems that come from the IR's meaning: 1.1, 1.2, 1.8, 1.9 and 1.16, with
1.6 for `alloca`. These are the problems that produce LLVM's long-lived miscompiles. EMIT is ahead
of every production back end on them.

EMIT is **weak** where the design reaches the target (1.12, 1.13, 1.14) and in the checking of
anything that is not a rule (1.11's remainder, 1.17). It is **weak or unbuilt** on the promises a
front end makes (1.3, 1.5) and on concurrency (1.4). None of these weaknesses is a design error. Each
is decided work not yet done, or a check not yet extended to code that was built after the check.
Two of them are spec bugs, where the spec describes things that do not exist (1.3, 1.5).

---

## 2. Newer results in computer science

| result | EMIT's position | where |
|---|---|---|
| **MLIR regions** | **adopted**: structured `if`/`loop`/`block` in the IR, nested regions, one skeleton shared by IR and MIR (`Func[L]`) | user decision; D4, D19; `ir/func.sysl`, `ir/level.sysl` |
| **MLIR dialects** | **rejected**: the operation set is closed. The reason is sound and is the core of the design: an open dialect breaks the interpreter, the poison and provenance model, and the prover | `design.md:140` |
| **e-graphs: egg** (full saturation) | **rejected** for the default path: unbounded, slow, and an NP-hard extraction. Still sound | D250, `optimizer.md:60` |
| **Cranelift's acyclic ægraph** | **adopted and extended**: directed unions make it sound under poison, which Cranelift's is not asked to be; scoped facts; memory versions; a loop phase | D250–D256; `opt/graph.sysl` |
| **Ruler, Isaria** (rule synthesis) | **planned**, as derivation level 3: offline, candidates found at `i4` by the interpreter, then proved | D262 |
| **Alive2 and refinement proofs** | **adopted** for the mid-end rule table, in three tiers. The refinement relation is Alive2's. Alive2 proves at listed widths; the generic tier proves 107 of the 179 rules at every width, so they fire at `i13` and `i128` | D261, D343, D347, D2270; `opt/rules.sysl`, `opt/generic.sysl`, `driver/tests_solver.sysl` |
| **VeriISLE, Crocus** (verified selection) | **planned, not started**. The selection check (D153) is step 5 of the A64 migration. Cranelift is ahead here today | D153, `backends.md:458` |
| **Souper, Minotaur** | **planned**, as level 3 synthesis against the corpus | D262 |
| **Hydride** (rules from vendor ISA semantics) | **planned in spirit**: semantics in the description, written in the IR's own vocabulary (D152), and rules derived from it (levels 0–2). Not started: no form has a `sem` yet | D152, D262 |
| **PNVI-ae-udi** | **adopted and executed** (1.2). The `udi` case never arises in the interpreter, which leaves gaps between allocations; that is a sound simplification | D91, D94 |
| **CHERI** (capabilities) | **not addressed**. The provenance model is the right base: `ptr.with_addr` and `ptr.addr` are CHERI-shaped. But nothing says what a capability target's `ptr` is, or whether `ptr.from_exposed` can exist there. Open item O5, triggered by a CHERI target | — |
| **SSA-based register allocation** (chordal graphs; spilling with SSA kept) | **adopted and built**: MIN spilling, a dominance-order walk, parallel copies, checked after allocation | D31, D130–D140; `backend/spill.sysl`, `backend/assign.sysl`, `backend/check.sysl` |
| **Sea of nodes** | **rejected**; V8's retreat to Turboshaft is the evidence. Sound | `optimizer.md:63` |
| **RVSDG** | **rejected as the IR's form**; its two ideas, explicit state and structure, are kept as derived views (memory SSA, regions). Sound | D7; `opt/memory.sysl` |
| **SCCP inside the e-graph** | **decided as a skeleton pass**, not built (D257). An acyclic graph cannot be optimistic across a back edge. Nothing built today does optimistic propagation; the loop phase recovers induction variables only. The open question, whether the fact lattice could iterate optimistically over a loop (as Click and Cooper's combined analyses do), is not asked anywhere. Open item O4 | D257 |
| **Translation validation** | **partly adopted**: sampled checking of each union, of memory judgments, of allocation, and of every function each conventional pass rewrites (D1380), by set inclusion over enumerated choices (D1437) | D272, D349, D466 |
| **Vellvm, CompCert-style semantics** | **not adopted**: there is no mechanised semantics. The interpreter is the executable one, and z3's queries are a second statement of the semantics, held to it at small widths (`opt/smt.sysl:11`). That is the right trade for now, since a mechanised IR semantics costs years. Revisit if the rule table and the facts are ever proved generically | — |
| **Learned cost models** (MLGO) | **rejected for decisions**, deliberately: budgets are counted, never timed, and output is deterministic (D270). A learned policy may later supply *numbers* through the one cost interface, never a decision procedure. Sound | D270, `design.md:92` |
| **The interpreter as the semantics oracle** | **adopted, with gaps**. It defines folding (`eval_int`, D340), the exhaustive proofs, the samples, and the differential runs. It does not run `f16`, `bf16` or `f128` (D304), or `observe` rounding in every mode (D303). It runs threads one at a time and finds their data races, and does not show weak-memory outcomes (D2250–D2259). It enumerates the narrow choices (`freeze` of `i1`–`i8`, `cmpxchg` against poison, NaN results; D1430–D1439) and samples wider freezes with its random base. So it is the oracle for scalar code, exact on narrow nondeterminism and on race-free `seq_cst` threads, and a sampler for the rest | `interp/`; `interpreter.md` |
| **Stacked and Tree Borrows** (aliasing as a provenance extension) | **weighed, not chosen**. The per-pointer tags are taken from it; its record of reads is not, because it makes a read undefined that the program never needed, so a load moved out of a branch can break a promise (D2331) | D465, D2331 |
| **GenMC and herd7** (weak-memory model checking) | **decided** as a separate tool reusing the interpreter's step function. Not built | D50 |
| **Copy-and-patch** (Xu and Kjolstad) | **decided** as the future `-O0` and JIT path, instead of a second allocator. Not built. Today's `-O0` is already fast (0.11× clang's compile time) | D31, `bench.md` |
| **Lee et al., "Taming UB in LLVM"** (poison and freeze), and the "byte type" proposal | **adopted** (1.1), and the byte-type problem is **answered** by D94 and by keeping `copy` whole | D13, D94 |
| **Equality-saturation extraction by ILP** | **decided** as an offline yardstick for the greedy extractor. Not built. The greedy extractor is, in the back session (D2367); the mid session's is unit cost | D259, D344, D2367 |
| **Diospyros-style vectorisation by rewriting** | **weighed, not chosen**: a pack is a list, and memory's order is not in the graph. What it was wanted for, no guessed cost, is had by counting the whole block | D268, D2713 |

### What this part says

EMIT has adopted the results that bear on **soundness**: refinement, poison and freeze, PNVI-ae,
the ægraph made sound for refinement, and SSA allocation with a checker. It has planned, but not
started, the results that bear on **target effort**: verified selection, rules derived from ISA
semantics, and synthesis. That matches part 1. The foundation is strong where meaning is decided
and thin where machines are described.

---

## 3. Corners cut

Severity: **high** means a miscompile could pass every check today, or the spec misstates what the
code does. **Medium** means a design rule is broken in a way a second target, or a later feature,
will pay for. **Low** means a local inconsistency.

| # | where | what | severity |
|---|---|---|---|
| C1 | `a64/rules.sysl:13–77` | About 50 selection rule functions over 90 keys, hand-written and unproved. D153's check (`backends.md:458`, step 5) is not turned on. This is the largest unproved surface on every compile path, at every level. **Closed (D1030–D1040):** the check runs in `verify_target`; every key is reached by a template or left to the machine model with a reason, and every case refines, exhaustively at `i1`–`i8` and on boundary values above (`a64/tests_rule_check.sysl`). The SMT tier is open (D1038) | **high**, closed |
| C2 | `ir.md:836`, `ir.md:879`, `ir.md:163`, `interpreter.md:164` | The parameter promises `noalias`, `nonnull`, `align`, `deref`, `readonly` and `nocapture` are specified, listed in UB item 7, and said to be checked by the interpreter. None exists: `ir/parse.sysl:746` reads `byval`, `sext` and `zext` only. A front end written from the spec is refused **Closed (2026-12-16, D970):** `ir.md` § Reserved promises and attributes lists the six as reserved with the parser's exact refusal (`` `,` expected, found `noalias` ``); item 7 and `interpreter.md` no longer name them | **high**, closed |
| C3 | `ir.md:532` | `!class` (alias classes) is specified, with no UB item. Under the closed UB list (D14) it therefore promises nothing, and rule 4 of D265 would be unsound if built as written. The spec is wrong, not just ahead of the code **Closed (2026-12-16, D970):** `!class` is reserved in `ir.md` § Memory and the same table; the parser refuses `!`; rule 4 of D265 waits for a UB item | **high**, closed |
| C4 | `opt/facts.sysl`, D695 | The fact transfer functions (known bits, ranges, soundness) are tested exhaustively at `i1`–`i4` and then used at every width up to 64. Rules are gated on proved widths (D343); facts are not. This is where LLVM's `computeKnownBits` bugs live. **Closed (2026-12-17, D1100–D1105):** the transfer functions are written once over words and z3 proves that code, part by part, at 1–8, 13, 16, 32 and 64 bits (soundness also at 65 and 128); facts are used only at recorded proved widths, as rules are. 175 of 190 parts are proved at every width; the product's, `div.u.poison`'s range, `rem.u.poison`'s and `popcnt`'s range stop where z3 gives no answer in a minute, and are not used above. No refutation; one bug found writing the code (an empty range's subtraction stopped the compiler). 18 planted wrong functions are refused (`driver/tests_fact_solver.sysl`) | **high**, closed |
| C5 | `opt/recur.sysl:32–35`, `opt/graph.sysl:1661`, `:1814` | The loop phase's unions (`RULE_REC`, `RULE_EXIT`) and `RULE_KNOWN` come from no rule of the table. The audit re-derives them with the same code, and the samples skip `RULE_EXIT`. LSR and IndVars are LLVM's most frequent miscompile sources; this is EMIT's version of them, and it is the least checked. **Closed (2026-12-17, D1150–D1156):** each records a judgment (`opt/judge.sysl`); the audit checks the recorded recurrence, share and exit against what elaboration writes, not by re-deriving (D1151); exit unions are sampled on reached arrivals. The checks found a real miscompile, an exit test moved onto a value that may be poison, fixed under D1152. A checked `-O1` campaign of seeds 0–19,999 (18,993 agree, 1,004 choice, 3 audit refusals, all of correct code: fixed under D1157, each seed a test in `opt/tests_judge.sysl`) found no refuted judgment | **high**, closed |
| C6 | `opt/facts.sysl`, `opt/arms.sysl`; D694, D697, D750 | Scoped-fact rewrites at uses (a `trap` made `poison`, a condition read as a constant) and settled branches are not unions, so they leave no record. Neither the audit nor class consistency sees them. Only end-to-end runs do. **Closed (2026-12-17, D1150, D1153–D1156):** each records its premise (the truth, fact or access entry that answered) and place; the audit checks the premise holds there, a rewrite with no judgment is refused, earlier rounds are kept and audited (D1154), and the samples test each where its premise holds | **high**, closed |
| C7 | `fuzz/` | **Closed (2026-12-16, D1010–D1029).** The IR fuzzer and reducer exist (D272 item 6), and every fuzzer run uses `--freeze=random` (D272 item 3). seeds 0–99,999 (100,000 programs, interpreters at both levels: 95,198 agree, 4,801 made a choice, 1 allocation refusal, fixed under D1025); seeds 100,000–149,999 with loop counter families (47,521 agree, 2,454 choice, 25 `-O1` panics in the family sharing of D950, reported, `regress_seed_2952_…` ignored until fixed); seeds 0–2,999 natively too (2,859 agree, 140 choice, 1 of the same panic). Each other disagreement found was reduced, fixed and kept as a named test (`fuzz/tests_regress.sysl`) | closed |
| C8 | `a64/pipeline.sysl:131–178` | The stage sequence, the checker for each stage and the optimiser call live in the A64 member. D129 says the pass manager is written once, generic over `T: Target`. A second target would copy this file **Closed (2026-12-17, D1170, D1171):** the sequence, its checkers, the optimiser call, allocation and framing are `backend/pipeline.sysl`, generic over `T: Stages`, a supertrait of `Target` that the target fills with its legal table, selector, level verifier, address costs and final-code rules. `a64/pipeline.sysl` holds A64's `impl Stages` and one-line instances. `backend/tests_pipeline.sysl` drives it over a toy target with its own level, table and selector (35 tests); the byte-for-byte output of every bench and cmit test program at `-O0`, `-O1` and `-O2` is unchanged | **medium**, closed |
| C9 | `backend/pipeline.sysl:182` against `:190`; D253 | `-O1` runs the e-graph **before** legalisation. D253 puts `-O1`'s session on legal IR, extracting MIR. So wide-integer expansions are never simplified. This disagrees with the spec, and it is the gap the back session exists to close | **medium**. **Closed (2026-12-17, D1250–D1254):** the pass `back` runs the session on legal IR at `-O1` and `-O2`, legal by extraction (D1251) |
| C10 | `opt/recur.sysl:47`, `a64/pipeline.sysl:17–20` | `Costs` is two booleans that mirror `select.sysl`'s folding by hand, plus three integers. It is the target's cost guessed at by the mid-end, which is the TTI pattern D259 rejects. **Closed for the booleans (D1298):** `indexed` and `scaled` are read from the description's loads by `address_costs_of`, and selection's own cost is the description's per-form `cost`, priced by extraction (D1293). **Closed for the forms' prices and a stated displacement range (2026-12-23, D2370):** the booleans are prices. The call figures and a range behind a predicate stay hand-stated | **low** |
| C11 | `a64/rules.sysl:119–125`, `:234`, `:241` | The selector strength-reduces multiplication by one and by a power of two, and skips division checks for known divisors. Both are mid-end rewrites that already exist as proved rules (`mul.wrap %x, C ⇒ shl`) and as D694. A target author writing optimisation is what the design says should not happen. **Closed (D1039):** both left the selector; `-O1` makes the same code (`a64/tests_arith.sysl` `arith_mul_by_a_power_of_two_is_a_shift_at_o1`, `div_by_a_constant_skips_what_cannot_fail_at_o1`) | **medium**, closed |
| C12 | `a64/select.sysl:282` (`hoist_tls`, D616) | Hoisting a thread-local address to the function entry is a CSE and hoist done in the target selector. The graph would do it if the address were a node | **low**. **Closed (2026-12-22, D2285–D2290):** the address is a reach node of the back session (`opt/reach.sysl`), placed as any node is; the selector emits a `tlv` where it meets the address and hoists nothing |
| C13 | `opt/graph.sysl:545` | A merged node keeps the first location; fused locations (a user decision) are not built; the verifier cannot tell a dropped location from a kept one **Closed (2026-12-17, D1470–D1480):** every merging site fuses, and the survival check refuses a lost place (item 8) | **medium**, closed |
| C14 | `legal/table.sysl:128–161` | `aarch64_table()` lives in the shared `legal/` member. D129: shared members name no target **Closed (2026-12-17, D1172):** `aarch64_table()` is `a64/table.sysl`; `legal/`'s tests run on a fixture table that belongs to no target; `driver/tests_layering.sysl` fails if the manifest or a source file of `ir`, `interp`, `opt`, `legal`, `backend` or `obj` names `a64`, `k48` or `b8` | **low**, closed |
| C15 | `a64/describe.sysl:270–271` | The description reads its register file from the `Target` impl. `backends.md` intends the reverse: the trait derived from the description. The facts are stated once, but in the wrong place **Closed (2026-12-17, D1220–D1222):** A64's description states its banks (sets, call-clobbered registers, names) and classes as data, and the trait reads them; every member answers as the hand-written one did (`a64/tests_target_derived.sysl`) | **low**, closed |
| C16 | `backend/target.sysl:20–91` | 28 trait members against D158's "roles as data, nine hooks". Copy, spill, reload and jump are code, not role data **Closed (2026-12-17, D1220, D1223–D1227):** copy, spill, reload, jump, the calls, the frame's sets, the jump table and the frame's facts are data in `TargetDesc`, each checked by `verify_target`; a target writes `description()` and `frame`, the other 32 methods derived. Every bench and cmit test object is byte-identical | **low**, closed |
| C17 | `optimizer.md:5` | "Nothing on this page is built yet." Most of it is built **Closed (2026-12-16, D970):** `optimizer.md` line 5 is now a status line; the section markers say what is built | **low**, closed |
| C18 | `design.md:21` | "Target descriptions … folded at compile time": struck by D900 **Closed (2026-12-16, D970):** `design.md` says built once per thread at run time (D900) | **low**, closed |
| C19 | `ir.md:150`, `interpreter.md:161` | "The interpreter detects every item", but item 4 (races) needs threads, which the interpreter does not have (D482, D646) **Closed (2026-12-16, D970):** `ir.md` and `interpreter.md` say the interpreter detects every item but 4 and the reserved promises of 7; races are ranked item 9. **Built (2026-12-22, D2250–D2259):** it runs threads and detects item 4, so the first claim is true but for those promises | **medium**, closed |
| C20 | `design.md:25` | "the verifier checks it survives": it checks presence only (C13) **Closed (2026-12-16, D970):** `design.md` says the verifier checks presence only; survival is ranked item 8, **built (2026-12-17, D1474, D1475)**, and `design.md` says so | **low**, closed |
| C21 | `driver/tests_opt.sysl:45` | A skipped test waiting on a `sysl.args` gap (an option whose value is joined to it). A sysl gap, already marked | **low** |
| C22 | `cmit/tests_lower_support.sysl:224`, `driver/tests_headers.sysl:339`, `:394`, `:451`, `cmit/tests_c99kr.sysl:171` | Tests skipped when the A64 back end refuses a construct. Correctly marked as `TODO: un-ignore`. Listed for completeness | **low** |
| C23 | ir.md § Functions | `noreturn`, `allocates`, `cold` and `denormals` are specified function attributes that the parser does not read (`ir/parse.sysl:715–726` reads `used`, `inline.*`, `effects`). D269's frequency estimate names `cold` **Closed (2026-12-16, D970):** `noreturn`, `allocates`, `cold` and `denormals` are reserved in `ir.md`, with the parser's refusals | **medium**, closed |

No core member (`ir`, `opt`, `legal`, `backend`, `a64`, `interp`) has an ignored test or a TODO
comment. That is unusual, and to the project's credit.

### Spec bugs found

These are cases where the spec, not the code, is wrong. They are reported here and left for a
follow-up, since this job edits no other page.

1. `ir.md` lists parameter promises and `!class` that the IR does not have, and gives `!class` no
   meaning (C2, C3). Decided by D970.
2. `ir.md:150` and `interpreter.md` claim race detection (C19).
3. `optimizer.md:5` and `design.md:21`, `:25` are stale (C17, C18, C20).
4. **Closed by follow-up 6 (D1250).** D253 (the back session at `-O1`) disagrees with the pipeline as built (C9). Either the spec says
   `-O1` is a mid session until the back session lands, or the back session is built. Follow-up 6.

---

## Decisions this audit made

- **D970.** A promise enters the IR only together with its UB item and its interpreter check. Until
  then the spec lists it as reserved, not as part of the IR.
- **D971.** Every rewrite that is not a rule of the table leaves a judgment that the checked compile
  re-checks and the samples evaluate.
- **D972.** Fact transfer functions get a solver tier, so that facts and rules are held to one
  standard of proof. Carried out by D1100–D1105.
- **D973.** The stage pipeline is shared code, generic over `T: Target`, and a target's legal table
  lives in its own member.

Each is logged in full in `decisions.md`.

## Open items

These are undecided and not cheap to decide. Each needs a design of its own.

- **O1. What `!class` promises.** A "last writer's class" rule does not justify moving a load above
  a store of another class. An effective-type rule changes with every store and has the same
  problem. This is why LLVM's TBAA semantics have never been written down.
- **O2. `noalias` semantics. Closed (Claude, 2026-12-23, D2330–D2339):** per-pointer tags and each byte's
  last write, with a read across the promise poison and no read recorded. The question was: is it Tree Borrows, or C `restrict`'s "based on" with per-byte write
  tags (D465's sketch)? What does the interpreter record, and what does it cost? The model must
  express Fortran's rule as well as C's (D974): a dummy argument that is modified may not be
  reached through any other name during the call, which is what nex's `inout` exclusivity gives.
- **O3. Slot lifetimes.** Slots shorter than their function would allow stack colouring. They meet
  the same `goto` problem as D240.
- **O4. Optimistic analysis across back edges.** Is it a skeleton SCCP, as D257 says, or an
  optimistic iteration of the fact lattice over loops?
- **O5. Capability targets (CHERI).** What a `ptr` is there, and whether `ptr.from_exposed` exists.

---

## Ranked follow-up items

Each item is one bounded deliverable, sized for one agent. They are ordered by how much each
strengthens the foundation, not by run-time speed.

1. **Done (D1030–D1040).** **Prove the A64 selection rules (D153, migration step 5).** Run every rule on its template IR,
   compare with the MIR semantics, first at the boundary tier, then exhaustively at `i1`–`i8`.
   Every refutation is a bug, fixed in the same item. This needs step 4 (the form semantics), which
   is running now. It closes C1, the largest unproved surface.
2. **Built (Claude, 2026-12-16, D1010–D1029): the IR fuzzer and reducer (D272 item 6).** Generate valid IR with no UB by construction:
   every operation, mode and width, nested regions, slots and globals. Run it at `-O0` and `-O1`
   through the interpreter, the MIR interpreter and natively, with `--freeze=random`, and reduce
   whatever disagrees. It closes C7, and it is the net under C4, C5 and C6 until those are proved.
3. **Done (Claude, 2026-12-17, D1150–D1156): record and check every non-rule rewrite (D971).** Loop unions, known-number unions, scoped-fact
   rewrites at uses, and settled branches each record a judgment. The audit re-checks it, and class
   consistency samples it, including `RULE_EXIT` on reached arrivals. It closes C5 and C6.
4. **Done (2026-12-17, D1100–D1105).** **Prove the fact transfer functions with z3 (D972).** For each transfer function, query "for all
   operands meeting their facts, the result meets its fact" at 8, 16, 32 and 64 bits, with a
   mutation pass. It closes C4. *Left from it: the product's transfer functions rewritten so z3 can
   prove them at 32 and 64 bits (D1102).*
5. **Make the spec true (D970, and the spec bugs above). Done (2026-12-16).** In `ir.md`, mark the parameter
   promises, `!class` and the unread function attributes as reserved. Correct the race-detection
   claim, `optimizer.md:5`, and `design.md:21` and `:25`. Docs only. It closes C2, C3, C17–C20
   and C23.
6. **Done (Claude, 2026-12-17, D1250–D1254).** **Build the back session on legal IR (D253).** Run the e-graph after legalisation with the same
   rule table, so wide-integer expansions are simplified; or, if that is measured to cost too much,
   supersede D253. It closes C9, and it is the prerequisite of item 11.
7. **Done (2026-12-17, D1170–D1172).** **Move the pipeline into `backend/` (D973).** Make the stage sequence and checker wiring generic
   over `T: Target`, and move `aarch64_table()` into `a64/`. Mechanical. It closes C8 and C14.
8. **Done (Claude, 2026-12-17, D1470–D1480).** **Fused locations, and a survival check (user decision, D22).** Hash-consing and elaboration fuse
   the locations of what they merge. A test asserts that every source location before a pass
   appears after it, alone or fused. It closes C13 and C20. **Built:** a fused location is an arena
   entry over a sorted, deduplicated, flat set of places (`#{12:7, "u.h":3:1 in 2}`), parsed,
   printed, verified, and carried into MIR with the scopes. Hash-consing, unions, redundant loads and
   pinned operations, machine nodes, inlining, rotation and selection's folds fuse; promotion, the
   module fold, legalisation and selection declare what they delete. The survival check runs on
   validation's switch after every optimiser rewrite and after legalisation, flattening, selection,
   allocation and the frame pass. Seeds 0–19,999 at `-O0` and `-O1`, native: 18,761 agree, 408
   proved, 701 and 130 undecided (sampled, budget), 0 refuted, 0 places lost — the same counts as
   before; the campaign takes 954 s. The A64 objects of the bench and `cmit/tests/c` at `-O0`–`-O2`
   are byte-identical; `cmit` over them takes 3.57 s against 3.60 s plain and 14.15 s against
   13.25 s with `--validate` (the survival check's share of a validated compile, about 7%).
9. **Done (Claude, 2026-12-22, D2250–D2259).** **Interpreter threads and race detection (UB item 4).** Seeded scheduling at `sync` operations,
   vector clocks, and per-byte last-access records. It closes C19. **Built:** `interp/…/race.sysl` (the
   clocks and the records) and the scheduler in `machine.sysl`; several functions run at once
   (`run_threads`), or threads made by `pthread_create`; every schedule enumerable. *Left from it:*
   mutexes, condition variables, `pthread_once` and thread-specific data as host functions, so C programs
   that use them run; weak-memory outcomes (D50); threads in the fuzzer.
10. **Done (Claude, 2026-12-17, D1430–D1439).** **Choice enumeration in the interpreter.** Enumerate every `freeze` of `i1`–`i8`, every
    `from_exposed` candidate, and every NaN choice, and compare by set inclusion, as
    `interpreter.md` § What a comparison checks specifies. **Built:** `interp/…/choice.sysl`
    enumerates by replaying scripts depth-first under a budget of 256 runs: every `freeze` of
    `i1`–`i8` (2^w alternatives), a `cmpxchg` comparing poison (2), and every NaN result, held pending
    until its bits are read and then chosen among the canonical NaN and its operands' payloads with
    either sign (the `ir.md` NaN rule narrowed to that, D1432). `from_exposed` is no choice (D1434).
    Wider freezes, floats and pointers stay sampled, and a set holding one is incomplete. `included`
    proves, refutes or leaves unknown "after ⊆ before" under the caller's refinement; the fuzzer oracle
    and `opt/validate.sysl` both use it, and validation keeps a sample whose choices are all
    enumerated. Seeds 0–19,999 at `-O1`: 18,761 agree (no choice), 408 proved by inclusion, 701
    undecided because a choice is sampled, 130 because the budget ran out, 0 inconclusive, 0 refuted
    (before: 18,996 agree, 1,004 set aside; agreement falls because NaN results now count as choices,
    D1439). The campaign costs 627 s against 375 s; `cmit --validate` over the bench 6.28 s against
    5.74 s at `-O1` and 5.90 s against 5.73 s at `-O2` (plain about 1.1 s).
11. **Selection by extraction, with derived level-0 rules (D258, D262).** Machine nodes in the back
    session's graph, forms with `sem` inverted into rules, and the hand rules kept as fallbacks.
    This needs items 1 and 6. It closes C10 and C11, and it is the first measurement of "a back end
    with no hand-written optimisation". **Built (2026-12-17, D1290–D1299):** `backend/…/derive.sysl`
    derives level-0 rules from any description (98 on A64, from 88 of 967 forms; a toy target in the
    tests gets its own with no A64 code), each checked by item 1's check in the gate; the back session
    adds machine nodes for them and extraction prices them by form cost and loop depth; the A64
    selector emits a picked form and falls back to the hand rules for everything else. Every bench and
    cmit test program is as small or smaller at `-O1` and `-O2` (`bits` 143 → 128 instructions,
    `swap` 188 → 181, `smallarr` 119 → 104; none grows), and the bench prints what clang `-O0`
    prints. Left for R5: multi-output inversion (flag setters, `csel`), level 1, `umulh`; for item 12:
    the displacement range, call costs and address forms chosen by extraction. **R5 (2026-12-17,
    D1320–D1333)** added multi-output level 0 and level 1's 26 A64 rules. Measured by
    `tools/derived-share` (each program compiled at `-O1` in one process, the selector's counts read
    back) over the 15 bench programs and the 8 cmit test programs: derived rules make 990 of the 3,843
    instructions selection makes, 25.8 % (from 958, 24.9 %), and every program's count is what it was —
    the level-1 sequences are the ones the hand rules wrote (`cmp` + `cset`, `sdiv` + `msub`), most
    comparisons are folded into their branch or `csel` by the hand rules, and those stay theirs.
12. **Costs from the description (D259, D160).** Replace `Costs`' booleans with the cost and size of
    the cheapest covering form. This follows item 11. **Built (2026-12-23, D2365–D2371):** `Costs` holds
    the price of each address form beyond a plain access, and the reach of an offset where its immediate
    states a range, both read from the description; machine nodes are priced in cost and size
    (`Price`), every way a rule binds is offered, and the back session's cover counts a shared value once
    and decides which addresses are folded. Two things stay hand-stated: the call figures, which are the
    convention's, and AArch64's offset reach, whose immediate names a predicate. **Measured at `-O1`:**
    no program of the bench, `cmit/tests/c` or the corpus selects more instructions or takes more code.
    The bench goes from 1,882 selected instructions to 1,801 and from 8,684 bytes to 8,504, and retires
    4.9 % fewer instructions (`interp` 18 %, `sort` 9 %, `vec3` 4 %); the corpus goes from 83,028 bytes
    to 82,448. Compiling retires 1.1 % more. Run time against `clang -O2` is 1.75 from 1.78, `interp`
    2.1 to 1.6. `queens`, `vec3` and `swap` stay about 3: what is left there is not the choice of
    instructions (item 22 says what it was). **Then (2026-12-23, D2430–D2434)** the two
    selections `queens` still missed: `0 - x` is `neg`, its operand shifted where a shift feeds it, and a
    product by 2ᵏ±1, 1−2ᵏ or −2ᵏ is offered as a shift and one operation at the description's prices.
    `crc32` retires 6.8 % fewer instructions, `collatz` 3.5 %, `queens` 2.2 %, `swap` 1.8 %, and no program grows.
13. **Done (Claude, 2026-12-23, D2330–D2339).** **Design `noalias` (O2), then build it with its interpreter
    check.** Decide the model, then add the attribute, the UB item, the interpreter tags and alias rule 5.
    **Built:** all four, and cmit says it for a `restrict` parameter. *Left from it:* a promise on a region's
    parameter, which would carry a callee's through inlining and express a block's `restrict` (D2339).
14. **Done (Claude, 2026-12-17, D1380–D1387).** **Validate the destructive passes.** In test builds, run each function before and after
    `promote`, `split`, `rotate` and `inline` on sampled arguments through the interpreter, as class
    consistency does for unions. **Built:** `opt/…/validate.sysl` runs every function `promote` (with
    `split`'s decisions), `rotate`, `inline` (on the caller), `constant-globals`, `egraph` and `back`
    rewrite on eight samples before and after, comparing trace, ending, results and argument and
    global memory as refinement, and refuses a disagreeing pass by name; `prune` is checked by text.
    It runs in every checked library compile (so the suites, the bench's compiles and the fuzzer)
    and in `cmit` only with `--validate`, about five times a plain compile's time on the bench. A
    campaign over seeds 0–19,999 found nothing to refuse (18,996 agree, 1,004 set aside for a
    choice; since item 10, a sample is kept when its choices are all enumerated and compared by set
    inclusion). *Left from it:* `legalise` and
    `flatten` are checked by their own checkers, not by running.
15. **Done (Claude, 2026-12-22, D2285–D2290).** **Move thread-local hoisting out of the selector**
    and into the graph, as a node the session places (C12). A thread-local's address is computed once,
    where it dominates its uses: in the one arm that needs it, after an early return, before a loop.
    The selector's `hoist` and the switch the pipeline passed it are gone; a target says what the
    address costs (`thread_local_cost`), and one that says nothing keeps it a constant.
16. **Done (Claude, 2026-12-17, D1220–D1227).** **Description-first register file and roles (migration step 8).** Derive the `Target` trait's
    register sets and role operations from the description (C15, C16).
17. **Check the atomic mapping with `herd7` litmus tests (D50).**
18. **Done (Claude, 2026-12-22, D2270–D2273).** **The generic proof tier**, for ring and lattice
    identities at every width, so rules fire at `i13` and `i128`. 107 of the 179 rules are proved so
    (`opt/generic.sysl`); division, `ext` and `trunc` chains and the rules that read facts keep their
    listed widths.
19. **Decide slot lifetimes (O3).**
20. **Bitty8, the second target (D8).** It comes after items 1, 11 and 16, as the test of the
    "good on arrival" claim (the 90% derived-rule share in `optimizer.md`).
21. **Done (Claude, 2026-12-23, D2445–D2453).** **Keep a location a loop reads and writes at one address in a
    register**, which `noalias` (item 13) made provable. The pass `carry` never writes what the loop did not store,
    nor reads what it might not have read, and counts registers from the description. Kernels that accumulate in memory
    retire 20 to 31 % fewer instructions; the bench programs do not change. *Left from it:* loops of plain blocks, and
    accesses that only ranges tell apart (D2453).
22. **Done (Claude, 2026-12-24, D2465–D2474).** **The shape of calls: `vec3`, `swap` and `queens`.** Measured
    in retired instructions at `-O1` against `clang -O2`, the three took 4.75, 2.98 and 3.35 times as many, and clang
    vectorises none of them. Where the extra instructions came from:

    | program | instructions a round, EMIT and clang | cause | share of the excess |
    |---|---|---|---:|
    | `vec3` | 175 and 37 | small static functions left as calls, and through them their structs in memory, the slot addresses spilled and reloaded, the calls and returns themselves | 99 % |
    | `swap` | 107 and 36 | the same | 73 % |
    | | | values swapped at a loop's end and in an `if`, moved through a third register where clang selects | about 15 % |
    | | | extensions of values already extended, constants made again each round | about 12 % |
    | `queens` | | the same `solve` calls made in every round of `main`'s outer loop: clang sees that `solve` only computes and makes them once | 95 % |
    | | | moves of arguments and of loop values | 5 % |

    The first cause was the inliner's: D873's price of a call does not see what else goes with it. **Built:** a call the
    price refuses is tried in its caller by the optimiser, and a function one call names is written where the call is.
    `vec3` retires 0.22 of the instructions it did and `swap` 0.52, in 0.31 and 0.28 of the cycles, which is `clang -O2`'s
    speed or better; the bench's code goes from 8,480 bytes to 6,900, no program grows, and compiling the 15 costs what it did
    (12 csmith programs cost 1.45 times as much, 1.16 times their `-O0`).
    Over the bench, `-O1` against `clang -O2` goes from 2.20 to 1.90 in instructions and from 1.76 to 1.52 in cycles.
    `bytes` and `strhash` retire 6 and 7 % more, in the same cycles: with a function's body in its caller, a pointer parameter is a
    global's address, which the loop makes again each round. *Left, each its own item:* **(a)** *done (D2541–D2543, D2546):* a call
    of a function that only computes leaves a loop that is certain to reach it (`queens`); **(b)** *done (D2544):* a global's
    address, and any constant that needs a register, is made once before the loop (`bytes`, `strhash`); **(c)** `csel` for a
    two-way choice, *done for up to two results (D2545)*; a loop's closing moves with one copy fewer (`swap`); **(d)** drop an
    extension of a value whose upper bits are known, at selection; **(e)** two 32-bit values in one register, which is SLP
    vectorisation in miniature.

### Where EMIT stands against each peer, by design

| | ahead | not ahead |
|---|---|---|
| **LLVM** | IR semantics (poison only, modes, provenance, closed UB list); proved rewrites; directed e-graph instead of a pass pipeline; checkers on in every compile; no global state; any-width integers; structured control flow; an inliner with no estimator | everything practical (vectorisation, debug info, breadth of idioms, profiles, LTO); alias-analysis power (no TBAA, no `noalias`); target maturity. Today's selector is no more principled than SelectionDAG's patterns |
| **GCC** | all of LLVM's column | GCC's `match.pd` and `combine` already do what EMIT's level 0 plans; GCC's descriptions carry semantics (RTL), which EMIT's do not yet |
| **Cranelift** | soundness under poison (directed unions); rules proved for the mid-end; memory versions and scoped facts in the graph; a loop phase; a provenance model; checkers beyond the allocator | verified lowering (VeriISLE, Crocus over ISLE); an ISLE lowering language already shared by several targets; production hardening and fuzzing (Cranelift fuzzes continuously; EMIT's IR fuzzer runs in campaigns, D1010) |

**Verdict.** EMIT's semantic core is, as far as this review can tell, the best-specified and
best-checked of any back end meant for production use. Its target layer is not yet better than
Cranelift's and is not yet cheaper than LLVM's. The claim "the best design of any compiler back end"
becomes defensible when follow-ups 1, 3, 4, 6, 11 and 20 land. Speed is not the gate for any of
them.
