#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 3
assert_function_calls_dispatcher callee
assert_function_calls_dispatcher caller
assert_function_calls_dispatcher noop
assert_log_contains "MergeFunction: slot_abi_total_metrics"
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "wrapper_funcs" 3
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "wrapper_arg_slots" 3
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "wrapper_ret_slots" 3
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "wrapper_padding_slots" 0
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_calls" 0
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_arg_slots" 0
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_ret_slots" 0
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_padding_slots" 0
