# EMIT — the array layer

A design for an optional layer above EMIT's IR for programs that compute with whole arrays. It fuses array
expressions, decides where arrays live, arranges the loops, and lowers the result to EMIT IR. **Nothing here is
built.** Each decision is logged in [`decisions.md`](decisions.md), D2763–D2782. Module: `org.emitcode.array`.

## 1. What it is for

A language with array expressions has work to do between its syntax tree and a loop: `y = a*x + y` must become one
loop that writes `y` where it lies. A back end sees loops and pointers, too late to know that two arrays are values
and cannot overlap, or that a temporary was never asked for. A front end that does the work itself does it once per
language, tangled with its emitter. nex is the example: 13,034 lines of emitter, which fuse, jam, outline threads and
dispatch to BLAS while also printing MLIR text.

**What it is.** A workspace member, `array/`, that depends on `ir` and `interp`. Nothing in EMIT depends on it, and
cmit neither links it nor pays for it (D2763). It has a builder, a text form, a verifier, a reference interpreter and
passes, so it can be used and tested with no language present.

**What it is not.**

- *Not a dialect framework.* The set of operations is closed, for the reasons in `design.md` § What EMIT takes from MLIR.
- *Not a general loop optimiser.* There is no polyhedral model. The loops it makes are simple, and it only arranges those
  and loops stated in the same form.
- *Not a vectoriser.* It shapes loops so that EMIT's vectoriser takes them (D2775).
- *Not a runtime.* Memory, threads, errors and BLAS come from the client (§ 6).

### Three users, on paper

| need | nex | Fortran | a tensor library in sysl |
|---|---|---|---|
| elementwise expressions as one loop | yes | yes | yes |
| sections with any stride, negative too | `a[n..1 by -1]` | `a(n:1:-1)` | slices, flips |
| storage order | first axis fastest | first axis fastest | last axis fastest, usually |
| assignment as if the right side were computed first | yes | F2023 10.2.1.3 ¶1 | copy semantics |
| strides that are no multiple of the element | field of a struct array | `a%x`; C descriptors hold byte multipliers | field of a record |
| arrays that may overlap | never, except windows of one `var` | `POINTER`, `TARGET` | two views of one tensor |
| failures in elements | overflow, zero divisor, range | none required | none |
| failures outside elements | shape, bounds, allocation | shape if checked, allocation | shape, allocation |
| order of a floating sum | blocks of 4096, then pairs | free for `SUM` and `REDUCE` | free, or in order |
| effects in elements | `print` in `@elemental` | `IMPURE ELEMENTAL` | none |
| product through a library | large ones | with a compiler option | yes |
| threads | only where written | `do concurrent` may | where asked |
| elements of two parts | complex | complex | complex |
| keeping a variable's storage on assignment | where extents agree | allocatable assignment | `out=` arguments |

Every feature below serves a row of this table. **Left out, since no column asks for it (D2782):** sparse and ragged
arrays, GPUs, automatic differentiation, scans, general tensor contraction (it is views, `reshape` and `matmul`),
sorting, and rank known only at run time.

`pack`, `filter` and the like need no operation of their own. They are a fold that counts, then a loop that carries a
position. nex emits them that way today.

## 2. The IR

### One skeleton, a third level

An array function is `Func[ArrayLevel]`: EMIT's own function skeleton at a new level, as each target's MIR is (D4). Its
operations are **every EMIT IR operation, plus the 20 below** (D2764). So blocks with parameters, `if`, `loop`,
locations, fused locations, the skeleton's verifier and the survival check come with it. A scalar computation beside
an array expression is just EMIT IR, and an array may be carried round a loop as a block parameter.

Today the verifier's skeleton and the survival check are generic over the level. The builder, parser and printer
are written for the IR alone, apart from the printing of locations. They have to be opened up first (§ 5).

### Types and shapes

| | |
|---|---|
| **element** | an EMIT value type (`f64`, `i32`), or a small record of them with a layout, `{f64, f64}`. A complex is such a record. A body gets a record's parts as separate scalars |
| **array value** | `[f64; %m, %n]`: an element type and a list of extents. Immutable |
| **place** | `place [f64; %m, %n]`: storage that holds an array, with a base pointer and a stride **in bytes** for each axis |

**An extent is a value, not a question mark** (D2766). `[f64; %m, %n]` names two `i64` values, or constants. Two
arrays have one shape when their extents are the same values. A program proves that once, by a check:

```
%bad = cmp.ne %n, %k
fail.if %bad, 3
```

From there on `%n` and `%k` are one value. MLIR writes `?` for an unknown extent, and each pass that needs equality must
recover it. Here equality is ordinary value numbering.

Indices and axes count from 0. A client whose language counts from 1 subtracts. No operation prefers a storage order:
a function's header says `order first` or `order last`, meaning which axis varies fastest. That fixes the **element
order**, used wherever order can be seen, and how a new array is laid out. There is no default.

### Values against memory

Array values have no address, so they never overlap and nothing changes them. Places are memory. `read` takes a value out of
a place, as it is at that point; `write` puts one in. The client writes only this form.

