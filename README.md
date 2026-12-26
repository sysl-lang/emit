<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/emit-logo-dark.svg">
    <img src="docs/logo/emit-logo.svg" alt="EMIT" height="96">
  </picture>
</p>

EMIT, the Executable Machine Instruction Toolkit, is a compiler back end written in
[sysl](https://sysl.sh): an intermediate representation, its verifier and reference interpreter, the
optimiser, instruction selection, register allocation and object-file output, as a library with
command-line tools on top. It is a fresh design that learns from LLVM's shortcomings rather than
copying its architecture — see [`docs/design.md`](docs/design.md).

The repository is a workspace:

- **`cmit/`** — a C front end (lexer, preprocessor, parser, type checker, lowering to EMIT's IR;
  [`docs/cmit.md`](docs/cmit.md)) for C23, its default edition, and C17, C11 and C99
  ([`docs/c23.md`](docs/c23.md), [`docs/c17.md`](docs/c17.md)), the front end EMIT is developed and
  tested against.
- **`ir/`** — the intermediate representation ([`docs/ir.md`](docs/ir.md)): module, operations,
  layouts, builder, text printer and parser, verifier.
- **`interp/`** — the reference interpreter ([`docs/interpreter.md`](docs/interpreter.md)): integer
  values with poison, pointers with provenance, byte-level memory, control flow, calls, traps and
  undefined behaviour.
- **`legal/`** — legalisation of the IR for a target ([`docs/mir.md`](docs/mir.md) § Legalisation):
  narrow integers promoted, wide ones split into 64-bit limbs, wide division to runtime calls.

Design decisions, with the alternatives weighed, are logged in [`docs/decisions.md`](docs/decisions.md).

The back end's other members arrive as the design settles.

```
sysl test .
```

The site, [emitcode.org](https://emitcode.org), is in `site/`: `juicer serve -s site` shows it.

## License

ISC — see [`LICENSE`](LICENSE).

The bars of the logo's E are three A64 instructions, their fields drawn to scale: `mov x0, #40`, `add x0, x0, #2` and
`ret`, a function that returns 42.
