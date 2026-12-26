# EMIT's own toolchain — object format, linker, dumper

EMIT compiles to object files in two formats: the **platform's** (Mach-O today, linked by `clang`, the
default) and **its own** (this page), linked by **its own linker** into a native executable. The goal it
serves is a C compiler with no dependency outside sysl from front to back; the system path stays
beside it, and the default, until EMIT's path does everything the system's does.

**Decided (Claude, 2026-12-12, D560):** EMIT has its own relocatable format, linker and dumper, as an
option beside the system path. This supersedes D37 ("no general linker").

## The tools

One workspace member per tool, as in bitty8 and isa79, each a library with its commands in `bin/`,
and each working for every target the format describes (D561):

| member | module | commands | what |
|---|---|---|---|
| `obj/` | `org.emitcode.obj` | — | the object model, the Mach-O writer, the EMIT format (writer, reader, verifier), the small machines' formats and archives, and the relocation engine |
| `ld/` | `org.emitcode.ld` | `emit-ld` | the linker: EMIT objects to a macOS/arm64 executable, or a small machine's objects and archives to a flat image |
| `objdump/` | `org.emitcode.objdump` | `emit-objdump`, `emit-nm`, `emit-size` | the dumper |

There is no archiver command yet. A macOS program links libSystem alone, and that is a dylib (D561). The small machines' archives are read and written by `obj/` and searched by `emit-ld` (§ Flat images).
`cmit` reaches both through two options (D572): `--obj=emit` writes EMIT objects, `--ld=emit` links
through `emit-ld`'s library (and implies `--obj=emit`).

**Decided (Claude, 2026-12-12, D561):** the format lives in `obj/`, beside the Mach-O writer, because
both read one object model (D179); the linker and the dumper are members of their own; an archiver
waits for the first library EMIT builds.

## The object format

An EMIT object is a **header and a directory of tables**. Every table is an array of fixed-size
records (or a blob) at an 8-aligned offset, so a reader can use a mapped file in place with no
parsing pass; every number is little-endian. A file is self-describing: it carries its target's
relocation kinds and the code the linker synthesises for it (§ The target block).

**Decided (Claude, 2026-12-12, D562):** a header and a directory of typed, fixed-record tables,
8-aligned, with a PNG-style magic, a major version, critical and ancillary table tags, and a record
size per table.

### Header (64 bytes)

| offset | field | value |
|---|---|---|
| 0 | magic | `89 45 4D 4F 0D 0A 1A 0A` (`\x89EMO\r\n\x1a\n`) |
| 8 | u16 version | `1`; a reader refuses any other |
| 10 | u16 header size | `64` |
| 12 | u32 flags | `0`; a reader refuses a bit it does not know |
| 16 | u32 table count | the directory's entries |
| 20 | u32 reserved | `0` |
| 24 | u64 directory offset | where the directory starts (8-aligned) |
| 32 | u64 file size | the whole file's size |
| 40 | 24 bytes reserved | zeros |

The magic catches a file carried through a text transformation (CR/LF, a lost high bit, a DOS EOF),
as PNG's does. The version is a **major** version: a reader refuses a file of a version it does not
know. Growth that old readers may ignore goes in new ancillary tables or longer records, never in a
version bump.

### Directory

Per table, 24 bytes: u32 tag, u32 record size, u64 offset, u64 count (records, or bytes for a blob).
A tag with its high bit set is **ancillary**: a reader that does not know it skips it (debug
information will be one). Any other unknown tag is refused. A record size larger than a reader knows
is accepted, and the reader reads the prefix it knows; a smaller one is refused. Each critical tag
appears at most once; a table's bytes lie inside the file, at an 8-aligned offset, and no two tables
overlap.

| tag | table | record |
|---|---|---|
| 1 | strings | blob: NUL-terminated names; offset 0 is the empty name |
| 2 | data | blob: every section's bytes, each 16-aligned |
| 3 | sections | 32 bytes |
| 4 | symbols | 32 bytes |
| 5 | relocations | 24 bytes |
| 6 | target | 32 bytes, one record |
| 7 | relocation kinds | 32 bytes |
| 8 | templates | 48 bytes |