**Placement does not change the program into another type system** (D2767). It gives each array value a **home**, which
is a place or a new buffer `$t`, and inserts `copy` where it must. The operations stay what they were. This is register
allocation with arrays for values and buffers for registers. It is checked the same way, by a separate checker that
walks the placed function and asks, at every read, whether the home still holds that value.

### The operations

| operation | meaning |
|---|---|
| **making** | |
| `splat %x, [%m, %n]` | every element is `%x` |
| `elements %a, %b, …` | a rank-1 array of the scalars given |
| `unwritten [f64; %n]` | an array nobody wrote: its elements are unwritten bytes, as a fresh slot's are |
| **moving, with no arithmetic** | |
| `view %a (%i: %m, …) = [s₀, s₁, …]` | element `(i, …)` is `%a[s₀, s₁, …]`. Each subscript is `offset + step * i` for one of the new axes, or an offset alone. Of a value it gives a value, of a place a place |
| `reshape %a, [%p, %q]` | the same elements in element order, in other extents with the same product |
| `update %a, %v (%i: %m, …) = […]` | `%a` with the elements a view would name replaced by `%v`'s |
| **computing** | |
| `map at (%i, …) (%x = %a, …) -> T { … }` | one element for each index, by EMIT IR. All operands have the map's extents. It may give several arrays |
| `fold … over(axes) order(o) init %z { … } with (%acc, %t) { … }` | a reduction. The first region computes an element's contribution, the second combines |
| `matmul %a, %b` | the product of ranks 2×2, 2×1, 1×2 or 1×1, defined as a fold in order from zero. `lib` permits a library's rounding |
| `get %a[%i, …]` | one element. Allowed in bodies, at any index |
| **places** | |
| `read %p`, `write %p, %v` | the value in a place, and storing one |
| `put %x, %p[%i, …]` | store one element |
| `place %ptr, [extents], strides […]` | a place over the client's memory |
| `pointer %p` | its base pointer |
| **ownership** | |
| `adopt %ptr, [extents], strides […]` | an array value whose buffer the client hands over |
| `give %a` | the reverse: a pointer and strides the client now owns |
| `renew %a, [extents]` | an unwritten array, in `%a`'s own buffer where the extents agree and in a new one otherwise |
| **loops and failure** | |
| `nest (%i = %lo to %hi step k, …) { … }` | a counted loop nest over scalars, `get` and `put` (§ 4) |
| `fail.if %c, code (%v, …)` | if `%c`, the program fails here |

`call` is EMIT's, and may pass arrays: a parameter is `read` (the default: a value lent for the call), `inout` or `out` (a place),
or `own` (a value the callee may overwrite).

One `view` stands for slices, reversal, transpose, permutation, broadcasting, `spread`, a diagonal and an offset
origin, and two of them compose into one. One `map` stands for every elementwise operation, with `get` for shifts and
gathers. `min`, `any`, `minloc` and a sum of products are folds that differ in their regions (D2765). The composition of views is old: it is what Abrams
called *beating* in 1970, beside *drag-along*, which is fusion ([An APL Machine][apl]).

**A map says how it may run.** By default its elements run in any order, and its body may only compute, read, and fail. A body
that does more, such as calling a function that prints, needs `inorder`: element by element in element order. `par`
allows threads.

**A fold says its order (D2770).** There is no default.

| order | meaning |
|---|---|
| `seq` | element order, starting from `init` |
| `tree B z` | blocks of `B` consecutive elements, each folded in order from the identity `z`; then neighbours paired in rounds, an odd last one carried up; then `init` combined once |
| `any` | any order and grouping |

`tree` gives the same bits whatever the threads or vectors. nex's rule (its § 9.2.1) is a `tree` of 4096.

### Text form

It is EMIT's text form, with `array func`. The examples show the client's form unless they say otherwise.

**1. axpy, written in place.**

```
array func @axpy(%a: f64, %x: [f64; %n], %y: inout [f64; %n] noalias) order first {
    %old = read %y
    %new = map (%xe = %x, %ye = %old) -> f64 {
        %p = fmul %a, %xe
        %s = fadd %p, %ye
        yield %s
    }
    write %y, %new
    ret
}
```

Placement gives `%new` the home `%y`, since each element is read before it is written and no other is read. The
`write` then stores a value where it already is, and goes.

**2. Point distance, fused.** `sqrt((x2-x1)^2 + (y2-y1)^2)` arrives as six maps. After fusion:

```
%d = map (%a = %x1, %b = %x2, %c = %y1, %e = %y2) -> f64 {
    %dx = fsub %b, %a          #4:18
    %xx = fmul %dx, %dx        #4:24
    %dy = fsub %e, %c          #4:31
    %yy = fmul %dy, %dy        #4:37
    %s  = fadd %xx, %yy        #4:28
    %r  = fsqrt %s             #4:12
    yield %r
}
```

**3. A stencil over views:** `b[2..n-1] = 0.5 * (a[1..n-2] + a[3..n])`.

