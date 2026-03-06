#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_eq 3
assert_function_calls_dispatcher apply
assert_function_calls_dispatcher add_two
assert_function_calls_dispatcher mul_three
