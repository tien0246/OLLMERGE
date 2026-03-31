#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 1
assert_any_dispatcher_recursive_call
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_calls" 4
assert_log_metric_eq "MergeFunction: slot_abi_total_metrics" "internal_ret_slots" 1