```
array func @sweep(%a: [f64; %n], %b: inout [f64; %n] noalias) order first {
    %few = cmp.slt %n, i64 2
    fail.if %few, 2
    %m = sub.wrap %n, i64 2
    %l = view %a (%i: %m) = [%i]
    %r = view %a (%i: %m) = [%i + 2]
    %w = view %b (%i: %m) = [%i + 1]
    %v = map (%le = %l, %re = %r) -> f64 {
        %s = fadd %le, %re
        %h = fmul f64 0.5, %s
        yield %h
    }
    write %w, %v
    ret
}
```

Written with `%a` for `%b`, the map would read elements an earlier trip had stored. Placement sees that the views of `%a` are not
read at the element written, and gives `%v` a buffer of its own.

**4. A matrix product.**

```
array func @mm(%a: [f64; %m, %k], %b: [f64; %k, %n], %c: out [f64; %m, %n] noalias) order first {
    %p = matmul %a, %b lib
    write %c, %p
    ret
}
```

Without `lib` it means exactly:

```
%u = view %a (%i: %m, %j: %n, %l: %k) = [%i, %l]
%v = view %b (%i: %m, %j: %n, %l: %k) = [%l, %j]
%p = fold (%x = %u, %y = %v) -> f64 over(2) order(seq) init f64 0.0 {
    %t = fmul %x, %y
    yield %t
} with (%acc, %t) {
    %s = fadd %acc, %t
    yield %s
}
```

**5. A sum with a stated order:** nex's `sum(x * y)`.

```
%s = fold (%xe = %x, %ye = %y) -> f64 over(0) order(tree 4096 f64 0.0) init f64 0.0 {
    %t = fmul %xe, %ye
    yield %t
} with (%acc, %t) {
    %r = fadd %acc, %t
    yield %r
}
```

**6. An `inout` window:** `scale(m[:, j], s)`, called and then inlined.

```
%col = view %m (%i: %r) = [%i, %j]        // a place, since %m is one
call @scale(%col, %s)

%old = read %col
%new = map (%e = %old) -> f64 { %t = fmul %e, %s  yield %t }
write %col, %new
```

(The real text form puts each operation of a body on its own line.)

### The verifier

Beside the skeleton's checks:

- every operand of a map has the map's extents, by value identity; a mismatch names both extents;
- a view's subscript uses at most one new axis, a view has a subscript for each source axis, and the view of a place uses every
  new axis, so that a broadcast place cannot be written twice;
- a body has no effect but `fail.if`, `get` and `reads`, unless its map is `inorder`; `trap` modes are refused in all
  bodies, with a message that says to use a `flag` mode and `fail.if`;
- a call in a body has a stated effect set;
- a fold's regions agree in type with `init`, and `tree` has a positive constant block and an identity;
- `put`, `write`, `inout` and `out` take places; `read` never takes an `out` place not yet written on every path;
- `own`, `give` and `renew` use up their array: no path uses it afterwards. This is the consumption rule of Futhark's uniqueness types
  ([Henriksen et al., 2017][futhark]), checked by the verifier and not asked of the client's types;
- in a placed function, the placement checker (§ 4).

## 3. Semantics

**The meaning of an array function is its plain lowering (D2778).** Each operation runs alone, in the order written, into a fresh
buffer, by loops in element order. That lowering is small, has no choices in it, and gives EMIT IR, whose own
interpreter then says what happens. The reference interpreter of this layer *is* the plain lowering run by `interp`. So
there is one semantics, not two that could disagree. Every pass is held to refine it.

**Elements and poison.** An element is an EMIT value, and poison is per element. A map over a poison element gives what
the body gives. Poison in an extent, a view's offset, an index, or a `fail.if` condition is undefined behaviour.

**Undefined behaviour** is EMIT's list, `noalias` included, and three items more: a negative extent, an index of `get` or `put` or a subscript of a
view outside its axis, and in an `independent` nest one iteration touching an element that another
writes. The interpreter reports each. A client that wants a check writes a `fail.if`. A negative extent is an error on purpose: Halide left it undefined in both
senses, and it became one of the bugs that writing its semantics down exposed ([Reinking et al., § 10][halide-sem]).

**Zero extents.** A map or a nest over an empty shape does nothing and fails nowhere. A fold of nothing is `init`, in every order. The base pointer
of an empty place is never used and may be null.

**Overlap (D2771).** Values cannot overlap. Two places may, unless one of these holds: one has the `noalias` promise, exactly
EMIT's (D2330); they are different buffers; or they are views of one place whose subscripts on some axis cannot meet. A `write` behaves as if the
whole value was computed first, whatever overlaps. That is Fortran's rule for assignment: evaluation occurs "before
any portion of the variable is defined" ([J3/24-007][f2023], 10.2.1.3 ¶1).

**Floating point.** Operations carry their modes as in EMIT. The layer never contracts, and reorders a fold only where its order
says so. A free order is a set of permitted results, as a NaN's payload is.

### Failures

