# Test Suite Guide

This project uses a directory-based test suite.

Each case is fully self-contained.

## Entry Script

Run all local cases:

```bash
RUN_CURL_SMOKE=0 ./scripts/test.sh
```

Run all local cases plus full curl regression:

```bash
RUN_CURL_SMOKE=1 ./scripts/test.sh
```

## Case Layout

Each case directory under `test/cases/` must contain:

1. `test.c`
2. `config.yaml`
3. `check.sh`

Example:

```text
test/cases/19_internal_call_rewrite/
  test.c
  config.yaml
  check.sh
```

Case index is tracked in:

- `test/spec.tsv`

## What `scripts/test.sh` validates per case

For each case:

1. copy `case/config.yaml` to `build/config.yaml`
2. compile baseline binary from `test.c`
3. compile obfuscated object with plugin
4. link obfuscated binary with LLD shuffle flag
5. run baseline and obfuscated binaries
6. compare output byte-for-byte
7. emit obfuscated LLVM IR (`*.obf.ll`)
8. copy plugin log to case output directory
9. source `check.sh` and run case-specific assertions

Output path per case:

- `test/out/<case_name>/`

## Assertion API available in `check.sh`

The script provides these helpers:

- `assert_eq actual expected msg`
- `assert_ge actual expected msg`
- `assert_gt actual expected msg`
- `count_merged_defs ll_file`
- `func_body_count_substr ll_file function token`
- `merged_body_count_substr ll_file token`
- `log_field_value log_file key`
- `log_flatten_field_value log_file key`

Useful environment variables in `check.sh`:

- `CASE_NAME`
- `CASE_DIR`
- `CASE_OUT`
- `CASE_LL`
- `CASE_LOG`
- `CASE_BASE_OUT`
- `CASE_OBF_OUT`

## Current Coverage Areas

The current case set validates:

1. pass enable/disable
2. `min_functions` gate
3. wrapper rewrite in merged functions
4. whitelist only / blacklist precedence
5. dispatcher sharding via `max_functions`
6. split on/off behavior
7. flatten on/off behavior
8. dedup on/off behavior (call and arithmetic related)
9. annotation-based selection on/off
10. unsupported candidate categories (`vararg`, escaped function pointer, unsupported signatures)
11. internal call rewrite to dispatcher recursion
12. canonicalize on/off configuration signaling
13. flatten default trap emission

See `test/spec.tsv` for exact case names.

## Adding a New Case

1. Create directory:

```text
test/cases/<NN_name>/
```

2. Add `test.c` with deterministic output.

3. Add `config.yaml` that isolates the feature you want to test.

4. Add `check.sh` with strict IR/log assertions.

5. Append one line in `test/spec.tsv`.

6. Run:

```bash
RUN_CURL_SMOKE=0 ./scripts/test.sh
```

## Curl Full Regression

When `RUN_CURL_SMOKE=1`, script additionally:

1. builds obfuscated curl in `test/out/curl_obf_build`
2. builds plain curl test harness in `test/out/curl_plain_test_build`
3. runs curl official Perl test runner from harness with obfuscated `src/curl`

This validates behavior at larger real-world scale, separate from focused unit-like case folders.

## Troubleshooting

### Case fails with runtime mismatch

1. Compare `*.base.out` vs `*.obf.out` in case output folder.
2. Check `*.log` for candidate selection and flatten stats.
3. Reduce config to minimal repro and keep only relevant functions in `test.c`.

### Case fails due to missing tool

Required by script:

- `clang-19`, `cmake`, `ninja`, `opt-19`, `ld.lld`

Use project Docker image if host environment lacks these binaries.