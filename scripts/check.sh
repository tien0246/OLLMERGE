#!/usr/bin/env bash
set -euo pipefail

fail() {
  echo "[FAIL] ${CASE_NAME}: $1" >&2
  exit 1
}

require_nonempty_file() {
  local path="$1"
  local label="$2"
  if [[ ! -s "${path}" ]]; then
    fail "empty ${label}: ${path}"
  fi
}

assert_same_file() {
  local left="$1"
  local right="$2"
  local msg="$3"
  if ! cmp -s "${left}" "${right}"; then
    fail "${msg}"
  fi
}

check_common_outputs() {
  require_nonempty_file "${CASE_OBF_OUT}" "obfuscated output"
  require_nonempty_file "${CASE_LL}" "llvm ir"
  require_nonempty_file "${CASE_DIR}/expected.out" "expected output"

  assert_same_file "${CASE_OBF_OUT}" "${CASE_DIR}/expected.out" "obfuscated output differs from expected.out"
}

merged_dispatcher_count() {
  grep -Ec '^[[:space:]]*define[[:space:]].*@__ollmerge_merged_[0-9]+\(' "${CASE_LL}" || true
}

assert_merged_count_eq() {
  local expected="$1"
  local got
  got="$(merged_dispatcher_count)"
  if [[ "${got}" != "${expected}" ]]; then
    fail "expected ${expected} merged dispatchers, got ${got}"
  fi
}

assert_merged_count_ge() {
  local minv="$1"
  local got
  got="$(merged_dispatcher_count)"
  if (( got < minv )); then
    fail "expected merged dispatcher count >= ${minv}, got ${got}"
  fi
}

assert_merged_count_zero() {
  assert_merged_count_eq 0
}

function_body() {
  local fn="$1"
  awk -v fn="${fn}" '
    $0 ~ "^[[:space:]]*define[[:space:]].*@" fn "\\(" {infn=1}
    infn {print}
    infn && $0 ~ "^[[:space:]]*}[[:space:]]*$" {exit}
  ' "${CASE_LL}"
}

assert_function_calls_dispatcher() {
  local fn="$1"
  local body
  body="$(function_body "${fn}")"
  if [[ -z "${body}" ]]; then
    fail "function not found in IR: ${fn}"
  fi
  if ! grep -Eq 'call[[:space:]].*@__ollmerge_merged_[0-9]+\(' <<<"${body}"; then
    fail "function ${fn} does not call merged dispatcher"
  fi
}

assert_function_not_calls_dispatcher() {
  local fn="$1"
  local body
  body="$(function_body "${fn}")"
  if [[ -z "${body}" ]]; then
    fail "function not found in IR: ${fn}"
  fi
  if grep -Eq 'call[[:space:]].*@__ollmerge_merged_[0-9]+\(' <<<"${body}"; then
    fail "function ${fn} unexpectedly calls merged dispatcher"
  fi
}

assert_any_dispatcher_recursive_call() {
  local found
  found="$(awk '
    $0 ~ "^[[:space:]]*define[[:space:]].*@__ollmerge_merged_[0-9]+\\(" {in_dispatcher=1}
    in_dispatcher && $0 ~ "call[[:space:]].*@__ollmerge_merged_[0-9]+\\(" {print "yes"; exit}
    in_dispatcher && $0 ~ "^[[:space:]]*}[[:space:]]*$" {in_dispatcher=0}
  ' "${CASE_LL}")"
  if [[ "${found}" != "yes" ]]; then
    fail "no recursive dispatcher call found in merged dispatcher body"
  fi
}

assert_ir_contains() {
  local pattern="$1"
  if ! grep -Eq "${pattern}" "${CASE_LL}"; then
    fail "IR does not contain pattern: ${pattern}"
  fi
}

assert_ir_not_contains() {
  local pattern="$1"
  if grep -Eq "${pattern}" "${CASE_LL}"; then
    fail "IR unexpectedly contains pattern: ${pattern}"
  fi
}

assert_log_contains() {
  local pattern="$1"
  if ! grep -Eq "${pattern}" "${CASE_LOG}"; then
    fail "log does not contain pattern: ${pattern}"
  fi
}

extract_log_metric() {
  local line_pattern="$1"
  local key="$2"
  local line
  line="$(grep -E "${line_pattern}" "${CASE_LOG}" | tail -n1 || true)"
  if [[ -z "${line}" ]]; then
    fail "no log line matches pattern: ${line_pattern}"
  fi
  local pair
  pair="$(grep -Eo "${key}=[^[:space:]]+" <<<"${line}" | tail -n1 || true)"
  if [[ -z "${pair}" ]]; then
    fail "metric ${key} not found in line: ${line}"
  fi
  echo "${pair#*=}"
}

assert_log_metric_eq() {
  local line_pattern="$1"
  local key="$2"
  local expected="$3"
  local got
  got="$(extract_log_metric "${line_pattern}" "${key}")"
  if [[ "${got}" != "${expected}" ]]; then
    fail "metric ${key} expected ${expected}, got ${got}"
  fi
}

assert_log_metric_ge() {
  local line_pattern="$1"
  local key="$2"
  local minv="$3"
  local got
  got="$(extract_log_metric "${line_pattern}" "${key}")"
  if (( got < minv )); then
    fail "metric ${key} expected >= ${minv}, got ${got}"
  fi
}
