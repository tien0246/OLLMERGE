#!/usr/bin/env bash
set -euo pipefail

ROOT="/ollmerge"
ANDROID_HOME_DIR="${ROOT}/.android"
ANDROID_SDK_ROOT="${ANDROID_HOME_DIR}/sdk"
ANDROID_JDK_ROOT="${ANDROID_HOME_DIR}/jdk-17"
ANDROID_NDK_VERSION="28.2.13676358"
ANDROID_CMAKE_VERSION="3.10.2.4988404"
GRADLE_VERSION="7.5.1"
GRADLE_BIN="${ANDROID_HOME_DIR}/gradle-${GRADLE_VERSION}/bin/gradle"
PLUGIN_SO="${ROOT}/build/android/libOLLMERGE.so"
TEMPLATE_ROOT="${ROOT}/test/android/template"
CASES_ROOT="${ROOT}/test/android/cases"
GEN_ROOT="${ROOT}/test/android/.generated"
OUT_ROOT="${ROOT}/test/android/out"
CTEST_DIR="${ROOT}/build/ctest_android"
NDK_ROOT="${ANDROID_SDK_ROOT}/ndk/${ANDROID_NDK_VERSION}"
NDK_NM="${NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-nm"
SDKMANAGER="${ANDROID_SDK_ROOT}/cmdline-tools/latest/bin/sdkmanager"
GRADLE_USER_HOME_DIR="${ROOT}/.gradle-user"
CASE_NAME="${1-}"

if [[ ! -d "${ROOT}" ]]; then
  echo "[FAIL] missing ${ROOT} mount" >&2
  exit 1
fi

if [[ ! -d "${CASES_ROOT}" ]]; then
  echo "[FAIL] missing ${CASES_ROOT}" >&2
  exit 1
fi

if [[ -z "${CASE_NAME}" ]]; then
  mkdir -p "${CTEST_DIR}"
  cmake -S "${ROOT}" -B "${CTEST_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=/usr/bin/clang-19 \
    -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 \
    -DCMAKE_PREFIX_PATH=/usr/lib/llvm-19/lib/cmake/llvm \
    -DOLLMERGE_TEST_ENABLE_LINUX=OFF \
    -DOLLMERGE_TEST_ENABLE_ANDROID=ON
  ctest --test-dir "${CTEST_DIR}" --output-on-failure -R '^android_full_suite$'
  echo "[OK] android_cases=all"
  exit 0
fi

if [[ ! -x "${SDKMANAGER}" ]]; then
  echo "[FAIL] missing ${SDKMANAGER}" >&2
  exit 1
fi

if [[ ! -x "${ANDROID_JDK_ROOT}/bin/java" ]]; then
  echo "[FAIL] missing ${ANDROID_JDK_ROOT}/bin/java" >&2
  exit 1
fi

if [[ ! -d "${NDK_ROOT}" ]]; then
  echo "[FAIL] missing ${NDK_ROOT}" >&2
  exit 1
fi

if [[ ! -f "${PLUGIN_SO}" ]]; then
  echo "[FAIL] missing ${PLUGIN_SO}" >&2
  exit 1
fi

if [[ ! -x "${GRADLE_BIN}" ]]; then
  echo "[FAIL] missing ${GRADLE_BIN}" >&2
  exit 1
fi

if [[ ! -d "${TEMPLATE_ROOT}" ]]; then
  echo "[FAIL] missing ${TEMPLATE_ROOT}" >&2
  exit 1
fi

if [[ -n "${CASE_NAME}" && "${CASE_NAME}" != "__all_cases" && ! -d "${CASES_ROOT}/${CASE_NAME}" ]]; then
  echo "[FAIL] missing case: ${CASES_ROOT}/${CASE_NAME}" >&2
  exit 1
fi

