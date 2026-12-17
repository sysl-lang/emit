# EMIT on Bitty8 and the 48K — a design survey

This page says what EMIT's target description and pipeline must express so that **Bitty8**
(`/Users/ed/dev/bitty8`, GitHub `edadma/bitty8`) and **the 48K** (`/Users/ed/dev/isa79`, GitHub
`edadma/isa79`) become EMIT targets **built as description data**, not written by hand as A64's member
was. Selection included: the fallback that A64 writes by hand is a shared selector in `backend/`, and
what it cannot cover is authored rules as data (D1510, D1511). It changes no code. The decisions are D990–D1009 in [`decisions.md`](decisions.md), and the
build plan at the end orders the work.

Both machines are the user's next targets, ahead of RISC-V. They test code generation for older
architectures, and the user will use them in a research project that deliberately starts from past
architectures. The standing priority holds here as everywhere: a principled foundation comes before
the speed of generated code. A target should perform well without its author writing optimisation
in target code.

The method: for each machine, list every fact a code generator must know. Then, for each fact, find
the field of the shared description (`backends.md`) that states it. Where no field fits, close the gap
**in the shared types**, never with a Bitty8 or 48K special case. Each gap below names the decision
that closes it.

## 1. The two machines

### Bitty8

An 8-bit machine with 16-bit addresses, "simpler and more regular than the 6502" (`docs/bitty8.md`).
Its toolchain is in sysl: `isa/` (the opcode table, the one source of truth), `asm/`, `ld/`, `ar/`,
`obj/`, `objdump/`, `emu/`, the C compiler `cc/` (`b8cc`), the runtime `rt/`, and yalibc as `libc/`.

