# extsuite: the C suites that are never vendored

c-testsuite, the LLVM test-suite's single-file C programs and csmith run **out of tree** (D1659,
D1666, D2225): a clone lives in a scratch directory, `extsuite` compiles each program with a given
cmit at -O0, -O1 and -O2 and at `-std=c17` and `-std=c23`, runs it under a time limit and holds it to
its reference output. The clone is deleted afterwards. The programs are third-party input: run them
from scratch only.

| file | what it is |
|---|---|
| `bin/extsuite.sysl` | the command |
| `known/c-testsuite.txt`, `known/llvm.txt`, `known/csmith.txt` | the programs skipped or known to fail, each with its reason |

A run fails (exit 1) on a failure the list does not name, on a listed configuration that passes, and
on a listed program the suite does not have. Exit 2 is a command line, list or suite that cannot be
read. Each program gets one line, `PASS`, `KNOWN`, `SKIP`, `FAIL` or `FIXED`, and every hundred a
`progress:` line; the last line is the summary.

## The list

```
<program> <selector> <reason>
```

The selector is `skip` (not built), `all`, or words joined by commas naming the configurations that
fail: `c17`, `c23`, `O0`, `O1`, `O2`, or one configuration as `c23-O0`. A line starting with `#` is a
comment.

## Running

Build the two commands (`sysl build -p driver`, `sysl build -p extsuite`), then clone what is wanted
into scratch:

```
git clone --depth 1 https://github.com/c-testsuite/c-testsuite.git
git clone --depth 1 --filter=blob:none --sparse https://github.com/llvm/llvm-test-suite.git
git -C llvm-test-suite sparse-checkout set SingleSource/UnitTests SingleSource/Regression/C
git clone --depth 1 https://github.com/csmith-project/csmith.git
```

The lists are for c-testsuite at 5c72756, the LLVM test-suite at 3459fcc and csmith 2.4.0 at
b3dc5b0. A csmith list names seeds, which another csmith version or other options turn into other
programs.

A whole csmith run of 1000 seeds takes over half an hour and starts again from the first seed when
marshal preempts it: run it as four jobs of 250 seeds (`--seeds 1-250` and so on, `--deadline 40m`).

csmith is built with cmake (`cmake -S csmith -B csmith-build`, `cmake --build csmith-build`); its
programs include headers from `csmith/runtime` and `csmith-build/runtime`.

Every run goes through marshal, with the kind `ext-suite/<suite>`:

```
caffeinate -dimsu marshal run --dir <emit> --owner emit --kind ext-suite/c-testsuite --description "cmit <sha>" -- extsuite/extsuite c-testsuite <scratch>/c-testsuite --cc <emit>/driver/cmit --known <emit>/extsuite/known/c-testsuite.txt --work <scratch>/work
caffeinate -dimsu marshal run --dir <emit> --owner emit --kind ext-suite/llvm --description "cmit <sha>" -- extsuite/extsuite llvm <scratch>/llvm-test-suite --cc <emit>/driver/cmit --known <emit>/extsuite/known/llvm.txt --work <scratch>/work
caffeinate -dimsu marshal run --dir <emit> --owner emit --kind ext-suite/csmith --description "cmit <sha>" -- extsuite/extsuite csmith --csmith <scratch>/csmith-build/csmith --cc <emit>/driver/cmit --flag -w --flag -I<scratch>/csmith/runtime --flag -I<scratch>/csmith-build/runtime --known <emit>/extsuite/known/csmith.txt --work <scratch>/work --seeds 1-1000
```

`extsuite --help` lists the options. A compiler other than cmit is a control: `--cc /usr/bin/clang`
with no list shows which failures are the program's own.

## What is run

- **c-testsuite:** `tests/single-exec/*.c`, each held to its `.c.expected` (standard output and error
  together) and status 0.
- **LLVM test-suite:** the `.c` files with a `.reference_output` in `SingleSource/`'s
  `Regression/C`, `UnitTests` and `UnitTests/{Float,HashRecognize,Integer,SetjmpLongjmp/C,SignlessTypes,Threads,Vector}`
  (D2226), held to the output followed by `exit <status>`. `Integer` and `SignlessTypes` programs get
  the argument `31415926`, their `RUN_OPTIONS`. Every other directory is C++, Objective-C or one
  target's own, and `Regression/C/gcc-c-torture` is GPL and not run.
- **csmith:** for each seed, csmith's program built by `--reference` (clang) at -O0 gives the expected
  output. A seed whose reference build does not end in time is skipped.
