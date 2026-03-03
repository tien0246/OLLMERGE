#!/usr/bin/env bash
set -euo pipefail

# shellcheck disable=SC1091
# shellcheck source=../../../../scripts/check.sh
source "${CASE_DIR}/../../../../scripts/check.sh"

check_common_outputs
assert_merged_count_ge 1
assert_function_calls_dispatcher bad0
assert_function_calls_dispatcher bad1
assert_function_calls_dispatcher ok0
assert_function_calls_dispatcher ok1
