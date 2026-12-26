# EMIT — writing a backend

This page is the guide for a person or an agent adding a target to EMIT, and the specification of the
**target description** that a backend mostly consists of. It builds on D129: one workspace member per
target, a `Target` trait with an associated `Level`, one dynamic `Backend` seam, structured target
identity, and one conformance suite. The pipeline the description feeds is in [`mir.md`](mir.md); the
first target is in [`aarch64.md`](aarch64.md). Decisions made here are D150–D163 in
[`decisions.md`](decisions.md).

## The shape in one paragraph

A backend is **one description, in sysl data**, plus **a small, closed set of hooks** for what can't be
data. For every machine instruction, the description states its operands and constraints, its encoding,
its assembly syntax and its **semantics**, in a vocabulary built from the IR's own operations. Shared
code that is written once reads the description to get the encoder, the decoder and disassembler, the
printer, the assembly parser, the MIR interpreter's step, and an instruction-level simulator of
encoded bytes. Because both sides of every selection rule and every peephole have semantics, `sysl test`
checks them against the IR's semantics. When the compiler is built and tested, the description itself
is also checked for coverage, overlap, round trips, register-file consistency and calling-convention
completeness. Anything wrong with a backend shows up in its own test run, not in a user's compile.

## Where LLVM falls short, and what EMIT does instead

| LLVM | the problem | EMIT |
|---|---|---|
| TableGen holds encodings, operand lists and asm strings. Patterns are partly in `.td` and partly in hand-written `ISelLowering`/`ISelDAGToDAG` C++. Semantics live only in the selector. | The facts are split across a DSL and C++, so they drift. The MC layer never knows what an instruction does. | One description in sysl, the same language as the compiler (D150). Semantics is a field of the instruction (D152). |
| Patterns are unverified. Alive2 checks the IR optimiser, not instruction selection. | Miscompiles in selection are found by fuzzing or by users. | Every rule and peephole is checked against IR semantics on boundary values in `sysl test`, exhaustively at small widths, and later by SMT (D153). |
| "Cannot select" is a run-time crash. | Coverage is discovered by users. | Every legal (op, type) key has a rule, checked at test time (D154). |
| Calling conventions: CC TableGen for registers, and the C ABI's aggregate rules re-implemented in clang, in rustc, and in each front end. | N copies of the ABI, and mismatches between them. | One CC description, one generic classifier, and front ends do no ABI (D157). |
| `TargetLowering`, `TargetInstrInfo` and `TargetRegisterInfo` have hundreds of virtual hooks. | No one knows which hooks a new target must override. Defaults hide bugs. | A closed list of roles (data) and about ten hooks, each with a stated default (D158). |
| Subtarget features are strings (`"+neon,-fp-armv8"`). | Typos are found at run time. | Features are a typed set with implications as data. Rules and instructions declare what they require (D159). |
| A separate disassembler and asm parser, each partly hand-written. | They round-trip only where someone wrote a test. | Both are derived from the same fields and templates, and the round trip is checked for every instruction (D155, D156). |

## The target description

A target member holds one value of the shared type `TargetDesc[T]`, built by ordinary sysl functions,
so derived tables such as the decode tree come from the same data with no second tool, as TableGen's
generator's do:

| part | what it states | section |
|---|---|---|
| `id` | arch, os, abi, typed features (D129) | — |
| `layout` | the data layout: sizes, alignments, endianness, pointer width. cmit reads it (D129). | — |
| `features` | the feature enum, implications, named CPUs | Features |
| `regs` | register units, registers, classes, sub-registers, write semantics | Register file |
| `instrs` | one `Desc` per instruction form | Instructions |
| `roles` | which instruction does copy, spill, reload, jump, call, return, stack adjust | Roles and hooks |
| `legal` | the `LegalTable` and its pattern rewrites (D99, D100), per feature set | — |
| `rules` | the selection rules (D120) and the optional peepholes | Checking selection |
| `ccs` | the calling conventions | Calling conventions |
| `fixups`, `formats` | fixup kinds, and their relocation in each object format | Assembler and objects |
| `sched` | optional: latency, throughput, size and cost | Scheduling |

**Decided (Claude, 2026-12-16, D900):** this page first said the description folds at sysl compile
time. It cannot: a table of forms is heap data, and sysl evaluates such a module `val` while compiling
and then again at startup, so folding would only add build time (A64's 967 descriptions as a module
`val` doubled the cold build of its tests, 19 s to 37 s). A member builds its forms' descriptions once
per thread, on first use, and a derived fact is an index into that table.

The `Target` trait from D129 hands this value to the shared passes, together with the closed hooks.
The trait has no other methods.

## Instructions

An instruction **form** is a variant of the target's op enum, for example `MMadd(sz: Sz)` or
`MAlu(k: AluKind, sz: Sz)`. An op's parameters are **finite enums only** (size, kind, condition,
extend). Immediates, shift amounts and labels are operands, not parameters, so the set of forms can be
enumerated and every check below can visit all of them (D151).

**Decided (Claude, 2026-12-16, D850, D856):** an operand the instance carries stays a named, typed
field of its variant, marked `@immediate` (an integer the instruction holds) or `@operand` (a symbol, a
frame slot, a physical register a pseudo names): `MMovz(sz: Sz, @immediate imm: u16, @immediate shift:
u8)`. Register operands are the instruction's values and labels its successors, so neither is a field.
`backend.forms[F]()` lists the forms by reflection — a variant with its parameters fixed, its operand
fields holding placeholders — and names any field that is neither finite nor marked. This keeps
Cranelift's named operand fields, which read better than LLVM's positional `MachineOperand`s, and adds
the enumerability neither has. The description is a total function:

```
describe(op: MOp) -> Desc = op match
    MMadd(sz) -> desc(
        syntax("madd {d}, {n}, {m}, {a}"),
        operands(def("d", gpr(sz)), use("n", gpr(sz)), use("m", gpr(sz)), use("a", gpr(sz))),
        encoding("s0011011000mmmmm0aaaaannnnnddddd", field('s', sf(sz))),
        sem(set("d", add(mul(r("n"), r("m")), r("a")))))
    ...
```

(This sketch shows the shape. The exact constructors are fixed when the code is built.) Because `match`
is exhaustive, an instruction with no description is a compile error.

### Operands and constraints

Each operand is a `def`, `use` or `usedef`. Its kind is one of the following:

- a register of a class;
- an immediate with a range, a scale and a signedness (`imm(0..4095)`, `simm(-256..255)`,
  `uimm(0..4095, scale 8)`);