| fact | Bitty8 |
|---|---|
| word, pointer | 8-bit data, 16-bit pointers and addresses; 64 KB flat, little-endian, memory-mapped I/O, **no zero page, no banking** |
| registers | `A`, `B` (8-bit), which together are `D` = A:B (16-bit; A is the high byte); `X`, `Y` (16-bit pointers); `SP`; `PC`; `F` |
| classes, as the code generator sees them | 8-bit data {A, B}; the only 16-bit ALU register {D}; address bases {X, Y} (plus SP for `[SP+o]`); 16-bit holders {D, X, Y} |
| flags | C (carry; **borrow** on subtract), Z (**sticky** on `ADC`/`SBC`: Z ← Z ∧ result = 0), V, N, I (interrupt enable, in F), H (half carry, read only by `DAA`). Loads set N, Z, V = 0 and **leave C**, so loads and stores sit inside a carry chain |
| 8-bit ALU | `LD ADD ADC SUB SBC AND OR XOR CMP` on `r` ∈ {A, B}, two-address (r is read and written), source in 7 modes: the other data register, `#n`, `[nn]`, `[X]`, `[X+o]`, `[Y+o]`, `[SP+o]`. No `SUB r, #n` (add the negation). `INC DEC NEG NOT SHL SHR ROL ROR`; `SAR` on A alone; `INC/DEC [SP+o]` in place |
| 16-bit ALU | on D only: `ADD D, s` (s = `#nn`, `[SP+o]`, `[X+o]`), `ADC D, [SP+o]`, `SUB D, s` (`[SP+o]`, `[X+o]`), `SBC D, s` (`#nn`, `[SP+o]`), `CMP D, s`, `NEG D`, `CLR D`, shifts and rotates **by one bit**. No 16-bit logic: `&`, `|`, `^` are byte pairs |
| pointer arithmetic | `ADD X, D`, `ADD X, X`, `ADD X, Y`, `ADD X/Y/SP, #nn`, `INC/DEC X/Y` (set Z only), `LEA X, [SP+o]`, `MOV` among D, X, Y, SP |
| missing | multiply, divide, shifts by a variable amount, any shift by more than one bit, 16-bit logic, unsigned `>` and `≤` conditions (compare the other way round), any floating point |
| addressing reach | `[SP+o]`: **unsigned** 0–255 (a byte below SP is never the program's); `[X+o]`, `[Y+o]`: signed −128…127; `[X]` only for 8-bit accesses |
| stack, call | grows down, SP at the last byte pushed; `CALL` pushes the return address, **no link register**; `PUSH`/`POP` of D, X, Y, F and `PUSH M` from memory |
| branches | `JR` and 12 `Jcc`, rel8; `JMP`/`CALL nn` absolute; `JMP X`/`CALL X` indirect |
| interrupts | IRQ, NMI, TRAP through vectors at the top of memory; entry pushes PC and F; `RETI` |
| timing | one cycle per instruction, whatever it is: cost = instruction count, size = bytes |
| C ABI (`docs/abi.md`, b8cc) | `int` 16 (or 32 with `-mint32`), `long` 32, `long long` 64, `double` 64 (or 32 with `-mdouble=32`), alignment 1 everywhere. Arguments all on the stack, right to left, at least 2 bytes each, **caller pops**. Results: D; `long`/`float` in X:D; `long long`, `double` and structs through a hidden pointer. Y callee-saved; A, B, X, F caller-saved. No frame pointer (Y becomes one only in a function with a VLA). `__interrupt` saves every register it uses and returns by `RETI` |
| runtime (`docs/runtime.md`) | `libb8rt.b8a`, in assembly: `__mul16 __div16 …` with a **register** convention (left D, right X, result D, clobbers A B X F); 32-bit helpers use the C convention; 64-bit and `double` helpers write their result **over the left operand on the stack**; soft float under libgcc's names with b8cc's own conventions |
| object format | `.b8o`/`.b8a`, 16-bit fields; relocations `ABS16`, `LO8`, `HI8`, `REL8`; `b8ld` makes a flat image with a memory map |
| oracle | `b8emu`, an in-process library (`Machine`, one `step` an instruction), hosted system calls through `TRAP` |

What b8cc had to do by hand is the list EMIT must get from data: hold every value in D and push
temporaries (no allocator); a peephole pass of 17 rules over an effect table read off §5 and §6 of the
ISA (`cc.md` § The peephole pass), each with a hand-written soundness argument; inline multiply and
divide by constants; 32- and 64-bit arithmetic as word chains whose carry crosses the loads and stores;
the reversed compare for unsigned `>`; generating each function twice to learn its frame size.

### The 48K

A 32-bit CPU for C and Unix that could have been built in 1979 (`docs/spec.md`, `docs/isa.md`). Its
toolchain (`isa/`, `asm/`, `ld/`, `ar/`, `obj/`, `objdump/`, `emu/`) is in sysl. **It has no C compiler
yet.** EMIT will be its first, so the C ABI it fixes is the machine's.

| fact | the 48K |
|---|---|
| word, pointer | 32-bit; 32-bit virtual, 24-bit physical; little-endian; halfwords aligned on 2, words on 4, a misaligned access faults |
| registers | r0–r15, interchangeable; **r0 reads 0** and, as the base of a load, store or `JALR`, means **the PC**; r14 the link register and r15 the stack pointer by convention only |
| flags | N Z C V in `STATUS`. ALU operations **and loads** set N and Z; add, subtract, compare, shift and rotate set C and V; C is the borrow on subtract; `ADDC`/`SUBC` leave **Z sticky** (the 68000's `ADDX`) |
| operations | three-address ALU, register and 17-bit signed immediate; `MUL MULH MULHU DIV DIVU REM REMU` (divide by zero **traps**); `SLT SLTU`; `CLZ`; rotates; `SEXT`/`ZEXT` of bytes and halves; bit fields `EXTU EXTS INS`; single bits `BTST BSET BCLR BCHG`; `CAS`, `SWAP` |
| addressing | `[rs + simm17]`; scaled index `[rs + rt*size]` for loads; post-increment `[rs]+` and pre-decrement `-[rs]` for loads and stores; PC-relative with base r0 (±64 KB), `ADDPC` beyond |
| encoding | 32-bit instructions, and **16-bit forms each expanding to exactly one 32-bit instruction**: two-address ALU (`rd ← rd op rs`), small immediates, `LW`/`SW` at `[r15 + 0…252]` and `[rs + 0…124]`, `[rs]+`, short `Bcc`, `J`, `DBNZ` back |
| control | `Bcc` (16 conditions, the 68000's), `DBNZ rd` (decrement and branch), `JAL`/`JALR`, **`CASE rs, bound`** with an inline table of halfword offsets |
| frames | `LINK rd, −n`/`UNLK rd`; `MOVEM` a register mask, with pre-decrement or post-increment, and **`MOVEM {…, pc}` restores and returns in one instruction** |
| missing | floating point (`COP` traps for a software emulator or a later chip) |
| timing | the bus is the bottleneck: one halfword per bus cycle, so **size is speed**. **Loop mode**: a taken backward `Bcc` or `DBNZ` whose loop fits the 12-halfword queue stops fetching, 1.6–2× faster |
| C ABI (`spec.md` § C ABI sketch) | r1–r4 arguments, r1 (and r2) results, r5–r8 temporaries, r9–r13 callee-saved (r13 the frame pointer when one is needed), r14 link, r15 stack, 4-byte aligned. `int`, `long`, pointers 32; `long long` 64 in register pairs; floats in software. Arguments past the fourth and variadic arguments on the stack; structs over 8 bytes returned through a hidden pointer. Only a sketch: D1003 completes it |
| system calls (`docs/abi.md`) | `SYSCALL` with the number in r1 and arguments in r2–r4, the answer in r1; `k48emu` serves them hosted at base 0x1000, page 0 unmapped |
| object format | `.k48o`/`.k48a`, 32-bit fields; relocations `ABS32`, `HI21`, `LO11`, `PCHI21`, `PCLO11`, `PCREL17`, `B21`; no 16-bit form ever carries a relocation |
| oracle | `k48emu`, an in-process library counting bus cycles |

The 48K is close to A64 in shape (many registers, three-address, flags, hardware multiply and divide).
Its new facts are the compressed encodings, loads that set flags, the PC as a base, `MOVEM`, `CASE`,
`DBNZ` and loop mode. Bitty8 differs from A64 in almost every row, which makes the pair a good test:
the 48K checks that the format is general, and Bitty8 checks that it bends.

## 2. Gaps in the description format, and how each closes

Each gap names what A64 never needed. Each is closed in the shared types (`backend/`, `legal/`), so
A64 gains it too and pays nothing for it.

### 2.1 Flags: units, and values that cross instructions

**What breaks.** `backends.md` states machine state whole: A64's `nzcv` is one 4-bit state (D932), and
a form `sets`, `reads` or `clobbers` it whole (D895). `mir.md` § SSA in MIR keeps flags out of
allocation: "a flags use in the same block as its def, with no flags-writing instruction between". That
is GCC's `cc0` and SelectionDAG's glue in miniature, and it fails on both machines:

- Bitty8's 32-bit add is `LD D, a0 / ADD D, b0 / ST r0, D / LD D, a1 / ADC D, b1 / ST r1, D`. Between
  the setter and the reader of C sit a store and a load, and the load **writes N and Z**. A whole-state
  rule calls that load a flags write and forbids the chain. b8cc's own peephole pass reasons per flag
  for exactly this reason.
- The 48K's loads set N and Z, so `LW r5, [r4] / BEQ` needs no compare. That only works if "this load
  sets Z" is visible to selection and not merely a clobber.
- Sticky Z (both machines) makes a multi-word equality `CMP D / SBC D / JZ`: `SBC` **reads** the Z
  that `CMP` set and writes a new one.

**Decision D991: state has units.** A state is declared with named one-bit **units**, as a register is
made of units (D162): Bitty8's `f` has units `c z v n i h`, the 48K's and A64's `nzcv` have `n z c
v`. Effects and semantics name a whole state or units of it (`sets nzcv.n nzcv.z`, `reads f.c`), and
every dependence is computed per unit. A64's descriptions are unchanged, since a whole-state effect
means every unit.

**Decision D992: flag state crosses instructions as SSA values.** In MIR each instruction defines and
uses its state units as **implicit operands**, derived from its effects. A unit's value is a virtual
register of a **state class** with exactly one register: the unit itself. The allocator treats it as
any class whose size is one. Two values of one unit may not both be live, and a clobber is a def of a
dead value. When a state value must survive an instruction that writes its unit, the allocator
**rematerialises its setter** (D276's recipe; a compare is pure) or, where the description fills
them, uses the roles `save_state` and `restore_state` (Bitty8's `PUSH F`/`POP F`). It never spills a
state value silently. The adjacency rule of `mir.md` and D118 is retired, since it is now a
consequence of liveness and not a rule of its own; the verifier checks liveness instead. **Spec
change, made with R4 (2026-12-17, D1180–D1185):** `mir.md` § SSA in MIR (the flags paragraph) and
`optimizer.md` § Selection is extraction ("selected as one fused rule, so the flags never appear as a
value") now say this. Fusion stays available, but as extraction's choice, not as a rule. As built, the
implicit operands are derived and never stored (D1180); a state like `sp` or `fpcr` is defined at a
function's entry (D1181); the roles save into a register value (D1183); and the allocator repairs
within a block, while a clobber across a block boundary is refused, not repaired (D1184).

Precedent: GCC removed `cc0` in GCC 12 because adjacency could not be scheduled around. LLVM models
EFLAGS as a physical register and repairs illegal copies afterwards (`X86FlagsCopyLowering`).
Cranelift removed its flag value types and now fuses every setter with its reader in lowering, which
works for A64 and x86 but cannot express Bitty8's chains. EMIT makes flags ordinary values with an
allocator that knows a class can have one register. That is the general form; the others are special
cases of it.

### 2.2 Accumulator and two-address machines

The constraints exist (`tied`, `fixed`, D133), and they are enough for **correctness**. Bitty8's
8-bit forms are two-address over a class of two (`ADD r, src`, r ∈ {A, B}, tied). Its 16-bit ALU is
`fixed(D)` and tied. The 48K's 16-bit forms are two-address. Note that `backends.md` § Small and odd
targets says `fixed(A)`: that is wrong, since either data register accumulates. D1007 corrects it.

What they do not give is **quality**: with D the only 16-bit accumulator, every operation isolates its
operands by copies into D (D133), and the machine has almost nowhere to put the copies. The fix is not
a better treatment of the accumulator. It is to see that on Bitty8 **the frame is the register file**
(`bitty8.md` §1: "the stack is as cheap to reach as a register file"): nearly every ALU form takes
`[SP+o]` as its source. §2.3 makes that a first-class allocation choice.

### 2.3 Memory operands as allocation locations

**Decision D994: location-polymorphic operands.** A use operand of a form may accept a set of
**locations**: a register of a class, a frame slot, an immediate. The description states this as a
**family** of forms that share one semantics and differ only in the location kind of one operand:
`ADD D, [SP+o]`, `ADD D, [X+o]`, `ADD D, #nn` for Bitty8; `add r, [m]` and `add r, r` for x86 later.
Selection emits the family on virtual registers. The allocator sees a use that accepts a slot as
needing **no reload** when its value is spilled, so on Bitty8 spilling costs only at uses that need a
register (a base, a `fixed(D)` operand). After allocation the concrete form is the family member keyed
by where the value ended up. The **fold table is derived** from the description: forms with equal
semantics up to an operand's location.

**Decided (Claude, 2026-12-17, D1450–D1456):** a family is stated as `family(form, operand, members)`. The
form is the one that reads the operand from a register. Each member's location is derived: it is the one
term of the member's semantics that stands for every read of the operand. Its shape and meaning are
checked against the form, and the fold table holds the members that read a frame object through a
frame-access twin. Two corrections to the paragraph above. Selection emits the family's *form*, which
stands for the family; immediate and memory members are already level-0 rules of their own, so only
the slot member is the allocator's choice (D1456). The Bitty8 family named above does not exist,
because no 16-bit form of Bitty8 takes a register source. Its families are the 8-bit `op r, s`, with
`op r, #n`, a frame twin, `[SP+o]`, `[X+o]`, `[Y+o]`, absolute and `[[X]]` (D1457).

This beats every precedent:

- LLVM folds spills into memory operands afterwards, through tables written by hand per target
  (`X86InstrFoldTables`, `foldMemoryOperandImpl`). Its allocator therefore prices spills as if they
  were not foldable.
- SDCC's ports and LLVM's AVR back end hold every temporary in registers or in pseudo instructions,
  then expand them after allocation (`AVRExpandPseudoInsts` is thousands of lines whose meaning no
  checker sees).
- LLVM-MOS makes 6502 zero-page bytes into "imaginary registers". It gets good code, but the trick is
  6502 C++ in the back end. D994 is the general form: a location the allocator may choose, priced by
  the forms that can read it.

### 2.4 Register units and pairs

Two kinds of "pair" appear, and they need different things:

- **Aliasing pairs.** Bitty8's D *is* A and B. This is the first class pair whose aliasing register
  numbers do not show, which is exactly the trigger D857 named for **register units**. **Decision
  D993:** units arrive with Bitty8. A, B, X and Y are units, and D is {A, B}. Classes are `r8` {A, B},
  `acc16` {D}, `ptr` {X, Y} and `r16` {D, X, Y}, with `lo`/`hi` sub-registers on D. Pressure is
  counted in units, as `mir.md` already specifies and `backend/target.sysl` defers ("a later revision
  of this trait").
- **Convention pairs.** Bitty8's `long` in X:D, the 48K's `long long` in r1:r2. These are **not**
  register classes. Legalisation has already split a wide integer into limbs (D97), so each limb is
  its own value, and the convention places a list of values in a list of registers (`Placed`, D894).
  No pair class is needed: this is the case where LLVM's AVR back end invents `DREGS` super-registers
  and pseudo instructions to expand later.

The 48K needs no units: its 16 registers are flat.

### 2.5 Multi-instruction idioms

Three kinds occur, and each is covered without a hook:

- **Sub-register composition.** Bitty8's 16-bit `and` is `AND A, hi / AND B, lo`. With D's
  sub-registers described, `and(D, s)` composes from two byte forms, and the derivation of §5 finds
  it.
- **Carry and flag chains.** `ADD D / ADC D` and `CMP D / SBC D / JZ`. With state units as values
  (D992), each form is a pure function of its inputs and its state units. The chain is a composition
  of forms, and extraction covers it piece by piece.
- **Sequences no derivation finds** (`DAA` arithmetic, a CRC step). A target author may write a rule
  with a multi-form template. It is checked like every other (D153).

### 2.6 Eight-bit arithmetic and the legal table

`LegalTable` has one list of register widths, and its widest is the limb. It assumes every operation
exists at every listed width, it names routines only for division, and it was written with A64's
"`i8` only at memory" (D101). **Decision D997:** the table gains an **availability row per operation
family**: the widths an instruction covers; above them, a routine (its name and its convention, a
named CC of the description); above that, an expansion. The families are `mul`, `div`/`rem`, shifts by
a variable, shifts by a constant, `clz`/`ctz`/`popcnt`, and each float operation. Bitty8's table:
registers `[8, 16]` (the limb is 16, so `i32` is two limbs and `i64` four); `i8` and `i16` legal
values; `mul` none, so `__mul16` (convention `b8rt16`) and `__mul32` (C convention); variable shifts
none, so `__shl16`…; constant shifts by one bit, so a constant shift is repeated, or a byte move plus
shifts, chosen by cost; division none, so `__div16`…. D101 becomes A64's row of the table, not a
rule of the pass.

**Built (D1200–D1216).** A row (`legal/…/table.sysl`) is the widths an instruction covers, the
routines by ascending width (a name per operation of the family and a convention's name), whether an
expansion covers the rest, and, for a shift by a constant, its steps. A width takes the narrowest
instruction or routine that holds it, an instruction on a tie, then the expansion, then nothing
(D1200). `table_errors` checks a table before it is read and names each breach, among them an unknown
convention (D1203). Legalisation is two steps: the types as before, the rows consulted wherever an
expansion would call a routine; then, only in a function holding one, each operation at a register
width the row has no instruction for, done on a wider register, by its routine, by steps, or by its
expansion (D1201). A64's output does not change. The tables are `bitty8_table()` (`b8/table.sysl`,
D1208), `k48_table()` (`k48/table.sysl`, D1209) and `aarch64_table()` (D1210). Bitty8's runtime needs a
fourth name: `__addsf3` and the other `float` helpers take *a* pushed first, the reverse of the C
order, so they are `b8rtf`, beside `b8rt16`, `b8rt64` (the in-place helpers) and `c` (D1208). A float
value is held in integer registers and its operations become calls: the softening step (R6, D1400–D1405).

### 2.7 Sixteen-bit pointers

The IR already takes the pointer width from the data layout (`ir.md`: `ptr`'s "width comes from the
target's data layout"), and the interpreter's addresses wrap as the machine's do (D940). **Decision
D1006:** nothing below the IR may assume a 64-bit pointer. The first Bitty8 item audits `legal/`,
`backend/` and `obj/` for it, with a test at `ptr` = 16 for every place that sizes a pointer. A `ptr`
is legal as `i16` on Bitty8; `size_t` is `i16`; an address computation wraps at 16 bits.

### 2.8 Short addressing, zero page and code models

Bitty8 has no zero page. Its short forms are `[SP+o]` (0–255) and `[X+o]` (±127). The 48K's are
`[r15 + 0…252]` in 16 bits and the ±64 KB PC-relative reach. Neither needs a new concept:

- **Frame reach** is the description's immediate ranges. **Decision D996** orders the frame by them
  (§4).
- **A zero page** (on a 6502-style target) is an address space, `ptr(1)`, whose globals the linker
  places in a section whose relocation kind writes one unsigned byte. Selection uses the short form
  because the IR's type says the address space. An overflow is a link error naming the symbol. This
  needs no Bitty8 work; it is recorded so that the format is known to fit.
- **Decision D1001:** the 48K gets **code models** as data. `small` (the default) reaches every global
  in one PC-relative instruction, and a link error names any that is out of reach. `medium` uses the
  `ADDPC` pair (`PCHI21`/`PCLO11`). This matches LLVM's code models, which is right: the choice is
  between object size and reach, and only the program's author knows the program's size. Linker
  relaxation (RISC-V's answer) waits for D161's revisit trigger.

### 2.9 Compressed encodings

The 48K's 16-bit forms are not new instructions: each **is** a 32-bit instruction with a shorter
encoding, valid only when its operands satisfy a guard (`rd = rs`; an immediate in a smaller range; a
base of r15). D155's `relaxes_to` links a short and a long *form*, which is right for branches (whose
reach depends on layout) and wrong here (where the choice depends only on operands). **Decision
D1000:** a form may have **several encodings, each with a guard** over its operands. The encoder
writes the shortest one whose guard holds; the decoder maps each one back to the same form, so its
semantics, syntax and rules are stated once. An encoding's size becomes a function of the operands,
which extraction reads as cost. The guards also give the allocator **compressibility hints** derived
from the data (prefer `rd = rs`; prefer a register a short form can name). LLVM's RISC-V back end
compresses after the fact and added allocation hints for compressible forms years later, by hand
(`getRegAllocationHints`). Here they come from the description.

### 2.10 Switches, loops and frames as data

- **Decision D1002:** `switch` lowering is shared code. It chooses among a compare chain, a binary
  search and a table by cost, and the table is a role described as data: the 48K's `CASE` (bounds
  check included, an inline table of signed halfword offsets relative to the instruction); Bitty8's
  absolute word table and `JMP X`; A64's `adr` plus `br`.
- `DBNZ` is a composition of `sub` and a branch on its result (§5). Loop mode is a fact for an optional
  CPU model (D160): a loop-buffer size, which prices a loop by whether its body fits. It is not a pass
  of its own.
- `LINK`, `UNLK`, `MOVEM`, Bitty8's `PUSH Y` and A64's `stp` pairs are **frame roles** (D996), so the
  generic frame covers all three and the `frame` hook stays at its default.

### 2.11 Instructions with no IR meaning

`DAA`, `EI`, `DI`, `HLT`, `TRAP` and `NOP` (Bitty8), and `SYSCALL`, `WAIT`, the system-register and
TLB forms (48K), have semantics (or the machine model's) but no IR operation they implement.
**Decision D1008:** they are described in full and marked `asm_only` (the dead-form check's
exemption), until the IR has target intrinsics. Then they become level-0 rules over those intrinsics,
with no other change.

## 3. Legalisation

| | Bitty8 | the 48K |
|---|---|---|
| registers, limb | 8 and 16; limb 16 | 32; limb 32 |
| `i64` | four 16-bit limbs, carry chains through D (§2.1) | two limbs, `ADDC`/`SUBC` |
| `i32` | two limbs | native |
| multiply | `__mul16` (registers), `__mul32` (C convention), `__mul64` (in place) | `MUL`, `MULH`, `MULHU` |
| divide | `__div16`… `__udiv64` from `libb8rt` | `DIV`…`REMU`; **the divide traps**, so a `poison`-mode division guards its divisor (`mir.md` § Selection) |
| shifts | one bit per instruction; variable by `__shl16`… | native |
| floats | `libb8rt`'s soft float, by `b8rtf` and `b8rt64`; `f32` alone under `double32` | the portable builtins (D1411), by `c` |
| `i1` | a condition, held in flag units | a condition |

**Decision D998: the runtime is chosen per target, and conventions are data.**

- **Bitty8 links `libb8rt` as it is.** Its helpers are tuned assembly and its conventions are
  documented. Each convention is a **named CC** of the description: `b8rt16` (left in D, right in X,
  result in D, clobbers A, B, X and F), the C convention for 32 bits, and for 64-bit and `double`
  helpers a result written **over the left operand's stack slot**. That last one needs one new CC
  action, `in_place(k)`, which is D157's stated revisit trigger. It is added to the primitives rather
  than spent through `classify_override`, since any target with a stack-based runtime convention
  (6502, Z80) has the same need.
- **The 48K gets EMIT's portable builtins.** They are C with compiler-rt's names and the C convention,
  compiled by cmit for any target without a runtime of its own: soft `float` and `double`, and wide
  multiply and divide where a target lacks them. They are checked against the IR interpreter's IEEE
  arithmetic, which is already exact (D366), at boundary values and on seeded random values whose
  exponents span the format (D1411; yalibc's float vectors check yalibc's formatting, not these
  routines, so they are not the oracle here). No third-party soft-float library is vendored; the oracle
  exists in-house.
- **The C library is yalibc** on both. Bitty8 has its port (`libc/arch/bitty8`). The 48K needs one
  (`errno`, `setjmp`/`longjmp`, the `SYSCALL` stubs), which is a cross-repository item.

## 4. Register allocation and the frame

**What the current allocator can do.** It is the decoupled SSA allocator (D31, D130–D140): MIN
spilling, then assignment on the dominator tree, with fixed and tied operands isolated by copies. On
the 48K it works as it does on A64: 11 allocatable registers, flat, no units.

**Where it falls short on Bitty8.**

1. One register per value and no units (`target.sysl`): D and A/B cannot be expressed. D993 fixes it.
2. Flags outside allocation: D992 fixes it.
3. Every `fixed(D)` operand costs two copies, and with three 16-bit registers in total the copies have
   nowhere to go. D994 (slots as locations) removes most of them, because the second operand of
   nearly every operation can stay in the frame.
4. The frame pass assumes a link register, a frame pointer and a **scratch register the allocator
   never hands out** (`x16` on A64). Bitty8 has no link register, and reserving one of its four
   registers as scratch would cost a quarter of the file.

**Decision D995: allocation is one cost problem with two solvers.** The problem is: choose, for every
value at every point, a location (register units, a frame slot, a state unit), minimising the
frequency-weighted cost of copies, spills, reloads and rematerialisations, under the description's
constraints. The decoupled SSA allocator stays the default solver (D31). For files of at most eight
allocatable units, an **exact solver** is built: dynamic programming over a tree decomposition of the
control-flow graph (Krause, *Optimal register allocation in polynomial time*, CC 2013; it is SDCC's
allocator for the Z80 and STM8). Structured programs have small treewidth (Thorup 1998), and with four
registers the states per bag are few. The exact solver is built first as a **yardstick**, measured
against the heuristic on Bitty8 and on small A64 functions, as the integer-programming extractor is
for extraction (D259). It is adopted wherever it wins within the compile-time contract. Both solvers
write the same allocation table and pass the same checker, so the choice between them is never a
correctness question.

Alternatives weighed: PBQP (Scholz and Eckstein 2002; an LLVM option) handles irregular files but is
heuristic once its reductions run out. Graph colouring with register-pair extensions is what AVR and
SDCC's older allocator did, and is beaten by both choices above. Treating Bitty8's frame as a huge
register file (LLVM-MOS) is D994 already, without the special case.

**Decision D996: the frame generalised.**

- `link_register` and `frame_pointer` become optional in the `Target` trait. A machine whose call
  pushes the return address says so, and the generic frame reads it.
- **No reserved scratch.** Before allocation, the frame pass bounds the frame's size (every slot,
  plus a slot per value that could spill). If the bound exceeds the shortest frame reach the
  description gives (255 on Bitty8), slot accesses beyond reach are made into address computations on
  virtual registers before allocation, so the allocator sees them. A64 keeps `x16`, since it has
  registers to spare. This replaces b8cc's "generate each function twice".
- **Slots are ordered by use**, weighted by frequency and by the bytes a short form saves, within the
  reach tiers derived from the immediate ranges (Bitty8 `[SP+0…255]`; the 48K `[r15+0…252]` in 16
  bits). The current order (alignment, then size, D165) is what a machine with one reach tier gets.
- **Saves and restores are roles:** `save_set(list)`, `restore_set(list)`, and optionally
  `restore_set_and_return(list)`, each with the largest list one form moves and any constraint on it.
  The 48K fills them with `MOVEM` (and `MOVEM {…, pc}`, which also returns) and `LINK`/`UNLK`;
  Bitty8 with `PUSH Y`/`POP Y`; A64 with `stp`/`ldp` pairs. The `frame` hook then stays at its
  default for both new targets.
- Interrupt handlers are a convention (`interrupt`: every register callee-saved, return by `RETI`),
  not code.

**Built (R7, 2026-12-17, D1350–D1363).** The shared pass is `backend/frame.sysl` (facts, order,
layout, the bound, the rewrite of frame twins) and `backend/frame_code.sysl` (tiers, stack-pointer
moves, the prologue and epilogue as role instances). A slot access on Bitty8 and the 48K is a *twin*
form naming a frame object (D1352), rewritten to `[SP+o]` or `[r15 + off]` within reach, or through an
address the bound made before allocation (D1359). Bitty8's frame is `PUSH`es, `ADD SP, #nn` and their
mirror; the 48K's is one `MOVEM` with `r14`, `ADDI r15`, and a `MOVEM {…, pc}` that returns, or `LINK`
when the function moves `r15` (D1360). The tiers are read from the encodings (D1354): the 48K's word
access has two bytes to 124 from any base, two to 252 from `r15`, and four to 65535; Bitty8 has one
tier, 255. A64's hook keeps only the address rewrite its undescribed forms need (D1358), and its output
is unchanged byte for byte. One difference from the bullet above: Bitty8's saves push whichever
registers the convention keeps (`Y`, and `X` where a convention keeps it), one `PUSH` each.

## 5. Selection by extraction on these machines

The foundation audit's items 1, 11 and 12 (`foundation.md` § Ranked follow-up items) build proved
rules, selection by extraction and costs from the description. This section says what those give
Bitty8 and the 48K, and what each needs that A64 did not.

**Decision D999: what derivation gives, and what an author still writes.**

- **Level 0 (inversion) extends to multi-output forms.** With state units as values (D992), Bitty8's
  `ADC D, [SP+o]` is a pure function of (D, the word, C) giving (D, C, Z, N, V). D262 requires "one
  register write of a pure expression"; that becomes "every write a pure expression", and the form
  covers a **tuple** of e-classes. A result nobody reads costs nothing. That gives every ALU form of
  both machines, every load and store addressing mode, the 48K's `EXTU`/`EXTS`/`INS`, `CLZ`,
  `MULH`/`MULHU` (the high half of a double-width product, which the IR writes directly), the
  bit-number forms (`BSET` is `or(x, shl(1, n))`), and its post-increment and pre-decrement loads
  (two results: the value and the moved base). A64's write-back forms gain the same.
- **Level 1 (composition) becomes a bounded search against a catalogue, not symbolic simplification.**
  D262 says "substitute and simplify with the mid-end's rules". But `JLT` after `CMP D` means
  `N ≠ V` of `D − s`, and no simplifier turns that into `slt` without a rule written for the purpose.
  Instead, the catalogue is finite: every key of the legal table, every comparison predicate at each
  legal width, and branch on each. For each catalogue entry the search enumerates compositions of two
  or three forms by their data dependences (setter and reader, load and use, two byte forms over a
  pair's sub-registers, a chain through a state unit). It keeps the ones equal to the entry, judged by
  evaluation: exhaustively at 8 bits, at the boundary tier at 16 and 32. Then it proves the survivors
  by the solver tier (D347). This finds Bitty8's reversed unsigned compare (`ugt a, b` as `CMP b, a /
  JC`), its byte-pair logic, its sticky-Z multi-word equality, the 48K's flag-free test after a load
  (`LW / BEQ`), and `DBNZ` (`sub x, 1` then a branch on its result). The search runs when the target is
  tested, never when a user compiles, and its output is a checked-in rule table that CI regenerates
  and compares (as level 3's is).
- **Level 2 (parameterised idioms) is target-independent, as D262 says.** Multiplication by a
  constant as shifts and adds and division by a constant are the same theorems. On Bitty8 they are
  priced by its costs, so b8cc's hand-written `§ Multiplication by a constant` and `§ Division by a
  constant` come for free. A constant shift on a one-bit shifter is repeated shifts, or a byte move
  plus shifts, both found by level 0 and chosen by cost.
- **What an author still writes**, the named exceptions: the `materialize` hook where the default
  constant load is not the best (the 48K's `LUI`/`ORI` split; Bitty8 needs none, as `LD p, #nn` loads
  any 16-bit constant); the frame roles, the jump-table role and the state save and restore roles; the
  CCs, including the runtime's; idiom rules for sequences no search of length three finds (D999 lists
  none yet for either machine); and the `asm_only` marks.

The foundation audit's item 20 calls Bitty8 the test of "good on arrival". The measure is: the share
of selection rules derived, and code size and instruction counts against b8cc on its seven `bench/`
programs. b8cc is the right yardstick, since it is the only other compiler for the machine. Its
instruction counts are its own published numbers.

## 6. Objects, linking and running

**Decision D1004: EMIT's own format for both, one linker, foreign formats as imports.** The direction
the user set is one set of tools for every target (`toolchain.md`, D560–D561). Both machines' relocations
fit D565's six formulas with no new one, which confirms that design:

| target | kind | formula | bytes | scale | bits | check | fields (value → patched) |
|---|---|---|---|---|---|---|---|
| Bitty8 | `abs16` | abs | 2 | 0 | 16 | none | 0–15 → 0 |
| Bitty8 | `lo8` | abs | 1 | 0 | 16 | none | 0–7 → 0 |
| Bitty8 | `hi8` | abs | 1 | 0 | 16 | none | 8–15 → 0 |
| Bitty8 | `rel8` | pcrel (addend −1) | 1 | 0 | 8 | signed | 0–7 → 0 |
| 48K | `abs32` | abs | 4 | 0 | 32 | none | 0–31 → 0 |
| 48K | `hi21` | abs | 4 | 0 | 32 | none | 11–31 → 11 |
| 48K | `lo11` | abs | 4 | 0 | 32 | none | 0–10 → 15 |
| 48K | `pchi21` | pcrel | 4 | 0 | 32 | none | 11–31 → 11 |
| 48K | `pclo11` | pcrel | 4 | 0 | 32 | none | 0–10 → 15 |
| 48K | `pcrel17` | pcrel | 4 | 0 | 17 | signed | 0–16 → 15 |
| 48K | `b21` | pcrel, branch | 4 | 1 | 21 | signed | 0–20 → 11 |

(`lo11` and `pclo11` rely on both projects' rule that a relocated field holds zeros in the file, so the
immediate's bits above 10 stay zero. `k48ld` clears bits 15–31 before writing; EMIT writes only bits
15–25. The two give the same word for every file that keeps that rule.)

**Decided (Claude, 2026-12-17, D1132, D1133):** REL8's offset from the next byte is a bias on the addend,
which a `SmallReloc` carries (D1133). Every value wraps at the address width before its range is
checked, as both machines' program counters do (D1132). Built in `obj/small.sysl` and held byte for byte
to `b8ld` and `k48ld` (`toolchain.md` § Flat images).

- `emit-ld` gains **flat-image output**: a base address, an entry symbol, a memory map, and a `.map`
  and `.sym` beside the image. The `.sym` is as `b8ld` and `k48ld` write it; the `.map` is `k48ld`'s,
  at the address width, for both machines (D1137). It gains **archives** (D561 waited for the first
  library; `libb8rt` and yalibc are it).
- `obj/` gains **readers** for `.b8o`/`.b8a` and `.k48o`/`.k48a` into the shared object model, so the
  projects' runtimes and libraries link as they are built today, and **writers** for the same formats.
  The writers are an oracle: the same program linked by `emit-ld` and by `b8ld`/`k48ld` must give a
  byte-identical image.
- Rejected: writing only each project's format. That would leave two toolchains per target and
  abandon D560's direction. Writing only EMIT's: then every runtime and library would be rebuilt
  before the first program could run.

**Decision D1005: oracles for each rung.**

| rung (D163) | oracle |
|---|---|
| 2, encoding | each project's assembler as a library (`asm/`): the derived printer writes the project's own syntax (a dialect, D890), and every form at its operand boundaries is assembled and compared byte for byte with EMIT's encoder. The results are **recorded** as expected values, so the suite never needs the project to run |
| 3, selection | the derived MIR interpreter (D935) against the IR interpreter, exhaustively at 8 bits, which on Bitty8 covers every native operation |
| 6, running | the project's emulator (`b8emu`, `k48emu`) as the machine's definition, hosted, with its system calls; and EMIT's simulator derived from the description, which must agree with it |
| 7, conformance | the shared suite through the IR interpreter, the derived simulator and the emulator: the same output and exit status on all three |

**Built (2026-12-17, D1550–D1557):** the shared suite, the member `conform/` (`backends.md § The
conformance suite`), green on A64's interpreter and native paths at -O0, -O1 and -O2 but for A64's two
listed gaps. Its corpus is written for these machines: `putchar` and a status alone, no assumption
about the width of `int`, and a `// needs:` line where a program needs 64-bit integers, floats,
`double`, varargs or integers wider than 64 bits. R9 and R11 each add a runner member whose `Machine`
lists the target's C, its features and two `RunPath`s, the derived simulator and the emulator.

**Built (2026-12-17, D1490–D1501):** rung 2 now covers functions as well as forms. Hand-built final
MIR (straight-line code, a loop, branches at their reach on both sides and one past it, calls and
references to globals) is assembled by the shared function assembler (`backend/asm.sysl`), written as
`.b8o`/`.k48o`, and linked by `emit-ld`. The images match what `b8as` + `b8ld` and `k48as` + `k48ld` make
of the same function byte for byte. `tools/b8-asm-oracle` and `tools/k48-asm-oracle` recorded those
images, so the suite does not run either project. Rung 6 needs nothing further from the assembler. What
`b8run/` and `k48run/` will run is this output: R9 and R11 take it as built.

The emulators enter EMIT as dependencies of a **runner member per target** (`b8run/`, `k48run/`), so
that no other member depends on a repository outside the org. The derived simulator needs each
platform's system calls, which are a small per-platform table (Bitty8's `TRAP` services, the 48K's
`SYSCALL` numbers), data beside the CC.

## 7. Calling conventions

**Decision D1003.**

- **Bitty8: b8cc's ABI, exactly** (`docs/abi.md`), so that EMIT's code links with the yalibc and
  `libb8rt` that b8cc builds, and each compiler's objects link with the other's. `-mint32` and
  `-mdouble=32` are `abi` features (D159), and the layout follows them. The CC is a rule list: every
  argument on the stack, right to left, rounded up to 2 bytes, the caller pops, results in D, then
  X:D, then a hidden pointer. The ABI-mixing guard symbols (`__b8_abi_int32`, `__b8_abi_double32`) are
  imported as b8cc imports them.
- **The 48K: the sketch, completed.** Alignment: 4 for every type of 4 bytes or more (the machine has
  no 8-byte access, and the m68k and i386 System V chose the same). Arguments: r1–r4 in order, an
  8-byte scalar in the next **two** registers if both remain, else on the stack; a struct of up to 8
  bytes in up to two registers if they remain, else on the stack, never split; a larger struct by
  copy on the stack. Variadic arguments always on the stack (Apple's ARM64 rule, which Bitty8 also
  follows), so `va_list` is a pointer. Results: r1, or r1:r2 for 8 bytes and small structs; a larger
  one through a hidden pointer in r1. Callee-saved r9–r13 and r15; r13 is the frame pointer only when
  the function needs one. `char` unsigned. This is EMIT's proposal to the isa79 project, recorded
  here. EMIT does not edit isa79's spec.

## 8. Corrections to the spec

**Decision D1007.** `backends.md` § Small and odd targets was written before this survey, and its
table is wrong in four places. The page is changed by the first Bitty8 item, which owns that page:

1. "Arithmetic only at 8 bits": Bitty8 has 16-bit add, subtract, compare, negate and shift on D.
2. "`fixed(A)`": either data register accumulates. The 16-bit accumulator is D.
3. "The allocator already honours both" (tied and fixed): it does, but with one register per value
   and no units, so not for Bitty8's D (D993).
4. "the flat image of D37": D37 is superseded by D560. The flat image is `emit-ld`'s (D1004).

Other spec changes made here: the flags paragraph of `mir.md` and the fused-flag sentence of
`optimizer.md` (D992); level 1 of D262 (D999); `relaxes_to` is for layout-dependent choices only
(D1000); D101 becomes A64's row of a per-family table (D997); D165's slot order (D996); D31's "only
allocator" becomes "the default solver" (D995).

## 9. The build plan

**Decision D990: the order.** Both machines' **descriptions** come first, through rungs 1–3. Those
rungs need no allocator and no running, and doing both at once proves that the format does not fit
only A64, which is the point of this survey. Then **the 48K runs first.** Its allocator and frame need
almost nothing new, so it reaches rung 7 and becomes the first target to run C through a description
EMIT did not grow up with. **Bitty8 runs after** the allocator items (D992–D996) it alone needs. It is
then the test of "good on arrival" (foundation item 20). This revisits D8 ("Bitty8 second"), whose
reason (an emulator exists, widths are exposed early) holds for both machines. The 48K's need for a
C compiler and the cost gap between the two decide the order.

**Decision D1009: what D163's steps 5–8 must include**, so that these targets are cheap afterwards.
Each of these is a requirement on an existing item, not a new item:

- **step 5 / foundation item 1 (prove the rules):** the check runs over multi-output forms and state
  units, so it does not have to be rewritten when D992 lands;
- **step 6 (encodings, decoder, parser):** guarded alternative encodings (D1000) and dialects (D890),
  designed in from the start;
- **step 7 (the CC as data):** named conventions per callee (`b8rt16`), the `in_place(k)` action, and
  `Placed` lists for limbs; **done (D1270–D1284):** a target lists named conventions, a legal table's
  resolve against them, `in_place(k)` writes over an argument's registers or widened slot, a wide value
  is `PsLimbs`; Bitty8's `c`, `b8rt16`, `b8rt64`, `b8rtf` (`b8/abi.sysl`) and the 48K's `c`
  (`k48/abi.sysl`) are described and tested, and lowering calls on them is R6;
- **step 8 / foundation item 16 (description-first register file and roles):** register units and
  sub-registers (D993), optional link register and frame pointer, the frame roles (D996), the
  jump-table role (D1002), and the state save and restore roles. **Done (2026-12-17, D1220–D1227):**
  each is data in `TargetDesc` checked by `verify_target`, and Bitty8 and the 48K fill their register
  names, copies, jump, calls, frame sets, jump table and frame facts (`b8/describe.sysl`,
  `k48/describe.sysl`). Their spill and reload roles came with R7's frame twins (D1352, D1361); they
  still do not allocate (D1224) until their selection and allocation exist;
- **foundation item 7 (the shared pipeline):** a target supplies its legal table from its own member,
  in the per-family shape of D997;
- **foundation items 11 and 12 (extraction, costs):** the cost of a form is its size as a function of
  its operands (D1000), and level 1 is the catalogue search (D999).

**The items**, each one agent's bounded deliverable, in order. Items marked *(shared)* change shared
members and are tested on A64 and the toy target before either new target uses them.

| # | item | needs | closes |
|---|---|---|---|
| R1 | **Done (2026-12-16, D1050–D1063).** **48K description, rung 1–2**: a member `k48/` with the forms' operands, syntax (the project's dialect), guarded encodings (D1000, built here, *shared*), semantics, register file and states with units (D991, *shared*); checked byte for byte against `k48as` and recorded | desc-sem (step 4), step 6's decoder shape | D991, D1000 |
| R2 | **Done (2026-12-16, D1070–D1081).** **Bitty8 description, rung 1–2**: a member `b8/` likewise, with register units and sub-registers (D993, *shared*); checked against `b8as`; the pointer-width audit (D1006); the `backends.md` corrections (D1007) | R1's shared parts | D993, D1006, D1007 |
| R3 | **Done (2026-12-17, D1200–D1216).** **Legal table per family** (D997, *shared*): availability rows, routines with named CCs; A64's table moved to `a64/` (foundation item 7); the 48K's and Bitty8's tables; `i8`/`i16` legal values | foundation item 7 | D997 |
| R4 | **Done (2026-12-17, D1180–D1185).** **Flags as SSA values** (D992, *shared*): implicit state operands derived from effects, state classes of one register, rematerialisation and the state roles, the verifier's liveness rule in place of adjacency; A64 stays green, its objects byte for byte as before; Bitty8's and the 48K's operands derived and tested; the toy of `backend/tests_state.sysl` runs a carry across a load, a recomputed carry and a saved `z` | foundation item 1 | D992 |
| R5 | **Done (2026-12-17, D1320–D1333).** **The rules of rung 3 for both** (the selector that uses them and the run that completes rung 3 are R10b for Bitty8; the 48K's come with R9): level-0 inversion over multi-output forms and the level-1 catalogue search (D999, *shared*), on the extraction of foundation item 11; legal coverage for both tables. Each description names its `int_classes` and its immediate `preds` for level 0 to reach it (D1296, D1297). Built: level 0 over several writes and over flag-setting forms (D1320), one rule model for both levels (D1321), tuples (D1322), the catalogue (D1328) and its search (D1329, D1330), checked-in tables `b8/level1.sysl` (32 rules) and `k48/level1.sysl` (20) held to a fresh search, every rule proved by z3 (D1332), coverage of every legal key — Bitty8 47 of 72 derived, 25 authored with reasons; the 48K 35 of 46, 11 authored (D1331). Neither description needed a predicate; both name their classes | R3, R4, foundation items 6 and 11 | D999 |
| R6 | **Done (2026-12-17, D1400–D1411).** **Conventions and the runtime** (D998, D1003, *shared* CC primitives): `in_place(k)`, named callee conventions, Bitty8's ABI and its `-mint32`/`-mdouble=32` features, the 48K's ABI; EMIT's portable builtins (soft float first), checked against the IR interpreter. Built: the softening step in `legalise()` — a float of a soft format is its bits in integer limbs, arithmetic and conversions become routine calls, comparisons a routine plus a test chosen by searching the routines' answers (D1400–D1405); calls lowered once over the description from their value signature, through each named convention, to MIR with fixed registers, outgoing stack stores and hidden-result slots (D1406–D1409); features as groups, Bitty8's `int16`/`int32` and `double64`/`double32` as `abi` parameters of one description, all four combinations checked from C (D1410); the `builtins` member — soft `float`/`double` and 64-bit division in C, compiled by cmit and checked against the interpreter, every routine exact (D1411) | step 7 | D998, D1003 |
| R7 | **Done (2026-12-17, D1350–D1363).** **The frame generalised** (D996, *shared*): optional link register and frame pointer, frame roles, reach tiers, the pre-allocation frame bound; the 48K's frame from `MOVEM`/`LINK`; A64's `stp` pairing moved to the roles | foundation item 16 | D996 |
| R8 | **Done (2026-12-17, D1130–D1139).** **Objects and the linker** (D1004): the relocation tables above, flat-image output and archives in `emit-ld`, readers and writers for `.b8o`/`.b8a`/`.k48o`/`.k48a`, the byte-identical-image test | — (parallel to R5–R7) | D1004 |
| R9 | **The 48K runs, rungs 4–7**: allocation (unchanged allocator), the switch lowering with the `CASE` role (D1002, *shared*), code models (D1001), `k48run/` with `k48emu`, the conformance suite on three paths | R5–R8; a yalibc port for the 48K (cross-repository, reported to its owner) | D1001, D1002, D1005 |
| R10 | **Done (2026-12-17, D1450–D1459).** **Location-polymorphic operands** (D994, *shared*): form families, the derived fold table, spill cost per use; measured on A64 (no change expected) and on Bitty8's selection. Built: `family(form, operand, members)` in the description (D1450); each member's location derived by term identity — an immediate, a frame object, memory (D1451); its shape (D1452) and its meaning run against its form, through the spill role for a frame object, in `verify_target` (D1453); the fold table derived from members that are frame-access twins (D1454); the spiller pricing a spill by the reads that still need a register, folding a reload into its use (D1455). Bitty8: 18 families, 124 members, 18 fold rows; 51 of the 104 steps of its 57 derived rules are family forms. The 48K: 10 families of immediates; A64: 8 of shift amounts; neither folds, and A64's objects are byte for byte as before. The toy of `backend/tests_family.sysl` folds a spill into `adds` with no reload | R5 | D994 |
| R10b | **Done (2026-12-17, D1510–D1523).** **Bitty8 selects, rung 3** (*shared* selector): a description-driven target's fallback is a shared selector in `backend/` with no per-target code (D1510), and the keys derivation leaves open are authored rules — level-1 lines, checked exhaustively at 8 bits and at the boundaries above, and proved by z3 (D1511). Built: the selection roles `arg`, `ret`, `call`, `address`, `parts`, `join`, each with a shape check (D1512); the level read from the description (D1513); classes by width (D1514); memory and constant forms read from the semantics (D1515); one MIR printer (D1517); every source place kept through selection, fused where an operation folds into another's instruction (D1522); a pure operation waits for its one use, so a derived pattern covering several operations is used (D1523). Bitty8 has 19 authored rules, and every one of its 72 legal keys is covered: 15 derived at level 0, 32 by the level-1 table, 19 authored and 6 by the shared selector, none refused. Its selected MIR runs as the forms' semantics against the IR interpreter, exhaustively at 8 bits, over arithmetic, comparisons as values and as branches, `select`, shifts and widths, memory and a loop (D1518). A64 is not moved, and its objects are byte for byte as before | R5, R6, R10 | D1510 |
| R11 | **Rungs 4 and 5 done (2026-12-17, D1570–D1580); rungs 6 and 7 wait on sysl (D1580).** Built: the frame pass gives its own stack-pointer and register operands their values (D1570); a register file made of others is allocated a block at a time by units, with groups where state binds operations and same-class copies deleted first (D1571–D1574); Bitty8 `allocates`; an argument, a join and a part write no bytes (D1575); the selector's call and address are symbol twins (D1576); Bitty8's frame hook (D1577); `cmit --target bitty8 --sysroot` links a flat image through `emit-ld` (D1578) against b8cc's sysroot (D1579). A64's output over 42 programs at -O0, -O1 and -O2 is byte for byte as before. Open: `b8run/`, conformance on `b8emu`, the derived simulator's agreement, foundation item 20. **Bitty8 runs, rungs 4–7**: units in the allocator's pressure count, the frame on Bitty8, `b8run/` with `b8emu`, the conformance suite; then the measure of foundation item 20 against b8cc's `bench/` | R6–R10, R10b | D1005 |
| R12 | **The exact allocator as a yardstick** (D995): the tree-decomposition solver beside the decoupled one, compared on Bitty8 and on small A64 functions, its numbers in `bench.md`; adopted where it wins | R11 | D995 |
| R13 | **Instructions with no IR meaning** (D1008): target intrinsics in the IR, when the first one is wanted | — | D1008 |

**R1 is done (Claude, 2026-12-16, D1050–D1063).** The member `k48/` describes the 48K in 159 forms
and 226 encodings (67 of them 16-bit):
- operands over three classes of one bank (`gpr`, `nz` without r0, `frame` without r0 and r15);
- templates in `k48as`'s text;
- the register file with r0 as its zero register;
- `nzcv` with units `c v z n`;
- semantics for every form, in full or handed to the model (D1061);
- base-pc forms as twins (D1059).

It passes `verify_target`, semantics included (rung 1). Rung 2 is a 2313-row table that
`tools/k48-oracle` writes with `isa79`'s own assembler. Each row is checked to disassemble back to
its text. The tests require every row to print, encode and decode exactly, and every encoding of every
form to have a row (D1062). `k48as` and the description agree on every row, and no disagreement with
`isa.md` was found. The shared parts R1 built are:
- encodings of 1 to 8 bytes, several to a form, each guarded (D1050, D1051);
- field parts with scale, complement and bias (D1052);
- the generic encoder, and a linear reference decoder in place of the decision tree (D1053);
- state units (D1057);
- the address width (D1054) and the zero register (D1055);
- `pc`, `next` and `jump` (D1056);
- target printer formats and `HEX` (D1058).

Two relations between operands, a bit field inside the word and a MOVEM load not listing its base,
are left to the member until a rule can emit them (D1060).

**R2 is done (Claude, 2026-12-16, D1070–D1081).** The member `b8/` describes Bitty8 in 162 forms, one
encoding each, covering all 256 opcodes:
- one bank of A, B, D, X and Y, D made of A (`hi`) and B (`lo`); eight classes (D1074);
- the flags as state `f` with units `c z v n i h`, and SP as state `sp` (D1073);
- templates in `b8as`'s text, with the printer formats `hex2`, `hex4` and `sign` (D1077);
- semantics for every form but `HLT` and `TRAP`, which are the model's (D1079).

It passes `verify_target`, semantics included (rung 1). Rung 2 is a 916-row table that
`tools/b8-oracle` writes with `b8as`'s library, each row checked to disassemble back to its text, held
by the same tests as the 48K's. Beyond rung 2, the oracle runs every case one step in `b8emu` from
three start states, and the description's semantics leave the same registers, flags, PC and memory in
all 2742 runs (D1078). The shared parts R2 built are:
- register parts, units, aliasing and per-unit dependence (D1070);
- a register field held less a bias (D1071);
- operands implied by a class of one register (D1072).

The pointer-width audit (D1080) fixed a limb-constant bug in `legal/` and left the frame's 8-byte save
slots to R7. `ld/`'s executable path is Mach-O's and stays 64-bit; the small machines link through
R8's flat image instead (D1132, D1136). `backends.md` § Small and odd targets is
corrected (D1007, D1081).

R1 and R2 can run in parallel. R8 can run beside R3–R7. Nothing in R1–R8 waits for an allocator
change, so both machines are checked for correctness of encoding and selection before either runs a
program, which is the property D163's ladder was built for.

## 10. What LLVM's small targets and SDCC got wrong, and what EMIT does instead

| precedent | the problem | EMIT |
|---|---|---|
| LLVM AVR: 16-bit operations as pseudo instructions on `DREGS` pairs, expanded after allocation in thousands of lines of C++ | the expansion's meaning is invisible to every check and to optimisation; carry-chain and pair bugs recur | units and sub-registers (D993); multi-form idioms composed from forms with semantics, checked (D999) |
| GCC's `cc0`; SelectionDAG glue; Cranelift's fused flag lowering | flags must stay adjacent to their reader, which cannot express a carry kept across a load and store | flag units as SSA values, allocated with one register per unit (D991, D992) |
| LLVM's memory-operand folding (`X86InstrFoldTables`, `foldMemoryOperand`) | a hand-written table per target, applied after allocation, so the allocator prices spills as unfoldable | location-polymorphic operands with a derived fold table, seen by the spiller (D994) |
| LLVM MSP430 and AVR: shifts and runtime-helper conventions lowered by custom C++ | each target re-implements the same choices | per-family availability rows and named callee conventions (D997, D998) |
| SDCC: hand-written code generators per port; textual peephole rules with no semantic check | miscompiles in peepholes are found by users | rules derived and proved from the description; peepholes checked like selection (D153) |
| SDCC's optimal allocator (Krause) | good, and kept as the model for D995's exact solver | one cost problem, two solvers, one checker (D995) |
| LLVM-MOS: zero page as "imaginary registers" | good code through a 6502-specific trick in C++ | slots as locations in general (D994); a zero page as an address space and a relocation range (§2.8) |
| LLVM RISC-V: compression after allocation, hints added later by hand | the allocator ignored code size for years | guarded encodings, with the hints derived (D1000) |

## Decisions

D990–D1009 and D1050–D1063, in [`decisions.md`](decisions.md).
