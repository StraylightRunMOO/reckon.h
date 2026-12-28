# Roadmap

## P0 — v0.1 portable foundation (implemented)

- Single C99/C11 header, caller-owned bounded instruction/storage buffers.
- Mathematical parser and programmatic SSA builder.
- Prebound slots, builtin functions, bounded native callbacks.
- Optional constant folding; dead instruction marking.
- Register VM and specialized constant/identity/scale/offset/affine kernels.
- Checked scalar and row-major batch API.
- Examples, parity/negative tests, deterministic parser stress, benchmarks,
  Make/CMake, MIT license and CI configuration.

## P1 — hardening and portable optimization

- Coverage reports, real coverage-guided fuzzing on CI, property-based tests
  with independent expression generators and math oracles.
- Locale-independent decimal conversion; literal/source/work limits and
  explicit numerical error policy. TSan callback/reentrancy tests.
- Compact live IR, liveness intervals and scratch slot allocation.
- Opt-in, semantics-tagged CSE/structural hashing; parameter specialization;
  more direct C kernels, including polynomial and domain-checked transforms.
- SoA/strided and in-place batch APIs with explicit alias policies.
- Benchmark compiler latency, amortization, memory footprint, scalar latency,
  cache/DRAM streaming and matched-accuracy results.

## P2 — multiple scalar types and expression utilities

- Type-aware SSA; f32/f64, integer, complex and optional Numberwang adapters.
- Validated custom function descriptors (purity, derivative, domain,
  vector implementation). No optimizer may infer callback properties.
- Composition, substitution, serialization only with versioned verification.
- Automatic differentiation (forward, then reverse if beneficial), intervals,
  symbolic derivatives and constrained expression generation.
- Constant-folding modes with explicit exact/approximate policy and diagnostics.

## P3 — optional native backend

- DynASM x86-64 prototype, then AArch64; explicit feature guards and fallback.
- Native executable mapping lifetime, W^X, code-size caps and diagnostics.
- Scalar ABI, then contiguous SIMD batches; alignment/stride/tail handling.
- Verify generated code and scalar/VM parity. Benchmark compile cost and
  execution across representative hardware; JIT only on demonstrated benefit.
- WASM/mobile builds use portable execution by default. Do not make a JIT
  a prerequisite for any frontend.

## P4 — Straylight ecosystem

- hogshead unit conversion plan lowering.
- Numberwang scalar/complex kernels.
- tensio and Pigeon tensor IR import and fusion.
- Optional GPU lowering based on the typed IR, without leaking device
  allocation into the core header.

No performance or feature claims for P1–P4 until implemented and tested.
