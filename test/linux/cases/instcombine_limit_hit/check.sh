#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_ge 1
assert_function_calls_dispatcher noisy_a
assert_function_calls_dispatcher noisy_b
assert_log_contains 'canonicalize_stage .* stage=InstCombine phase=skipped'
assert_log_contains 'canonicalize_instcombine_skipped .* policy=fixed_off'
