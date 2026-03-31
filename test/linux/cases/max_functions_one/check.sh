#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 4
assert_function_calls_dispatcher f0
assert_function_calls_dispatcher f3
assert_log_metric_eq "MergeFunction: dispatchers=" "dispatchers" 4
assert_log_metric_eq "MergeFunction: dispatchers=" "max_functions" 1