This is where existing systems say least. MLIR's `linalg` page says it does not model code with side effects ([Linalg][linalg]).
A trap in a body is a side effect, so nex must keep trapping expressions out of fusion.

**A failure is not a trap.** `fail.if` calls the client's error hook, which does not return. It may end the program or unwind to
a handler, as nex's `longjmp` does.

**Failures are ordered point by point, not element by element (D2768).** A *failure point* is one `fail.if` in the text.
If elements of a map fail, the failure is the one at the **earliest point in the text** that any element fails at. If several fail there,
the first in element order supplies the operands. An element that fails does not run the rest of its body.

**So fusion keeps failures exactly, and needs no permission.** Take a map P and then a map C that reads it. Apart, all of P's
elements run first, so any failure in P wins over all in C. Fused, P's points stand before C's in the text, so any failure in P
wins over all in C. The two are the same. Under the usual rule, where the first failing *element* wins, they are not, and that is
why such expressions are thought not to fuse.

The machine code keeps one flag for each point:

```
for each element:
    t  = a * 3      f1 |= overflowed
    u  = b * 5      f2 |= overflowed
    r  = t + u      f3 |= overflowed
after the loop:  if f1 fail(…) else if f2 fail(…) else if f3 fail(…)
```

After a failure the loop goes on with wrapped values, which nobody sees. An operation that could do harm on them, such as a `get` whose
bounds check failed, a division, or a loop whose count was computed from them, stands under an `if`. Where a point's operands differ between elements, the
flag is replaced by the first failing element's index and operands.

**What it costs.** On this machine, for `a*3 + b*5 - c` over 10⁷ `int32`s, one loop with four flags takes 12.5 ms and four checked
loops take 18.0 ms (clang -O2, best of 40, at a load of 163, so only the direction is firm).

**Four limits.**

- *A body that may not end.* If P can fail, C is not fused into it when C holds a loop with no known count or a call that may not
  return. C could run forever before P's failure was reported.
- *A partial view.* If C reads only some of P's elements, P's failures in the others would vanish. P is fused only if it has no
  failure points.
- *Another element order.* If C reads P through a view that changes the element order, "the first element" would mean another one. P is then fused only if
  its points have operands that are the same for every element.
- *Effects.* An `inorder` map is never fused with anything that can fail.

**A check between two maps** is the common case: nex computes `a * 2`, then checks the shapes for `+ b`, then adds. Fusing moves the product's failures past the shape
check. So the branch where the check fails, which is cold, first runs P alone for its failures and then reports the shape. The order is kept, for some
code that never runs.

**A failure leaves places alone (D2769).** In `%v = map …; write %p, %v`, a failing map means `write` never ran, so `%p` holds
what it held. Writing `%v` straight into `%p` would break that. Placement may do so only where `%p` cannot be seen after a
failure, which the client says with `loose` on the place, or where the body cannot fail. Otherwise it has two ways out: a new buffer, or a
first loop that only checks and a second that only writes.

An ordinary `nest` is a loop. Its failures happen where they stand, and earlier `put`s remain. An `independent` one reports
failures as a map does, and leaves the elements it writes unspecified.

**Running out of memory** is not ordered against other failures. Fewer buffers mean fewer such failures, never new ones.

## 4. The passes

```
client → tidy → fuse → place → open → arrange → split → lower → EMIT IR
         values                  nests
```

Each pass is a function from a verified module to a verified module, can be run alone from the command line, and is checked
by comparison (below). None is needed for correctness: the plain lowering is always available.

| pass | does |
|---|---|
| `tidy` | value numbering, composition of views, folding of shape checks known to hold |
| `fuse` | joins maps, and maps into folds |
| `place` | gives each value a home |
| `open` | writes placed maps and folds as `nest`s |
| `arrange` | loop order, jamming, tiling |
| `split` | cuts `par` nests into work for threads |
| `lower` | nests to EMIT IR loops |

### Fusion

**Legal** for a producer P and a consumer C, a map or a fold, when all hold:

1. C reads P's elements through views alone, or through `get` at subscripts a view could state.
2. Nothing between them has an effect P's `reads` could notice, and no failure of P would move past a visible write, a call or an `inorder` map.
3. The limits of § 3 are respected.
4. Each element of P is still computed once. A broadcast that reads one element many times would repeat work, so it is fused only where P's
   body costs less than a load. Halide exposes that trade to the programmer as a schedule ([Ragan-Kelley et al., 2013][halide]); here the cost
   model decides.
5. If P has other readers, the fused map gives P's array as a further result. Maps with the same extents that share an operand are
   joined the same way.

A fold takes maps in, and is never fused into the map that reads its result. TVM has the same rule: reductions are sinks
([TVM][tvm]). No table of operator kinds is needed here, since there are only two kinds.

**Cost.** Fusing removes one stream of stores and one of loads for each temporary. It is refused when the joined body reads more arrays than
the target follows at once, or needs more registers than it has. Both numbers come from the target description.

**Left to EMIT:** common subexpressions and all arithmetic inside the body.

### Placement