Every one of tags 1–8 is present, even empty.

### Sections (32 bytes)

| offset | field |
|---|---|
| 0 | u8 kind: 0 text, 1 const, 2 const.rel, 3 cstring, 4 data, 5 zero, 6 tdata, 7 tzero (D618), 8 init (D2519) |
| 1 | u8 alignment, log₂ of bytes, at most 28 (D79's limit) |
| 2 | u16 flags, 0 |
| 4 | u32 name (strings offset): the kind's name, or a named section's (D834) |
| 8 | u64 data offset: into the data blob, 0 for a zero section |
| 16 | u64 size in bytes |
| 24 | u32 first relocation |
| 28 | u32 relocation count |

A section's relocations are a contiguous run of the relocation table, in ascending offset. A zero
section has no bytes in the data blob and no relocations. A kind's own section appears at most once
per object (D180). A section may be empty.

**A named section** (D834) is one a producer placed globals in by name: its name field holds
`segment,section` for kind `data` or `segment,section,cstring_literals` for kind `cstring` —
that one spelling, each part 1 to 16 bytes, not a section EMIT fills itself (`__TEXT,__text`,
`__TEXT,__const`, `__TEXT,__cstring`, `__TEXT,__stubs`, `__DATA,__const`, `__DATA,__data`,
`__DATA,__bss`, the three thread-local sections, `__DATA_CONST,__const`, `__DATA_CONST,__got`,
`__mod_init_func` in either segment) and in neither `__PAGEZERO` nor `__LINKEDIT`. Each name appears at
most once. Mach-O writes it as that segment and section, `S_CSTRING_LITERALS` for strings, `S_REGULAR`
otherwise. The linker makes one output section of each `segment,section` its inputs name, of one type,
after its own: read-only in `__TEXT` and for strings, writable otherwise; a segment that is none of its
own follows `__DATA`, read-write. The format's version is unchanged: an older reader refuses such a name.

### Symbols (32 bytes)

| offset | field |
|---|---|
| 0 | u32 name |
| 4 | u8 binding: 0 local, 1 global, 2 weak |
| 5 | u8 definition: 0 in a section, 1 undefined, 2 common, 3 absolute (D1131) |
| 6 | u8 visibility: 0 default, 1 hidden |
| 7 | u8 flags: bit 0 thread-local |
| 8 | u32 section (a defined symbol's; 0 otherwise) |
| 12 | u32 reserved, 0 |
| 16 | u64 value: the offset in the section, a common symbol's size, or an absolute symbol's value |
| 24 | u64 size, or a common symbol's alignment |

Names are C names; a format adds its own prefix (Mach-O's `_`) when it writes one. A defined symbol
lies inside its section (a symbol at the very end, with size 0, is allowed); a local is never
undefined or common; a common symbol has a size and a power-of-two alignment up to 2²⁸; no two
non-local symbols share a name. An absolute symbol has no size and is never thread-local. Two symbols may
be of one place, each with its own binding: that is all an alias (`ir.md § Aliases`) is in an object.

**Decided (Claude, 2026-12-17, D1131):** an absolute symbol is a definition of its own, `DfAbs(value)`.
The small machines' formats and memory maps have it. The Mach-O writer and the Mach-O linker refuse it.

### Relocations (24 bytes)

| offset | field |
|---|---|
| 0 | u64 offset of the patched bytes in the section |
| 8 | u32 symbol |
| 12 | u16 kind (an index into the relocation kinds) |
| 14 | u16 flags, 0 |
| 16 | i64 addend |

**The addend is always in the record** (RELA), and the patched field holds zeros in the file: one rule
for every target, no pairs (Mach-O's `ADDEND`) and no addend hidden in an instruction's bits. The
patched bytes lie inside the section.

**Decided (Claude, 2026-12-12, D563):** explicit addends in every relocation record; the field holds
zeros. Mach-O's in-place and paired addends are what the Mach-O writer translates to (D181).

### The target block

**Decided (Claude, 2026-12-12, D564):** an object carries its target's link description — the
relocation kinds as a table of formulas and bit fields, the kind used for a pointer, and the code the
linker writes for a call through an import and for a far branch. The linker and the dumper carry **no
per-target code**: they read the table. Every input of a link must carry an identical description.

Target record (32 bytes): u32 name (`aarch64-darwin`), u8 log₂ pointer size, u8 log₂ page size (the
page of the page formulas), u16 the pointer kind (an absolute relocation of the pointer's size), u16
the kind count, 22 bytes reserved.

A **relocation kind** (32 bytes) says how the value is computed and where its bits go:

| offset | field |
|---|---|
| 0 | u32 name |
| 4 | u8 formula (below) |
| 5 | u8 bytes patched: 1, 2, 4 or 8 |
| 6 | u8 scale: the value must be a multiple of 2^scale, and is shifted right by it |
| 7 | u8 bits: the width of the value after scaling |
| 8 | u8 check: 0 none (the value wraps), 1 signed, 2 unsigned |
| 9 | u8 flags: bit 0 a branch (a call may go to a stub or an island), bit 1 thread-local (D618) |
| 10 | u8 field count, 1 to 4 |
| 11 | u8 reserved |
| 12 | 4 × (u8 low bit of the value, u8 width, u8 low bit in the patched bytes, u8 reserved) |
| 28 | u32 reserved |

The formulas, with S the symbol's address, A the addend, P the patched bytes' address, G the address
of S's GOT entry, and Page(x) = x with its low log₂-page bits cleared:

| # | formula | value |
|---|---|---|
| 0 | `abs` | S + A |
| 1 | `pcrel` | S + A − P |
| 2 | `page` | Page(S + A) − Page(P) |
| 3 | `pageoff` | (S + A) mod page |
| 4 | `got.page` | Page(G) − Page(P); A must be 0 |
| 5 | `got.pageoff` | G mod page; A must be 0 |

Applying a kind is one routine for every target: compute the value, check it is a multiple of
2^scale, shift, check it fits `bits` (signed or unsigned), then clear each field in the little-endian
patched bytes and write the value's bits there. A value out of range is a link error naming the
object, the place, the symbol, the kind, the value and the range.

**Decided (Claude, 2026-12-12, D565):** six formulas, a scale, a width with a check, and up to four
scattered fields describe every relocation EMIT's targets use: AArch64's five plus the pointer, a
32-bit target's split immediates, RISC-V's `hi20`/`lo12` pairs (as `page`-like formulas over a 4 KiB
page with a rounding bias, when RISC-V comes, which will add a formula). BFD's `howto` had the same
idea but kept a special function per target beside it; EMIT has none.

AArch64's table (`a64/object.sysl`):

| # | kind | formula | bytes | scale | bits | check | fields |
|---|---|---|---|---|---|---|---|
| 0 | `abs64` | abs | 8 | 0 | 64 | none | value 0–63 → 0 |
| 1 | `call26` | pcrel, branch | 4 | 2 | 26 | signed | 0–25 → 0 |
| 2 | `page21` | page | 4 | 12 | 21 | signed | 0–1 → 29, 2–20 → 5 |
| 3 | `pageoff12` | pageoff | 4 | 0 | 12 | unsigned | 0–11 → 10 |
| 4 | `got.page21` | got.page | 4 | 12 | 21 | signed | 0–1 → 29, 2–20 → 5 |
| 5 | `got.pageoff12` | got.pageoff | 4 | 3 | 9 | unsigned | 0–11 → 10 |
| 6 | `tlv.page21` | got.page, thread-local | 4 | 12 | 21 | signed | 0–1 → 29, 2–20 → 5 |
| 7 | `tlv.pageoff12` | got.pageoff, thread-local | 4 | 3 | 9 | unsigned | 0–11 → 10 |

**Templates** (48 bytes): u8 role (0 import stub, 1 branch island), u8 relocation count (≤ 4), u16
reserved, u32 size, u64 data offset (the bytes, in the data blob), then four (u32 offset, u16 kind, u16
reserved). A template's relocations name the symbol it is made for. AArch64's stub is `adrp x16,
G@page; ldr x16, [x16, G@pageoff]; br x16`, and its island `adrp x16, S@page; add x16, x16,
S@pageoff; br x16`.

### What the reader refuses

Each with the byte offset it was found at and an exact message: a short file, a wrong magic, an
unknown version, a header size other than 64, an unknown flag, a file size that is not the file's, a
directory or table outside the file or unaligned, overlapping tables, a missing or repeated critical
table, an unknown critical tag, a record size too small, a name outside the strings or not
NUL-terminated, a kind number or alignment out of range, a section repeated, section data outside the
blob or unaligned, relocations outside their table, out of order, past their section's bytes, in a zero
section, or naming a symbol or kind that does not exist, a symbol outside its section, a local that is
undefined or common, a bad common alignment, two non-local symbols of one name, a relocation kind
with no fields, a field outside the patched bytes or the value, and a template outside the blob.

## The linker

`emit-ld [-o <file>] [-e <symbol>] [--syslibroot <dir>] <object>...` links EMIT objects into a
macOS/arm64 executable, by default `a.out` entered at `main`. Every error a step finds is reported,
not just the first, and nothing is written when there is one.

1. **Read** every input; check every target block is the first's.
2. **Resolve** (D566). A local is seen only in its own object, so locals of one name in two objects
   never clash. Among globals a strong definition beats a weak one, which beats a common one; two
   strong definitions are an error naming both objects; of two weak ones the first wins; common
   symbols of one name merge to the largest size and alignment. Every symbol of one name is
   thread-local or none is (D619).
3. **Import.** A global no object defines is looked up in libSystem's exports, read from the SDK's
   text stub `usr/lib/libSystem.B.tbd` (every document of it, the entries for `arm64` and `arm64e`
   macOS). Found, it is an import, bound by two-level namespace to libSystem; not found, it is an error
   naming every object that refers to it. A weak undefined symbol found nowhere is address 0 (D567,
   D571).
4. **Lay out.** The code region is every input's text in input order, the branch islands (below),
   then one stub per import that a branch reaches. Then read-only data and strings, the GOT (one
   entry per symbol a GOT kind names, and per stubbed import) and relocated constants, writable data,
   and zero data with the common symbols last. Each input section keeps its alignment.
5. **Relocate** with the table (D565). A branch to an import goes to its stub; a branch out of reach
   goes through an island. A pointer in data, and every GOT entry, becomes a fixup for the loader: a
   rebase for a defined target, a bind for an import.
6. **Write** the executable (§ Mach-O executable) and sign it (§ The signature).

**Decided (Claude, 2026-12-12, D566):** strong over weak over common, duplicates of strong refused,
locals private, every error reported. ld64 and ELF linkers disagree on whether a weak definition
beats a common symbol; EMIT says it does, since a weak definition is a definition and a common symbol
is only a tentative one.

**Decided (Claude, 2026-12-12, D567):** undefined symbols are resolved against the SDK's `.tbd` text
stub of libSystem, so an unknown name fails at link time with its referrers named, as `ld` does,
instead of at launch.

**Branch islands** (D570). Branches reach ±128 MiB. When the code region is larger than that, it is
cut into spans of at most 64 MiB at input-section boundaries, and an island area follows each span,
holding one island per far target of that span's branches; a far branch goes to its span's island,
which reaches anywhere through `adrp`. The plan repeats until the layout stops changing (islands only
ever get added). A single input's code larger than half the branch's reach is refused.

**Dead stripping** is not done (D570): EMIT's objects hold one text section per unit, so a
section-level collector would find almost nothing to drop; it waits for per-function sections.

**Decided (Claude, 2026-12-12, D570):** islands as above, and no dead stripping yet.

## Small machines' formats

`obj/small.sysl` reads and writes Bitty8's `.b8o`/`.b8a` and the 48K's `.k48o`/`.k48a`, as their
projects define them (`bitty8/docs/object-format.md`, `isa79/docs/object-format.md`), into the same
object model as everything else. `small_kind_of` tells the four apart by their magic.
- `read_small` and `write_small` handle an object.
- `small_archive_of`, `read_small_archive` and `write_small_archive` handle an archive and its index
  (D1139).

The targets are `bitty8_target()` and `k48_link_target()`. Each relocation fits D565's formulas:

| machine | relocation | kind | formula, field |
|---|---|---|---|
| Bitty8 | ABS16 | `abs16` | S + A, 16 bits |
| Bitty8 | LO8 / HI8 | `lo8` / `hi8` | S + A, bits 0–7 / 8–15 |
| Bitty8 | REL8 | `rel8` | S + A − P with the addend lowered by 1 (D1133), signed 8 bits |
| 48K | ABS32 | `abs32` | S + A, 32 bits |
| 48K | HI21 / LO11 | `hi21` / `lo11` | S + A, bits 11–31 at bit 11 / bits 0–10 at bit 15 |
| 48K | PCHI21 / PCLO11 | `pchi21` / `pclo11` | S + A − P, the same fields |
| 48K | PCREL17 | `pcrel17` | S + A − P, signed 17 bits at bit 15 |
| 48K | B21 | `b21` | S + A − P, even, signed 21 bits of halfwords at bit 11 |

A value wraps at the address width before its range is checked (D1132), as both machines' program
counters do.

**Decided (Claude, 2026-12-17, D1130):** one reader and one writer, driven by a `SmallFormat` value.
Bitty8's `debug` sections are left out on reading. The writer writes relocations in section order.

**Decided (Claude, 2026-12-17, D1133):** REL8's "from the next byte" is a bias on the addend, not a
seventh formula.

## Flat images

`emit-ld [-T <map>] [--base <addr> | --stored] [-e <symbol>] [-o <image>] <object|archive>...` links a
small machine's objects and archives (D1138). It writes the image, which is the bytes a loader puts at
an address, plus a map file and a symbol file beside it (`a.bin`, `a.map`, `a.sym` by default). The
library call is `link_flat(inputs, target, rules, map, options)` (D1136).

A **memory map** (D1134) is the text both projects' linkers read:

```
region NAME START SIZE [phys PADDR]
place  SECTION REGION [load REGION]
place  SECTION at ADDRESS
symbol NAME = VALUE
```

Each machine has a default map: Bitty8's 64 KB, or the 48K's hosted map from 0x1000. **What the
machines' linkers do differently** is a `FlatRules` value (D1135):

| | Bitty8 (`b8ld`) | 48K (`k48ld`) |
|---|---|---|
| placement symbols | `__bss_start`, `__bss_end`, `__heap_start`, `__data_start`, `__data_size`, `__data_load` | `__S_start`/`__S_end` per placement, `__data_load`, `_end` and `__heap_start` |
| archives | each swept once, in order | swept again until none adds a member |
| image by default | all 64 KB from 0 | the stored bytes |
| symbol file leaves out | nothing | section symbols and `.L` names |
| physical memory | 64 KB | 16 MB |

The map file is `k48ld`'s for both machines, at the address width (D1137).

**Byte-identical.** `tools/b8-ld-oracle` and `tools/k48-ld-oracle` are not workspace members. They
build objects and archives with each project's own library, link them with each project's own linker,
and check in what came out: `ld/…/tests_b8_oracle_data.sysl` and `tests_k48_oracle_data.sysl`. The
cases cover every relocation at both edges of its reach and one past each, archive pulls, the entry,
load regions, the bare map and wrapping. `tests_oracle.sysl` holds EMIT to the image byte for byte, to
the symbol file, and for the 48K to the map file. Each input also writes back as its project wrote it.
EMIT and `b8ld` agree in every case; two (`bss-first`, a `.bss` input before a `.data` input in one
placement, D1136, and `wrap`, a REL8 across the top of memory, D1132) agree since `b8ld` was fixed in
bitty8 8345dde.

### Mach-O executable

`MH_EXECUTE`, `MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_PIE`, segments on 16 KiB pages:

| segment | sections | protection |
|---|---|---|
| `__PAGEZERO` | — (4 GiB, no file) | none |
| `__TEXT` | header and load commands, `__text`, `__stubs`, `__const`, `__cstring`, then named ones | r-x |
| `__DATA_CONST` | `__got`, `__const`, `__mod_init_func`, then named ones | rw-, `SG_READ_ONLY` after fixups |
| `__DATA` | `__data`, named ones, the thread-locals, `__bss` | rw- |
| any other a named section asks for | its named sections, in the order first met | rw- |
| `__LINKEDIT` | chained fixups, exports trie, symbols, strings, signature | r-- |

A segment with no section is left out (an empty section is no section). `__dso_handle`, which no
input defines, is the address of the header, as Apple's linker defines it (D838). The loader slides the
executable by whole 16 KiB pages, so an input aligned above 16 KiB is aligned to 16 KiB and the link
warns, as Apple's linker does (D575). The load commands are those segments, `LC_DYLD_CHAINED_FIXUPS`,
`LC_DYLD_EXPORTS_TRIE` (exporting `__mh_execute_header`), `LC_SYMTAB`, `LC_DYSYMTAB` (with the
indirect symbols of `__stubs` and `__got`), `LC_LOAD_DYLINKER` (`/usr/lib/dyld`), `LC_UUID` (from a
SHA-256 of the image, so equal links are equal files), `LC_BUILD_VERSION` (macOS, minimum 12.0, the
SDK's version), `LC_MAIN`, `LC_LOAD_DYLIB` (`/usr/lib/libSystem.B.dylib`, the `.tbd`'s version), and
`LC_CODE_SIGNATURE`.

**Decided (Claude, 2026-12-12, D568):** chained fixups in `DYLD_CHAINED_PTR_64_OFFSET`, imports by
`DYLD_CHAINED_IMPORT`, every import reached through `__got` — non-lazy stubs, no lazy binding, no
`__stub_helper`. The minimum macOS is 12.0, the first that reads this pointer format. An import's
addend must fit the bind's 8 bits, and every fixup must sit at a 4-aligned place; the rest is refused.

### The signature

arm64 macOS runs no unsigned code. `emit-ld` signs ad hoc, as `ld` does: a SuperBlob holding one
CodeDirectory (version `0x20400`, flags `adhoc | linker-signed`, SHA-256 of every 4 KiB page of the
file up to the signature, the identifier the output's file name, the executable segment `__TEXT` with
the main-binary flag). The hashes come from `sysl.crypto.sha256`.

**Decided (Claude, 2026-12-12, D569):** EMIT builds the linker signature itself; `codesign -v`
accepts it, which the tests check.

## Thread-locals and weak references

A thread-local symbol (flag bit 0) is defined at its image in a `tdata` or `tzero` section; only such a
symbol lies there, and it is never common. Code reaches it only through a thread-local relocation kind
(kind flag bit 1), which uses a GOT formula: its G is a slot the linker fills with the address of the
symbol's descriptor. Every symbol of one name is thread-local or none is.

The linker makes one descriptor per thread-local definition it keeps, in `__DATA,__thread_vars`: a
chained bind to libSystem's `__tlv_bootstrap`, a zero key, and the image's offset from the start of the
images, which follow as `__thread_data` and `__thread_bss`; the header carries
`MH_HAS_TLV_DESCRIPTORS`. The slot is a rebased GOT entry (the linker does not relax the `ldr` to an
`add`, as Apple's does, since that needs the instruction). A thread-local import is refused, and so is a
thread-local kind against a weak thread-local defined nowhere. **Decided (Claude, 2026-12-13, D617,
D618, D619)**, superseding D571 for thread-locals.

**Decided (Claude, 2026-12-12, D571):** a weak undefined symbol that nothing defines is address 0, which
a GOT entry or a pointer may hold and a pc-relative reference refuses.

## Functions run around the program

The IR says `init @f, priority N` and `fini @f, priority N` (`ir.md § Functions run around the program`),
and the module's order of them. **Decided (Claude, 2026-12-24, D2519):** a section of kind `init` holds the
addresses of the functions the platform calls before the program, a pointer each, in the order they run.
`obj` writes it from the module's `init`s, already sorted, so nothing but the module's order is left to a
linker, which puts the objects' sections one after another in the order of the objects. Neither EMIT's
linker nor Apple's sorts priorities across objects.

| format | an `init` | a `fini` |
|---|---|---|
| Mach-O, and EMIT's own for it | `__DATA,__mod_init_func`, type `S_MOD_INIT_FUNC_POINTERS`; in an executable `__DATA_CONST,__mod_init_func` | an `init` that registers it, below |
| ELF, when it is written | `.init_array.N`, `.init_array` for the last priority | `.fini_array.N`, `.fini_array` |
| `.b8o`, `.k48o` | refused: nothing runs them | refused |

**On Mach-O a `fini` becomes a registration.** Clang 21 writes no `__mod_term_func` there, and
neither does EMIT: the back end's `register_finis` (`backend/…/hooks.sysl`) gives each priority that has `fini`s
one function, `__GLOBAL_init_N`, run after that priority's `init`s, which calls `__cxa_atexit(@f, null,
@__dso_handle)` for each in the module's order. The C library runs what was registered in the opposite
order, which is the IR's order for `fini`s. It is done before the module is optimised, so the functions it
makes are compiled as any other.

**ELF needs no registration.** The loader runs `.fini_array` from its end to its start, so `.fini_array.N`
sorted by its linker script and written in the module's order gives the same order, and the priorities then
hold between objects too, which ELF programs count on.

A target says which it does by `Stages.ready_hooks`; one that says nothing refuses either item, in the words
`@f runs before the program, and nothing on this target runs it`.

## The dumper

`emit-objdump [-h] [-t] [-r] [-x] [-s] <object>...` prints the header and target (`-x` is everything),
the sections (`-h`), the symbols (`-t`), the relocations by kind name (`-r`), and the section bytes in
hex (`-s`). `emit-nm` lists symbols as `nm` does (`T`, `D`, `B`, `R`, `C`, `U`, `W`, `A` for an
absolute symbol, lower case for a local); `emit-size` prints text, data and zero sizes and their total, as `size` does. All three read
any target, since the kinds' names come from the file.

## cmit

**Decided (Claude, 2026-12-12, D572):** `--obj=<macho|emit>` chooses the object format, `--ld=<system|emit>`
the linker. `--ld=emit` implies `--obj=emit`; `--obj=emit` with the system linker, and `--obj=macho`
with `--ld=emit`, are refused, since neither linker reads the other's objects. With `--ld=emit`, `-lc`,
`-lm` and `-lSystem` name libSystem and are accepted, `-L` is accepted, and archives and other libraries
are refused.

**Decided (Claude, 2026-12-17, D1578):** `cmit --target bitty8 --sysroot <dir> a.c b.c -o prog.bin`
builds a Bitty8 program. `-c` writes one `.b8o` per file, and `-S` writes the final MIR with registers.
A link always uses `emit-ld`'s flat linker. It takes `<dir>/crt0.b8o`, then the objects, then
`libc.b8a`, `libb8host.b8a` and `libb8rt.b8a` from the sysroot, laid out by Bitty8's default memory map.
The result is a 64 KiB image starting at address 0, with its map and symbol files beside it. `-l` and
`-L` are ignored. The sysroot is the one `b8cc --make-sysroot` builds (D1579). Without `--sysroot` the
build is refused: `the bitty8 C library is found only by --sysroot: give the directory of its sysroot`.
A sysroot with no `include` directory is refused too.

## Not built yet

Reading Mach-O or ELF objects (an interop link stays on the system path), ELF output, DWARF, archives
for macOS links, an archiver command, Bitty8's debug records and `.dbg` file,
string merging of `cstring` sections (D574), exporting more than `__mh_execute_header`, GOT-load
relaxation, and yalibc.

**Decided (Claude, 2026-12-12, D574):** `cstring` sections are not merged across objects yet; equal
strings of two objects are two copies.
