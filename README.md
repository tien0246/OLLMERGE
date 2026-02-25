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
3. Dispatcher build through `__ollmerge_merged_0` per group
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
- `perl` for curl full test

Recommended: use Docker setup in this repository.

## Quick Start Docker

```bash
docker compose up -d dev
docker compose exec dev bash
cd /ollmerge
./scripts/build.sh
RUN_CURL_SMOKE=0 ./scripts/test.sh
```

Build output:

- Plugin: `build/libOLLMERGE.so`
- Active config: `build/config.yaml`

## Build

Inside container or a host with the same toolchain:

```bash
./scripts/build.sh
```

What it does:

1. Configures and builds plugin via CMake/Ninja.
2. Copies `config/config.yaml` to `build/config.yaml`.
3. Ensures `test/curl` exists, uses submodule if available, otherwise clone.

## Usage

### Compile + link manually

Compile object with plugin and section isolation:

```bash
clang-19 -O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fpass-plugin=/ollmerge/build/libOLLMERGE.so -fbasic-block-sections=all -ffunction-sections -fdata-sections -c test/cases/03_merge_wrapper_basic/test.c -o out.o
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

- `build/config.yaml`

`./scripts/test.sh` automatically copies each case config into this path before compiling that case.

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
- includes profile examples for practical use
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
- `max_functions > 0` shards selected functions into multiple dispatchers.

## Testing

Primary suite:

```bash
RUN_CURL_SMOKE=0 ./scripts/test.sh
```

This runs all per-case tests in `test/cases/*` and checks:

1. baseline vs obfuscated runtime output equality
2. IR-level constraints via each case `check.sh`
3. plugin log invariants from `OLLMERGE.log`

Enable full curl regression:

```bash
RUN_CURL_SMOKE=1 ./scripts/test.sh
```

This additionally:

1. builds obfuscated curl binary
2. builds plain curl test harness
3. runs curl official test runner with obfuscated `src/curl`

Case suite specification:

- `test/spec.tsv`

Case suite documentation:

- `docs/TEST-SUITE.md`

## Test Case Layout

Each test case folder must contain:

- `test.c`
- `config.yaml`
- `check.sh`

Example path:

- `test/cases/19_internal_call_rewrite/`

`check.sh` is sourced by `scripts/test.sh` and can use helper assertions/functions provided there.

## Logging

Global plugin log:

- `OLLMERGE.log`

Per-case copied log:

- `test/out/<case>/<case>.log`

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
  test.sh
src/
  Core/
  passes/MergeFunction/
test/
  cases/
  spec.tsv
  curl/
  out/
docs/
  CONFIGURATION.md
  TECHNICAL.md
  TEST-SUITE.md
```

## Limitations

1. Only supported scalar signatures are merged: `int<=64`, pointer<=64, `float`, `double`.
2. Vararg and EH-related functions are excluded.
3. Side-effect dedup is strict by design for correctness.
4. `shape_dedup_all=true` is correctness-first, not guaranteed to reduce every repeated shape.

## References

- `docs/CONFIGURATION.md`
- `docs/TECHNICAL.md`
- `docs/TEST-SUITE.md`