# EMIT

EMIT, the Executable Machine Instruction Toolkit, is a compiler back end written in
[sysl](https://sysl.sh): an intermediate representation, its verifier and reference interpreter, the
optimiser, instruction selection, register allocation and object-file output, as a library with
command-line tools on top. It is a fresh design that learns from LLVM's shortcomings rather than
copying its architecture — see [`docs/design.md`](docs/design.md).

The repository is a workspace:

- **`cmit/`** — a C99 front end (lexer, preprocessor, parser, type checker), the front end EMIT is
  developed and tested against.
- **`ir/`** — the intermediate representation ([`docs/ir.md`](docs/ir.md)): module, operations,
  builder, text printer and parser, verifier.
- **`interp/`** — the reference interpreter ([`docs/interpreter.md`](docs/interpreter.md)): integer
  values with poison, control flow, calls, traps and undefined behaviour.

The back end's other members arrive as the design settles.

```
sysl test .
```

## License

ISC — see [`LICENSE`](LICENSE).
