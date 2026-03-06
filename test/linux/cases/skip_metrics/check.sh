#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_ge 1
assert_log_contains "MergeFunction: skip_metrics_summary"
assert_log_contains "MergeFunction: skip_metrics_detail category=unsupported reason=vararg_complex count="
assert_log_contains "MergeFunction: skip_metrics_detail category=selection reason=blacklisted count="
assert_log_contains "MergeFunction: skip_metrics_detail category=selection reason=not_whitelisted count="
assert_log_metric_ge "MergeFunction: skip_metrics_summary" "unsupported_total" 1
assert_log_metric_ge "MergeFunction: skip_metrics_summary" "selection_total" 1