For each array value, the first home that is legal, in this order:

1. the place a later `write` stores it to, so results are computed where they are wanted;
2. the home of an operand that dies here;
3. a buffer whose value is dead and whose extents are the same values;
4. a new buffer: on the stack if its size is a small constant, and otherwise from the client's allocator.

**Legal** means that no value still to be read from that home is overwritten. An operand may share the result's home when the body
reads it only at the element being written and no loop order can change that. A place's old value must also be safe under D2769.

Where no choice avoids it, a `copy` is inserted at the write, not at the read. A value carried round a loop has one home for all trips
where possible. Buffers end where their last reader does, on each path. Where two paths bring different homes to one point and nobody
writes afterwards, a pointer to either is passed on, and the buffer that was never made is a null that is freed for nothing.

**Against one-shot bufferization.** It decides in a similar greedy way, ordered by heuristics, and its documentation says that it "does not deallocate buffers", nor
handles recursive calls across functions ([Bufferization][bufferize]). A separate pass frees them, with ownership flags at run time and a cost in the number of buffers squared
where it cannot decide ([deallocation][dealloc]). Here homes and their ends are one decision.

**The checker** knows nothing of how homes were chosen. It walks forward with the set of (home, elements, value) facts that hold and refuses a read of a value whose home may
hold another, a leak, a double end, or a write to a place a failure would expose. It runs in every checked compile. A wrong placement is then
an internal error with a name, not a wrong number.

### Nests: order, jamming, tiling

`open` writes loops in a form that can still be reasoned about:

```
nest (%i = 0 to %n) independent {
    %xe = get %x[%i]
    %ye = get %y[%i]
    %p = fmul %a, %xe
    %s = fadd %p, %ye
    put %s, %y[%i]
}
```

**A client may write nests too (D2772).** nex's naive matrix product is a triple loop in the source, and nex jams it by a rule of its own.
Fortran's `do concurrent` is an `independent` nest. Both get the same passes as loops the layer made.

**Dependences** are found one axis at a time from subscripts of the form `offset + step * i`. Two accesses are apart, at a known distance, or unknown, and unknown stops the
change. That covers the accepted cases of nex's own rule. Polly's documentation shows what the general way asks for: it extracts kernels from
LLVM IR and needs canonicalised loops first ([Polly][polly]). Here the loops start out clean.

| change | legal when |
|---|---|
| reorder loops | no dependence is reversed; no failure or effect inside; a `seq` fold keeps the order of its own elements |
| jam by `u` | as for moving the outer loop inside, for `u` trips |
| tile | as for reordering every loop in the band |
| jam the blocks of a `tree` fold | always: blocks are independent by definition |

A nest that can fail is first **versioned**: one test before it proves that no bounds check inside can fail, and the original follows for
when it can. nex does this for its jam.

**Jamming the blocks of a sum** (D2780) costs nothing in bits. Each block is a chain of additions that must wait for one another, so one block at a time
leaves the machine idle. Eight blocks at once give the same bits. On nex's `dot` size (10⁷), the same C written both ways takes 5.8 ms and 3.8 ms with identical
results (clang -O2, no contraction, best of 40, load 163). nex does not do it today.

**Cost (D2774).** A nest's time is the larger of two numbers: the work of the core, and the bytes it must fetch from beyond the cache over the
rate they arrive. Jamming and tiling reduce the first, or the number of times an array is fetched. nex's own measurements are the test. Jamming its naive `gemm` by
two took 113 ms to 84 ms, since its 8 MB matrices are read again and again from cache. The same change made `gemv` slower: its 128 MB matrix is read once, from memory,
and a second stream does not help. The model must say yes to the first and no to the second. Where extents are not known, the test is
made at run time.

Tiling is wanted only for products below a library's threshold, or with no library. It comes last.

### Threads

Only an operation marked `par` is ever split, because a client may run one process per core (D2773).

The nest's body becomes a function of its own, taking a range of trips. Ranges cover the outermost loop, or whole blocks of a `tree` fold. So
the result has the same bits for any number of threads. `any` folds are split as a `tree` too.

A thread never fails. It records its earliest failure point and element, and the starting thread calls the error hook after
all have finished. So the failure reported does not depend on the schedule, and no unwinding crosses a thread.

### How the passes are checked

EMIT's way (D1380, D272), one level up:

- **After every pass**, in checked builds, the function before and after is lowered plainly and run by the interpreter on sampled arguments. Samples have extents 0, 1, 2, a
  vector's width and one more, unequal extents, negative strides, overlapping places where no promise forbids it, poison elements, and integers at
  the edge of overflow. The outcome after must be one the function before allows.
- **Free float orders are tested exactly.** On elements that are small whole numbers every order of a sum gives the same bits. EMIT gives such functions
  no samples today (D2571) and could use this too (D2779).
- **Failures** are compared by point, operands and the contents of every place.
- **The placement checker** (above) and a mutation pass, which breaks each legality condition and expects a red test.
- **A fuzzer** that makes array functions, on the model of `fuzz/`.
- **The plain lowering itself** is held to expected values written by hand, and to gfortran's and nex's interpreter's answers, since nothing else would catch a mistake in it.

