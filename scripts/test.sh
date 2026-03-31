#!/usr/bin/env bash
set -euo pipefail

ROOT="/ollmerge"
BUILD_DIR="${ROOT}/build/linux"
PLUGIN="${BUILD_DIR}/libOLLMERGE.so"
CONFIG_DST="${BUILD_DIR}/config.yaml"
CASES_ROOT="${ROOT}/test/linux/cases"
OUT_ROOT="${ROOT}/test/linux/out"
CTEST_DIR="${ROOT}/build/ctest_linux"
CLANG_BIN="/usr/bin/clang-19"
CMAKE_PREFIX="/usr/lib/llvm-19/lib/cmake/llvm"
COMMON_FLAGS=(
  -O0
  -fno-inline
  -fomit-frame-pointer
  -fno-stack-protector
  -fno-exceptions
  -fno-unwind-tables
  -fno-asynchronous-unwind-tables
)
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
    -DCMAKE_C_COMPILER="${CLANG_BIN}" \
    -DCMAKE_CXX_COMPILER=/usr/bin/clang++-19 \
    -DCMAKE_PREFIX_PATH="${CMAKE_PREFIX}" \
    -DOLLMERGE_TEST_ENABLE_LINUX=ON \
    -DOLLMERGE_TEST_ENABLE_ANDROID=OFF
  ctest --test-dir "${CTEST_DIR}" --output-on-failure -R '^linux_full_suite$'
  echo "[PASS] all tests"
  exit 0
fi

if [[ ! -f "${PLUGIN}" ]]; then
  echo "[FAIL] missing ${PLUGIN}" >&2
  exit 1
fi

if [[ ! -x "${CLANG_BIN}" ]]; then
  echo "[FAIL] missing tool: ${CLANG_BIN}" >&2
  exit 1
fi

if ! command -v ld.lld >/dev/null 2>&1 && ! command -v ld.lld-19 >/dev/null 2>&1; then
  echo "[FAIL] missing tool: ld.lld" >&2
  exit 1
fi

if [[ "${CASE_NAME}" == "__all_cases" ]]; then
  mkdir -p "${OUT_ROOT}"
  find "${OUT_ROOT}" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
  case_dirs=("${CASES_ROOT}"/*)
elif [[ -n "${CASE_NAME}" ]]; then
  if [[ ! -d "${CASES_ROOT}/${CASE_NAME}" ]]; then
    echo "[FAIL] missing case: ${CASES_ROOT}/${CASE_NAME}" >&2
    exit 1
  fi
  mkdir -p "${OUT_ROOT}"
  case_dirs=("${CASES_ROOT}/${CASE_NAME}")
else
  mkdir -p "${OUT_ROOT}"
  find "${OUT_ROOT}" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
  case_dirs=("${CASES_ROOT}"/*)
fi

for case_dir in "${case_dirs[@]}"; do
  if [[ ! -d "${case_dir}" ]]; then
    continue
  fi

  case_name="$(basename "${case_dir}")"
  src="${case_dir}/test.c"
  cfg="${case_dir}/config.yaml"
  check="${case_dir}/check.sh"
  input="${case_dir}/input.txt"
  out_dir="${OUT_ROOT}/${case_name}"
  obf_obj="${out_dir}/${case_name}.obf.o"
  obf_bin="${out_dir}/${case_name}.obf"
  obf_out="${out_dir}/${case_name}.obf.out"
  ll="${out_dir}/${case_name}.obf.ll"
  case_log="${out_dir}/${case_name}.ollmerge.log"
  build_log="${out_dir}/${case_name}.build.log"

  if [[ ! -f "${src}" || ! -f "${cfg}" || ! -f "${check}" ]]; then
    echo "[FAIL] invalid case layout: ${case_dir}" >&2
    exit 1
  fi

  rm -rf "${out_dir}"
  mkdir -p "${out_dir}"
  cp "${cfg}" "${CONFIG_DST}"
  : > "${case_log}"
  : > "${build_log}"

  echo "[STEP] obfuscated_compile ${src}" | tee -a "${build_log}"
  OLLMERGE_LOG_FILE="${case_log}" "${CLANG_BIN}" "${COMMON_FLAGS[@]}" -fpass-plugin="${PLUGIN}" -fbasic-block-sections=all -ffunction-sections -fdata-sections -c "${src}" -o "${obf_obj}" 2>&1 | tee -a "${build_log}"
  echo "[STEP] obfuscated_link ${obf_obj}" | tee -a "${build_log}"
  "${CLANG_BIN}" -fuse-ld=lld "${obf_obj}" -Wl,--gc-sections -Wl,--shuffle-sections=.text*=0 -o "${obf_bin}" 2>&1 | tee -a "${build_log}"
  echo "[STEP] obfuscated_run ${obf_bin}" | tee -a "${build_log}"
  if [[ -f "${input}" ]]; then
    "${obf_bin}" < "${input}" > "${obf_out}"
  else
    "${obf_bin}" > "${obf_out}"
  fi

  echo "[STEP] emit_obfuscated_ir ${src}" | tee -a "${build_log}"
  OLLMERGE_LOG_FILE="${case_log}" "${CLANG_BIN}" "${COMMON_FLAGS[@]}" -fpass-plugin="${PLUGIN}" -S -emit-llvm "${src}" -o "${ll}" 2>&1 | tee -a "${build_log}"

  CASE_NAME="${case_name}" \
  CASE_DIR="${case_dir}" \
  CASE_OUT="${out_dir}" \
  CASE_SRC="${src}" \
  CASE_CFG="${cfg}" \
  CASE_INPUT="${input}" \
  CASE_OBF_BIN="${obf_bin}" \
  CASE_OBF_OUT="${obf_out}" \
  CASE_LL="${ll}" \
  CASE_LOG="${case_log}" \
  /usr/bin/env bash "${check}"

  echo "[PASS] ${case_name}"
done

if [[ "${CASE_NAME}" == "__all_cases" ]]; then
  echo "[PASS] all tests"
elif [[ -n "${CASE_NAME}" ]]; then
  echo "[PASS] ${CASE_NAME}"
else
  echo "[PASS] all tests"
fi
