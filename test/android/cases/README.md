# Android Cases

Each case directory contains only core native test logic.

Required file per case:

- `native-lib.cpp`
- `check.sh`

Example:

```text
01_merge_basic/
  native-lib.cpp
  check.sh
```

Notes:

- JNI entry point must be:
  - `Java_com_goldberg_googletest_MainActivity_stringFromJNI`
- Android Gradle project files are copied from `test/android/template/` by `scripts/test_android.sh`.
- Generated files are written to `test/android/.generated/` and are not committed.
- `check.sh` receives:
  - `CASE_NAME`, `CASE_DIR`, `CASE_OUT`, `CASE_APP_DIR`, `CASE_APK`, `CASE_SO`, `NDK_NM`