MLIR has had this from outside: an SMT-based validator found mismatches between its specification and implementation
([Bang et al., 2022][mlirtv]). A solver tier is possible here later. Sampling comes first because it needs nothing new.

## 5. Lowering to EMIT IR

An array parameter becomes a base pointer, its extents (each name once), and a stride for each axis whose stride the function's type does not fix.
axpy gives:

```
func @axpy(%a: f64, %x: ptr, %n: i64, %x.s0: i64, %y: ptr noalias, %y.s0: i64) effects(reads, writes) {
    %c0 = cmp.eq %x.s0, i64 8
    %c1 = cmp.eq %y.s0, i64 8
    %unit = and %c0, %c1
    if %unit {
        loop 'l (%i = i64 0) {
            %done = cmp.uge %i, %n
            if %done { break 'l }
            %off = mul.wrap %i, i64 8
            %px = ptr.add.inbounds %x, %off
            %py = ptr.add.inbounds %y, %off
            %xe = load f64, %px, align 8
            %ye = load f64, %py, align 8
            %p = fmul %a, %xe
            %s = fadd %p, %ye
            store %s, %py, align 8
            %i2 = add.wrap %i, i64 1
            continue 'l %i2
        }
    } else {
        // the same loop, stepping by %x.s0 and %y.s0
    }
    ret
}
```

- **Aliasing.** `noalias` passes down. New buffers are separate allocations.
- **Shape.** One innermost loop of one block, unit stride, accesses before the exit test: what `vectorise` takes.
- **Locations.** Each operation keeps its own. The loop's own operations carry the fused location of the maps they came from.

### What EMIT must gain

Ordered by what blocks most. The first group blocks the first stage.

| # | gap today | what is needed |
|---|---|---|
| 1 | the builder, parser and printer work only on the IR's level | make them generic over `Level`, as the verifier's skeleton is |
| 2 | `noalias` is a parameter's promise, dropped when the function is inlined; `allocates` is reserved, so two fresh buffers may alias as far as EMIT knows | an `independent` promise on `loop` (foreseen in D268), with its undefined-behaviour item and interpreter check as D970 demands; and `allocates` |
| 3 | the vectoriser takes only accesses that go up one element a trip | negative steps and small constant steps; a stride unknown until run time stays scalar, or is copied by this layer |
| 4 | no conditional store; `vec.load` and `vec.store` with masks are specified and not built | either; needed for masked assignment (`where`) |
| 5 | failure flags: `add.flag` and an `or` of its flags round a loop are ordinary operations, but no test shows the vectoriser takes them | tests, and prices. A64 has no vector overflow flag, so an add costs several instructions, and a 64-bit multiply has no vector form at all |
| 6 | `vec.reduce.*` specified, not built; no float `min` or `max` reductions; no division in vectors | all three |
| 7 | no alias classes | not needed: this layer states independence directly |
| 8 | calls keep a loop scalar | vector versions of `sin`, `exp` and the like, if a client supplies them. nex requires its scalar library's bits, so not for nex |
| 9 | no loop interchange, no parallel support | not needed in EMIT: both are done here |
| 10 | arm64 macOS objects only | ELF and x86-64, before nex can leave MLIR on Linux |
| 11 | `f16` is not interpreted | needed to check `real16` |

## 6. The hooks

A client passes one value of a trait, `ArrayHost`, to `lower` (D2776). Each method emits EMIT IR at the builder's position. So a hook can be a call of
a runtime function, or inline code. The layer names no symbol of its own.

| hook | asked for | default |
|---|---|---|
| `allocate(size, align)`, `release(ptr, size)` | a buffer. `allocate` answers a pointer and does not return on failure | none: a function that needs one is refused, by name |
| `fail(code, operands, location)` | a failure. Must not return | `trap` |
| `run(code, env, count)` | call `code(env, lo, hi)` on ranges that cover `0..count` once, on any threads, and return when all are done | one call, on this thread |
| `product(shape)` | for a `matmul lib`: `never`, `always`, or `when` a size is reached; then the call, given pointers and strides | `never` |

- **Allocation** sizes are computed with overflow checks. Too large is a failure with a code of its own.
- **Threads.** The client's runtime decides how ranges are handed out. nex's scheme, in which threads claim runs from a counter, fits behind `run` unchanged.
- **BLAS.** `product` learns extents, element type, strides, and whether each operand is transposed or conjugated, seen through its views. `c = alpha * (a @ b) + beta * c` is
  recognised by the layer and offered whole. `lib` is needed because a library rounds differently (D2777). Both paths are emitted when the
  size is not known.

## 7. nex, step by step

nex's front end, checker, typed IR, interpreter and runtime stay. The MLIR path stays the default until the new one passes
everything. A switch chooses, such as `nex build --arrays=emit`.

