assert_eq "$(count_merged_defs "$CASE_LL")" "0" "${CASE_NAME} dispatcher"
assert_eq "$(log_field_value "$CASE_LOG" dispatchers)" "0" "${CASE_NAME} dispatchers field"