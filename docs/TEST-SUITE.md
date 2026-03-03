# Test Suite Guide

This repository uses directory-based tests for both Linux and Android.

## Entry Scripts

Linux:

```bash
./scripts/build.sh
./scripts/test.sh
```

Android:

```bash
./scripts/build_android.sh
./scripts/test_android.sh
```

## Linux Cases

Case root:

- `test/linux/cases/`

Each Linux case directory contains:

1. `test.c`
2. `config.yaml`

Example:

```text
test/linux/cases/03_merge_wrapper_basic/
  test.c
  config.yaml
```

Per-case output:

- `test/linux/out/<case_name>/`

What `scripts/test.sh` checks per case:

1. compile and run baseline binary
2. compile and run obfuscated binary with plugin
3. compare baseline and obfuscated output
4. emit obfuscated LLVM IR (`*.obf.ll`)

## Android Cases

Case root:

- `test/android/cases/`

Each Android case directory contains:

1. `native-lib.cpp`
2. `check.sh`

Example:

```text
test/android/cases/01_merge_basic/
  native-lib.cpp
  check.sh
```

What `scripts/test_android.sh` does per case:

1. generate a minimal Android Gradle project under `test/android/.generated/<case_name>/`
2. inject case `native-lib.cpp`
3. build debug APK for `arm64-v8a`
4. extract `libnative-lib.so`
5. run case `check.sh` with case environment
6. store outputs in `test/android/out/<case_name>/`

## CTest Mapping

CTest creates one test per Linux case and one test per Android case:

- Linux: `ollmerge_test_linux_<case_name>`
- Android: `ollmerge_test_android_<case_name>`

Use labels to run one group:

- Linux group: `ctest --test-dir /ollmerge/build/ctest_linux -L linux --output-on-failure`
- Android group: `ctest --test-dir /ollmerge/build/ctest_android -L android --output-on-failure`

## Adding New Cases

Add Linux case:

1. create `test/linux/cases/<name>/`
2. add `test.c` and `config.yaml`
3. run `./scripts/test.sh`

Add Android case:

1. create `test/android/cases/<name>/`
2. add `native-lib.cpp` and `check.sh`
3. run `./scripts/test_android.sh <name>`

## Notes

- Generated Android project files are intentionally not committed.
