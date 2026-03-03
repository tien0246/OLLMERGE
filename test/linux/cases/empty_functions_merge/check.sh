#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_ge 1
assert_function_calls_dispatcher e0
assert_function_calls_dispatcher e1
assert_function_calls_dispatcher e2
assert_function_calls_dispatcher k0
