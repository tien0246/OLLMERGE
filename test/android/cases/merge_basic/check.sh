#!/usr/bin/env bash
set -euo pipefail

if [[ ! -f "${CASE_APK}" ]]; then
  echo "[FAIL] missing apk: ${CASE_APK}" >&2
  exit 1
fi

if [[ ! -s "${CASE_SO}" ]]; then
  echo "[FAIL] missing native so: ${CASE_SO}" >&2
  exit 1
fi

if [[ ! -f "${CASE_OUT}/gradle.build.log" ]]; then
  echo "[FAIL] missing gradle log: ${CASE_OUT}/gradle.build.log" >&2
  exit 1
fi

"${NDK_NM}" -a "${CASE_SO}" | grep -q '__ollmerge_merged_'
