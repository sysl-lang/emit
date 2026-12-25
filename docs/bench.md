# The benchmark

How far EMIT's code is from LLVM's, measured the same way every time, so that every optimiser change
can be held to a number. The harness is the workspace member `bench/` (D199); its corpus is
`bench/programs/`.

## Running it

From the workspace root:

    sysl build -p bench
    caffeinate -dimsu marshal run --dir . --owner emit --kind bench/run -- bench/emit-bench --json bench.json

`emit-bench --help` lists the options:

| option | meaning |
|---|---|
| `--runs <n>` | timed runs and timed compiles of each build; the median is shown (default 5, at least 1) |
| `--warmup <n>` | untimed runs and compiles before the timed ones (default 1) |
| `--arg <text>` | the argument every program gets (default none: each program's own size) |
| `--programs <dir>` | the corpus (default `bench/programs`) |
| `--only <name>` | measure only this program, without `.c`; may be repeated |
| `--json <file>` | also write the report as JSON (a `Report`, `bench/report.sysl`) |

The report is Markdown on standard output. The exit status is 0 when everything agreed, 1 when
anything failed, and 2 for a refusal of the command line. `sysl test` never runs the benchmark: it
runs the harness's own tests and one end-to-end run of tiny programs.

## The corpus

Fifteen small C programs. Each prints a checksum and takes an optional iteration count as `argv[1]`;
the defaults take roughly 80–300 ms at clang `-O0` on the machine below. The corpus avoids what cmit
does not compile yet (floating point, VLAs, K&R definitions, variadic definitions).

| program | what it stresses |
|---|---|
| `bits` | 64-bit shifts and masks: popcount loops, parity, bit reversal |
| `bytes` | hand-written byte copy, move, fill and compare loops |
| `collatz` | a data-dependent branch, 64-bit `3n + 1` |
| `crc32` | CRC-32 bit by bit and through a table |
| `fib` | recursive calls |
| `interp` | a `switch` dispatch loop over bytecode |
| `matmul` | an integer triple loop over static 2-D arrays |
| `queens` | backtracking over bit masks |
| `sieve` | strided byte stores, a counting scan |
| `smallarr` | local arrays indexed by constants; a byte stored into a word through a union |
| `sort` | quicksort and insertion sort over an LCG array |
| `strhash` | `sprintf`, `strlen`, byte-at-a-time hashes |
| `swap` | struct locals of mixed fields copied whole, swapped through temporaries |
| `trees` | struct and pointer chasing over a static 48 MiB node pool |
| `vec3` | structs passed and returned by value through small functions |

## What it measures

Each program is built seven ways. Every build compiles to an object first (`-c`), so the size is the
code that gets linked:

- **emit**: cmit with its checkers on (D195).
- **emit --no-verify**: compile time only. Its object must be byte-for-byte emit's, because the
  checkers only check. A difference is a failure, and so it is never run.
- **emit -O1**: cmit at `-O1`, checkers on: the optimiser's passes before the back end
  (`optimizer.md § Opt levels`). The run tables show `emit -O1 / -O2`, and the compile table
  `-O1 / emit`, the ratio the compile-time contract bounds at 2.
- **emit --ld=emit**: cmit writing EMIT's own object (`-c --obj=emit`), linked by EMIT's linker
  (`toolchain.md`, D572), and run. Its code is emit's, so its size (read from the EMIT object) must be
  emit's too, and its output is held to clang -O0's like every build's; the table **EMIT's linker**
  shows its run time beside emit's, and **ld / system** their ratio.
- **clang -O0, -O1, -O2**: `clang -arch arm64 -O<n> -w -c`.

The columns:

- **Run time (ms)**: CPU time of the program, the median of the timed runs.
- **Code size**: bytes of `__TEXT,__text` in the object, read with `size -m`. It leaves out data,
  strings and clang's `__compact_unwind`.
- **Compile time (ms)**: CPU time of the compile to an object, the median of the timed compiles.
  cmit runs in a `fork` of the harness that calls `cmit_main`, so the code measured is always the
  code at the harness's own commit, never a stale `driver/cmit`.
- **emit / -O0** and **emit / -O2**: ratios. Below 1 means EMIT is smaller or faster. **checks** is
  emit over `--no-verify`, which is what the checkers cost.
- **geomean**: the geometric mean of each ratio column. That is the right average for ratios; an
  arithmetic mean would let one 11× outweigh ten 1×.

**Correctness comes first.** Every build's output must equal clang -O0's, and every timed run must
print what that build's first run printed. Each mismatch, crash, non-zero exit, refused compile or
failed link is collected, listed under `## FAILURES` and on standard error, and makes the exit status
1. The other programs are still measured.

## Methodology and its limits

- **Timer.** The time is the child's user plus system CPU time, from the `rusage` that `wait4`
  returns (`sysl.process` `wait_usage`), at microsecond resolution. It is not wall-clock time: this
  machine is shared with other sessions' builds, and wall time would charge a run for every process
  the scheduler ran instead. CPU time still moves with cache contention, memory bandwidth and the
  frequency the chip runs at, and those all get worse when the machine is busy. Run it through
  marshal (kind `bench/run`), and prefer a quiet machine for numbers that will be compared.
- **Median after warm-up.** One untimed run fills the caches and pages in the executable, then the
  median of five runs is shown. The median ignores a single outlier in either direction, where the
  minimum would flatter a noisy machine and the mean would follow the outlier. The median is
  `sysl.buf.median`: a measured value, the lower of the middle two for an even count (before sysl
  0.20.0 it was their mean).
- **Noise.** Between the two baseline runs on 2026-12-11, with other sessions' jobs running, run
  times moved by up to 2% and compile times by up to about 10% (they are a few milliseconds each).
  Treat a change smaller than that as noise. clang's compile time is mostly process start-up: about
  19 ms even at -O0.
- **What the ratios hide.** Some programs are dominated by libc (`strhash` spends much of its time in
  `sprintf`, `strlen` and `printf`), and those calls cost the same in every build, so the distance
  there understates the code-quality gap.

## Baseline — 2026-12-11

Machine: Mac17,8, Apple M5 Pro (`sysctl hw.model`, `machdep.cpu.brand_string`). Defaults: 5 runs
after 1 warm-up. EMIT at `dev` 1066057 plus D201. Other sessions' jobs were running at the time.

### Run time (ms)

| program |  emit | clang -O0 | clang -O1 | clang -O2 | emit / -O0 | emit / -O2 |
|:--------|------:|----------:|----------:|----------:|-----------:|-----------:|
| bits    | 605.8 |     297.2 |      60.9 |      61.0 |       2.04 |       9.93 |
| bytes   | 454.3 |     234.7 |      70.1 |      49.0 |       1.94 |       9.27 |
| collatz | 337.4 |     330.4 |      97.0 |      97.1 |       1.02 |       3.47 |
| crc32   | 491.1 |     255.6 |     169.5 |     162.1 |       1.92 |       3.03 |
| fib     |  89.4 |      82.5 |      41.5 |      44.1 |       1.08 |       2.03 |
| interp  | 165.1 |     275.4 |      89.5 |      91.7 |       0.60 |       1.80 |
| matmul  | 627.1 |     253.5 |     103.1 |      57.7 |       2.47 |      10.86 |
| queens  | 129.3 |     145.8 |      81.5 |      26.9 |       0.89 |       4.80 |
| sieve   | 704.1 |     248.8 |      93.2 |      78.8 |       2.83 |       8.93 |
| sort    | 296.1 |     227.4 |     136.1 |     135.6 |       1.30 |       2.18 |
| strhash | 370.5 |     255.9 |     173.9 |     172.8 |       1.45 |       2.14 |
| trees   | 204.6 |     209.2 |     154.2 |     151.9 |       0.98 |       1.35 |
| geomean |       |           |           |           |       1.40 |       3.84 |

### Code size (bytes of __text)

| program | emit | clang -O0 | clang -O1 | clang -O2 | emit / -O0 | emit / -O2 |
|:--------|-----:|----------:|----------:|----------:|-----------:|-----------:|
| bits    |  872 |       780 |       260 |       252 |       1.12 |       3.46 |
| bytes   | 1016 |      1036 |       476 |      1052 |       0.98 |       0.97 |
| collatz |  368 |       400 |       204 |       196 |       0.92 |       1.88 |
| crc32   |  912 |       944 |       444 |       612 |       0.97 |       1.49 |
| fib     |  304 |       336 |       244 |       256 |       0.90 |       1.19 |
| interp  | 1172 |      1016 |       548 |       540 |       1.15 |       2.17 |
| matmul  |  888 |       848 |       432 |       540 |       1.05 |       1.64 |
| queens  |  520 |       532 |       348 |       612 |       0.98 |       0.85 |
| sieve   |  568 |       588 |       380 |       964 |       0.97 |       0.59 |
| sort    | 1224 |      1168 |       708 |       652 |       1.05 |       1.88 |
| strhash |  752 |       760 |       380 |       372 |       0.99 |       2.02 |
| trees   |  720 |       764 |       456 |       788 |       0.94 |       0.91 |
| geomean |      |           |           |           |       1.00 |       1.42 |

### Compile time (ms)

| program | emit | emit --no-verify | clang -O0 | clang -O1 | clang -O2 | checks | emit / -O2 |
|:--------|-----:|-----------------:|----------:|----------:|----------:|-------:|-----------:|
| bits    |  3.1 |              2.3 |      19.8 |      23.3 |      24.0 |   1.35 |       0.13 |
| bytes   |  3.1 |              2.3 |      19.9 |      28.4 |      29.6 |   1.37 |       0.11 |
| collatz |  2.1 |              1.7 |      20.1 |      22.1 |      22.5 |   1.19 |       0.09 |
| crc32   |  3.0 |              2.3 |      20.4 |      24.1 |      30.3 |   1.30 |       0.10 |
| fib     |  1.7 |              1.4 |      19.1 |      21.4 |      22.0 |   1.17 |       0.08 |
| interp  |  3.3 |              2.4 |      19.3 |      22.2 |      23.2 |   1.39 |       0.14 |
| matmul  |  2.9 |              2.2 |      21.7 |      25.8 |      26.5 |   1.35 |       0.11 |
| queens  |  2.4 |              1.7 |      19.7 |      22.1 |      25.2 |   1.47 |       0.10 |
| sieve   |  2.5 |              1.7 |      19.6 |      23.3 |      27.9 |   1.46 |       0.09 |
| sort    |  3.5 |              2.6 |      20.3 |      25.3 |      26.2 |   1.38 |       0.14 |
| strhash |  2.7 |              2.1 |      20.1 |      22.9 |      23.8 |   1.28 |       0.11 |
| trees   |  2.4 |              1.9 |      19.4 |      22.6 |      25.1 |   1.26 |       0.10 |
| geomean |      |                  |           |           |           |   1.33 |       0.11 |

No failures: every build printed what clang -O0 printed.

### Where EMIT stands

EMIT today is an `-O0`-class compiler. Every program gives the right answer. The code is as big as
clang -O0's (geomean 1.00), and it runs 1.40× slower than -O0 and 3.84× slower than -O2. The gap is
not even across programs. Where clang -O0 is weakest, EMIT matches or beats it: on `interp` (0.60×)
and `queens` (0.89×) its instruction selection already does better than -O0's literal spills. Where a
loop's work is mostly local-variable arithmetic, EMIT falls far behind -O0: `matmul` 2.47×, `sieve`
2.83×, `bits` 2.04×, and roughly 10× behind -O2. EMIT compiles 7–14× faster than clang at any level,
and its checkers cost a third of that (geomean 1.33). The worst kernel, `matmul`, has an inner loop of
25 instructions per iteration (k-loop of `multiply`, from `objdump -d` of the emit object), against a
vectorised loop at -O2. Three causes, in order of size:

1. **No register promotion of locals.** Every C local, including the loop counters `i`, `j`, `k` and
   the accumulator `s`, lives in a stack slot and is loaded and stored at every use (`ldur w0, [sp,
   #-0x4]` … `str w1, [x0]`). A mem2reg/SSA-construction pass is the first optimisation the back end
   needs, and it is why EMIT trails even -O0 on the tight loops: -O0 also spills, but it uses better
   addressing.
2. **Nothing is hoisted or reused across iterations.** Each iteration materialises the array's base
   address again (`adrp`/`add`), and the row-stride constant (`mov x5, #384`), and recomputes the row
   offset (`sxtw`, `mul`). There is no loop-invariant code motion, CSE or strength reduction, so
   each `a[i][k]` costs six instructions where a pointer increment costs one.
3. **Instruction selection leaves the A64 addressing modes and fused operations unused.** A
   subscript is `sxtw` + `lsl` + a register-offset load, where `ldr w, [x, w, sxtw #2]` is one
   instruction. `i * 384 + base` is `mul` + `add` instead of `madd`. An increment of a local goes
   through `sub x0, sp, #8; ldr; add; str`. `% 100` by a constant is `sdiv` + `msub`, where -O1 uses a
   multiply-by-reciprocal. Inlining (`fib`, `swap` in `sort`) comes after these three.

## `-O1` inlining — 2026-12-16

The module phase's inliner (D870–D880), measured against its base commit `e55bdbc` on the same
machine, one run after the other. Only the `emit -O1` column can move.

| program | -O1 size before | after | -O1 run ms before | after |
|---|---:|---:|---:|---:|
| `vec3` | 1580 | 1008 | 90.1 | 43.9 |
| `sort` | 876 | 844 | 156.1 | 150.5 |
| every other | unchanged | unchanged | within 5% | within 5% |

No program grew, which D873's rule guarantees by the model's own count. `vec3`'s small vector
functions are inlined and their `byval` and `sret` slots dissolve; `cross`, whose body costs more than
its call, stays a call and keeps `vec3` at 3.7× clang -O2's size: it is `-O2`'s trials' to take. `fib`
is recursive and stays as it was. `interp`'s run time moved 190.9 → 170.5 ms with an object of the
same size, which is noise on a shared machine.

## Region results — 2026-12-16

Seeing through a region's results and writing a straight-line `block` in line (D910–D914), against
the base `d574929`, built and run back to back on one machine (base, branch, base). Only `emit -O1`
can move.

| program | -O1 size base | branch | -O1 run ms base (two runs) | branch |
|---|---:|---:|---:|---:|
| `bits` | 584 | 572 | 133.8, 132.4 | 134.6 |
| `crc32` | 692 | 684 | 223.6, 228.1 | 224.8 |
| `bytes` | 780 | 804 | 107.5, 112.2 | 111.7 |
| `sort` | 844 | 888 | 151.0, 158.6 | 152.3 |
| every other | unchanged | unchanged | | within the base's own spread |

No program ran slower than the base's own spread. Two grew: cmit's `block 'body` around each loop
body is now written in line (D912), so the loop phase sees the body's address arithmetic as the loop's
own and strength-reduces it — `bytes`'s `fill` and `sort`'s inner `while` loops gain a pointer
induction variable and an end-pointer test, computed in a preheader. In `fill` the new pointer runs
beside the old one, one byte ahead (`continue 'while %6, %8` where `%p.1` is always `%6 - 1`): the
loop phase keeps both instead of deriving one from the other. That is the loop phase's choice to
revisit, not this change's; it is what the extra bytes are.

## Induction variable families — 2026-12-16

The loop phase reads a recurrence a constant from a parameter as that parameter plus the constant
(D950–D956), against the base `e1c570e`, built and run back to back (base, branch, base; three timed
runs each). Only `emit -O1` can move, and only `bytes` and `sort` changed size. The machine was busy:
clang's own columns moved by up to 30% between the two base runs, so each run is also given as its
ratio to that run's clang -O2.

| program | -O1 size base | branch | -O1 ms base (two runs) | branch | ÷ clang -O2, base | branch |
|---|---:|---:|---:|---:|---:|---:|
| `bytes` | 804 | 788 | 156.9, 125.6 | 114.9 | 2.22, 2.32 | 2.25 |
| `sort` | 888 | 816 | 161.3, 221.3 | 159.2 | 1.12, 1.13 | 1.03 |
| every other | unchanged | unchanged | | within the base's own spread | | |

`sort` is now smaller than before region results (844). Its insertion loop also reads each inner
loop's start from the outer counter, which the cost now counts (D952). `bytes` is 8 bytes above 780.
`fill`'s loop is one instruction shorter per iteration than at 780: it has one pointer and an
end-pointer test (`strb`, `cmp`, `b.eq`, `add`, `b`). The end pointer `p + (n - 1)` is worked out once
before the loop, and those three instructions are the 8 bytes. That trades bytes for time, and the
loop phase takes it by its cost model.

## What loops do over and over — 2026-12-24

Calls that only compute out of loops (D2541–D2543, D2546), constants out of loops (D2544), an `if` that picks as a
`csel` (D2545) and branches past empty blocks (D2547), against the base `71868ef`. Cycles and retired instructions
are `/usr/bin/time -l`'s, in millions, the median of seven runs.

| `-O1` | cycles before | after | clang -O1 | instructions before | after | clang -O1 | size before | after | clang -O1 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `bits` | 588 | 570 | 313 | 2214 | 2110 | 1118 | 408 | 400 | 260 |
| `bytes` | 473 | 454 | 313 | 2375 | 1997 | 933 | 676 | 660 | 476 |
| `collatz` | 636 | 583 | 449 | 1211 | 1213 | 945 | 248 | 240 | 204 |
| `crc32` | 924 | 922 | 734 | 2162 | 1610 | 1197 | 488 | 464 | 444 |
| `fib` | 379 | 380 | 180 | 1167 | 1167 | 751 | 256 | 252 | 244 |
| `interp` | 791 | 729 | 452 | 5273 | 4430 | 2793 | 640 | 620 | 548 |
| `matmul` | 493 | 523 | 522 | 2690 | 2667 | 2348 | 472 | 460 | 432 |
| `queens` | 418 | 143 | 358 | 771 | 262 | 668 | 436 | 656 | 348 |
| `sieve` | 707 | 577 | 450 | 3256 | 2234 | 1427 | 380 | 324 | 380 |
| `smallarr` | 120 | 114 | 91 | 204 | 201 | 124 | 360 | 356 | 276 |
| `sort` | 656 | 657 | 608 | 762 | 737 | 717 | 784 | 772 | 708 |
| `strhash` | 762 | 759 | 759 | 2485 | 2064 | 1724 | 476 | 452 | 380 |
| `swap` | 30 | 31 | 42 | 167 | 165 | 108 | 384 | 380 | 288 |
| `trees` | 796 | 802 | 656 | 3168 | 3168 | 2329 | 588 | 592 | 456 |
| `vec3` | 55 | 62 | 64 | 152 | 140 | 148 | 304 | 296 | 280 |
| geometric mean, or total | 1.26× | 1.16× | 1.00× | 1.53× | 1.29× | 1.00× | 6,900 | 6,924 | 5,724 |

| `-O2` | cycles before | after | clang -O2 | instructions before | after | clang -O2 | size before | after | clang -O2 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `bits` | 584 | 577 | 294 | 2213 | 2110 | 1117 | 408 | 400 | 252 |
| `bytes` | 474 | 452 | 218 | 2375 | 1998 | 377 | 676 | 660 | 1,052 |
| `collatz` | 634 | 589 | 453 | 1210 | 1213 | 946 | 248 | 240 | 196 |
| `crc32` | 923 | 923 | 703 | 2161 | 1609 | 822 | 488 | 464 | 612 |
| `fib` | 382 | 381 | 207 | 1168 | 1167 | 890 | 256 | 252 | 256 |
| `interp` | 799 | 750 | 447 | 5274 | 4431 | 2792 | 640 | 620 | 540 |
| `matmul` | 496 | 524 | 324 | 2690 | 2668 | 994 | 472 | 460 | 540 |
| `queens` | 424 | 142 | 120 | 772 | 261 | 231 | 436 | 656 | 612 |
| `sieve` | 702 | 573 | 365 | 3256 | 2231 | 1067 | 380 | 324 | 964 |
| `smallarr` | 120 | 117 | 90 | 204 | 202 | 123 | 360 | 356 | 268 |
| `sort` | 659 | 659 | 612 | 763 | 738 | 715 | 784 | 772 | 652 |
| `strhash` | 764 | 760 | 757 | 2486 | 2064 | 1723 | 476 | 452 | 372 |
| `swap` | 30 | 47 | 42 | 166 | 165 | 108 | 384 | 380 | 280 |
| `trees` | 798 | 799 | 656 | 3167 | 3168 | 2391 | 588 | 592 | 788 |
| `vec3` | 61 | 59 | 65 | 152 | 140 | 148 | 304 | 296 | 272 |
| geometric mean, or total | 1.47× | 1.37× | 1.00× | 1.90× | 1.61× | 1.00× | 6,900 | 6,924 | 7,656 |

Each level is set beside clang's same level. At `-O1` the mean goes from 1.26 to 1.16 times clang's cycles, and at `-O2` from
1.47 to 1.37. `queens`, which made its calls again on every trip, takes 0.40 of `clang -O1`'s cycles and 1.18 of `clang -O2`'s.
Furthest behind now are `fib` (2.1×) and `bits` (1.8×) at `-O1`, and `bytes` (2.1×) and `bits` (2.0×) at `-O2`. EMIT's two levels
give each of these programs code of the same size and nearly the same instruction count, so the second table's wider gap is
what `clang -O2` does beyond its `-O1`.

Compiling the fifteen takes 623 ms where it took 591 at `-O1` and 615 where it took 590 at `-O2` (clang: 669 and 710), the best of
five each. Every set of runs had it three to five percent more.

**`swap` takes about 31 or about 47 million cycles, before the change and after it.** Six measurements of the code after gave 47, 33, 31,
29, 31 and 47, and five of the code before 47, 31, 46, 30 and 30, for the same instructions each time. Its 30 and 47 in the second
table are that and no change of the code's speed.

**Where a loop lands moves its cycles by up to a fifth.** `matmul` reads as slower above, and `bits` did in an earlier set of runs, though `matmul`'s
inner loop is the same eight instructions. Linked after 0 to 15 words of padding, the least of three runs at each
place, `matmul` took 398 to 495 before and 397 to 513 after, with medians of 476 and 473; `bits`' medians are 546 and
553, `smallarr`'s 113 and 112, `vec3`'s 56 and 56. So a difference of one placement says little on this
processor, and a claim of a few percent needs the sweep. The fast places of `matmul` are those where its loop begins four bytes
past a multiple of eight, in both builds; what in the loop wants that is not established.

## The order of the blocks — 2026-12-25

The blocks of a function in the order that costs least (D2613–D2619, D2671), and at `-O2` the top of a small innermost loop aligned
(D2620), against the base `e8e8ca0`. Retired instructions in millions, the least of two runs. The machine was busy, which instructions do not
show and cycles do, so there are no cycles here: **what the order and the alignment are worth in time is not measured yet.**

| program | `-O1` before | after | clang -O1 | `-O2` before | order alone | order and alignment | clang -O2 |
|---|---:|---:|---:|---:|---:|---:|---:|
| `bits` | 2110 | 1915 | 1117 | 2111 | 1916 | 1915 | 1117 |
| `bytes` | 1996 | 1713 | 932 | 1997 | 1713 | 1713 | 378 |
| `collatz` | 1212 | 1215 | 946 | 1211 | 1212 | 1212 | 947 |
| `crc32` | 1605 | 1548 | 1194 | 1606 | 1548 | 1566 | 819 |
| `fib` | 1165 | 1166 | 750 | 1166 | 1167 | 1166 | 889 |
| `interp` | 4426 | 4407 | 2792 | 4426 | 4408 | 4407 | 2792 |
| `matmul` | 2664 | 2343 | 2348 | 2666 | 2345 | 2343 | 992 |
| `queens` | 260 | 266 | 666 | 261 | 266 | 266 | 229 |
| `sieve` | 2229 | 2139 | 1425 | 2232 | 2140 | 2140 | 1067 |
| `smallarr` | 201 | 201 | 123 | 201 | 202 | 201 | 123 |
| `sort` | 735 | 691 | 714 | 736 | 691 | 691 | 711 |
| `strhash` | 2062 | 1978 | 1722 | 2063 | 1980 | 1979 | 1723 |
| `swap` | 165 | 162 | 108 | 165 | 162 | 162 | 108 |
| `trees` | 3167 | 3168 | 2327 | 3164 | 3164 | 3164 | 2389 |
| `vec3` | 140 | 136 | 148 | 140 | 136 | 136 | 148 |

The order takes 3.8% fewer instructions at `-O1`, by the geometric mean. What it takes away is the jump at the end of a trip, so the programs of
short loops gain most. `queens` runs 2% more, which has not been looked into; its loops may go round less often than the eight times the estimate takes for every loop.
The alignment's own cost shows in `crc32`, whose outer loop runs through the inner one's padding each time.

The code of the fifteen is 6,924 bytes before, 6,960 in the new order and 7,128 with the alignment. Compiling them takes 6,973 million
instructions where it took 6,968 at `-O1`, and 7,008 where it took 6,974 at `-O2`.

`ld` keeps what the alignment needs: in the programs that have an aligned loop, every function is at the same address modulo 32 in the program as in
its object, linked after an odd word and with `-dead_strip` too.