1. **Kernels (D2781).** Each fused expression, reduction and jammed nest becomes an array function, compiled by EMIT into an object. The MLIR text calls it as it calls the
   runtime today, with a pointer, extents and strides. Everything else stays in MLIR. This tests fusion, failures, order and speed on real programs. Its
   weakness is a call for every expression, which small arrays will feel.
2. **Whole functions** that hold only numbers and arrays, with their loops, views and `inout` parameters. Placement now does what bufferization did.
3. **`parallel`,** through `run`.
4. **Everything else,** strings, closures, files and C calls, emitted as EMIT IR.
5. **Default,** then removal of the MLIR path. Linux waits for gap 10.

| goes | lines today | becomes |
|---|---:|---|
| `emit_array`, `emit_array_fn` | 3,132 | builder calls; fusion, reductions and destinations are this layer's |
| `emit_parallel` | 1,366 | `par`, and the `run` hook; the claiming of work moves to the runtime |
| `emit_view`, `emit_shift`, `emit_pack` | 1,113 | `view`, `get`, a counting loop |
| `emit_blas` | 517 | the `product` hook |
| `emit_jam` | 500 | `arrange` |
| place words, launchers, the list of 22 passes | | places and the function interface |
| **stays, rewritten to build EMIT IR** | 6,406 | strings, structs, closures, ownership of counted objects, C calls, printing |

`tir_fuse.sysl` stays for the interpreter, which keeps computing operation by operation and is the oracle for failures. Arrays of strings, closures and structs that hold them stay in
the runtime's counted heap. `tir_gemm` goes when the interpreter can share the recogniser.

**nex's rules, against this design.** Views as values, copies on writing, exclusive `inout`, `tree(4096)`, no contraction and trap order all come across unchanged. Two things improve:

- integer and `--fpe-trap` expressions fuse, with the same trap as today;
- an `@elemental` function that can trap fuses too, if it is inlined, ends, and has no other effect. Its body works out one code, and one `fail.if`
  at the end reports it, so the first failing element still wins as it does today.

**How it is judged.**

- *Right:* the 425 reference programs (the directory holds 433 today), the 107 in `testdata/v2`, and the leak tests, each byte for byte on both paths and against the interpreter.
- *Fast:* `bench/run.zsh` on a quiet machine, both paths in one job. Every kernel within 1.25× of `gfortran -O2`, which is nex's bar, **and** no slower
  than nex through MLIR beyond the spread between runs.
- *Lean:* the same count of large allocations as the Fortran twin.
- *New:* kernels for a fused integer expression, short arrays, and a fold along the second axis, which the present twelve do not cover.

EMIT is behind here, and it should be said. Its scalar code still runs slower than clang's: `bench.md`'s last table has it at 1.37× the cycles of clang -O2, both at `-O2`. The kernels are
loops EMIT vectorises, so they should do better than that. Nothing has been measured.

## 8. Against MLIR, for this use

| point | verdict | why |
|---|---|---|
| fusing what can fail | **better** | exact by D2768. nex had to leave its integer expressions unfused, and MLIR's own fusion pass computed elements twice when a body could trap (nex `PLAN.md`) |
| order of a reduction | **better** | part of the operation. nex could not use MLIR's parallel reductions, since their order follows the thread count |
| shape equality | **better** | value identity, against `?` |
| in-place decisions | **better designed, unproven** | one decision with its frees and an independent checker, against several passes: nex's list has 22 entries, with `canonicalize` four times and `cse` twice, to avoid copies |
| overlap and assignment | equal | flang's HLFIR reaches the same with `hlfir.assign` and an alias analysis ([HLFIR][hlfir]) |
| checking | **better** | every pass is run against a semantics. MLIR's checks are separate research tools |
| elementwise fusion itself | equal | the same loops result |
| views | equal | nex found MLIR's free, and so are these |
| jamming | **better** | here a pass. LLVM's is off by default, and nex found that turning it on did nothing for its `gemm` |
| failing safely in threads | **better** | recorded, not unwound |
| tiling, general affine loops | **worse** | MLIR has far more |
| targets, vector code | **worse** | LLVM has x86-64, ELF, GPUs and a mature vectoriser |
| maturity | **worse** | years of use by many, against a document |
| extending it | worse by choice | a closed set. A client's odd operation is a loop or a call |
| dependence for nex | **better** | one sysl library, against a toolchain nex must find and match |

## 9. The order of building

Each stage ends usable and tested. The first is the smallest worth having: it answers whether fused failures and good loops are real.

| stage | built | tested by |
|---|---|---|
| **1** | gap 1; the level, builder, verifier, text form; `map`, `fold`, `view`, `read`, `write`, `fail.if`; the plain lowering; `tidy` and `fuse`; placement for straight-line code; unit-stride loops | every operation and refusal by its exact message; round trips of the text; validation after each pass; axpy, point distance, dot and an integer expression against C twins |
| **2** | full placement: loops, branches, `renew`, `adopt`, `give`, `own`, calls; the checker | the checker's own mutation pass; counts of allocations; the fuzzer starts |
| **3** | gap 2; nex step 1 | nex's corpus on both paths; its bench |
| **4** | `nest`, `get`, `put`, order, jamming, versioning, block jamming; the cost model | jams `gemm`, leaves `gemv`; same bits before and after |
| **5** | `matmul`, `product`; `split`, `run` | 1 to 18 threads give the same bits; the interpreter's race detector on small counts; BLAS on whole numbers, where rounding cannot differ |
| **6** | gaps 3 to 6; nex steps 2 to 4 | the corpus, whole |
| **7** | tiling | measured against BLAS and against untiled |