- a logical-immediate predicate (A64's bitmask immediates): a named predicate with its encode and decode
  functions, one of the few places where a function rather than plain data is needed;
- a label or symbol that a fixup kind can resolve;
- a memory operand, which is a composite of the above with its addressing mode named.

**Decided (Claude, 2026-12-16, D852, D855):** a condition is not an operand kind. It is a finite
parameter, as D151 lists it, so `b.eq` and `b.ne` are two forms, each checked on its own; this list
named it as an operand by mistake. An immediate or a label is one shape, a range `lo..hi` and a
power-of-two `scale`: its field holds the value divided by the scale, in two's complement when `lo` is
negative, and a "shifted" field (`movz`'s `hw`, a 12-bit immediate shifted by 12) is a scaled one, so
there is no separate shift. Each immediate of a description names an `@immediate` field of the op, and
`verify_target` checks the two agree both ways (D851).

**Decided (Claude, 2026-12-16, D893–D896):** the kinds (`backend/desc.sysl`) are a register of a class;
a register of any class (a copy's), whose relation to the rest is the target's own; a register list
(every remaining value read, or every result); an immediate with a range, or one a named predicate
admits (`logical`, `fp8d`); a label; a physical register or a list of them; a symbol; a frame object;
and an attribute, a number the passes read and the text does not show (a call's bytes of stack
arguments). Each kind but a value and a label names an `@operand` field of the op, both ways, as an
immediate does. Beside `Tied` and `Fixed`, `Placed(value, reg)` says a value sits in the physical
register an operand names (a call's arguments). Effects on named machine state (`nzcv`) are listed with
the form: `sets`, `reads`, or `clobbers` (leaves it unspecified). A form may say its operand classes are
its target's own check (`own()`, as MLIR's `hasVerifier`), where a class depends on a relation no set
states.

**Decided (Claude, 2026-12-17, D1450–D1455):** an operand may take several locations. The description
states this as a **family**: `family(form, operand, members)`, where the form reads the operand from a
register and each member reads the same value from somewhere else. The description says nothing more,
and the rest is derived (`backend/family.sysl`):

- **Each member's location** is the one term of its semantics that, put in place of every read of the
  operand in the form's semantics, makes the two the same effect for effect. A read of an immediate is
  an immediate. A load from a frame object at an immediate offset is a frame object. Any other load is
  memory, and the registers only that term reads are the member's own address.
- **Its shape** is the form's: the same other register operands in the same order, with classes no
  smaller, the same constraints and the same effects. A memory member may add reads.
- **Its meaning** is run against the form's on boundary values, immediate samples and state patterns. A
  frame member gets its value from the spill role, so a spill that changes the value is caught.
  `verify_target` reports every refusal.
- **The fold table** is a row for each member that reads a frame object through a frame-access twin. The
  spiller treats such a read as needing no register. It evicts the value whose next read that needs a
  register is farthest, and it rewrites a read that finds its value spilled into the member, with no
  reload. There is no hand-written fold table, which is LLVM's `X86InstrFoldTables` turned into a
  derivation.

The constraints are data: `tied(def, use)` (two-address machines, and accumulators), `fixed(reg)` (a
`div` into one register, Bitty8's accumulator), `early_clobber`, and implicit defs and uses (the flags,
or a call's clobber set taken from the CC). The allocator reads only these. It never asks a hook about
an instruction.

### Encoding

An encoding is a **bit pattern string** written as the architecture manual draws it. Each character is
`0`, `1`, or the letter of a field. Fields are bound to operands or parameters through a transform:
`reg`, `imm`, `scaled(k)`, `pcrel(k)`, `split(hi, lo)` (ADR's immhi:immlo), `neg`, or a named
predicate's encoder. The rules are:

- Every bit is fixed or belongs to a field. A don't-care bit has to be declared as such.
- For a variable-length ISA, an encoding is a **sequence of units**, each with its own pattern: x86's
  prefixes, opcode, ModRM, SIB, displacement and immediate. The forms that differ by ModRM shape are
  separate forms, chosen by operand kind.
- Short and long variants (x86 `jmp rel8`/`rel32`, a Thumb branch) are encodings of one form (D1000).
  A branch that no encoding reaches has **relaxations**, which are target data (D1492). Branch
  relaxation (D129, shared) reads the encodings, the relaxations and the ranges, and nothing else.

The encoder is generic: OR the fixed bits with each field's transformed value. The **decoder** is a
decision tree built from every form's mask and value, the same algorithm as LLVM's
`FixedLenDecoderEmitter`, but folded from the same data rather than generated into C++. The
disassembler is the decoder followed by the printer.

**Decided (Claude, 2026-12-16, D1050–D1053):** an encoding (`backend/desc.sysl`) is a pattern of 1 to 8
whole bytes, its binds, and its guards. A form holds a list of encodings, and `d.encoded(pattern, binds,
guards)` adds one. A field holds a **part** of an operand: `bind_part(letter, name, lo, scale, invert,
bias)` puts the bits from `lo` up of `(v − bias) / scale` into the field, complemented when `invert` is
set, and a plain `bind` is the part from bit 0. These four numbers replace the transform list above:
`split` is two parts, `scaled(k)` is a scale, `neg` is a complement, and a field holding `width − 1` is a
bias. A guard is `same(a, b)`, `equals(x, v)`, `differs(x, v)` or `within(x, lo, hi, scale)`.
`encode_form` (`backend/codec.sysl`) writes the shortest encoding whose guards all hold, taking the
first in the description among encodings of one length, and `encode_with(k)` writes encoding k (an
assembler's `.W`). `decode_form(t, bits, width)` is the reference decoder: a linear scan for the first
encoding of that length whose fixed bits match, which then reads every operand back. The decision tree
above is derived later and checked against it. Short and long encodings of one form replace
`relaxes_to` where the choice depends only on the operands (D1000).

**Decided (Claude, 2026-12-17, D1492):** `relaxes_to` is gone. Where a branch must become something
other than an encoding of its own form, `TargetDesc.relaxes` lists `relaxation(form, label, steps)`:
forms in order, each with the operand holding the address and where it goes, the branch's target or
past the sequence. Bitty8's `Jcc t` is `Jcc' past; JMP t` (D1496). A single link to a longer form could
not say "the inverse over a jump", and a conditional branch with no long form needs exactly that. Each
relaxation is proved against the branch's semantics from every flag state.

### Assembly syntax

The syntax is a **template**: literal text plus `{operand}` holes, each printed by its operand kind's
printer (`x3`/`w3` from the register's class, `#imm`, `[xn, #off]!`). The **assembly parser** matches
the same template. **Aliases** are entries of their own: `mov xd, xm` = `orr xd, xzr, xm`, `cmp` = `subs
xzr, …`, `cset` = `csinc` with an inverted condition. Each alias has a condition and a `preferred` flag
that the printer obeys, which is the ARM ARM's "preferred disassembly" made checkable. A target
dialect (Apple's `@PAGE` against ELF's `:lo12:`) is a per-format table of operand-modifier spellings.

**Decided (Claude, 2026-12-16, D890–D892):** the template (`backend/syntax.sysl`) has holes `{x}`,
formats `{x:hex}` and `{x:+}` (a signed term), pairs `{v@r}` (each value with the register it is placed
in), and optional parts `{?…}`, written only where a hole inside is present: an immediate other than
0, a list that is not empty. Presence states the omissions every ISA's preferred text has (`, lsl 0`, a
zero offset) as data, where TableGen's `AsmString` leaves them to per-operand C++. The first word is the
mnemonic. Today's templates are the MIR text after the results, which the text form writes before ` = `
for every form; the assembler's spelling is a dialect over the same holes, with the parser (step 6).
An alias is `d.alias([holds("lsb", 0), holds("width", 8)], "sxtb.x {n}")`: equality conditions on the
form's numbers, tried in order, the first that holds written; it may leave out what its conditions fix.
Every alias today is preferred; a non-preferred one arrives with the parser.

**Decided (Claude, 2026-12-16, D1058):** the shared formats are `hex`, `HEX` (`0x` and uppercase digits)
and `+`. A target may name formats its own printer adds in `TargetDesc.formats`, such as the 48K's
`regs`, a MOVEM mask written as `{r1, r9-r13, pc}`. The checks accept either kind and refuse any other.

### Semantics

Each form has a `sem`: a list of **effects** over its operands and machine state. Pseudos that
expand after allocation have semantics too, so the interpreter runs them before they are expanded.
The vocabulary is next.

**Decided (Claude, 2026-12-16, D930, D931, D933, D934):** a `Sem` (`backend/sem.sysl`) is a
straight-line list of steps in SSA order, each with its width, built by `s.add(a, b)` and the like and
printed one a line (`%4:32 = add %0, %1`). A form whose meaning is the convention's or the frame's (A64's
`call`, `ret`, `arg`, the frame pass's forms, `alloca`, `tlv`) is the single step `model(reason)`, and the
shared machine model runs it. `bind_sem` binds a form's semantics to one instruction, its operand names
becoming the instruction's values, numbers and successors; `eval_sem` runs it on the target's
`SemHost`, which supplies values, state, memory and its faults, frame and symbol addresses and the
floating-point arithmetic.

### What is derived

| artifact | derived from | written by hand today in A64 |
|---|---|---|
| mnemonic and printer | syntax, operand kinds | derived (D897, D902): `a64/describe.sysl`, `print.sysl`'s holes |
| operand count, classes, flag use | operands, effects | derived (D897): `a64/describe.sysl` |
| MIR verifier | operands | `level.sysl` |
| MIR interpreter step | semantics | derived (D935): `a64/semantics.sysl`, run by `backend/sem.sysl`'s `eval_sem`; the machine model (calls, the frame) stays `run.sysl`'s |
| encoder, decoder, disassembler | encoding, syntax | A64's encoder: `encode.sysl`, through the shared bit patterns (D171). The 48K's encoder and decoder are derived (D1050–D1053): `encode_form` and `decode_form` over its description, held to `k48as` by a table (D1062) |
| assembly parser | syntax, aliases | not yet written |
| simulator of encoded bytes | decoder + semantics | none |
| size of an instruction | encoding | none |
| level-0 selection rules | semantics, operand kinds, `preds`, `int_classes`, `cost` | derived (D1296–D1299): `backend/derive.sysl` turns every form that writes one integer register from a pure expression into a rule the back session's extraction prices and selection emits; the hand rules (`a64/rules.sysl`) stay as the fallback of every operation no picked rule covers. An immediate is an `ImmRange` or a named predicate the description lists in `preds` with its test and samples (D1297); a form's `cost` (default 1) is what extraction weighs it by (D1298) |
| a target's level and its selector | operands, effects, semantics, roles | derived for a description-driven target (D1510–D1517): Bitty8's level and selection are the shared `backend/select_level.sysl` and `backend/select_desc.sysl`; A64 keeps `level.sysl` and its hand fallback |

### The description-driven selector

A target written as data selects through **one shared selector** (`backend/select_desc.sysl`, D1510), and
has no selector code of its own. Bitty8's `impl Stages` is five one-line members. The selector reads:

- **the rules**: those derived at level 0, the target's level-1 table, then its **authored rules**;
- **the memory and constant forms**, found in the semantics (D1515). A memory form is one load or store
  through a register, a register plus an offset, an absolute address, a frame object or the incoming
  area. A constant form writes one register from an immediate and reads nothing;
- **the selection roles** (D1512): `arg`, `ret`, `call`, `address`, `parts` and `join`, the forms for
  what no instruction says. `verify_target` checks each one's shape;
- **the legal table and the conventions**, for calls and parameters.

It selects each operation by the cheapest rule whose pattern matches. A pure operation whose one use is in
its own block waits for that use, so a pattern covering it folds it there (D1523); otherwise the use
selects it on demand. A commutative operation is also tried with its operands swapped.
The selector writes the rest itself:
- a compare used by one branch is the branch, and any other branch tests its value against zero;
- a `select` that no rule's pattern covers is a diamond whose join block takes the chosen value;
- an edge that carries values goes through a block of its own (D1520);
- a constant offset from a pointer or a frame object is folded into the memory form's displacement;
- an `i1` is extended (D1519);
- a call is lowered by `call_lower` and written as the call role, its arguments widened to what carries
  them and its results narrowed by the part role (D1521).

Each instruction holds the source place of the operation it was selected for. An operation folded into
another's instruction fuses its place there, and one that selects nothing is declared deleted, so the
survival check holds after selection (D1522, as A64's does by D1479).

The level is read from the description in the same way (`desc_check`, D1513): each operand's class, each
immediate's range, the registers a placed operand names, and the arguments at the head of the entry. A
value's class is the narrowest that holds its width (D1514).

**Authored rules** (D1511) are the keys derivation leaves open (D1331), written as level-1 lines
(`entry := Form srcs ; … => out`) and read by `authored_rules`. Each one goes through the same rule
check as a derived rule (exhaustive at 8 bits, at the boundaries above) and is proved by z3 (D1332).
Bitty8's 19 are in `b8/authored.sysl`. `key_sources` reports what covers each legal key: derived, level
1, authored, shared, or none. Bitty8 has none.

Rung 3 is completed by running the selected MIR (`backend/select_run.sysl`, D1518): each function becomes
the rule check's code and runs, at every input, as the forms' semantics against the IR interpreter.

Today a single op such as `madd` is stated five times, in `ops.sysl` (the variant, its name, its typing
rule, its operand count) and in `run.sysl` (its step). After migration it is stated once.

## The semantic vocabulary

Semantics uses **the IR's own operations** on fixed-width bit-vectors, under the IR's definitions in
[`ir.md`](ir.md): `add`, `sub`, `mul`, `udiv`, `sdiv`, the shifts, `and`/`or`/`xor`, `icmp`,
`select`, `trunc`/`zext`/`sext`, `concat`/`extract`, `clz`/`ctz`/`popcnt`/`bswap`/`bitrev`. On top of
them comes a small set of machine primitives (D152):

| primitive | meaning |
|---|---|
| `r(op)`, `set(op, e)` | read or write a register operand at its class's width. The class states what a write does to the rest of the register (A64 `w`: zero to 64 bits; x86 8-bit: keep the rest; a register pair: both halves). |
| `state(name, w)`, `set_state(name, e)` | named machine state of a declared width: A64's `nzcv` (4 bits), `fpcr` and `fpsr` (64). A target's states are declared once in its description (D932). A state may have one-bit units, listed from bit 0 (`state_desc("nzcv", 4, ["c", "v", "z", "n"])`), and `nzcv.z` names one of them; effects and semantics must agree unit by unit (D991, D1057). |
| `load(w, addr)`, `store(w, addr, e)` | memory, in the layout's endianness |
| `pc(w)`, `next(w)` | the instruction's own address and the address after it, `TargetDesc.addr_bits` wide; on a host with no addresses (MIR before layout), reading either faults with "the instruction has no address" (D1056) |
| `branch(target)`, `branch_if(c, target)`, `jump(addr)` | control flow: to a successor, or to a computed address (D1056) |
| `trap(kind)` | `brk`, `udf`, or an x86 `#DE` on division |
| `call(target)`, `ret` | handed to the shared machine model, which applies the CC (D124, D128) |
| `unspec(w)` | a result the architecture leaves unspecified: any value, chosen nondeterministically |
| `require(c, kind)` | a condition the machine faults without, such as `sp`'s alignment; the host says what failing it means (D941) |
| `float(op, …)`, `raised(step)` | a floating-point operation by the IR's name, rounding in a mode given as an operand where it rounds; the flags it raised (D938) |
| `frame(base, off)`, `sym(name, off)` | a frame object's or a symbol's address, which the machine model places |
| `model(reason)` | the instruction is the machine model's (D931) |

A step's value is named by being a step, so there is no `let`: every step is a value, and any later
step may read it (D930).

Machine semantics is **total**: a machine instruction has no poison and no undefined behaviour. Where
the architecture leaves something unspecified (x86 `bsf` of zero, flags after `mul`), it says `unspec`,
and every check treats that as "any value", so a rule is right only if it is right for all of them.
**Decided (Claude, 2026-12-16, D936):** in the evaluator a division by zero answers 0, a signed `MIN /
−1` the wrapped quotient, a shift amount is taken modulo the width, and `unspec` is 0, one choice of the
"any value" the checks consider; a description that means a value at those edges selects it, as A64's
`sdiv` does. **Decided (Claude, 2026-12-16, D938):** rounding and the status flags are explicit: a
rounding step reads its mode (A64: `FPCR` bits 22–23), and the flags it raised are ORed into `fpsr` by
the description, so the environment of D540–D559 is data the checks see.

This is the Sail/ASL view of an ISA, cut down to what a code generator needs (D939). A vocabulary as large as
ASL's would make the checks slow and the descriptions long. A vocabulary built from the IR's operations
makes an instruction and the IR it implements comparable term by term.

## Checking selection and peepholes

Selection rules stay as D120 has them: sysl functions keyed by data. They need no rule DSL to be
checked, because they are checked by **running them** (D153). A derived rule (D1296) is checked the
same way, its template its pattern's IR and its code the one form it names (`check_derived`, D1299):

1. For each rule key (family, type class) and each side-condition class the rule distinguishes
   (immediate fits or not, a fold applies or not), build the **template**: the smallest IR fragment
   with that key, whose inputs are fresh values.
2. Run the rule on it. The output is a MIR sequence whose meaning comes from the description.
3. Compare the IR fragment, under `ir.md`'s semantics, with the MIR sequence, under the description's,
   as **refinement**: when the IR result is poison or undefined behaviour, the machine may do anything.
   Bits above a value's width are unspecified (D96), so only the low bits are compared. Every `unspec`
   choice must give the same low bits.

Three ways of making the comparison, from cheapest to strongest:

| tier | how | when |
|---|---|---|
| boundary | 0, 1, −1, min, max, each one past, each power of two and its neighbours, the width's edges, plus seeded random values | every `sysl test`, for every rule |
| exhaustive | every input at widths ≤ 8 (one binary op is 65 536 pairs), which covers `i1`, `i8` and all of Bitty8's native arithmetic | every `sysl test` |
| SMT | both sides as bit-vector terms, refinement checked by a solver, the method of VeriISLE and Alive2 | a later member, offline, before a release |

**Decided (Claude, 2026-12-16, D1030–D1040):** the check is `backend/verify_rules.sysl`, run by
`verify_target` over a description's `rules` once every other check passes (D1031). The template's
meaning is the reference interpreter's and the code's its forms' semantics, compared by D261's
refinement (D1030); `opt/`'s prover is not reused, because its sides are IR terms. Both cheap tiers run
in every `sysl test` (D1032). A state is any value at entry unless the target fixes it (A64 fixes
`FPCR` and `FPSR` at 0, D1033). Rules whose code is the machine model's are listed with a reason and
refused templates counted apart (D1034). A poison input's register holds 0, and an open IR choice is
also tried at that value (D1035). Outputs are compared in their low bits, in the whole register at a
width the target keeps extended (A64's `i1`), and may be state units (D1036, D1037). The SMT tier is
open (D1038). A64's templates are listed in `a64/rule_check.sysl` (D1040).

A peephole is MIR to MIR, so both of its sides come from the description, and it is checked the same
way. The MIR interpreter of D128 becomes a **derived** artifact, so a new target gets the oracle for
free. The shared conformance suite (D129) remains the end-to-end check.

## Checks on the description itself

`verify_target[T]()` lives in the shared back-end member. Each target's own tests call it, so it runs
when the compiler is tested, never when a user compiles (D154). It refuses each defect with an exact
message naming the form, the key or the register:

| check | what it proves |
|---|---|
| **legal coverage**: every (op, type) the `LegalTable` admits, under every named CPU's feature set, has a selection rule whose `requires` is within that set | "Cannot select" cannot happen |
| **rule output**: every instruction a rule's template emits exists under the rule's features | no rule emits an instruction the subtarget lacks |
| **encoding overlap**: for every pair of forms, `(v1 ^ v2) & m1 & m2 ≠ 0`, unless one is a declared alias or a subset-priority pair | the decoder is unambiguous |
| **encoding completeness**: every bit is fixed, a field, or a declared don't-care; field widths fit their operand ranges | no silent truncation |
| **round trip**: for every form × every operand boundary (each register of the class, immediate min, max, 0, ±1, each scale edge, each fixup range edge), encode → decode → equal, and print → parse → equal, and alias printing → parse → the same encoding | encoder, decoder, printer and parser agree |
| **out of range**: one past every immediate range is refused by the encoder and by the parser, each with its message | no wrap-around |
| **register file**: units cover every register; sub-registers compose; every class is non-empty and has an encoding for each member; allocatable ∩ reserved = ∅; callee-saved ⊆ registers; every operand class has an allocatable register; every `fixed` register is in its operand's class | the allocator's assumptions |
| **roles**: every filled role has its shape; a target that allocates fills every role the allocator asks for, with a copy between every two classes of one bank and width (D1223, D1224) | allocation and the frame never ask for something absent |
| **frame**: the stack's alignment is a power of two; a frame record has a frame pointer and a link register; each frame register is in a class and differs from the others; the scratch register is reserved (D1227) | the frame pass's assumptions |
| **calling convention**: every IR type that can cross a boundary classifies under every CC, for arguments and results, named and variadic; every register a CC assigns is in a class that can hold that type; callee-saved and clobbered partition the allocatable set | the boundary is total |
| **semantics**: every form has semantics, or is the machine model's with a reason; every step is width-correct and names what its form and target have; each value written once, each label branched to; state agrees with the effects (D937) | the interpreter and the checks reach every form |
| **dead forms**: every form is reached by a rule, a role, a hook or an alias, or is marked `asm_only` | no description rots unused |

**Decided (Claude, 2026-12-16, D853, D858, D859):** `verify_target(t)` (`backend/verify.sysl`)
answers every defect, one line each, naming its subject, in a fixed order: the op type's forms, each
form described once, the banks, the classes, each form's operands, constraints, syntax and encoding,
then every overlapping pair, with a word both match. A form with a defect is left out of the overlap
check, so one mistake is one line. The checks the description's present fields can decide exist now
— forms, register file, operands, constraints, syntax holes, encoding completeness and field widths,
overlap — and the generic encoder (`encode_form`) refuses a value out of range or off its scale. The
rest arrive with the fields they read: the rule checks with step 5, the round trips with the decoder
and parser (step 6), semantics with step 4, roles with step 8 (D1223), dead forms later, the CC with step 7 (done, D1276). Until
step 6 declares aliases and decode priority, every overlap is refused.

**Decided (Claude, 2026-12-16, D898, D903):** with syntax, constraints and every operand kind filled,
it also refuses a template not starting with a mnemonic, an optional part with no hole, a format on a
non-immediate or one no printer has, a pair whose value is not placed in its register, a printed
attribute; an alias with no condition, testing what is not an operand or not a number, and an alias
template's own defects; a non-value kind written; a predicate with no name; a list that is not the
last value read or the only value written; an `@operand` field and an operand that do not match; a bad
placing; an effect with no state or stated twice. A form may have no pattern yet (A64's live in
`encode.sysl` until step 6): it is left out of the encoding and overlap checks, and a binding with no
pattern, or a pattern binding a kind with no encoding, is refused.

**Decided (Claude, 2026-12-16, D1050–D1058):** with several encodings to a form, each encoding's defects
start with "encoding k: ". The check also refuses:
- a pattern that is not 1 to 8 whole bytes;
- an operand's parts that do not hold its bits from 0 up, each once, or that differ in scale,
  complement or bias;
- a scale that is not a power of two;
- a field too small for the operand's range, or for the narrower range a guard gives;
- a form whose every encoding is guarded;
- each defective guard (one naming no operand, comparing an operand with itself or a register with an
  immediate, ranging a register, ranging one operand twice, ranging outside the operand's own range, or
  fixing a value the operand cannot hold);
- an effect naming a state or unit the target does not declare;
- a state declared twice, unnamed, holding a `.`, of 0 or more than 128 bits, or with units that are
  not one per bit, named once each;
- an address width outside 1 to 64;
- a zero register that is not reserved.

Encodings of different forms overlap when they have the same length and a word matches both ("both
match"), or when the shorter one matches the low bits of the longer ("both begin"). A register field
whose class excludes the other's fixed value does not overlap it. A form's own encodings may share
words.

## Register file

The register file is described in **register units**, the leaves that can alias: A64's `x3`/`w3`
share a unit, and on x86 `ax` has the units of `al` and `ah`. Registers are sets of units. Classes are
sets of registers with a width and a write semantics. Sub-registers are named (`lo`, `hi`, `w`)
(D162). This is LLVM's register-unit design, one of its good ones, kept here because unit-based
interference is exact and fast. LLVM still spreads the description across `.td` files and
`TargetRegisterInfo` C++. Here it is one value, and its consistency is one check.

Reserved registers (A64 `x18` on Darwin, `x29`, `sp`) and callee-saved ones are not in the register
file. They come from the CC and the platform, because they are facts about the platform, not the ISA.

**Decided (Claude, 2026-12-16, D857):** until units arrive, a description holds banks and classes: a
bank carries the platform's allocatable, reserved and callee-saved sets beside the ISA's facts, and a
class is a bank and a list of register numbers, each the value its encoding field holds. Units and
sub-registers come with the first class pair whose aliasing the numbers do not show.

**Decided (Claude, 2026-12-16, D1070):** they arrived with Bitty8's D. A bank lists, for a register
made of others, its **parts** (`with_parts(r, [sub_reg(name, reg, lo, bits), …])`): each a named
sub-register, a register of the same bank, at bits `lo` up. A register with no parts is one unit of
its own; one with parts has its parts' units (`reg_units`), so A64 and the 48K, whose registers have
none, are unchanged. Two registers alias when their units meet (`regs_alias`). What an instance reads
and writes is a list of units, registers' and states' (`instance_access`), and two instances depend
when one writes a unit the other reads or writes (`depends`): writing A is writing part of D. The
checks refuse parts listed twice, a register of no parts or a part of itself, a part with no name,
a name twice, no bits, parts overlapping in bits or sharing a unit, a part ending past its register's
class width, a part whose class width differs from its bits, and an allocatable register holding a
reserved unit.

**Decided (Claude, 2026-12-16, D1071, D1072):** a register field may hold the register **less a
bias**, as an immediate's may (D1052): Bitty8 numbers D, X and Y 2 to 4 and its opcodes hold them as
0 to 2. An operand of a class of **one register** is implied: it needs no field and need not be
printed, and the decoder supplies it.

**Decided (Claude, 2026-12-16, D1055, D1054):** a bank may name a **zero register** (`with_zero(r)`),
which reads as 0 and ignores writes, as the 48K's r0 and A64's `xzr` do. It must be reserved. The
target states its address width in `TargetDesc.addr_bits` (1 to 64, default 64), and every address its
semantics forms is checked against it.

**Decided (Claude, 2026-12-17, D1221, D1222):** a bank also says what a call destroys and how its
registers are written. `with_clobbered(rs)` states the call-clobbered set, reserved registers included
(A64's `x16` and `x17`); without it, the set is every allocatable register the callee does not keep.
`with_names([reg_named(r, name), …])` names the bank's registers, and a class may name its own view of
them (`ClassDesc.with_names`, one per register: A64's `w0`–`w30`, `s0`–`s31`). A register is written
by its class's name, then its bank's, then any bank's, then as `r<n>`. The checks refuse a stated
clobbered register listed twice, also callee-saved or in no class of its bank, an allocatable register
in neither set, a register named twice or with an empty name, a class naming a different number of
registers than it holds, and one name for two registers of a bank.

**Decided (Claude, 2026-12-24, D2506):** a callee may keep only the low part of a register, as an AArch64 one
keeps 64 bits of `v8`–`v15`. A bank says so with `saved_bits`, 0 where a kept register is kept whole. A frame then
saves and restores that many bits, and a value wider than that is, across a call, like one the bank keeps no
register for: in memory while the call runs (D2487). The checks refuse a `saved_bits` that is not fewer than the
widest class of the bank has, or that no class's width is.

## Calling conventions

A CC is a list of **rules**, read by one generic classifier in the shared member (D157). A rule's
condition is over the argument's IR type class, size, alignment, position, its signature attributes
(D103, D125: `sext`/`zext`, `sret`, `byval`) and whether it is variadic. Its action is one of:

- `reg(pool)`: take the next register of a pool;
- `regs(pool, n)`: take n registers, contiguous or not;
- `stack(size, align)`;
- `indirect`: pass a pointer to a copy;
- `split(parts)`: by an aggregate classifier;
- `promote(w)`;
- `shadow(pool)`: Win64's homing slots, or SysV's paired GPR and FPR counters.

The C ABI's aggregate classification is provided as a **small fixed set of classifier primitives**
that the rules call: `hfa(max)` for AAPCS64 homogeneous floating aggregates, `eightbytes` for the
SysV x86-64 INTEGER/SSE/MEMORY classes, `size_le(n)`, and `has_unaligned`. Those primitives are the
only ABI code in EMIT. Front ends lower a C struct to an IR layout (D102) and **never classify**: EMIT
owns the ABI (D129), so cmit, and any future front end, gets AAPCS64, Darwin's variadics (D40) and SysV
right by construction. That is where LLVM is weakest: CC TableGen does registers, and every front end
re-implements the aggregate rules.

The classifier's result is the `Boundary` of D124, used by caller, callee, return and the interpreter
alike. A convention the rules can't express gets the `classify_override` hook (default: none). Using
it is a sign that a primitive is missing, so the decision log records it.

**Decided (Claude, 2026-12-17, D1270–D1279):** the format as built (`backend/cc.sysl`,
`cc_classify.sysl`, `cc_verify.sysl`). A target's description lists its `conventions`, one named `c`.
A `CallConv` has:

| field | what it states |
|---|---|
| `pools` | named register pools: a class and its registers, in order |
| `args`, `variadic`, `results` | three ordered lists of rules; an empty `variadic` takes no variadic arguments |
| `va_align`, `stack_align` | where the variadic area starts past the named arguments; what the stack bytes round to |
| `reversed` | stack arguments lie last first (Bitty8's helpers) |
| `max_args`, `max_results` | the most it takes or returns |
| `banks` | per bank, the registers it keeps and destroys, where they differ from the bank's (D1277) |

A rule's **condition**: `any_int()` (integers and pointers), `any_float(formats)`, `any_vec()`,
`any_struct()`, narrowed by `.bytes(lo, hi)`/`.up_to(hi)` (C bytes), `.hfa_of(n)` (a homogeneous float
aggregate of at most n members) and `.at(first, last)` (argument place). Its **action**: `on_regs(pool,
close)` (a register a limb: a value wider than the class is a `Placed` list, `PsLimbs`, D1272),
`on_members(pool, close)` (a register a member), `on_stack(round, min_align, max_align)`, `by_copy()`,
and for results `through_hidden(reg, back)` and `in_place(k)`. Each value takes the first matching rule
whose action succeeds; a register rule with too few registers left fails, and with `close` exhausts its
pool (D1271). Results are placed first, so a hidden address can be the first argument (D1273). A64's
convention is 20 rules (`a64/abi.sysl`), Bitty8's four (`b8/abi.sysl`) and the 48K's
(`k48/abi.sysl`) a dozen each. `split(parts)` is `on_members`, `promote` is the signature's
`sext`/`zext`, `indirect` is `by_copy`; `shadow`, `eightbytes` and `classify_override` are not built
(D1279).

### Calls through a named convention

A call on a target whose selection does not lower calls itself (Bitty8, the 48K) is lowered once, over
the description (`backend/call_lower.sysl`, **Decided (Claude, 2026-12-17, D1406–D1409)**). The callee's
convention is found by name, and the boundary of the call's **value** signature (`(f32, f32) -> f32`, not
the limbs legalisation made of it) says where each limb goes: an argument in a register is a fixed use
of the call instruction and a result a fixed def, the convention's destroyed registers its clobbers, with
no copies around it; a stack argument is stored into the outgoing area at the stack pointer by the
frame-access role storing that many bytes; a result written over an argument (`in_place`) is loaded
back from that argument's slot; a result through a hidden address gets a frame slot of the caller's,
whose address is passed as the boundary says. Bitty8's `__addsf3` by `b8rtf`:

```
out 8
ADD SP, #0xFFF8
ST [SP+4], %a
ST [SP+6], %a.1
ST [SP+0], %b
ST [SP+2], %b.1
CALL __addsf3  ; in -; out %r=D %r.1=X; destroys A B D X
ADD SP, #0x0008
```

An offset the store does not reach, a `byval` copy, and a convention the description does not have are
refused by name at the call.

## Roles and the closed set of hooks

Generic passes ask for instructions by **role**, and the description answers with a form and an
operand mapping (D158): `copy(class → class)`, `spill(class)`, `reload(class)`, `jump`,
`branch(cond)`, `call_direct`, `call_indirect`, `ret`, `sp_adjust(imm)`, `load_imm(class)`,
`frame_addr`. A role is data, and the description checks verify that the required ones are filled.
The optional `save_state(state)` and `restore_state(state)` (`TargetDesc.state_roles`, D1183) keep a
flag state across an operation that clobbers it, through one register value. A64 fills neither, and
`verify_target` checks each one a target fills.

**Decided (Claude, 2026-12-17, D1220, D1223–D1227):** the roles are `TargetDesc.roles`, a `Roles[F, C]`
(`backend/roles.sysl`), and the frame's facts are `TargetDesc.frame`, a `FrameDesc`. The `Target` trait
is derived from the description. A target writes `description()`; the `frame` hook has a default since
R7 (D1353), which A64 overrides (D1358), and the other methods are defaults reading the description,
which no target overrides.

| role | data | checked (`backend/verify_roles.sysl`) |
|---|---|---|
| copy | `copy_role(dst, src, form)`, a `None` class meaning every class; the first covering both classes answers | one result and one operand, of the role's classes (any class for `None`), neither a list |
| spill, reload | `slot_role(class, form)`, `None` for every class, a class's own winning; the slot goes into the form's one frame-object operand (`with_operand`) | a spill one operand and no result, a reload the reverse; the value of the role's class; exactly one frame object, which can hold a slot; at most one role a class |
| jump | `roles.jump` | one label, no values, no state read |
| calls | `call_role(form, stack)`: the attribute holding the stack-argument bytes, `""` for none | that attribute exists; no form listed twice |
| calls out, moves the stack pointer | `roles.calls_out`, `roles.moves_sp` | described, listed once |
| save set, restore set, restore set that returns (D996) | `set_role(form, operands, max)` | names operands, each physical registers, register values, a list or a mask; `max` at least 1, and equal to the count of single registers where there is no list or mask |
| jump table (D1002) | `JumpTableRole(form, index, bound, entry_bytes, base, inline)`, `base` one of `TbAbsolute`, `TbTable`, `TbJump` | entries of 1, 2, 4 or 8 bytes; no result; the index is a register it reads; the bound, if named, an immediate |
| argument, return, call, address, parts, join (D1512) | `roles.arg`, `roles.ret`, `roles.call`, `roles.address`, `roles.parts`, `roles.join`: the forms the description-driven selector writes where no instruction says the thing | an argument has one result, placed in a physical-register operand, and no operand; a return writes nothing, places its values in a register list and is one of `returns`; a call places its arguments and results in register lists, has a symbol operand and is one of `calls`; an address has one result, no operand and a symbol operand; a part has one result that is an extract of its one operand, from a bit no earlier part reads; a join has one result that is its first operand above its second |
| state save and restore (D1183) | `TargetDesc.state_roles` | as before, and a save names its class (D1226) |
| set moves (D1350) | `.at(offset, move)`, `.moving(move)`, `.on_sp(operands)`, `.returning(k)`: `SmAt`, `SmPre`, `SmPost`, `SmPush`, `SmPop` | an offset operand for `SmAt`/`SmPre`/`SmPost`; every register operand a list member or a named stack pointer |
| return, stack-pointer moves, link, unlink, frame pointer set, stack pointer from it, probe, address addition (D1351) | `roles.returns`; `frame_role(form, imm)` with `.subtracting()`, `.wrapping()`, `.on_sp`, `.on_fp`, `.on_addr` | the immediate is one; every register operand named as the stack pointer, the frame pointer or the address |
| frame access, frame address (D1352) | `access_role(twin, final, offset)` with `.on_sp(base)`, `.through(via, base)` | the twin has one frame object and no encoding; the final form an offset immediate; the twin's semantic effects within the final form's, which may also read state or set a state the twin leaves unspecified |

`FrameDesc` holds the stack's alignment, the red zone, whether every frame carries a record, and the
frame pointer, link register, scratch register and stack pointer, each optional: a member answers
`NOREG` for one that is absent (D996, D1227), and the size above which a frame is probed.

**The frame (Decided (Claude, 2026-12-17, D1350–D1363)).** A target that sets `TargetDesc.frames` is
framed by the shared pass, and `verify_target` asks for every role the pass may need (D1353). Before
allocation, a target with no scratch register has its frame bounded and far twin accesses made address
computations on virtual registers (D1359). After allocation the pass gathers each slot's facts (size,
alignment, accessed, gain by loop depth), lays the frame out (record, saves, slots by gain per byte, then
alignment and size, then the outgoing area; D1355), rewrites twins to their final forms by the reach
tiers read from the encodings (D1354, D1363), and inserts the prologue and an epilogue before each return
(D1357), the stack pointer moving in one or two steps (D1356). The code is `backend/frame.sysl` and
`backend/frame_code.sysl`; the tests are `backend/tests_frame_pass.sysl` (a toy target exercising every
role and refusal), `b8/tests_frame.sysl` and `k48/tests_frame.sysl`.

`TargetDesc.allocates` says the shared allocator runs on the target, which then owes a copy between every two classes of one bank and width, a spill and a reload of every class
with an allocatable register, and a jump (D1224). Forms are described in the op type's order, and a
member finds a form's description at its place (D1225).

| target | fills |
|---|---|
| A64 | copy (`MCopy`, every class), a spill and reload of each class (`str`, `ldr` at a frame object), `b`, the calls with their stack bytes and `casp` (D488), the thread-local access as calling out, `alloca` and its restore as moving the stack pointer, `stp`/`ldp` pairs as the sets; frame 16 bytes, red zone 128, record, `x29`, `x30`, scratch `x16` |
| Bitty8 | copies `LD A, B`, `LD B, A`, `MOV X, D`, `MOV D, X`; `JR`; `CALL nn`, `CALL X`; `PUSH` and `POP` of one register as the sets; `JMP X` over absolute words as the jump table; a byte-aligned stack and no frame registers; `RET`, `ADD SP, #nn` wrapping, the twins of `ST`, `LD` (byte and word) and `LEA` with their `[SP+o]` and `[X±o]` forms, a spill and reload of every class (D1360, D1361); allocates by units with the local allocator (D1571), no copy between classes owed (D1573) |
| 48K | copy `ORI d, s, 0`; `BRA`; `JAL`, `JALR`; `MOVEM` with write-back as the sets (store of up to 15, load of up to 16, a load with pc returning); `CASE`, bounded, inline, relative to the jump; a 4-byte stack, frame pointer `r13`, link register `r14`, stack pointer `r15`; `JALR r0, [r14]`, `ADDI r15`, `LINK`/`UNLK`, the twins of every load and store width and of `ADDI d, r15`, `SW`/`LW` as every class's spill and reload (D1360, D1361); does not allocate yet |

What can't be data is a **hook**. This is the whole list. Adding one is a design change with its own
decision.

| hook | what it does | default |
|---|---|---|
| `materialize(value, class)` | the sequence that puts a constant in a register (A64 `movz`/`movk`/`orr`) | load from a constant pool using `load_imm` |
| `expand_pseudo(instr)` | turns a pseudo into real forms after allocation | none: a target with no pseudos needs none, and a pseudo with no expansion is refused by the checks |
| `frame(f, reg, frame)` | what the frame needs beyond the roles; A64's is the rewrite of its `AmFrame` addresses through `x16`, which its undescribed forms need (D1358) | `resolve_frame`: twins rewritten from the roles (D1352); the prologue and epilogue are the shared pass's either way (D1357) |
| `classify_override(arg)` | a convention the CC rules can't express | none |
| `legalize_custom(key)` | a rewrite the pattern table can't express (D100) | none |
| `peephole_custom(window)` | a peephole that is not a data rule | none |
| `fixup_apply(kind, bytes, value)` | a relocation the field transforms can't express | the generic applier |
| `object_extras(format)` | per-target object content (Mach-O `LC_BUILD_VERSION`, ELF attributes sections) | none |
| `operand_predicate(name)` | encode or decode for a named immediate predicate (bitmask immediates) | required only when the description names one |

Every hook other than the predicates has a working default, so a new target writes none until its
code needs one. Selection rules (D120) are not hooks. They are the rule table.

## Features and subtargets

A target declares `enum Feature` and gets `FeatureSet`, a bitset over it (D159). Implications are data
(`Sve2 → Sve → Fp`). A named CPU is a feature set and, optionally, a scheduling model. A form, a rule,
a legal-table entry and an alias each carry `requires: FeatureSet` (empty by default). The legal table
is computed for the active set, `legal(features)`, so legality and selection never disagree about
what a subtarget has.

A feature is marked `abi` when it changes a convention (hard against soft float, a register width).
Per-function features, which are attributes on a function as in clang's `target("…")`, may add only
non-`abi` features, and a mismatch is refused when the function is verified, not at link time. The
target id parses a feature name once, in the driver, into the enum.

An ABI choice that is one of several alternatives is a **group** (`backend/features.sysl`, **Decided
(Claude, 2026-12-17, D1410)**): each `FeatureDesc` names its group and whether it is its default, and
`select_features` keeps exactly one of each, refusing an unknown name and two of one group by name.
The target's description functions take the selection as a parameter: Bitty8's `int` group (`int16`,
`int32` for `-mint32`) and `double` group (`double64`, `double32` for `-mdouble=32`) give a `B8Abi`
that `bitty8_table(abi)` reads, softening `f32` alone under `double32`; the conventions need no
parameter, since they place values by size.

## Scheduling and cost

Scheduling data is **optional and absent until measured** (D160, consistent with D35). Without it:

- an instruction's **size** is exact, taken from its encoding: the shortest a form states, or the
  description's `word_bytes` where the target's own encoder writes every instruction at one length
  (D2366);
- its **cost** is 1 by default, or what the form states;
- latency is unknown, and no pass that needs it runs.

When a scheduler is built, a CPU's model is a table per form: latency, the units it uses, and its
throughput. It is the same data `llvm-mca` and uops.info record, so it can be imported rather than
transcribed. The BURS covering D120 defers to reads only `cost` and `size`. Matching LLVM's machine
model here is right: a per-form latency and resource table is the established and adequate design,
and the improvement worth having is that it is optional.

## Assembler and objects

A **fixup kind** is data (D161): the field it fills, a transform (`abs`, `pcrel`, `page`, `pageoff`,
`scaled(k)`), its range, and whether overflow is an error or a relaxation. A fixup within one section
is resolved by the generic applier, which is the encoder's own field code. One that is not becomes a
relocation through the per-format table `reloc(format, kind)`. The object writers stay target-neutral
(D36): Mach-O (D44) and ELF know relocations by the numbers this table gives them, never by
instruction. **Decided (Claude, 2026-12-11, D179, D181):** the writers and the layout of a module's
data live in the member `obj/`, which imports no target; a table entry is a `RelocType` — the type
number, pc-relative or not, the log₂ of the bytes it writes, and where its addend goes (none, a paired
relocation, or the relocated bytes) — so the writer needs nothing else from the target.

**Decided (Claude, 2026-12-17, D1490–D1501):** the assembler of every description-encoded target is
`backend/asm.sysl`. `assemble_func[T](f, regs, link)` lays out a final function in its body's block order.
Each instruction grows from its shortest way (an encoding, or a relaxation) and never shrinks, so the
layout reaches its fixed point in at most Σ(ways − 1) + 1 passes (D1491). A branch falls through only to
the next block (D1497). A **fixup kind is no longer listed**: the kind that writes an operand is
**derived** by matching the encoding's bit map for the address against each kind of the format's link
description (D1494). The addend takes up the field's bias and the patched bytes' offset in the
instruction. An encoding no kind fits is `local_only`. `reloc_table(link, t)` prints the result per target.
A symbol reaches an instruction through a **symbol twin** (D1493): a syntax-only form with `sym` and
`add` and a role naming its final form, the operand and the part of the address it holds. Each role is
proved against semantics. An absolute jump a relaxation writes is relocated against the function's own
symbol (D1495). `module_code` hands `obj`'s `assemble` the functions at the gcd of the target's
encoding lengths (D1490). Bitty8 and the 48K link, through `emit-ld`, to images that match `b8as` +
`b8ld` and `k48as` + `k48ld` byte for byte (`b8/tests_asm.sysl`, `k48/tests_asm.sysl`). A64 keeps its
own encoder.

The object format follows from the target id's os: `darwin` → Mach-O, `linux`/`none-elf` → ELF, and
`none` → `emit-ld`'s **flat image** (D1004, superseding D37 with D560), for Bitty8 and other bare
targets.
A target lists the formats it supports. The checks require every fixup kind to have a relocation in
each supported format, or to be marked `local_only`, in which case one left unresolved is refused at
assembly with its symbol named.

## Small and odd targets

Bitty8 is an 8-bit machine with 16-bit pointers and few registers. It needs no special case anywhere
in the shared code, because every fact that makes it odd is a field of the description:

| oddity | where the description says it |
|---|---|
| 8-bit registers, 16-bit pointers | `layout` (pointer width 16), `addr_bits` 16, and classes of width 8 (`r8` {A, B}) and 16 (`ptr` {X, Y}, `acc16` {D}); D is a register **of parts**, A at bits 8 to 15 (`hi`) and B at 0 to 7 (`lo`), so its units are A's and B's (D993, D1070) |
| 8-bit and some 16-bit arithmetic | 8-bit operations on A and B; 16-bit add, subtract, compare, negate and shift on D, and add on X and Y. The `LegalTable` admits `i8` and `i16`; wider values are expanded into limbs by legalisation (D97, D99) |
| two accumulators | either data register accumulates: an 8-bit operation's register is an `r8` operand, read and written (`tied`). The 16-bit accumulator is D, an operand of a class of one register, which needs no encoding field (D1072). The allocator honours `tied` and `fixed` with one register per value; counting pressure in units, so that a value in D takes A and B, is R11's |
| carry chains | the flags are state `f` with one-bit units `c z v n i h` (D991); `adc`'s semantics reads `f.c`; a table row `add with a carry` makes legalisation write links (`add.carry`, D2536, D2537), and one rule selects a link as `adc` |
| few registers | the register-file check requires every operand class to have an allocatable register; the CC may pass everything on the stack, which is a rule list like any other |
| no OS, no object format | the `none` os and `emit-ld`'s flat image (D1004; D37 is superseded by D560) |
| no hardware at hand | the derived simulator runs encoded bytes from the description; Bitty8's existing emulator then becomes a second, independent oracle |

The exhaustive tier of the selection check covers all of Bitty8's native arithmetic, so on Bitty8 a
selection rule is proved correct by enumeration, without a solver. The register-unit model also covers
x86's partial registers and RISC-V's compressed register subset (`c.*` forms over `x8–x15` are a
class), so the odd cases of the large targets need no special treatment either.

### Floats in software, and the runtime that answers them

A target with no float registers names its float formats in the table's `soft` field
(**Decided (Claude, 2026-12-17, D1400–D1405)**). `legalise()` then runs a **softening** step first: a
value of a soft format becomes its bits in an integer of the same width (then limbs, like any wide
integer), and each operation on it becomes a call through the routine row's named convention. Sign
operations (`fneg`, `fabs`, `fcopysign`) and `bitcast` are integer bit operations. A comparison is a
routine call plus an integer test, chosen by searching the comparison routines' documented answers for
one that gives the predicate (D1402). A conversion is the routine for the pair of types, and a
`ftoi` is softened only in `poison` mode (D1403). An operation that observes or sets the environment,
or rounds other than to nearest, is refused by name (D1404). The step is checked by the legaliser's
differential checker over each format's edges (D1405).

Where the runtime comes from is the target's choice (D998). Bitty8 names `libb8rt`'s helpers. Every
other target names the **portable builtins**, the workspace member `builtins`: C with compiler-rt's
names and the C convention, compiled by cmit, and checked by running each routine in the IR interpreter
against the interpreter's exact operation (**Decided (Claude, 2026-12-17, D1411)**).

## The bring-up ladder

A new target climbs these rungs in order, and each rung's tests stay in the target's suite. The
conformance suite reports the highest rung a target has reached (D163).

| rung | milestone | the tests that prove it |
|---|---|---|
| 1 | **the description verifies** | `verify_target[T]()` green: register file, encodings, roles, semantics widths, CC completeness, features |
| 2 | **encoding is right** | every form × operand boundary checked against a **reference** assembler or disassembler (`llvm-mc --show-encoding`, binutils `objdump`, Bitty8's own assembler) as a test oracle; the outputs are recorded as expected values, so the suite does not need the tool installed to run; also the round trips of rung 1 |
| 3 | **selection covers the legal table** | legal coverage green; every rule passes the boundary and exhaustive tiers; the MIR interpreter (derived) runs the selection tests |
| 4 | **allocation** | the allocated MIR runs in the same interpreter with the same results; the constraint tests: tied, fixed, early clobber, a class with one register |
| 5 | **the frame** | prologue and epilogue tests per CC: callee-saved sets, alignment, large frames, variadics, the stack-protector check (D43) |
| 6 | **the slice runs** | the thin slice is encoded, written in the target's object format, linked or located, and run natively, on an emulator (QEMU, Bitty8's emulator), or in the derived simulator |
| 7 | **conformance** | the shared conformance suite (D129) green on every interpreter and execution path the target has |

Rungs 1–3 need neither hardware nor an emulator, so a target can be correct in selection before
anything is run.

Bitty8 allocates and frames (D1571–D1577): every function passes the allocated and final checks,
and `b8/tests_alloc.sysl` pins its allocated code. Its allocated MIR does not yet run in the
interpreter, and rungs 6 and 7 wait on its runner (D1580). Its rung is therefore 3 as this table
counts.

## The conformance suite

**Built (2026-12-17, D1550–D1557):** the workspace member `conform/`. `sysl test conform` runs it on
A64.

- **The corpus** (`conform/corpus/`) is small C and IR programs, each with `<name>.expect` beside it:
  the first line `exit <0–255>` or `trap`, then the exact standard output. A program writes only
  through `putchar` and its status, and a C program includes only the freestanding headers and
  `conform.h`, whose helpers do not depend on the width of `int` (D1551). Its first line may be
  `// needs: …`, naming any of `i64`, `float`, `double`, `varargs` and `wide`; a machine without one
  of them reports the program skipped, with the features named (D1552). The expectations came from
  clang (C at -O0 under UBSan and -O2, agreeing; IR through C twins with `_BitInt(N)`), never from
  EMIT. The C programs cover 8-, 16-, 32- and 64-bit arithmetic, shifts at 0 and width − 1,
  comparisons, conversions, control flow, dense and sparse `switch`, recursion, function pointers,
  varargs, structs by value, arrays and pointers, globals, strings, bit-fields, unions, many
  parameters and register pressure, binary32 and binary64, `exit`, and `__builtin_trap`; the IR
  programs what C cannot say: i1, i3, i17, i33 and i63, the `flag` modes, `clz`/`ctz`/`popcnt`/
  `bswap`/`bitrev`/rotations/`min`/`max`, i65, i100 and i128 inside a function and across a call,
  structured regions with several results, and the three ways to trap.
- **The runner** (`runner.sysl`) holds each program to its expectation on every path of a
  **`Machine`** at a level: its features, pointer width, cmit's `Target`, headers, costs, a list of
  `&RunPath`, and its known failures (D1553). A path is `name()` and `run(m, level, budget) -> Ran`;
  the runner hands each a fresh module from the machine's front end. A run ends in an exit, a trap
  (met by any trap the path reports), a crash, an exhausted budget (fifty million interpreter steps;
  twenty seconds natively) or a build that could not be made (D1556). The report is one summary line —
  `a64 at -O1: 74 passed, 0 failed, 2 known, 0 skipped` — then each failure (`<program> at -O1 on
  <path>: exit 3, expected exit 0; the output differs at byte 4: expected "…", got "…"`), each known
  failure, and each skip.
- **The paths**: the IR interpreter on the module the optimiser leaves at the level (D1554), and on A64
  the native program, an EMIT object linked by EMIT's linker and run (D1555). A retro target's runner
  member adds its derived simulator and its emulator as two more `RunPath`s, with a `Machine` of its own
  C (a 16-bit `int` on Bitty8): nothing in the runner changes. Such a path selects through the shared
  description-driven selector (`backend/select_desc.sysl`, D1510).
- **Known failures** (D1557) are a machine's listed gaps, still run: a failure is counted apart, and a
  run that conforms, or an entry naming no program or path, fails the suite. A64 has none: `popcnt`
  runs since selection counts in the SIMD registers (D2140), and `wide_args` since the convention
  places integers of 65 to 128 bits (D1761).

## Migrating the A64 member

A64 today states each fact by hand in several places (`ops.sysl`, `print.sysl`, `level.sysl`,
`run.sysl`) and has no encoder. The migration is ordered so that every step keeps the current tests
green and adds the description's tests beside them. No step is big-bang.

1. **Build the shared description types and `verify_target`** in the shared back-end member, together
   with a toy target in its tests (four registers, five forms) that proves each check refuses its
   defect with its message. **Done (D850–D854, D857):** `backend/forms.sysl`, `desc.sysl`,
   `verify.sysl`; the toy is in `tests_desc_support.sysl`.
2. **Mark immediates and other operands in the op's variants** (`MMovz(sz, @immediate imm, @immediate
   shift)`), so the forms are enumerable (D151). This is a refactor, and the existing tests are its gate.
   **Decided (Claude, 2026-12-16, D856):** the operands stay where they are, marked, rather than moving
   out of the variant as this step first said; `a64/tests_forms.sysl` lists all 967 forms and each
   variant's operands.
3. **Write `describe` for A64**, with operands, constraints and syntax first. Derive `op_name`,
   `op_operands` and `op_rule` from it, and assert they equal the hand-written ones for every form
   before deleting the hand-written ones. Then derive the printer the same way against `print.sysl`.
   **Done (D890–D904):** `a64/describe.sysl` describes all 967 forms; `mword`, `op_operands`, `op_rule`
   and the printer are derived. Before the hand-written ones were deleted they were asserted equal for
   every form at three operand fillings and every alias case (2985 instances); `a64/tests_describe.sysl`
   pins the result. `MBfx`'s `sxtb`/`uxth`/`sxtw` and the lone-register `str`/`ldr` are aliases (D899).
4. **Add semantics** to each form and derive the interpreter step. Run every existing D128 test through
   both `run.sysl` and the derived step, and require identical results before retiring `run.sysl`'s
   op match. The machine model (memory, frame slots, calls) stays shared code.
   **Done (D930–D941):** `a64/semantics.sysl` describes all 967 forms, twenty of them (fourteen
   variants) the machine model's; `verify_target` checks them (D937). Every D128 test ran through both
   steps with identical results, and **(Decided (Claude, 2026-12-16, D935))** so did every form's legal
   instances on boundary values, every flag setting and every rounding mode, since the suite's programs
   reach only some forms. The op match is retired: `run.sysl` runs every instruction but the model's
   by its form's semantics.
5. **Turn on the selection check** (D153) for the 52 rules (D120). Any rule it refutes is a bug, fixed
   in the same piece of work.
   **Done (D1030–D1040):** every key of A64's table is reached by a template or left to the machine model
   with a reason; every case refines on both tiers (`a64/tests_rule_check.sysl`), and `verify_target`
   runs the check. The selector's own strength reduction and known-divisor shortcuts left it for the
   optimiser (D1039).
6. **Add encodings**, checked against the system assembler (`clang -c` and `objdump -d`; this machine
   has no `llvm-mc`) as the rung-2 oracle. Derive the decoder and the parser. A64's encoder came first,
   ahead of steps 1–5 (D171): its bit patterns, already checked, move into `describe` here unchanged.
   sysl lists an enum's variants (`T::Variants`, `T::Make`), so every check can visit every form with
   no hand-kept list.
7. **Write the CC as data** in place of `abi.sysl`'s classifier, compared against the existing
   `Boundary` results for every signature in the tests (D124, D40).
   **Done (D1270–D1284):** `a64/abi.sysl` is A64's convention as data, read by the shared classifier.
   Before the old classifier was deleted, every classification the a64, driver and cmit suites made
   ran through both, and so did a generated set of 2588 signatures, with identical results but for
   the intended `i128` refusal (D1272); every bench and cmit test object at `-O0` and `-O1` is
   byte-identical. `verify_target` checks each convention (D1276), and a legal table's conventions
   resolve against the description's (D1284).
8. **Roles and hooks**: `materialize` from `select.sysl`'s constant code, `frame` when the frame pass
   lands, and nothing else unless something needs it.
   **Done (D1220–D1227)** for the register file and roles: the `Target` trait is derived from the
   description, which states the register file (units, sub-registers, names, call-clobbered sets), the
   roles and the frame's facts; a target writes `description()` and `frame`. A64's 967 forms answer as
   its hand-written members did (`a64/tests_target_derived.sysl`), and every bench and cmit test object
   is byte-identical. `materialize` stays in A64's selector until a shared pass asks for it.

After step 8, A64 stands at rung 3. Rungs 4–7 follow the allocator, the frame and the Mach-O writer as
`mir.md` plans them. The remaining hand-written A64 code consists of its rules, `materialize`, the
bitmask-immediate predicate and `frame`.

## Where EMIT matches LLVM, and why

- **Register units, MC-layer separation and target-neutral object writers** are LLVM's good designs.
  They are kept as they are (D36, D162).
- **Scheduling models** have LLVM's shape, because that shape is adequate. Making them optional is the
  improvement.
- **Branch relaxation** is a fixed point over sizes, as in LLVM's `MCAssembler`. There is no better
  algorithm for it worth the complexity.
- **A decision-tree decoder** is the standard algorithm. Deriving it from the encoding data, rather
  than from a second description, is the improvement.

## Prior art

| source | taken |
|---|---|
| GCC machine descriptions | RTL templates are semantics in the description. GCC put meaning beside the pattern, which LLVM's MC layer gave up. |
| Sail, ARM ASL | ISA semantics as checkable data. The vocabulary here is a small subset of it, built from IR operations. |
| Cranelift ISLE, Crocus, VeriISLE | rules checked against both semantics. VeriISLE found real bugs in production lowering rules. |
| Alive2 | refinement with poison and undefined behaviour as the correctness relation |
| MLIR, PDL | patterns as inspectable data keyed by op; the rule keys of D100 and D120 |
| LLVM TableGen | the bit-pattern encoding and the decoder emitter, kept, but from one source in the compiler's own language |
| LLVM CC TableGen, the SysV and AAPCS64 ABI documents | the CC actions; the aggregate primitives are the ABI documents' own algorithms |
| uops.info, `llvm-mca` | the shape and source of scheduling data |

## Open

- **Decided (Claude, 2026-12-16, D900):** how large a description folds at sysl compile time without
  slowing the build. Measured at step 3: none should. A module `val` of heap data is evaluated while
  compiling, at about 1.6 ms an entry, and computed again at startup, so a description is built at run
  time, once per thread.
- **Decided (Claude, 2026-12-25, D2677, D2678):** what of a description is built. The list of its forms is made at once and each
  form's description when something first asks for it: a compilation meets a few dozen of AArch64's 1,453. So
  nothing a compilation does walks every form. A target names in `derives` the variants whose forms give level-0
  rules, and only those are read for them; a test holds the list to what reading every form gives. The checks of the
  description (`verify_target`, the round trips) do read every form.
