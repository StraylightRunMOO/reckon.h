# reckon.h

**A small numerical expression compiler for C.**

[![CI](https://github.com/StraylightRunMOO/reckon.h/actions/workflows/ci.yml/badge.svg)](https://github.com/StraylightRunMOO/reckon.h/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![C99/C11](https://img.shields.io/badge/C-C99%20%2F%20C11-blue.svg)](CMakeLists.txt)

> Because sometimes you want to evaluate an expression without importing a
> programming language, a package manager, and half of the internet.

Reckon compiles mathematical expressions to a compact, inspectable register IR,
then executes them via a portable VM or specialized numerical kernels. Build
the same IR directly from C to support unit conversions, tensor planners,
simulation, calibration, or embedded formula engines.

**v0.1.0 is an initial, deliberately small implementation.** Native JIT, SIMD
intrinsics, additional scalar types and symbolic differentiation are roadmap
items, not features claimed to exist today.

## Features

- Single C99/C11 header, one implementation translation unit, only the C
  standard library and libm.
- No library-managed heap allocations in parsing, compilation or evaluation.
  Explicit caller-owned instruction and workspace buffers, checked capacities.
- ASCII mathematical syntax, right-associative exponentiation, bound parameter
  slots, built-in elementary functions, and custom numerical callbacks.
- Programmatic IR builder: no parser required for generated expressions.
- Optional builtin constant folding, dead-instruction elimination by liveness
  marking, and recognition of constant, identity, scale, offset and affine plans.
- Two execution backends: reference register VM and specialized C kernels.
  Automatic selection with explicit backend overrides for parity testing.
- Allocation-free scalar and row-major batch evaluation.
- Immutable finalized programs, reusable per-execution scratch; no TLS or
  mutable global state. Concurrent calls require reentrant custom callbacks.
- Explicit errors with parse byte offsets, bounded recursion and no runtime
  assertions for error handling.
- Inspectable native IR for future backend adapters (DynASM, tensor fusion).

## Quick start

Copy [include/reckon.h](include/reckon.h) into your project:

```c
#define RECKON_IMPLEMENTATION
#include "reckon.h"
#include <stdio.h>

int main(void)
{
    const char *const names[] = {"x", "y"};
    const rk_env env = {names, 2, NULL, 0};
    rk_instruction code[128];
    rk_program plan;
    rk_error error;
    double work[128], result;
    const double args[] = {3.0, 4.0};

    rk_status s = rk_compile(&plan, code, 128, "hypot(x,y) + sin(pi/2)",
                             &env, RK_FOLD_CONSTANTS, &error);
    if (s != RK_OK) {
        fprintf(stderr, "byte %zu: %s\n",
                error.offset, rk_status_string(s));
        return 1;
    }

    s = rk_eval(&plan, RK_BACKEND_AUTO, args, 2, work, 128, &result);
    if (s != RK_OK) return 1;

    printf("%.12g\n", result); /* 6 */
    return 0;
}
```

```sh
cc -std=c11 -pedantic -Wall -Wextra -Werror -O2 -ffp-contract=off \
   main.c -lm -o example
```

Include the declarations in as many translation units as needed; define
`RECKON_IMPLEMENTATION` in exactly one C translation unit. The declarations
are usable from C++ via C linkage; the implementation is C.

## Syntax

| Construct | Examples |
|---|---|
| Decimal literals | `42`, `.25`, `2.`, `1.2e-3` |
| Parameters | `x`, `velocity`, `z_1` |
| Constants | `pi`, `e` |
| Unary sign | `+x`, `-x` |
| Arithmetic | `+`, `-`, `*`, `/`, `%` (fmod), `^` (power) |
| Grouping | `(x+y)*z` |
| Function calls | `sin(x)`, `atan2(y,x)`, `fma(a,b,c)` |

Power is right-associative and binds more tightly than unary sign:
`2^3^2 == 512`, `-2^2 == -4`, `2^-2 == 0.25`.
Multiplication and division are left-associative. Explicit multiplication
is required. There are no assignments, branches, strings, implicit unit
multiplication, JSON, or scripting-language coercions.

Builtin functions:

- `abs`, `sqrt`, `exp`, `expm1`, `log` / `ln`, `log1p`, `log10`
- `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`,
  `cosh`, `tanh`
- `floor`, `ceil`, `trunc`, `round`, `min`, `max`, `hypot`,
  `fmod`, `pow`, `fma`

## Compile once, execute many times

```c
const char *const names[] = {"x"};
const rk_env env = {names, 1, NULL, 0};
rk_instruction code[32];
rk_program plan;
const double celsius[] = {0.0, 20.0, 100.0};
double fahrenheit[3];

if (rk_compile(&plan, code, 32, "x*(9/5)+32",
               &env, RK_FOLD_CONSTANTS, NULL) != RK_OK)
    return 1;

if (rk_eval_batch(&plan, RK_BACKEND_AUTO,
                  celsius, 3, 1, 3, NULL, 0,
                  fahrenheit, NULL) != RK_OK)
    return 1;
/* 32, 68, 212. The specialized affine backend needs no scratch. */
```

VM execution requires `rk_workspace_size(&plan)` doubles of scratch. A
specialized plan needs none. `AUTO` selects the specialization if available;
`VM` forces the reference path; `SPECIALIZED` returns `RK_ERR_BACKEND`
when no specialization is available.

Batch parameters are row-major (`row_stride` counts **doubles**, not bytes).
Input, output, workspace, and the plan's storage are disjoint by contract.
No implicit allocation or overlapping-buffer operation is supported in v0.1.

## Programmatic construction

Hogshead's future smoot-to-feet conversion could skip the parser completely:

```c
rk_instruction code[8];
rk_program plan;
rk_ref x, factor, root, args[2];

if (rk_program_init(&plan, code, 8, 1, 0) != RK_OK ||
    rk_emit_parameter(&plan, 0, &x) != RK_OK ||
    rk_emit_constant(&plan, 67.0 / 12.0, &factor) != RK_OK)
    return 1;

args[0] = x;
args[1] = factor;
if (rk_emit(&plan, RK_MUL, args, 2, &root) != RK_OK ||
    rk_program_finish(&plan, root) != RK_OK)
    return 1;
```

See [conversion.c](examples/conversion.c) for a complete runnable example.
The unit layer remains responsible for physical dimensions, exact rational
conversion factors and domain rules. Reckon just executes mathematics.

## Custom functions

Register a callback with arity 0–3 and borrowed user context. Parameters
are doubles; the function returns a status and writes its result on success.
Callbacks are never executed during constant folding.

```c
static rk_status cube(const double *a, size_t n, double *out, void *ctx)
{
    (void)ctx;
    if (n != 1) return RK_ERR_ARITY;
    *out = a[0] * a[0] * a[0];
    return RK_OK;
}

/* In the caller: */
const rk_function functions[] = {{"cube", 1, cube, NULL}};
const char *const vars[] = {"x"};
const rk_env env = {vars, 1, functions, 1};
/* Compile "cube(x)+2" with env. */
```

See [custom.c](examples/custom.c) for a complete example of contextual
calibration. User bindings override builtins, and callback context lifetime
is the caller's responsibility. Compilation does not retain symbol names
or environment arrays.

## Design and numerical contract

```text
          source text              generated IR
              |                          |
      bounded Pratt parser              builder
              +-----------+--------------+
                          v
                 register SSA instructions
                          |
            optional constant folding / liveness
                          |
                   kernel recognition
                    /               \
               register VM     specialized C
                    \               /
                     numerical output
```

Each instruction defines one register, references only earlier registers,
and is marked live if reachable from the return register. Dead instructions
are skipped, not physically compacted. Storage scales with the original IR;
the VM workspace is one double per emitted register. The optimizer is
intentionally conservative: no reassociation, cancellation, float algebraic
identities, callback folding, or implicit FMA.

- Arithmetic is `double`; standard IEEE-754 binary64, nontrapping floating
  point is the tested numerical environment. C/libm value semantics apply:
  invalid domains can produce NaN, division by zero can produce infinity,
  and overflow can produce infinity. They are not parse or runtime statuses.
- Compile and run in the C numeric locale for decimal parsing.
  Locale-independent decimal parsing is a planned improvement. Literal
  overflow or underflow-to-zero is an error; representable subnormals are
  accepted. Literals are limited to 127 bytes.
- `RK_FOLD_CONSTANTS` is opt-in. Folding evaluates constant builtin
  operations using the compilation floating-point environment, so do not
  rely on evaluation-time rounding mode, errno, or flags for folded nodes.
- Compile **without fast-math** and with implicit contraction disabled
  (`-ffp-contract=off` on GCC/Clang) for VM/specialization parity.
  Explicit `fma()` still requests one fused operation. NaN payloads,
  errno, floating-point exception flags, and cross-libm bitwise agreement
  are not part of the API contract.
- The native IR is a trusted in-process representation, not a wire format.
  Build through the checked API; do not mutate finalized plans or their
  instruction storage. Backends may inspect live opcodes and operands.
- The parser accepts byte-counted untrusted input with a 128-level nesting
  cap and bounded instruction storage. Callbacks are trusted application code;
  the engine is not a sandbox for arbitrary native functions.

More on the design and intended JIT boundary: [DESIGN.md](DESIGN.md).
See [ROADMAP.md](ROADMAP.md) for what is next.

## Build, test, install

CMake (3.16+):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRECKON_BUILD_BENCHMARKS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/reckon_calculator 'hypot(x,y) + sqrt(4)'
./build/reckon_conversion
./build/reckon_bench
cmake --install build --prefix ./install
```

Consumers can use `add_subdirectory(reckon.h)` / FetchContent, or
`find_package(reckon CONFIG REQUIRED)`. Link `reckon::reckon` for the compiled
static library, or `reckon::headers` for your own implementation TU.

| CMake option | Default |
|---|---|
| `RECKON_C_STANDARD` | 11 (99 also supported) |
| `RECKON_BUILD_TESTS` | ON at top level |
| `RECKON_BUILD_EXAMPLES` | ON at top level |
| `RECKON_BUILD_BENCHMARKS` | OFF |
| `RECKON_SANITIZE` | OFF |

No CMake? GNU Make is also supported:

```sh
make
make STD=c99 BUILD=build-c99 test
make sanitize
make threads
make BUILD=build-native CFLAGS="-O3 -march=native" bench
```

The tests use explicit runtime checks (also in Release), not assertions that
disappear under NDEBUG. They cover precedence, diagnostics and capacity
failures, builder validation, callbacks and partial-batch failure,
constant folding, IEEE edge values, VM/specialized parity, and 20,000
deterministic malformed-input stress cases, plus a POSIX concurrent-plan smoke test. CI is configured for GCC/Clang,
C99/C11, Linux/macOS and ASan/UBSan; see the workflow for the exact matrix.

## Initial benchmark

Local prototype measurement: AMD EPYC 9V74 x86-64 VM, GCC 14.2.0,
`-std=c11 -O3 -ffp-contract=off`, one thread, 262,144 doubles per batch,
120 repeats, process CPU time via `clock()`. Input/output each 2 MiB;
these are repeated, cache-warm runs, not DRAM bandwidth measurements.
Every batch output is checked against the corresponding C expression.
Direct C is a separately compiled comparator (no LTO).

| Operation | Portable -O3 (ns/item) | -O3 -march=native (ns/item) |
|---|---:|---:|
| Compile affine expression (per compilation) | 252.580 | 183.153 |
| Register VM: affine | 12.460 | 13.986 |
| Specialized C: affine | 0.227 | 0.189 |
| Direct C: affine | 0.209 | 0.187 |
| Register VM: sin/exp expression | 39.360 | 42.173 |

Single observed runs, not universal performance claims. The main takeaway is
that the specialized affine path approaches the direct loop on this workload,
without a JIT. Benchmark sources are in [bench/](bench/).

## License

MIT, copyright (c) 2026 StraylightRunMOO.

## Optional locale-independent numeric codec

Define `RECKON_USE_RADIX` in the implementation translation unit and
make Radix's include directory visible. Define `RADIX_IMPLEMENTATION` in
exactly one C translation unit (or link its implementation separately).
The standalone configuration remains unchanged. The optional parser
preserves the existing literal size limit and range-error policy.

```sh
make test-radix RADIX_INCLUDE=../radix.h/include STD=c11
```

Requires Radix v0.2 or compatible. Reckon retains expression lexical boundaries and strict malformed exponent handling; Radix converts only the bounded numeric token. The real-valued IR and native API are unchanged.

### Optional typed scalar SSA

`reckon_typed.h` compiles F64/C64 expressions directly to a typed immutable
scalar SSA program with caller-provided instruction storage and distinct
F64/C64 workspace arrays. Accepts `3+2i`, `exp(i*pi)`,
`abs(3+4i)`, `conj(z)`, `arg(z)` and `complex(re,im)`.
An imaginary suffix must be adjacent to its coefficient; binary operations
promote explicitly when either operand is complex. `sqrt(-1)` remains a
real-domain operation (NaN); use `sqrt(complex(-1,0))` for complex evaluation.
The existing scalar API is unchanged. This separate experimental front end
does not yet share scalar optimization, custom callbacks, or JIT.

Build with Radix and Mathbits complex operations available:
`make test-typed RADIX_INCLUDE=../radix.h/include MATHBITS_INCLUDE=../mathbits/include`.