A small tensor library in sysl, a few hundred lines, is written during stage 2 as the second client. Without one, "general" would mean "nex".

## 10. For the user

**1. May a nex trap promise only *that* a trap happens, not which one? — You no longer have to give that up. Recommended: keep today's rule.**
Under D2768 a fused integer expression reports exactly the trap the operations one at a time would. The price is one flag for each operation that can fail.

If you relaxed it anyway, programs would see this:

- `a * 2 + (a div b)` on `int32`, where one element overflows in `a * 2` and another has a zero divisor, prints `trap: int32 overflow` today. It could then print
  `trap: integer division by zero`, and `assert_traps(…, "overflow")` could fail.
- Which one is printed could change with the compiler version, the optimisation level or the array's length.
- A program with only one kind of failure, or none, would see no change. *That* it traps would never change.

What relaxing buys is one flag in place of several, and stopping soon after the failure. That is worth little.

**2. After a caught trap, may the assignment that trapped have changed its target? — Recommended: no, keep today's rule.** Today it has not, which I tested on both engines: after `v = v + 1`
overflows in an `inout` parameter, `v` holds its old elements. Keeping that costs a second loop or a buffer, only for expressions that can trap, and only where the target outlives the
trap: an `inout` parameter, a captured variable or a module-level one. Relaxing it would make those as fast as other assignments. A program would then see some elements new, some old and
some wrapped, but only if it catches the trap and looks. Element-by-element loops keep their earlier writes, as now, either way.

**3. Build this before nex is redesigned, or after? — Recommended: stages 1 and 2 before.** They do not depend on nex's syntax or types, and what they show about failures and placement should inform a
redesign. nex step 1 is worth doing on the present nex, because its corpus is the best test there is.

**4. Should nex keep summing in blocks of 4096? — Recommended: yes.** It is what makes results independent of threads, and jamming blocks makes it faster at no cost in bits.

## Prior work

What is taken from each, and what is not.

- **APL, SaC.** Deferred operations and composed subscripts ([Abrams, 1970][apl]); folding one array loop into the next, and reuse of memory by reference counts ([Grelck and Scholz][sac]). Counts at run
  time are not taken: homes are decided by the compiler.
- **Futhark.** Fusion by algebra on a few operators, and uniqueness for updates in place. Its fusion must not move a producer past a point where its input is consumed ([2017][futhark]); value
  semantics gives that here, since an `update` makes a new value.
- **Halide.** The separation of what from when. Schedules written by hand are not taken: no user of the three writes one.
- **Polly, isl, Pluto.** The legality of loop changes by dependence. Not the general model: the loops here are rectangular.
- **TVM.** Reductions as sinks, and limits on a group's size.
- **MLIR `linalg`.** An operation that states its iteration space, and destinations for results. Not its mixture of tensors and memory in one operation set.
- **Fortran.** Assignment as if evaluated first, elements in any order ([J3/24-007][f2023], 10.1.4 ¶5, 10.2.1.3 ¶7), and `REDUCE` in any order (11.1.7.5 ¶5).
- **gfortran's scalarizer** makes the loop straight from the expression tree, with a temporary where the two sides depend on each other ([trans-array.cc][scalarizer]). It works an assignment at a time, so nothing
  is fused across statements.
- **flang's HLFIR** keeps expressions as values and inlines one elemental into the next, as `fuse` does.

[apl]: https://www.softwarepreservation.org/projects/apl/Papers/197002_An%20APL%20Machine-Abrams.pdf
[bufferize]: https://mlir.llvm.org/docs/Bufferization/
[dealloc]: https://mlir.llvm.org/docs/OwnershipBasedBufferDeallocation/
[f2023]: https://j3-fortran.org/doc/year/24/24-007.pdf
[futhark]: https://www.futhark-lang.org/publications/pldi17.pdf
[halide]: https://dspace.mit.edu/handle/1721.1/85942
[halide-sem]: https://arxiv.org/abs/2210.15740
[hlfir]: https://flang.llvm.org/docs/HighLevelFIR.html
[linalg]: https://mlir.llvm.org/docs/Dialects/Linalg/
[mlirtv]: https://doi.org/10.1007/978-3-031-13188-2_19
[polly]: https://polly.llvm.org/docs/UsingPollyWithClang.html
[sac]: https://core.ac.uk/download/35010179.pdf
[scalarizer]: https://gnu.googlesource.com/gcc.git/+/refs/heads/trunk/gcc/fortran/trans-array.cc
[tvm]: https://tvm.apache.org/docs/arch/fusion.html
