# OLLMERGE

`OLLMERGE` is an LLVM/Clang pass plugin for function-merge obfuscation.

It targets a practical pipeline:

1. IR pass: select functions, optionally split to near one-instruction blocks, merge into dispatchers.
2. Backend/object: isolate code with basic-block/function sections.
3. Link: shuffle `.text*` sections with LLD and rely on relocation fix-up.

The plugin is implemented for LLVM/Clang 19 and loaded through New Pass Manager with `-fpass-plugin`.

## Architecture

High-level flow:

1. Candidate selection through `MergeFunction` pass
2. Optional pre-merge splitting with `split_before_merge`
3. Dispatcher build through `__ollmerge_merged_<group-index>` per group
4. Wrapper rewrite where original functions call dispatcher with selector
5. Optional dispatcher canonicalization with `canonicalize_dispatcher`
6. Optional flatten to state-machine cases with `flatten_dispatcher`
7. Optional strict shape dedup with `shape_dedup_all`

Core source files:

- `src/passes/MergeFunction/MergeFunction.cpp`: pipeline orchestration
- `src/passes/MergeFunction/MergeFunctionDispatcher.cpp`: dispatcher build, wrapper rewrite
- `src/passes/MergeFunction/MergeFunctionFlatten.cpp`: flatten + dedup orchestration
- `src/passes/MergeFunction/MergeFunctionFlattenRewrite.cpp`: grouped rewrite logic
- `src/passes/MergeFunction/MergeFunctionFlattenDedup.cpp`: dedup safety/shape keys
- `src/passes/MergeFunction/MergeFunctionOptions.cpp`: YAML config loading
- `src/passes/MergeFunction/MergeFunctionUtils.cpp`: selection/signature/annotation helpers

## Requirements

Toolchain expected by scripts:

- `clang-19`
- `clang++-19`
- `ld.lld` or `ld.lld-19`
- `opt-19`
- `cmake`
- `ninja`
- `git`

Recommended: use Docker setup in this repository.

## Quick Start Docker

```bash
docker compose up -d dev
docker compose exec dev bash
cd /ollmerge
./scripts/build.sh
./scripts/test.sh
./scripts/bench_linux.sh
./scripts/build_android.sh
./scripts/test_android.sh
```

Build output paths:

- Linux plugin: `build/linux/libOLLMERGE.so`
- Linux config: `build/linux/config.yaml`
- Android plugin: `build/android/libOLLMERGE.so`
- Android config: `build/android/config.yaml`

## Build

Inside container or a host with the same toolchain:

```bash
./scripts/build.sh
```

What it does:

1. Configures and builds plugin via CMake/Ninja.
2. Copies `config/config.yaml` next to plugin output.

## Usage

### Compile + link manually

Compile object with plugin and section isolation:

```bash
clang-19 -O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fpass-plugin=/ollmerge/build/linux/libOLLMERGE.so -fbasic-block-sections=all -ffunction-sections -fdata-sections -c test/linux/cases/merge_wrapper_basic/test.c -o out.o
```

Link with LLD and section shuffle:

```bash
clang-19 -fuse-ld=lld out.o -Wl,--gc-sections -Wl,--shuffle-sections=.text*=0 -o out.obf
```

Run:

```bash
./out.obf
```

### Runtime config location

The plugin reads YAML from a fixed path near plugin `.so`:

- `build/linux/config.yaml`
- `build/android/config.yaml`

`./scripts/test.sh` automatically copies each case config into `build/linux/config.yaml` before compiling that case.
`./scripts/test_android.sh` uses `build/android/config.yaml` from the Android plugin output.

## Configuration

Main config file format:

```yaml
merge:
  enabled: true
  all_functions: true
  use_annotations: true
  whitelist: []
  blacklist: []
  min_functions: 2
  max_functions: 0
  split_before_merge: true
  canonicalize_dispatcher: true
  flatten_dispatcher: true
  shape_dedup_all: true
```

Detailed field explanation with examples is in:

- `docs/CONFIGURATION.md`
- includes field by field examples
- includes pseudo code for selection flow

### Selection precedence

Function selection order is deterministic:

1. If function name is in `blacklist`: reject.
2. If `whitelist` is not empty: only names in `whitelist` are accepted.
3. Else if `use_annotations=true` and function has annotation `mergefunction`: accept.
4. Else follow `all_functions`.

Notes:

- `min_functions` is applied after filtering.
- If selected count `< min_functions`, pass skips merge for that module.
- `max_functions: 0` merges the whole selected set into one dispatcher.
- `max_functions: N` shards the selected set into dispatcher groups of at most `N` functions.

## Testing

Primary suite:

```bash
./scripts/test.sh
./scripts/test_android.sh
```

Benchmark suite (Linux, crypto targets linked from test cases):

```bash
./scripts/bench_linux.sh
```

Benchmark target links:

- `benchmark/targets/crypto_* -> test/linux/cases/crypto_*`

Benchmark outputs:

- `benchmark/results/<timestamp>/summary.csv`
- `benchmark/results/<timestamp>/summary.md`

This runs:

1. Linux case suite in `test/linux/cases/*`
2. Android case suite in `test/android/cases/*` (project is generated at runtime)
3. APK native symbol check for `__ollmerge_merged_`

Run via CTest:

```bash
cmake -S /ollmerge -B /ollmerge/build/ctest_linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=/usr/bin/clang-19 -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 -DCMAKE_PREFIX_PATH=/usr/lib/llvm-19/lib/cmake/llvm -DOLLMERGE_TEST_ENABLE_LINUX=ON -DOLLMERGE_TEST_ENABLE_ANDROID=OFF
ctest --test-dir /ollmerge/build/ctest_linux -R '^linux_full_suite$' --output-on-failure

cmake -S /ollmerge -B /ollmerge/build/ctest_android -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=/usr/bin/clang-19 -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 -DCMAKE_PREFIX_PATH=/usr/lib/llvm-19/lib/cmake/llvm -DOLLMERGE_TEST_ENABLE_LINUX=OFF -DOLLMERGE_TEST_ENABLE_ANDROID=ON
ctest --test-dir /ollmerge/build/ctest_android -R '^android_full_suite$' --output-on-failure
```

Case suite source:

- `test/linux/cases/`

Case suite documentation:

- `docs/TEST-SUITE.md`

## Test Case Layout

Linux case layout:

- `test/linux/cases/<case>/test.c`
- `test/linux/cases/<case>/config.yaml`
- `test/linux/cases/<case>/check.sh`
- `test/linux/cases/<case>/expected.out`

Android case layout:

- `test/android/cases/<case>/native-lib.cpp`
- `test/android/cases/<case>/check.sh`
- generated Android project lives in `test/android/.generated/` (not committed)

## Logging

Default plugin log (when `OLLMERGE_LOG_FILE` is not set):

- `OLLMERGE.log`

Per-case test logs:

- Linux plugin log: `test/linux/out/<case>/<case>.ollmerge.log`
- Linux build log: `test/linux/out/<case>/<case>.build.log`
- Android plugin log: `test/android/out/<case>/<case>.ollmerge.log`
- Android Gradle log: `test/android/out/<case>/gradle.build.log`

Important log lines:

- `MergeFunction: dispatchers=...`
- `MergeFunction: flatten_dedup_stats ...`

## Repository Layout

```text
config/
  config.yaml
include/OLLMERGE/
  Core/
  passes/MergeFunction/
scripts/
  build.sh
  build_android.sh
  bench_linux.sh
  test.sh
  test_android.sh
benchmark/
  targets/
  template/
  results/
src/
  Core/
  passes/MergeFunction/
test/
  linux/cases/
  android/cases/
docs/
  CONFIGURATION.md
  TECHNICAL.md
  TEST-SUITE.md
```

## Limitations

1. Merge supports sized first-class argument and return types (plus `void` return). Token/metadata/label and other non-sized special types are excluded.
2. EH-related functions are excluded.
3. Vararg uses fixed simple-safety mode; function-pointer escapes are handled via built-in wrapper fallback policy.
4. Side-effect dedup is strict by design for correctness.
5. `shape_dedup_all=true` is correctness-first, not guaranteed to reduce every repeated shape.

## References

- `docs/CONFIGURATION.md`
- `docs/TECHNICAL.md`
- `docs/TEST-SUITE.md`
