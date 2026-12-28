# Reckon v0.1 design

## Scope and architecture

Reckon is a pure numerical expression compiler, not a VM for an application
language. It has no awareness of Pigeon values, garbage collection, tensor
storage, unit registries, or GPU allocation. A front end resolves those
concerns before it emits numerical IR.

The parser uses precedence climbing. It emits instructions as it parses, with
no separate syntax tree, allocation, dynamic symbol resolution in the hot path,
or parser state retained in the finished program. The builder exposes the same
IR for callers that already have a syntax tree or symbolic expression.

## IR

A register is an instruction index, assigned monotonically. All operands must
refer to registers earlier than their consumer. Every instruction defines a
single double. Parameter instructions reference a prebound input slot; the
program has one root. Instructions are valid only in their originating plan.

The builder checks arities and rejects forward or invalid references. The
finalization passes run linearly over the buffer:

1. Mark root-reachable instructions in reverse order.
2. If requested, evaluate reachable builtin operations with constant operands.
   Callbacks are never folded.
3. Recompute liveness after folding.
4. Recognize constant, parameter, scale, offset and affine root shapes.

The mark/skip representation preserves register IDs, making debugging and
backend inspection simple. Compacting live instructions into dense registers
and reducing scratch storage are planned optimizations.

## Numerical semantics

The default does not change arithmetic operation grouping. Optimizations must
not silently replace x*0 with 0, x/x with 1, or introduce FMA. NaNs, signed
zeros, underflow/overflow, infinities and intermediate rounding can make these
changes observable. The API guarantees numerical values within the documented
floating-point environment; floating flags, errno and NaN payloads are not
promised. Optional constant folding explicitly moves arithmetic to plan
finalization.

A future fast-math policy should be separate from strict execution and should
describe exactly which assumptions it permits. Test every rewrite at boundary
values and with matching precision. A higher-level unit compiler may combine
exact rational constants before lowering; Reckon v0.1 does not implement
rational arithmetic or symbolic units.

## Backends

The VM interprets marked instructions in program order. A scratch slot for
each SSA register keeps the interpreter straightforward and avoids recursion.
The specialized executor recognizes a subset of plans and dispatches once per
batch. It executes the same operations (including operand orientation) and
does not require scratch or executable memory.

External backend integration is via the read-only finalized rk_program/code
representation in v0.1. There is no exported plugin ABI yet. The native
representation is version-specific, and must not be accepted from untrusted
serialized data. A backend may borrow the plan until destroyed or build its
own copy; callback contexts remain borrowed according to the frontend contract.

### Optional DynASM proposal

- Separate header / target, opt-in at build and runtime; no dependency in core.
- Start with x86-64 and AArch64 scalar arithmetic; preserve explicit FMA and
  libm calls with their native ABI. Reject unsupported plans and fall back
  to the VM; no pretend acceleration.
- Validate all opcodes, register IDs, operand arities, parameter bounds and
  code-size limits at the backend boundary. Do not emit arbitrary code from
  textual expressions or expose unchecked addresses. For custom callbacks,
  require an explicitly authorized host binding or fall back.
- Own executable mappings explicitly; obey platform executable-memory and
  W^X requirements, release mappings when plan handles are destroyed. Do not
  make execution permission available to writable code pages simultaneously.
- Preserve a debug map from register to instruction range; test disassembly
  and VM parity across exceptional values. No JIT is needed on unsupported
  platforms. The portable backend remains the correctness oracle.
- Measure compile latency and amortization separately. Do not JIT simple
  scale/affine programs that are already handled by compiled C kernels.

### Integration with Pigeon / tensio / hogshead

- Hogshead validates dimensions and resolves exact scales, then emits a scalar
  conversion function. It can use the programmatic builder exclusively.
- Numberwang supplies optional numerical primitives or future value types.
- Tensor IR can import the marked scalar instructions into a fused elementwise
  program. Shape, stride, ownership, aliasing and device lowering belong to
  the tensor planner, not the expression header.
- Pigeon can use a compiled plan for repeated scientific expressions without
  materializing intermediate arrays. An extension backend must not depend on
  Pigeon's GC or fibers.

## Ownership and failure

The user provides typed, suitably aligned, nonoverlapping storage; native
allocation is never performed. Instructions, programs and scratch are not
self-owning objects. Parse errors leave a non-executable program; rebuild it
with the same storage. Scalar output is unchanged on status errors. Batch
output may contain a successfully completed prefix when a callback fails.
Callbacks should not use a partially written output as a successful result.

The public API assumes pointer validity and honest array lengths as ordinary
C contracts. It is not a memory isolation boundary against invalid pointers
or a malicious callback. Independent concurrent executions use disjoint
workspaces and outputs; the program and callback bindings must remain immutable.
