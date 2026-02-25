#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLUGIN="${ROOT}/build/libOLLMERGE.so"
CONFIG_DST="${ROOT}/build/config.yaml"
LOG_FILE="${ROOT}/OLLMERGE.log"
CASES_ROOT="${ROOT}/test/cases"
OUT_ROOT="${ROOT}/test/out"
RUN_CURL_SMOKE="${RUN_CURL_SMOKE:-1}"
COMMON_CFLAGS=(-O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables)
OBF_CFLAGS=(-fbasic-block-sections=all -ffunction-sections -fdata-sections)

assert_eq() {
  local actual="$1"
  local expected="$2"
  local msg="$3"
  if [[ "${actual}" != "${expected}" ]]; then
    echo "[FAIL] ${msg}: actual=${actual} expected=${expected}"
    exit 1
  fi
}

assert_ge() {
  local actual="$1"
  local expected="$2"
  local msg="$3"
  if (( actual < expected )); then
    echo "[FAIL] ${msg}: actual=${actual} expected>=${expected}"
    exit 1
  fi
}

assert_gt() {
  local actual="$1"
  local expected="$2"
  local msg="$3"
  if (( actual <= expected )); then
    echo "[FAIL] ${msg}: actual=${actual} expected>${expected}"
    exit 1
  fi
}

require_tools() {
  local tools=(clang-19 cmake ninja opt-19 ld.lld)
  local t
  for t in "${tools[@]}"; do
    if ! command -v "${t}" >/dev/null 2>&1; then
      echo "[FAIL] missing tool: ${t}"
      exit 1
    fi
  done
}

prepare() {
  require_tools
  if [[ ! -f "${PLUGIN}" ]]; then
    "${ROOT}/scripts/build.sh"
  fi
  if [[ ! -f "${CONFIG_DST}" ]]; then
    cp "${ROOT}/config/config.yaml" "${CONFIG_DST}"
  fi
  mkdir -p "${OUT_ROOT}"
}

count_merged_defs() {
  local ll="$1"
  local n
  n="$(grep -cE '^define internal i64 @__ollmerge_merged_0([.(])' "${ll}" || true)"
  echo "${n}"
}

func_body_count_substr() {
  local ll="$1"
  local fn="$2"
  local token="$3"
  awk -v fn="${fn}" -v token="${token}" '
    BEGIN { in_fn = 0; c = 0 }
    $0 ~ "^define .*@" fn "\\(" { in_fn = 1; next }
    in_fn && /^}/ { in_fn = 0; next }
    in_fn && index($0, token) > 0 { c++ }
    END { print c + 0 }
  ' "${ll}"
}

merged_body_count_substr() {
  local ll="$1"
  local token="$2"
  awk -v token="${token}" '
    BEGIN { in_m = 0; c = 0 }
    $0 ~ /^define internal i64 @__ollmerge_merged_0([.(])/ { in_m = 1; next }
    in_m && /^}/ { in_m = 0; next }
    in_m && index($0, token) > 0 { c++ }
    END { print c + 0 }
  ' "${ll}"
}

log_field_value() {
  local log_file="$1"
  local key="$2"
  awk -v key="${key}" '
    /MergeFunction: dispatchers=/ { line = $0 }
    END {
      if (line == "") {
        print "0"
        exit
      }
      n = split(line, a, " ")
      for (i = 1; i <= n; i++) {
        if (index(a[i], key "=") == 1) {
          split(a[i], kv, "=")
          print kv[2]
          exit
        }
      }
      print "0"
    }
  ' "${log_file}"
}

log_flatten_field_value() {
  local log_file="$1"
  local key="$2"
  awk -v key="${key}" '
    /MergeFunction: flatten_dedup_stats/ { line = $0 }
    END {
      if (line == "") {
        print "0"
        exit
      }
      n = split(line, a, " ")
      for (i = 1; i <= n; i++) {
        if (index(a[i], key "=") == 1) {
          split(a[i], kv, "=")
          print kv[2]
          exit
        }
      }
      print "0"
    }
  ' "${log_file}"
}