if [[ "${CASE_NAME}" == "__all_cases" ]]; then
  mkdir -p "${GEN_ROOT}" "${OUT_ROOT}"
  find "${GEN_ROOT}" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
  find "${OUT_ROOT}" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
  case_dirs=("${CASES_ROOT}"/*)
elif [[ -n "${CASE_NAME}" ]]; then
  case_dirs=("${CASES_ROOT}/${CASE_NAME}")
else
  case_dirs=("${CASES_ROOT}"/*)
fi

mkdir -p "${GRADLE_USER_HOME_DIR}" "${GEN_ROOT}" "${OUT_ROOT}"

export HOME=/tmp
export JAVA_HOME="${ANDROID_JDK_ROOT}"
export GRADLE_USER_HOME="${GRADLE_USER_HOME_DIR}"
export ORG_GRADLE_JAVA_HOME="${ANDROID_JDK_ROOT}"
export PATH="${ANDROID_SDK_ROOT}/platform-tools:${PATH}"

for case_dir in "${case_dirs[@]}"; do
  if [[ ! -d "${case_dir}" ]]; then
    continue
  fi

  case_name="$(basename "${case_dir}")"
  case_src="${case_dir}/native-lib.cpp"
  case_check="${case_dir}/check.sh"
  app_dir="${GEN_ROOT}/${case_name}"
  case_out="${OUT_ROOT}/${case_name}"
  apk_path="${app_dir}/app/build/outputs/apk/debug/app-debug.apk"
  extracted_so="${case_out}/libnative-lib.so"
  case_log="${case_out}/${case_name}.ollmerge.log"
  gradle_log="${case_out}/gradle.build.log"

  if [[ ! -f "${case_src}" ]]; then
    echo "[FAIL] missing ${case_src}" >&2
    exit 1
  fi
  if [[ ! -f "${case_check}" ]]; then
    echo "[FAIL] missing ${case_check}" >&2
    exit 1
  fi

  rm -rf "${app_dir}" "${case_out}"
  mkdir -p "${case_out}"
  : > "${case_log}"
  : > "${gradle_log}"
  cp -R "${TEMPLATE_ROOT}" "${app_dir}"

  sed -i \
    -e "s#__ANDROID_NDK_VERSION__#${ANDROID_NDK_VERSION}#g" \
    -e "s#__OLLMERGE_PLUGIN_SO__#${PLUGIN_SO}#g" \
    "${app_dir}/app/build.gradle"

  cp "${case_src}" "${app_dir}/app/src/main/cpp/native-lib.cpp"

  printf 'sdk.dir=%s\ncmake.dir=%s\n' \
    "${ANDROID_SDK_ROOT}" \
    "${ANDROID_SDK_ROOT}/cmake/${ANDROID_CMAKE_VERSION}" > "${app_dir}/local.properties"

  rm -rf "${app_dir}/app/.cxx" "${app_dir}/app/build" "${app_dir}/build"

  OLLMERGE_LOG_FILE="${case_log}" "${GRADLE_BIN}" --no-daemon -p "${app_dir}" -Dorg.gradle.java.home="${ANDROID_JDK_ROOT}" :app:assembleDebug 2>&1 | tee -a "${gradle_log}"

  if [[ ! -f "${apk_path}" ]]; then
    echo "[FAIL] missing ${apk_path}" >&2
    exit 1
  fi

  unzip -p "${apk_path}" lib/arm64-v8a/libnative-lib.so > "${extracted_so}"
  if [[ ! -s "${extracted_so}" ]]; then
    echo "[FAIL] failed to extract libnative-lib.so for ${case_name}" >&2
    exit 1
  fi

  cp "${apk_path}" "${case_out}/app-debug.apk"
  CASE_NAME="${case_name}" \
  CASE_DIR="${case_dir}" \
  CASE_OUT="${case_out}" \
  CASE_APP_DIR="${app_dir}" \
  CASE_APK="${apk_path}" \
  CASE_SO="${extracted_so}" \
  CASE_LOG="${case_log}" \
  NDK_NM="${NDK_NM}" \
  /usr/bin/env bash "${case_check}"
  echo "[PASS] ${case_name}"
done

if [[ "${CASE_NAME}" == "__all_cases" ]]; then
  echo "[OK] android_cases=all"
elif [[ -n "${CASE_NAME}" ]]; then
  echo "[OK] android_case=${CASE_NAME}"
else
  echo "[OK] android_cases=all"
fi
