#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 1
assert_function_calls_dispatcher sum_a
assert_function_calls_dispatcher sum_b
assert_function_calls_dispatcher inc_a
assert_function_calls_dispatcher inc_b
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "wrapper_padding_slots" 2
