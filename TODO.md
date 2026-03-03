# OLLMERGE TODO

## Scope

This analysis is based on the current code in:

- `src/passes/MergeFunction/*`
- `src/Core/*`
- `scripts/build*.sh`, `scripts/test*.sh`
- `docs/*`

Goals of this file:

1. Separate hard safety constraints that should stay in place.
2. Separate constraints that can be gradually expanded.
3. Provide a phased roadmap with clear done criteria.

---

## 1) Safety-Critical Constraints (should remain)

### 1.1 Exclude EH paths and special CFG constructs

Current status:

- `isUnsupportedFunction` excludes `personality`, EH pads, and EH instructions.
- `isEHInstruction` includes `landingpad`, `catch*`, `cleanup*`, `resume`, `invoke`, `callbr`.

Files:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`
- `src/Core/IRUtils.cpp`

Why this should stay:

- Merge/wrapper/flatten currently does not model unwind semantics.
- Enabling this too early can introduce hard-to-debug runtime correctness issues.

---

### 1.2 Exclude `musttail`

Current status:

- `isUnsupportedFunction` rejects when it sees `CallInst::isMustTailCall()`.

File:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Why this should stay:

- `musttail` requires strict ABI and tail-frame guarantees.
- Current dispatcher/wrapper flow does not guarantee these constraints.

---

### 1.3 Exclude non-sized/non-regular IR types

Current status:

- Signature checker only accepts `isSized()`.
- Explicitly rejects `void/token/label/metadata/x86_amx` in type checks.

File:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Why this should stay:

- Slot ABI (`i8*`) is only safe with typed loads/stores for well-sized types.

---

### 1.4 Keep strict dedup safety gates

Current status:

- Dedup rejects many risky instruction/call patterns: EH, alloca, phi, inline asm, convergent, returns_twice, token intrinsics.

Files:

- `src/passes/MergeFunction/MergeFunctionFlattenValidation.cpp`
- `src/passes/MergeFunction/MergeFunctionFlattenDedup.cpp`

Why this should stay:

- Current target is correctness-first behavior.
- "More merging" must not come at the cost of semantic breakage.

---

## 2) Constraints That Can Be Expanded Later

### 2.1 Vararg is not supported

Current status:

- Directly rejected by `F.isVarArg()`.

File:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`

Impact:

- Common C variadic patterns (`printf`-style wrappers) cannot be merged.

Expansion options:

- Add dedicated ABI marshalling for variadic calls.
- Or support a constrained subset behind a feature flag.

---

### 2.2 Function-pointer escape / indirect call not supported

Current status:

- `hasOnlyDirectCalleeUses` requires direct-callee usage chain.
- `rewriteInternalCallsToDispatcher` rewrites only `CallInst` with `getCalledFunction()!=nullptr`.

Files:

- `src/passes/MergeFunction/MergeFunctionUtils.cpp`
- `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Impact:

- Callback/table-dispatch code lowers merge coverage.

Expansion options:

- Add safe use-chain classification.
- Add trampoline or guarded callsite patching.

---

### 2.3 Runtime overhead from slot ABI

Current status:

- Wrapper/internal-call path allocates and stores each argument.
- Return value goes through return slot.
- Calls are padded to `GroupMaxArgs` with `nullptr`.

File:

- `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`

Impact:

- Increased instruction count and optimization pressure.

Expansion options:

- Add fast path for common small scalar signatures.
- Group by signature shape to reduce padding overhead.

---

### 2.4 Conservative canonicalization

Current status:

- Only `EarlyCSE` + optional `InstCombine` with threshold.
- Post-flatten canonicalization is intentionally skipped for stability.

Files:

- `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`
- `src/passes/MergeFunction/MergeFunction.cpp`

Impact:

- Some large merged IR may remain bloated.

Expansion options:

- Add post-flatten profile-based canonicalization (`safe/balanced/aggressive`).

---

### 2.5 Linux tests no longer run baseline binary

Current status:

- `scripts/test.sh` runs only obfuscated binary and compares to `expected.out`.
- Baseline compile/run is removed from test flow.

Files:

- `scripts/test.sh`
- `test/linux/check_lib.sh`

Impact:

- If `expected.out` is wrong, tests can still pass against wrong golden output.

Expansion options:

- Optional mode `TEST_VERIFY_BASELINE=1` to regenerate/verify expected output.
- Or add separate CI gate for golden drift detection.

---

### 2.6 Android toolchain warning noise

Current status:

- Android tests still use CMake `3.10.2`.
- "old CMake" warnings are frequent.
- NDK metadata emits `riscv64` invalid ABI warnings.

Files:

- `scripts/build_android.sh`
- `scripts/test_android.sh`

Impact:

- Build logs are noisy and harder to inspect for real failures.

Expansion options:

- Upgrade CMake version in Android template flow.
- Filter known-benign warnings in test logs.

---

## 3) Technical Debt / Maintainability

### 3.1 Flatten rewrite logic is large and tightly coupled

Current status:

- `MergeFunctionFlattenRewrite.cpp` contains local dispatch setup, route planning, and operand portability checks in one large flow.

File:

- `src/passes/MergeFunction/MergeFunctionFlattenRewrite.cpp`

Impact:

- Harder unit-testing and slower code review for small fixes.

Expansion options:

- Split helpers into three layers:
  - route planning
  - state rewrite
  - operand remap

---

### 3.2 Small utility duplication remains

Current status:

- Payload filtering patterns are repeated across flatten/dedup/validation modules.

Files:

- `src/passes/MergeFunction/MergeFunctionFlattenUtils.cpp`
- `src/passes/MergeFunction/MergeFunctionFlattenValidation.cpp`
- `src/passes/MergeFunction/MergeFunctionFlattenDedup.cpp`

Expansion options:

- Reduce duplication via shared helpers, only where readability is preserved.

---

## 4) Execution Roadmap (proposed)

### Phase A - Hardening and observability (high priority)

- [ ] Add detailed skip-reason metrics (counter per gate).
- [ ] Add slot-ABI overhead metrics (arg slots / ret slots per function).
- [ ] Add stress tests for typed args/returns (struct, array, vector, long double).

Done when:

- Linux suite passes 100%.
- Android smoke tests pass.
- Logs provide enough metrics for before/after comparison.

---

### Phase B - ABI runtime overhead optimization

- [ ] Reduce unnecessary alloca/store/load in wrapper/internal-call paths.
- [ ] Evaluate grouping by signature shape to reduce `GroupMaxArgs` padding.
- [ ] Re-benchmark compile time and output/runtime size.

Done when:

- No test regressions.
- Measurable instruction-count/size reduction on representative cases.

---

### Phase C - Controlled feature expansion

- [ ] Add opt-in vararg support (`merge.vararg_mode`), starting with simple subset.
- [ ] Add opt-in function-pointer escape support with safe fallback-to-skip.

Done when:

- Dedicated test cases exist for each mode.
- Default configuration preserves current safety behavior.

---

### Phase D - Canonicalization profiles

- [ ] Add `safe|balanced|aggressive` profile for post-flatten canonicalization.
- [ ] Replace binary InstCombine behavior with budget-based policy.

Done when:

- Safe profile is default and stable.
- Aggressive profile is clearly marked and separately test-gated.

---

## 5) Immediate Next Tasks (quick wins)

- [ ] Add optional `expected.out` validation tooling to prevent golden drift.
- [ ] Clean Android logs by marking known-benign warnings.
- [ ] Ensure technical docs are fully aligned with slot ABI and safety gates.

