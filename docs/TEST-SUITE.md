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
3. `check.sh`
4. `expected.out`

Example:

```text
test/linux/cases/merge_wrapper_basic/
  test.c
  config.yaml
  check.sh
  expected.out
```

Per-case output:

- `test/linux/out/<case_name>/`
- plugin log: `test/linux/out/<case_name>/<case_name>.ollmerge.log`
- build log: `test/linux/out/<case_name>/<case_name>.build.log`

What `scripts/test.sh` checks per case:

1. compile and run obfuscated binary with plugin
2. emit obfuscated LLVM IR (`*.obf.ll`)
3. execute case `check.sh` for strict assertions (including expected output match)

`expected.out` is the golden expected runtime output for the case.

## Android Cases

Case root:

- `test/android/cases/`

Each Android case directory contains:

1. `native-lib.cpp`
2. `check.sh`

Example:

```text
test/android/cases/merge_basic/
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
7. write per-case logs:
8. plugin log: `test/android/out/<case_name>/<case_name>.ollmerge.log`
9. Gradle log: `test/android/out/<case_name>/gradle.build.log`
10. Gradle log: `test/android/out/<case_name>/gradle.build.log`

## CTest Mapping

CTest creates one test per Linux case and one test per Android case:

- Linux: `linux_<case_name>`
- Android: `android_<case_name>`

Use labels to run one group:

- Linux group: `ctest --test-dir /ollmerge/build/ctest_linux -L linux --output-on-failure`
- Android group: `ctest --test-dir /ollmerge/build/ctest_android -L android --output-on-failure`

## Adding New Cases

Add Linux case:

1. create `test/linux/cases/<name>/`
2. add `test.c`, `config.yaml`, `check.sh`, and `expected.out`
3. run `./scripts/test.sh`

Add Android case:

1. create `test/android/cases/<name>/`
2. add `native-lib.cpp` and `check.sh`
3. run `./scripts/test_android.sh <name>`

## Notes

- Generated Android project files are intentionally not committed.
