#!/usr/bin/env bash
set -euo pipefail

ROOT="/ollmerge"
BUILD_DIR="${ROOT}/build/linux"
PLUGIN="${BUILD_DIR}/libOLLMERGE.so"
CONFIG_DST="${BUILD_DIR}/config.yaml"
TARGET_ROOT="${ROOT}/benchmark/targets"
RESULT_ROOT="${ROOT}/benchmark/results"
TEMPLATE_ROOT="${ROOT}/benchmark/template"
CLANG_BIN="/usr/bin/clang-19"
LLVM_SIZE="/usr/bin/llvm-size-19"
HYPERFINE="/usr/bin/hyperfine"
JSON_MEAN_PY="${TEMPLATE_ROOT}/json_mean.py"
PCT_DELTA_PY="${TEMPLATE_ROOT}/pct_delta.py"
COMMON_FLAGS="-O0 -fno-inline -fomit-frame-pointer -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables"
COMPILE_WARMUP=1
COMPILE_RUNS=1
RUNTIME_WARMUP=3
RUNTIME_RUNS=5
RUN_ID="$(date +%Y%m%d_%H%M%S)"
RUN_DIR="${RESULT_ROOT}/${RUN_ID}"
CSV_FILE="${RUN_DIR}/summary.csv"
MD_FILE="${RUN_DIR}/summary.md"

mkdir -p "${RUN_DIR}"

echo "case,compile_baseline_s,compile_obf_s,compile_delta_pct,size_baseline_bytes,size_obf_bytes,size_delta_pct,text_baseline_bytes,text_obf_bytes,text_delta_pct,run_baseline_s,run_obf_s,run_delta_pct" > "${CSV_FILE}"
echo "| Case | Compile Baseline (s) | Compile Obf (s) | Compile Δ% | File Size Baseline (B) | File Size Obf (B) | File Size Δ% | .text Baseline (B) | .text Obf (B) | .text Δ% | Runtime Baseline (s) | Runtime Obf (s) | Runtime Δ% |" > "${MD_FILE}"
echo "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |" >> "${MD_FILE}"

case_count=0

for target_link in "${TARGET_ROOT}"/crypto_*; do
  if [[ ! -e "${target_link}" ]]; then
    continue
  fi

  case_name="$(basename "${target_link}")"
  echo "[CASE] ${case_name}"
  case_dir="$(readlink -f "${target_link}")"
  src="${case_dir}/test.c"
  cfg="${case_dir}/config.yaml"
  expected="${case_dir}/expected.out"

  case_out_dir="${RUN_DIR}/${case_name}"
  mkdir -p "${case_out_dir}"

  baseline_bin="${case_out_dir}/${case_name}.baseline.bin"
  baseline_out="${case_out_dir}/${case_name}.baseline.out"
  obf_obj="${case_out_dir}/${case_name}.obf.o"
  obf_bin="${case_out_dir}/${case_name}.obf.bin"
  obf_out="${case_out_dir}/${case_name}.obf.out"
  case_log="${case_out_dir}/${case_name}.ollmerge.log"

  compile_baseline_cmd="${CLANG_BIN} ${COMMON_FLAGS} ${src} -o ${baseline_bin}"
  compile_obf_cmd="cp ${cfg} ${CONFIG_DST} && OLLMERGE_LOG_FILE=${case_log} ${CLANG_BIN} ${COMMON_FLAGS} -fpass-plugin=${PLUGIN} -fbasic-block-sections=all -ffunction-sections -fdata-sections -c ${src} -o ${obf_obj} && ${CLANG_BIN} -fuse-ld=lld ${obf_obj} -Wl,--gc-sections -Wl,--shuffle-sections=.text*=0 -o ${obf_bin}"
  run_baseline_cmd="${baseline_bin} >/dev/null"
  run_obf_cmd="${obf_bin} >/dev/null"

  "${HYPERFINE}" --shell=bash --warmup "${COMPILE_WARMUP}" --runs "${COMPILE_RUNS}" --export-json "${case_out_dir}/compile_baseline.json" "${compile_baseline_cmd}" >/dev/null
  "${HYPERFINE}" --shell=bash --warmup "${COMPILE_WARMUP}" --runs "${COMPILE_RUNS}" --export-json "${case_out_dir}/compile_obf.json" "${compile_obf_cmd}" >/dev/null

  bash -lc "${compile_baseline_cmd}"
  bash -lc "${compile_obf_cmd}"

  "${baseline_bin}" > "${baseline_out}"
  "${obf_bin}" > "${obf_out}"

  cmp -s "${baseline_out}" "${expected}"
  cmp -s "${obf_out}" "${expected}"

  "${HYPERFINE}" --shell=bash --warmup "${RUNTIME_WARMUP}" --runs "${RUNTIME_RUNS}" --export-json "${case_out_dir}/run_baseline.json" "${run_baseline_cmd}" >/dev/null
  "${HYPERFINE}" --shell=bash --warmup "${RUNTIME_WARMUP}" --runs "${RUNTIME_RUNS}" --export-json "${case_out_dir}/run_obf.json" "${run_obf_cmd}" >/dev/null

  compile_baseline="$(python3 "${JSON_MEAN_PY}" "${case_out_dir}/compile_baseline.json")"
  compile_obf="$(python3 "${JSON_MEAN_PY}" "${case_out_dir}/compile_obf.json")"
  run_baseline="$(python3 "${JSON_MEAN_PY}" "${case_out_dir}/run_baseline.json")"
  run_obf="$(python3 "${JSON_MEAN_PY}" "${case_out_dir}/run_obf.json")"

  size_baseline="$(stat -c %s "${baseline_bin}")"
  size_obf="$(stat -c %s "${obf_bin}")"
  text_baseline="$("${LLVM_SIZE}" -A "${baseline_bin}" | awk '$1==".text"{print $2;exit}')"
  text_obf="$("${LLVM_SIZE}" -A "${obf_bin}" | awk '$1==".text"{print $2;exit}')"
  text_baseline="${text_baseline:-0}"
  text_obf="${text_obf:-0}"

  compile_delta="$(python3 "${PCT_DELTA_PY}" "${compile_baseline}" "${compile_obf}")"
  run_delta="$(python3 "${PCT_DELTA_PY}" "${run_baseline}" "${run_obf}")"
  size_delta="$(python3 "${PCT_DELTA_PY}" "${size_baseline}" "${size_obf}")"
  text_delta="$(python3 "${PCT_DELTA_PY}" "${text_baseline}" "${text_obf}")"

  echo "${case_name},${compile_baseline},${compile_obf},${compile_delta},${size_baseline},${size_obf},${size_delta},${text_baseline},${text_obf},${text_delta},${run_baseline},${run_obf},${run_delta}" >> "${CSV_FILE}"
  echo "| ${case_name} | ${compile_baseline} | ${compile_obf} | ${compile_delta}% | ${size_baseline} | ${size_obf} | ${size_delta}% | ${text_baseline} | ${text_obf} | ${text_delta}% | ${run_baseline} | ${run_obf} | ${run_delta}% |" >> "${MD_FILE}"
  echo "[DONE] ${case_name}"

  case_count=$((case_count + 1))
done

if [[ "${case_count}" -eq 0 ]]; then
  echo "[FAIL] no crypto targets in ${TARGET_ROOT}"
  exit 1
fi

echo "[OK] benchmark_targets=${case_count}"
echo "[OK] summary_csv=${CSV_FILE}"
echo "[OK] summary_md=${MD_FILE}"
