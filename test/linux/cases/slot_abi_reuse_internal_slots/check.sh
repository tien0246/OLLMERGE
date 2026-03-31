#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 1
assert_function_calls_dispatcher leaf
assert_function_calls_dispatcher mid
assert_function_calls_dispatcher top
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_calls" 2
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_arg_slots" 0
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_ret_slots" 1