run_case_dir() {
  local case_dir="$1"
  local case_name
  local src
  local cfg
  local check
  local out_dir
  local base_bin
  local obf_obj
  local obf_bin
  local base_out
  local obf_out
  local ll

  case_name="$(basename "${case_dir}")"
  src="${case_dir}/test.c"
  cfg="${case_dir}/config.yaml"
  check="${case_dir}/check.sh"

  if [[ ! -f "${src}" || ! -f "${cfg}" || ! -f "${check}" ]]; then
    echo "[FAIL] invalid case layout: ${case_dir}"
    exit 1
  fi

  out_dir="${OUT_ROOT}/${case_name}"
  base_bin="${out_dir}/${case_name}.base"
  obf_obj="${out_dir}/${case_name}.obf.o"
  obf_bin="${out_dir}/${case_name}.obf"
  base_out="${out_dir}/${case_name}.base.out"
  obf_out="${out_dir}/${case_name}.obf.out"
  ll="${out_dir}/${case_name}.obf.ll"

  mkdir -p "${out_dir}"
  cp "${cfg}" "${CONFIG_DST}"
  : > "${LOG_FILE}"

  clang-19 "${COMMON_CFLAGS[@]}" "${src}" -o "${base_bin}"
  "${base_bin}" > "${base_out}"

  clang-19 "${COMMON_CFLAGS[@]}" -fpass-plugin="${PLUGIN}" "${OBF_CFLAGS[@]}" -c "${src}" -o "${obf_obj}"
  clang-19 -fuse-ld=lld "${obf_obj}" -Wl,--gc-sections -Wl,--shuffle-sections=.text*=0 -o "${obf_bin}"
  "${obf_bin}" > "${obf_out}"

  if ! cmp -s "${base_out}" "${obf_out}"; then
    echo "[FAIL] runtime mismatch: ${case_name}"
    echo "--- baseline"
    cat "${base_out}"
    echo "--- obfuscated"
    cat "${obf_out}"
    exit 1
  fi

  clang-19 "${COMMON_CFLAGS[@]}" -fpass-plugin="${PLUGIN}" -S -emit-llvm "${src}" -o "${ll}"
  cp "${LOG_FILE}" "${out_dir}/${case_name}.log"

  CASE_NAME="${case_name}"
  CASE_DIR="${case_dir}"
  CASE_OUT="${out_dir}"
  CASE_LL="${ll}"
  CASE_LOG="${out_dir}/${case_name}.log"
  CASE_BASE_OUT="${base_out}"
  CASE_OBF_OUT="${obf_out}"

  (
    source "${check}"
  )

  echo "[PASS] ${case_name}"
}

run_all_cases() {
  local case_dir
  for case_dir in "${CASES_ROOT}"/*; do
    if [[ -d "${case_dir}" ]]; then
      run_case_dir "${case_dir}"
    fi
  done
}

run_curl_full() {
  local curl_src="${ROOT}/test/curl"
  local curl_obf_build="${OUT_ROOT}/curl_obf_build"
  local curl_test_build="${OUT_ROOT}/curl_plain_test_build"
  local obf_bin="${curl_obf_build}/src/curl"
  local curl_cflags
  local plain_cflags
  local curl_ldflags

  if [[ ! -d "${curl_src}/.git" ]]; then
    "${ROOT}/scripts/build.sh"
  fi

  curl_cflags="-O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fpass-plugin=${PLUGIN} -mllvm -enable-machine-outliner=always -mllvm -machine-outliner-reruns=3 -mllvm -outliner-benefit-threshold=1 -fbasic-block-sections=all -ffunction-sections -fdata-sections"
  plain_cflags="-O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables"
  curl_ldflags="-fuse-ld=lld -Wl,--gc-sections -Wl,--shuffle-sections=.text*=0"

  cp "${ROOT}/config/config.yaml" "${CONFIG_DST}"

  cmake -S "${curl_src}" -B "${curl_obf_build}" -G Ninja \
    -DCMAKE_C_COMPILER=clang-19 \
    -DCMAKE_C_FLAGS="${curl_cflags}" \
    -DCMAKE_EXE_LINKER_FLAGS="${curl_ldflags}" \
    -DCMAKE_SHARED_LINKER_FLAGS="${curl_ldflags}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF \
    -DBUILD_LIBCURL_DOCS=OFF

  cmake --build "${curl_obf_build}" --target src/curl -j"$(nproc)"

  cmake -S "${curl_src}" -B "${curl_test_build}" -G Ninja \
    -DCMAKE_C_COMPILER=clang-19 \
    -DCMAKE_C_FLAGS="${plain_cflags}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=ON \
    -DBUILD_LIBCURL_DOCS=OFF

  cmake --build "${curl_test_build}" --target tests/server/servers tests/libtest/libtests src/curlinfo -j"$(nproc)"

  export TFLAGS="-j$(nproc)"
  (
    cd "${curl_test_build}/tests"
    LANG=C LC_ALL=C perl "${curl_src}/tests/runtests.pl" -a -p -r '!documentation' "${TFLAGS}" -c "${obf_bin}"
  )

  echo "[PASS] curl_full"
}

prepare
run_all_cases

if [[ "${RUN_CURL_SMOKE}" == "1" ]]; then
  run_curl_full
fi

echo "[PASS] all tests"