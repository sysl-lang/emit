# yalibc built with cmit

yalibc (`~/dev/yalibc`) is cmit's first real program: its own test runner builds the whole library
and runs about a thousand programs against it. This directory lets that runner use cmit in place of
clang (D2100). The results and the triage of every failure are in
[`docs/yalibc-run.md`](../../docs/yalibc-run.md).

| file | what it is |
|---|---|
| `toolchain` | the file `YALIBC_TEST_TOOLCHAIN` names: yalibc's `tests/host/toolchain` for cmit |
| `yalibc-cmit` | cmit with an empty sysroot, so no SDK header is found; a `.S` member goes to clang |
| `yalibc-cmit-program` | a test program compiled by cmit and linked by the system's linker with the port's entry |

## Running it

Build cmit (`sysl build -p driver`), then from yalibc's root, with this repo at `$EMIT`:

```
caffeinate -dimsu marshal run --dir ~/dev/yalibc --owner emit --kind yalibc-suite --description "cmit <sha>" -- env PATH=$EMIT/driver:$EMIT/realprog/yalibc:/usr/bin:/bin:/opt/homebrew/bin YALIBC_TEST_TOOLCHAIN=$EMIT/realprog/yalibc/toolchain sysl run tests/run.sysl
```

The runner builds in a temporary directory and writes nothing into yalibc's tree. The last line is
its summary, `yalibc tests: N programs, P passed, F failed, S skipped (…); K preset failures`.

**`YALIBC_CMIT_FALLBACK=<file>`** builds a library member cmit refuses with clang instead and appends
the member's name and cmit's first error to `<file>`, so the rest of the library is still built by
cmit and its tests still run (D2101). A test program never falls back. Without it, one refused member
fails the library's build, and the summary is 0 programs.

## Where it differs from yalibc's clang toolchain

- **`macros`** is `true`, which prints nothing: cmit has no `-dM`, and of the macros the runner reads
  it predefines none (`__CHAR_UNSIGNED__`, `__STDC_NO_COMPLEX__`, `__STDC_NO_ATOMICS__`).
- **No `-nostdinc`**: the sysroot is the empty directory `nosdk/` (made on first use, never
  committed), so no SDK header is found; cmit's own headers still are, after every `-I`, and yalibc's
  own headers answer every include first.
- **`-isystem` is `-I`**; **`-std=c17`** is passed by `yalibc-cmit`; **`-fno-builtin`** and
  **`-ffp-contract=off`** are what cmit does anyway: it treats no library function as a builtin and
  contracts nothing; **`-Wall -Werror`** have no counterpart.
- **No `va_list` check elsewhere and no preset check**: cmit compiles for arm64 Darwin alone and has
  no `-fsyntax-only`.
- **The system's tools where cmit has none**: `ar`, `nm`, the assembler for the port's `.S` members,
  the linker for each program (cmit's own link cannot pass `-e` or `-map`, nor take a `.dylib`), and
  clang for the host's services, compiled against the host's headers into a dynamic library.
