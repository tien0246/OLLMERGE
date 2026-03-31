# OLLMERGE TODO

This TODO was rewritten after a full read-through of:

- `src/Core/*`
- `src/passes/MergeFunction/*`
- `include/OLLMERGE/*`
- `scripts/*`
- `CMakeLists.txt`, `README.md`, `docs/*`
- test harness layout in `test/linux/*` and `test/android/*`

Goal: keep this file aligned with **actual current code**, not historical plan text.

---

## 1) Implemented Baseline (already in code)

- [x] Deterministic candidate selection with blacklist > whitelist > annotation > all-functions policy.
- [x] Safety gates for EH (`personality`, EH pad/instructions), `musttail`, token returns, and non-sized/special IR types.
- [x] Vararg support in fixed **simple-safety subset** (`vararg_complex` still rejected).
- [x] Internal direct-call rewrite to merged dispatcher + wrapper fallback behavior for non-direct/escaped patterns.
- [x] Flatten pipeline with PHI/reg demotion, state-machine rewrite, and strict grouped-shape validation.
- [x] Per-run observability metrics:
  - skip reason counters
  - slot-ABI counters (wrapper/internal arg/ret/padding slots)
  - flatten dedup stats
- [x] Large Linux case matrix + Android smoke flow.

---

## 2) Non-Negotiable Safety Boundaries (keep by default)

These are intentional correctness-first constraints and should stay default-on:

- [ ] Keep EH/unwind/musttail exclusion in `getUnsupportedFunctionReason`.
- [ ] Keep strict grouped-shape dedup rejection for risky instruction/call classes.
- [ ] Keep exclusion of token/metadata/label/x86_amx/non-sized ABI values.

Done when:

- No change weakens these gates without dedicated opt-in config and dedicated regression tests.

---

## 3) P0: Build/Test Reliability and Portability

### 3.1 Toolchain flag portability for basic-block sections

Current risk:

- `scripts/test.sh` and `scripts/bench_linux.sh` hardcode `-fbasic-block-sections=all`.
- Some LLVM/Clang 19 builds reject `all` but accept `labels`.

Tasks:

- [ ] Add compiler capability probe in scripts (`all` -> fallback `labels`).
- [ ] Surface selected mode in logs for reproducibility.
- [ ] Update README/docs examples to mention compatibility behavior.

### 3.2 Reduce hardcoded path assumptions

Current risk:

- Scripts and CTest commands assume `/ollmerge` and `/usr/bin/clang-19`.

Tasks:

- [ ] Add env overrides (`OLLMERGE_ROOT`, `CLANG_BIN`, `CLANGXX_BIN`, `LLVM_PREFIX`, etc.).
- [ ] Keep container defaults but make host usage first-class.
- [ ] Update docs with host + Docker path examples.

### 3.3 CTest/script coupling cleanup

Current risk:

- CTest entries invoke `/ollmerge/scripts/...` directly.

Tasks:

- [ ] Generate tests from `${CMAKE_SOURCE_DIR}` path instead of hardcoded absolute path.
- [ ] Keep Docker workflow intact while enabling portable CTest invocation.

Done when:

- Linux suite can run both in container and host without path edits.

---

## 4) P1: Verification Quality

### 4.1 Differential correctness mode for Linux test runner

Current state:

- `scripts/test.sh` validates obfuscated output against `expected.out`.
- No baseline binary run in the same flow.

Tasks:

- [ ] Add optional differential mode (`baseline vs obf`) in `scripts/test.sh`.
- [ ] Keep fast default mode, but enforce differential mode in CI/nightly.

### 4.2 Flatten correctness stress expansion

Tasks:

- [ ] Add focused regressions for grouped instruction rewrite edge cases:
  - operand portability and dominance
  - mixed local/entry dependencies
  - route/state mismatch rejection paths
- [ ] Add IR verifier checkpoints around heavy transform stages in debug test mode.

Done when:

- Rewrites that currently return `false` in edge paths have explicit regression coverage.

---

## 5) P2: Performance Roadmap

### 5.1 Slot ABI overhead reduction

Current state:

- Reuse exists for some internal-call arg slots.
- Wrappers still allocate/store/load per argument.

Tasks:

- [ ] Add signature-shape buckets to minimize padding (`GroupMaxArgs`) when grouping.
- [ ] Add scalar fast-path for common signatures to reduce slot churn.
- [ ] Extend slot reuse patterns where memory-safety permits.

### 5.2 Canonicalization policy is still fixed/minimal

Current state:

- `canonicalizeMergedDispatcher` runs EarlyCSE only.
- InstCombine is explicitly logged as `policy=fixed_off`.
- Post-flatten canonicalization is skipped.

Tasks:

- [ ] Either implement real canonicalization profiles or remove profile-like naming from docs/tests.
- [ ] If re-enabled, gate by explicit budget and per-case regression checks.

Done when:

- Canonicalization behavior in code, config fields, test naming, and docs are consistent.

---

## 6) P3: Feature Expansion (Opt-In)

### 6.1 Broaden vararg support beyond simple-safety subset

Tasks:

- [ ] Add explicit marshalling design for variadic forwarding (or formally document unsupported classes).
- [ ] Add targeted tests for each newly allowed vararg pattern.

### 6.2 Improve indirect-call/fn-pointer merge coverage

Current state:

- Direct internal calls are rewritten.
- Escape/indirect patterns rely on wrapper behavior and reduce merge coverage.

Tasks:

- [ ] Investigate guarded trampoline/callsite patching for safe subsets.
- [ ] Add metrics to quantify fallback frequency and lost coverage.

---

## 7) Maintainability Debt

### 7.1 Split `MergeFunctionFlattenRewrite.cpp`

Tasks:

- [ ] Extract route planning, validation, and emission into separate translation units.
- [ ] Keep behavior identical with golden IR/log regression before refactor.

### 7.2 Remove repeated payload/safety classification logic

Tasks:

- [ ] Centralize shared classification helpers used by:
  - `MergeFunctionFlattenUtils.cpp`
  - `MergeFunctionFlattenValidation.cpp`
  - `MergeFunctionFlattenDedup.cpp`

Done when:

- One source of truth for payload/safety categorization exists without readability loss.

---

## 8) Documentation Alignment Tasks

- [ ] Keep `TODO.md`, `README.md`, and `docs/TECHNICAL.md` consistent with code reality (especially vararg, indirect-call behavior, and canonicalization policy).
- [ ] Ensure test-case naming reflects implemented behavior (avoid profile names that imply unsupported config knobs).
- [ ] Document static config load semantics (`getPluginOptionsState()` is process-static).

---

## 9) Suggested Execution Order

1. P0 portability/reliability fixes.
2. P1 verification upgrades.
3. P2 performance work.
4. P3 feature expansion.
5. Maintainability refactors after coverage hardening.
