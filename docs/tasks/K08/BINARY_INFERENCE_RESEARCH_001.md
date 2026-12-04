# Binary inference realisation 001 — bounded host checkpoint

Disposition: **Draft/HOLD**. Independent experimental code, not an accepted K08 interface or an integrated model backend. Refs #1, #4, #5, #8, #9, #10, #11, #12. No task closure, reassignment, merge, or vendor patch.

## Provenance

- Accepted main: fcf54b8671035b3959e851d842bbf5c8e7ba2fe7.
- Pinned upstream: 56381e407c0ccfb3a6f71e668a27a901001d22ce.
- K04 #26: 2233fcf30c2f2c3389a0fa8ef697e913beb1805c, open and compilation pending.
- K05 #27: 86d0353876a1738d7651b5c63423a1e05e5cb1e2, open. Stack this research draft on K05, not main, to preserve the exact independent oracle and avoid claiming its admission.
- K08 #8 remains blocked on accepted K05. No runtime adapter or shared interface was changed.
- Final tested basis_lab.cpp Git blob: e0dd11dfb89b1d137794dbc442fa2c05b2091272; earlier single-shape run blob ab615a7311aa66928c4f0d706f17103d23d04135.
- Oracle file blobs verified after reconstructing the fetched text locally: reference/q1/q1_reference.h 523aade784070eea21837a1ce06c83b170d30bfd; reference/q1/q1_reference.cpp bfea43662833e2b422200da6f9d7a1c5dd609bcb.
- GitHub fetch verified final research source and both CSV blob identities. Full clone failed because DNS for github.com was unavailable in the execution container. No clean-checkout vendor/root-build requalification was executed. The original pinned vendor and task workflow are untouched.

## Implementation

One C++17 host primitive: B1/B2/B3, adaptive with inclusive residual-energy stops and true all-zero depth 0, FP32 serial recurrence and coefficient arithmetic. Thresholds .25/.1 are screening choices, not calibrated optima. Two unaligned-safe 64-bit loads per mask and XOR/POPC; native 18-byte weight groups, signed half scales, original FP32 activations, complete g128 groups, row offsets/padding, no per-row allocation. The encoder prepares once for all rows. Caller-owned vector scratch has fixed capacity of three planes, 64 bytes/group on this host; computed and consumed depth coincide in this implementation. Encoder scratch also includes a transient 128-float residual. No persistent cross-operation cache. Invalid shapes, thresholds, depth, non-finites, and nonzero adaptive energy underflow refuse; discard partial buffers on exceptions. Raw view pointers require actual readable storage and typed FP32 activation input. Native host endian, IEEE round-to-nearest with gradual underflow, not a GGUF parser. Only standalone synchronous host execution is supported.

## Reproduction and evidence

From a checkout of this branch on the tested Linux x86-64 host, with GCC and hardware POPCNT support:

```sh
g++ -std=c++17 -O3 -mpopcnt -fno-fast-math -ffp-contract=off -Wall -Wextra -pedantic -DK80_COMPARE_K05 -Ireference/q1 research/binary-inference-001/basis_lab.cpp reference/q1/q1_reference.cpp -o /tmp/basis_lab
/tmp/basis_lab test
/tmp/basis_lab bench
/tmp/basis_lab sweep
g++ -std=c++17 -O1 -g -mpopcnt -fno-fast-math -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -DK80_COMPARE_K05 -Ireference/q1 research/binary-inference-001/basis_lab.cpp reference/q1/q1_reference.cpp -o /tmp/basis_lab_san
/tmp/basis_lab_san test
```

Actual commands used the same Git-blob-verified source files in a local research directory and /tmp/k80-k05 rather than a full checkout; GCC 14.2.0, AMD EPYC 9V74 virtualized x86-64 host. Optimized and sanitizer test commands exited 0. Final source outputs:

```
PASS 129 hamming distances; 384 reconstructed row checks; 6 refusals; adaptive boundaries and zero
PASS K05 exact plane/depth and mask-dot comparison on same 384 rows
```

The 384 checks compare 32 deterministic matrices x 3 output rows x 4 modes, including 1–3 groups, odd view offset and row padding. Exact K05 coefficients/sign bytes/depth and mask-route outputs match; scalar reconstructed dots meet the K05 contribution-mass bound. The inherited 282-case suite is not counted as rerun here. ASan/UBSan passed this bounded suite, not exhaustive safety. Native x86-64 POPCNT instructions observed in earlier optimized binary via objdump; not CUDA SASS. Unknown model command exits 2 explicitly. Windows/MSVC not executed; portable popcount fallback not qualified on MSVC.

## Measured host experiment

Raw [host.csv](host.csv) (first run) and [sweep.csv](sweep.csv) (final run), synthetic xorshift32 seed 0x004b3035; five modes (0=scalar original-FP32 reference, 1–3=fixed, 4=adaptive); 18 shapes, 90 rows in sweep. Each timing is median of 15 warm measurements after one untimed warmup; single-thread execution, same deterministic inputs per shape, preallocated buffers. No GPU, no token generation, no real model. Stage medians may not add to median total. Allocation, initial fixture generation and validation outside measured calls are excluded; prepare/consume include their own validation. Timing order is fixed and not randomized, virtualized host noise and data-dependent scalar branching affect comparisons. Scalar baseline is deliberately simple original-FP32 math, **not optimized llama.cpp Q1 x Q8_0 or CUDA**. No headline runtime speedup may be inferred.

For 1024 x 4096, first run: B1 212.923 us and relative output L2 0.504826; B2 285.033 us / 0.271309; B3 361.899 us / 0.131529; adaptive 303.191 us / 0.386509. Adaptive depth histogram 0/13/19/0 across 32 groups; 51 actual planes versus 96 B3. Fixed scratch allocation remains 2048 bytes. B3 has the lowest error at this shape. Adaptive is slower than B2 and has higher output error at this setting; it is not on the measured frontier there. Relative output error is norm(y_mode-y_original)/norm(y_original), not activation residual or logit/perplexity quality. Small-row cancellation may produce large/nonmonotonic relative errors. All one-row shapes are slower than scalar reference; at four rows B1/B2 were faster in this particular run but B2 is close to parity; all four modes faster at 16 rows. These are sample observations, not portable crossover thresholds.

## Remaining gates and bounded owner continuation

No nvcc, cuobjdump, nvidia-smi, CUDA root or /dev/nvidia device was available. No local GGUF in supplied workspace; no authorized model weights were provided or downloaded. No positive sm_37 compile, actual CUDA backend, real-model token outputs, quality, coverage, decode throughput, memory, or inference state-reset tests. No dependency installs or machine changes. No actual model-selection/chat implemented; terminal tool is explicitly synthetic test/bench/sweep only.

1. Maintainer reviews K05 #27 independently; retain exact K05 oracle and acceptance criteria. Review K04 #26 independently; follow its BUILD.md native CUDA11.8 lane on the authorized owner machine. Build ggml-cuda and llama-completion, inspect k04-inspect-native, then test-backend-ops, preserve actual logs and SASS artifact/hash. Do not claim native code merely because configuration succeeds. See https://github.com/techrote/k80nsai/blob/2233fcf30c2f2c3389a0fa8ef697e913beb1805c/docs/tasks/K04/BUILD.md.
2. Complete K08 with accepted K05 and actual pinned source interception before Q8 conversion; device/stream/generation/eligibility/state/coverage contract remains sole K08 ownership. Adapt this host kernel only under that interface, then qualify native K09/K10/K11/K12 on one selected GK210. No speculative vendor changes from this checkpoint.
3. Verify authorized local small Bonsai GGUF identity/license/template, then K07 reference and K10 B1 real-model execution with nonzero coverage. Keep unsupported ops on explicit reference route. Proceed separately with 27B only when actual file, graph and memory permit. Matched model/template/prompts/settings/seed/offload/context, log all generations, latency and timing. Compare logits and quality before claiming useful speed. Complete the existing K17–K21 gates; no automated board stress.

**GO** for continued isolated host research (all four modes). **HOLD** for B1, B2, B3 and adaptive real-model/K80 inference. **NO-GO** for current acceleration, quality or production admission claims. Adaptive .25/.1 is specifically not supported as a preferred configuration by this synthetic large-shape result.
